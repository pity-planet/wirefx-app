// Worked example for circuit blocks: see Docs/EFFECT_GUIDE.md.
#include "../../core/CircuitEffect.h"

namespace mr
{
namespace
{
// Soft-clipping overdrive: diodes inside the feedback loop of a non-inverting
// op-amp, followed by an active tone stage.
class MossDrive : public CircuitEffect
{
public:
    enum Param { drive, tone, level, numParams };
    MossDrive() : CircuitEffect (numParams, 4) {}

protected:
    void build (circuit::Circuit& c) override
    {
        using circuit::Taper;
        c.input ("in");
        c.supply ("vref", "0", 4.5);
        const circuit::OpAmpModel opamp { 2.0e4, 8.0, 1.5 }; // bipolar op-amp on a 9 V supply

        // Input buffer. The emitter follower is linear at these levels, so it is
        // an ideal follower here; its coupling network is kept.
        c.C ("in", "b", 20.0e-9);  c.R ("b", "vref", 510.0e3);
        c.opampIdeal ("b", "e", "e");

        // Clipping stage.
        c.C ("e", "p", 1.0e-6);    c.R ("p", "vref", 10.0e3);
        c.opamp ("p", "m", "x", opamp);
        c.R ("m", "g", 4.7e3);     c.C ("g", "0", 47.0e-9);
        c.R ("m", "f", 51.0e3);    drive_ = c.rheostat ("f", "x", 500.0e3, Taper::audio);
        // 51 pF, and 11.3 pF for the end of the op-amp's bandwidth: a gain that falls from 3 MHz on acts in this
        // stage like 1 / (2 pi * 3 MHz * 4.7 k) across the feedback, whatever Drive says.
        c.C ("m", "x", 62.3e-12);
        c.diodePair ("m", "x", {}, {});

        // Tone stage: the wiper moves one shunt network from the input side
        // (treble cut) to the feedback side (treble lift).
        c.R ("x", "q", 1.0e3);     c.C ("q", "0", 220.0e-9);  c.R ("q", "vref", 10.0e3);
        tone_ = c.pot ("q", "w", "n", 20.0e3, Taper::linear);
        c.R ("w", "s", 220.0);     c.C ("s", "0", 220.0e-9);
        c.opamp ("q", "n", "y", opamp);
        c.R ("n", "y", 1.0e3);

        // Level and output coupling.
        c.R ("y", "z", 1.0e3);     c.C ("z", "t", 1.0e-6);
        level_ = c.pot ("0", "o", "t", 100.0e3, Taper::linear);
        c.R ("o", "0", 510.0e3);
        c.output ("o");
    }

    void control (circuit::Circuit& c, int index, double value) noexcept override
    {
        const int pots[numParams] { drive_, tone_, level_ };
        const double x = value / 10.0;
        c.setPot (pots[index], index == tone ? equalizerTrack (x) : x);
    }

private:
    // The 20 k of the Tone knob has the track of an equaliser (taper W or G): slow at both ends, where all of the
    // effect lies, and quick through the middle. A straight one leaves the knob dead between 2 and 8.
    static double equalizerTrack (double x) noexcept
    {
        using circuit::Taper; using circuit::taperFraction;
        return x < 0.5 ? 0.5 * taperFraction (Taper::audio, 2.0 * x) : 1.0 - 0.5 * taperFraction (Taper::audio, 2.0 * (1.0 - x));
    }

    int drive_ = 0, tone_ = 0, level_ = 0;
};
} // namespace

void addMossDrive (Registry& r)
{
    EffectInfo i;
    i.id = "drive.moss";
    i.name = "Moss Drive";
    i.category = "Drive";
    i.reference = "Ibanez TS808 Tube Screamer; Maxon OD808 Overdrive";
    i.method = Method::circuit;
    i.note = "Op-amp, clipping diodes and tone network solved from component values. "
             "The two transistor buffers are treated as ideal followers. "
             "Drive has an audio track, Level a straight one and Tone the S-shaped one of an equaliser, as on the original; "
             "the exact bend of the last is our reading.";
    i.params = {
        { "drive", "Drive", Unit::none, 0.0f, 10.0f, 5.0f },
        { "tone",  "Tone",  Unit::none, 0.0f, 10.0f, 5.0f },
        { "level", "Level", Unit::none, 0.0f, 10.0f, 9.5f },
    };
    r.add ({ i, [] { return std::make_unique<MossDrive>(); } });
}
} // namespace mr
