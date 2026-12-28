#include "Springs.h"

namespace mr::reverb
{
namespace
{
// b (1 - b^2) / sqrt (1 + b^2) and its slope. The slope is 0 at the transition.
double bend (double b) noexcept      { return b * (1.0 - b * b) / std::sqrt (1.0 + b * b); }
double bendSlope (double b) noexcept { const double d = 1.0 + b * b, s = std::sqrt (d); return (1.0 - 3.0 * b * b) / s - b * b * (1.0 - b * b) / (d * s); }
const double kTop = std::sqrt ((std::sqrt (17.0) - 3.0) / 4.0);

double sectionDelay (double radius, double angle, double w) noexcept
{
    const auto half = [&] (double a) { return (1.0 - radius * radius) / (1.0 + radius * radius - 2.0 * radius * std::cos (w - a)); };
    return half (angle) + half (-angle);
}
constexpr double kLowest = 2400.0, kStep = 100.0;   // of the table of fits
constexpr int kRows = 36;
} // namespace

double coilDelay (double x) noexcept
{
    const double want = std::clamp (x, 0.0, 0.9999) * bend (kTop);
    double lo = 0.0, hi = kTop;
    for (int i = 0; i < 50; ++i) { const double m = 0.5 * (lo + hi); (bend (m) < want ? lo : hi) = m; }
    return 1.0 / bendSlope (0.5 * (lo + hi));
}

double CoilFit::delay (double w) const noexcept { return plain + sections * sectionDelay (radius, angle, w); }

void SpringBank::prepare (double fs, double longest, int most, bool exactTransition)
{
    fs_ = fs; most_ = std::min (most, kMost);
    // Halve the rate until it is as close above 11 kHz as it gets.
    stages_ = 0;
    while (stages_ < kStages - 1 && fs / (double) (2 << stages_) >= 11000.0) ++stages_;
    inner_ = fs / (double) (1 << stages_);

    int size = 64;
    while (size < (int) (longest * inner_) + 64) size <<= 1;
    mask_ = (uint32_t) size - 1;
    for (auto& s : springs_) for (auto& w : s.way) w.line.assign ((size_t) size, 0.0f);

    // Least squares of plain delay and number of sections for every pole radius, up to
    // 0.9 of the transition; the best radius wins. Both scale with the delay of the coil.
    table_.assign (kRows, {});
    std::vector<double> x, want;
    for (double q = 0.04; q <= 0.901; q += 0.02) { x.push_back (q); want.push_back (coilDelay (q)); }
    for (int row = 0; row < kRows; ++row)
    {
        const double hz = kLowest + kStep * row, angle = 2.0 * kPi * std::min (hz / inner_, 0.485);
        double least = 1.0e30;
        for (double radius = 0.40; radius < 0.90; radius += 0.01)
        {
            double n = 0, sg = 0, sgg = 0, st = 0, sgt = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double w = 2.0 * kPi * hz * x[i] / inner_;
                if (w > 0.96 * kPi) continue;
                const double g = sectionDelay (radius, angle, w);
                ++n; sg += g; sgg += g * g; st += want[i]; sgt += g * want[i];
            }
            const double sections = (n * sgt - sg * st) / (n * sgg - sg * sg);
            // The delay at low frequencies is what one hears as time between repeats: exact.
            const double plain = 1.0 - sections * sectionDelay (radius, angle, 0.0);
            if (sections <= 0.0 || plain < 0.05) continue;
            if (exactTransition)
            {
                // Close to half the inner rate a pole and its mirror image melt into one hump.
                double slowest = 0.0, at = 0.0;
                for (double w = 0.7 * angle; w < kPi; w += 0.01) if (const double g = sectionDelay (radius, angle, w); g > slowest) { slowest = g; at = w; }
                if (std::abs (at / angle - 1.0) > 0.04) continue;
            }
            double e = 0.0;
            for (size_t i = 0; i < x.size(); ++i) { const double w = 2.0 * kPi * hz * x[i] / inner_; if (w <= 0.96 * kPi) { const double d = plain + sections * sectionDelay (radius, angle, w) - want[i]; e += d * d; } }
            if (e < least) { least = e; table_[(size_t) row] = { radius, sections, plain }; }
        }
    }

    // How long the way down and up again takes at low frequencies.
    clear();
    {
        const double w = 2.0 * kPi * 400.0 / fs;
        double re = 0.0, im = 0.0;
        std::array<float, 32> block {};
        const int n = 1 << stages_;
        for (int t = 0; t < 8192; t += n)
        {
            block.fill (0.0f);
            if (t == 0) block[0] = 1.0f;
            up (0, down (block.data()), block.data());
            for (int i = 0; i < n; ++i) { re += block[(size_t) i] * std::cos (w * (t + i)); im -= block[(size_t) i] * std::sin (w * (t + i)); }
        }
        ahead_ = (int) std::lround ((-std::atan2 (im, re) / w + n) / n); // plus the block it is gathered in
    }
    clear();
}

double SpringBank::down (const float* x) noexcept
{
    std::array<double, 32> v {};
    const int n = 1 << stages_;
    for (int i = 0; i < n; ++i) v[(size_t) i] = x[i];
    for (int s = stages_ - 1; s >= 0; --s)
    {
        const int m = 1 << s; // pairs become single samples
        for (int i = 0; i < m; ++i)
            v[(size_t) i] = s == 0 ? sharp_[kMost].down (v[2 * (size_t) i], v[2 * (size_t) i + 1]) : soft_[kMost][(size_t) s].down (v[2 * (size_t) i], v[2 * (size_t) i + 1]);
    }
    return v[0];
}

void SpringBank::up (int channel, double y, float* x) noexcept
{
    std::array<double, 32> v {}, w {};
    v[0] = y;
    for (int s = 0; s < stages_; ++s)
    {
        for (size_t i = 0; i < (size_t) 1 << s; ++i)
            if (s == 0) sharp_[(size_t) channel].up (v[i], w[2 * i], w[2 * i + 1]); else soft_[(size_t) channel][(size_t) s].up (v[i], w[2 * i], w[2 * i + 1]);
        v = w;
    }
    for (int i = 0; i < 1 << stages_; ++i) x[i] = (float) v[(size_t) i];
}

void SpringBank::clear() noexcept
{
    for (auto& s : springs_) for (auto& w : s.way) { std::fill (w.line.begin(), w.line.end(), 0.0f); w.x1 = w.z1 = w.z2 = 0.0; w.back = 0.0f; }
    for (auto& r : z1_) for (float& v : r) v = 0.0f;
    for (auto& r : z2_) for (float& v : r) v = 0.0f;
    for (float& v : hand_) v = 0.0f;
    for (auto& h : sharp_) h.reset();
    for (auto& c : soft_) for (auto& h : c) h.reset();
    gather_.fill (0.0f);
    for (auto& p : play_) p.fill (0.0f);
    filled_ = 0; at_ = 0;
}

CoilFit SpringBank::fitTo (const Coil& coil) const noexcept
{
    const double place = std::clamp ((coil.transition - kLowest) / kStep, 0.0, (double) kRows - 1.001);
    const auto& row = table_[(size_t) std::lround (place)];
    const double samples = coil.seconds * inner_;
    CoilFit f;
    f.radius = row[0];
    f.angle = 2.0 * kPi * std::min (coil.transition / inner_, 0.485);
    f.sections = std::max (1, (int) std::lround (row[1] * samples));
    f.plain = std::max (4.0, samples - f.sections * sectionDelay (f.radius, f.angle, 0.0));
    return f;
}

void SpringBank::set (const Coil* coils, int count) noexcept
{
    count_ = std::min (count, most_);
    for (int i = 0; i < count_; ++i) { auto& s = springs_[(size_t) i]; s.coil = coils[i]; s.fit = fitTo (coils[i]); s.offset = s.offsetStep = 0.0; }
    arrange();
    for (int i = 0; i < count_; ++i) shelves (springs_[(size_t) i]);
    coefficients();
    settle();
}

// Hands out lanes: the shortest number of steps for which all chains find room.
void SpringBank::arrange() noexcept
{
    for (steps_ = 8; steps_ < kSteps; ++steps_)
    {
        int lanes = 0;
        for (int i = 0; i < count_; ++i) lanes += 2 * ((springs_[(size_t) i].fit.sections + steps_ - 1) / steps_);
        if (lanes <= kLanes) break;
    }
    int lane = 0;
    for (int i = 0; i < count_; ++i)
    {
        auto& s = springs_[(size_t) i];
        s.lanes = (s.fit.sections + steps_ - 1) / steps_;
        for (int d = 0; d < 2; ++d) { s.firstLane[d] = lane; lane += s.lanes; }
        // One sample per hand-over is part of the delay.
        s.plain = std::max (2, (int) std::lround (s.fit.plain) - (s.lanes - 1));
        // Eight places along the wire that send a little back, with a pattern of their own.
        dsp::Noise noise (0xC011u + 77u * (uint32_t) i);
        for (size_t k = 0; k < 8; ++k)
        {
            s.place[k] = std::clamp ((int) ((k + 0.5 + 0.35 * noise.next()) / 8.0 * (s.plain - 2)) + 1, 1, s.plain - 1);
            const double sine = (0.04 + 0.02 * noise.next()) * (noise.next() < 0.0 ? -1.0 : 1.0);
            s.turnS[k] = (float) sine; s.turnC[k] = (float) std::sqrt (1.0 - sine * sine);
        }
    }
}

void SpringBank::decay (int spring, double seconds, double low, double high) noexcept
{
    auto& s = springs_[(size_t) spring];
    s.seconds = seconds; s.low = low; s.high = high;
    shelves (s);
    coefficients();
}
void SpringBank::decay (double seconds, double low, double high) noexcept
{
    for (int i = 0; i < count_; ++i) { auto& s = springs_[(size_t) i]; s.seconds = seconds; s.low = low; s.high = high; shelves (s); }
    coefficients();
}

// Coefficients of all lanes. Where a lane has fewer sections than steps it passes on.
void SpringBank::coefficients() noexcept
{
    std::array<int, kLanes> length {};
    std::array<int, kLanes> owner {}; owner.fill (-1);
    for (int i = 0; i < count_; ++i)
    {
        const auto& x = springs_[(size_t) i];
        for (int first : x.firstLane) for (int k = 0; k < x.lanes; ++k)
        {
            length[(size_t) (first + k)] = x.fit.sections / x.lanes + (k < x.fit.sections % x.lanes ? 1 : 0);
            owner[(size_t) (first + k)] = i;
        }
    }
    runs_ = 0;
    for (int from = 0; from < steps_ && runs_ <= kLanes;)
    {
        int to = steps_;
        for (int l : length) if (l > from) to = std::min (to, l);
        const auto r = (size_t) runs_++;
        run_[r] = { from, to };
        for (size_t l = 0; l < kLanes; ++l)
        {
            float* const c[5] { goal_[r][0], goal_[r][1], goal_[r][2], goal_[r][3], goal_[r][4] };
            if (length[l] <= from || owner[l] < 0) { c[0][l] = 1.0f; c[1][l] = c[2][l] = c[3][l] = c[4][l] = 0.0f; continue; }
            const auto& x = springs_[(size_t) owner[l]];
            const double g = std::pow (10.0, -3.0 / (std::max (x.seconds, 0.02) * inner_)), p = x.fit.radius, k = -2.0 * p * std::cos (x.fit.angle);
            c[0][l] = (float) (p * p); c[1][l] = (float) (k * g); c[2][l] = (float) (g * g); c[3][l] = (float) (k * g); c[4][l] = (float) (p * p * g * g);
        }
        from = to;
    }
    steps_ = runs_ > 0 ? run_[(size_t) runs_ - 1].to : steps_;

    // On the way from one set of stable second-order sections to another, straight in
    // the coefficients, every one in between is stable as well.
    left_ = std::max (1, (int) (0.020 * inner_));
    const double part = 1.0 / left_;
    for (int r = 0; r < runs_; ++r) for (int c = 0; c < 5; ++c) for (int l = 0; l < kLanes; ++l) step_[r][c][l] = (goal_[r][c][l] - c_[r][c][l]) * (float) part;
    for (int i = 0; i < count_; ++i)
    {
        auto& s = springs_[(size_t) i];
        const auto now = s.loss.all(), goal = s.goal.all(), step = s.step.all();
        for (size_t k = 0; k < now.size(); ++k) *step[k] = (*goal[k] - *now[k]) * part;
    }
}

void SpringBank::settle() noexcept
{
    left_ = 0;
    for (int r = 0; r < runs_; ++r) for (int c = 0; c < 5; ++c) for (int l = 0; l < kLanes; ++l) c_[r][c][l] = goal_[r][c][l];
    for (int i = 0; i < count_; ++i) springs_[(size_t) i].loss = springs_[(size_t) i].goal;
}

void SpringBank::glide() noexcept
{
    if (--left_ == 0) { settle(); return; }
    for (int r = 0; r < runs_; ++r) for (int c = 0; c < 5; ++c) for (int l = 0; l < kLanes; ++l) c_[r][c][l] += step_[r][c][l];
    for (int i = 0; i < count_; ++i)
    {
        auto& s = springs_[(size_t) i];
        const auto now = s.loss.all(), step = s.step.all();
        for (size_t k = 0; k < now.size(); ++k) *now[k] += *step[k];
    }
}

// The even part of the loss is in delay and all-passes. What is left: a first-order
// shelf for the bass, and a second-order one for the treble, whose corner and depth are
// searched so that 60 tau (1 / T(f) - 1 / T) is met between 1 kHz and 0.9 of the transition.
// A steep shelf has a hump beside its slope. Nowhere up to half the inner rate may that
// give back more than a tenth of what the wire takes, or the spring would ring by itself.
void SpringBank::shelves (Spring& s) noexcept
{
    Shelves q;
    q.g = std::pow (10.0, -3.0 * s.plain / (std::max (s.seconds, 0.02) * inner_));
    const double low = 60.0 * s.coil.seconds / s.seconds * (1.0 - 1.0 / s.low);
    if (std::abs (low) > 1.0e-6)
    {
        const double k = std::tan (kPi * 300.0 / inner_), r = std::pow (10.0, low / 40.0), a0 = 1.0 + k / r;
        q.l0 = (1.0 + k * r) / a0; q.l1 = (k * r - 1.0) / a0; q.m1 = (k / r - 1.0) / a0;
    }
    const double steep = 1.0 / s.high - 1.0;
    if (std::abs (steep) > 1.0e-3)
    {
        // Twelve places where the loss is wanted, and 24 over the whole band where the
        // shelf must not give back more than a tenth of what a pass loses without it.
        struct Place { double cosine, want, weight; };
        std::array<Place, 12> fit {};
        std::array<Place, 24> all {};
        const auto delay = [&] (double hz) { return s.fit.delay (2.0 * kPi * hz / inner_); };
        const double top = std::min (0.9 * s.coil.transition, 0.46 * inner_);
        for (size_t i = 0; i < fit.size(); ++i)
        {
            const double hz = 800.0 + (top - 800.0) * (double) i / (double) (fit.size() - 1), part = hz / 4000.0, samples = delay (hz);
            fit[i] = { std::cos (2.0 * kPi * hz / inner_), 60.0 * samples / inner_ / s.seconds * steep * part * part * part * part, 1.0 / (samples * samples) };
        }
        for (size_t i = 0; i < all.size(); ++i)
        {
            const double hz = inner_ * 0.5 * ((double) i + 0.5) / (double) all.size();
            all[i] = { std::cos (2.0 * kPi * hz / inner_), std::pow (10.0, 0.1 * 0.1 * 60.0 * delay (hz) / inner_ / s.seconds), 0.0 };
        }
        struct Section
        {
            double b0, b1, b2, a1, a2;
            Section (double c, double sine, double slope, double db) noexcept
            {
                const double a = sine / (2.0 * slope), g = std::pow (10.0, -db / 40.0), r = 2.0 * std::sqrt (g) * a, a0 = (g + 1.0) - (g - 1.0) * c + r;
                b0 = g * ((g + 1.0) + (g - 1.0) * c + r) / a0; b1 = -2.0 * g * ((g - 1.0) + (g + 1.0) * c) / a0; b2 = g * ((g + 1.0) + (g - 1.0) * c - r) / a0;
                a1 = 2.0 * ((g - 1.0) - (g + 1.0) * c) / a0; a2 = ((g + 1.0) - (g - 1.0) * c - r) / a0;
            }
            double power (double c) const noexcept // at the frequency with this cosine
            {
                const double c2 = 2.0 * (2.0 * c * c - 1.0);
                return (b0 * b0 + b1 * b1 + b2 * b2 + 2.0 * (b0 + b2) * b1 * c + b0 * b2 * c2) / (1.0 + a1 * a1 + a2 * a2 + 2.0 * (1.0 + a2) * a1 * c + a2 * c2);
            }
            double loss (double c) const noexcept { return -10.0 * std::log10 (std::max (power (c), 1.0e-12)); }
        };
        double least = 1.0e30;
        for (double corner = 0.55; corner < 1.06; corner += 0.05) for (double slope : { 0.5, 0.7, 0.9 })
        {
            // Depth by one step of secant from the value wanted at the top.
            const double w = 2.0 * kPi * std::min (corner * s.coil.transition, 0.47 * inner_) / inner_, c = std::cos (w), sine = std::sin (w);
            double depth = fit.back().want * 1.3;
            for (int i = 0; i < 3; ++i)
            {
                const double got = Section (c, sine, slope, depth).loss (fit.back().cosine);
                if (std::abs (got) > 1.0e-6) depth *= fit.back().want / got;
                depth = std::clamp (depth, -40.0, 40.0);
            }
            const Section f (c, sine, slope, depth);
            if (std::any_of (all.begin(), all.end(), [&f] (const Place& p) { return f.power (p.cosine) > p.want; })) continue;
            double e = 0.0;
            for (const Place& p : fit) { const double d = f.loss (p.cosine) - p.want; e += d * d * p.weight; }
            if (e >= least) continue;
            least = e;
            q.b0 = f.b0; q.b1 = f.b1; q.b2 = f.b2; q.a1 = f.a1; q.a2 = f.a2;
        }
    }
    s.goal = q;
}

double SpringBank::shown (int spring, double hz) const noexcept
{
    const auto& s = springs_[(size_t) spring]; const auto& q = s.goal;
    const double w = 2.0 * kPi * std::min (hz, 0.95 * s.coil.transition) / inner_, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2.0 * w), s2 = std::sin (2.0 * w);
    const double tau = s.fit.delay (w) / inner_;
    const double shelf = std::hypot (q.b0 + q.b1 * c1 + q.b2 * c2, q.b1 * s1 + q.b2 * s2) / std::hypot (1.0 + q.a1 * c1 + q.a2 * c2, q.a1 * s1 + q.a2 * s2)
                         * std::hypot (q.l0 + q.l1 * c1, q.l1 * s1) / std::hypot (1.0 + q.m1 * c1, q.m1 * s1);
    return 60.0 * tau / (60.0 * tau / s.seconds - dsp::gainToDb (shelf));
}

void SpringBank::sway (int spring, double ms) noexcept
{
    auto& s = springs_[(size_t) spring];
    const double room = s.plain - 4.0, to = std::clamp (0.001 * ms * inner_, -room, room);
    s.offsetStep = (to - s.offset) * (double) (1 << stages_) / kGrid;
}

float SpringBank::lose (Way& w, const Shelves& q, float x) noexcept
{
    const double u = q.g * x, v = q.l0 * u + w.x1;
    w.x1 = q.l1 * u - q.m1 * v;
    const double y = q.b0 * v + w.z1;
    w.z1 = q.b1 * v - q.a1 * y + w.z2;
    w.z2 = q.b2 * v - q.a2 * y;
    return settled ((float) y);
}

// One step at the inner rate.
void SpringBank::tick (float drive) noexcept
{
    if (left_ > 0) glide();
    alignas (32) float x[kLanes];
    for (int l = 0; l < kLanes; ++l) x[l] = hand_[l];
    for (int i = 0; i < count_; ++i)
    {
        auto& s = springs_[(size_t) i];
        for (size_t d = 0; d < 2; ++d)
        {
            const float* const line = s.way[d].line.data();
            float y = line[(at_ - (uint32_t) s.plain) & mask_];
            if (s.offset != 0.0)
            {
                const double whole = std::floor (s.offset); const auto f = (float) (s.offset - whole);
                const uint32_t t = at_ - (uint32_t) (s.plain + (int) whole);
                const float a = line[(t + 1) & mask_], b = line[t & mask_], c = line[(t - 1) & mask_], e = line[(t - 2) & mask_];
                const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
                y = ((c3 * f + c2) * f + c1) * f + b;
            }
            x[s.firstLane[d]] = y;
        }
        s.offset += s.offsetStep;
        if (std::abs (s.offset) < 1.0e-7) s.offset = 0.0;
    }
    for (int r = 0; r < runs_; ++r)
    {
        const float* const __restrict b0 = c_[r][0]; const float* const __restrict b1 = c_[r][1]; const float* const __restrict b2 = c_[r][2];
        const float* const __restrict a1 = c_[r][3]; const float* const __restrict a2 = c_[r][4];
        for (int k = run_[(size_t) r].from; k < run_[(size_t) r].to; ++k)
        {
            float* const __restrict z1 = z1_[k]; float* const __restrict z2 = z2_[k];
            for (int l = 0; l < kLanes; ++l)
            {
                const float y = b0[l] * x[l] + z1[l];
                z1[l] = settled (b1[l] * x[l] - a1[l] * y + z2[l]);
                z2[l] = settled (b2[l] * x[l] - a2[l] * y);
                x[l] = y;
            }
        }
    }
    for (int l = kLanes - 1; l > 0; --l) hand_[l] = x[l - 1];
    for (int i = 0; i < count_; ++i)
    {
        auto& s = springs_[(size_t) i];
        const float there = lose (s.way[0], s.loss, x[s.firstLane[0] + s.lanes - 1]);
        const float home = lose (s.way[1], s.loss, x[s.firstLane[1] + s.lanes - 1]);
        out_[(size_t) i] = there;
        float* const forth = s.way[0].line.data(); float* const back = s.way[1].line.data();
        // Both ends are clamped: the wave comes back upside down.
        forth[at_ & mask_] = -home;
        // The driver sits a little way in, as far as the resamplers are late.
        forth[(at_ - (uint32_t) std::min (ahead_, s.plain - 2)) & mask_] += drive;
        back[at_ & mask_] = -there;
        if (scatter_)
            for (size_t k = 0; k < 8; ++k)
            {
                float& f = forth[(at_ - (uint32_t) s.place[k]) & mask_]; float& b = back[(at_ - (uint32_t) (s.plain - s.place[k])) & mask_];
                const float u = f, v = b;
                f = s.turnC[k] * u - s.turnS[k] * v; b = s.turnS[k] * u + s.turnC[k] * v;
            }
    }
    ++at_;
}

void SpringBank::process (float drive, float* pickup) noexcept
{
    const auto n = (size_t) filled_;
    for (int i = 0; i < count_; ++i) pickup[i] = play_[(size_t) i][n];
    gather_[n] = drive;
    if (++filled_ < 1 << stages_) return;
    filled_ = 0;
    tick ((float) down (gather_.data()));
    for (int i = 0; i < count_; ++i) up (i, out_[(size_t) i], play_[(size_t) i].data());
}

void HighPath::prepare (double fs, double longest) { fs_ = fs; line_.prepare ((int) (2.0 * longest * fs) + 16); clear(); }
void HighPath::clear() noexcept { line_.reset(); edge_.reset(); z_.fill (0.0); back_ = 0.0f; }
void HighPath::set (const Coil& coil, double decaySeconds) noexcept
{
    // Two thirds of the way of the bending wave; the all-passes add 1.3 ms at their corner.
    const double trip = 2.0 * coil.seconds * 2.0 / 3.0;
    length_ = std::clamp ((int) (trip * fs_), 8, line_.maxDelay());
    edge_.highpass (fs_, coil.transition, 0.9);
    const double t = std::tan (kPi * std::min (1.2 * coil.transition, 0.45 * fs_) / fs_);
    a_ = (1.0 - t) / (1.0 + t);
    gain_ = (float) std::pow (10.0, -3.0 * trip / std::max (decaySeconds, 0.05));
}
float HighPath::process (float x) noexcept
{
    const double y = line_.tap (length_ - 1);
    // Heard after half a round trip; the other half brings it back to the driver.
    const auto out = (float) line_.tap (length_ / 2);
    double v = edge_.process (x) + gain_ * y;
    for (double& z : z_) { const double w = z - a_ * v; z = settled ((float) (v + a_ * w)); v = w; }
    line_.push (v);
    return out;
}
} // namespace mr::reverb
