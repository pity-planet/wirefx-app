// Four narrow ways a voice can travel: telephone, megaphone, medium-wave radio and
// a two-way radio, each with its own band, its own damage and its own noise.
#include "VocalDsp.h"

namespace mr::vocal
{
namespace
{
constexpr double kHalfDecibel = 0.11512925464970228;           // ln (10) / 20

// Asymmetric curve of an overdriven horn driver, slope 1 at zero.
inline double horn (double v) noexcept
{
    constexpr double rest = 0.33637554433633227, scale = 1.0 / (1.0 - rest * rest); // tanh (0.35)
    return (std::tanh (v + 0.35) - rest) * scale;
}
// Limiter of a transmitter at -12 dBFS: straight up to 80 % of it, then a short bend.
inline double limiter (double v) noexcept
{
    constexpr double m = 0.25118864315095801, c = 0.8 * m;
    const double a = std::abs (v);
    if (a <= c) return v;
    const double y = c + (m - c) * std::tanh ((a - c) / (m - c));
    return v < 0.0 ? -y : y;
}
// Logarithmic quantiser with mu = 255 and `steps` levels per polarity. Zero is one of
// the levels, as in the telephone network, so silence stays silent.
inline double companded (double x, double steps) noexcept
{
    constexpr double mu = 255.0, span = 5.5451774444795625;      // ln (1 + mu)
    const double a = std::min (std::abs (x), 1.0), y = std::log1p (mu * a) / span;
    const double level = std::min (std::floor (y * steps + 0.5) / steps, 1.0), out = std::expm1 (span * level) / mu;
    return x < 0.0 ? -out : out;
}

// (1 + s / zero) / (1 + s / pole), first order.
struct Tilt
{
    double b0 = 1.0, b1 = 0.0, a1 = 0.0, z = 0.0;
    void set (double fs, double zero, double pole) noexcept
    {
        const double u = 1.0 / std::tan (kPi * zero / fs), v = 1.0 / std::tan (kPi * pole / fs), n = 1.0 / (1.0 + v);
        b0 = (1.0 + u) * n; b1 = (1.0 - u) * n; a1 = (1.0 - v) * n;
    }
    double process (double x) noexcept { const double y = b0 * x + z; z = b1 * x - a1 * y; return y; }
};

class SmallSpeaker : public ParamBlock
{
public:
    enum Param { type, grit, tone, noise, level };
    enum Type { telephone, megaphone, radio, twoWay, numTypes };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const double control = fs / kControlStep;
        kind_.prepare (fs, 20.0);
        tone_.prepare (control, 15.0); grit_.prepare (control, 15.0);
        noise_.prepare (fs, 12.0); level_.prepare (fs, 12.0);
        short_ = onePole (10.0, fs); long_ = onePole (300.0, fs);
        squash_ = onePole (5.0, fs); relax_ = onePole (400.0, fs);
        for (auto& p : paths_) p.match.prepare (control, 50.0);
        for (int t = 0; t < numTypes; ++t) for (auto& s : paths_[(size_t) t].side) build (t, s);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        for (Ease* e : { &tone_, &grit_, &noise_, &level_ }) e->snap();
        kind_.snap(); twin_.reset();
        tune();
        for (auto& p : paths_) p.clear();
        input_ = 0.0; clock_ = 0;
        dirt_.reset (fs_);
        shown_.show (0.0);
    }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { for (auto& p : paths_) p.side[1] = p.side[0]; });
        float* const io[2] { b.left, b.right };
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x[2] { io[0][i], io[1][i] };
            input_ += short_ * ((sides == 1 ? x[0] * x[0] : 0.5 * (x[0] * x[0] + x[1] * x[1])) - input_);
            if (clock_ == 0) steer();
            clock_ = (clock_ + 1) % kControlStep;
            kind_.tick();

            double y[2] {};
            for (int t = 0; t < numTypes; ++t) if (kind_[t] > 0.0) travel (t, x, y, sides);
            const double n = noise_.next(), g = level_.next();
            double hiss = 0.0;
            if (n > 0.0)
            {
                const double fade = dirt_.next (kind_, sides == 1 ? x[0] * x[0] : 0.5 * (x[0] * x[0] + x[1] * x[1]), hiss);
                hiss *= n * n * kLoudestNoise;
                for (int s = 0; s < sides; ++s) y[s] *= 1.0 - n * fade;
            }
            for (int s = 0; s < sides; ++s) io[s][i] = (float) (g * (y[s] + hiss));
            if (sides == 1) io[1][i] = io[0][i];
        }
        shown_.show (paths_[(size_t) choice (type)].match.value());
    }

    double tailSeconds() const noexcept override             { return choice (type) == twoWay && ! atMin (noise) ? 0.2 : 0.05; }
    int numReadouts() const noexcept override                 { return 1; }
    const char* readoutName (int) const noexcept override     { return "Level match, dB"; }
    float readout (int) const noexcept override               { return shown_.read(); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case type:  if (kind_.set (choice (type))) paths_[(size_t) choice (type)].clear(); break;
            case grit:  grit_.set (0.01 * value (grit)); break;
            case tone:  tone_.set (0.01 * value (tone)); break;
            case noise: noise_.set (0.01 * value (noise)); break;
            default:    level_.set (dsp::dbToGain (value (level)));
        }
    }

private:
    static constexpr double kLoudestNoise = 0.015848931924611134; // -36 dBFS
    static constexpr double kCarrier = 0.25;                      // what the radio's detector calls full modulation
    // Part of the drive in dB that is taken out again; the level match does the rest.
    // The transmitter's limiter gives the same level for any drive, so it needs less.
    static constexpr double kHornBack = 0.75, kLimiterBack = 0.25;
    static constexpr double kEdges[numTypes] { 3400.0, 4500.0, 4500.0, 3000.0 };

    struct Side
    {
        dsp::Biquad low[2], bell[2], first[4], second[4];       // low cuts, horn, upper edge before and after the damage
        Tilt lift, fall;
        dsp::Oversampler over;
        dsp::OnePole rest;
        double before = 0.0, held = 0.0;
        void clear() noexcept
        {
            for (auto* list : { low, bell }) for (int i = 0; i < 2; ++i) list[i].reset();
            for (auto* list : { first, second }) for (int i = 0; i < 4; ++i) list[i].reset();
            lift.z = fall.z = 0.0; over.reset(); rest.reset(); before = held = 0.0;
        }
    };
    struct Path
    {
        std::array<Side, 2> side;
        double in = 0.0, out = 0.0;                             // mean squares, 300 ms
        Ease match;                                             // dB
        Ramp gain;
        double phase = 0.0;                                     // of the 8 kHz clock
        double loud = 0.0, reduction = 0.0;                     // level control of the radio: mean square, dB
        void clear() noexcept { for (auto& s : side) s.clear(); in = out = phase = loud = reduction = 0.0; match.snap (0.0); gain.snap (1.0); }
    };

    // --- noise of the four ways, 1 is the loudest ---
    class Dirt
    {
    public:
        void reset (double fs) noexcept
        {
            fs_ = fs; noise_ = dsp::Noise (0x5C4A7C1Du);
            for (int t = 0; t < numTypes; ++t)
            {
                const double lo = t == megaphone ? 400.0 : (t == radio ? 200.0 : 300.0), hi = t == megaphone ? 6000.0 : (t == radio ? 4500.0 : 3200.0);
                auto& f = band_[(size_t) t];
                f[0].highpass (fs, lo, kButterworth); f[1].lowpass (fs, hi, kButterworth);
                for (auto& q : f) q.reset();
                size_[(size_t) t] = std::sqrt (3.0 * 0.5 * fs / (1.11 * (hi - lo)));   // brings the band to an rms of 1
            }
            hum_ = slow_ = crackle_ = open_ = voice_ = 0.0; left_ = 0;
            decay_ = std::exp (-1.0 / (0.0015 * fs)); edge_ = onePole (1.5, fs); quick_ = onePole (3.0, fs);
        }
        // Adds the noise to `out` and gives how much the signal fades, 0 to 0.5.
        double next (const Fade<numTypes>& kind, double power, double& out) noexcept
        {
            const double white = noise_.next();
            const auto hiss = [&] (int t) { auto& f = band_[(size_t) t]; return size_[(size_t) t] * f[1].process (f[0].process (white)); };
            double fade = 0.0;
            if (kind[telephone] > 0.0) out += kind[telephone] * hiss (telephone);
            if (kind[megaphone] > 0.0) out += kind[megaphone] * hiss (megaphone);
            if (kind[radio] > 0.0)
            {
                // Twelve crackles a second, a hum of 100 Hz and a slow fading.
                if (0.5 * (noise_.next() + 1.0) < 12.0 / fs_) crackle_ = 4.0 + 4.0 * noise_.next();
                hum_ += 100.0 / fs_; hum_ -= std::floor (hum_);
                slow_ += 0.2 / fs_;  slow_ -= std::floor (slow_);
                const double a = 2.0 * kPi * hum_;
                auto& f = band_[radio];
                const double air = size_[radio] * f[1].process (f[0].process (white * (0.35 + crackle_)));
                out += kind[radio] * (air + 0.6 * (std::sin (a) + 0.5 * std::sin (2.0 * a) + 0.25 * std::sin (3.0 * a)));
                crackle_ *= decay_;
                fade = kind[radio] * (0.25 - 0.25 * std::cos (2.0 * kPi * slow_));
            }
            if (kind[twoWay] > 0.0)
            {
                // The receiver opens with the voice, stays open for 120 ms after it and
                // closes with a burst of 40 ms. A voice of -18 dBFS has gone below the
                // threshold of -50 dBFS some 20 ms after its end.
                voice_ += quick_ * (power - voice_);
                if (voice_ > 1.0e-5) left_ = (int) (0.140 * fs_);
                else if (left_ > 0) --left_;
                const double want = left_ <= 0 ? 0.0 : (left_ < (int) (0.040 * fs_) ? 2.5 : 1.0);
                open_ += edge_ * (want - open_);
                out += kind[twoWay] * open_ * hiss (twoWay);
            }
            return fade;
        }

    private:
        double fs_ = 48000.0;
        dsp::Noise noise_;
        std::array<std::array<dsp::Biquad, 2>, (size_t) numTypes> band_;
        std::array<double, (size_t) numTypes> size_ {};
        double hum_ = 0.0, slow_ = 0.0, crackle_ = 0.0, open_ = 0.0, voice_ = 0.0, decay_ = 0.0, edge_ = 1.0, quick_ = 1.0;
        int left_ = 0;
    };

    // What Tone does not move.
    void build (int t, Side& s) const noexcept
    {
        s.over.setFactor (4);
        s.rest.set (fs_, 20.0);
        for (int i = 0; i < 2; ++i)
            s.low[i].highpass (fs_, t == megaphone ? 500.0 : (t == radio ? 90.0 : 300.0), t == megaphone || t == radio ? kButterworth : kButterworth4[i]);
        s.bell[0].peak (fs_, 1100.0, 2.0, 8.0); s.bell[1].peak (fs_, 2400.0, 3.0, 6.0);
        s.lift.set (fs_, 300.0, 12000.0); s.fall.set (fs_, 12000.0, 300.0);
    }
    void tune() noexcept
    {
        factor_ = std::exp2 (tone_.value());
        for (int t = 0; t < numTypes; ++t)
            for (auto& s : paths_[(size_t) t].side)
                for (int i = 0; i < 4; ++i)
                {
                    const double q = t == telephone ? kButterworth8[i] : (t == megaphone ? kButterworth : kButterworth4[i & 1]);
                    s.first[i].lowpass (fs_, factor_ * kEdges[t], q);
                    s.second[i].lowpass (fs_, factor_ * kEdges[t], q);
                }
        // The telephone's clock goes up with the edge, so a wider band is not folded.
        clockStep_ = 8000.0 * std::max (1.0, factor_) / fs_;
    }
    void shape() noexcept
    {
        const double g = grit_.value();
        steps_ = 128.0 * std::exp2 (-4.0 * g);
        pushHorn_ = gainOf (6.0 + 24.0 * g); pushLimiter_ = gainOf (6.0 + 30.0 * g);
        backHorn_ = std::pow (pushHorn_, -kHornBack); backLimiter_ = std::pow (pushLimiter_, -kLimiterBack);
        bend_ = 0.3 * g / kCarrier;
    }

    // Every kControlStep samples.
    void steer() noexcept
    {
        if (tone_.moving()) { tone_.next(); tune(); }
        grit_.next(); shape();
        for (int t = 0; t < numTypes; ++t)
        {
            if (! (kind_[t] > 0.0 || kind_.moving())) continue;
            Path& p = paths_[(size_t) t];
            if (input_ > 1.0e-6) p.match.set (std::clamp (10.0 * std::log10 ((p.in + 1.0e-7) / (p.out + 1.0e-7)), -12.0, 12.0));
            else                 p.match.snap (p.match.value());  // too quiet to judge: stay
            p.gain.to (std::exp (kHalfDecibel * p.match.next()), kControlStep);
        }
    }

    void travel (int t, const double* x, double* sum, int sides) noexcept
    {
        Path& p = paths_[(size_t) t];
        double y[2] {};
        for (int s = 0; s < sides; ++s)
        {
            Side& f = p.side[(size_t) s];
            y[s] = f.low[0].process (x[s]);
            if (t != radio) y[s] = f.low[1].process (y[s]);
            if (t == megaphone) y[s] = f.bell[1].process (f.bell[0].process (y[s]));
            for (int i = 0; i < kSections[t]; ++i) y[s] = f.first[i].process (y[s]);
        }

        if (t == telephone)
        {
            p.phase += clockStep_;
            const bool now = p.phase >= 1.0;
            if (now) p.phase -= 1.0;
            const double late = p.phase / clockStep_;             // since the tick, in samples
            for (int s = 0; s < sides; ++s)
            {
                Side& f = p.side[(size_t) s];
                if (now) f.held = companded (y[s] + late * (f.before - y[s]), steps_);
                f.before = y[s];
                y[s] = f.held;
            }
        }
        else if (t == radio)
        {
            // 4 : 1 above -24 dBFS, so near and far stations are equally loud.
            const double power = sides == 1 ? y[0] * y[0] : 0.5 * (y[0] * y[0] + y[1] * y[1]);
            p.loud += short_ * (power - p.loud);
            const double wanted = 0.75 * std::max (0.0, levelOf (p.loud) + 24.0);
            p.reduction += (wanted > p.reduction ? squash_ : relax_) * (wanted - p.reduction);
            const double g = gainOf (-p.reduction);
            for (int s = 0; s < sides; ++s)
            {
                Side& f = p.side[(size_t) s];
                y[s] = f.rest.high (f.over.process (g * y[s], [this] (double v) noexcept { return v + bend_ * v * v; }));
            }
        }
        else for (int s = 0; s < sides; ++s)
        {
            Side& f = p.side[(size_t) s];
            if (t == megaphone)
                y[s] = backHorn_ * f.rest.high (f.over.process (pushHorn_ * y[s], [] (double v) noexcept { return horn (v); }));
            else
                y[s] = backLimiter_ * f.fall.process (f.rest.high (f.over.process (pushLimiter_ * f.lift.process (y[s]), [] (double v) noexcept { return limiter (v); })));
        }

        double out = 0.0;
        for (int s = 0; s < sides; ++s)
        {
            Side& f = p.side[(size_t) s];
            if (t != radio) for (int i = 0; i < kSections[t]; ++i) y[s] = f.second[i].process (y[s]);
            out += y[s] * y[s];
        }
        if (input_ > 1.0e-6)
        {
            const double in = sides == 1 ? x[0] * x[0] : 0.5 * (x[0] * x[0] + x[1] * x[1]);
            p.in += long_ * (in - p.in);
            p.out += long_ * (out / sides - p.out);
        }
        const double g = kind_[t] * p.gain.next();
        for (int s = 0; s < sides; ++s) sum[s] += g * y[s];
    }

    static constexpr int kSections[numTypes] { 4, 1, 2, 2 };      // of the upper edge
    double fs_ = 48000.0;
    std::array<Path, (size_t) numTypes> paths_;
    Fade<numTypes> kind_;
    Dirt dirt_;
    Twin twin_;
    Ease tone_, grit_, noise_, level_;                            // octaves, 0..1, 0..1, factor
    double factor_ = 1.0, clockStep_ = 0.1667, steps_ = 128.0;
    double pushHorn_ = 1.0, pushLimiter_ = 1.0, backHorn_ = 1.0, backLimiter_ = 1.0, bend_ = 0.0;
    double short_ = 1.0, long_ = 1.0, squash_ = 1.0, relax_ = 1.0;
    double input_ = 0.0;                                          // mean square, 10 ms
    int clock_ = 0;
    Readout shown_;
};
} // namespace

void addSmallSpeaker (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.small-speaker";
    i.name = "Small Speaker";
    i.method = Method::behavioural;
    i.note = "Band, 8 kHz sampling and logarithmic steps of the telephone are the published ones. Horn, radio and distortion are plausible constructions without a particular model. "
             "The output follows the level of the input by up to 12 dB either way.";
    i.params = {
        choiceParam ("type", "Type", { "Telephone", "Megaphone", "AM Radio", "Two-Way Radio" }, 0),
        dial ("grit", "Grit", Unit::percent, 0.0f, 100.0f, 40.0f),
        dial ("tone", "Tone", Unit::percent, -100.0f, 100.0f, 0.0f),
        dial ("noise", "Noise", Unit::percent, 0.0f, 100.0f, 0.0f),
        dial ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
    };
    addBlock<SmallSpeaker> (r, i);
}
} // namespace mr::vocal
