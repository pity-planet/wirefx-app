// Fender Hot Rod Deluxe, the first one of 1996, whole: Normal, Drive and More Drive, the reverb, the power section of two 6L6GC. From the makers'
// drawing 050397 revision B (24 May 1996) in their service manual of September 1996 (all 8 pages: 40 W and 200 mV at Power Amp In on page 3, the reverb unit on page 6),
// with the levels and voltages printed at its test points.
//
//   * One row of stages, and relays decide how far the signal goes. Behind the first tube stand two dials: Volume with 22 nF and 220k, Drive with
//     1.5 nF and 180k, which lets the bass go before anything clips. Then the second stage, the tone network at its plate, the third.
//   * Normal leaves there, through 130k. Drive goes on through a fourth stage with Master behind it, and in front of the third stage 250 pF go to
//     ground. More Drive is two field effect transistors that ground the cathode capacitors of the third and the fourth stage: 1 uF and 22 uF.
//   * Bright works in Normal only: 68 nF at the cathode of the second stage.
//   * Two zener diodes of 15 V hold what comes out of the preamplifier.
//   * The reverb is made by operational amplifiers. The first one makes the current through the tank follow the signal over 47 ohm; the coil is large
//     (the levels printed make it 700 ohm at 1 kHz), so it is the voltage that ends first, and the treble of a hard stroke gives way before its bass does.
//     It comes back past the phase inverter's 220k over 470k, with 6.8 nF across the dial, which keeps the springs bright when it stands low.
// Ours: the core of the output transformer, the resistance of the supply, the exact lengths of the springs in the
// tank (4EB3C1B: long, two pairs, long decay), the resistance of the lit transistors. The ratio of the output transformer follows from the levels at test points 27 and 29.
#include "LaneAmp.h"

#include "../reverb/Springs.h"

#include <algorithm>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { channel, bright, volume, drive, treble, bass, middle, master_, reverb, presence, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, shine };
constexpr unsigned normal = 1, driven = 2, more = 4, dirty = driven | more;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 0.0f, "Normal|Drive|More Drive" }, { "bright", "Bright", Unit::choice, 0.0f, "Normal|Bright" },
    { "volume", "Volume", Unit::none, 5.0f }, { "drive", "Drive", Unit::none, 6.0f }, { "treble", "Treble", Unit::none, 7.0f }, { "bass", "Bass", Unit::none, 6.0f }, { "middle", "Middle", Unit::none, 7.0f }, { "master", "Master", Unit::none, 2.8f },
    { "reverb", "Reverb", Unit::none, 1.0f }, { "presence", "Presence", Unit::none, 5.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 0.0f, "N|D|M" }, { "_shine", "", Unit::choice, 0.0f, "0|1" },
};
constexpr float kTo = 12.0f, kFrom = 1.0f;                                    // the dials of this series go from 1 to 12
const float kRanges[shown][2] { {}, {}, { kFrom, kTo }, { kFrom, kTo }, { kFrom, kTo }, { kFrom, kTo }, { kFrom, kTo }, { kFrom, kTo }, { kFrom, kTo }, { kFrom, kTo }, {}, {}, {}, {}, {}, {}, {}, {} };
void derive (const float* f, float* inner) { inner[0] = f[channel]; inner[1] = f[channel] < 0.5f ? f[bright] : 0.0f; }

const Part kParts[] = {
    V ("HT", "B", 431.0), C ("PS.C31", "B", "0", 47e-6), L ("PS.L1", "B", "Z", 4.0, 80.0), C ("PS.C33", "Z", "0", 22e-6), R ("PS.R74", "Z", "Y", 4700.0), C ("PS.C35", "Y", "0", 22e-6), R ("PS.R75", "Y", "X", 10e3), C ("PS.C36", "X", "0", 22e-6),
    R ("PS.V2B", "X", "0", 295e3).on (way, normal),                           // the fourth stage draws its current when it is not played, too
    R ("R3", "in", "0", 1e6), R ("R1.R2", "in", "g1", 34e3),

    triode ("V1A", "12AX7", "a.p", "g1", "a.k"), R ("R4", "X", "a.p", 100e3), R ("R5", "a.k", "0", 1500.0), C ("C1", "a.k", "0", 47e-6),
    C ("C18", "a.p", "v1", 22e-9).on (way, normal), R ("R9", "v1", "vt", 220e3).on (way, normal), pot ("R6", "0", "w", "vt", 250e3, Law::audio15, volume).on (way, normal), C ("C23i", "a.p", "vi", 1.5e-9).on (way, normal), R ("R52i", "vi", "0", 430e3).on (way, normal),
    C ("C23", "a.p", "v1", 1.5e-9).on (way, dirty), R ("R52", "v1", "vt", 180e3).on (way, dirty), pot ("R7", "0", "w", "vt", 250e3, Law::audio15, drive).on (way, dirty), R ("R9i", "a.p", "0", 470e3).on (way, dirty),
    R ("R44", "w", "0", 180e3), R ("R41", "w", "g2", 10e3),

    triode ("V1B", "12AX7", "b.p", "g2", "b.k"), R ("R11", "X", "b.p", 100e3), R ("R10", "b.k", "0", 1500.0), C ("C4", "b.k", "b.c", 68e-9), R ("R43", "b.c", "0", 91e3), R ("S1A", "b.c", "0", 1.0).on (shine, 2),
    C ("C7", "b.p", "t.h", 250e-12), R ("R12", "b.p", "t.x", 130e3), C ("C5", "t.x", "t.l", 100e-9), C ("C6", "t.x", "t.w", 22e-9), R ("R105", "t.l", "0", 220e3),
    pot ("R13", "t.l", "t.o", "t.h", 250e3, Law::audio30, treble), rheostat ("R14", "t.l", "t.m", 250e3, Law::audio15, bass), pot ("R15", "0", "t.w", "t.m", 25e3, Law::linear, middle),
    R ("R8", "t.o", "g3", 100e3), C ("C3", "g3", "c3", 250e-12), R ("R27", "c3", "0", 1e6), R ("K1B", "c3", "0", 1.0).on (way, dirty),

    triode ("V2A", "12AX7", "c.p", "g3", "c.k"), R ("R16", "X", "c.p", 100e3), R ("R17", "c.k", "0", 1500.0), C ("C8", "c.k", "c.c", 1e-6), R ("R23", "c.c", "0", 100e3), R ("Q1", "c.c", "0", 30.0).on (way, more),
    C ("C2", "c.p", "n", 47e-9), R ("R42", "n", "0", 1e6), R ("R18", "n", "p", 130e3).on (way, normal),

    R ("R20", "n", "g4", 100e3).on (way, dirty), R ("R19", "g4", "0", 220e3).on (way, dirty),
    triode ("V2B", "12AX7", "d.p", "g4", "d.k").on (way, dirty), R ("R22", "X", "d.p", 100e3).on (way, dirty), R ("R21", "d.k", "0", 1500.0).on (way, dirty), C ("C9", "d.k", "d.c", 22e-6).on (way, dirty), R ("R24", "d.c", "0", 100e3).on (way, dirty), R ("Q2", "d.c", "0", 30.0).on (way, more),
    R ("R25", "d.p", "d1", 100e3).on (way, dirty), C ("C10", "d1", "m.t", 47e-9).on (way, dirty), C ("C11", "m.t", "0", 390e-12).on (way, dirty), pot ("R26", "0", "m.w", "m.t", 100e3, Law::linear, master_).on (way, dirty), R ("R45", "m.w", "p", 47e3).on (way, dirty),

    clamp ("CR1.CR2", "p", "0", 15.0), R ("R28.R29", "p", "0", 49.7e3), R ("R40", "p", "m", 220e3), C ("C28", "m", "0", 47e-12),
    // the reverb's second amplifier, its 0.47 uF and the dial
    V ("RV.S", "rvs", 180.0), C ("C17", "rvs", "rt", 470e-9), pot ("R39", "0", "rw", "rt", 25e3, Law::linear, reverb), R ("R103", "rt", "rb", 1500.0), C ("C52", "rb", "rw", 6.8e-9), R ("R38", "rw", "m", 470e3),

    C ("C24", "m", "PI.g1", 22e-9), R ("R53", "PI.g1", "PI.j", 1e6), R ("R54", "PI.g2", "PI.j", 1e6), R ("R55", "PI.k", "PI.j", 470.0), R ("R56", "PI.j", "fb", 6800.0), C ("C25", "PI.g2", "fb", 100e-9),
    triode ("V3A", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("V3B", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("R57", "Y", "PI.a", 82e3), R ("R58", "Y", "PI.b", 100e3), C ("C30", "PI.a", "PI.b", 47e-12),
    R ("R68", "fb", "0", 4700.0), C ("C29", "fb", "pr", 100e-9), rheostat ("R67", "pr", "0", 25e3, Law::audio30, presence, true), R ("R69", "spk", "fb", 47e3),
    C ("C26", "PI.a", "OUT.d1", 100e-9).charges ("OUT.V1", false), C ("C27", "PI.b", "OUT.d2", 100e-9).charges ("OUT.V2", false), V ("OUT.VB", "bias", -50.0, -47.5).idle(), R ("R59", "OUT.d1", "bias", 220e3), R ("R60", "OUT.d2", "bias", 220e3),
    R ("R64", "OUT.d1", "OUT.g1", 1500.0), R ("R65", "OUT.d2", "OUT.g2", 1500.0), R ("R61", "Z", "OUT.s1", 470.0), R ("R62", "Z", "OUT.s2", 470.0),
    pentode ("OUT.V1", "6L6GC", "OUT.p1", "OUT.g1", "0", "OUT.s1"), pentode ("OUT.V2", "6L6GC", "OUT.p2", "OUT.g2", "0", "OUT.s2"),
    transformer ("T1", "OUT.p1", "B", "OUT.p2", "spk", 12.2, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 8.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == shine + 1);

// In front 470 pF and 1M; the amplifier that drives puts the signal across 47 ohm (with 22 uF behind them) and gives the coil whatever voltage that takes, as long
// as it has any. 4.7k beside the coil. Behind the springs 1 + 220k / 2.7k times from 125 Hz up, 47 pF across the 220k.
class SlewedSprings final : public Chamber
{
public:
    void prepare (double fs) override
    {
        const reverb::Coil coils[2] { { 0.0329, 4180.0 }, { 0.0412, 4460.0 } }; bank_.prepare (fs, 0.045, 2); bank_.set (coils, 2); bank_.decay (0, 3.2, 0.95, 0.74); bank_.decay (1, 3.5, 0.95, 0.74); bank_.settle();
        const auto pole = [fs] (double hz) { return 1.0 - std::exp (-2.0 * dsp::kPi * hz / fs); };
        front_ = pole (338.6); foot_ = pole (153.9); low_ = pole (125.4); high_ = pole (15390.0); pickup_ = pole (70.0); step_ = 1.0 / (fs * kHenry); clear();
    }
    void take (const Chamber& other) noexcept override { *this = static_cast<const SlewedSprings&> (other); }
    void clear() noexcept override { bank_.clear(); a_ = b_ = amps_ = c_ = d_ = e_ = loud_ = 0.0; }
    void dials (const float* f) noexcept override { open_ = f[reverb] > kFrom; }
    bool wanted() const noexcept override { return open_; }
    bool still() const noexcept override { return loud_ < 1.0e-6; }
    double process (double volts) noexcept override
    {
        a_ += front_ * (volts - a_); const double x = volts - a_; b_ += foot_ * (x - b_);
        const double asked = (x - b_) / 47.0, had = amps_;
        // the coil: what of the asked current goes through it and not through the 4.7k, and no faster than 14 V let it
        const double across = std::clamp ((asked - had) * 4700.0 / (1.0 + 4700.0 * step_) , -kRail - kOhm * had, kRail - kOhm * had);
        amps_ += step_ * across;
        float p[2]; bank_.process ((float) amps_, p); const double s = kPick * (p[0] - 0.88 * p[1]); c_ += pickup_ * (s - c_); const double y = s - c_;
        d_ += low_ * (y - d_); e_ += high_ * (y + 81.48 * (y - d_) - e_);
        const double out = std::abs (e_) < 10.0 ? e_ : std::copysign (10.0 + 4.0 * std::tanh ((std::abs (e_) - 10.0) / 4.0), e_); loud_ = std::max (std::abs (out), 0.9998 * loud_); return out;
    }
private:
    static constexpr double kHenry = 0.111, kOhm = 60.0, kRail = 14.0, kPick = 0.79;       // 700 ohm at 1 kHz; volts at the end of the tank for an ampere, set by the 43 mV printed there
    reverb::SpringBank bank_; bool open_ = false;
    double front_ = 0, foot_ = 0, low_ = 0, high_ = 0, pickup_ = 0, step_ = 0, a_ = 0, b_ = 0, amps_ = 0, c_ = 0, d_ = 0, e_ = 0, loud_ = 0;
};
std::unique_ptr<Chamber> make() { return std::make_unique<SlewedSprings>(); }
const Tank kTank { "p", "rvs", reverb, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, 0.0, {}, 0, 0.0, 0.0, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, make };

constexpr LaneData whole()
{
    LaneData d { { "amp.road-combo-40", "Road Combo 40", "Fender Hot Rod Deluxe",
        "Normal, Drive and More Drive with Bright, the shared tone network, Master, the reverb and the power section with Presence, solved from the makers' drawing of 1996. Relays and transistors are the ones drawn there: which stages are played, which cathodes are grounded and which dial counts follows from them. The levels printed at the test points of the drawing are what the model is held against, and the ratio of the output transformer and the size of the reverb's coil follow from them. The springs are a model of waves on two wires, for the long tank of the parts list; the amplifier that drives them runs out of voltage as the drawn one does. Not on the drawing, and ours: the core of the output transformer, the resistance of the supply, the lengths of the springs. Nothing is plugged into Preamp Out and Power Amp In. The dials go from 1 to 12 as on the panel; Power Amp to Load are added.",
        Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B", 80.0 }, "spk", "p", 40.0, false, 4, -15.0, -3.5 },
        shown, derive, { way }, &kTank };
    d.ranges = kRanges; return d;
}
const LaneData kLane = whole();
} // namespace
const LaneData& hotRod() { return kLane; }
} // namespace mr::amp::lane
