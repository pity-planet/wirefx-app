// Marshall JVM410H, whole: Clean, Crunch, OD1 and OD2 with green, orange and red, two Masters, Resonance, Presence and the digital reverb with a
// level for each channel. From the makers' service drawings: JVM410-60-02 issue 2 (preamplifier; power section), JVM410-61-02 issue 1 (front
// panel 1 and 2). What each colour does is in the owner's manual, sections 7, 10, 11 and 13.
//
//   * One row of tubes, and relays that say which of them are played. V6B is the first stage always, V7A with the follower V8B the last one in
//     front of the tone networks. Between them stand V6A and, with 10k in its cathode, V7B; the plate load of V7B is split, and a relay puts
//     1 uF from its middle to ground, which leaves 22k of 104k and takes 13 dB of gain away.
//   * Clean has its tone network in front of its gain dial, the other three behind V8B, with 56k in Clean, 33k in Crunch and OD1, 47k in OD2.
//     The volume of Clean is out of the circuit in green.
//   * Behind the tone networks: V8A drives the loop, V9B takes the signal back with feedback from plate to grid, the digital reverb joins behind
//     it through 120k against 100k, V9A drives the power section.
//   * Resonance is a coil made of a transistor (150 ohm, 10 nF, 500k: 0.75 H) with 10 uF, around 58 Hz.
// Which relay goes with which colour is in the program of the amplifier and not on the drawings, but the handbook of the sister JVM2 prints it
// (pages 52 and 53): Clean green no stage between; Crunch orange V7B with its gain off, red with it on; OD green the same as that, orange V6A
// and V7B with its gain off, red with it on. Crunch green has none (manual of the JVM4, section 10). Clean orange has one more stage than green
// and red one more than orange (there too); that they stand at the lower and the higher gain is our guess. The designer has named 114 dB for the
// most gain in OD red (thegearforum.com); the parts of the drawing give 114.4 dB here.
// Nothing is published about the program of the reverb: ours is a room of eight loops. Ours too: the high voltage (about 480 V is what an owner
// names), the output transformer, the resistance of the supply. The loop is off and the power amp insert empty.
#include "LaneAmp.h"

#include "../../core/Dsp.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum
{
    channel, mode1, gain1, treble1, middle1, bass1, volume1, reverb1, mode2, gain2, treble2, middle2, bass2, volume2, reverb2,
    mode3, gain3, treble3, middle3, bass3, volume3, reverb3, mode4, gain4, treble4, middle4, bass4, volume4, reverb4,
    select, masterOne, masterTwo, resonance, presence, reverbSwitch, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, path, open
};
constexpr unsigned clean = 1, crunch = 2, od1 = 4, od2 = 8, first = 1, second = 2;
constexpr unsigned direct = 1, oneLow = 2, oneHigh = 4, twoLow = 8, twoHigh = 16, cold = oneLow | oneHigh | twoLow | twoHigh, one = oneLow | oneHigh, two = twoLow | twoHigh, lower = oneLow | twoLow, none = direct | oneLow | oneHigh;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Clean|Crunch|OD1|OD2" },
    { "mode1", "Clean Mode", Unit::choice, 0.0f, "Green|Orange|Red" }, { "gain1", "Clean Gain", Unit::none, 5.5f }, { "treble1", "Clean Treble", Unit::none, 5.5f }, { "middle1", "Clean Middle", Unit::none, 5.0f }, { "bass1", "Clean Bass", Unit::none, 5.0f }, { "volume1", "Clean Volume", Unit::none, 7.0f }, { "reverb1", "Clean Reverb", Unit::none, 0.0f },
    { "mode2", "Crunch Mode", Unit::choice, 1.0f, "Green|Orange|Red" }, { "gain2", "Crunch Gain", Unit::none, 5.0f }, { "treble2", "Crunch Treble", Unit::none, 5.5f }, { "middle2", "Crunch Middle", Unit::none, 5.0f }, { "bass2", "Crunch Bass", Unit::none, 5.0f }, { "volume2", "Crunch Volume", Unit::none, 6.0f }, { "reverb2", "Crunch Reverb", Unit::none, 0.0f },
    { "mode3", "OD1 Mode", Unit::choice, 0.0f, "Green|Orange|Red" }, { "gain3", "OD1 Gain", Unit::none, 5.0f }, { "treble3", "OD1 Treble", Unit::none, 5.0f }, { "middle3", "OD1 Middle", Unit::none, 5.0f }, { "bass3", "OD1 Bass", Unit::none, 5.0f }, { "volume3", "OD1 Volume", Unit::none, 4.0f }, { "reverb3", "OD1 Reverb", Unit::none, 0.0f },
    { "mode4", "OD2 Mode", Unit::choice, 1.0f, "Green|Orange|Red" }, { "gain4", "OD2 Gain", Unit::none, 5.0f }, { "treble4", "OD2 Treble", Unit::none, 5.0f }, { "middle4", "OD2 Middle", Unit::none, 5.0f }, { "bass4", "OD2 Bass", Unit::none, 5.0f }, { "volume4", "OD2 Volume", Unit::none, 3.0f }, { "reverb4", "OD2 Reverb", Unit::none, 0.0f },
    { "select", "Master", Unit::choice, 0.0f, "1|2" }, { "masterOne", "Master 1", Unit::none, 4.0f }, { "masterTwo", "Master 2", Unit::none, 5.0f }, { "resonance", "Resonance", Unit::none, 4.0f }, { "presence", "Presence", Unit::none, 4.0f }, { "reverbSwitch", "Reverb", Unit::choice, 1.0f, "Off|On" },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "C|K|1|2" }, { "_path", "", Unit::choice, 1.0f, "0|1l|1h|2l|2h" }, { "_open", "", Unit::choice, 0.0f, "out|in" },
};
void derive (const float* f, float* inner)
{
    static constexpr int paths[4][3] { { 0, 1, 4 }, { 0, 1, 2 }, { 2, 3, 4 }, { 2, 3, 4 } }, modes[4] { mode1, mode2, mode3, mode4 };
    const int c = std::clamp ((int) std::lround (f[channel]), 0, 3), m = std::clamp ((int) std::lround (f[modes[c]]), 0, 2);
    inner[0] = (float) c; inner[1] = (float) paths[c][m]; inner[2] = c == 0 && m > 0 ? 1.0f : 0.0f;
}

const Part kParts[] = {
    // Two 220 uF one above the other at the plates and behind 470 ohm at the screens
    V ("HT", "B", 480.0), C ("PS.C82", "B", "0", 110e-6), R ("PS.R115", "B", "0", 440e3), R ("PS.R106", "B", "S", 470.0), C ("PS.C81", "S", "0", 110e-6), R ("PS.R113", "S", "0", 245e3), R ("PS.R52", "S", "P", 22e3), C ("PS.C2", "P", "0", 47e-6), R ("PS.TR1", "P", "0", 350e3),
    R ("PS.R82", "S", "W", 15e3), C ("PS.C49", "W", "0", 22e-6), R ("PS.R69", "W", "X", 10e3), C ("PS.C47", "X", "0", 22e-6), R ("PS.R68", "X", "Y", 10e3), C ("PS.C46", "Y", "0", 10e-6), R ("PS.R67", "Y", "Z", 10e3), C ("PS.C42", "Z", "0", 10e-6),
    R ("PS.V6A", "Z", "0", 330e3).on (path, none), R ("PS.V7B", "Y", "0", 1.1e6).on (path, direct),                 // tubes that are not played still draw their current
    R ("R141", "in", "0", 1e6), R ("R142", "in", "i0", 1e3), C ("C99", "i0", "i1", 47e-9), C ("C98", "i1", "0", 100e-12), R ("R91", "i1", "0", 1e6), R ("R92", "i1", "g1", 1e3),

    triode ("V6B", "12AX7", "a.p", "g1", "a.k"), R ("R71", "Z", "a.p", 150e3), C ("C41", "a.p", "a.k", 220e-12), R ("R70", "a.k", "0", 1500.0), C ("C52", "a.k", "0", 1e-6), C ("C76", "a.p", "s", 100e-9), R ("R127", "s", "0", 2.2e6),

    // The four gain networks; only one of them is in the circuit, at both ends
    R ("R207", "s", "n1", 56e3).on (way, clean), C ("C209", "s", "nh", 220e-12).on (way, clean), C ("C207", "n1", "nl", 100e-9).on (way, clean), C ("C208", "n1", "nm", 47e-9).on (way, clean),
    pot ("VR209", "nl", "n2", "nh", 200e3, Law::linear, treble1).on (way, clean), rheostat ("VR207", "nl", "nm", 200e3, Law::audio15, bass1).on (way, clean), rheostat ("VR208", "nm", "0", 20e3, Law::linear, middle1).on (way, clean),
    pot ("VR210", "0", "w", "n2", 1e6, Law::audio15, gain1).on (way, clean), C ("C219", "n2", "w", 220e-12).on (way, clean),
    C ("C229", "s", "n1", 10e-9).on (way, crunch), R ("R240", "n1", "n2", 470e3).on (way, crunch), C ("C230", "n1", "n2", 470e-12).on (way, crunch), pot ("VR220", "0", "w", "n2", 1e6, Law::audio15, gain2).on (way, crunch), C ("C231", "n2", "w", 1e-9).on (way, crunch),
    C ("C204", "s", "n1", 3.3e-9).on (way, od1), R ("R203", "n1", "n2", 470e3).on (way, od1), pot ("VR205", "0", "w", "n2", 1e6, Law::audio15, gain3).on (way, od1), C ("C205", "n1", "w", 1e-9).on (way, od1),
    C ("C224", "s", "n1", 1e-9).on (way, od2), R ("R234", "n1", "n2", 470e3).on (way, od2), pot ("VR215", "0", "w", "n2", 1e6, Law::audio15, gain4).on (way, od2), C ("C225", "n1", "w", 1.5e-9).on (way, od2),
    R ("R117", "w", "0", 4.7e6),

    R ("R93", "w", "g2", 220e3).on (path, two), triode ("V6A", "12AX7", "b.p", "g2", "b.k").on (path, two), R ("R116", "b.k", "0", 2700.0).on (path, two), C ("C83", "b.k", "0", 680e-9).on (path, two), R ("R72", "Z", "b.p", 220e3).on (path, two), C ("C43", "b.p", "b.c", 22e-9).on (path, two), R ("R94", "b.c", "g3", 220e3).on (path, two),
    R ("RL3", "w", "g3", 1.0).on (path, one), R ("R95", "g3", "0", 470e3).on (path, cold),
    triode ("V7B", "12AX7", "c.p", "g3", "c.k").on (path, cold), R ("R96", "c.k", "0", 10e3).on (path, cold), R ("R74", "c.p", "c.j", 22e3).on (path, cold), R ("R73", "Y", "c.j", 82e3).on (path, cold), C ("C44", "Y", "c.p", 1e-9).on (path, cold), C ("C45", "c.j", "0", 1e-6).on (path, lower), C ("C77", "c.p", "c.c", 22e-9).on (path, cold), R ("R129", "c.c", "g4", 100e3).on (path, cold),
    R ("b.tie", "b.p", "c.p", 1e12), R ("c.tie", "c.p", "d.p", 1e12), R ("k.tie", "k5", "k7", 1e12),      // these carry nothing: they tell the solver which stages to take together
    R ("RL4", "w", "g4", 1.0).on (path, direct), R ("R98", "g4", "0", 470e3),
    triode ("V7A", "12AX7", "d.p", "g4", "d.k"), R ("R97", "d.k", "0", 820.0), R ("R75", "Y", "d.p", 220e3), triode ("V8B", "12AX7", "X", "d.p", "f"), R ("R118", "f", "0", 47e3), C ("C78", "f", "A", 330e-9), R ("R131", "A", "0", 430e3),

    // Behind the follower. A network that is not played hangs on it too, which it does not feel; its volume is at ground, 330k each
    R ("R224", "A", "x", 10e3).on (way, clean), R ("R225", "x", "z", 47e3).on (way, clean).on (open, first), C ("C216", "x", "th", 4.7e-9).on (way, clean).on (open, second), R ("R223", "th", "to", 220e3).on (way, clean).on (open, second), pot ("VR206", "0", "z", "to", 1e6, Law::linear, volume1).on (way, clean).on (open, second),
    C ("C217", "A", "th", 470e-12).on (way, crunch | od1 | od2), R ("R239", "A", "x", 33e3).on (way, crunch | od1), R ("R220", "A", "x", 47e3).on (way, od2), C ("C228", "x", "tl", 22e-9).on (way, crunch | od1 | od2), C ("C227", "x", "tw", 22e-9).on (way, crunch | od1 | od2),
    pot ("VR219", "tl", "to", "th", 200e3, Law::linear, treble2).on (way, crunch), rheostat ("VR217", "tl", "tm", 1e6, Law::audio15, bass2).on (way, crunch), pot ("VR218", "0", "tw", "tm", 20e3, Law::linear, middle2).on (way, crunch), pot ("VR216", "0", "z", "tv", 1e6, Law::linear, volume2).on (way, crunch),
    pot ("VR204", "tl", "to", "th", 200e3, Law::linear, treble3).on (way, od1), rheostat ("VR202", "tl", "tm", 1e6, Law::audio15, bass3).on (way, od1), pot ("VR203", "0", "tw", "tm", 20e3, Law::linear, middle3).on (way, od1), pot ("VR201", "0", "z", "tv", 1e6, Law::linear, volume3).on (way, od1),
    pot ("VR214", "tl", "to", "th", 200e3, Law::linear, treble4).on (way, od2), rheostat ("VR212", "tl", "tm", 1e6, Law::audio15, bass4).on (way, od2), pot ("VR213", "0", "tw", "tm", 20e3, Law::linear, middle4).on (way, od2), pot ("VR211", "0", "z", "tv", 1e6, Law::linear, volume4).on (way, od2),
    R ("R238", "to", "tv", 39e3).on (way, crunch | od1 | od2), R ("R222", "z", "y", 330e3), R ("R217", "y", "0", 110e3),

    C ("C84", "y", "g5", 22e-9), R ("R77", "g5", "k5j", 1e6), triode ("V8A", "12AX7", "X", "g5", "k5"), R ("R78", "k5", "k5j", 1500.0), R ("R79", "k5j", "0", 100e3), C ("C60", "k5", "l0", 330e-9), R ("R1", "l0", "0", 19.7e3), R ("R5", "l0", "l1", 22e3), R ("VR1", "l1", "0", 200e3),
    R ("R99", "l1", "l2", 1e6), R ("R100", "l2", "l3", 4.7e6), C ("C67", "l2", "g6", 22e-9), R ("R132", "g6", "0", 1e6), triode ("V9B", "12AX7", "e.p", "g6", "e.k"), R ("R80", "W", "e.p", 150e3), R ("R133", "e.k", "0", 2200.0), C ("C85", "e.k", "0", 22e-6), C ("C48", "e.p", "l3", 47e-9),
    R ("REV.in", "l3", "0", 552e3), R ("R101", "l3", "l4", 100e3), V ("RV.S", "rvs", 180.0), C ("RV.C", "rvs", "rv", 1e-6), R ("R102", "rv", "l4", 120e3), C ("C86", "l4", "g7", 22e-9),
    R ("R135", "g7", "k7j", 1e6), triode ("V9A", "12AX7", "W", "g7", "k7"), R ("R137", "k7", "k7j", 1500.0), R ("R134", "k7j", "0", 100e3), C ("C61", "k7", "o", 330e-9), R ("R119", "o", "0", 137e3),
    pot ("VR302", "0", "v", "o", 200e3, Law::linear, masterOne).on (select, first), pot ("VR301", "0", "v", "o", 200e3, Law::linear, masterTwo).on (select, second), R ("R55", "v", "0", 4.7e6), R ("R56", "v", "v1", 10e3),

    C ("C17", "v1", "PI.g1", 22e-9), R ("R43", "PI.g1", "PI.j", 1e6), R ("R54", "PI.g2", "PI.j", 1e6), R ("R59", "PI.k", "PI.j", 470.0), R ("R53", "PI.j", "fb", 10e3), C ("C29", "PI.g2", "fb", 100e-9), R ("R57", "fb", "0", 4700.0),
    triode ("V5A", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("V5B", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("R23", "P", "PI.a", 82e3), R ("R22", "P", "PI.b", 100e3), C ("C13", "PI.a", "PI.b", 47e-12),
    R ("R58", "spk", "fb", 82e3), C ("C24", "spk", "fb", 120e-12), C ("C310", "fb", "p1", 100e-9), R ("R321", "p1", "p2", 1500.0), rheostat ("VR306", "p2", "0", 10e3, Law::audio15, presence, true),
    R ("R320", "fb", "r1", 270.0), rheostat ("VR305", "r1", "r2", 10e3, Law::audio15, resonance, true), C ("C10", "r2", "r3", 10e-6), C ("C11", "r3", "r4", 10e-9), R ("R11", "r4", "0", 500e3), gain ("TR1", "r4", "r5", 1.0), R ("R9", "r5", "r3", 180.0),

    C ("C12", "PI.a", "OUT.d1", 47e-9).charges ("OUT.V1", false), C ("C14", "PI.b", "OUT.d2", 47e-9).charges ("OUT.V2", false), C ("C7", "OUT.d1", "0", 120e-12), C ("C8", "OUT.d2", "0", 120e-12), V ("OUT.VB", "bias", -45.0).idle(), R ("R37", "OUT.d1", "bias", 220e3), R ("R49", "OUT.d2", "bias", 220e3),
    R ("R33", "OUT.d1", "OUT.g1", 2800.0), R ("R39", "OUT.d2", "OUT.g2", 2800.0), R ("R34", "S", "OUT.s1", 500.0), R ("R40", "S", "OUT.s2", 500.0),
    pentode ("OUT.V1", "EL34", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0), pentode ("OUT.V2", "EL34", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0),
    transformer ("OT", "OUT.p1", "B", "OUT.p2", "spk", 5.154, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 16.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == open + 1);

// The digital reverb. Drawn are the way in (470k, 47 nF, 82k, a level for each channel, a selector) and out (5.7 times, plus and minus 7.5 V);
// the levels stand in front of it, so what rings goes on ringing when the channel changes. The program is ours: two all-passes, then eight loops
// that give each other what they hold less a quarter of the sum, every one a little shorter for the treble than for the middle and for the bass.
class DigitalRoom final : public Chamber
{
public:
    void prepare (double fs) override
    {
        static constexpr double ms[kLoops] { 31.7, 36.1, 41.3, 45.9, 51.1, 57.3, 62.9, 69.7 }, before[kSmears] { 4.7, 7.9, 12.1 }; size_t room = 0;
        const auto pole = [fs] (double hz) { return (float) (1.0 - std::exp (-2.0 * dsp::kPi * std::min (hz, 0.45 * fs) / fs)); };
        for (int i = 0; i < kLoops; ++i) { length_[(size_t) i] = (int) std::lround (ms[i] * 0.001 * fs); keep_[(size_t) i] = (float) std::pow (10.0, -3.0 * ms[i] * 0.001 / 2.1); room = std::max (room, (size_t) length_[(size_t) i]); }
        for (int i = 0; i < kSmears; ++i) smear_[(size_t) i] = (int) std::lround (before[i] * 0.001 * fs);
        first_ = std::max (1, (int) std::lround (0.014 * fs)); size_t n = 64; while (n < room + 8) n <<= 1; mask_ = n - 1; line_.assign (n * (kLoops + kSmears + 1), 0.0f); size_ = n;
        dark_ = pole (3400.0); slow_ = pole (180.0); in_ = pole (32.0); top_ = pole (9000.0); out_ = pole (90.0); glide_ = pole (16.0); clear();
    }
    void take (const Chamber& other) noexcept override { const auto& o = static_cast<const DigitalRoom&> (other); if (line_.size() == o.line_.size()) *this = o; }
    void clear() noexcept override { std::fill (line_.begin(), line_.end(), 0.0f); treble_.fill (0.0f); bass_.fill (0.0f); at_ = 0; a_ = b_ = c_ = d_ = loud_ = 0.0f; dial_ = want_; }
    void dials (const float* f) noexcept override
    {
        const int c = std::clamp ((int) std::lround (f[channel]), 0, 3); static constexpr int which[4] { reverb1, reverb2, reverb3, reverb4 }; const float x = 0.1f * f[which[c]];
        want_ = f[reverbSwitch] > 0.5f ? (x < 0.5f ? 0.3f * x : 0.15f + 1.7f * (x - 0.5f)) : 0.0f;                    // 20k with an audio taper
    }
    bool wanted() const noexcept override { return want_ > 0.0f; }
    bool still() const noexcept override { return loud_ < 1.0e-6f; }
    double process (double volts) noexcept override
    {
        const auto x0 = (float) (0.149 * volts); a_ += in_ * (x0 - a_); dial_ += glide_ * (want_ - dial_);
        b_ += top_ * (2.3f * std::tanh ((x0 - a_) * dial_ / 2.3f) - b_);                                                // what the converter takes
        float x = through (kLoops + kSmears, first_, b_); at_ = (at_ + 1) & mask_;
        for (int i = 0; i < kSmears; ++i) { float* l = &line_[(size_t) (kLoops + i) * size_]; const float old = l[(at_ - (size_t) smear_[(size_t) i]) & mask_], v = x - 0.62f * old; l[at_] = v; x = old + 0.62f * v; }
        std::array<float, kLoops> y; float sum = 0.0f, heard = 0.0f;
        for (size_t i = 0; i < (size_t) kLoops; ++i)
        {
            const float v = line_[i * size_ + ((at_ - (size_t) length_[i]) & mask_)]; treble_[i] += dark_ * (v - treble_[i]); bass_[i] += slow_ * (v - bass_[i]);
            y[i] = keep_[i] * (0.80f * v + 0.20f * treble_[i] - 0.06f * bass_[i]); sum += y[i]; heard += (i & 1) != 0 ? -v : v;
        }
        for (size_t i = 0; i < (size_t) kLoops; ++i) line_[i * size_ + at_] = y[i] - 0.25f * sum + ((i & 2) != 0 ? -x : x) * 0.35f;
        c_ += out_ * (heard - c_); d_ += top_ * (heard - c_ - d_);
        const float r = 6.5f * std::tanh (5.7f * 0.7f * d_ / 6.5f); loud_ = std::max (std::abs (r), 0.9998f * loud_); return r;
    }
private:
    static constexpr int kLoops = 8, kSmears = 3;
    float through (int line, int delay, float v) noexcept { float* l = &line_[(size_t) line * size_]; const float old = l[(at_ - (size_t) delay) & mask_]; l[at_] = v; return old; }
    std::vector<float> line_; size_t size_ = 0, mask_ = 0, at_ = 0; std::array<int, kLoops> length_ {}; std::array<int, kSmears> smear_ {}; std::array<float, kLoops> keep_ {}, treble_ {}, bass_ {}; int first_ = 1;
    float dark_ = 0, slow_ = 0, in_ = 0, top_ = 0, out_ = 0, glide_ = 0, a_ = 0, b_ = 0, c_ = 0, d_ = 0, want_ = 0, dial_ = 0, loud_ = 0;
};
std::unique_ptr<Chamber> make() { return std::make_unique<DigitalRoom>(); }
const Tank kTank { "l3", "rvs", reverb2, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, 0.0, {}, 0, 0.0, 0.0, 0.0, 0.0, { nullptr, 0.0, 0.0, 0.0, 0.0 }, make };

const LaneData kLane { { "amp.quad-lead-100", "Quad Lead 100", "Marshall JVM410H",
    "Clean, Crunch, OD1 and OD2, each with green, orange and red, its own tone network, volume and reverb; two Masters, Resonance, Presence and the EL34 power section, solved from the makers' service drawings. Which stages a colour brings in follows the table in the handbook of the JVM2 and the owner's manual of the JVM4; that Clean orange stands at the lower and Clean red at the higher gain of the split stage is a guess. The way into the digital reverb and out of it is drawn, its program is not published: this one is ours. Ours too: the high voltage (about 480 V), the output transformer and the resistance of the supply. The effects loop is off, the insert empty, MIDI and the line output are left out; output for 16 ohm. Power Amp to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B", 42.0 }, "spk", "o", 100.0, false, 4, -13.0, 3.0 },
    shown, derive, { path }, &kTank };
} // namespace
const LaneData& quadLead() { return kLane; }
} // namespace mr::amp::lane
