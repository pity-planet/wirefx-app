// A mastering chain: three bands, the highest held from further down, an enhancer,
// an equalizer, and a limiter that sees one millisecond ahead.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
constexpr int kStep = 8;                    // samples between two sets of filter coefficients

struct CoatType { const char* name; double threshold[3], ratio, eq[3], limit; };
const std::array<CoatType, 11>& coatTypes() noexcept
{
    static const std::array<CoatType, 11> t { {
        { "Natural Comp", { -24, -24, -24 }, 2.0, { 0, 0, 0 }, -3 },       { "Mixer Comp", { -26, -22, -26 }, 2.5, { -2, 0, -2 }, -3 },
        { "Live Comp", { -24, -24, -24 }, 2.5, { 2.5, 0, 2.5 }, -3 },      { "Natural Lim", { -12, -12, -12 }, 2.0, { 0, 0, 0 }, -6 },
        { "Hard Lim", { -18, -18, -18 }, 4.0, { 0, 0, 0 }, -10 },          { "Solo", { -24, -26, -24 }, 3.0, { -1.5, 2.5, 0 }, -4 },
        { "Metal", { -28, -24, -24 }, 3.5, { -2.5, 0, 2 }, -6 },           { "Acoustic", { -24, -24, -26 }, 2.0, { 0, 1, 2.5 }, -3 },
        { "Rock", { -22, -22, -24 }, 3.0, { 1.5, 1.5, 1 }, -5 },           { "Low Boost", { -24, -24, -24 }, 2.0, { 3.5, 0, 0 }, -3 },
        { "Brighten", { -24, -24, -24 }, 2.0, { 0, 0, 3.5 }, -3 } } };
    return t;
}

class FinalCoat final : public DynBlock
{
public:
    enum Param { type, dynamics, tone, natural, level, mix };
    static constexpr double kAheadMs = 1.0;
    explicit FinalCoat (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        ahead_ = (int) std::lround (0.001 * kAheadMs * fs);
        const int factor = factorFor (fs, 2);
        for (auto& f : follower_) f.prepare (fs, 16.0);
        for (auto& s : sides_)
        {
            s.split.set (fs, 200.0, 3000.0);
            s.bright.highpass (fs, 3000.0, kButterworth); s.clean.highpass (fs, 3000.0, kButterworth);
            s.over.setFactor (factor);
            s.level.prepare (fs); s.level.set (0.2, 30.0);
            s.delay.prepare (ahead_); s.dry.prepare (ahead_);
        }
        hasBands (3);
        planner_.prepare (ahead_); planner_.setRelease (fs, 80.0);
        for (auto* g : { &shine_, &level_, &mix_, &make_, &slope_, &limit_ }) g->prepare (fs, 12.0);
        for (auto& g : threshold_) g.prepare (fs, 12.0);
        for (auto& g : eqDb_) g.prepare (fs / kStep, 20.0);
        watch_.prepare (fs);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &shine_, &level_, &mix_, &make_, &slope_, &limit_ }) g->snap();
        for (auto& g : threshold_) g.snap();
        for (auto& g : eqDb_) g.snap();
        for (auto& f : follower_) f.reset();
        for (auto& s : sides_) { s.split.reset(); s.bright.reset(); s.clean.reset(); s.over.reset(); s.level.reset(); s.delay.reset(); s.dry.reset(); for (auto& q : s.eq) q.reset(); }
        planner_.setLength (ahead_);
        place(); counter_ = 0; watch_.reset();
        show (0.0, 0.0, 0.0);
    }
    int latencySamples() const noexcept override { return ahead_; }

    void process (Block& b) noexcept override
    {
        if (watch_.starts (b)) sides_[1] = sides_[0];
        const bool stereo = watch_.two();
        const int channels = stereo ? 2 : 1;
        double held = 0.0;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0)
            {
                counter_ = kStep;
                if (eqDb_[0].moving() || eqDb_[1].moving() || eqDb_[2].moving()) { for (auto& g : eqDb_) g.next(); place(); }
            }
            const double in[2] { b.left[i], b.right[i] };
            double x[2][3], y[2] {};
            for (int c = 0; c < channels; ++c) sides_[(size_t) c].split.process (in[c], x[c]);
            const double slope = slope_.next();
            for (int n = 0; n < 3; ++n)
            {
                auto& f = follower_[(size_t) n];
                const double heard = stereo ? std::max (std::abs (x[0][n]), std::abs (x[1][n])) : std::abs (x[0][n]);
                const double gr = f.follow (kneeReduction (f.levelDb (heard), threshold_[(size_t) n].next(), slope, 6.0));
                const double g = gr > 0.0 ? fromDb (-gr) : 1.0;
                for (int c = 0; c < channels; ++c) y[c] += g * x[c][n];
            }
            const double shine = shine_.next(), make = make_.next(), o = level_.next(), limit = limit_.next(), wet = mix_.next();
            double peak = 0.0;
            for (int c = 0; c < channels; ++c)
            {
                auto& s = sides_[(size_t) c];
                double v = make * (y[c] + (shine > 0.0 ? shine * sparkle (s, y[c]) : 0.0));
                for (auto& q : s.eq) v = q.process (v);
                y[c] = v;
                peak = std::max (peak, std::abs (v));
                s.delay.push (v); s.dry.push (in[c]);
            }
            const double gr = planner_.process (std::max (0.0, toDb (peak) - limit));
            const double g = gr > 0.0 ? fromDb (-gr) : 1.0;
            float* out[2] { b.left + i, b.right + i };
            for (int c = 0; c < channels; ++c)
            {
                const auto& s = sides_[(size_t) c];
                *out[c] = toFloat (wet * o * g * s.delay.tap (ahead_) + (1.0 - wet) * s.dry.tap (ahead_));
            }
            if (! stereo) *out[1] = *out[0];
            held = gr;
        }
        show (held + std::max ({ follower_[0].value(), follower_[1].value(), follower_[2].value() }), held + follower_[0].value(), held + follower_[1].value(), held + follower_[2].value());
    }

protected:
    void update (int index) noexcept override
    {
        const auto& t = coatTypes()[(size_t) choice (type)];
        switch (index)
        {
            case type: case dynamics: case tone:
            {
                // Up: lower thresholds, steeper ratio, and half of what that costs given back.
                const double d = value (dynamics), ratio = 1.0 + (t.ratio - 1.0) * std::pow (2.0, d / 20.0);
                double sum = 0.0;
                for (int n = 0; n < 3; ++n) { threshold_[(size_t) n].set (t.threshold[n] - kReach[n] - 0.75 * d); sum += t.threshold[n] / 3.0; }
                slope_.set (1.0 - 1.0 / ratio);
                limit_.set (t.limit);
                // Make-up for a signal that peaks 18 dB above the mean threshold at Dynamics 0.
                make_.set (dsp::dbToGain (std::clamp (0.5 * (1.0 - 1.0 / t.ratio) * (-6.0 - sum) + 0.375 * d, -10.0, 15.0)));
                eqDb_[0].set (t.eq[0] - 0.5 * value (tone));
                eqDb_[1].set (t.eq[1]);
                eqDb_[2].set (t.eq[2] + 0.5 * value (tone));
                break;
            }
            case natural:
            {
                // A second harmonic 30 dB below the highs at 0, none at +50.
                const double n = value (natural);
                shine_.set (n >= 49.95 ? 0.0 : dsp::dbToGain (-30.0 - 0.3 * n) * std::min (1.0, (50.0 - n) / 10.0));
                break;
            }
            case level: level_.set (dsp::dbToGain (value (level))); break;
            case mix:   mix_.set (0.01 * value (mix)); break;
            default:    break;
        }
    }

private:
    static constexpr double kReach[3] { 0.0, 1.0, 16.0 };  // the highest band of a guitar is weaker and starts to be held earlier, dB
    struct Side
    {
        ThreeBands split;
        dsp::Biquad bright, clean, eq[3];
        dsp::Oversampler over;
        dsp::Envelope level;
        dsp::DelayLine delay, dry;
    };
    // x^2 over the level of x: an octave up at the same strength as x, loud or soft.
    double sparkle (Side& s, double x) noexcept
    {
        const double h = s.bright.process (x), e = s.level.process (std::abs (h)) + 1.0e-7;
        return s.clean.process (s.over.process (h, [e] (double v) { return std::min (2.0 * v * v / e, 4.0 * e); }));
    }
    void place() noexcept
    {
        for (auto& s : sides_)
        {
            s.eq[0].lowShelf (fs_, 180.0, kButterworth, eqDb_[0].value());
            s.eq[1].peak (fs_, 750.0, 0.8, eqDb_[1].value());
            s.eq[2].highShelf (fs_, 3500.0, kButterworth, eqDb_[2].value());
        }
    }

    double fs_ = 48000.0;
    int ahead_ = 48, counter_ = 0;
    SideWatch watch_;
    std::array<Side, 2> sides_;
    std::array<DbFollower, 3> follower_;
    std::array<Glide, 3> threshold_, eqDb_;
    PeakPlanner planner_;
    Glide shine_, level_, mix_, make_, slope_, limit_;
};
} // namespace

void addFinalCoat (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.mastering";
    i.name = "Final Coat";
    i.reference = "BOSS GT-1000 MASTERING FX";
    i.method = Method::behavioural;
    i.note = "The guide names the parts of the chain (multiband compressor, limiter, enhancer, equalizer) and describes each type in one sentence. All numbers are ours and follow those sentences; the high band is held from 16 dB further down than the low one. "
             "Level and Mix are additions. One millisecond of latency.";
    std::vector<std::string> names;
    for (const auto& t : coatTypes()) names.push_back (t.name);
    i.params = { choices ("type", "Type", names, 0), linear ("dynamics", "Dynamics", Unit::none, -20.0f, 20.0f, 0.0f), linear ("tone", "Tone", Unit::none, -6.0f, 6.0f, 0.0f),
                 linear ("natural", "Natural", Unit::none, -50.0f, 50.0f, 0.0f), linear ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f), mixParam() };
    addBlock<FinalCoat> (r, i);
}
} // namespace mr::dynamics
