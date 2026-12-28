// Marshall JCM2000 DSL100, whole: Classic Gain with Clean and Crunch, Ultra Gain with Lead 1 and Lead 2, the tone network with its Tone Shift,
// Presence and Deep in the feedback of the power section, the spring reverb with a level for each channel. From the makers' service drawings:
// main board JCM2-60-02 issue 9 (2003), front board JCM2-61-00 issue 5, reverb board JCM2-63-02 issue 6, output board JCM2-62-02 issue 3; what
// the switches are called and do from the handbook, pages 3 to 5.
//
//   * One tube more in Ultra Gain. The first stage feeds two gain networks through a relay, which puts the other one to ground. Classic goes
//     from its dial straight to the third grid, Ultra passes V1A first. Both meet there through 470k each. In Ultra a transistor puts 22k to
//     ground behind V2A, so that both channels come out about as loud.
//   * Clean and Crunch are two ways through one network: 100k, 82k and 220 pF with a hollow of 47 nF and 10k, or 4.7 nF and 470k with 470 pF
//     and a bright capacitor ten times as large. Lead 1 has 150k across the dial and 10k in the cathode bypass; Lead 2 has neither, but 470 pF
//     from the grid to ground.
//   * Tone Shift makes 33k into 101k, 470 pF into 235 pF and 22 nF in front of the middle dial into 11 nF.
//   * Deep is a coil made of an operational amplifier: with 10 uF it draws the feedback down around 53 Hz, where the power section then gives more.
//   * The reverb is driven with a current: what flows through the tank is made to follow the signal by 22 ohm in its return.
// Ours: the high voltage (485 V is what owners measure at the sister TSL100), the output transformer, the resistance of the supply, the
// core of the tank, how loud the springs come back.
#include "LaneAmp.h"

#include "../reverb/Springs.h"

#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { channel, mode1, gain1, volume1, mode2, gain2, volume2, treble, middle, bass, toneShift, presence, deep, reverb1, reverb2, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, crunch, lead };
constexpr unsigned classic = 1, ultra = 2, first = 1, second = 2;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Classic Gain|Ultra Gain" },
    { "mode1", "Classic Mode", Unit::choice, 1.0f, "Clean|Crunch" }, { "gain1", "Classic Gain", Unit::none, 5.5f }, { "volume1", "Classic Volume", Unit::none, 5.0f },
    { "mode2", "Ultra Mode", Unit::choice, 0.0f, "Lead 1|Lead 2" }, { "gain2", "Ultra Gain", Unit::none, 5.0f }, { "volume2", "Ultra Volume", Unit::none, 4.5f },
    { "treble", "Treble", Unit::none, 5.0f }, { "middle", "Middle", Unit::none, 6.0f }, { "bass", "Bass", Unit::none, 5.0f }, { "toneShift", "Tone Shift", Unit::choice, 0.0f, "Out|In" },
    { "presence", "Presence", Unit::none, 4.0f }, { "deep", "Deep", Unit::choice, 0.0f, "Off|On" }, { "reverb1", "Classic Reverb", Unit::none, 0.0f }, { "reverb2", "Ultra Reverb", Unit::none, 0.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "C|U" }, { "_crunch", "", Unit::choice, 0.0f, "0|1" }, { "_lead", "", Unit::choice, 0.0f, "1|2" },
};
void derive (const float* f, float* inner) { const bool u = f[channel] > 0.5f; inner[0] = u ? 1.0f : 0.0f; inner[1] = u ? 0.0f : f[mode1]; inner[2] = u ? f[mode2] : 0.0f; }

const Part kParts[] = {
    // Two 330 uF one above the other, 270 ohm in place of a choke, two 100 uF; then the droppers of the drawing
    V ("HT", "B", 485.0), C ("PS.C38", "B", "0", 165e-6), R ("PS.R73", "B", "0", 440e3), R ("PS.R71", "B", "S", 270.0), C ("PS.C34", "S", "0", 50e-6), R ("PS.R64", "S", "0", 440e3), R ("PS.R63", "S", "P", 4700.0), C ("PS.C33", "P", "0", 22e-6), R ("PS.R62", "P", "D", 1000.0), C ("PS.C32", "D", "0", 22e-6),
    R ("PS.R61", "D", "E", 4700.0), C ("PS.C31", "E", "0", 22e-6), R ("PS.R24", "E", "F", 10e3), C ("PS.C20", "F", "0", 10e-6), R ("PS.R28", "F", "G", 2200.0), C ("PS.C19", "G", "0", 10e-6), R ("PS.R19", "E", "H", 10e3), C ("PS.C10", "H", "0", 10e-6),
    R ("PS.V1A", "G", "0", 330e3).on (way, classic),                          // it is not played there but draws its current
    R ("R11", "in", "0", 1e6), R ("R12", "in", "g1", 68e3),

    triode ("V1B", "12AX7", "a.p", "g1", "a.k"), R ("R13", "H", "a.p", 220e3), R ("R14", "a.k", "0", 1800.0), C ("C12", "a.k", "0", 4.7e-6), C ("C9", "a.p", "a.k", 100e-12), C ("C8", "a.p", "s", 22e-9), R ("R20", "s", "0", 1e6),

    // Classic Gain. In Crunch the first network hangs on with one end and only loads
    C ("F.C5", "s", "n8", 220e-12).on (way, classic).on (crunch, first), R ("F.R8", "n8", "nb", 82e3).on (way, classic).on (crunch, first), R ("F.R6", "s", "na", 100e3).on (way, classic).on (crunch, first), C ("F.C2", "na", "nc", 47e-9).on (way, classic).on (crunch, first), R ("F.R2", "nc", "0", 10e3).on (way, classic).on (crunch, first),
    R ("F.R7", "nb", "na", 150e3).on (way, classic).on (crunch, first), R ("F.R3", "na", "0", 1e6).on (way, classic).on (crunch, first), R ("F.R10", "nb", "v.t", 100e3).on (way, classic).on (crunch, first),
    R ("F.idle", "s", "0", 600e3).on (way, classic).on (crunch, second), C ("F.C8", "s", "nd", 4.7e-9).on (way, classic).on (crunch, second), R ("F.R12", "nd", "v.t", 470e3).on (way, classic).on (crunch, second), C ("F.C7", "nd", "v.t", 470e-12).on (way, classic).on (crunch, second),
    pot ("VR1", "0", "v.w", "v.t", 1e6, Law::audio15, gain1).on (way, classic), C ("F.C4", "v.t", "v.w", 100e-12).on (way, classic).on (crunch, first), C ("F.C6", "v.t", "v.w", 1.1e-9).on (way, classic).on (crunch, second),
    R ("R80", "v.w", "g3", 470e3).on (way, classic), R ("R79c", "g3", "0", 471e3).on (way, classic),

    // Ultra Gain
    C ("F.C10", "s", "nd", 4.7e-9).on (way, ultra), C ("F.C11", "nd", "nk", 2.2e-9).on (way, ultra), R ("F.R20", "nk", "v.t", 47e3).on (way, ultra), R ("F.R19", "nd", "v.t", 470e3).on (way, ultra), pot ("VR3", "0", "v.w", "v.t", 1e6, Law::audio15, gain2).on (way, ultra), C ("F.C12", "v.t", "v.w", 470e-12).on (way, ultra),
    R ("F.R21", "v.t", "0", 150e3).on (way, ultra).on (lead, first), C ("F.C13", "v.w", "0", 470e-12).on (way, ultra).on (lead, second),
    triode ("V1A", "12AX7", "b.p", "v.w", "b.k").on (way, ultra), R ("R15", "b.k", "0", 1800.0).on (way, ultra), C ("C13", "b.k", "b.c", 1e-6).on (way, ultra), R ("R21", "b.c", "0", 10e3).on (way, ultra).on (lead, first), R ("SW3a", "b.c", "0", 1.0).on (way, ultra).on (lead, second),
    R ("R22", "G", "b.p", 100e3).on (way, ultra), C ("C17", "G", "b.p", 470e-12).on (way, ultra), C ("C16", "b.p", "q", 4.7e-9).on (way, ultra), R ("R27", "q", "0", 1e6).on (way, ultra), R ("R26", "q", "q3", 11e3).on (way, ultra), C ("C18", "q3", "0", 470e-12).on (way, ultra), R ("R79", "q3", "g3", 470e3).on (way, ultra),
    R ("R80u", "g3", "0", 520e3).on (way, ultra),                             // to the dial of Classic, whose network is at ground then
    R ("R18", "g3", "0", 2.2e6),

    R ("b.tie", "b.p", "c.p", 1e12).on (way, ultra), R ("c.tie", "c.p", "d.p", 1e12),                   // these carry nothing: they tell the solver which stages to take together
    triode ("V2B", "12AX7", "c.p", "g3", "c.k"), R ("R17", "c.k", "0", 4700.0), R ("R23", "F", "c.p", 100e3), C ("C15", "c.p", "c.c", 22e-9), R ("R29", "c.c", "g4", 470e3), R ("R30", "g4", "0", 470e3),
    triode ("V2A", "12AX7", "d.p", "g4", "d.k"), R ("R34", "d.k", "0", 2200.0), R ("R32", "E", "d.p", 100e3), C ("C23", "d.p", "d.c", 22e-9), R ("R37", "d.c", "m", 220e3), R ("R44", "m", "0", 22085.0).on (way, ultra), R ("REV.in", "m", "0", 260e3),
    // the reverb comes back over the last of its amplifiers and 220 nF
    V ("RV.S", "rvs", 180.0), C ("F.C14", "rvs", "rr", 220e-9), R ("F.R29", "rr", "0", 10e3), R ("R42", "rr", "g5", 49.2e3), R ("R39", "m", "g5", 100e3), R ("R40", "g5", "0", 47e3),
    triode ("V3B", "12AX7", "e.p", "g5", "e.k"), R ("R31", "e.k", "0", 1000.0), R ("R1", "D", "e.p", 100e3), triode ("V3A", "12AX7", "D", "e.p", "f"), R ("R48", "f", "0", 100e3),

    R ("F.R35", "f", "x", 33e3).on (toneShift, first), R ("F.R36", "f", "x", 101e3).on (toneShift, second), C ("F.C20", "f", "th", 470e-12).on (toneShift, first), C ("F.C19", "f", "th", 235e-12).on (toneShift, second), C ("F.C21", "x", "tl", 22e-9), C ("F.C23", "x", "mw", 22e-9).on (toneShift, first), C ("F.C22", "x", "mw", 11e-9).on (toneShift, second),
    pot ("VR9", "tl", "to", "th", 200e3, Law::linear, treble), rheostat ("VR7", "tl", "tm", 1e6, Law::audio15, bass), pot ("VR8", "0", "mw", "tm", 22e3, Law::linear, middle), R ("F.R38", "to", "u", 470e3),
    pot ("VR2", "0", "v", "u", 1e6, Law::audio15, volume1).on (way, classic), pot ("VR4", "0", "v", "u", 1e6, Law::audio15, volume2).on (way, ultra), R ("VR.idle", "u", "0", 1e6), R ("F.R40", "v", "0", 2.88e6),

    C ("C28", "v", "PI.g1", 22e-9), R ("R53", "PI.g1", "PI.j", 1e6), R ("R54", "PI.g2", "PI.j", 1e6), R ("R49", "PI.k", "PI.j", 470.0), R ("R55", "PI.j", "fb", 10e3), C ("C29", "PI.g2", "fb", 100e-9), R ("R56", "fb", "0", 4700.0),
    triode ("V4B", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("V4A", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("R3", "P", "PI.a", 82e3), R ("R2", "P", "PI.b", 100e3), C ("C5", "PI.a", "PI.b", 47e-12),
    gain ("TAP", "spk", "tap4", 0.5), R ("O.R19", "tap4", "f2", 47e3), C ("C30", "fb", "f2", 47e-6), R ("R59", "f2", "0", 1e6), C ("F.C30", "f2", "pr", 100e-9), rheostat ("VR10", "pr", "0", 5e3, Law::linear, presence, true),
    R ("SW5a", "f2", "dc", 10e3).on (deep, first), R ("SW5b", "f2", "dc", 1.0).on (deep, second), C ("F.C29", "dc", "dp", 10e-6), R ("F.R41", "dp", "dw", 270.0), R ("F.R42", "dw", "0", 330.0), gain ("IC2B", "dp", "do", 1.0), C ("F.C28", "do", "dw", 10e-6),

    C ("C6", "PI.a", "OUT.d1", 22e-9).charges ("OUT.V1", false), C ("C7", "PI.b", "OUT.d2", 22e-9).charges ("OUT.V2", false), V ("OUT.VB", "bias", -45.0).idle(), R ("R67", "OUT.d1", "bias", 220e3), R ("R69", "OUT.d2", "bias", 220e3),
    R ("R7", "OUT.d1", "OUT.g1", 2800.0), R ("R10", "OUT.d2", "OUT.g2", 2800.0), R ("R60", "S", "OUT.s1", 500.0), R ("R74", "S", "OUT.s2", 500.0),
    pentode ("OUT.V1", "EL34", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0), pentode ("OUT.V2", "EL34", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0),
    transformer ("OT", "OUT.p1", "B", "OUT.p2", "spk", 5.154, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 16.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == lead + 1);

// The reverb board. Four amplifiers side by side push the tank until 22 ohm in its return see the signal, so the current is given and not the
// voltage; 680 ohm across the coil take over where its impedance rises. The tank is an Accutronics 4BB3C1D: 150 ohm in, 2250 ohm out, two long
// springs, long decay. Behind it one amplifier for the springs and one with an input for the dial of each channel.
class CurrentTank final : public Chamber
{
public:
    void prepare (double fs) override
    {
        const reverb::Coil coils[2] { { 0.0327, 4350.0 }, { 0.0416, 4150.0 } }; bank_.prepare (fs, 0.045, 2); bank_.set (coils, 2); bank_.decay (3.1, 1.0, 0.72); bank_.settle();
        const auto pole = [fs] (double hz) { return 1.0 - std::exp (-2.0 * dsp::kPi * hz / fs); };
        board_ = pole (8750.0); foot_ = pole (154.0); coil_ = pole (4780.0); pickup_ = pole (93.0); low_ = pole (219.0); high_ = pole (6050.0); wire_ = pole (106.0); glide_ = pole (16.0); drive_.prepare(); drive_.set (kCore, false); clear();
    }
    void take (const Chamber& other) noexcept override { *this = static_cast<const CurrentTank&> (other); }
    void clear() noexcept override { bank_.clear(); drive_.clear(); a_ = b_ = c_ = d_ = e_ = g_ = h_ = loud_ = 0.0; dial_ = want_; }
    void dials (const float* f) noexcept override { want_ = 0.1 * (f[channel] > 0.5f ? f[reverb2] : f[reverb1]); }
    bool wanted() const noexcept override { return want_ > 0.0; }
    bool still() const noexcept override { return loud_ < 1.0e-6; }
    double process (double volts) noexcept override
    {
        a_ += board_ * (0.176 * volts - a_); b_ += foot_ * (a_ - b_);
        c_ += coil_ * (0.963 * (a_ - b_) / 22.0 - c_);                        // amperes in the coil
        float picked[2]; bank_.process (drive_.process (c_), picked);
        const double s = kPick * (picked[0] - 0.85 * picked[1]); d_ += pickup_ * (s - d_);
        const double x = 0.87 * (s - d_); e_ += high_ * (x - e_); g_ += low_ * (e_ - g_);
        const double y = rail (x + 17.0 * (e_ - g_)); h_ += wire_ * (y - h_); dial_ += glide_ * (want_ - dial_);
        const double out = rail (5.7 * 0.69 * dial_ * (y - h_)); loud_ = std::max (std::abs (out), 0.9998 * loud_); return out;
    }
private:
    static double rail (double v) noexcept { return 13.5 * std::tanh (v / 13.5); }
    static constexpr double kCore = 0.040, kPick = 0.68;                      // amperes at which the core of the coil gives up; volts for an ampere
    reverb::SpringBank bank_; reverb::CoilDriver drive_;
    double board_ = 0, foot_ = 0, coil_ = 0, pickup_ = 0, low_ = 0, high_ = 0, wire_ = 0, glide_ = 0, a_ = 0, b_ = 0, c_ = 0, d_ = 0, e_ = 0, g_ = 0, h_ = 0, want_ = 0, dial_ = 0, loud_ = 0;
};
std::unique_ptr<Chamber> make() { return std::make_unique<CurrentTank>(); }
const Tank kTank { "m", "rvs", reverb2, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, 0.0, {}, 0, 0.0, 0.0, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, make };

const LaneData kLane { { "amp.twin-lead-100", "Twin Lead 100", "Marshall JCM2000 DSL100",
    "Classic Gain (Clean, Crunch) and Ultra Gain (Lead 1, Lead 2) with their own gain, volume and reverb, the shared tone network with Tone Shift, Presence, Deep and the EL34 power section, solved from the makers' service drawings of all four boards. The springs are a model of waves on two wires; the board that drives them with a current and the two amplifiers behind them follow the drawing. Not on the drawings, and ours: the high voltage (485 V, measured by owners of the sister amplifier), the output transformer, the resistance of the supply, the core of the tank and how loud the springs come back. The effects loop is empty and out of the circuit; output for 16 ohm. Power Amp to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B", 42.0 }, "spk", "v", 100.0, false, 4, -16.0, 6.0 },
    shown, derive, { way }, &kTank };
} // namespace
const LaneData& twinLead() { return kLane; }
} // namespace mr::amp::lane
