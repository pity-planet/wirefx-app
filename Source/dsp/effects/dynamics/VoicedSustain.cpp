// A sustainer with five voices: a gain that lifts what is quiet up to a target, and what
// each voice does to the tone on the way.
#include "ToneTilt.h"

namespace mr::dynamics
{
namespace
{
constexpr int kStep = 8;                    // samples between two sets of filter coefficients

class VoicedSustain final : public DynBlock
{
public:
    enum Param { sustain, attack, level, tone, ratio, directMix, voice };
    enum Voice { stereo, light, hiBand, fat, mild };
    explicit VoicedSustain (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        for (auto& f : follower_) f.prepare (fs, 16.0);
        for (auto& s : split_) s.set (fs, 2000.0);
        for (auto* g : { &most_, &start_, &slope_, &level_, &direct_ }) g->prepare (fs, 12.0);
        tilt_.prepare (fs); dip_.prepare (fs);
        watch_.prepare (fs);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &most_, &start_, &slope_, &level_, &direct_ }) g->snap();
        for (auto& f : follower_) f.reset();
        for (auto& s : split_) s.reset();
        for (auto& c : colour_) c.reset();
        voice_ = wanted_; dip_.reset();
        tilt_.reset(); shape (0.0); counter_ = 0; watch_.reset();
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        if (watch_.starts (b)) { split_[1] = split_[0]; colour_[1] = colour_[0]; tilt_.copy(); }
        const bool stereo = watch_.two();
        const int channels = stereo ? 2 : 1;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0) { counter_ = kStep; if (voice_ >= fat) shape (follower_[0].value()); }
            tilt_.tick();
            const double in[2] { b.left[i], b.right[i] };
            const double most = most_.next(), start = start_.next(), s = slope_.next(), d = direct_.next();
            if (dip_.next (voice_ != wanted_)) change();
            const double o = level_.next() * dip_.gain();
            double y[2] {};
            if (voice_ == hiBand)
            {
                double low[2] {}, high[2] {};
                for (int c = 0; c < channels; ++c) split_[(size_t) c].process (in[c], low[c], high[c]);
                // The top starts to compress 8 dB earlier.
                const double g0 = fromDb (most - follower_[0].follow (kneeReduction (follower_[0].levelDb (std::max (std::abs (low[0]), std::abs (low[1]))), start, s, 6.0)));
                const double g1 = fromDb (most - follower_[1].follow (kneeReduction (follower_[1].levelDb (std::max (std::abs (high[0]), std::abs (high[1]))), start - 8.0, s, 6.0)));
                for (int c = 0; c < channels; ++c) y[c] = g0 * low[c] + g1 * high[c];
            }
            else
            {
                const double heard = stereo ? std::max (std::abs (in[0]), std::abs (in[1])) : std::abs (in[0]);
                const double g = fromDb (most - follower_[0].follow (kneeReduction (follower_[0].levelDb (heard), start, s, 6.0)));
                for (int c = 0; c < channels; ++c) { y[c] = g * in[c]; if (voice_ >= fat) y[c] = colour_[(size_t) c].process (y[c]); }
            }
            for (int c = 0; c < channels; ++c) y[c] = o * tilt_.process (c, y[c]) + d * in[c];
            b.left[i] = toRails (y[0]); b.right[i] = stereo ? toRails (y[1]) : b.left[i];
        }
        show (voice_ == hiBand ? std::max (follower_[0].value(), follower_[1].value()) : follower_[0].value());
    }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case sustain: case ratio: case voice:
            {
                const double s = 0.01 * value (sustain);
                wanted_ = choice (voice);
                // Quiet signals get all of the gain; a signal at the target gets none.
                const double most = (wanted_ == light ? 15.0 : 30.0) * s, slope = ratioSlope (choice (ratio));
                const double target = -14.0 * std::min (1.0, 5.0 * s);
                most_.set (most); slope_.set (slope);
                start_.set (slope > 0.0 ? target - most / slope : 200.0);
                break;
            }
            case attack:
                // How much of the pick gets through before the gain drops.
                for (auto& f : follower_) f.setTimes (0.5 * std::pow (60.0, 0.01 * value (attack)), 500.0);
                break;
            case level:     level_.set (dsp::dbToGain (value (level))); break;
            case tone:      tilt_.set (value (tone)); break;
            case directMix: direct_.set (0.01 * value (directMix)); break;
            default:        break;
        }
    }

private:
    // Another voice, in the moment in which nothing is heard.
    void change() noexcept
    {
        voice_ = wanted_;
        follower_[1] = follower_[0];                          // same length, so nothing is allocated
        for (auto& x : split_) x.reset();
        for (auto& c : colour_) c.reset();
        shape (follower_[0].value());
    }
    // Fat and Mild change the tone in step with the reduction, up to 20 dB of it.
    void shape (double reduction) noexcept
    {
        const double k = std::min (1.0, reduction / 20.0);
        for (auto& c : colour_) if (voice_ == mild) c.highShelf (fs_, 2500.0, kButterworth, -8.0 * k); else c.peak (fs_, 500.0, 0.7, 6.0 * k);
    }
    double fs_ = 48000.0;
    int voice_ = 0, wanted_ = 0, counter_ = 0;
    SwitchDip dip_;
    SideWatch watch_;
    std::array<DbFollower, 2> follower_;
    std::array<SplitPole, 2> split_;
    std::array<dsp::Biquad, 2> colour_;
    ToneTilt tilt_;
    Glide most_, start_, slope_, level_, direct_;
};
} // namespace

void addVoicedSustain (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.pedal-voices";
    i.name = "Voiced Sustain";
    i.reference = "BOSS COMP types HI-BAND, LIGHT, FAT, MILD, STEREO";
    i.method = Method::behavioural;
    i.note = "The five types share one control panel and differ by one published sentence each. Filters and numbers behind those sentences are not published and are ours.";
    i.params = { percent ("sustain", "Sustain", 50.0f), percent ("attack", "Attack", 50.0f), linear ("level", "Level", Unit::decibel, -24.0f, 12.0f, 5.0f), toneKnob(),
                 choices ("ratio", "Ratio", ratioSteps(), 10), percent ("directMix", "Direct Mix", 0.0f), choices ("voice", "Voice", { "Stereo", "Light", "Hi-Band", "Fat", "Mild" }, 0) };
    addBlock<VoicedSustain> (r, i);
}
} // namespace mr::dynamics
