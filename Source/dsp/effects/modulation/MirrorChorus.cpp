// One or two delay lines on one oscillator: while the first gets longer the second gets
// shorter, and they meet twice per turn.
#include "Bucket.h"
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
struct MirrorControl { double clockA, clockB, dry, one, two; };

struct MirrorVoice
{
    // The ceiling gives 1 % of distortion for 1.1 V rms at 100 Hz.
    static constexpr double kCeiling = 4.6, kNoise = 0.1e-3;

    void prepare (double rate, int side)
    {
        *this = MirrorVoice();
        // Together a Butterworth low-pass of fourth order, half of it on either side of the lines.
        before.lowpass (rate, kTop, 0.5412);
        for (auto& f : after) f.lowpass (rate, kTop, 1.3066);
        bottom.highpass (rate, kBottom, 0.7071);
        a.prepare ({ 1024, kCeiling, kNoise }, rate, 0xA11Cu + (uint32_t) side);
        b.prepare ({ 1024, kCeiling, kNoise }, rate, 0xB11Cu + (uint32_t) side);
    }
    void reset() noexcept { before.reset(); for (auto& f : after) f.reset(); bottom.reset(); a.reset(); b.reset(); }
    double run (double x, const MirrorControl& c) noexcept
    {
        const double into = before.process (x);
        const double wet = c.one * after[0].process (a.process (into, c.clockA)) + c.two * after[1].process (b.process (into, c.clockB));
        return c.dry * x + bottom.process (wet);
    }
    static constexpr double kTop = 5600.0, kBottom = 80.0;
    dsp::Biquad before, bottom;
    std::array<dsp::Biquad, 2> after;
    Bucket a, b;
};

class MirrorChorus : public MonoPedal<MirrorVoice, MirrorControl>
{
public:
    enum Param { speed, depth, mix, type, headroom, level, spread, notes };
    using MonoPedal::MonoPedal;

private:
    static constexpr double kRest = 6.0;               // milliseconds, where the lines meet

    void build() override
    {
        MonoPedal::build();
        turn_.prepare (fs());
        half_.seconds (fs(), 0.02); second_.seconds (fs(), 0.02);
    }
    void clear() noexcept override { MonoPedal::clear(); turn_.reset(); half_.snap (wanted_); second_.snap (picked (type) == 0 ? 1.0 : 0.0); }
    void dials() noexcept override
    {
        const double hz = sweepHz (notes, value (speed), 0.05, 20.0);
        turn_.setHz (hz);
        wanted_ = 0.5 * chorusWidthMs (hz, value (depth) / 100.0);
        offset_ = value (spread) / 360.0;
        const double g = dsp::dbToGain (value (headroom));
        const Blend b (value (mix));
        to (in_, g); to (out_, dsp::dbToGain (value (level)) / g); to (dry_, b.dry); to (wet_, b.wet);
    }
    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void sweep() noexcept override
    {
        const double h = half_.next (wanted_), two = second_.next (picked (type) == 0 ? 1.0 : 0.0), dry = dry_.next(), wet = wet_.next();
        for (size_t s = 0; s < 2; ++s)
        {
            const double u = h * triangle (turn_.at ((double) s * offset_));
            // One line alone carries what two share.
            hear_[s] = { 512.0e3 / (kRest + u), 512.0e3 / (kRest - u), dry, wet * (0.78 - 0.23 * two), wet * 0.55 * two };
        }
        turn_.advance();
    }
    MirrorControl control (int s) noexcept override { return hear_[(size_t) s]; }

    Phase turn_;
    Lag half_, second_;
    Ramp dry_, wet_;
    std::array<MirrorControl, 2> hear_ {};
    double wanted_ = 0.0, offset_ = 0.0;
};
} // namespace

void addMirrorChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.mirror-chorus";
    i.name = "Mirror Chorus";
    i.reference = "Ampeg Liquifier";
    i.method = Method::behavioural;
    i.note = "Bandwidth, distortion level and mixing follow the owner's manual. No schematic is public: the resting delay of 6 ms, the sweep of up to 3.5 ms to either side and the filter orders are choices. "
             "Fully wet the two lines pass each other, which flanges through zero. Level, Spread and Note are additions, Single comes from the source model.";
    i.params = {
        hertz ("rate", "Rate", 0.05f, 10.0f, 0.8f, 0.255f, true),
        percent ("depth", "Depth", 90.0f),
        percent ("mix", "Effect Level", 50.0f),
        choice ("type", "Type", { "Dual", "Single" }, 0),
        decibels ("headroom", "Headroom", -12.0f, 12.0f, 0.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<MirrorChorus> (r, i);
}
} // namespace mr::modulation
