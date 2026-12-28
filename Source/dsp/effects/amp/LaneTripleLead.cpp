// Marshall JCM2000 TSL100, whole: Clean, Crunch and Lead with a tone network each, two sets of reverb, presence and Deep, and the switch that makes
// 25 W of 100. From the makers' service drawings: main board TL10-60-02 issue 7 (2003), overdrive board TL10-61-02 issue 4, output board
// TL10-62-02 issue 6, reverb board TL10-63-02 issue 4, clean board TL10-65-02 issue 4, crunch board TL10-66-01 issue 2 (all 1998); what the
// switches do and how they are called from the handbook of 2004, pages 2 to 5 and the diagrams on pages 26 to 29.
//
// Phase inverter, output tubes and the filters of the supply are the ones of its smaller sister, the DSL100 (LaneTwinLead.cpp): the makers used one
// plan for both. Lead is Lead 2 of the DSL100 with other values, Crunch near its Lead 1; Clean, the tone networks and what stands around them are its own:
//
//   * Clean has a tone network in front of its gain dial and nothing behind it: 100k from the first plate to a point where treble dial, 47 nF with
//     the middle dial, and the bass dial with 10k meet. Mid Boost lifts the foot of the middle dial from ground onto 220k and 2.2 nF, so that hardly
//     any of the middle is taken out. From the gain dial the signal goes straight to the third grid, and the follower feeds the volume dial over 47k.
//     A transistor puts 10 nF across the cathode of V2A, for the brilliance.
//   * Crunch goes through V1A, which the DSL100 has only in its other channel: 470k in front of a dial of 200k, and 10k in the cathode bypass.
//   * Lead bridges those 10k and has 47k with 2.2 nF beside its 470k, 470 pF across the dial and 470 pF from its wiper to ground. The gain
//     networks of all channels hang on the first plate always; only behind the dials light dependent resistors choose.
//   * Between V1A and V2B: 2.2 nF, 11k and 100 pF. V1B has 100k.
//   * Virtual Power Reduction puts 680k between the phase inverter and the grids of the output tubes, where 220k go to their bias. The handbook
//     says about 25 W; with these parts it is a quarter of the drive, and driven hard still half of the power.
//   * Deep, off, leaves 10k in front of its coil in Crunch and Lead, but 4.7k in Clean, where it can always be heard a little.
// Ours: the high voltage (485 V, measured by owners), the output transformer, the resistance of the supply, the tank (the drawing shows its two
// jacks only) and its core, how loud the springs come back, the resistance of the light dependent resistors (none when lit, open when dark).
#include "LaneAmp.h"

#include "../reverb/Springs.h"

#include <algorithm>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum
{
    channel, gain1, volume1, midBoost, treble1, middle1, bass1, gain2, volume2, toneShift2, treble2, middle2, bass2, gain3, volume3, toneShift3, treble3, middle3, bass3,
    vpr, reverb1, presence1, deep1, reverb2, presence2, deep2, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, boost, shift, foot
};
constexpr unsigned clean = 1, crunch = 2, lead = 4, driven = crunch | lead, first = 1, second = 2;
constexpr unsigned overOut = 1, cleanOut = 2, in = 4;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Clean|Crunch|Lead" },
    { "gain1", "Clean Gain", Unit::none, 6.0f }, { "volume1", "Clean Volume", Unit::none, 5.5f }, { "midBoost", "Mid Boost", Unit::choice, 0.0f, "Out|In" }, { "treble1", "Clean Treble", Unit::none, 6.0f }, { "middle1", "Clean Middle", Unit::none, 5.0f }, { "bass1", "Clean Bass", Unit::none, 5.0f },
    { "gain2", "Crunch Gain", Unit::none, 5.0f }, { "volume2", "Crunch Volume", Unit::none, 4.5f }, { "toneShift2", "Crunch Tone Shift", Unit::choice, 0.0f, "Out|In" }, { "treble2", "Crunch Treble", Unit::none, 5.0f }, { "middle2", "Crunch Middle", Unit::none, 6.0f }, { "bass2", "Crunch Bass", Unit::none, 5.0f },
    { "gain3", "Lead Gain", Unit::none, 4.5f }, { "volume3", "Lead Volume", Unit::none, 4.0f }, { "toneShift3", "Lead Tone Shift", Unit::choice, 0.0f, "Out|In" }, { "treble3", "Lead Treble", Unit::none, 5.0f }, { "middle3", "Lead Middle", Unit::none, 6.0f }, { "bass3", "Lead Bass", Unit::none, 5.0f },
    { "vpr", "V.P.R.", Unit::choice, 0.0f, "Out (100 W)|In (25 W)" },
    { "reverb1", "Clean Reverb", Unit::none, 0.0f }, { "presence1", "Clean Presence", Unit::none, 5.0f }, { "deep1", "Clean Deep", Unit::choice, 0.0f, "Off|On" },
    { "reverb2", "Lead / Crunch Reverb", Unit::none, 0.0f }, { "presence2", "Lead / Crunch Presence", Unit::none, 4.0f }, { "deep2", "Lead / Crunch Deep", Unit::choice, 0.0f, "Off|On" },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "C|K|L" }, { "_boost", "", Unit::choice, 0.0f, "0|1" }, { "_shift", "", Unit::choice, 0.0f, "0|1" }, { "_foot", "", Unit::choice, 0.0f, "10k|4k7|0" },
};
void derive (const float* f, float* inner)
{
    const int c = std::clamp ((int) std::lround (f[channel]), 0, 2);
    inner[0] = (float) c; inner[1] = c == 0 ? f[midBoost] : 0.0f; inner[2] = c == 0 ? 0.0f : f[c == 1 ? toneShift2 : toneShift3];
    inner[3] = f[c == 0 ? deep1 : deep2] > 0.5f ? 2.0f : c == 0 ? 1.0f : 0.0f;
}

const Part kParts[] = {
    V ("HT", "B", 485.0), C ("PS.C38", "B", "0", 165e-6), R ("PS.R73", "B", "0", 440e3), R ("PS.R71", "B", "S", 270.0), C ("PS.C34", "S", "0", 50e-6), R ("PS.R64", "S", "0", 440e3), R ("PS.R63", "S", "P", 4700.0), C ("PS.C33", "P", "0", 22e-6), R ("PS.R62", "P", "D", 1000.0), C ("PS.C32", "D", "0", 22e-6),
    R ("PS.R61", "D", "E", 4700.0), C ("PS.C31", "E", "0", 22e-6), R ("PS.R24", "E", "F", 10e3), C ("PS.C20", "F", "0", 10e-6), R ("PS.R28", "F", "G", 2200.0), C ("PS.C19", "G", "0", 10e-6), R ("PS.R19", "E", "H", 10e3), C ("PS.C10", "H", "0", 10e-6),
    R ("PS.V1A", "G", "0", 330e3).on (way, clean),                            // its grid is at ground there, but it draws its current
    R ("R11", "in", "0", 1e6), R ("R12", "in", "g1", 68e3),
    triode ("V1B", "12AX7", "a.p", "g1", "a.k"), R ("R13", "H", "a.p", 100e3), R ("R14", "a.k", "0", 1800.0), C ("C12", "a.k", "0", 4.7e-6), C ("C9", "a.p", "a.k", 100e-12), C ("C8", "a.p", "s", 22e-9), R ("R20", "s", "0", 1e6),

    // The gain networks that are not played hang on all the same: 47k and two times 470 pF one behind the other of Lead, 670k of Crunch
    R ("L.idle", "s", "sl", 47e3).on (way, clean | crunch), C ("L.idleC", "sl", "0", 235e-12).on (way, clean | crunch), R ("L.idleR", "s", "0", 1.4e6).on (way, clean | crunch), R ("K.idle", "s", "0", 670e3).on (way, clean | lead),

    // Clean: the tone network, then the gain dial
    R ("CL.R4", "s", "nd", 100e3).on (way, clean), C ("CL.C8", "s", "nh", 220e-12).on (way, clean), pot ("CL.VR2", "nd", "v.t", "nh", 200e3, Law::audio15, treble1).on (way, clean), C ("CL.C7", "nd", "nm", 47e-9).on (way, clean), rheostat ("CL.VR3", "nm", "ny", 22e3, Law::linear, middle1).on (way, clean),
    R ("CL.SW2", "ny", "0", 1.0).on (way, clean).on (boost, first), R ("CL.R3", "ny", "0", 220e3).on (way, clean).on (boost, second), C ("CL.C5", "ny", "0", 2.2e-9).on (way, clean).on (boost, second), rheostat ("CL.VR4", "nd", "nk", 200e3, Law::audio15, bass1).on (way, clean), R ("CL.R5", "nk", "0", 10e3).on (way, clean),
    pot ("CL.VR1", "0", "v.w", "v.t", 1e6, Law::audio15, gain1).on (way, clean), C ("CL.C3", "v.t", "v.w", 100e-12).on (way, clean), R ("R80", "v.w", "g3", 470e3).on (way, clean), R ("R79c", "g3", "0", 471e3).on (way, clean),

    // Crunch and Lead: the gain networks and V1A
    C ("K.C3", "s", "nd", 4.7e-9).on (way, driven), R ("K.R3", "nd", "v.t", 470e3).on (way, driven), C ("K.C5", "v.t", "v.w", 470e-12).on (way, driven), pot ("K.VR1", "0", "v.w", "v.t", 200e3, Law::audio15, gain2).on (way, crunch),
    C ("L.C7", "nd", "nk", 2.2e-9).on (way, lead), R ("L.R7", "nk", "v.t", 47e3).on (way, lead), pot ("L.VR1", "0", "v.w", "v.t", 1e6, Law::audio15, gain3).on (way, lead), C ("L.C8", "v.w", "0", 470e-12).on (way, lead), R ("R16", "v.w", "0", 1e6).on (way, driven),
    triode ("V1A", "12AX7", "b.p", "v.w", "b.k").on (way, driven), R ("R15", "b.k", "0", 1800.0).on (way, driven), C ("C13", "b.k", "b.c", 1e-6).on (way, driven), R ("R21", "b.c", "0", 10e3).on (way, crunch), R ("RL2b", "b.c", "0", 1.0).on (way, lead),
    R ("R22", "G", "b.p", 100e3).on (way, driven), C ("C17", "G", "b.p", 470e-12).on (way, driven), C ("C16", "b.p", "q", 2.2e-9).on (way, driven), R ("R27", "q", "0", 1e6).on (way, driven), R ("R26", "q", "q3", 11e3).on (way, driven), C ("C18", "q3", "0", 100e-12).on (way, driven), R ("R79", "q3", "g3", 470e3).on (way, driven),
    R ("R80u", "g3", "0", 470e3).on (way, driven), R ("R18", "g3", "0", 2.2e6),

    R ("b.tie", "b.p", "c.p", 1e12).on (way, driven), R ("c.tie", "c.p", "d.p", 1e12),                  // these carry nothing: they tell the solver which stages to take together
    triode ("V2B", "12AX7", "c.p", "g3", "c.k"), R ("R17", "c.k", "0", 4700.0), R ("R23", "F", "c.p", 100e3), C ("C15", "c.p", "c.c", 22e-9), R ("R29", "c.c", "g4", 470e3), R ("R30", "g4", "0", 470e3),
    // 10 nF across the cathode in Clean; with 100k behind them, as in the other two, they do nothing
    triode ("V2A", "12AX7", "d.p", "g4", "d.k"), R ("R34", "d.k", "0", 2200.0), C ("C24", "d.k", "0", 10e-9).on (way, clean), R ("R32", "E", "d.p", 100e3), C ("C23", "d.p", "d.c", 22e-9), R ("R37", "d.c", "m", 220e3), R ("R44", "m", "0", 22085.0).on (way, driven), R ("R38", "m", "0", 100e3), R ("REV.in", "m", "0", 600e3),
    V ("RV.S", "rvs", 180.0), C ("O.C25", "rvs", "rr", 220e-9), R ("O.R28", "rr", "0", 10e3), R ("R42", "rr", "g5", 49.2e3), R ("R39", "m", "g5", 100e3), R ("R40", "g5", "0", 47e3),
    triode ("V3B", "12AX7", "e.p", "g5", "e.k"), R ("R31", "e.k", "0", 1000.0), R ("R1", "D", "e.p", 100e3), triode ("V3A", "12AX7", "D", "e.p", "f"), R ("R48", "f", "0", 100e3), C ("C27", "f", "fo", 100e-9),

    // Clean: 47k and the volume dial. Crunch and Lead: a tone network each, of the same parts, with their own dials
    R ("O.R16", "fo", "u", 47e3).on (way, clean), pot ("CL.VR5", "0", "to", "u", 200e3, Law::audio15, volume1).on (way, clean), R ("CL.R12", "to", "v", 470e3).on (way, clean), R ("O.R16i", "fo", "0", 247e3).on (way, driven),
    R ("K.R8", "fo", "x", 33e3).on (way, driven).on (shift, first), R ("K.R9", "fo", "x", 101e3).on (way, driven).on (shift, second), C ("K.C7", "fo", "th", 470e-12).on (way, driven).on (shift, first), C ("K.C8", "fo", "th", 235e-12).on (way, driven).on (shift, second), C ("K.C11", "x", "tl", 22e-9).on (way, driven), C ("K.C10", "x", "mw", 22e-9).on (way, driven).on (shift, first), C ("K.C9", "x", "mw", 11e-9).on (way, driven).on (shift, second),
    pot ("K.VR3", "tl", "to", "th", 200e3, Law::linear, treble2).on (way, crunch), rheostat ("K.VR5", "tl", "tm", 1e6, Law::audio15, bass2).on (way, crunch), pot ("K.VR4", "0", "mw", "tm", 22e3, Law::linear, middle2).on (way, crunch), R ("K.R6", "to", "u", 470e3).on (way, driven), pot ("K.VR2", "0", "v", "u", 1e6, Law::audio15, volume2).on (way, crunch),
    pot ("L.VR3", "tl", "to", "th", 200e3, Law::linear, treble3).on (way, lead), rheostat ("L.VR5", "tl", "tm", 1e6, Law::audio15, bass3).on (way, lead), pot ("L.VR4", "0", "mw", "tm", 22e3, Law::linear, middle3).on (way, lead), pot ("L.VR2", "0", "v", "u", 1e6, Law::audio15, volume3).on (way, lead),
    R ("O.R21", "v", "0", 797e3),                                             // 2.2M, 2.2M with 680k, and 2.2M of the loop that nothing is plugged into

    C ("C28", "v", "PI.g1", 22e-9), R ("R53", "PI.g1", "PI.j", 1e6), R ("R54", "PI.g2", "PI.j", 1e6), R ("R49", "PI.k", "PI.j", 470.0), R ("R55", "PI.j", "fb", 10e3), C ("C29", "PI.g2", "fb", 100e-9), R ("R56", "fb", "0", 4700.0),
    triode ("V4B", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("V4A", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("R3", "P", "PI.a", 82e3), R ("R2", "P", "PI.b", 100e3), C ("C5", "PI.a", "PI.b", 47e-12),
    // Presence and Deep hang on the feedback of the channel that is played: two sets of the same parts, but for what Deep leaves in front of its coil
    gain ("TAP", "spk", "tap4", 0.5), R ("J.R19", "tap4", "f2", 47e3), C ("C30", "fb", "f2", 47e-6), R ("R59", "f2", "0", 91e3), C ("O.C30", "f2", "pr", 220e-9), rheostat ("O.VR8", "pr", "0", 5e3, Law::linear, presence2, true).on (way, driven), rheostat ("CR.VR8", "pr", "0", 5e3, Law::linear, presence1, true).on (way, clean),
    R ("O.R32", "f2", "dc", 10e3).on (foot, overOut), R ("CR.R11", "f2", "dc", 4700.0).on (foot, cleanOut), R ("SW2a", "f2", "dc", 1.0).on (foot, in), C ("O.C33", "dc", "dp", 10e-6), R ("O.R38", "dp", "dw", 270.0), R ("O.R39", "dw", "0", 330.0), gain ("IC4B", "dp", "do", 1.0), C ("O.C32", "do", "dw", 10e-6),

    C ("C6", "PI.a", "OUT.c1", 22e-9).charges ("OUT.V1", false), C ("C7", "PI.b", "OUT.c2", 22e-9).charges ("OUT.V2", false), R ("R4.s", "OUT.c1", "OUT.d1", 1.0).on (vpr, first), R ("R5.s", "OUT.c2", "OUT.d2", 1.0).on (vpr, first), R ("R4", "OUT.c1", "OUT.d1", 680e3).on (vpr, second), R ("R5", "OUT.c2", "OUT.d2", 680e3).on (vpr, second),
    V ("OUT.VB", "bias", -45.0).idle(), R ("R67", "OUT.d1", "bias", 220e3), R ("R69", "OUT.d2", "bias", 220e3),
    R ("R7", "OUT.d1", "OUT.g1", 2800.0), R ("R10", "OUT.d2", "OUT.g2", 2800.0), R ("R60", "S", "OUT.s1", 500.0), R ("R74", "S", "OUT.s2", 500.0),
    pentode ("OUT.V1", "EL34", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0), pentode ("OUT.V2", "EL34", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0),
    transformer ("OT", "OUT.p1", "B", "OUT.p2", "spk", 5.154, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 16.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == foot + 1);

// The reverb board and the two ways back. Three amplifiers with 10 ohm each push the tank until 47 ohm in its return see the signal, up to what
// they can give; 680 ohm and 15 nF lie across the coil, which rings with them at 8.5 kHz. Behind the springs 6.8 nF, 1 nF and an amplifier of 18
// times between 219 Hz and 6 kHz, then a network with a dial for each side: 33k in Clean, 10k and 1 nF in Crunch and Lead, so that these get more of it
// and less of its bass, and four times behind them.
class TwoWaysBack final : public Chamber
{
public:
    void prepare (double fs) override
    {
        const reverb::Coil coils[2] { { 0.0331, 4300.0 }, { 0.0409, 4120.0 } }; bank_.prepare (fs, 0.044, 2); bank_.set (coils, 2); bank_.decay (0, 2.7, 1.0, 0.70); bank_.decay (1, 2.9, 1.0, 0.70); bank_.settle();
        const auto pole = [fs] (double hz) { return 1.0 - std::exp (-2.0 * dsp::kPi * hz / fs); };
        foot_ = pole (72.0); pickup_ = pole (102.0); low_ = pole (219.0); high_ = pole (6050.0); cleanWay_ = pole (61.6); drivenWay_ = pole (106.0); glide_ = pole (16.0);
        ring_ = std::tan (dsp::kPi * 8460.0 / fs); step_ = 1.0 / (1.0 + ring_ * (1.85 + ring_)); drive_.prepare(); drive_.set (kMost, true); clear();
    }
    void take (const Chamber& other) noexcept override { *this = static_cast<const TwoWaysBack&> (other); }
    void clear() noexcept override { bank_.clear(); drive_.clear(); b_ = c_ = v_ = d_ = e_ = g_ = h_ = loud_ = 0.0; dial_[0] = want_[0]; dial_[1] = want_[1]; }
    void dials (const float* f) noexcept override { const bool over = f[channel] > 0.5f; want_[0] = over ? 0.0 : 0.1 * f[reverb1]; want_[1] = over ? 0.1 * f[reverb2] : 0.0; }
    bool wanted() const noexcept override { return want_[0] + want_[1] > 0.0; }
    bool still() const noexcept override { return loud_ < 1.0e-6; }
    double process (double volts) noexcept override
    {
        const double x = 0.833 * volts; b_ += foot_ * (x - b_);
        const double given = drive_.process ((x - b_) / 47.0);                  // amperes
        const double high = (given - (1.85 + ring_) * v_ - c_) * step_, band = ring_ * high + v_, coil = ring_ * band + c_; v_ = ring_ * high + band; c_ = ring_ * band + coil;   // what of it goes through the coil and not beside it
        float picked[2]; bank_.process ((float) coil, picked);
        const double s = kPick * (picked[0] - 0.88 * picked[1]); d_ += pickup_ * (s - d_); const double y = std::clamp (0.95 * (s - d_), -3.4, 3.4);
        e_ += high_ * (y - e_); g_ += low_ * (e_ - g_); const double z = rail (y + 17.0 * (e_ - g_));
        for (int i = 0; i < 2; ++i) dial_[i] += glide_ * (want_[i] - dial_[i]);
        const double split = dial_[1] > dial_[0] ? drivenWay_ : cleanWay_; h_ += split * (z - h_);
        const double out = rail (4.03 * (0.4 * dial_[0] + 0.6875 * dial_[1]) * (z - h_)); loud_ = std::max (std::abs (out), 0.9998 * loud_); return out;
    }
private:
    static double rail (double v) noexcept { return 13.5 * std::tanh (v / 13.5); }
    static constexpr double kMost = 0.060, kPick = 0.42;                      // amperes the three amplifiers give; volts for an ampere
    reverb::SpringBank bank_; reverb::CoilDriver drive_;
    double foot_ = 0, pickup_ = 0, low_ = 0, high_ = 0, cleanWay_ = 0, drivenWay_ = 0, glide_ = 0, ring_ = 0, step_ = 0, b_ = 0, c_ = 0, v_ = 0, d_ = 0, e_ = 0, g_ = 0, h_ = 0, loud_ = 0, want_[2] {}, dial_[2] {};
};
std::unique_ptr<Chamber> make() { return std::make_unique<TwoWaysBack>(); }
const Tank kTank { "m", "rvs", reverb2, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, 0.0, {}, 0, 0.0, 0.0, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, make };

const LaneData kLane { { "amp.triple-lead-100", "Triple Lead 100", "Marshall JCM2000 TSL100",
    "Clean with its tone network in front of the gain dial and Mid Boost, Crunch and Lead with a tone network and a Tone Shift each, reverb, presence and Deep once for Clean and once for the other two, and Virtual Power Reduction, solved from the makers' service drawings of all six boards. Power section and supply are those of the DSL100, as the makers have it; the ways to it are its own. The springs are a model of waves on two wires, the boards around them follow the drawing. Not on the drawings, and ours: the high voltage (485 V, measured by owners), the output transformer, the resistance of the supply, the tank and how loud it comes back. Nothing is plugged into the two effects loops, so their mix dials would do nothing and are left out, as are Output Mute and the line output; output for 16 ohm. Power Amp to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B", 42.0 }, "spk", "v", 100.0, false, 4, -10.8, 11.5 },
    shown, derive, { way }, &kTank };
} // namespace
const LaneData& tripleLead() { return kLane; }
} // namespace mr::amp::lane
