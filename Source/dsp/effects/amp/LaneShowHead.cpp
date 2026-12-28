// Fender Dual Showman and Showman of 1962, the cream heads: both channels, Presence and the vibrato that plays the lows and the highs against each other.
// From the makers' drawing "Showman, model 6G14-A" (layout and circuit). Voltages as printed there.
//
//   * The Treble dial is a 350k track with a tap 70k above its foot. The slope resistor and the Bass dial stand on the tap, 3 nF on the foot: above the tap
//     the dial lets highs in, below it takes them away. No middle dial.
//   * Vibrato: the second stage has 22k and 100k in its plate and 3 nF across both, and gives only what stands at the 22k. From there one way goes over 250 pF, the other over
//     220k, 10 nF and 5 nF, each into a half of a 7025 of its own. The halves share a cathode and meet again behind 470k each, so without the vibrato, too, the channel has a
//     hollow where the ways cross. Their grids are moved against each other: when the highs come the lows go.
//   * The oscillator: 20, 10 and 10 nF with the Speed dial in the first leg, a follower on its plate, then 4.7M and 0.1 uF, which make its swing round and small, more so
//     the faster it goes; the Intensity dial of 10M; and a splitter with 56k above and below. The foot switch shorts the ladder, so the vibrato runs without one.
//   * A 7025 for the phase inverter with 820 ohm and 6.8k, 100 pF from plate to plate, 0.5 nF in front, Presence in the feedback of 100k and 4.7k from the loudspeaker.
//   * Four 5881 at 55 V, one of each pair behind 1.5k, 470 ohm at every screen, silicon rectifiers.
// Ours: the output transformer (2000 ohm to 4 and 8 ohm; its core is a guess), the resistance of the supply, the curve of the 6L6GC for the 5881.
#include "LaneSweep.h"

#include "../../core/Dsp.h"

#include <algorithm>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { channel, volume1, treble1, bass1, volume2, treble2, bass2, speed, intensity, vibratoPedal, presence, head, masterVolume, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, part, low, high };
constexpr unsigned normal = 1, vibrato = 2, below = 1, above = 2, dual = 1, single = 2;
const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Normal|Vibrato" },
    { "volume1", "Normal Volume", Unit::none, 6.5f }, { "treble1", "Normal Treble", Unit::none, 6.0f }, { "bass1", "Normal Bass", Unit::none, 5.0f },
    { "volume2", "Vibrato Volume", Unit::none, 6.0f }, { "treble2", "Vibrato Treble", Unit::none, 6.0f }, { "bass2", "Vibrato Bass", Unit::none, 5.0f },
    { "speed", "Speed", Unit::none, 5.0f }, { "intensity", "Intensity", Unit::none, 0.0f }, { "vibratoPedal", "Vibrato pedal", Unit::choice, 1.0f, "Off|On" }, { "presence", "Presence", Unit::none, 5.0f },
    { "head", "Head", Unit::choice, 0.0f, "Dual Showman (4 ohm)|Showman (8 ohm)" },
    { "masterVolume", "Master", Unit::none, 10.0f }, { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "N|V" }, { "_part", "", Unit::choice, 1.0f, "0|1" }, { "_low", "", Unit::none, 10.0f }, { "_high", "", Unit::none, 2.0f },
};
// The tapped track as two: the wiper stands in one of them, the other one is whole.
constexpr double kTrack = 350e3, kTap = 70e3;
void derive (const float* f, float* inner)
{
    const double at = kTrack * lawFraction (Law::audio15, (f[channel] > 0.5f ? f[treble2] : f[treble1]) / 10.0);
    inner[0] = f[channel]; inner[1] = at > kTap ? 1.0f : 0.0f; inner[2] = (float) (10.0 * std::min (1.0, at / kTap)); inner[3] = (float) (10.0 * std::clamp ((at - kTap) / (kTrack - kTap), 0.0, 1.0));
}

// Two thousand steps a second, straight lines between them; the full swing is worked out ahead, so that it is there at once after a start.
class Against final : public Sweep
{
public:
    Against() { readyTubes(); }
    void prepare (double fs) override
    {
        every_ = std::max (1, (int) std::lround (fs / kTicks)); dt_ = every_ / fs;
        Nets n; n.build(); n.dials ({ 0.5, 0.0 }, false); n.swing.rest(); n.split.hold (n.drive, n.swing.volts (n.follower)); n.split.rest(); rest_[0] = n.split.volts (n.up); rest_[1] = n.split.volts (n.down);
        for (int i = 0; i < kTicks; ++i) n.tick (dt_); off_ = n;
        for (int i = 0; i < kPlaces; ++i) { on_[i] = i > 0 ? on_[i - 1] : off_; on_[i].dials ({ (double) i / (kPlaces - 1), 0.5 }, true); for (int k = 0; k < 6 * kTicks; ++k) on_[i].tick (dt_); }
        restart();
    }
    void dials (const float* f) noexcept override { pedal_ = f[vibratoPedal] > 0.5f; goal_[0] = f[speed] / 10.0; goal_[1] = f[intensity] / 10.0; }
    void restart() noexcept override
    {
        for (int i = 0; i < 2; ++i) now_[i] = goal_[i];
        net_ = pedal_ ? on_[std::clamp ((int) std::lround (now_[0] * (kPlaces - 1)), 0, kPlaces - 1)] : off_; net_.dials ({ now_[0], now_[1] }, pedal_); show(); for (int k = 0; k < 2; ++k) volts[k] = from_[k] = to_[k]; count_ = 0;
    }
    void next() noexcept override
    {
        if (count_ == 0)
        {
            for (int i = 0; i < 2; ++i) if (now_[i] != goal_[i]) { now_[i] += 0.03 * (goal_[i] - now_[i]); if (std::abs (goal_[i] - now_[i]) < 1.0e-3) now_[i] = goal_[i]; }
            net_.dials ({ now_[0], now_[1] }, pedal_); net_.tick (dt_); for (int k = 0; k < 2; ++k) from_[k] = to_[k]; show();
        }
        const double x = (double) ++count_ / every_; for (int k = 0; k < 2; ++k) volts[k] = from_[k] + x * (to_[k] - from_[k]);
        if (count_ >= every_) count_ = 0;
    }
private:
    struct Dials { double speed, intensity; };
    // The follower gives what the plate of the first half has, whatever hangs on it: so the oscillator and what makes its swing small are two nets.
    struct Nets
    {
        SlowNet swing, split; int legs = 0, foot = 0, follower = 0, drive = 0, over = 0, under = 0, up = 0, down = 0;
        void build() noexcept
        {
            auto& a = swing; const int b = a.given (350.0), z = a.given (0.0), p = a.add(), k = a.add(), n1 = a.add(), n2 = a.add(), g = a.add(); follower = a.add();
            a.R (b, p, 470e3); a.C (p, z, 30e-9); a.C (p, n1, 20e-9); legs = a.R (n1, z, 1.0e6); a.C (n1, n2, 10e-9); a.R (n2, k, 1.0e6); foot = a.R (n2, z, 1.0e12); a.C (n2, g, 10e-9); a.R (g, z, 1.0e6);
            a.R (k, z, 4700.0); a.C (k, z, 25e-6); a.triode (p, g, k); a.triode (b, p, follower); a.R (follower, z, 470e3);
            auto& s = split; const int h = s.given (370.0), o = s.given (0.0); drive = s.given (175.0); const int m = s.add(), n = s.add(), w = s.add(), q = s.add(), j = s.add(); down = s.add(); up = s.add();
            s.R (drive, m, 4.7e6); s.C (m, n, 20e-9); s.C (n, o, 100e-9); over = s.R (n, w, 5.0e6); under = s.R (w, o, 5.0e6); s.C (w, o, 100e-9); s.C (w, q, 10e-9); s.R (q, j, 1.0e6);
            s.R (j, o, 56e3); s.R (down, j, 1500.0); s.R (h, up, 56e3); s.triode (up, q, down); s.C (up, o, 100e-9); s.C (down, o, 100e-9);
        }
        void dials (Dials d, bool on) noexcept
        {
            swing.ohms (legs, 100e3 + 3.0e6 * (1.0 - lawFraction (Law::reverse15, d.speed))); swing.ohms (foot, on ? 1.0e12 : 1.0);
            const double part = lawFraction (Law::reverse15, d.intensity); split.ohms (over, 100.0 + 10.0e6 * (1.0 - part)); split.ohms (under, 100.0 + 10.0e6 * part);
        }
        void tick (double dt) noexcept { swing.step (dt); split.hold (drive, swing.volts (follower)); split.step (dt); }
    };
    void show() noexcept { to_[0] = net_.split.volts (net_.up) - rest_[0]; to_[1] = net_.split.volts (net_.down) - rest_[1]; }
    static constexpr int kTicks = 2000, kPlaces = 6;
    Nets net_, off_, on_[kPlaces]; double rest_[2] {}, goal_[2] {}, now_[2] {}, from_[2] {}, to_[2] {}, dt_ = 5.0e-4; int every_ = 24, count_ = 0; bool pedal_ = true;
};
std::unique_ptr<Sweep> make() { return std::make_unique<Against>(); }
const Shake kShake { make, { "up", "down" }, nullptr, nullptr, 0.0, intensity };

const Part kParts[] = {
    V ("HT", "A", 432.0), C ("PS.C40", "A", "0", 40e-6), L ("PS.TR2", "A", "B", 4.0, 100.0), C ("PS.CB", "B", "0", 20e-6), R ("PS.R4700", "B", "C", 4700.0), C ("PS.CC", "C", "0", 20e-6), R ("PS.R27", "C", "D", 27e3), C ("PS.CD", "D", "0", 20e-6),
    R ("PS.R27H", "B", "H", 27e3), C ("PS.CH", "H", "0", 20e-6),
    R ("PS.VH", "H", "0", 175e3), R ("PS.V1", "D", "0", 136e3),                 // oscillator and splitter, and the channel that is not plugged in
    R ("Rin", "in", "0", 1e6), R ("Rs", "in", "g1", 34e3),

    triode ("V1A", "12AX7", "a.p", "g1", "a.k"), R ("a.Ra", "D", "a.p", 100e3), R ("a.Rk", "a.k", "0", 1500.0), C ("a.Ck", "a.k", "0", 25e-6),
    C ("t.C250", "a.p", "t.h", 250e-12), R ("t.R100", "a.p", "t.x", 100e3), C ("t.C.1", "t.x", "tap", 100e-9), C ("t.C.05", "t.x", "t.m", 50e-9), R ("t.R68", "t.m", "0", 6800.0), C ("t.C.003", "t.f", "0", 3e-9),
    pot ("T.low", "t.f", "t.o", "tap", kTap, Law::linear, low).on (part, below), R ("T.rest", "tap", "t.h", kTrack - kTap).on (part, below),
    pot ("T.high", "tap", "t.o", "t.h", kTrack - kTap, Law::linear, high).on (part, above), R ("T.foot", "t.f", "tap", kTap).on (part, above),
    rheostat ("n.B", "tap", "t.m", 250e3, Law::audio15, bass1).on (way, normal), pot ("n.VOL", "0", "g2", "t.o", 1e6, Law::audio15, volume1).on (way, normal),
    rheostat ("v.B", "tap", "t.m", 250e3, Law::audio15, bass2).on (way, vibrato), pot ("v.VOL", "0", "g2", "t.o", 1e6, Law::audio15, volume2).on (way, vibrato),

    triode ("V1B", "12AX7", "b.p", "g2", "b.k"), R ("b.Rk", "b.k", "0", 1640.0), C ("b.Ck", "b.k", "0", 12.5e-6),       // half of the 820 ohm and 25 uF of both channels
    R ("n.Rb", "D", "b.p", 100e3).on (way, normal), C ("n.C", "b.p", "m1", 50e-9).on (way, normal), R ("n.MIX", "m1", "pi", 220e3).on (way, normal), C ("n.CX", "pi", "mx", 50e-9).on (way, vibrato), R ("n.idle", "mx", "0", 258e3).on (way, vibrato),
    R ("v.R22", "D", "y", 22e3).on (way, vibrato), R ("v.R100", "y", "b.p", 100e3).on (way, vibrato), C ("v.C.003", "b.p", "D", 3e-9).on (way, vibrato), C ("v.C", "y", "yy", 50e-9).on (way, vibrato), R ("v.idle", "yy", "0", 19e3).on (way, normal),

    // Lows and highs apart, each with a half of the 7025
    C ("H.C250", "yy", "gh", 250e-12), R ("H.R1", "gh", "0", 1e6), R ("H.R2", "gh", "s.p", 1e6), C ("H.C1", "s.p", "up", 50e-9), V ("SW.P", "up", 295.0),
    R ("L.R220", "yy", "gx", 220e3), C ("L.C.01", "gx", "0", 10e-9), C ("L.C.005", "gx", "gl", 5e-9), R ("L.R1", "gl", "0", 1e6), R ("L.R2", "gl", "s.k", 1e6), C ("L.C1", "s.k", "down", 50e-9), V ("SW.K", "down", 70.0), R ("yy.leak", "yy", "0", 22e6),
    triode ("V4A", "12AX7", "h.p", "gh", "h.k"), triode ("V4B", "12AX7", "l.p", "gl", "h.k"), R ("h.Rk", "h.k", "0", 4700.0), C ("h.Ck", "h.k", "0", 25e-6), R ("h.Ra", "H", "h.p", 100e3), R ("l.Ra", "H", "l.p", 100e3), R ("h.MIX", "h.p", "pi", 470e3), R ("l.MIX", "l.p", "pi", 470e3),

    C ("PI.Ci", "pi~", "PI.g1", 500e-12), R ("PI.Rg1", "PI.g1", "PI.j", 1e6), R ("PI.Rg2", "PI.g2", "PI.j", 1e6), R ("PI.Rk", "PI.k", "PI.j", 820.0), R ("PI.Rt", "PI.j", "fb", 6800.0), C ("PI.C2", "PI.g2", "fb", 100e-9),
    triode ("V6A", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("V6B", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("PI.Ra", "C", "PI.a", 82e3), R ("PI.Rb", "C", "PI.b", 100e3), C ("PI.C100", "PI.a", "PI.b", 100e-12),
    R ("FB.R4700", "fb", "0", 4700.0), rheostat ("PRESENCE", "fb", "pr", 25e3, Law::linear, presence, true), C ("PR.C", "pr", "0", 100e-9),
    C ("OUT.C1", "PI.a", "OUT.d1", 100e-9).charges ("OUT.V1", false), C ("OUT.C2", "PI.b", "OUT.d2", 100e-9).charges ("OUT.V2", false), V ("OUT.VB", "bias", -55.0, -50.0).idle(), R ("OUT.Rg1", "OUT.d1", "bias", 220e3), R ("OUT.Rg2", "OUT.d2", "bias", 220e3),
    R ("OUT.Rs1", "OUT.d1", "OUT.g1", 375.0), R ("OUT.Rs2", "OUT.d2", "OUT.g2", 375.0), R ("OUT.Rc1", "B", "OUT.s1", 235.0), R ("OUT.Rc2", "B", "OUT.s2", 235.0),       // of two tubes one has 1.5k in front of its grid: a quarter of it for both
    pentode ("OUT.V1", "6L6GC", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0), pentode ("OUT.V2", "6L6GC", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0),
    // The Showman's 8 ohm winding has 1.41 times the volts for the same watts: the list keeps the 4 ohm and takes the feedback from there
    transformer ("TR3", "OUT.p1", "A", "OUT.p2", "spk", 11.18, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 4.0), R ("RFB", "spk", "fb", 100e3).on (head, dual), gain ("W8", "spk", "spk8", 1.4142).on (head, single), R ("RFB8", "spk8", "fb", 100e3).on (head, single),
    master ("MASTER", "pi", "pi~"),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == high + 1);

const LaneData kLane { { "amp.show-head-85", "Show Head 85", "Fender Dual Showman 6G14-A",
    "The cream head of 1962, solved from the makers' drawing of the Showman, model 6G14-A; the Dual is the same head for two fifteen-inch speakers in 4 ohm. Both channels with a Treble dial whose track is tapped, Presence, the 7025 as phase inverter and four 5881. Its vibrato is the harmonic one: the Vibrato channel is split into lows and highs, each goes through a tube of its own, and the oscillator, solved from its parts, moves the two against each other. Speed also makes it shallower, as the circuit does. The Head switch puts the 8 ohm winding of the single Showman in place of the 4 ohm one. The output transformer, the resistance of the supply and the curve of the 5881, for which that of the 6L6GC stands, are ours. One channel is plugged in at a time. The pedal is the foot switch; Master to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "A", 47.2 }, "spk", "pi", 85.0, false, 4, -17.0, -5.4 },
    shown, derive, { way }, nullptr, &kShake };
} // namespace
const LaneData& showHead() { return kLane; }
} // namespace mr::amp::lane
