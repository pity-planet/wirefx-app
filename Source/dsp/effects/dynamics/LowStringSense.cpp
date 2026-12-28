// A bass compressor that knows which note is played: it finds the fundamental, lays its one
// split above it, and holds what is below by its steady level and the strings and
// fingers above by their peaks, with the front of every note let through.
#include "ToneTilt.h"

#include "../drive/Shapes.h"
#include "../fuzz/Shapers.h"

namespace mr::dynamics
{
namespace
{
class LowStringSense final : public DynBlock
{
public:
    enum Param { threshold, attack, level, tone, ratio, directMix };
    explicit LowStringSense (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        for (auto& s : sides_) s.sense.prepare (fs);
        note_.prepare (fs);
        fingers_.prepare (fs, 16.0);
        for (auto* g : { &threshold_, &slope_, &level_, &direct_ }) g->prepare (fs, 12.0);
        tilt_.prepare (fs); watch_.prepare (fs);
        ease_ = 1.0 - std::exp (-1000.0 / (4.0 * fs));
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &threshold_, &slope_, &level_, &direct_ }) g->snap();
        note_.reset(); fingers_.reset(); corner_ = kRest;
        for (auto& s : sides_) { s.split.reset(); s.split.set (fs_, corner_); s.sense.reset(); }
        body_ = lowGain_ = highGain_ = 0.0; counter_ = 0;
        tilt_.reset(); watch_.reset();
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        if (watch_.starts (b)) { sides_[1] = sides_[0]; tilt_.copy(); }
        const bool stereo = watch_.two();
        const int channels = stereo ? 2 : 1;
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double in[2] { b.left[i], b.right[i] };
            note_.process (0.5 * (in[0] + in[1]));
            if (--counter_ <= 0)
            {
                counter_ = kEvery;
                const double period = note_.period(), wanted = period > 0.0 ? std::clamp (kAbove * fs_ / period, 70.0, 700.0) : kRest;
                if (std::abs (wanted - corner_) > 0.002 * corner_) { corner_ += 0.08 * std::min (1.0, 48000.0 / fs_) * (wanted - corner_); for (auto& s : sides_) s.split.set (fs_, corner_); }
            }
            tilt_.tick();
            double low[2] {}, high[2] {}, steady = 0.0, peak = 0.0;
            for (int c = 0; c < channels; ++c)
            {
                auto& s = sides_[(size_t) c];
                const auto part = s.split.process (in[c]);
                low[c] = part.low; high[c] = part.high;
                steady = std::max (steady, s.sense.process (part.low)); peak = std::max (peak, std::abs (part.high));
            }
            const double t = threshold_.next(), s = slope_.next(), o = level_.next(), d = direct_.next();
            const double body = kneeReduction (toDb (steady), t, s, 0.0);
            body_ += (body > body_ ? up_ : down_) * (body - body_);
            // The fingers are heard 6 dB earlier. They may stand apart from the body, but not by more than 7 dB.
            const double own = fingers_.follow (kneeReduction (fingers_.levelDb (peak), t - std::min (-2.0, -0.3 * t), s, 3.0));
            const double top = body_ > 0.0 ? std::clamp (own, body_ - kApart, body_ + kApart) : std::min (own, kApart);
            lowGain_ += ease_ * (-body_ - lowGain_); highGain_ += ease_ * (-top - highGain_);
            const double g0 = fromDb (lowGain_), g1 = fromDb (highGain_);
            double y[2] {};
            for (int c = 0; c < channels; ++c) y[c] = o * tilt_.process (c, g0 * low[c] + g1 * high[c]) + d * in[c];
            b.left[i] = toFloat (y[0]); b.right[i] = stereo ? toFloat (y[1]) : b.left[i];
        }
        show (std::max (0.0, -std::min (lowGain_, highGain_)));
    }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case threshold: threshold_.set (-0.5 * value (threshold)); break;
            case ratio:     slope_.set (ratioSlope (choice (ratio))); break;
            case attack:
            {
                const double ms = std::pow (30.0, 0.01 * value (attack));
                up_ = 1.0 - std::exp (-1000.0 / (0.8 * ms * fs_)); down_ = 1.0 - std::exp (-1000.0 / (380.0 * fs_));
                fingers_.setTimes (5.0 * ms, 70.0);
                break;
            }
            case level:     level_.set (dsp::dbToGain (value (level))); break;
            case tone:      tilt_.set (value (tone)); break;
            case directMix: direct_.set (0.01 * value (directMix)); break;
            default:        break;
        }
    }

private:
    static constexpr int kEvery = 32;
    static constexpr double kRest = 160.0, kAbove = 1.7, kApart = 12.0;     // Hz without a note; split over fundamental; dB
    struct Side { drive::Split split; drive::Quadrature sense; };
    double fs_ = 48000.0, corner_ = kRest, body_ = 0.0, lowGain_ = 0.0, highGain_ = 0.0, up_ = 1.0, down_ = 1.0, ease_ = 1.0;
    std::array<Side, 2> sides_;
    fuzz::PeriodFinder note_;
    DbFollower fingers_;
    Glide threshold_, slope_, level_, direct_;
    ToneTilt tilt_;
    SideWatch watch_;
    int counter_ = 0;
};
} // namespace

void addLowStringSense (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.register-bass";
    i.name = "Low String Sense";
    i.reference = "BOSS X-BASS COMP / X-BASS COMPRESSOR";
    i.method = Method::behavioural;
    i.note = "Follows a closed process that treats pitch ranges separately. Only the idea and the controls are published. Ours finds the fundamental and splits 1.7 times above it: the body is held by its steady level, the strings and fingers above by their peaks, never more than 7 dB apart. A higher Threshold compresses more, as on the original.";
    i.params = { percent ("threshold", "Threshold", 50.0f), percent ("attack", "Attack", 50.0f), linear ("level", "Level", Unit::decibel, -24.0f, 12.0f, 7.0f), toneKnob(),
                 choices ("ratio", "Ratio", ratioSteps(), 10), percent ("directMix", "Direct Mix", 0.0f) };
    addBlock<LowStringSense> (r, i);
}
} // namespace mr::dynamics
