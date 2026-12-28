// Marshall JCM900 4100 Hi Gain Dual Reverb, whole: channel A and channel B with their own gain, master and reverb, the shared tone network with
// Presence, the loop's amplifiers and the 5881 power section with its switch to triodes. From the makers' service drawings: preamplifier JMP52-02
// issue 11 (1997), power section 4100-60-02 issue 14 (2002, both pages); the controls from the handbook, pages 3 to 5.
//
// Most of its gain is not made by tubes. Every operational amplifier here is a pair with a switch, one for each channel:
//
//   A   7.7 times; an inverting amplifier whose way back is the gain dial itself, with two light emitting diodes each way across it
//   B   22 times above 720 Hz; up to a hundred times more with the gain dial in the way back and 220 pF across it; then a bridge of rectifiers with
//       a seventh diode through its middle, three in a row each way to ground; a network that hollows the middle out
//
//   * V1A gets its own output back from grid to follower, through 220k against 70k: three times, and the tone network behind it.
//   * Presence is in the cathode of V2A. The power section has no such dial, but 4.7k with 22 nF at the foot of its feedback.
//   * V2B mixes the dry sound and the springs with feedback from plate to grid. The master dials are the way back of the last amplifiers, whose
//     plus and minus 15 V are all that the phase inverter can get.
//   * The springs are driven with a current that has lost its treble above 1 kHz, and come back through 1 nF.
// Ours: the high voltage (460 V; the drawing asks for -50 V at the grids), the output transformer, the resistance of the supply, the curves of
// the diodes (typical ones), the core of the tank and how loud the springs come back.
#include "LaneAmp.h"

#include "../reverb/Springs.h"

#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { channel, gain1, gain2, treble, middle, bass, presence, reverb1, master1, reverb2, master2, output, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown };
constexpr unsigned a = 1, b = 2, high = 1, low = 2;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "A|B" }, { "gain1", "Channel A Gain", Unit::none, 6.5f }, { "gain2", "Channel B Gain", Unit::none, 5.0f },
    { "treble", "Treble", Unit::none, 5.0f }, { "middle", "Middle", Unit::none, 6.0f }, { "bass", "Bass", Unit::none, 5.0f }, { "presence", "Presence", Unit::none, 4.0f },
    { "reverb1", "Channel A Reverb", Unit::none, 0.0f }, { "master1", "Channel A Master", Unit::none, 6.5f }, { "reverb2", "Channel B Reverb", Unit::none, 0.0f }, { "master2", "Channel B Master", Unit::none, 4.5f },
    { "output", "Output Mode", Unit::choice, 0.0f, "High (pentode)|Low (triode)" },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "A|B" },
};
void derive (const float* f, float* inner) { inner[0] = f[channel] > 0.5f ? 1.0f : 0.0f; }

constexpr double kRail = 13.5, kLedIs = 5.2e-17, kLedN = 4.0, kRectIs = 7.0e-9, kRectN = 5.42;      // two diodes of 1.7 V at 10 mA in a row; three silicon rectifiers in a row
const Part kParts[] = {
    V ("HT", "B", 460.0), C ("PS.C1", "B", "0", 50e-6), R ("PS.R35", "B", "S", 100.0), C ("PS.C2", "S", "0", 50e-6), R ("PS.R30", "S", "P", 10e3), C ("PS.C3", "P", "0", 50e-6), R ("PS.R5", "P", "A", 10e3), C ("PS.C4", "A", "0", 33e-6),
    R ("Rin", "in", "0", 10e6), R ("R35", "in", "i1", 10e3), C ("C23", "i1", "0", 100e-12), C ("C5", "i1", "i2", 100e-9), R ("R6", "i2", "0", 1e6),

    // Each pair with one output is one amplifier here, and what hangs on it changes with the channel. Channel A
    opamp ("IC1", "i2", "o1n", "o1", -kRail, kRail), R ("R9", "o1", "o1n", 100e3).on (way, a), C ("C7", "o1", "o1n", 22e-12).on (way, a), R ("R8", "o1n", "o1c", 15e3).on (way, a), C ("C6", "o1c", "0", 100e-9).on (way, a),
    C ("C25", "o1", "v1", 47e-9).on (way, a), R ("R56", "v1", "0", 22e3).on (way, a), R ("R54", "v1", "v2", 12e3).on (way, a), pot ("VR1", "o4", "o4n", "v2", 220e3, Law::linear, gain1).on (way, a), C ("C34", "v2", "o4n", 1e-9).on (way, a), C ("C33", "o4n", "o4", 47e-12).on (way, a),
    opamp ("IC4", "h3", "o4n", "o4", -kRail, kRail), R ("IC4A.2", "h3", "0", 1.0).on (way, a), diode ("LED1", "o4n", "o4", kLedIs, kLedN).on (way, a), diode ("LED3", "o4", "o4n", kLedIs, kLedN).on (way, a),

    // Channel B
    R ("R10", "o1", "o1n", 100e3).on (way, b), C ("C8", "o1", "o1n", 470e-12).on (way, b), R ("R11", "o1n", "o1c", 4700.0).on (way, b), C ("C26", "o1c", "0", 47e-9).on (way, b),
    C ("C9", "o1", "v1", 220e-9).on (way, b), R ("R42", "v1", "o6n", 10e3).on (way, b), rheostat ("VR2", "o6n", "o6", 1e6, Law::audio15, gain2).on (way, b), C ("C35", "o6n", "o6", 220e-12).on (way, b), opamp ("IC6B", "0", "o6n", "o6", -kRail, kRail).on (way, b),
    C ("C36", "o6", "h1", 220e-9).on (way, b), R ("R58", "h1", "h", 4700.0).on (way, b), diode ("BR2+", "h", "0", kRectIs, kRectN).on (way, b), diode ("BR2-", "0", "h", kRectIs, kRectN).on (way, b),
    C ("C27", "h", "h2", 4.7e-9).on (way, b), R ("R41", "h2", "h3", 10e3).on (way, b), R ("R43", "h", "h4", 4700.0).on (way, b), C ("C10", "h4", "h5", 220e-9).on (way, b), C ("C1", "h4", "h6", 220e-9).on (way, b), R ("R40", "h3", "h5", 10e3).on (way, b), R ("R12", "h5", "h6", 100e3).on (way, b), R ("R7", "h6", "0", 4700.0).on (way, b), R ("R55", "h3", "0", 100e3).on (way, b),
    R ("R38", "o4", "o4n", 10e3).on (way, b), C ("C24", "o4", "o4n", 100e-12).on (way, b), R ("R37", "o4n", "0", 22e3).on (way, b),

    R ("R36", "o4", "0", 100e3), R ("R1", "o4", "g1", 70.2e3), C ("C2", "g1", "a.k", 22e-12), triode ("V1A", "12AX7", "a.p", "g1", "a.k"), R ("R2", "a.k", "0", 1500.0), R ("V1A.Ra", "A", "a.p", 150e3), triode ("V1B", "12AX7", "A", "a.p", "f"), R ("R14", "f", "0", 100e3), C ("C11", "f", "t", 100e-9), R ("R13", "t", "g1", 220e3),
    R ("R61", "t", "x", 33e3), C ("C37", "t", "th", 470e-12), C ("C39", "x", "tl", 22e-9), C ("C38", "x", "tw", 22e-9), pot ("VR3", "tl", "to", "th", 220e3, Law::linear, treble), rheostat ("VR5", "tl", "tm", 1e6, Law::audio15, bass), pot ("VR4", "0", "tw", "tm", 22e3, Law::linear, middle),
    R ("R59", "to", "y", 470e3), R ("R60", "y", "0", 470e3), opamp ("IC5B", "y", "s", "s", -kRail, kRail),
    // the loop with nothing in it: 220k to the amplifier behind, which has 100k in its way back
    gain ("IC5A", "s", "g2", -0.4545), triode ("V2A", "12AX7", "c.p", "g2", "c.k"), R ("R16", "c.k", "0", 2200.0), R ("R45", "c.k", "c.a", 470.0), C ("C28", "c.a", "c.b", 220e-9), rheostat ("VR6", "c.b", "0", 10e3, Law::linear, presence, true), R ("R3", "A", "c.p", 100e3), C ("C14", "c.p", "r", 47e-9),
    R ("R20", "r", "g3", 2.2e6), R ("R23", "r", "0", 690e3), R ("R19", "g3", "0", 220e3), V ("RV.S", "rvs", 180.0), C ("RV.C", "rvs", "ro", 47e-6), R ("RV.R", "ro", "0", 1e3), C ("C40", "ro", "rv", 1e-9), R ("R62", "rv", "0", 220e3), R ("R44", "rv", "g3", 900e3),
    R ("c.tie", "c.p", "d.p", 1e12),                                          // carries nothing: it tells the solver which stages to take together
    triode ("V2B", "12AX7", "d.p", "g3", "d.k"), R ("R18", "d.k", "0", 1200.0), R ("R4", "A", "d.p", 100e3), C ("C15", "d.p", "k", 100e-9), R ("R22", "k", "g3", 470e3), R ("R47", "k", "0", 420e3),
    R ("R46", "k", "o8n", 220e3), rheostat ("VR8", "o8n", "o8", 1e6, Law::audio15, master1).on (way, a), rheostat ("VR10", "o8n", "o8", 1e6, Law::audio15, master2).on (way, b), C ("C46", "o8n", "o8", 22e-12), opamp ("IC8", "0", "o8n", "o8", -kRail, kRail),

    C ("P.C7", "o8", "PI.g1", 22e-9), R ("P.R20", "PI.g1", "PI.j", 1e6), R ("P.R21", "PI.g2", "PI.j", 1e6), R ("P.R19", "PI.k", "PI.j", 1000.0), R ("P.R18", "PI.j", "fb", 15e3), C ("P.C8", "PI.g2", "fb", 100e-9), R ("P.R6", "fb", "0", 4700.0), R ("P.R*", "fb", "f1", 4700.0), C ("P.C*", "f1", "0", 22e-9),
    triode ("V3A", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("V3B", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("P.R22", "P", "PI.a", 82e3), C ("P.C14", "P", "PI.a", 100e-12), R ("P.R23", "P", "PI.b", 100e3), C ("P.C15", "PI.a", "PI.b", 100e-12),
    gain ("TAP", "spk", "tap4", 0.5), R ("P.R56", "tap4", "f2", 56e3), C ("P.C10n", "tap4", "f2", 10e-9), R ("P.R17", "f2", "fb", 47e3), C ("P.C13", "f2", "fb", 100e-12),
    C ("P.C9", "PI.a", "OUT.d1", 47e-9).charges ("OUT.V1", false), C ("P.C10", "PI.b", "OUT.d2", 47e-9).charges ("OUT.V2", false), V ("OUT.VB", "bias", -50.0).idle(), R ("P.R27", "OUT.d1", "bias", 150e3), R ("P.R26", "OUT.d2", "bias", 150e3),
    // 1.5k for both tubes of a side and 1.5k more for the second: as one tube, 1.5k and a quarter of that
    R ("P.R24", "OUT.d1", "OUT.g1", 1875.0), R ("P.R25", "OUT.d2", "OUT.g2", 1875.0), R ("P.R31", "S", "OUT.s1", 235.0).on (output, high), R ("P.R34", "S", "OUT.s2", 235.0).on (output, high), R ("P.R31t", "OUT.p1", "OUT.s1", 235.0).on (output, low), R ("P.R34t", "OUT.p2", "OUT.s2", 235.0).on (output, low),
    pentode ("OUT.V1", "6L6GC", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0), pentode ("OUT.V2", "6L6GC", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0),
    transformer ("OT", "OUT.p1", "B", "OUT.p2", "spk", 5.154, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 16.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == way + 1);

// Three short springs (Accutronics 8DB2C1D: 250 ohm in, 2250 ohm out, medium decay). In front 470k against 220k with 1 nF, which leaves little
// above 1 kHz, then 47 ohm in the return of the tank and 100 uF, with 1k beside the coil that takes its share where the coil resists; behind them the dial of each channel straight at the coil, and an amplifier for
// each with 101 times between 330 Hz and 3.3 kHz that comes close to its supply when a note is hit. 1 nF and what follows are in the circuit.
class ShortSprings final : public Chamber
{
public:
    void prepare (double fs) override
    {
        const reverb::Coil coils[3] { { 0.0212, 4850.0 }, { 0.0249, 5150.0 }, { 0.0284, 4700.0 } }; bank_.prepare (fs, 0.032, 3); bank_.set (coils, 3); bank_.decay (0, 2.1, 0.9, 0.7); bank_.decay (1, 2.3, 0.9, 0.7); bank_.decay (2, 2.5, 0.9, 0.7); bank_.settle();
        const auto pole = [fs] (double hz) { return 1.0 - std::exp (-2.0 * dsp::kPi * hz / fs); };
        dull_ = pole (1061.0); wind_ = pole (4270.0); foot_ = pole (34.0); pickup_ = pole (15.5); low_ = pole (329.0); high_ = pole (3290.0); glide_ = pole (16.0); coil_.prepare(); coil_.set (kCore, true); clear();
    }
    void take (const Chamber& other) noexcept override { *this = static_cast<const ShortSprings&> (other); }
    void clear() noexcept override { bank_.clear(); coil_.clear(); a_ = b_ = c_ = d_ = e_ = g_ = loud_ = 0.0; dial_ = want_; }
    void dials (const float* f) noexcept override { want_ = 0.1 * (f[channel] > 0.5f ? f[reverb2] : f[reverb1]); }
    bool wanted() const noexcept override { return want_ > 0.0; }
    bool still() const noexcept override { return loud_ < 1.0e-6; }
    double process (double volts) noexcept override
    {
        a_ += dull_ * (0.319 * volts - a_); b_ += foot_ * (a_ - b_); dial_ += glide_ * (want_ - dial_);
        g_ += wind_ * (0.94 * (a_ - b_) / 47.0 - g_);
        float p[3]; bank_.process (coil_.process (g_), p); const double s = kPick * dial_ * (p[0] - 0.9 * p[1] + 0.8 * p[2]);
        c_ += pickup_ * (s - c_); const double x = s - c_; d_ += low_ * (x - d_); e_ += high_ * (x - d_ - e_);                // 1 + 22k / 220 above 329 Hz, less again above 3.3 kHz
        const double v = x + 100.0 * e_, out = std::abs (v) < 9.0 ? v : std::copysign (9.0 + 4.5 * std::tanh ((std::abs (v) - 9.0) / 4.5), v); loud_ = std::max (std::abs (out), 0.9998 * loud_); return out;
    }
private:
    static constexpr double kCore = 0.030, kPick = 0.72;                      // amperes at which the core of the coil gives up; volts for an ampere
    reverb::SpringBank bank_; reverb::CoilDriver coil_;
    double dull_ = 0, wind_ = 0, foot_ = 0, pickup_ = 0, low_ = 0, high_ = 0, glide_ = 0, a_ = 0, b_ = 0, c_ = 0, d_ = 0, e_ = 0, g_ = 0, want_ = 0, dial_ = 0, loud_ = 0;
};
std::unique_ptr<Chamber> make() { return std::make_unique<ShortSprings>(); }
const Tank kTank { "r", "rvs", reverb2, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, 0.0, {}, 0, 0.0, 0.0, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, make };

const LaneData kLane { { "amp.nineties-lead-100", "Nineties Lead 100", "Marshall JCM900 4100 Hi Gain Dual Reverb",
    "Channel A and channel B with their own gain, master and reverb, the shared tone network with Presence and the 5881 power section with its switch from pentode to triode, solved from the makers' service drawings: the operational amplifiers with their supply, the light emitting diodes of channel A, the bridge rectifier that clips channel B, the tubes behind them. The springs are a model of waves on three wires; the board that drives them and the amplifiers behind them follow the drawing. Not on the drawings, and ours: the high voltage (460 V), the output transformer, the resistance of the supply, the core of the tank and how loud the springs come back; the curves of the diodes are typical ones. The effects loop is empty, the direct and the recording output are left out; output for 16 ohm. Power Amp to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B", 47.0 }, "spk", "o8", 100.0, false, 4, -15.0, 5.0 },
    shown, derive, { way, output }, &kTank };
} // namespace
const LaneData& nineties() { return kLane; }
} // namespace mr::amp::lane
