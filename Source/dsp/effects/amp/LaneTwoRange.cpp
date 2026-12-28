// Marshall Vintage Modern 2466, 100 W with four KT66: one input that goes to two volumes at once, Body and Detail, two Dynamic Ranges, Mid Boost, a digital reverb, and
// a master volume behind the phase inverter. From the makers' service drawings: preamplifier 2466-60-02 issue 3, power section 2466-61-02 issue 3, effects and reverb
// 2466-62-02 issue 2 (all 2006); what the switches are for from the makers' brochure of the series, page 2, and the figures from its page 3.
//
//   * Both halves of the first tube play the same note. One has 220 nF at its cathode and 1 nF behind it: Detail. The other has 220 uF and 22 nF: Body. Body goes on
//     over 220k and 220k, with 10 nF to ground from the middle of them, so that only the bass is left of it. Mid Boost takes those 10 nF away.
//   * High puts another tube in, both halves side by side on 100k with 1 nF across them, 1 nF and half of what comes out behind it. Low goes round it, but its grids stay
//     where they are, and what they need for themselves takes some of the treble there too.
//   * V3 has no capacitor at its cathode and feeds the tone network over a follower: 33k, 470 pF, 22 nF twice.
//   * From the treble dial 220k lead to the phase inverter; the reverb joins behind them through 470k. Its dial is the way back of an amplifier with 1 nF across it, so the more of
//     it, the darker.
//   * The feedback, from the 8 ohm tap, has 1 nF and 15k beside its 30k: the power section gives less above 5 kHz.
//   * The master volume is two dials of 1M between the phase inverter and the output tubes: the phase inverter can be driven as hard as one likes at any loudness.
// The idle current is that of the drawing (80 mA for two tubes). Ours: the high voltage (505 V, from the windings of 400 V on the drawing), the output transformer, the
// resistance of the supply. Of the reverb the drawing shows a connector and the brochure says plate; the program in it is ours. The effects loop is bypassed.
#include "LaneAmp.h"

#include "../../core/Dsp.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { channel, detail, body, midBoost, treble, middle, bass, presence, reverb, master2, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown };
constexpr unsigned low = 1, high = 2, out = 1, in = 2;

const Knob kKnobs[] = {
    { "channel", "Dynamic Range", Unit::choice, 1.0f, "Low|High" }, { "volumeDetail", "Detail", Unit::none, 5.0f }, { "volumeBody", "Body", Unit::none, 5.0f }, { "midBoost", "Mid Boost", Unit::choice, 0.0f, "Out|In" },
    { "treble", "Treble", Unit::none, 5.0f }, { "middle", "Middle", Unit::none, 6.0f }, { "bass", "Bass", Unit::none, 5.0f }, { "presence", "Presence", Unit::none, 4.0f }, { "reverb", "Reverb", Unit::none, 0.0f }, { "volumeMaster", "Master Volume", Unit::none, 8.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "L|H" },
};
void derive (const float* f, float* inner) { inner[0] = f[channel] > 0.5f ? 1.0f : 0.0f; }

const Part kParts[] = {
    // Two times two 50 uF at the plates, 270 ohm, two more at the screens; then 10k and a filter for every tube. The loop draws its current through 82k
    V ("HT", "B", 505.0), C ("PS.C38", "B", "0", 50e-6), R ("PS.R59", "B", "0", 300e3), R ("PS.R82", "B", "S", 270.0), C ("PS.C42", "S", "0", 25e-6), R ("PS.R61", "S", "0", 300e3), R ("PS.FX", "S", "0", 128e3), R ("PS.R64", "S", "P", 10e3), C ("PS.C44", "P", "0", 33e-6),
    R ("PS.R65", "P", "D", 10e3), C ("PS.C45", "D", "0", 33e-6), R ("PS.R66", "D", "E", 10e3), C ("PS.C46", "E", "0", 33e-6), R ("PS.R87", "E", "F", 10e3), C ("PS.C71", "F", "0", 10e-6),

    R ("R1", "in", "0", 2.2e6), R ("R2", "in", "ga", 68e3), R ("R7", "in", "gb", 68e3),
    triode ("V1A", "12AX7", "a.p", "ga", "a.k"), R ("R3", "F", "a.p", 100e3), R ("R4", "a.k", "0", 1500.0), C ("C1", "a.k", "0", 220e-9), C ("C2", "a.p", "dt", 1e-9), pot ("VR2", "0", "dw", "dt", 1e6, Law::audio15, detail), R ("R10", "dw", "g2", 470e3), C ("C5", "dw", "g2", 330e-12),
    triode ("V1B", "12AX7", "b.p", "gb", "b.k"), R ("R5", "F", "b.p", 100e3), R ("R6", "b.k", "0", 1500.0), C ("C4", "b.k", "0", 220e-6), C ("C3", "b.p", "bt", 22e-9), pot ("VR1", "0", "bw", "bt", 1e6, Law::audio15, body), R ("R8", "bw", "bm", 220e3), C ("C6", "bm", "0", 10e-9).on (midBoost, out), C ("C7", "bm", "0", 330e-12), R ("R9", "bm", "g2", 220e3),

    triode ("V2", "12AX7", "c.p", "g2", "c.k", 2.0), R ("R11", "E", "c.p", 100e3), C ("C8", "E", "c.p", 1e-9), R ("R13", "c.k", "0", 1500.0), C ("C9", "c.k", "0", 1e-6), C ("C11", "c.p", "cq", 1e-9), R ("R14", "cq", "ch", 470e3), R ("R15", "ch", "0", 470e3), C ("C72", "ch", "0", 220e-12),
    R ("RL2.l", "g2", "g3", 100.0).on (way, low), R ("RL2.h", "ch", "g3", 100.0).on (way, high),

    triode ("V3A", "12AX7", "e.p", "g3", "e.k"), R ("R16", "D", "e.p", 100e3), R ("R17", "e.k", "0", 820.0), triode ("V3B", "12AX7", "D", "e.p", "f"), R ("R19", "f", "0", 100e3),
    R ("R20", "f", "x", 33e3), C ("C13", "f", "th", 470e-12), C ("C14", "x", "tl", 22e-9), C ("C15", "x", "mw", 22e-9), pot ("VR3", "tl", "to", "th", 250e3, Law::linear, treble), rheostat ("VR5", "tl", "tm", 1e6, Law::audio15, bass), pot ("VR4", "0", "mw", "tm", 25e3, Law::linear, middle),
    R ("R42", "to", "v", 220e3), R ("R43", "to", "0", 1e6), V ("RV.S", "rvs", 180.0), C ("C32", "rvs", "rr", 100e-9), R ("R48", "rr", "v", 470e3),

    C ("C23", "v", "PI.g1", 22e-9), R ("R38", "PI.g1", "PI.j", 1e6), R ("R41", "PI.g2", "PI.j", 1e6), R ("R39", "PI.k", "PI.j", 470.0), R ("R40", "PI.j", "fb", 10e3), C ("C26", "PI.g2", "fb", 100e-9),
    triode ("V4A", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("V4B", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("R36", "P", "PI.a", 82e3), R ("R37", "P", "PI.b", 100e3), C ("C25", "PI.a", "PI.b", 47e-12),
    gain ("TAP", "spk", "tap8", 0.70711), R ("R58", "tap8", "fb", 30e3), C ("C80", "tap8", "nf", 1e-9), R ("R91", "nf", "fb", 15e3), pot ("VR6", "0", "pw", "fb", 5e3, Law::linear, presence), C ("C24", "pw", "0", 100e-9),

    C ("C34", "PI.a", "M.a", 100e-9), pot ("VR7a", "0", "M.x", "M.a", 1e6, Law::audio15, master2), C ("C36", "M.x", "OUT.d1", 100e-9).charges ("OUT.V1", false), C ("C35", "PI.b", "M.b", 100e-9), pot ("VR7b", "0", "M.y", "M.b", 1e6, Law::audio15, master2), C ("C37", "M.y", "OUT.d2", 100e-9).charges ("OUT.V2", false),
    V ("OUT.VB", "bias", -57.0).idle(), R ("R79", "OUT.d1", "bias", 220e3), R ("R80", "OUT.d2", "bias", 220e3), R ("R81", "OUT.d1", "OUT.g1", 750.0), R ("R53", "OUT.d2", "OUT.g2", 750.0), R ("R54", "S", "OUT.s1", 500.0), R ("R56", "S", "OUT.s2", 500.0),
    pentode ("OUT.V1", "KT66", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0), pentode ("OUT.V2", "KT66", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0),
    transformer ("OT", "OUT.p1", "B", "OUT.p2", "spk", 5.59, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 16.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == way + 1);

// The reverb between R43 and R48: a twenty-first of the signal, a plate in numbers, and an amplifier with the dial and 1 nF in its way back, 0 to 21 times, between rails of 6 V.
// The plate is one long ring: three smearing all-passes in front, then five stretches one behind the other, each a smear, a way and a loss that takes more of the treble,
// fed at two places and heard at six, so that it is dense at once and has no beat.
class RingPlate final : public Chamber
{
public:
    void prepare (double fs) override
    {
        fs_ = fs; const auto size = [fs] (double ms) { return (int) std::lround (0.001 * ms * fs); };
        const double front[3] { 3.11, 4.73, 7.37 }, smear[5] { 9.71, 13.27, 11.03, 15.61, 12.41 }, way[5] { 31.7, 42.1, 37.3, 47.9, 28.3 }; double all = 0.0; for (int i = 0; i < 5; ++i) all += 0.001 * (smear[i] + way[i]);
        for (int i = 0; i < 3; ++i) front_[(size_t) i].set (size (front[i])); for (int i = 0; i < 5; ++i) { smear_[(size_t) i].set (size (smear[i])); way_[(size_t) i].set (size (way[i])); keep_[(size_t) i] = std::pow (10.0, -3.0 * 0.001 * (smear[i] + way[i]) / 1.7); }
        ahead_.set (size (11.0)); const auto pole = [fs] (double hz) { return 1.0 - std::exp (-2.0 * dsp::kPi * hz / fs); };
        in_ = pole (7200.0); loss_ = pole (5200.0); lowest_ = pole (70.0); glide_ = pole (16.0); clear();
    }
    void take (const Chamber& other) noexcept override { *this = static_cast<const RingPlate&> (other); }
    void clear() noexcept override { for (auto& l : front_) l.clear(); for (auto& l : smear_) l.clear(); for (auto& l : way_) l.clear(); ahead_.clear(); dull_.fill (0.0); a_ = b_ = back_ = held_ = loud_ = 0.0; dial_ = want_; }
    void dials (const float* f) noexcept override { want_ = 0.1 * f[reverb]; }
    bool wanted() const noexcept override { return want_ > 0.0; }
    bool still() const noexcept override { return loud_ < 1.0e-7; }
    double process (double volts) noexcept override
    {
        a_ += in_ * (std::clamp (-0.047 * volts, -2.5, 2.5) - a_); b_ += lowest_ * (a_ - b_); double x = ahead_.through (a_ - b_); for (auto& l : front_) x = l.smear (x, 0.68);
        double heard = 0.0, y = back_;
        for (size_t i = 0; i < 5; ++i)
        {
            if (i == 0 || i == 3) y += (i == 0 ? 0.5 : -0.5) * x;
            y = smear_[i].smear (y, 0.58); heard += (i & 1 ? -0.42 : 0.42) * way_[i].past (0.37); y = way_[i].through (y);
            dull_[i] += loss_ * (y - dull_[i]); y = keep_[i] * (0.72 * dull_[i] + 0.28 * y);
        }
        back_ = y; heard += 0.42 * y; dial_ += glide_ * (want_ - dial_);
        const double ohms = 100.0e3 * dial_ + 10.0; held_ += (1.0 - std::exp (-1.0 / (ohms * 1.0e-9 * fs_))) * (-ohms / 4700.0 * heard - held_); const double out2 = 6.0 * std::tanh (held_ / 6.0);
        loud_ = std::max ({ std::abs (heard), std::abs (out2), 0.9998 * loud_ }); return out2;
    }
private:
    struct Line
    {
        std::vector<float> of; size_t at = 0;
        void set (int n) { of.assign ((size_t) std::max (1, n), 0.0f); at = 0; }
        void clear() noexcept { std::fill (of.begin(), of.end(), 0.0f); at = 0; }
        double through (double x) noexcept { const double y = of[at]; of[at] = (float) x; if (++at == of.size()) at = 0; return y; }
        double smear (double x, double g) noexcept { const double d = of[at], w = x - g * d; of[at] = (float) w; if (++at == of.size()) at = 0; return d + g * w; }
        double past (double part) const noexcept { size_t i = at + (size_t) (part * (double) of.size()); if (i >= of.size()) i -= of.size(); return of[i]; }
    };
    std::array<Line, 3> front_; std::array<Line, 5> smear_, way_; Line ahead_; std::array<double, 5> keep_ {}, dull_ {};
    double fs_ = 48000.0, in_ = 0, loss_ = 0, lowest_ = 0, glide_ = 0, a_ = 0, b_ = 0, back_ = 0, held_ = 0, want_ = 0, dial_ = 0, loud_ = 0;
};
std::unique_ptr<Chamber> make() { return std::make_unique<RingPlate>(); }
const Tank kTank { "to", "rvs", reverb, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, 0.0, {}, 0, 0.0, 0.0, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, make };

const LaneData kLane { { "amp.two-range-100", "Two Range 100", "Marshall Vintage Modern 2466",
    "One channel with its two volumes, Body for the bass and Detail for the treble, both Dynamic Ranges, Mid Boost, the reverb and the master volume behind the phase inverter, solved from the makers' service drawings of all three boards, with four KT66 at the idle current printed there. In Low the added tube is out of the way, but its grids still hang on the signal. Not on the drawings, and ours: the high voltage (505 V, from the windings printed there), the output transformer, the resistance of the supply. The reverb of the original is a digital module: how it is driven and where it joins follow the drawing, the plate inside it is ours. The effects loop is bypassed; output for 16 ohm. Power Amp to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B", 45.0 }, "spk", "v", 100.0, false, 4, -14.3, -13.5 },
    shown, derive, { way }, &kTank };
} // namespace
const LaneData& twoRange() { return kLane; }
} // namespace mr::amp::lane
