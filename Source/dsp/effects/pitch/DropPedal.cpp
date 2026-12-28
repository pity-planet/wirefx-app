// The pedal that tunes a whole guitar down: nine settings on one knob and nothing else.
#include "BandSplicer.h"

namespace mr::pitch
{
namespace
{
enum Param : int { pSelector, pFootswitch, pDry, pLevel };

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.lower-deck";
    i.name = "Lower Deck";
    i.category = "Pitch";
    i.reference = "DigiTech Drop";
    i.method = Method::behavioural;
    i.note = "The nine settings, the band of 20 Hz to 11 kHz and a dry sound that is only there with OCT + DRY follow the owner's manual (pages 1, 2, 3 and 5). "
             "The delay is what a player measured on the pedal: 17.3 ms one semitone down, 12.7 ms an octave down; between the two it runs with the ratio, which is our reading. "
             "How the program works is not published: ten bands that are spliced each for itself are ours. "
             "The Momentary switch is left out: whether the footswitch holds or latches is set where it is assigned. Dry and Level are additions.";
    i.params = {
        pick ("selector", "Effect Selector", { "1", "2", "3", "4", "5", "6", "7", "OCT", "OCT + DRY" }, 1),
        toggle ("footswitch", "Effect", true),
        knob ("dry", "Dry", Unit::decibel, -24.0f, 6.0f, 0.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
    };
    return i;
}

class LowerDeck : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override { shifter_.setSpeed (ratio()); shifter_.setDelay (delayFor (ratio())); shifter_.reset(); for (auto* g : { &wet_, &dry_, &through_ }) g->snap(); }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double y = wet_.next() * shifter_.process (mono (b, i)), d = dry_.next() + through_.next();
            b.left[i]  = (float) (d * b.left[i]  + y);
            b.right[i] = (float) (d * b.right[i] + y);
        }
        showVoiceDelay (shifter_.delay());
    }
    // With the dry sound beside it the string is heard at once.
    int latencySamples() const noexcept override { return ! isOn (pFootswitch) || whole (pSelector) == 8 ? 0 : (int) std::lround (shifter_.delay()); }
    double tailSeconds() const noexcept override { return 0.09; }

private:
    double ratio() const noexcept { const int s = whole (pSelector); return ratioOf (s < 7 ? -1.0 - s : -12.0); }
    // 17.32 ms at one semitone and 12.68 ms at the octave.
    static double delayFor (double ratio) noexcept { return 7.46 + 10.45 * ratio; }
    void setUp (int) override { shifter_.prepare (fs()); for (auto* g : { &wet_, &dry_, &through_ }) g->prepare (fs(), 4.0); }
    void changed (int) noexcept override
    {
        const bool on = isOn (pFootswitch), both = whole (pSelector) == 8;
        shifter_.setSpeed (ratio()); shifter_.setDelay (delayFor (ratio()));
        wet_.set (on ? gain (pLevel) : 0.0); dry_.set (on && both ? gain (pLevel) * gain (pDry) : 0.0); through_.set (on ? 0.0 : 1.0);
    }

    BandSplicer shifter_;
    Glide wet_, dry_, through_;
};
} // namespace

void addDropPedal (Registry& r) { addBlock<LowerDeck> (r, info()); }
} // namespace mr::pitch
