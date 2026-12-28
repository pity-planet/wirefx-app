// Treadle wahs whose schematics are public: one netlist, a set of parts per pedal.
#include "NetBlock.h"
#include "WahNet.h"

namespace mr::filter
{
namespace
{
// How the treadle turns the pot. The ends say how much of the track lies between
// ground and the wiper with the heel and with the toe down. measured: the curve between them is
// drawn through a pedal measured at both ends and in the middle, not one of the usual tapers.
struct Treadle { Track track; double heel, toe; bool measured = false; };

// 23 % of the way in the middle of the travel, 5 % at a quarter from the toe: the peak climbs evenly under the foot.
double measuredFraction (double t) noexcept
{
    t = std::clamp (t, 0.0, 1.0);
    return t < 0.25 ? 0.2 * t : (t < 0.5 ? 0.05 + 0.72 * (t - 0.25) : 0.23 + 1.54 * (t - 0.5));
}

struct WahSetup { WahValues values; Treadle treadle; bool dampingSwitch = false; };

class TreadleWah : public NetBlock
{
public:
    TreadleWah (const EffectInfo& info, const WahSetup& setup) : NetBlock (info, 2), setup_ (setup)
    {
        const int count = (int) info.params.size();
        max_ = count - 1; min_ = count - 2; level_ = count - 3; mix_ = count - 4;
    }
    double tailSeconds() const noexcept override { return 0.6; } // coupling capacitors

protected:
    enum { position, damping };             // damping only where the switch exists

    void describe (Netlist& n) override
    {
        parts_ = describeWah (n, setup_.values, setup_.dampingSwitch);
        n.input ("in");
        n.output ("top");
    }
    void adjust (Network& net, double t) noexcept override
    {
        const Treadle& w = setup_.treadle;
        const double back = 1.0 - limitedTravel (between (position, t) / 10.0, between (min_, t), between (max_, t));
        net.setPot (parts_.pot, setup_.values.pot, w.toe + (w.heel - w.toe) * (w.measured ? measuredFraction (back) : trackFraction (w.track, back)));
        if (setup_.dampingSwitch) net.setOhms (parts_.damping, selected (damping) == 0 ? 33.0e3 : 100.0e3);
    }
    // Every other sample: what the treadle's steps leave lies around 24 kHz, 70 dB under the
    // tone and out of hearing, and moving costs half.
    int pace() const noexcept override { return 2; }
    Blend blend() const noexcept override { return mixAndLevel (mix_, level_); }

private:
    WahSetup setup_;
    WahParts parts_;
    int mix_ = 0, level_ = 0, min_ = 0, max_ = 0;
};

void addWah (Registry& r, const WahSetup& setup, const char* id, const char* name, const char* reference, const char* note,
             float level, float lowest = -24.0f, Method method = Method::circuit)
{
    EffectInfo i;
    i.id = id; i.name = name; i.category = "Wah"; i.reference = reference; i.note = note; i.method = method;
    i.params = { knob ("position", "Position", 5.0f) };
    if (setup.dampingSwitch) i.params.push_back (choice ("damping", "Damping", { "33 k", "100 k" }, 0));
    i.params.push_back (percent ("mix", "Mix", 100.0f));
    i.params.push_back (decibels ("level", "Level", lowest, 12.0f, level));
    i.params.push_back (percent ("min", "Pedal Min", 0.0f));        // where heel and toe stand, for a foot that never gets that far
    i.params.push_back (percent ("max", "Pedal Max", 100.0f));
    [[maybe_unused]] const bool added = r.add ({ i, [i, setup] { return std::make_unique<TreadleWah> (i, setup); } });
    assert (added);
}
} // namespace

void addRingCoreWah (Registry& r)
{
    addWah (r, { wahs::ringCore(), { Track::softS, 0.98, 0.02 } }, "filter.wah-ring", "Ring Core Wah", "Vox V846",
            "Both transistors, the 530 mH coil and the treadle pot solved from component values. The pot's curve and end stops "
            "are not documented: a soft S curve is used. The source is taken as ideal, so the pedal's load on a pickup is not heard.", -4.0f);
}

void addCubeCoreWah (Registry& r)
{
    addWah (r, { wahs::cubeCore(), { Track::audio, 0.98, 0.02 } }, "filter.wah-cube", "Cube Core Wah", "Thomas Organ Cry Baby (1970s, US-made)",
            "Both transistors, the 511 mH coil and the audio-taper treadle pot solved from component values. "
            "Which of two coils the original carried is not known; the pot's end stops are assumed. As in the hardware, only coil and pot tell it from Ring Core Wah.", -4.0f);
}

void addCupCoreWah (Registry& r)
{
    addWah (r, { wahs::cupCore(), { Track::softS, 0.98, 0.02 }, true }, "filter.wah-cup", "Cup Core Wah", "JEN Cry Baby Super / JEN Cry Baby model 310.001",
            "Both transistors and the 566 mH coil solved from component values. Damping switches the resistor across the coil "
            "between the two values found on boards; the pot's curve is assumed. With 33 k only the coil tells it from Ring Core Wah, as in the hardware.", -4.0f);
}

void addBufferedWah (Registry& r)
{
    addWah (r, { wahs::buffered(), { Track::audio, 0.811, 0.002, true } }, "filter.wah-buffered", "Buffered Wah", "Dunlop Cry Baby GCB-95",
            "Solved from component values. The losses of the coil, the end stops and the curve of the pot are fitted to a pedal measured with the heel down, "
            "half way and with the toe down (464, 838 and 2252 Hz; a Q of 9.4, 4.0 and 1.9); the maker prints 350 Hz to 2.2 kHz. Between these three places the curve is ours. "
            "The input transistor never clips and is an ideal follower.", -4.0f);
}

void addBrightTreadle (Registry& r)
{
    addWah (r, { wahs::bright(), { Track::audio, 0.953, 0.0315 } }, "filter.wah-bright", "Bright Treadle", "Vox V847",
            "Both transistors, the 500 mH coil and the pot solved from component values. The winding resistance of 40 ohm is typical "
            "for the type, not measured. The end stops are fitted to the published sweep. From Cube Core Wah it differs in the emitter resistor, the transistors, the coil and the end stops, no more.", -4.0f);
}

void addDeepTreadle (Registry& r)
{
    addWah (r, { wahs::deep(), { Track::audio, 0.953, 0.0315 } }, "filter.wah-deep", "Deep Treadle", "Vox V847, modified",
            "The V847 circuit with one published set of part changes: lower, wider sweep and more gain. "
            "The changes in the unit the name stands for are not documented, so this is an interpretation.", -5.0f, -24.0f, Method::behavioural);
}

void addLowSwingWah (Registry& r)
{
    addWah (r, { wahs::lowSwing(), { Track::audio, 0.98, 0.02 } }, "filter.wah-low", "Low Swing Wah", "Maestro Boomerang EG-1",
            "Solved from the values of one drawing. The transistors carry house numbers: a current gain of 225 is used. "
            "The original is about 10 dB louder than other wahs, which the Level default takes back.", -12.0f, -36.0f);
}

void addLongThrowWah (Registry& r)
{
    addWah (r, { wahs::longThrow(), { Track::audio, 0.98, 0.02 } }, "filter.wah-wide", "Long Throw Wah", "Colorsound Wah-Fuzz-Swell, wah section",
            "Solved from values read from a stripboard layout of an original: grounded emitter and an attenuator before the pot. "
            "The pot's curve is assumed.", 0.0f);
}
} // namespace mr::filter
