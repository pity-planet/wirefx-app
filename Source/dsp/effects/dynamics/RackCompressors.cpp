// Studio and bass compressors that are known by their published figures only.
#include "DynamicsDsp.h"
#include "Iron.h"

namespace mr::dynamics
{
namespace
{
constexpr double kFullScaleDbu = 12.0;      // digital full scale, peak of a sine

// --- true RMS, feed-forward ------------------------------------------------------------
class RmsVca final : public DynBlock
{
public:
    enum Param { threshold, ratio, output, knee, link, speed, mix };
    // 10 log10 (e) dB per time constant fall at the published 125 dB per second.
    static constexpr double kWindow = 4.342944819 / 125.0;
    explicit RmsVca (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        for (auto* g : { &threshold_, &slope_, &output_, &mix_ }) g->prepare (fs, 12.0);
        for (auto& r : rest_) r.set (fs, 12.0);
        for (auto& b : body_) b.peak (fs, 105.0, 0.7, kBodyDb);
        for (auto& b : back_) b.peak (fs, 360.0, 0.7, kBackDb);
        for (auto& s : snap_) s.set (fs, 2600.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        power_[0] = power_[1] = 0.0;
        for (auto& r : rest_) r.reset();
        for (auto& b : body_) b.reset();
        for (auto& b : back_) b.reset();
        for (auto& s : snap_) s.reset();
        for (auto* g : { &threshold_, &slope_, &output_, &mix_ }) g->snap();
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        double gr[2] {};
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x[2] { b.left[i], b.right[i] };
            for (int c = 0; c < 2; ++c) power_[c] += rate_ * (x[c] * x[c] - power_[c]);
            const double t = threshold_.next(), s = slope_.next(), wet = mix_.next(), o = output_.next() * wet;
            const double p[2] { linked_ ? 0.5 * (power_[0] + power_[1]) : power_[0], power_[1] };
            gr[0] = reduction (p[0], t, s);
            gr[1] = linked_ ? gr[0] : reduction (p[1], t, s);
            const double g0 = o * fromDb (-gr[0]), g1 = linked_ ? g0 : o * fromDb (-gr[1]);
            b.left[i] = toFloat (g0 * cell (0, x[0]) + (1.0 - wet) * x[0]); b.right[i] = toFloat (g1 * cell (1, x[1]) + (1.0 - wet) * x[1]);
        }
        show (std::max (gr[0], gr[1]));
    }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case threshold: threshold_.set (value (threshold)); break;
            case ratio:     slope_.set (value (ratio)); break;
            case output:    output_.set (dsp::dbToGain (value (output))); break;
            case knee:      wide_ = choice (knee) == 1 ? 10.0 : 0.0; break;
            case link:      linked_ = isOn (link); break;
            case speed:     rate_ = 1.0 - std::exp (-value (speed) / (kWindow * fs_)); break;
            case mix:       mix_.set (0.01 * value (mix)); break;
            default:        break;
        }
    }

private:
    // One half of the log-antilog cell carries the wave above zero, the other the wave below, and
    // no two halves are quite alike: even harmonics that keep their distance at every level.
    double cell (int c, double x) noexcept
    {
        const double y = back_[c].process (body_[c].process (x + kUneven * rest_[c].high (std::sqrt (x * x + 1.0e-5))));
        return kTrim * (y + kSnap * snap_[c].high (y));
    }
    static constexpr double kUneven = 0.034, kBodyDb = 1.9, kBackDb = -3.6, kSnap = 0.24, kTrim = 1.03;
    dsp::OnePole rest_[2], snap_[2];
    dsp::Biquad body_[2], back_[2];              // its thump and the room it makes above
    double reduction (double power, double t, double s) const noexcept
    {
        // Twice the mean square is the squared peak of a sine, which full scale is defined by.
        const double level = power > 1.0e-20 ? 0.5 * kDbPerNeper * std::log (2.0 * power) + kFullScaleDbu : -190.0;
        return kneeReduction (level, t, s, wide_);
    }
    double fs_ = 48000.0, power_[2] {}, rate_ = 0.001, wide_ = 0.0;
    bool linked_ = true;
    Glide threshold_, slope_, output_, mix_;
};

// --- peak detector with two ways back ------------------------------------------------------
class DualRelease final : public DynBlock
{
public:
    enum Param { threshold, ratio, attack, release, gain, output, link, mix };
    static constexpr double kFastMs = 60.0, kBuildMs = 120.0, kHalfSlope = 6.0;
    explicit DualRelease (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        for (auto& f : fast_) f.prepare (fs);
        build_ = 1.0 - std::exp (-1000.0 / (kBuildMs * fs));
        const int factor = factorFor (fs, 2);
        for (auto& o : over_) o.setFactor (factor);
        for (auto& d : dry_) d.prepare (factor);
        for (auto& e : edge_) e.set (fs, 3500.0);
        for (auto& f : floor_) f.lowShelf (fs, 170.0, 0.6, 1.5);
        for (auto* g : { &threshold_, &slope_, &gain_, &output_, &mix_ }) g->prepare (fs, 12.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (int c = 0; c < 2; ++c) { fast_[c].reset(); slow_[c] = 0.0; over_[c].reset(); dry_[c].reset(); edge_[c].reset(); floor_[c].reset(); }
        dryRuns_ = false;
        for (auto* g : { &threshold_, &slope_, &gain_, &output_, &mix_ }) g->snap();
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        double gr[2] {};
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double in = gain_.next(), t = threshold_.next() - kFullScaleDbu, s = slope_.next(), wet = mix_.next(), o = output_.next() * wet;
            const double x[2] { b.left[i], b.right[i] };
            double m[2] { std::abs (in * x[0]), std::abs (in * x[1]) };
            if (linked_) m[0] = std::max (m[0], m[1]);
            for (int c = 0; c < (linked_ ? 1 : 2); ++c)
            {
                // Progressive ratio: 1:1 at the threshold, half of the final slope 6 dB above it.
                const double over = std::max (0.0, fast_[c].levelDb (m[c]) - t);
                const double need = over > 0.0 ? s * (over - kHalfSlope * std::log1p (over / kHalfSlope)) : 0.0;
                const double quick = fast_[c].follow (need);
                // It fills up only while the overload lasts, and empties in the Release time.
                if (quick > slow_[c]) slow_[c] += build_ * (quick - slow_[c]); else if (need < slow_[c]) slow_[c] += back_ * (need - slow_[c]);
                gr[c] = std::max (quick, slow_[c]);
            }
            if (linked_) gr[1] = gr[0];
            if (wet < 1.0 && ! dryRuns_) for (auto& d : dry_) d.reset();
            dryRuns_ = wet < 1.0;
            const double g[2] { o * fromDb (-gr[0]), linked_ ? o * fromDb (-gr[0]) : o * fromDb (-gr[1]) };
            float* const out[2] { b.left + i, b.right + i };
            for (int c = 0; c < 2; ++c)
            {
                double y = over_[c].process (in * x[c], [] (double v) { return cell (v); });
                y = floor_[c].process (g[c] * (y + kEdge * edge_[c].high (y)));
                if (dryRuns_) y += (1.0 - wet) * dry_[c].process (x[c]);
                *out[c] = toFloat (y);
            }
        }
        show (std::max (gr[0], gr[1]));
    }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case threshold: threshold_.set (value (threshold)); break;
            case ratio:     slope_.set (value (ratio) >= 99.0 ? 1.0 : 1.0 - 1.0 / value (ratio)); break;
            case attack:
            case release:
                for (auto& f : fast_) f.setTimes (value (attack), std::min (kFastMs, value (release)));
                back_ = 1.0 - std::exp (-1000.0 / ((value (release) - std::min (0.2 * kFastMs, 12.0)) * fs_)); // the peak hold counts
                break;
            case gain:      gain_.set (dsp::dbToGain (value (gain))); break;
            case output:    output_.set (gainOrOff (output)); break;
            case link:      linked_ = isOn (link); if (! linked_) { fast_[1] = fast_[0]; slow_[1] = slow_[0]; } break;
            case mix:       mix_.set (0.01 * value (mix)); break;
            default:        break;
        }
    }

private:
    // The cell idles in class A in front of the gain it makes. A loud pick asks for more than its
    // idle current and is rounded before any reduction can help; a held note is not.
    static double cell (double v) noexcept { const double r = v / kIdle; return v / std::sqrt (1.0 + r * r); }
    static constexpr double kIdle = 0.72, kEdge = 0.24;
    double fs_ = 48000.0, slow_[2] {}, build_ = 1.0, back_ = 1.0;
    bool linked_ = true, dryRuns_ = false;
    dsp::Oversampler over_[2];
    DryPath dry_[2];
    dsp::OnePole edge_[2];
    dsp::Biquad floor_[2];
    DbFollower fast_[2];
    Glide threshold_, slope_, gain_, output_, mix_;
};

// --- photocell with a ratio knob --------------------------------------------------------------
class OptoBass final : public DynBlock
{
public:
    enum Param { compress, release, level, pad, mix, led };
    explicit OptoBass (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const int factor = factorFor (fs, 2);
        for (int c = 0; c < 2; ++c) { over_[c].setFactor (factor); dry_[c].prepare (factor); bloom_[c].set (fs, 170.0); rest_[c].set (fs, 15.0); }
        follower_.prepare (fs);
        for (auto* g : { &slope_, &threshold_, &level_, &pad_, &mix_ }) g->prepare (fs, 12.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (int c = 0; c < 2; ++c) { over_[c].reset(); dry_[c].reset(); bloom_[c].reset(); rest_[c].reset(); }
        follower_.reset(); gr_ = 0.0;
        for (auto* g : { &slope_, &threshold_, &level_, &pad_, &mix_ }) g->snap();
        dryRuns_ = false;
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x[2] { b.left[i], b.right[i] };
            const double p = pad_.next(), wet = mix_.next();
            double y[2];
            for (int c = 0; c < 2; ++c) y[c] = over_[c].process (p * x[c], [] (double v) { return buffer (v); });
            const double heard = follower_.levelDb (std::max (std::abs (y[0]), std::abs (y[1])));
            const double wanted = kneeReduction (heard, threshold_.next(), slope_.next(), 12.0);
            // The cell's last few dB fade more slowly than the rest.
            const double rate = wanted > gr_ ? up_ : (tail_ && gr_ < 3.0 ? down_ / 5.0 : down_);
            gr_ += rate * (wanted - gr_);
            if (gr_ < 1.0e-9) gr_ = 0.0;
            // The lamp is lit by one half of the wave only, and the quick part of the cell follows it.
            const double blink = kBlink * gr_ / (2.0 + gr_) * fromDb (-heard);
            for (int c = 0; c < 2; ++c) y[c] -= rest_[c].high (blink * y[c] * std::max (0.0, y[c]));
            // What the cell takes away it takes from the bottom last: a held note gets fuller.
            const double worked = gr_ / (3.0 + gr_), g = level_.next() * fromDb (-gr_) * (1.0 - 0.40 * worked);
            if (wet < 1.0 && ! dryRuns_) for (auto& d : dry_) d.reset();
            dryRuns_ = wet < 1.0;
            for (int c = 0; c < 2; ++c) { y[c] *= g; y[c] += 1.8 * worked * bloom_[c].low (y[c]); if (dryRuns_) y[c] = wet * y[c] + (1.0 - wet) * dry_[c].process (x[c]); }
            b.left[i] = toFloat (y[0]); b.right[i] = toFloat (y[1]);
        }
        show (gr_);
    }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case compress:
            {
                // Through the published 1:1, 3:1 and 10:1 at 0, 5 and 10.
                const double k = value (compress);
                slope_.set (0.53 / 3.0 * k - 0.026 / 3.0 * k * k);
                threshold_.set (-6.0 - 1.2 * k - kFullScaleDbu);
                break;
            }
            case release:
            {
                const double ms = 75.0 * std::pow (8.0, 0.1 * value (release)), held = std::min (0.2 * ms, 12.0);
                follower_.setTimes (8.0, ms);
                up_ = 1.0 - std::exp (-1000.0 / (8.0 * fs_));
                down_ = 1.0 - std::exp (-1000.0 / ((ms - held) * fs_));
                break;
            }
            case level: level_.set (gainOrOff (level)); break;
            case pad:   pad_.set (isOn (pad) ? dsp::dbToGain (-15.0) : 1.0); break;
            case mix:   mix_.set (0.01 * value (mix)); break;
            case led:   tail_ = isOn (led); break;
            default:    break;
        }
    }

private:
    // JFET buffer: straight for small signals, rounded off towards 1.5 V rms.
    static double buffer (double v) noexcept
    {
        constexpr double most = 1.5 * 1.41421356237 / kFullScaleVolts;
        const double r = v / most, r2 = r * r;
        return v / std::sqrt (std::sqrt (1.0 + r2 * r2));
    }
    static constexpr double kBlink = 0.16;
    double fs_ = 48000.0, gr_ = 0.0, up_ = 1.0, down_ = 1.0;
    bool tail_ = true, dryRuns_ = false;
    DbFollower follower_;
    dsp::Oversampler over_[2];
    DryPath dry_[2];
    dsp::OnePole bloom_[2], rest_[2];
    Glide slope_, threshold_, level_, pad_, mix_;
};

// --- OTA law with a blend knob ------------------------------------------------------------------
class OtaBlend final : public DynBlock
{
public:
    enum Param { comp, blend, volume, speed, highCut, pad };
    explicit OtaBlend (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const int factor = factorFor (fs, 4);
        for (auto& s : sides_) { s.over.setFactor (factor); s.dry.prepare (factor); s.follower.prepare (fs); s.cut.set (fs, 5800.0); s.chest.peak (fs, 360.0, 0.6, 6.2); s.low.highpass (fs, 80.0, kButterworth); }
        for (auto* g : { &most_, &blend_, &volume_, &pad_, &bright_ }) g->prepare (fs, 12.0);
        watch_.prepare (fs);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto& s : sides_) { s.over.reset(); s.dry.reset(); s.follower.reset(); s.cut.reset(); s.chest.reset(); s.low.reset(); s.gain = 1.0; }
        for (auto* g : { &most_, &blend_, &volume_, &pad_, &bright_ }) g->snap();
        watch_.reset();
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        if (watch_.starts (b)) sides_[1] = sides_[0];
        const bool stereo = watch_.two();
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double most = most_.next(), wet = blend_.next(), v = volume_.next(), padded = pad_.next(), bright = bright_.next();
            const auto run = [&] (Side& s, double x)
            {
                double in = x;
                if (padded > 0.0) in += padded * (0.31622776601683794 * s.low.process (x) - x);
                // The loop holds the output near one level: a large reduction for a small rise.
                const double level = s.follower.levelDb (std::abs (in)) + most;
                const double gr = s.follower.follow (kneeReduction (level, kHeldDb, 0.95, 3.0));
                const double g = fromDb (most - gr), from = s.gain, step = (g - from) / s.over.factor();
                double ramp = from;
                s.gain = g;
                double y = s.over.process (in, [&] (double u) { ramp += step; const double e = fastExp (2.0 * u / kOverload); return ramp * kOverload * (e - 1.0) / (e + 1.0); });
                y = s.chest.process (y);
                const double dull = s.cut.low (y);
                y = dull + bright * (y - dull);
                return toFloat (v * (0.86 * wet * y + (1.0 - wet) * s.dry.process (x)));
            };
            const float l = run (sides_[0], b.left[i]);
            b.right[i] = stereo ? toRails (run (sides_[1], b.right[i])) : toRails (l);
            b.left[i] = toRails (l);
        }
        show (stereo ? std::max (sides_[0].follower.value(), sides_[1].follower.value()) : sides_[0].follower.value());
    }

protected:
    void update (int index) noexcept override
    {
        constexpr double attackMs[4] { 4.0, 2.5, 1.2, 0.6 }, releaseMs[4] { 1200.0, 700.0, 400.0, 200.0 };
        switch (index)
        {
            case comp:    most_.set (14.0 + 10.0 * choice (comp)); break;
            case blend:   blend_.set (0.01 * value (blend)); break;
            case volume:  volume_.set (gainOrOff (volume)); break;
            case speed:   for (auto& s : sides_) s.follower.setTimes (attackMs[(size_t) choice (speed)], releaseMs[(size_t) choice (speed)]); break;
            case highCut: bright_.set (isOn (highCut) ? 0.0 : 1.0); break;
            case pad:     pad_.set (isOn (pad) ? 1.0 : 0.0); break;
            default:      break;
        }
    }

private:
    static constexpr double kHeldDb = -14.0;                  // level the loop holds, dBFS
    static constexpr double kOverload = 0.36;                 // input at which the cell bends, of full scale
    struct Side { dsp::Oversampler over; DryPath dry; DbFollower follower; dsp::OnePole cut; dsp::Biquad low, chest; double gain = 1.0; };
    double fs_ = 48000.0;
    SideWatch watch_;
    std::array<Side, 2> sides_;
    Glide most_, blend_, volume_, pad_, bright_;
};

// --- remote cut-off tubes ---------------------------------------------------------------------------
class VariMu final : public DynBlock
{
public:
    enum Param { input, threshold, time, dc, output, link, mix };
    // 4000 uS at -1.92 V and 100 uS at -16 V, a straight line in dB between.
    static constexpr double kDbPerVolt = 32.041 / (16.0 - 1.92), kScale = kDbPerNeper / kDbPerVolt, kMostVolts = 16.0 - 1.92;
    explicit VariMu (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const int factor = factorFor (fs, 4);
        rate_ = fs * factor;
        for (int c = 0; c < 2; ++c)
        {
            over_[c].setFactor (factor); dry_[c].setFactor (factor);
            // A push-pull pair leaves no direct current in the cores: odd harmonics only.
            first_[c].prepare (rate_, 45.0); first_[c].set (0.22, 0.07, 0.0);
            last_[c].prepare (rate_, 45.0);  last_[c].set (0.14, 0.09, 0.0);
            weight_[c].peak (fs, 95.0, 0.6, 2.6); silk_[c].highShelf (fs, 2800.0, 0.5, -3.6);
        }
        for (auto* g : { &input_, &output_, &mix_ }) g->prepare (fs, 12.0);
        dip_.prepare (fs);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (int c = 0; c < 2; ++c) { over_[c].reset(); dry_[c].reset(); net_[c] = {}; first_[c].reset(); last_[c].reset(); weight_[c].reset(); silk_[c].reset(); }
        for (auto* g : { &input_, &output_, &mix_ }) g->snap();
        link_ = wanted_; dip_.reset();
        dryRuns_ = false;
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        const int factor = over_[0].factor();
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (dip_.next (link_ != wanted_)) link_ = wanted_;
            const double in = input_.next(), wet = mix_.next(), o = kTrim * output_.next() * dip_.gain();
            if (wet < 1.0 && ! dryRuns_) for (auto& d : dry_) d.reset();
            dryRuns_ = wet < 1.0;
            const double raw[2] { b.left[i], b.right[i] };
            double u[2] { in * raw[0], in * raw[1] };
            if (link_ == 2) { const double m = 0.5 * (u[0] + u[1]), s = 0.5 * (u[0] - u[1]); u[0] = m; u[1] = s; }
            double x[2][Resampler::kMost];
            for (int c = 0; c < 2; ++c) over_[c].up (u[c], x[c]);
            for (int n = 0; n < factor; ++n)
            {
                // Push-pull pair: the difference of two exponentials is odd, so no thump and no even harmonics.
                const double a[2] { stage (first_[0].tick (x[0][n])), stage (first_[1].tick (x[1][n])) };
                if (link_ == 0)
                {
                    const double v = net_[0].step (*this, std::max (std::abs (a[0]), std::abs (a[1])));
                    net_[1] = net_[0];
                    const double g = fromDb (-kDbPerVolt * v);
                    const double w = worked (v);
                    x[0][n] = last_[0].tick (bent (g * a[0], w)); x[1][n] = last_[1].tick (bent (g * a[1], w));
                }
                else for (int c = 0; c < 2; ++c) { const double v = net_[c].step (*this, std::abs (a[c])); x[c][n] = last_[c].tick (bent (a[c] * fromDb (-kDbPerVolt * v), worked (v))); }
            }
            double y[2] { over_[0].down (x[0]), over_[1].down (x[1]) };
            for (int c = 0; c < 2; ++c) y[c] = silk_[c].process (weight_[c].process (y[c]));
            if (link_ == 2) { const double m = y[0], s = y[1]; y[0] = m + s; y[1] = m - s; }
            for (int c = 0; c < 2; ++c)
            {
                y[c] *= o * wet;
                if (dryRuns_) { double d[Resampler::kMost]; dry_[c].up (raw[c], d); y[c] += (1.0 - wet) * dry_[c].down (d); }
            }
            b.left[i] = toFloat (y[0]); b.right[i] = toFloat (y[1]);
        }
        show (kDbPerVolt * std::max (net_[0].main, net_[1].main));
    }

protected:
    void update (int index) noexcept override
    {
        // Capacitor of the network, its discharge resistor, and capacitors behind 100k each.
        struct Times { double c, r, b1, b2; };
        constexpr auto par = [] (double a, double b) { return a * b / (a + b); };
        const Times t[6] { { 2.0e-6, par (220.0e3, 68.0e3), 0, 0 }, { 2.0e-6, par (220.0e3, 470.0e3), 0, 0 }, { 4.0e-6, 220.0e3, 0, 0 },
                           { 8.0e-6, 220.0e3, 0, 0 }, { 4.0e-6, 220.0e3, 8.0e-6, 0 }, { 2.0e-6, 220.0e3, 8.0e-6, 20.0e-6 } };
        switch (index)
        {
            case input:     input_.set (dsp::dbToGain (value (input))); break;
            case threshold: onset_ = dsp::dbToGain (0.0 - 4.0 * value (threshold)); break;       // 0 to -40 dBFS at the output of the tubes
            case time:
            {
                const Times& n = t[(size_t) choice (time)];
                c_ = n.c; r_ = n.r; b1_ = n.b1; b2_ = n.b2;
                break;
            }
            case dc:
            {
                // Volts per unit above the onset: the local ratio is 1 + 0.262 V. 2:1 to 30:1.
                const double d = 0.1 * value (dc);
                drive_ = 3.8 * std::pow (29.0, d);
                bend_ = 0.92 * d;
                break;
            }
            case output:    output_.set (dsp::dbToGain (value (output))); break;
            case link:      wanted_ = choice (link); break;
            case mix:       mix_.set (0.01 * value (mix)); break;
            default:        break;
        }
    }

private:
    // Control voltage, solved together with the audio it reduces: the network is charged
    // through the rectifier's 330 ohm, the loop is faster than a sample would allow.
    struct Network
    {
        double main = 0.0, slow = 0.0, slower = 0.0;
        double step (const VariMu& p, double level) noexcept
        {
            constexpr double source = 330.0, branch = 100.0e3;
            const double gc = p.c_ * p.rate_, g = gc + 1.0 / p.r_ + (p.b1_ > 0.0 ? 1.0 / branch : 0.0) + (p.b2_ > 0.0 ? 1.0 / branch : 0.0);
            const double free = (gc * main + (p.b1_ > 0.0 ? slow / branch : 0.0) + (p.b2_ > 0.0 ? slower / branch : 0.0)) / g;
            double v = free;
            const double y = level / p.onset_;
            const double charge = 1.0 / (source * g);
            if (p.drive_ * (y * fastExp (-v / kScale) - p.bend_) > v)
            {
                // v = free + charge (e (v) - v), with e falling in v
                for (int n = 0; n < 6; ++n)
                {
                    const double s = p.drive_ * y * fastExp (-v / kScale), f = free + charge * (s - p.drive_ * p.bend_ - v) - v;
                    const double d = f / (1.0 + charge * (1.0 + s / kScale));
                    v += d;
                    if (std::abs (d) < 1.0e-7) break;
                }
                v = std::clamp (v, free, std::max (free, kMostVolts));
            }
            main = v;
            if (p.b1_ > 0.0) slow += (v - slow) / (branch * p.b1_ * p.rate_); else slow = v;
            if (p.b2_ > 0.0) slower += (v - slower) / (branch * p.b2_ * p.rate_); else slower = v;
            return v;
        }
    };
    // A pair that is turned far down has little current left at the tops of the wave, on both
    // sides alike: the third harmonic rises with the reduction. A sine keeps its fundamental.
    static double worked (double volts) noexcept { const double db = kDbPerVolt * volts; return db / (9.0 + db); }
    double bent (double x, double part) const noexcept
    {
        const double full = 0.33 * onset_, u = x / full, q = u * u;
        return x + part * (1.60 * x / std::sqrt (std::sqrt (1.0 + q * q)) - x);
    }
    // Full scale is 4 V at the grids; the pair overloads far above that.
    static double stage (double x) noexcept
    {
        constexpr double volts = 4.0;
        const double a = std::clamp (x * volts / kScale, -3.0, 3.0), e = fastExp (a);
        return 0.5 * (e - 1.0 / e) * kScale / volts;
    }

    static constexpr double kTrim = 0.90;                    // the loudness without the cores and their resonance
    double fs_ = 48000.0, rate_ = 192000.0, onset_ = 0.1, drive_ = 20.0, bend_ = 0.6, c_ = 2.0e-6, r_ = 150.0e3, b1_ = 0.0, b2_ = 0.0;
    int link_ = 0, wanted_ = 0;
    bool dryRuns_ = false;
    SwitchDip dip_;
    Network net_[2];
    Resampler over_[2], dry_[2];
    Iron first_[2], last_[2];                    // input and output transformer
    dsp::Biquad weight_[2], silk_[2];            // their resonance in the bass and what they lose at the top
    Glide input_, output_, mix_;
};
} // namespace

void addRackCompressors (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.rms-vca";
    i.name = "Power Meter";
    i.reference = "dbx 160X";
    i.method = Method::behavioural;
    i.note = "Gain law and timing follow published figures: a true RMS detector with one fixed window that falls at 125 dB per second. No legible schematic was found. "
             "Ratio is the share taken away: 0.75 is 4:1, 1 is infinite, 2 is -1:1. The gain cell with two uneven halves, whose second harmonic keeps its distance at every level, and the thump with room above it are ours. Detector speed and Mix are additions, the width of the gradual knee is ours.";
    i.note += " The maker's sheets give the 160XT and the 160A the same detector times, ranges and curves; owners report other sockets, op-amps and boards. No drawing of either could be read, so both are names of this block.";
    i.params = { linear ("threshold", "Threshold", Unit::decibel, -40.0f, 20.0f, -10.0f), linear ("ratio", "Ratio", Unit::none, 0.0f, 2.0f, 0.75f), linear ("output", "Output", Unit::decibel, -20.0f, 20.0f, 6.0f),
                 choices ("knee", "Knee", { "Hard", "Gradual" }, 0), toggle ("link", "Stereo link", true), logParam ("speed", "Detector speed", Unit::none, 0.25f, 4.0f, 1.0f, 1.0f), mixParam() };
    addBlock<RmsVca> (r, i);

    EffectInfo d;
    d.id = "dynamics.peak-dual-release";
    d.name = "Double Return";
    d.reference = "Ashly CLX-52";
    d.method = Method::behavioural;
    d.note = "Ranges, peak detection, progressive ratio and double release follow the maker's manuals; the schematic was not available. How fast the slow release builds up, "
             "the length of the fast one, the exact curve and the class A cell that rounds a loud pick before the reduction can help are ours. Mix is an addition.";
    d.params = { linear ("threshold", "Threshold", Unit::decibel, -40.0f, 22.0f, -10.0f), logParam ("ratio", "Ratio", Unit::ratio, 2.0f, 100.0f, 4.0f, 8.0f),
                 logParam ("attack", "Attack", Unit::milliseconds, 0.2f, 20.0f, 5.0f, 3.0f), logParam ("release", "Release", Unit::milliseconds, 100.0f, 3000.0f, 200.0f, 600.0f),
                 linear ("gain", "Gain", Unit::decibel, -15.0f, 15.0f, 0.0f), linear ("output", "Output", Unit::decibel, -60.0f, 18.0f, 5.0f), toggle ("link", "Stereo tie", true), mixParam() };
    addBlock<DualRelease> (r, d);

    EffectInfo o;
    o.id = "dynamics.ota-blend";
    o.name = "Pocket Press";
    o.reference = "Xotic SP Compressor";
    o.method = Method::behavioural;
    o.note = "Switches, blend and output range follow the maker's manual, which also says the gain cell is an OTA; no traced schematic was found. The three amounts, the four time pairs, "
             "the corner of the high cut, the pad, the level at which the cell overloads and the full low middle of the compressed path are ours. The dry path stays untouched, so the pick is always there.";
    o.params = { choices ("comp", "Comp", { "Low", "Mid", "High" }, 1), linear ("blend", "Blend", Unit::percent, 0.0f, 100.0f, 70.0f), linear ("volume", "Volume", Unit::decibel, -40.0f, 15.0f, 3.0f),
                 choices ("speed", "Attack / release", { "Slow, long", "Medium slow", "Medium fast", "Fast, short" }, 0), toggle ("highCut", "High cut", true), toggle ("pad", "Input pad", false) };
    addBlock<OtaBlend> (r, o);

    EffectInfo a;
    a.id = "dynamics.opto-bass";
    a.name = "Amber Floor";
    a.reference = "Ampeg Opto Comp";
    a.method = Method::behavioural;
    a.note = "Ratio, release range, output range, pad and the clip level of the input buffer follow the manual, which gives a block diagram but no component values. "
             "Threshold, attack, knee, the release law between its ends, the lows below 170 Hz that come up while the cell works and the lamp that blinks with one half of the wave are ours. Mix and Follow light are additions.";
    a.params = { knob ("compress", "Compress", 5.0f), knob ("release", "Release", 5.0f), linear ("level", "Level", Unit::decibel, -60.0f, 14.0f, 10.0f), toggle ("pad", "-15 dB pad", false), mixParam(),
                 toggle ("led", "Follow light", true) };
    addBlock<OptoBass> (r, a);

    EffectInfo v;
    v.id = "dynamics.vari-mu";
    v.name = "Remote Cutoff";
    v.reference = "Fairchild 670";
    v.method = Method::behavioural;
    v.note = "The six timing networks and the tube's transconductance are public and used. The audio path and the control amplifier are not checked against a schematic, so the threshold and ratio laws, the pair that bends the more it is turned down, the cores and the resonance of the two transformers and the soft top are ours. "
             "The two channels share one control set. Mix is an addition.";
    v.params = { linear ("input", "Input gain", Unit::decibel, -20.0f, 20.0f, 0.0f), knob ("threshold", "Threshold", 4.0f), choices ("time", "Time constant", { "1", "2", "3", "4", "5", "6" }, 1),
                 knob ("dc", "DC threshold", 5.0f), linear ("output", "Output", Unit::decibel, -20.0f, 20.0f, 8.0f), choices ("link", "Channels", { "Linked", "Left and right", "Sum and difference" }, 0), mixParam() };
    addBlock<VariMu> (r, v);
}
} // namespace mr::dynamics
