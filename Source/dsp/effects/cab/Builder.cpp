#include "Builder.h"

#include "../../core/Dsp.h"

namespace mr::cab
{
namespace
{
constexpr double kNeperPerDb = 0.11512925464970228;
constexpr double kQuietest = -16.11809565095832;     // -140 dB, so that no logarithm runs away
constexpr double kLean = 9.0 * dsp::kPi / 180.0;     // of an angled front
constexpr double kLeanEdge = 0.04;                   // and how much closer its top edge is, metres
constexpr double kDriversAlike = 700.0;              // Hz; above it the break-up of two cones is no longer the same
constexpr double kConeWave = 500.0;                  // bending wave in paper, m/s
constexpr double kRim = 0.2;                         // share of the output that comes back from the rim
constexpr double kSmallShare = 4000.0;               // least work per call, in the unit of Step::cost
constexpr double kLeastSum = 0.063;                  // -24 dB: two microphones that cancel are not lifted any further

double square (double x) noexcept { return x * x; }
} // namespace

// --- curve of a microphone --------------------------------------------------------
void Builder::Curve::set (const Microphone& m) noexcept
{
    points = (int) m.curve.size();
    if (points == 0) return;
    constexpr double perOctave = kNeperPerDb / 0.6931471805599453;
    for (int i = 0; i < points; ++i) { x[i] = std::log ((double) m.curve[(size_t) i].hz); y[i] = kNeperPerDb * m.curve[(size_t) i].db; }
    for (int i = 1; i < points; ++i) slope[i] = (y[i] - y[i - 1]) / (x[i] - x[i - 1]);
    slope[0] = std::clamp (slope[1], 6.0 * perOctave, 18.0 * perOctave);
    slope[points] = -24.0 * perOctave;
}

double Builder::Curve::at (double logHz, int& segment) const noexcept
{
    if (points == 0) return 0.0;
    while (segment < points && logHz > x[segment]) ++segment;
    const int from = segment > 0 ? segment - 1 : 0;
    return y[from] + slope[segment] * (logHz - x[from]);
}

// --- set-up -----------------------------------------------------------------------
// The phase that belongs to a magnitude depends on all of it, up to half the sample rate.
// A horn next to a cone, or two microphones, would therefore add up differently at every
// rate, by many dB where they nearly cancel. So a response at 88.2 kHz and more is that of
// 44.1 or 48 kHz: its spectrum repeats itself above the lower rate's half, and what is
// repeated there is taken away by one low-pass that all parts share. A response of 0 dB has
// nothing to repeat and is left whole.
void Builder::prepareBand()
{
    const int last = grid_->bins - 1;
    mirror_ = last;
    for (double fs = grid_->sampleRate; fs >= 88000.0; fs /= 2.0) mirror_ /= 2;
    const size_t bins = mirror_ < last ? (size_t) grid_->bins : 0;
    mirrored_.assign (bins, 0.0); bandLog_.assign (bins, 0.0); bandPhase_.assign (bins, 0.0);
    if (bins == 0) return;

    // Flat to 0.85 of the lower half rate, 60 dB down at 1.15 of it, minimum phase: late by 10 microseconds.
    constexpr double depth = 60.0 * kNeperPerDb;
    for (int k = 0; k <= last; ++k)
        bandLog_[(size_t) k] = -depth * (0.5 - 0.5 * std::cos (dsp::kPi * std::clamp (((double) k / mirror_ - 0.85) / 0.3, 0.0, 1.0)));
    std::vector<double> time ((size_t) grid_->length), zero (bins, 0.0), work[4];
    for (auto& w : work) w.resize ((size_t) fft_.half());
    double* const a[2] { work[0].data(), work[1].data() }; double* const b[2] { work[2].data(), work[3].data() };
    fft_.inverse (bandLog_.data(), zero.data(), time.data(), a, b);
    for (int n = 1; n < last; ++n) { time[(size_t) n] *= 2.0; time[(size_t) (grid_->length - n)] = 0.0; }
    fft_.forward (time.data(), bandLog_.data(), bandPhase_.data(), a, b);
}

// The five first reflections are calculated one by one. What follows them comes from everywhere
// at once and is no longer a pattern but a texture: impulses that get denser and weaker,
// different on both sides. Close microphones hear little of it, but without it a cabinet
// sounds like a filter. It is as loud as a response at 0 dB, so its share is the control.
void Builder::makeRoom()
{
    const double fs = grid_->sampleRate;
    unsigned int seed = 20011;
    const auto draw = [&seed] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0; };
    for (auto& side : room_)
    {
        std::vector<double> y ((size_t) length_, 0.0);
        const double from = 0.0042, per = 1.0 / fs;
        for (double t = from; t < length_ * per;)
        {
            y[(size_t) (t * fs)] += (draw() < 0.5 ? -1.0 : 1.0) * (0.6 + 0.4 * draw()) * std::exp (-(t - from) / 0.0125) * std::sqrt (std::min (1.0, 0.25 + t / 0.02));
            t += (0.35 + 1.3 * draw()) * 0.00042 / std::min (4.0, 1.0 + t / 0.006);
        }
        // Walls and the off-axis sound of a cone are dark; the lowest octaves belong to the close sound.
        double low = 0.0, lower = 0.0, below = 0.0, under = 0.0;
        const double a = 1.0 - std::exp (-kTau * 3200.0 * per), b = 1.0 - std::exp (-kTau * 5200.0 * per), c = 1.0 - std::exp (-kTau * 170.0 * per);
        double sum = 0.0, re[kCentres] {}, im[kCentres] {};
        for (int n = 0; n < length_; ++n)
        {
            low += a * (y[(size_t) n] - low); lower += b * (low - lower); below += c * (lower - below);
            const double high = lower - below; under += c * (high - under);
            y[(size_t) n] = (high - under) * fade_[(size_t) n];
            for (int k = 0; k < kCentres; ++k) { const double w = kTau * kBand[k] * n * per; re[k] += y[(size_t) n] * std::cos (w); im[k] += y[(size_t) n] * std::sin (w); }
        }
        for (int k = 0; k < kCentres; ++k) sum += re[k] * re[k] + im[k] * im[k];
        side.resize ((size_t) length_);
        for (int n = 0; n < length_; ++n) side[(size_t) n] = (float) (y[(size_t) n] / std::sqrt (sum / kCentres));
    }
}

void Builder::prepare (const Grid& grid, const std::vector<Source>& sources, int block, int length)
{
    grid_ = &grid; sources_ = &sources; disc_ = &DiscTable::get();
    block_ = block; length_ = length;
    fft_.prepare (grid.length); writer_.prepare (block);
    const size_t bins = (size_t) grid.bins, half = (size_t) fft_.half();
    for (auto* v : { &log_, &phase_, &sumRe_, &sumIm_, &hornLog_, &hornRe_, &hornIm_, &outRe_, &outIm_ }) v->assign (bins, 0.0);
    for (int i = 0; i < 2; ++i) { bufferRe_[i].assign (half, 0.0); bufferIm_[i].assign (half, 0.0); }
    piece_.assign ((size_t) block, 0.0f);
    prepareBand();
    for (auto& p : parts_) { p.valid = false; p.samples.assign ((size_t) length, 0.0f); }

    fade_.assign ((size_t) length, 1.0);
    const int hold = length - length / 4;
    for (int i = hold; i < length; ++i) fade_[(size_t) i] = 0.5 + 0.5 * std::cos (dsp::kPi * (i - hold) / (length - hold));
    for (int i = 0; i <= kCentres; ++i)
    {
        const double w = i < kCentres ? kTau * kBand[i] / grid.sampleRate : 0.0; // the last one only fills up the vector
        spinRe_[i] = std::cos (w); spinIm_[i] = -std::sin (w);
    }
    makeRoom();
    steps_.clear(); steps_.reserve (256);
    step_ = 0;
}

void Builder::add (Op op, int part, int index, int items, double cost) noexcept { steps_.push_back ({ op, part, index, items, cost }); }

void Builder::transformSteps (int part, int firstBuffer) noexcept
{
    for (int p = 0; p < fft_.passes(); ++p) add (Op::pass, part, 2 * p + ((firstBuffer + p) & 1), fft_.items (p), 6.0);
}

void Builder::begin (const Scene& scene, Kernel& target) noexcept
{
    scene_ = scene; target_ = &target;
    steps_.clear(); step_ = 0; item_ = 0; credit_ = 0.0;
    const int runs = (grid_->bins + kRun - 1) / kRun, half = fft_.half(), odd = fft_.passes() & 1;
    int calculated = 0;
    for (int i = 0; i < Scene::kParts; ++i)
    {
        Part& p = parts_[(size_t) i];
        const Setup& wanted = scene.part[(size_t) i];
        if (! scene.uses (i) || (p.valid && p.setup == wanted)) continue;
        p.setup = wanted; p.valid = false; ++calculated;

        const bool horn = (*sources_)[(size_t) wanted.source].box.hornFrom > 0.0 && wanted.horn > -30.0;
        add (Op::respond, i, 0, runs, 5500.0 + (horn ? 1500.0 : 0.0) + (wanted.close ? 3500.0 : 0.0));
        for (int h = 0; h < (horn ? 2 : 1); ++h)
        {
            // Minimum phase by way of the cepstrum: back to time, fold, and forth again.
            if (! mirrored_.empty()) add (Op::mirror, i, h, grid_->bins, 0.5);
            add (Op::open, i, h, half, 1.5);
            transformSteps (i, 0);
            add (Op::fold, i, odd, half, 1.5);
            transformSteps (i, odd);
            add (Op::separate, i, h, half + 1, 3.0);
            add (Op::gather, i, h, half + 1, 28.0);
        }
        add (Op::close, i, 0, half, 3.0);
        transformSteps (i, 0);
        add (Op::cut, i, odd, length_ / kRun, 1100.0);
    }
    add (Op::store, 0, 0, length_ / block_ * (scene.wide() ? 2 : 1), 9.0 * block_);

    double total = 0.0;
    for (const auto& s : steps_) total += s.cost * s.items;
    share_ = std::max (total / std::max (32, 16 * calculated), kSmallShare);
}

bool Builder::advance() noexcept
{
    credit_ += share_;
    while (step_ < steps_.size() && credit_ > 0.0)
    {
        const Step& s = steps_[step_];
        const bool runs = s.op == Op::respond || s.op == Op::cut || s.op == Op::store; // items that are long already
        int count = (int) (credit_ / s.cost) + 1;
        if (! runs) count = (count + kRun - 1) / kRun * kRun;
        count = std::min (count, s.items - item_);
        perform (s, item_, item_ + count);
        credit_ -= count * s.cost;
        item_ += count;
        if (item_ == s.items) { item_ = 0; ++step_; }
    }
    return ! busy();
}

void Builder::perform (const Step& s, int from, int to) noexcept
{
    Part& part = parts_[(size_t) s.part];
    const int half = fft_.half();
    switch (s.op)
    {
        case Op::respond:
            if (from == 0) place (part.setup);
            for (int run = from; run < to; ++run) respond (run);
            break;

        case Op::mirror:
        {
            const double* log = (s.index == 1 ? hornLog_ : log_).data();
            for (int k = from; k < to; ++k) { const int m = k % (2 * mirror_); mirrored_[(size_t) k] = log[m > mirror_ ? 2 * mirror_ - m : m]; }
            break;
        }

        case Op::open:
            fft_.mergeEven (from, to, magnitude (s.index == 1).data(), bufferRe_[0].data(), bufferIm_[0].data());
            break;

        case Op::pass:
        {
            const int in = s.index & 1;
            fft_.run (s.index >> 1, from, to, bufferRe_[in].data(), bufferIm_[in].data(), bufferRe_[1 - in].data(), bufferIm_[1 - in].data());
            break;
        }

        case Op::fold:
        {
            // Everything at negative times moves to the positive ones.
            double* re = bufferRe_[s.index].data(); double* im = bufferIm_[s.index].data();
            const double once = 1.0 / half, twice = 2.0 / half;
            for (int m = from; m < to; ++m)
            {
                const int n = 2 * m; // even samples stand in the imaginary buffer, see RealFft::merge()
                const double even = im[m] * (n == 0 || n == half ? once : (n < half ? twice : 0.0)), next = re[m] * (n + 1 < half ? twice : 0.0);
                re[m] = even; im[m] = next;
            }
            break;
        }

        case Op::separate:
            // The real part is the logarithm that went in, the imaginary part the phase.
            fft_.split (from, to, bufferRe_[0].data(), bufferIm_[0].data(), magnitude (s.index == 1).data(), phase_.data());
            for (int k = from; k < (mirrored_.empty() || place_.plain ? from : to); ++k) { mirrored_[(size_t) k] += bandLog_[(size_t) k]; phase_[(size_t) k] += bandPhase_[(size_t) k]; }
            break;

        case Op::gather: gather (s.index == 1, from, to, part.setup.late); break;

        case Op::close:
            if (from == 0) outIm_.front() = outIm_.back() = 0.0;
            fft_.merge (from, to, outRe_.data(), outIm_.data(), bufferRe_[0].data(), bufferIm_[0].data());
            break;

        case Op::cut:
            for (int run = from; run < to; ++run) cut (part, s.index, run);
            break;

        case Op::store:
            if (from == 0) weigh();
            for (int i = from; i < to; ++i) store (i);
            break;
    }
}

// --- one microphone ------------------------------------------------------------------
Builder::Echo& Builder::echo (Echo::Path path, double delay, double gain) noexcept
{
    Echo& e = echoes_[(size_t) numEchoes_++];
    e.path = path; e.delay = delay; e.gain = gain; e.side = e.corner = e.lift = 0.0;
    const double a = kTau * grid_->step * delay, c = std::cos (a), s = -std::sin (a);
    double re = 1.0, im = 0.0;
    for (int i = 0; i < kRun; ++i)
    {
        e.re[i] = re; e.im[i] = im;
        const double t = re * c - im * s; im = re * s + im * c; re = t;
    }
    return e;
}

// exp (-j w delay) for the bins of one run.
void Builder::turn (const Echo& e, int run, double* re, double* im) const noexcept
{
    const double a = kTau * grid_->step * e.delay * (run * kRun), c = std::cos (a), s = -std::sin (a);
    for (int i = 0; i < kRun; ++i) { re[i] = c * e.re[i] - s * e.im[i]; im[i] = c * e.im[i] + s * e.re[i]; }
}

void Builder::place (const Setup& s) noexcept
{
    const Source& source = (*sources_)[(size_t) s.source];
    const Microphone& mic = microphones()[(size_t) s.microphone];
    const Cabinet& box = source.box;
    const Geometry& g = source.geometry;
    const bool point = source.isPoint, folded = ! point && box.box == Box::folded;
    const double a = source.radius, d = s.distance + (point ? 0.0 : box.grille);

    Place& p = place_;
    p.source = &source; p.microphone = &mic; p.damping = s.damping; p.colour = s.colour; p.setting = s.setting;
    p.plain = point && mic.curve.empty() && s.colour == nullptr;
    p.distance = d; p.radius = a;
    p.across = point ? 0.0 : s.position * a;
    const double reach = std::hypot (d, p.across);
    p.sine = p.across / reach;

    // Pattern and proximity effect. A gradient microphone hears the curvature of the
    // wave front, which grows towards low frequencies; the published curve contains
    // some of it already.
    const double angle = s.angle + (s.angled ? kLean : 0.0), incidence = std::atan2 (p.across, d) / 3.0;
    const double pressure = s.pressure < 0.0 ? mic.pressure : s.pressure;
    const double gradient = 1.0 - pressure, straight = pressure + gradient * std::cos (angle);
    p.omni = square (straight);
    p.gradient = square (gradient * std::cos (angle) * mic.proximity * kSound / (kTau * std::hypot (d + mic.depth, a)));
    p.normal = 1.0 / square (std::max (0.05, std::abs (straight)));
    p.publishedGradient = square ((1.0 - mic.pressure) * mic.proximity * kSound / (kTau * (mic.curveAt + mic.depth)));
    const double size = mic.ribbon > 0.0 ? mic.ribbon / 2000.0 : mic.diaphragm * mic.body / 2000.0;
    p.side = size * std::sin (point ? std::min (1.5, angle) : std::min (1.4, angle + incidence));
    curve_.set (mic);
    const Capsule* cap = p.capsule = s.close ? capsule (s.microphone) : nullptr;
    // What the construction adds is heard close up. From where the maker measured, his curve holds.
    p.close = 1.0 / (1.0 + square (std::max (0.0, d - 0.1) / 0.2));
    if (cap != nullptr) p.gradient *= square (1.0 + p.close * (cap->proximity - 1.0));
    p.shy = cap == nullptr ? 0.0 : cap->shy * square (std::sin (point ? std::min (1.5, angle) : std::min (1.4, angle + incidence))) / 0.75;

    // What arrives later than the direct sound. `spreads` is the pressure of the same
    // volume velocity at another distance.
    numEchoes_ = 0;
    const double own = std::hypot (d, a) - d;
    const auto spreads = [&] (double q) { return a * a / (2.0 * q * own); };
    const auto later = [&] (double q) { return (q - d) / kSound; };
    if (! point && ! folded)
    {
        double nearest = 1.0e9;
        for (int i = 0; i < 4; ++i)
        {
            const double e = g.edges[i] - (i == 3 && s.angled ? kLeanEdge : 0.0), q = std::hypot (e, d);
            nearest = std::min (nearest, e);
            echo (Echo::Path::edge, later (e + q), -0.125 * d / q);
        }
        const double hole = 1.08 * a, q = std::hypot (hole, d);
        echo (Echo::Path::edge, later (hole + q), (box.frontLoaded ? 0.04 : 0.16) * d / q);
        for (int i = 0; i < g.numOthers; ++i)
        {
            const double to = std::hypot (g.others[i], d);
            // They stand to the side of the microphone, which hears less of them than of its own
            // driver, and they lack much of the lift that one gets at low frequencies: half of it in dB,
            // because their wave fronts are curved as well.
            const double heard = std::max (0.1, std::abs (pressure + gradient * d / to));
            Echo& e = echo (Echo::Path::driver, later (to), heard * spreads (to));
            e.side = g.others[i] / to; e.corner = kDriversAlike;
            e.lift = square (gradient * d / to * mic.proximity * kSound / (kTau * to) / heard);
        }
        if (box.box == Box::open && ! source.construction)
        {
            const double round = 2.0 * box.depth / 1000.0 + std::hypot (nearest, d);
            echo (Echo::Path::back, later (round), -box.openness * spreads (round)).corner = 1000.0;
        }
        if (box.box == Box::vented)
        {
            const double to = std::hypot (box.rearPort ? box.depth / 1000.0 + g.driverHeight : 0.8 * g.driverHeight, d);
            echo (Echo::Path::port, later (to), source.count * spreads (to)).corner = 400.0;
        }
    }
    if (folded) echo (Echo::Path::fold, box.pathLength / kSound, 1.0);
    if (source.construction)
        for (int i = 0; i < source.construction->numLate; ++i)
        {
            // Farther away the microphone hears more of the cabinet and less of the cone, and the
            // way round changes as it moves: the comb moves with it.
            const Late& l = source.construction->late[i];
            const double beside = std::max (0.05, (l.fromFront ? l.metres : 0.3) - p.across), to = std::hypot (beside, d);
            echo (Echo::Path::late, later (to) + (l.fromFront ? 0.0 : l.metres / kSound), l.share * std::min (1.6, std::sqrt (2.0 * d / (d + 0.08))));
        }
    if (cap != nullptr && cap->basket > 0.0) echo (Echo::Path::basket, 0.001 * cap->basketMs, p.close * cap->basket);
    if (! point)
    {
        // The rim answers with a delay, and off the centre the microphone is closer to it.
        const double rim = a / kConeWave;
        echo (Echo::Path::rim, rim + (std::hypot (d, a - p.across) - reach) / kSound, kRim);
        echo (Echo::Path::rimOnAxis, rim, kRim);
    }
    if (s.reflections > 0.0)
    {
        const double y = g.driverHeight + (point ? 0.0 : 0.05), depth = point ? 0.0 : box.depth / 1000.0; // the box stands on feet
        const double aside[4] { 2.0 * y, 2.0 * (Room::height - y), 2.0 * Room::cabinetFromWall, 2.0 * (Room::width - Room::cabinetFromWall) };
        for (int i = 0; i < 5; ++i)
        {
            const double to = i < 4 ? std::hypot (aside[i], d) : d + 2.0 * (Room::length - Room::behind - depth - d);
            const double heard = std::abs (pressure + gradient * (i < 4 ? d / to : -1.0));
            echo (Echo::Path::wall, later (to), 2.0 * s.reflections * Room::reflects[i] * std::sqrt ((double) source.count) * heard * spreads (to)).corner = Room::upTo[i];
        }
    }
    horn_ = ! point && box.hornFrom > 0.0 && s.horn > -30.0;
    p.hornSide = 0.0;
    if (horn_)
    {
        const double to = std::hypot (box.hornAt, d), aside = std::atan2 (box.hornAt, d), degrees = aside * 360.0 / kTau;
        const double beam = std::max (-20.0, -6.0 * square (degrees / 45.0)); // -6 dB at 45 degrees
        echo (Echo::Path::horn, later (to), box.hornSign * std::sqrt ((double) source.count) * spreads (to) * dsp::dbToGain (s.horn + beam));
        p.hornSide = size * std::sin (std::min (1.4, 0.7 * aside));
    }
}

void Builder::respond (int run) noexcept
{
    const Place& p = place_;
    const Source& source = *p.source;
    const Microphone& mic = *p.microphone;
    const Cabinet& box = source.box;
    const size_t first = (size_t) (run * kRun);
    const int n = std::min (kRun, grid_->bins - run * kRun);
    const double* hz = grid_->hz.data() + first; const double* logHz = grid_->logHz.data() + first;
    const float* active = source.active.data() + first; const float* disc = source.disc.data() + first;
    constexpr double wave = kTau / kSound;

    // Arrivals, against the direct sound.
    double re[kRun], im[kRun];
    double edgeRe[kRun] {}, edgeIm[kRun] {}, sumRe[kRun], sumIm[kRun] {}, wallRe[kRun], wallIm[kRun] {}, portRe[kRun] {}, portIm[kRun] {};
    double foldRe[kRun] {}, foldIm[kRun] {}, hornRe[kRun] {}, hornIm[kRun] {}, rim[kRun], rimOnAxis[kRun], lateRe[kRun] {}, lateIm[kRun] {}, basketRe[kRun], basketIm[kRun] {};
    std::fill_n (basketRe, kRun, 1.0);
    std::fill_n (sumRe, kRun, 1.0); std::fill_n (wallRe, kRun, 1.0); std::fill_n (rim, kRun, 1.0); std::fill_n (rimOnAxis, kRun, 1.0);
    for (int k = 0; k < numEchoes_; ++k)
    {
        const Echo& e = echoes_[(size_t) k];
        const double g = e.gain;
        turn (e, run, re, im);
        const auto throughLowPass = [&] (double* toRe, double* toIm) // times g / (1 + j f / corner)
        {
            for (int i = 0; i < n; ++i)
            {
                const double x = hz[i] / e.corner, c = g / (1.0 + x * x);
                toRe[i] += c * (re[i] + x * im[i]); toIm[i] += c * (im[i] - x * re[i]);
            }
        };
        switch (e.path)
        {
            case Echo::Path::edge:      for (int i = 0; i < n; ++i) { edgeRe[i] += g * re[i]; edgeIm[i] += g * im[i]; } break;
            case Echo::Path::wall:      throughLowPass (wallRe, wallIm); break;
            case Echo::Path::port:      throughLowPass (portRe, portIm); break;
            case Echo::Path::fold:      std::copy_n (re, n, foldRe); std::copy_n (im, n, foldIm); break;
            case Echo::Path::horn:      for (int i = 0; i < n; ++i) { hornRe[i] = g * re[i]; hornIm[i] = g * im[i]; } break;
            case Echo::Path::rim:       for (int i = 0; i < n; ++i) rim[i] = 1.0 + g * g + 2.0 * g * re[i]; break;       // |1 + g exp (-j w t)|^2
            case Echo::Path::late:      for (int i = 0; i < n; ++i) { lateRe[i] += g * re[i]; lateIm[i] += g * im[i]; } break;
            case Echo::Path::basket:    for (int i = 0; i < n; ++i) { basketRe[i] += g * re[i]; basketIm[i] += g * im[i]; } break;
            case Echo::Path::rimOnAxis: for (int i = 0; i < n; ++i) rimOnAxis[i] = 1.0 + g * g + 2.0 * g * re[i]; break;
            case Echo::Path::driver:
                for (int i = 0; i < n; ++i)
                {
                    const double x = hz[i] / e.corner, square1 = 1.0 / (hz[i] * hz[i]), lift = (1.0 + e.lift * square1) / (1.0 + p.gradient * p.normal * square1);
                    const double c = g * std::sqrt (std::sqrt (lift) * disc_->soft (wave * hz[i] * active[i] * e.side, 0.1)) / (1.0 + x * x);
                    sumRe[i] += c * (re[i] + x * im[i]); sumIm[i] += c * (im[i] - x * re[i]);
                }
                break;
            case Echo::Path::back: // round the box, through a second-order low-pass
                for (int i = 0; i < n; ++i)
                {
                    const double x = hz[i] / e.corner, c = g / square (1.0 + x * x), lr = 1.0 - x * x, li = -2.0 * x;
                    sumRe[i] += c * (lr * re[i] - li * im[i]); sumIm[i] += c * (lr * im[i] + li * re[i]);
                }
                break;
        }
    }

    const LowEnd low = source.lowEnd (p.damping);
    if (! source.isPoint && box.box == Box::folded)
        for (int i = 0; i < n; ++i)
        {
            // The mouth of the horn, late by its length, and a faint direct sound; both reach the walls.
            const double x = hz[i] / box.pathFrom, y = hz[i] / box.pathTo, z = hz[i] / 350.0;
            const Complex mouth = -x * x / Complex (1.0 - x * x, x / 0.8) / Complex (1.0, y) * Complex (foldRe[i], foldIm[i]);
            const LowEnd::Flow flow = low.at (hz[i]);
            const Complex all = Complex (flow.coneRe, flow.coneIm) * (mouth + 0.32 * Complex (0.0, z) / Complex (1.0, z)) * Complex (wallRe[i], wallIm[i]);
            sumRe_[first + (size_t) i] = all.real(); sumIm_[first + (size_t) i] = all.imag();
        }
    else
        for (int i = 0; i < n; ++i)
        {
            const LowEnd::Flow flow = low.at (hz[i]);
            const double r = sumRe[i] + wallRe[i] - 1.0 + disc[i] * edgeRe[i], m = sumIm[i] + wallIm[i] + disc[i] * edgeIm[i]; // the direct sound counts once
            sumRe_[first + (size_t) i] = flow.coneRe * r - flow.coneIm * m + flow.portRe * portRe[i] - flow.portIm * portIm[i];
            sumIm_[first + (size_t) i] = flow.coneRe * m + flow.coneIm * r + flow.portRe * portIm[i] + flow.portIm * portRe[i];
        }

    // The construction: what it does to the cone, and what it sends after it.
    if (source.construction)
    {
        const float* dr = source.directRe.data() + first; const float* di = source.directIm.data() + first; const float* br = source.behindRe.data() + first; const float* bi = source.behindIm.data() + first;
        double* r = sumRe_.data() + first; double* m = sumIm_.data() + first;
        for (int i = 0; i < n; ++i)
        {
            const double x = r[i], y = m[i], tr = dr[i] + br[i] * lateRe[i] - bi[i] * lateIm[i], ti = di[i] + br[i] * lateIm[i] + bi[i] * lateRe[i];
            r[i] = x * tr - y * ti; m[i] = x * ti + y * tr;
        }
    }
    const Capsule* cap = p.capsule;
    double gain40[4] {};
    if (cap != nullptr)
    {
        double* r = sumRe_.data() + first; double* m = sumIm_.data() + first;
        for (int i = 0; i < n; ++i) { const double x = r[i], y = m[i]; r[i] = x * basketRe[i] - y * basketIm[i]; m[i] = x * basketIm[i] + y * basketRe[i]; }
        const float db[4] { cap->low.db, cap->chest.db, cap->presence.db, cap->air.db };
        for (int j = 0; j < 4; ++j) gain40[j] = std::pow (10.0, p.close * db[j] / 40.0);
    }

    // Magnitudes that become minimum phase.
    const auto aside = [&] (double k, double side) // squared loss of a microphone that is not turned to the sound
    {
        const double x = k * side;
        if (mic.ribbon > 0.0) return x < 1.0e-6 ? 1.0 : std::max (0.0025, square (std::sin (x) / x));
        return mic.diaphragm > 0.0 ? disc_->soft (x, 0.18) : 1.0;
    };
    const double d = p.distance, d2 = d * d, r2 = d2 + square (p.across);
    int segment = 0;
    for (int i = 0; i < n; ++i)
    {
        const double k = wave * hz[i], perHz2 = 1.0 / (hz[i] * hz[i]);
        double colour = curve_.at (logHz[i], segment);
        if (p.colour != nullptr) colour += kNeperPerDb * p.colour (hz[i], p.setting);
        if (cap != nullptr)
        {
            const double x = square (hz[i] / 5000.0);
            colour += 0.5 * std::log (peakPower (hz[i], cap->low.hz, cap->low.q, gain40[0]) * peakPower (hz[i], cap->chest.hz, cap->chest.q, gain40[1])
                                      * peakPower (hz[i], cap->presence.hz, cap->presence.q, gain40[2]) * peakPower (hz[i], cap->air.hz, cap->air.q, gain40[3]))
                    - kNeperPerDb * p.shy * x / (1.0 + x);
        }
        const double published = 1.0 + p.publishedGradient * perHz2;
        double power = (p.omni + p.gradient * perHz2) * p.normal / published * aside (k, p.side);
        if (! source.isPoint)
        {
            // Near field of a disc that shrinks with the frequency, and its edge towards the rim.
            const double a = active[i], a2 = a * a, beyond = a2 / (std::sqrt (d2 + a2) + d);
            const double close = 4.0 * d * std::sin (0.5 * k * beyond) / (k * a2);
            power *= square (close) * (d2 + a2) / (r2 + a2) * disc_->soft (k * a * p.sine, 0.1) * rim[i] / rimOnAxis[i];
        }
        log_[first + (size_t) i] = std::max (kQuietest, 0.5 * std::log (std::max (power, 1.0e-30)) + source.fixedLog[first + (size_t) i] + colour);
        if (horn_)
        {
            // Second-order high-pass at the crossover, low-pass at 16 kHz.
            const double x = hz[i] / box.hornFrom, y = hz[i] / 16000.0;
            const Complex h = -x * x / Complex (1.0 - x * x, 1.414 * x) / Complex (1.0 - y * y, 1.414 * y) * Complex (hornRe[i], hornIm[i]);
            hornRe_[first + (size_t) i] = h.real(); hornIm_[first + (size_t) i] = h.imag();
            hornLog_[first + (size_t) i] = std::max (kQuietest, 0.5 * std::log (aside (k, p.hornSide) / published) + colour);
        }
    }
}

// Magnitude with its minimum phase, times the arrivals.
void Builder::gather (bool horn, int from, int to, double late) noexcept
{
    const double* log = magnitude (horn).data(); const double* fr = (horn ? hornRe_ : sumRe_).data(); const double* fi = (horn ? hornIm_ : sumIm_).data();
    for (int i = from; i < to; ++i)
    {
        const double g = std::exp (log[i]), a = phase_[(size_t) i] - kTau * grid_->step * i * late;
        const double c = g * std::cos (a), s = g * std::sin (a);
        const double re = c * fr[i] - s * fi[i], im = c * fi[i] + s * fr[i];
        if (horn) { outRe_[(size_t) i] += re; outIm_[(size_t) i] += im; }
        else      { outRe_[(size_t) i] = re;  outIm_[(size_t) i] = im; }
    }
}

// Cuts the response to its length and measures it at the centres of the bands.
void Builder::cut (Part& part, int buffer, int run) noexcept
{
    constexpr int lanes = kCentres + 1;
    if (run == 0)
        for (int k = 0; k < lanes; ++k) { phaseRe_[k] = 1.0; phaseIm_[k] = 0.0; part.gainRe[k] = part.gainIm[k] = 0.0; }
    const double* even = bufferIm_[buffer].data(); const double* odd = bufferRe_[buffer].data();
    const double scale = 1.0 / fft_.half();
    for (int n = run * kRun; n < (run + 1) * kRun; ++n)
    {
        const double x = ((n & 1) != 0 ? odd : even)[n >> 1] * scale * fade_[(size_t) n];
        part.samples[(size_t) n] = (float) x;
        for (int k = 0; k < lanes; ++k)
        {
            const double re = phaseRe_[k], im = phaseIm_[k];
            part.gainRe[k] += x * re; part.gainIm[k] += x * im;
            phaseRe_[k] = re * spinRe_[k] - im * spinIm_[k]; phaseIm_[k] = re * spinIm_[k] + im * spinRe_[k];
        }
    }
    if ((run + 1) * kRun < length_) return;
    double sum = 0.0;
    for (int k = 0; k < kCentres; ++k) sum += square (part.gainRe[k]) + square (part.gainIm[k]);
    part.level = std::max (std::sqrt (sum / kCentres), 1.0e-12);
    part.valid = true;
}

// --- all microphones together ------------------------------------------------------------
// Every response is brought to the same loudness, then the driver types are added, then
// the microphones, and the sum is levelled each time. All of this is known from the
// gains at the centres of the bands before a single sample is added.
void Builder::weigh() noexcept
{
    double re[2][kCentres] {}, im[2][kCentres] {}, own[2] { 1.0, 1.0 };
    const auto level = [] (const double* r, const double* i)
    {
        double sum = 0.0;
        for (int k = 0; k < kCentres; ++k) sum += r[k] * r[k] + i[k] * i[k];
        return std::max (std::sqrt (sum / kCentres), kLeastSum);
    };
    const int heard = scene_.second ? 2 : 1;
    for (int m = 0; m < heard; ++m)
    {
        for (int i = 2 * m; i < 2 * m + scene_.drivers; ++i)
        {
            const Part& p = parts_[(size_t) i];
            const double w = 1.0 / (p.level * scene_.drivers);
            for (int k = 0; k < kCentres; ++k) { re[m][k] += w * p.gainRe[k]; im[m][k] += w * p.gainIm[k]; }
        }
        own[m] = level (re[m], im[m]);
    }
    const double blend = scene_.second ? scene_.blend : 0.0, spread = scene_.second ? scene_.spread : 0.0;
    const double share[2] { (1.0 - blend) / own[0], (scene_.invert ? -blend : blend) / own[1] };
    double sumRe[kCentres], sumIm[kCentres];
    for (int k = 0; k < kCentres; ++k) { sumRe[k] = share[0] * re[0][k] + share[1] * re[1][k]; sumIm[k] = share[0] * im[0][k] + share[1] * im[1][k]; }
    const double all = level (sumRe, sumIm);

    // Spread moves the microphones apart the way a balance control does: what one side
    // loses the other one gains, so both sides added are always the same.
    for (int i = 0; i < Scene::kParts; ++i)
    {
        const int m = i / 2;
        const double w = scene_.uses (i) ? share[m] / (all * parts_[(size_t) i].level * scene_.drivers) : 0.0;
        weight_[0][i] = w * (m == 0 ? 1.0 + spread : 1.0 - spread);
        weight_[1][i] = w * (m == 0 ? 1.0 - spread : 1.0 + spread);
    }
    // Louder in all makes room for the room: together they are as loud as before.
    roomGain_ = scene_.room;
    if (roomGain_ > 0.0) for (auto& side : weight_) for (double& w : side) w /= std::sqrt (1.0 + roomGain_ * roomGain_);
    roomGain_ /= std::sqrt (1.0 + roomGain_ * roomGain_);
    for (auto& side : weight_) for (double& w : side) w *= scene_.trim;
    roomGain_ *= scene_.trim;
    target_->wide = scene_.wide();
}

// One partition of one side.
void Builder::store (int item) noexcept
{
    const int partitions = length_ / block_, side = item / partitions, p = item % partitions;
    std::fill (piece_.begin(), piece_.end(), 0.0f);
    for (int i = 0; i < Scene::kParts; ++i)
    {
        if (! scene_.uses (i)) continue;
        const float w = (float) weight_[side][i]; const float* from = parts_[(size_t) i].samples.data() + p * block_;
        for (int n = 0; n < block_; ++n) piece_[(size_t) n] += w * from[n];
    }
    if (roomGain_ > 0.0)
    {
        const float w = (float) roomGain_; const float* from = room_[side].data() + p * block_;
        for (int n = 0; n < block_; ++n) piece_[(size_t) n] += w * from[n];
    }
    writer_.write (*target_, side, p, piece_.data());
}
} // namespace mr::cab
