// Randall RG80 and RG100 of 1997, whole: the green and the red channel, the shared tone network with Presence, the spring reverb and the transistor power
// section. No tube anywhere: every stage of the preamplifier is a field effect transistor (2N5458) on 24 V.
//
// From the makers' drawings of that year, with all values: "RG80 & 100 Preamp" revision 3 (11 November 1997), one preamplifier for both, and "RG100power"
// revision B (17 May 1997). One part is not in them: R30, 33k between the first master and the joint. An older drawing of the RG-80, which has no values, shows it
// there; without it the green master would load the red channel. Nothing else follows that older drawing, which is another amplifier: other diodes, Middle under
// Bass as in most amplifiers, two boost switches.
//
//   * Red: a stage with 0.47 uF at its source, so that the bass gets less gain than the rest, the gain dial of 50k with 4.7 nF and 22k beside it, a stage
//     with 10 uF at its source, a follower, two zener diodes of 3.9 V against each other, the master, one more stage of 2.5 times.
//   * What clips are the transistors themselves: a square and not the soft corner of a tube, hard where the drain meets the source, and a gate that conducts
//     above 0.6 V and charges 22 nF in front of it.
//   * In the tone network Middle is a resistor beside 10 nF, alone at the foot of its own branch, and does not meet Bass. Presence lets the treble through that
//     0.22 uF would take to ground.
//   * The power section takes its feedback from the current of the loudspeaker alone, over 0.22 ohm. The current follows the note, whatever the loudspeaker
//     resists with: its resonance and its coil come out in full, more than with any tube amplifier. The switch at the back sets how much current.
//   * The reverb hears only what lies above 1.5 kHz, a hundred times larger, from an amplifier on one supply of 24 V.
// Ours: the data of the transistors (3.5 mA and -1.4 V, between the limits of their makers), the value of R30, the tank and how loud it comes back, and that the output
// transistors leave 3 V of the supplies of 45 V. The loop is empty.
#include "LaneAmp.h"

#include "../reverb/Springs.h"

#include <algorithm>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { channel, gain1, master1, gain2, master2, treble, middle, bass, presence, reverb, ohms, powerAmp, level, load, shown, way = shown };
constexpr unsigned green = 1, red = 2, low = 1, high = 2;
const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Green|Red" },
    { "gain1", "Gain 1", Unit::none, 4.5f }, { "master1", "Master 1", Unit::none, 6.0f }, { "gain2", "Gain 2", Unit::none, 7.0f }, { "master2", "Master 2", Unit::none, 3.5f },
    { "treble", "Treble", Unit::none, 6.0f }, { "middle", "Middle", Unit::none, 4.0f }, { "bass", "Bass", Unit::none, 5.0f }, { "presence", "Presence", Unit::none, 5.0f }, { "reverb", "Reverb", Unit::none, 0.0f },
    { "ohms", "Speaker switch", Unit::choice, 1.0f, "2-4 ohm|8-16 ohm" },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "G|R" },
};
void derive (const float* f, float* inner) { inner[0] = f[channel] > 0.5f ? 1.0f : 0.0f; }

constexpr double kAmps = 0.0035, kShut = -1.4, kSlope = 150e3, kGateIs = 1.0e-13, kGateN = 1.05, kRail = 42.0;
constexpr Part flows (const char* ref, const char* drain, const char* source) { return R (ref, drain, source, kSlope); }              // what the drain's voltage adds to the current
constexpr Part gate (const char* ref, const char* g, const char* source) { return diode (ref, g, source, kGateIs, kGateN); }
const Part kParts[] = {
    V ("V24", "vc", 24.0),
    R ("Rin", "in", "0", 2.2e6), R ("R1.R2", "in", "x", 34e3), C ("C4.C13", "x", "0", 220e-12),       // 10 nF and 220 pF of the channel that is not played

    // Green
    C ("C5", "x", "g1", 10e-9).on (way, green), R ("R5", "g1", "0", 470e3).on (way, green), C ("C4", "g1", "0", 220e-12).on (way, green), jfet ("Q1", "d1", "g1", "s1", kAmps, kShut).on (way, green), flows ("Q1.r", "d1", "s1").on (way, green), R ("R3", "vc", "d1", 33e3).on (way, green), R ("R4", "s1", "0", 2200.0).on (way, green),
    C ("C2", "d1", "t1", 22e-9).on (way, green), pot ("VR1", "0", "w1", "t1", 50e3, Law::audio15, gain1).on (way, green), C ("C7", "t1", "w1", 4.7e-9).on (way, green), R ("R7", "w1", "g2", 1000.0).on (way, green), C ("C9", "g2", "d2", 22e-12).on (way, green),
    jfet ("Q2", "d2", "g2", "s2", kAmps, kShut).on (way, green), flows ("Q2.r", "d2", "s2").on (way, green), gate ("Q2.g", "g2", "s2").on (way, green), R ("R10", "vc", "d2", 33e3).on (way, green), R ("R8", "s2", "0", 2200.0).on (way, green),
    jfet ("Q3", "vc", "d2", "s3", kAmps, kShut).on (way, green), gate ("Q3.g", "d2", "s3").on (way, green), R ("R9", "s3", "0", 4700.0).on (way, green), R ("R6", "s3", "a", 1000.0).on (way, green), C ("C8", "a", "m", 1e-6).on (way, green),
    pot ("VR2", "0", "mw", "m", 50e3, Law::audio15, master1).on (way, green), R ("R30", "mw", "j", 33e3).on (way, green), R ("R29i", "j", "0", 65e3).on (way, green),

    // Red
    C ("C6", "x", "g1", 10e-9).on (way, red), R ("R13", "g1", "0", 1e6).on (way, red), C ("C13", "g1", "0", 220e-12).on (way, red), jfet ("Q4", "d1", "g1", "s1", kAmps, kShut).on (way, red), flows ("Q4.r", "d1", "s1").on (way, red), R ("R11", "vc", "d1", 33e3).on (way, red), R ("R14", "s1", "0", 2200.0).on (way, red), C ("C14", "s1", "0", 470e-9).on (way, red),
    C ("C12", "d1", "t1", 22e-9).on (way, red), pot ("VR3", "0", "w1", "t1", 50e3, Law::audio15, gain2).on (way, red), C ("C11", "t1", "k1", 4.7e-9).on (way, red), R ("R12", "k1", "w1", 22e3).on (way, red), R ("R15", "w1", "g2", 1000.0).on (way, red), C ("C16", "g2", "d2", 22e-12).on (way, red),
    jfet ("Q5", "d2", "g2", "s2", kAmps, kShut).on (way, red), flows ("Q5.r", "d2", "s2").on (way, red), gate ("Q5.g", "g2", "s2").on (way, red), R ("R19", "vc", "d2", 33e3).on (way, red), R ("R16", "s2", "0", 2200.0).on (way, red), C ("C17", "s2", "0", 10e-6).on (way, red),
    jfet ("Q6", "vc", "d2", "s3", kAmps, kShut).on (way, red), gate ("Q6.g", "d2", "s3").on (way, red), R ("R18", "s3", "0", 4700.0).on (way, red), R ("R17", "s3", "a", 1000.0).on (way, red), C ("C15", "a", "m", 1e-6).on (way, red), clamp ("D5.D6", "m", "0", 3.9).on (way, red),
    pot ("VR4", "0", "g7", "m", 50e3, Law::audio15, master2).on (way, red), R ("R21.R24", "g7", "0", 1.11e6).on (way, red),
    jfet ("Q7", "d7", "g7", "s7", kAmps, kShut).on (way, red), flows ("Q7.r", "d7", "s7").on (way, red), R ("R26", "vc", "d7", 33e3).on (way, red), R ("R27", "s7", "0", 10e3).on (way, red), C ("C19", "d7", "c7", 1e-6).on (way, red), R ("R29", "c7", "j", 33e3).on (way, red), R ("R30i", "j", "0", 39e3).on (way, red),

    // Three followers with the tone network between them
    gain ("Q10", "j", "q10", 0.95), R ("Q10.s", "q10", "f", 420.0), C ("C21", "f", "th", 470e-12), R ("R31", "f", "tx", 47e3), C ("C24", "tx", "tl", 33e-9), C ("C23", "tx", "tm", 10e-9), C ("C25", "tm", "0", 10e-9), rheostat ("VR6", "tm", "0", 50e3, Law::linear, middle),
    pot ("VR5", "tl", "to", "th", 250e3, Law::linear, treble), rheostat ("VR7", "tl", "tb", 250e3, Law::linear, bass), R ("R22", "tb", "0", 10e3), R ("R38.R39.R59", "to", "0", 524e3),
    gain ("Q11.Q8", "to", "q8", 0.90), R ("R32", "q8", "pz", 1420.0), rheostat ("VR8", "pz", "pc", 10e3, Law::linear, presence), C ("C27", "pc", "0", 220e-9), R ("R36", "pz", "o", 2200.0),
    V ("SW.RV", "rvs", 12.0), C ("C28", "rvs", "rt", 220e-9), pot ("VR9", "0", "rw", "rt", 10e3, Law::audio15, reverb), R ("R37", "rw", "o", 100e3),

    C ("P.C2", "o", "pn", 220e-9), R ("P.R5", "pn", "0", 47e3), opamp ("PA", "pn", "mi", "po", -kRail, kRail), R ("P.R17.R18", "mi", "0", 3873.0),
    // 0.22 ohm in the way of the loudspeaker; the two amplifiers of the list that take the difference stand for its place at the ground end
    R ("R2", "po", "spk", 0.22), gain ("S.a", "po", "sa", 2.0), gain ("S.b", "spk", "sb", -2.0), R ("P.R20a", "sa", "fx", 3000.0), R ("P.R20b", "sb", "fx", 3000.0), R ("SW1", "fx", "mi", 1.0).on (ohms, low), R ("P.R4", "fx", "mi", 4700.0).on (ohms, high),
    R ("RL", "spk", "0", 8.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == way + 1);

// The amplifier in front: 1 + 470k / 4.7k from 1540 Hz up, between the ends of one supply of 24 V; 1 uF and 100 ohm to the coil, whose current falls with the frequency. The one
// behind: 1 + 1M / 10k from 1590 Hz up, 22 pF across the 1M. Two long springs.
class SplashSprings final : public Chamber
{
public:
    void prepare (double fs) override
    {
        const reverb::Coil coils[2] { { 0.0318, 4250.0 }, { 0.0397, 4450.0 } }; bank_.prepare (fs, 0.043, 2); bank_.set (coils, 2); bank_.decay (0, 2.7, 0.9, 0.75); bank_.decay (1, 3.0, 0.9, 0.75); bank_.settle();
        const auto pole = [fs] (double hz) { return 1.0 - std::exp (-2.0 * dsp::kPi * hz / fs); };
        front_ = pole (1539.0); coil_ = pole (300.0 / (2.0 * dsp::kPi * 0.127)); behind_ = pole (1591.0); top_ = pole (7234.0); clear();
    }
    void take (const Chamber& other) noexcept override { *this = static_cast<const SplashSprings&> (other); }
    void clear() noexcept override { bank_.clear(); a_ = b_ = c_ = d_ = loud_ = 0.0; }
    void dials (const float* f) noexcept override { open_ = f[reverb] > 0.0f; }
    bool wanted() const noexcept override { return open_; }
    bool still() const noexcept override { return loud_ < 1.0e-6; }
    double process (double volts) noexcept override
    {
        a_ += front_ * (volts - a_); b_ += coil_ * (swing (volts + 100.0 * (volts - a_)) / 300.0 - b_);
        float p[2]; bank_.process ((float) b_, p); const double s = kPick * (p[0] - 0.9 * p[1]);
        c_ += behind_ * (s - c_); d_ += top_ * (s + 100.0 * (s - c_) - d_); const double out = swing (d_); loud_ = std::max (std::abs (out), 0.9998 * loud_); return out;
    }
private:
    static double swing (double v) noexcept { return std::abs (v) < 7.0 ? v : std::copysign (7.0 + 3.5 * std::tanh ((std::abs (v) - 7.0) / 3.5), v); }
    static constexpr double kPick = 0.79;                                     // volts at the end of the tank for an ampere: that of the Hot Rod Deluxe, whose drawing prints it for a tank of this kind
    reverb::SpringBank bank_; bool open_ = false;
    double front_ = 0, coil_ = 0, behind_ = 0, top_ = 0, a_ = 0, b_ = 0, c_ = 0, d_ = 0, loud_ = 0;
};
std::unique_ptr<Chamber> make() { return std::make_unique<SplashSprings>(); }
const Tank kTank { "to", "rvs", reverb, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, 0.0, {}, 0, 0.0, 0.0, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, make };

const LaneData kLane { { "amp.cold-steel-100", "Cold Steel 100", "Randall RG80 / RG100 (1997)",
    "The green and the red channel with their gain and master, the shared tone network, Presence, the reverb and the transistor power section with the speaker switch at its back, solved from the makers' drawings of 1997: one preamplifier for the RG80 and the RG100, and the power section of the RG100. Every stage in front is a field effect transistor and clips as the part does, gate included; two zener diodes stand in front of the red master. The power section takes its feedback from the current of the loudspeaker, so the loudspeaker's resonance and its coil come out in full. Not on these drawings, and ours: the data of the transistors, which are typical ones, 33k between the green master and the tone network, the tank and how loud the springs come back, and the 3 V that the output transistors leave of 45. The transistors of the power section are an ideal amplifier between its supplies. The loop is empty. Power Amp, Level and Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "rvs", 1.0 }, "spk", "o", 110.0, false, 4, -6.0, 35.0 },
    shown, derive, { way }, &kTank };
} // namespace
const LaneData& coldSteel() { return kLane; }
} // namespace mr::amp::lane
