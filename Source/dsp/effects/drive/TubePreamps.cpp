// Two preamps with triodes on a high voltage. Which parts are published and which are ours
// differs, but in both of them the stages push each other's grids, and the tubes are
// solved as tubes.
#include "../../core/Circuit.h"
#include "Desk.h"
#include "Valve.h"

namespace mr::drive
{
namespace
{
constexpr double kVolts = 4.3629; // full scale, +12 dBu
double audioTrack (double knob) noexcept { return circuit::taperFraction (circuit::Taper::audio, knob / 10.0); }

// --- drive.foundry -----------------------------------------------------------------
struct FoundrySide
{
    dsp::Oversampler over;
    Valve::State tube[4];
    circuit::Circuit stack;
    dsp::OnePole rest;
    dsp::Biquad presence;
    Ramp level;
};

class Foundry : public Desk<FoundrySide>
{
    enum { drive, bass, mid, treble, presence, level, gain };
public:
    Foundry() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.foundry", "Foundry Drive", "Carvin VLD1 Legacy Drive (drive channel)",
                        "Published and followed: two 12AX7 as four stages on 260 V, passive Bass, Mid, Treble and Presence with 1 M pots, a switch for more gain. No drawing was found. "
                        "The stages are solved as triodes with coupling capacitors, grid current and shifting bias, with parts of our choice for gains of 34, 28, 30 and 6 dB and corners at 30, 180 and 90 Hz; the tone network is the usual treble-mid-bass one, scaled to 1 M. Presence is a shelf at 3 kHz, the switch is worth 10 dB.",
                        { dial ("drive", "Drive", 0, 10, 5), dial ("bass", "Bass", 0, 10, 5), dial ("mid", "Mid", 0, 10, 5), dial ("treble", "Treble", 0, 10, 5), dial ("presence", "Presence", 0, 10, 5),
                          dial ("level", "Level", 0, 10, 4), picker ("gain", "Gain", 1, { "Normal", "More" }) });
    }

private:
    void setUp() override
    {
        const double fast = 8.0 * rate();
        // The grid of the last one is held at 30 V: little gain, much room.
        static const ValveTable tables[4] { ValveTable ({ 260.0, 100.0e3, 1500.0, 22.0e-6, 0.0 }), ValveTable ({ 260.0, 100.0e3, 2200.0, 0.0, 0.0 }),
                                            ValveTable ({ 260.0, 100.0e3, 1500.0, 0.0, 0.0 }), ValveTable ({ 260.0, 100.0e3, 47.0e3, 0.0, 30.0 }) };
        for (int i = 0; i < 4; ++i) valve_[i].prepare (fast, tables[i]);
        path_[0] = valve_[0].path ({ 1.0e3, 22.0e-9, 1.0e6, 68.0e3, 100.0e-12 });
        path_[3] = valve_[3].path ({ 1.0, 1.0, 1.0e9, 150.0e3, 40.0e-12 });      // the tone network has the capacitor; its own resistance stands here
        both ([this, fast] (FoundrySide& s)
        {
            s.over.setFactor (8); s.rest.set (rate(), 12.0);
            using circuit::Taper;
            auto& c = s.stack = circuit::Circuit();
            c.input ("in"); c.R ("in", "p", valve_[2].impedance());
            c.C ("p", "t", 120.0e-12); c.R ("p", "s", 220.0e3); c.C ("s", "b", 22.0e-9); c.C ("s", "m", 10.0e-9);
            pot_[0] = c.pot ("b", "y", "t", 1.0e6, Taper::linear); pot_[1] = c.rheostat ("b", "m", 1.0e6, Taper::audio); pot_[2] = c.rheostat ("m", "0", 1.0e6, Taper::audio);
            c.R ("m", "0", 33.0e3); c.C ("y", "g", 1.8e-9); c.R ("g", "0", 1.0e6); c.output ("g");
            c.prepare (fast);
        });
    }
    void tune (bool now) noexcept override
    {
        // The pot is part of the feed of the stage behind it: its upper half in series, its lower half to ground.
        const double at = 1.0e6 * audioTrack (value (drive));
        path_[1] = valve_[1].path ({ valve_[0].impedance() + 1.0e6 - at, 4.7e-9, at + 1.0, 33.0e3, 56.0e-12 });
        path_[2] = valve_[2].path ({ valve_[1].impedance() + 470.0e3, 0.91e-9, picked (gain) == 1 ? 470.0e3 : 91.0e3, 0.0, 47.0e-12 });
        constexpr int knob[3] { treble, bass, mid };
        for (int i = 0; i < 3; ++i)
            if (const double v = value (knob[i]); now || std::abs (v - turned_[i]) > 1.0e-6) { turned_[i] = v; both ([&] (FoundrySide& s) { s.stack.setPot (pot_[i], v / 10.0); }); }
        both ([&] (FoundrySide& s) { s.presence.highShelf (rate(), 3000.0, 0.6, value (presence)); s.level.to (kOut * levelGain (value (level), 4.0), kInterval, now); });
    }
    void clear (FoundrySide& s) noexcept override
    {
        s.over.reset(); s.stack.reset(); s.rest.reset(); s.presence.reset();
        for (int i = 0; i < 4; ++i) s.tube[i] = valve_[i].rest();
    }
    double run (FoundrySide& s, double x) noexcept override
    {
        // All in one trip to the higher rate: what folds just below the host's limit between two
        // trips would come back into the audible range through the last tube.
        const double y = s.over.process (kVolts * x, [&] (double v)
        {
            for (int i = 0; i < 3; ++i) v = valve_[i].process (s.tube[i], path_[i], v);
            return valve_[3].process (s.tube[3], path_[3], s.stack.process (v));
        });
        return s.level.next() * s.presence.process (s.rest.high (y));
    }
    static constexpr double kOut = 0.0046;
    Valve valve_[4];
    Valve::Path path_[4];
    int pot_[3] { -1, -1, -1 };
    double turned_[3] {};
};

// --- drive.cairn -------------------------------------------------------------------
struct CairnSide
{
    dsp::Oversampler over;
    Valve::State tube[3];
    dsp::OnePole shine[2], rest;
    dsp::Biquad bass, mid, treble;
    Ramp bright[2], level;
};

class Cairn : public Desk<CairnSide>
{
    enum { drive, drive2, bass, mid, treble, level, bright1, bright2 };
public:
    Cairn() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.cairn", "Cairn Drive", "Ben Adrian Cartographer preamp (pedal version)",
                        "Published and followed: three triode stages, 2.2 k and 0.68 uF at the first cathode, 10 k without a capacitor at the second, 100 k and a 500 k pot between them, a second drive before the third stage, a treble shelf behind each of the first two, an active EQ. "
                        "The stages are solved as triodes with coupling capacitors, grid current and shifting bias. 100 k at the plates, 300 V, 22 nF, the third cathode with 820 ohms, 9 dB at 1.5 kHz for the shelves and 12 dB at 100 Hz, 600 Hz and 3 kHz for the EQ are ours.",
                        { dial ("drive", "Drive", 0, 10, 6), dial ("drive-2", "Drive 2", 0, 10, 5), dial ("bass", "Bass", 0, 10, 5), dial ("mid", "Mid", 0, 10, 5), dial ("treble", "Treble", 0, 10, 5),
                          dial ("level", "Level", 0, 10, 4), toggle ("bright-1", "Bright 1", true), toggle ("bright-2", "Bright 2", false) });
    }

private:
    void setUp() override
    {
        const double fast = 8.0 * rate();
        // The second is cold: it runs out of current early on one side.
        static const ValveTable tables[3] { ValveTable ({ 300.0, 100.0e3, 2200.0, 0.68e-6, 0.0 }), ValveTable ({ 300.0, 100.0e3, 10.0e3, 0.0, 0.0 }), ValveTable ({ 300.0, 100.0e3, 820.0, 0.0, 0.0 }) };
        for (int i = 0; i < 3; ++i) valve_[i].prepare (fast, tables[i]);
        path_[0] = valve_[0].path ({ 1.0e3, 22.0e-9, 1.0e6, 68.0e3, 100.0e-12 });
        both ([this, fast] (CairnSide& s) { s.over.setFactor (8); s.rest.set (rate(), 12.0); for (auto& f : s.shine) f.set (fast, 1500.0 * std::sqrt (kShine)); });
    }
    void tune (bool now) noexcept override
    {
        constexpr int knob[2] { drive, drive2 };
        for (int i = 0; i < 2; ++i)
        {
            const double at = 500.0e3 * audioTrack (value (knob[i]));
            path_[i + 1] = valve_[i + 1].path ({ valve_[i].impedance() + 100.0e3 + 500.0e3 - at, 22.0e-9, at + 1.0, 10.0e3, i == 0 ? 30.0e-12 : 80.0e-12 });
        }
        both ([&] (CairnSide& s)
        {
            s.bright[0].to ((kShine - 1.0) * value (bright1), kInterval, now); s.bright[1].to ((kShine - 1.0) * value (bright2), kInterval, now);
            s.bass.peak (rate(), 100.0, 0.7, 2.4 * (value (bass) - 5.0)); s.mid.peak (rate(), 600.0, 0.7, 2.4 * (value (mid) - 5.0)); s.treble.peak (rate(), 3000.0, 0.7, 2.4 * (value (treble) - 5.0));
            s.level.to (kOut * levelGain (value (level), 4.0), kInterval, now);
        });
    }
    void clear (CairnSide& s) noexcept override
    {
        s.over.reset(); s.rest.reset(); s.bass.reset(); s.mid.reset(); s.treble.reset();
        for (auto& f : s.shine) f.reset();
        for (int i = 0; i < 3; ++i) s.tube[i] = valve_[i].rest();
    }
    double run (CairnSide& s, double x) noexcept override
    {
        const double b1 = s.bright[0].next(), b2 = s.bright[1].next();
        const double y = s.over.process (kVolts * x, [&] (double v)
        {
            v = valve_[0].process (s.tube[0], path_[0], v); v += b1 * s.shine[0].high (v);
            v = valve_[1].process (s.tube[1], path_[1], v); v += b2 * s.shine[1].high (v);
            return valve_[2].process (s.tube[2], path_[2], v);
        });
        return s.level.next() * s.treble.process (s.mid.process (s.bass.process (s.rest.high (y))));
    }
    static constexpr double kShine = 2.8183829312644537, kOut = 0.0016; // 9 dB
    Valve valve_[3];
    Valve::Path path_[3];
};
} // namespace

void addFoundryDrive (Registry& r) { enter<Foundry> (r); }
void addCairnDrive (Registry& r)   { enter<Cairn> (r); }
} // namespace mr::drive
