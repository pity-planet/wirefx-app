// Marshall Valvestate 8100, the head with one ECC83 and a transistor power section: the normal channel with Clean and Crunch, the boost channel with OD1, OD2 and
// Contour, the spring reverb and the master volume. From the makers' service drawings: preamplifier PC0689 issue 5 (1994), power section PC0689P issue 9 (1994);
// names and ranges of the controls from the owner's manual of the series, pages 3 to 5 and the drawing of the front (the boost gain goes to 20).
//
//   * Normal: 5.5 times above 154 Hz, in Crunch 27 times; then an amplifier whose gain dial is its input and its way back at once (nothing up to 22 times), with 1 nF past the input
//     part, and in Crunch two light emitting diodes and 1 nF across it. The tone network is a small one: 3.3k, 4.7 nF, 220 nF twice, 22 nF to ground in the middle of it.
//   * Boost: 22 times above 720 Hz, then the gain dial of 1M in the way back over 100k (OD1) or 9.1k (OD2), 47 pF across it; 2.7k and two light emitting diodes to ground.
//     Only then the tube: its first half gets the output of the follower back into its grid over 220k against 22k, so it adds its curve but little gain.
//   * Contour works behind the tone network: one dial grounds either the foot of 47 nF, which leaves the middle and takes the treble, or that of 22 nF between
//     33k and 47k, which hollows out the middle, with 1 nF past all of it.
//   * The power section takes its feedback from the current of the loudspeaker (0.33 ohm) more than from its voltage. Worked out from the drawing it behaves like
//     58 times behind 15.8 ohm: the resonance and the coil of the loudspeaker come out as they do with tubes. 220 nF in front of it with 6.8k: 106 Hz.
//   * The springs get only what lies above 340 Hz, driven with a current, and come back over a high pass of 72 Hz that rings, and nine times.
// Ours: the rails of the power section (30 V, for the 100 W into 4 ohm of the manual; the transistors are an ideal amplifier between them), the high voltage of the
// tube (300 V behind the diode), the curves of the diodes, the tank (the drawing shows no type), how loud the springs come back. The effects loop is empty and its mix at Dry.
#include "LaneAmp.h"

#include "../reverb/Springs.h"

#include <algorithm>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { channel, gain1, crunch, bass1, middle1, treble1, gain2, overdrive, bass2, middle2, treble2, contour, volume2, reverb, master1, powerAmp, level, load, shown, way = shown, dirt };
constexpr unsigned normal = 1, boost = 2, off = 1, on = 2;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Normal|Boost" },
    { "gain1", "Normal Gain", Unit::none, 3.5f }, { "crunch", "Clean / Crunch", Unit::choice, 0.0f, "Clean|Crunch" }, { "bass1", "Normal Bass", Unit::none, 6.0f }, { "middle1", "Normal Middle", Unit::none, 5.0f }, { "treble1", "Normal Treble", Unit::none, 5.0f },
    { "gain2", "Boost Gain", Unit::none, 12.0f }, { "overdrive", "OD1 / OD2", Unit::choice, 0.0f, "OD1|OD2" }, { "bass2", "Boost Bass", Unit::none, 5.0f }, { "middle2", "Boost Middle", Unit::none, 6.0f }, { "treble2", "Boost Treble", Unit::none, 5.0f }, { "contour", "Contour", Unit::none, 5.0f }, { "volume2", "Boost Volume", Unit::none, 7.5f },
    { "reverb", "Reverb", Unit::none, 0.0f }, { "master", "Volume", Unit::none, 3.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "N|B" }, { "_dirt", "", Unit::choice, 0.0f, "0|1" },
};
const float kRanges[shown][2] { {}, {}, {}, {}, {}, {}, { 0.0f, 20.0f }, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {} };
void derive (const float* f, float* inner) { const bool b = f[channel] > 0.5f; inner[0] = b ? 1.0f : 0.0f; inner[1] = f[b ? overdrive : crunch] > 0.5f ? 1.0f : 0.0f; }

constexpr double kRail = 13.5, kLedIs = 5.2e-17, kLedN = 2.0;                // one light emitting diode, 1.7 V at 10 mA
const Part kParts[] = {
    V ("HT", "B", 300.0), C ("PS.C59", "B", "0", 33e-6), R ("PS.R110", "B", "H", 47e3), C ("PS.C53", "H", "0", 10e-6), R ("PS.V1", "H", "0", 90e3).on (way, normal),
    R ("Rin", "in", "0", 10e6), C ("C1", "in", "i", 10e-9), R ("R2", "i", "0", 1e6),

    // Normal
    opamp ("IC1", "i", "an", "a", -kRail, kRail), R ("R29", "a", "an", 100e3), C ("C25", "a", "an", 47e-12).on (way, normal), C ("C28", "an", "ac", 47e-9).on (way, normal), R ("R5", "ac", "0", 22e3).on (way, normal), C ("C29", "an", "ad", 47e-9).on (way, normal), R ("R6", "ad", "0", 470e3).on (way, normal).on (dirt, off), R ("R4", "ad", "0", 4653.5).on (way, normal).on (dirt, on),
    C ("C27", "a", "b1", 47e-9).on (way, normal), R ("R3", "b1", "q", 10e3).on (way, normal), pot ("VR1", "b", "bn", "q", 220e3, Law::linear, gain1).on (way, normal), C ("C2", "q", "bn", 1e-9).on (way, normal), C ("C3", "bn", "b", 100e-12).on (way, normal), opamp ("IC2", "0", "bn", "b", -kRail, kRail),
    diode ("LED4", "bn", "b", kLedIs, kLedN).on (way, normal).on (dirt, on), diode ("LED5", "b", "bn", kLedIs, kLedN).on (way, normal).on (dirt, on), C ("C30", "bn", "b", 1e-9).on (way, normal).on (dirt, on),
    R ("R30", "b", "f", 220.0).on (way, normal), R ("R7", "f", "x", 3300.0).on (way, normal), C ("C7", "f", "th", 4.7e-9).on (way, normal), C ("C5", "x", "0", 22e-9).on (way, normal), C ("C4", "x", "tl", 220e-9).on (way, normal), C ("C6", "x", "mw", 220e-9).on (way, normal),
    pot ("VR4", "tl", "to", "th", 22e3, Law::linear, treble1).on (way, normal), rheostat ("VR2", "tl", "tm", 100e3, Law::audio15, bass1).on (way, normal), pot ("VR3", "0", "mw", "tm", 4700.0, Law::linear, middle1).on (way, normal), C ("C8", "to", "v", 220e-9).on (way, normal), R ("R37", "v", "0", 47e3).on (way, normal),

    // Boost
    C ("C23", "a", "an", 100e-12).on (way, boost), C ("C22", "an", "ac", 47e-9).on (way, boost), R ("R1", "ac", "0", 4700.0).on (way, boost), C ("C43", "a", "b1", 220e-9).on (way, boost), R ("R11", "b1", "bn", 100e3).on (way, boost), R ("R12", "b1", "bn", 10e3).on (way, boost).on (dirt, on), R ("R10", "b1", "0", 22e3).on (way, boost).on (dirt, off),
    rheostat ("VR5", "bn", "b", 1e6, Law::audio15, gain2).on (way, boost), C ("C31", "bn", "b", 47e-12).on (way, boost), C ("C32", "b", "q", 220e-9).on (way, boost), R ("R34", "q", "d", 2700.0).on (way, boost), diode ("LED6", "d", "0", kLedIs, kLedN).on (way, boost), diode ("LED7", "0", "d", kLedIs, kLedN).on (way, boost),
    R ("R68", "d", "g", 22e3).on (way, boost), R ("R69", "g", "0", 1e6).on (way, boost), triode ("V1A", "12AX7", "a.p", "g", "a.k").on (way, boost), R ("R109", "H", "a.p", 100e3).on (way, boost), R ("R70", "a.k", "0", 1e3).on (way, boost), triode ("V1B", "12AX7", "H", "a.p", "f").on (way, boost), R ("R71", "f", "0", 100e3).on (way, boost), C ("C54", "f", "fc", 100e-9).on (way, boost), R ("R95", "fc", "g", 220e3).on (way, boost),
    R ("R36", "f", "x", 33e3).on (way, boost), C ("C34", "f", "th", 470e-12).on (way, boost), C ("C9", "x", "tl", 22e-9).on (way, boost), C ("C10", "x", "mw", 22e-9).on (way, boost), C ("C11", "tl", "0", 5e-9).on (way, boost), pot ("VR8", "tl", "to", "th", 220e3, Law::linear, treble2).on (way, boost), rheostat ("VR6", "tl", "tm", 1e6, Law::audio15, bass2).on (way, boost), pot ("VR7", "0", "mw", "tm", 22e3, Law::linear, middle2).on (way, boost),
    R ("R14", "to", "y", 47e3).on (way, boost), R ("R13", "y", "0", 470e3).on (way, boost), gain ("IC4", "y", "s", 1.0).on (way, boost), C ("C33", "s", "s1", 220e-9).on (way, boost), R ("R35", "s1", "c", 4700.0).on (way, boost),
    C ("C12", "c", "ca", 47e-9).on (way, boost), C ("C13", "ca", "0", 10e-9).on (way, boost), R ("R15", "c", "cb", 33e3).on (way, boost), C ("C15", "cb", "cc", 22e-9).on (way, boost), R ("R16", "cb", "ce", 47e3).on (way, boost), C ("C14", "c", "ce", 1e-9).on (way, boost), pot ("VR9", "ca", "cw", "cc", 100e3, Law::linear, contour).on (way, boost), R ("VR9.w", "cw", "0", 1.0).on (way, boost),
    pot ("VR10", "0", "v", "ce", 100e3, Law::audio15, volume2).on (way, boost), R ("R40", "v", "0", 470e3).on (way, boost),

    // The loop at Dry: 22k to ground from the mixing dial; then the springs join
    gain ("IC5", "v", "w", 2.0), R ("R48", "w", "lo", 22e3), R ("VR11", "lo", "0", 22e3), R ("R49", "lo", "ln", 22e3), opamp ("IC6B", "0", "ln", "m", -kRail, kRail), R ("R50", "m", "ln", 220e3),
    R ("R56", "m", "rn", 220e3), V ("RV.S", "rvs", 180.0), C ("C38", "rvs", "rr", 100e-9), R ("VR12", "rr", "0", 22e3), R ("R24", "rr", "rn", 100e3), opamp ("IC8A", "0", "rn", "o", -kRail, kRail), R ("R57", "o", "rn", 100e3), pot ("VR13", "0", "pw", "o", 10e3, Law::linear, master1),

    // The power section between its input and the loudspeaker. The current is seen as the voltage at 0.33 ohm, half of twice of it behind 470 ohm
    C ("C18", "pw", "pc", 220e-9), R ("R25", "pc", "pn", 6800.0), R ("R26", "pn", "0", 33e3), C ("C19", "pn", "0", 470e-12), gain ("TR", "po", "op", -0.26829), R ("R58", "op", "pn", 330e3), C ("C39", "op", "pn", 100e-12),
    opamp ("PA", "pn", "pp", "po", -30.0, 30.0), R ("R61", "po", "pp", 33e3), R ("R59", "pp", "0", 1e3), gain ("S.a", "po", "sa", 2.0), gain ("S.b", "spk", "sb", -2.0), R ("R60a", "sa", "pp", 940.0), R ("R60b", "sb", "pp", 940.0), R ("R120", "po", "spk", 0.33), R ("RL", "spk", "0", 4.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == dirt + 1);

// Two short springs. 4.7 nF and 100k in front; three amplifiers that push up to 60 mA until 47 ohm and 22 uF see the signal; behind them 2 nF at the coil, two times
// 10 nF and 220k with the way back taken at 2.42 times, which lifts what lies around 72 Hz, 9.1 times above 219 Hz, 47 nF and 22k, the dial.
class ThinSprings final : public Chamber
{
public:
    void prepare (double fs) override
    {
        const reverb::Coil coils[2] { { 0.0246, 4950.0 }, { 0.0293, 4600.0 } }; bank_.prepare (fs, 0.033, 2); bank_.set (coils, 2); bank_.decay (0, 1.9, 0.9, 0.72); bank_.decay (1, 2.1, 0.9, 0.72); bank_.settle();
        const auto pole = [fs] (double hz) { return 1.0 - std::exp (-2.0 * dsp::kPi * hz / fs); };
        front_ = pole (339.0); foot_ = pole (154.0); coil_ = pole (4900.0); low_ = pole (219.0); back_ = pole (154.0); glide_ = pole (16.0);
        g_ = std::tan (dsp::kPi * 72.3 / fs); k_ = 3.0 - 2.42; n_ = 1.0 / (1.0 + g_ * (g_ + k_)); drive_.prepare(); drive_.set (kMost, true); clear();
    }
    void take (const Chamber& other) noexcept override { *this = static_cast<const ThinSprings&> (other); }
    void clear() noexcept override { bank_.clear(); drive_.clear(); a_ = b_ = c_ = s1_ = s2_ = d_ = e_ = loud_ = 0.0; dial_ = want_; }
    void dials (const float* f) noexcept override { want_ = 0.1 * f[reverb]; }
    bool wanted() const noexcept override { return want_ > 0.0; }
    bool still() const noexcept override { return loud_ < 1.0e-6; }
    double process (double volts) noexcept override
    {
        a_ += front_ * (volts - a_); const double x = volts - a_; b_ += foot_ * (x - b_);
        c_ += coil_ * (drive_.process ((x - b_) / 47.0) - c_); float p[2]; bank_.process ((float) c_, p);
        const double s = kPick * (p[0] - 0.9 * p[1]), high = (s - (k_ + g_) * s1_ - s2_) * n_, band = g_ * high + s1_, lowest = g_ * band + s2_; s1_ = g_ * high + band; s2_ = g_ * band + lowest;
        d_ += low_ * (high - d_); const double y = 13.5 * std::tanh ((high + 8.09 * (high - d_)) / 13.5); e_ += back_ * (y - e_); dial_ += glide_ * (want_ - dial_);
        const double out = dial_ * (y - e_); loud_ = std::max (std::abs (out), 0.9998 * loud_); return out;
    }
private:
    static constexpr double kMost = 0.060, kPick = 0.60;                      // amperes the three amplifiers give; volts for an ampere
    reverb::SpringBank bank_; reverb::CoilDriver drive_;
    double front_ = 0, foot_ = 0, coil_ = 0, low_ = 0, back_ = 0, glide_ = 0, g_ = 0, k_ = 0, n_ = 0, a_ = 0, b_ = 0, c_ = 0, s1_ = 0, s2_ = 0, d_ = 0, e_ = 0, want_ = 0, dial_ = 0, loud_ = 0;
};
std::unique_ptr<Chamber> make() { return std::make_unique<ThinSprings>(); }
const Tank kTank { "m", "rvs", reverb, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, 0.0, {}, 0, 0.0, 0.0, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, make };

constexpr LaneData whole()
{
    LaneData d { { "amp.hybrid-100", "Hybrid 100", "Marshall Valvestate 8100",
        "The normal channel with Clean and Crunch, the boost channel with OD1, OD2, its tube and Contour, the reverb and the volume at the end, solved from the makers' service drawings of preamplifier and power section: the operational amplifiers with their supply, the light emitting diodes that clip, the ECC83 with feedback from its follower, and a transistor power section that takes its feedback from the current of the loudspeaker, so that it comes out behind 15.8 ohm. The springs are a model of waves on two wires. Not on the drawings, and ours: the rails of the power section (30 V, for the 100 W of the manual into 4 ohm; its transistors are an ideal amplifier between them), the high voltage of the tube, the curves of the diodes, the tank and how loud it comes back. Nothing is plugged into the effects loop, its mix stands at Dry; the line output is left out. Power Amp to Load are added.",
        Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B", 1500.0 }, "spk", "o", 100.0, false, 4, 1.1, 13.9 },
        shown, derive, { way }, &kTank };
    d.ranges = kRanges; return d;
}
const LaneData kLane = whole();
} // namespace
const LaneData& hybrid() { return kLane; }
} // namespace mr::amp::lane
