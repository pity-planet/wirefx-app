// One or two voices a few cents beside the played pitch, and nothing that moves.
#include "Movement.h"
#include "PartialTurner.h"

namespace mr::modulation
{
namespace
{
using namespace movement;

class StillDetune : public ModEffect
{
public:
    enum Param { detune, mix, voices, lowcut, highcut, level, width, delay };
    explicit StillDetune (const EffectInfo& i) : ModEffect (i, 1) {}
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Voices behind, ms"; }
    float readout (int) const noexcept override { return (float) (1000.0 * turner_.behind() / fs() + target (delay)); }

private:
    void build() override
    {
        turner_.prepare (fs());
        for (auto& s : side_) { s.before.prepare ((int) (0.042 * fs())); s.band.prepare (fs()); }
        later_.prepare (fs(), 20.0);
    }
    void clear() noexcept override
    {
        turner_.reset();
        for (auto& s : side_) { s.before.reset(); s.band.reset(); }
        later_.snap (wantedLater());
    }
    double wantedLater() const noexcept { return 0.001 * value (delay) * fs(); }
    void dials() noexcept override
    {
        const bool two = picked (voices) == 1;
        const double apart = two ? value (width) / 100.0 : 0.0, share = two ? std::sqrt (0.5) : 1.0;
        const Place first (-apart), second (apart);
        turner_.set (0, centsToRatio (value (detune)), share * first.left, share * first.right);
        turner_.set (1, centsToRatio (-value (detune)), two ? share * second.left : 0.0, two ? share * second.right : 0.0);
        const EvenBlend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet); to (level_, dsp::dbToGain (value (level)));
        for (auto& s : side_) s.band.set (value (lowcut), value (highcut));
    }
    void frame (double& l, double& r) noexcept override
    {
        if (! later_.busy() && std::abs (wantedLater() - later_.now()) > 0.5) later_.to (wantedLater());
        std::array<double, 2> x { l, r };
        for (size_t s = 0; s < 2; ++s)
        {
            // Whole samples, so that no treble is lost, and none at all at zero.
            dsp::DelayLine& before = side_[s].before;
            before.push (x[s]);
            x[s] = later_.next ([&before] (double d) noexcept { return before.tap ((int) (d + 0.5)); });
        }
        later_.advance();
        turner_.process (x[0], x[1]);
        const double level = level_.next(), dry = level * dry_.next(), wet = level * wet_.next();
        l = dry * l + wet * side_[0].band.process (x[0]);
        r = dry * r + wet * side_[1].band.process (x[1]);
    }

    struct Side { dsp::DelayLine before; parts::WetBand band; };
    std::array<Side, 2> side_;
    PartialTurner turner_;
    Jump later_;
    Ramp dry_, wet_, level_;
};
} // namespace

void addStillDetune (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.still-detune";
    i.name = "Still Detune";
    i.method = Method::behavioural;
    i.note = "Our own shifter for small intervals, as neither the method nor the controls of the source are published. It takes the sound apart into its partials and turns each of them on by the same share of its own frequency, so chords stay in tune; the levels of partials closer than 30 Hz waver by a few decibels. "
             "The direct sound has no delay and the block reports none; the detuned voices follow it by 32 ms (at 48 kHz) plus Delay, which the readout shows. "
             "With two voices one is above and one below. Level, Width and Delay are additions.";
    i.params = {
        dial ("detune", "Detune", Unit::cents, -50.0f, 50.0f, 16.0f),
        percent ("mix", "Blend", 50.0f),
        choice ("voices", "Voices", { "1", "2" }, 1),
        hertz ("lowcut", "Low Cut", 20.0f, 800.0f, 20.0f, 0.348f, false),
        hertz ("highcut", "High Cut", 500.0f, 20000.0f, 20000.0f, 0.348f, false),
        decibels ("level", "Level", -12.0f, 12.0f, -1.0f),
        percent ("width", "Width", 60.0f),
        dial ("delay", "Delay", Unit::milliseconds, 0.0f, 40.0f, 12.0f, 1.0f, true),
    };
    addBlock<StillDetune> (r, i);
}
} // namespace mr::modulation
