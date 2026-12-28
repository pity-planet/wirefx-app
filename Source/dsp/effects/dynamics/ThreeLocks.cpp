// A limiter for each of three bands behind one set of knobs.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class ThreeLocks final : public DynBlock
{
public:
    enum Param { threshold, ratio, level, attack, release, mix };
    explicit ThreeLocks (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        hasBands (3);
        for (auto& f : follower_) f.prepare (fs, 16.0);
        for (auto& s : split_) s.set (fs, 150.0, 1200.0);
        for (auto* g : { &threshold_, &slope_, &level_, &mix_ }) g->prepare (fs, 12.0);
        watch_.prepare (fs);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &threshold_, &slope_, &level_, &mix_ }) g->snap();
        for (auto& f : follower_) f.reset();
        for (auto& s : split_) s.reset();
        watch_.reset();
        show (0.0, 0.0, 0.0);
    }
    void process (Block& b) noexcept override
    {
        if (watch_.starts (b)) split_[1] = split_[0];
        const bool stereo = watch_.two();
        for (int i = 0; i < b.numSamples; ++i)
        {
            double x[2][3], y[2] {};
            split_[0].process (b.left[i], x[0]);
            if (stereo) split_[1].process (b.right[i], x[1]);
            const double t = threshold_.next(), s = slope_.next(), wet = mix_.next(), o = level_.next();
            for (int n = 0; n < 3; ++n)
            {
                constexpr double offset[3] { 0.0, -4.0, -10.0 };
                auto& f = follower_[(size_t) n];
                const double heard = stereo ? std::max (std::abs (x[0][n]), std::abs (x[1][n])) : std::abs (x[0][n]);
                const double gr = f.follow (kneeReduction (f.levelDb (heard), t + offset[n], s, 0.0));
                // The dry share is the sum of the bands: same phase, no comb.
                const double g = wet * o * (gr > 0.0 ? fromDb (-gr) : 1.0) + 1.0 - wet;
                y[0] += g * x[0][n];
                if (stereo) y[1] += g * x[1][n];
            }
            b.left[i] = toFloat (y[0]); b.right[i] = stereo ? toFloat (y[1]) : b.left[i];
        }
        show (std::max ({ follower_[0].value(), follower_[1].value(), follower_[2].value() }), follower_[0].value(), follower_[1].value(), follower_[2].value());
    }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case threshold: threshold_.set (value (threshold)); break;
            case ratio:     slope_.set (ratioSlope (choice (ratio))); break;
            case level:     level_.set (dsp::dbToGain (value (level))); break;
            case attack: case release:
            {
                constexpr double a[3] { 2.0, 1.0, 0.5 }, r[3] { 1.5, 1.0, 0.7 };
                for (int n = 0; n < 3; ++n) follower_[(size_t) n].setTimes (a[n] * value (attack), r[n] * value (release));
                break;
            }
            case mix: mix_.set (0.01 * value (mix)); break;
            default:  break;
        }
    }

private:
    std::array<ThreeBands, 2> split_;
    std::array<DbFollower, 3> follower_;
    Glide threshold_, slope_, level_, mix_;
    SideWatch watch_;
};
} // namespace

void addThreeLocks (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.multi-limiter";
    i.name = "Three Locks";
    i.reference = "BOSS GT-1B LIMITER, type MULTI";
    i.method = Method::behavioural;
    i.note = "Closed effect. Published: low, mid and high are limited separately with preset internal values and one set of knobs. Splits at 150 Hz and 1.2 kHz and the offsets between the bands are ours. Mix is an addition.";
    i.params = { linear ("threshold", "Threshold", Unit::decibel, -60.0f, 0.0f, -20.0f), choices ("ratio", "Ratio", ratioSteps(), 13), linear ("level", "Level", Unit::decibel, -24.0f, 24.0f, 8.0f),
                 logParam ("attack", "Attack", Unit::milliseconds, 0.1f, 50.0f, 3.0f, 3.0f), logParam ("release", "Release", Unit::milliseconds, 10.0f, 1000.0f, 120.0f, 120.0f), mixParam() };
    addBlock<ThreeLocks> (r, i);
}
} // namespace mr::dynamics
