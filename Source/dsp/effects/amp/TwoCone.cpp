// Roland JC-120UT / JC-120JT, the whole combo as it has been made since 1996: channel 1, channel 2 with distortion, reverb and chorus or
// vibrato, and two power amplifiers of 60 W with a loudspeaker each. The plain sound comes out of the left loudspeaker, the delayed one out of
// the right: nothing mixes them before the room does, and the plain one stays on the left in the vibrato position as well.
//
// Read: service notes of September 2000 (second edition, pages 1 to 5: figures, all dials with their laws, all chips and transistors, the
// reverb tank; the pages with the drawings, 6 to 9, are not in the copy that goes round); a drawing of this version traced from the amplifier
// (juggbox.blog.jp, "JC-120 [b]", seven sheets, 2024); owner's manual, pages 4 to 6; for what the traced one does not print, service notes of
// the fifth edition (pages 1 to 8, serial numbers from 258100 and from 789500): clock 2.5 to 12 us for the chorus; one turn of the
// sweep 1.3 s (page 6, set by hand there; the parts of this version make it 1.8 s), of the vibrato 0.5 to 0.12 s (here 0.51 to 0.09 s); the chorus begins
// to move at some 100 mV at the left loudspeaker; and the drawing of the head JC-120H of December 1984: supply 40 V at
// rest, 33.5 V at 3.2 A. The head has one channel of operational amplifiers and is another circuit.
//
// What this amplifier does by itself:
//   * No operational amplifier in the way of the plain sound: every stage is a field effect transistor, with an emitter follower behind it.
//     Channel 1 has two stages, the second with 33k and its source at ground for the signal; channel 2 has a follower behind the tone network, two stages
//     and a pair of transistors with feedback.
//   * Distortion is a stage of its own beside the clean way, with two diodes from drain to gate. A transistor lets it in; its strength is the
//     resistance at the source. The clean sound goes on beside it through 68k.
//   * The chorus: a bucket line of 1024 stages. The triangle is a voltage behind a follower that charges the capacitor of the clock through 15k,
//     and where the voltage is too low for the clock to tip, 330k do the rest. So the delay lingers at its short end and turns sharply at the long one.
//     The triangle stands still at the short end until something is heard in the left loudspeaker. Vibrato takes the same triangle through its own dial and 1 uF,
//     which makes it round and the quick ones shallower.
//   * The reverb is driven with a voltage: 47 uF and the coil of the tank ring at 580 Hz.
//   * Both power amplifiers draw from one pair of capacitors: what the left one takes, the right one lacks.
#include "TwoCone.h"

#include "Bound.h"
#include "Constants.h"
#include "Network.h"

#include "../modulation/Bucket.h"
#include "../reverb/Springs.h"
#include "../../core/CircuitEffect.h"

#include <atomic>
#include <stdexcept>

namespace mr::amp::cone
{
namespace
{
// --- the circuits --------------------------------------------------------------------------------------------------------------------
// 2SK184-GR: 2.6 to 6.5 mA at 0 V, shut between -0.2 and -1.5 V; 15 mS is typical at 0 V, which 4 mA and 0.5 V give.
constexpr double kAmps = 0.004, kShut = -0.5;
// The switches are resistances that slide: transistors as in the amplifier, and the two Bright keys.
constexpr double kOpen = 30.0e6, kKeyOpen = 10.0e6;

enum FirstDial { bright1, volume1, treble1, middle1, bass1, firstDials };
const Knob kFirstKnobs[] = { { "bright", "" }, { "volume", "" }, { "treble", "" }, { "middle", "" }, { "bass", "" } };
static_assert (sizeof kFirstKnobs / sizeof kFirstKnobs[0] == firstDials);
// The jacks: 33k and 68k. High: both side by side. Low: 68k against 33k to ground, which is the same resistance and a third of the volts.
constexpr double kJackOhm = 33.0e3 * 68.0e3 / 101.0e3, kLowJack = 33.0 / 101.0;
const Part kFirst[] = {
    V ("VC", "vc", 27.5), R ("R1.R2", "in", "a", kJackOhm), C ("C4", "a", "0", 150e-12), C ("C5", "a", "b", 68e-9), R ("R7", "b", "g1", 680.0), R ("R14", "vc", "b1", 68e3), R ("R9", "b1", "0", 1800.0), R ("R8", "g1", "b1", 680e3),
    jfet ("Q3", "d1", "g1", "s1", kAmps, kShut), R ("R16", "vc", "d1", 15e3), R ("R13", "s1", "0", 1500.0), C ("C8", "g1", "d1", 150e-12),
    R ("R18", "d1", "x", 100e3), C ("C9", "d1", "th", 150e-12), C ("C13", "x", "tl", 82e-9), C ("C12", "x", "tm", 56e-9),
    pot ("VR2", "tl", "to", "th", 250e3, Law::linear, treble1), rheostat ("VR4", "tl", "tm", 250e3, Law::audio15, bass1), rheostat ("VR3", "tm", "0", 10e3, Law::linear, middle1),
    pot ("VR1", "0", "w", "to", 1e6, Law::linear, volume1), C ("C7", "to", "k", 330e-12), R ("R4", "k", "w", 680e3), rheostat ("SW2", "k", "w", kKeyOpen, Law::linear, bright1),
    C ("C2", "w", "e", 68e-9), R ("R1", "e", "g2", 680.0), R ("R2", "vc", "b2", 330e3), R ("R5", "b2", "0", 680.0), R ("R3", "g2", "b2", 1.5e6),
    jfet ("Q1", "d2", "g2", "s2", kAmps, kShut), R ("R15", "vc", "d2", 33e3), R ("R12", "s2", "0", 1500.0), R ("R10", "s2", "s3", 680.0), C ("C6", "s3", "0", 47e-6),
    gain ("Q2", "d2", "out", 0.99), R ("R17", "out", "0", 6800.0),
};

enum SecondDial { bright2, volume2, treble2, middle2, bass2, distortion, dirt, secondDials };
const Knob kSecondKnobs[] = { { "bright", "" }, { "volume", "" }, { "treble", "" }, { "middle", "" }, { "bass", "" }, { "distortion", "" }, { "dirt", "" } };
static_assert (sizeof kSecondKnobs / sizeof kSecondKnobs[0] == secondDials);
const Part kSecond[] = {
    V ("VC2", "va", 26.0), V ("VCC", "vc", 23.5), V ("VD2", "vd", 22.4),
    R ("R46.R47", "in", "a", kJackOhm), C ("C2", "a", "0", 150e-12), C ("C3", "a", "b", 68e-9), R ("R4", "b", "g1", 680.0), R ("R7", "va", "b1", 68e3), R ("R3", "b1", "0", 1800.0), R ("R5", "g1", "b1", 680e3),
    jfet ("Q1", "d1", "g1", "s1", kAmps, kShut), R ("R9", "va", "d1", 15e3), R ("R10", "s1", "0", 1500.0), R ("R13", "s1", "0", 6800.0), C ("C4", "g1", "d1", 33e-12),
    R ("R34", "d1", "x", 100e3), C ("C16", "d1", "th", 150e-12), C ("C20", "x", "tl", 82e-9), C ("C19", "x", "tm", 47e-9),
    pot ("VR2", "tl", "to", "th", 250e3, Law::linear, treble2), rheostat ("VR4", "tl", "tm", 250e3, Law::audio15, bass2), rheostat ("VR3", "tm", "0", 10e3, Law::linear, middle2),
    // the follower: its gate hangs in the middle of the supply behind 680k
    C ("C14", "to", "f1", 68e-9), R ("R29", "f1", "0", 714e3), gain ("Q5", "f1", "f2", 0.99), C ("C9", "f2", "f3", 68e-9), R ("R20", "f3", "vt", 68e3),
    // Distortion
    C ("C25", "f2", "h1", 68e-9), R ("R42", "h1", "g6", 33e3), R ("R38", "vd", "b6", 68e3), R ("R39", "b6", "0", 6800.0), R ("R40", "g6", "b6", 680e3), jfet ("Q6", "d6", "g6", "s6", kAmps, kShut), R ("R43", "vd", "d6", 15e3), R ("R44", "s6", "0", 3300.0),
    R ("R45", "s6", "h2", 330.0), C ("C27", "h2", "h3", 1e-6), rheostat ("VR5", "h3", "0", 10e3, Law::audio15, distortion, true), C ("C24", "g6", "d6", 150e-12), diode ("D3", "g6", "h4", 2.52e-9, 1.752), diode ("D4", "h4", "g6", 2.52e-9, 1.752), C ("C23", "h4", "d6", 82e-9),
    C ("C12", "d6", "h5", 68e-9), R ("R22", "h5", "h6", 6800.0), R ("R23", "h6", "0", 15e3), rheostat ("Q4", "h6", "h7", kOpen, Law::linear, dirt), R ("R24", "h7", "0", 680e3), C ("C10", "h7", "vt", 68e-9),
    pot ("VR1", "0", "w", "vt", 1e6, Law::linear, volume2), C ("C6", "vt", "k", 330e-12), R ("R6", "k", "w", 1e6), rheostat ("SW1", "k", "w", kKeyOpen, Law::linear, bright2),
    C ("C7", "w", "e", 68e-9), R ("R14", "e", "g2", 680.0), R ("R11", "vc", "b2", 68e3), R ("R8", "b2", "0", 1500.0), R ("R12", "g2", "b2", 680e3),
    jfet ("Q2", "d2", "g2", "s2", kAmps, kShut), R ("R17", "vc", "d2", 15e3), R ("R15", "s2", "0", 1500.0), R ("R18", "s2", "0", 3300.0),
    // the board with the jacks: nothing in the loop, so the way past it is closed and the returns are at ground behind 68k and 1.5k
    gain ("Q3", "d2", "j1", 0.99), C ("C90", "j1", "j2", 68e-9), R ("R158", "j2", "0", 340e3), C ("C88", "j2", "j3", 68e-9), R ("R155", "j3", "0", 680e3), gain ("Q40", "j3", "j4", 0.994), R ("R149", "j4", "j5", 6800.0), R ("R150", "j5", "0", 68e3),
    C ("C84", "j5", "j6", 68e-9), R ("R144", "j6", "0", 680e3), gain ("Q39", "j6", "out", 0.996),
};

// Where everything meets. Q30 with Q32 and Q31 with Q33, which make the plain sound of channel 2 fifteen times as large for the left and for the
// right, get the same signal and have the same parts: Pair below is both of them, and "in" here is what they give. The traced drawing has no R119 and
// shows the plain sound of the right side without a resistor; the older one has the same 47k there as on the left. So 68k as on the left.
// The delayed sound, the springs and channel 1 come from followers: nodes of a supply that move.
enum MixerDial { plainRight, delayed, mixerDials };
const Knob kMixerKnobs[] = { { "plain", "" }, { "delayed", "" } };
static_assert (sizeof kMixerKnobs / sizeof kMixerKnobs[0] == mixerDials);
const Part kMixer[] = {
    V ("SW.CH1", "one", 0.0), V ("SW.WET", "wet", 0.0), V ("SW.REV", "rev", 0.0),
    C ("C68", "in", "al", 470e-9), R ("R111", "al", "L", 68e3),
    C ("C78", "in", "br", 470e-9), R ("R119", "br", "bq", 68e3), rheostat ("Q29", "bq", "m", kOpen, Law::linear, plainRight), R ("R120", "bq", "0", 1.5e6), R ("R118", "m", "0", 1.5e6),
    C ("C47", "wet", "w1", 68e-9), R ("R105", "w1", "0", 100e3), R ("R107", "w1", "w2", 68e3), rheostat ("Q28", "w2", "m", kOpen, Law::linear, delayed), C ("C69", "m", "R", 470e-9),
    C ("C10", "one", "o1", 4.7e-6), R ("R114", "o1", "L", 68e3), R ("R116", "o1", "R", 68e3), C ("C35", "rev", "r1", 4.7e-6), R ("R115", "r1", "L", 68e3), R ("R117", "r1", "R", 68e3),
    R ("R109", "L", "0", 680e3), gain ("Q26", "L", "outL", 0.995), R ("R112", "R", "0", 680e3), gain ("Q27", "R", "outR", 0.995),
    C ("C49", "outL", "pa", 68e-9), R ("R97", "pa", "0", 74.8e3), C ("C63", "outR", "pb", 68e-9), R ("R100", "pb", "0", 74.8e3),
};

template <int K, int P> constexpr BlockData list (const char* id, const Knob (&knobs)[K], const Part (&parts)[P], const char* out, Supply moving = {})
{
    BlockData b { id, "", "", "", Method::circuit, knobs, K, parts, P }; b.speaker = b.preampOut = out; b.ratedWatts = 60.0; b.supply = moving; return b;
}
const BlockData kFirstData = list ("amp.two-cone-120 channel 1", kFirstKnobs, kFirst, "out"), kSecondData = list ("amp.two-cone-120 channel 2", kSecondKnobs, kSecond, "out"), kMixerData = list ("amp.two-cone-120 mixer", kMixerKnobs, kMixer, "outL", { "one", 1.0 });

// A circuit with its voltages at rest. Its dials do not move them.
class Board
{
public:
    void prepare (const BlockData& data, double rate, std::vector<std::string> watch, std::vector<const char*> feeds)
    {
        Network::Options options; options.watch = std::move (watch); net_.prepare (data, rate, options); rest_.clear();
        net_.refresh(); if (! net_.solveDc (rest_)) throw std::runtime_error (std::string (data.id) + ": no operating point");
        for (size_t k = 0; k < feeds.size(); ++k) for (int i = 0; i < net_.numSupplies(); ++i) if (net_.supplyName (i) == feeds[k]) feed_[k] = i;
        dials_.assign ((size_t) data.numKnobs, -1.0); fresh_ = net_;
    }
    // As it was made; its dials have to be set again, then settle().
    void wake() noexcept { net_ = fresh_; std::fill (dials_.begin(), dials_.end(), -1.0); stale_ = true; }
    void settle() noexcept { net_.start (rest_); }
    void dial (int i, double place) noexcept { if (dials_[(size_t) i] != place) { dials_[(size_t) i] = place; net_.setPosition (i, place); stale_ = true; } }
    void refresh() noexcept { if (stale_) net_.refresh(); stale_ = false; }
    void feed (int k, double volts) noexcept { net_.moveSupply (feed_[k], volts); }
    void step (double volts) noexcept { net_.step (volts); }
    double at (int node) const noexcept { return net_.voltage (node) - rest_[(size_t) node]; }
    int node (const char* name) const { return net_.node (name); }
private:
    Network net_, fresh_; std::vector<double> rest_, dials_; int feed_[3] { -1, -1, -1 }; bool stale_ = true;
};

double pole (double fs, double hz) noexcept { return 1.0 - std::exp (-2.0 * dsp::kPi * hz / fs); }

// --- the clock and what moves it -------------------------------------------------------------------------------------------------------
constexpr double kSupply = 15.4, kMiddle = 0.5 * kSupply;            // of the chorus: a zener of 16 V and a transistor
class Wander
{
public:
    void prepare (double fs)
    {
        dt_ = 1.0 / fs; ear_ = pole (fs, 338.0); dull_ = pole (fs, 452.0); round_ = 1.0 - std::exp (-dt_ / (150.0e3 * 6800.0e-12));
        node_ = 1.0 - std::exp (-dt_ * (1.0 / 27.0e3 + 1.0 / 39.0e3) / 1.0e-6); charge_ = 1.0 - std::exp (-dt_ / (6800.0 * 4.7e-6));
        for (int i = 0; i <= kSize; ++i) table_[(size_t) i] = 0.5 / period (kSupply * i / kSize);
        reset();
    }
    // As the amplifier stands there while nobody plays: the oscillator held, the triangle at its upper end.
    void reset() noexcept { ramp_ = kHigh; out_ = kLow; node1_ = (ramp_ / 27.0 + kLow / 39.0) / (1.0 / 27.0 + 1.0 / 39.0); held_ = low_ = heard_ = 0.0; slow_ = ramp_ * depth_; bend_ = mode_ == 2 ? ramp_ : slow_; }
    // mode: 0 Vibrato, 1 Off, 2 Chorus
    void dials (int mode, double speed, double depth) noexcept
    {
        mode_ = mode; depth_ = 0.1 * depth; const double low = 13.3e3 + 100.0e3 * lawFraction (Law::audio15, 0.1 * speed), all = 113.3e3;
        share_ = mode == 0 ? low / all : 3.3e3 / all; ohms_ = 220.0e3 + (mode == 0 ? low * (all - low) / all : 3.3e3 * 110.0e3 / all);
        lag_ = 1.0 - std::exp (-dt_ / ((100.0e3 + 100.0e3 * depth_ * (1.0 - depth_)) * 1.0e-6));
    }
    // One sample on; the volts at the left loudspeaker start and stop it. Gives the clock, hertz of one phase.
    double next (double speaker) noexcept
    {
        low_ += ear_ * (speaker - low_); heard_ += dull_ * (34.0 * (speaker - low_) - heard_);
        const double push = std::clamp (heard_, -7.5, 7.5) - 0.55; if (push > held_) held_ += charge_ * (push - held_); if (held_ > 0.55) held_ -= charge_ * (held_ - 0.55);
        running_ = held_ > 0.555;
        node1_ += node_ * ((ramp_ / 27.0 + out_ / 39.0) / (1.0 / 27.0 + 1.0 / 39.0) - node1_);
        out_ = node1_ > (running_ ? kMiddle : kSupply) ? kHigh : kLow;
        ramp_ = std::clamp (ramp_ - dt_ * (out_ - kMiddle) * share_ / (ohms_ * 82.0e-9), kLow, kHigh);
        slow_ += lag_ * (ramp_ * depth_ - slow_);
        bend_ += round_ * ((mode_ == 0 ? slow_ : ramp_) - bend_);
        const double x = std::clamp (bend_ * (kSize / kSupply), 0.0, kSize - 1.0e-6); const auto i = (size_t) x; return table_[i] + (x - (double) i) * (table_[i + 1] - table_[i]);
    }
    bool running() const noexcept { return running_; }
private:
    // Seconds for one turn of the oscillator, which the clock divides by two. 22 pF and 8 pF of the chip fill up from ground to half the supply:
    // from the follower through a diode and 15k as far as its voltage reaches, and through 330k all the time. Then a diode and 6.8k empty them.
    // 8 pF and the 0.64 us that the chip itself takes are what makes this 2.5 to 12 us with the parts and the triangle of the fifth edition.
    static double period (double volts) noexcept
    {
        constexpr double farads = 30.0e-12, slow = 330.0e3, quick = 15.0e3, from = -0.6;
        const double reach = volts - 1.2, both = slow * quick / (slow + quick), aim = (kSupply / slow + reach / quick) * both, to = std::clamp (reach, from, kMiddle);
        double t = 0.64e-6 + 6800.0 * farads * std::log ((kSupply + 0.6 - from) / (kMiddle - from));
        if (to > from) t += both * farads * std::log ((aim - from) / (aim - to));
        if (to < kMiddle) t += slow * farads * std::log ((kSupply - to) / (kSupply - kMiddle));
        return t;
    }
    static constexpr double kHigh = kSupply - 1.0, kLow = 1.0;       // as far as the amplifier behind the triangle goes
    static constexpr int kSize = 512;
    std::array<double, kSize + 1> table_ {};
    double dt_ = 0, ear_ = 0, dull_ = 0, round_ = 0, node_ = 0, charge_ = 0, lag_ = 0, share_ = 0.03, ohms_ = 223e3, depth_ = 0.5, ramp_ = kHigh, out_ = kLow, node1_ = 0, held_ = 0, low_ = 0, heard_ = 0, slow_ = 0, bend_ = 0;
    int mode_ = 2; bool running_ = false;
};

// Two poles of a network of resistors and capacitors, or of one with a follower.
void twoPoles (dsp::Biquad& f, double fs, double first, double second) noexcept { const double w = std::sqrt (second); f.lowpass (fs, 1.0 / (2.0 * dsp::kPi * w), w / first); }

// The delayed sound, at the rate of the circuits: filter and lift in front, 1024 buckets, filter and its counterpart behind.
class Delayed
{
public:
    void prepare (double rate)
    {
        line_.prepare ({ 1024, modulation::Bucket::ceilingAt (kSupply), 0.0 }, rate, 1u);
        into_ = pole (rate, 31.3); twoPoles (front_, rate, 12.98e3 * (1500e-12 + 150e-12) + 68e3 * 150e-12, 12.98e3 * 1500e-12 * 68e3 * 150e-12);
        lift_ = pole (rate, 3215.0); top_ = pole (rate, 15.6e3); from_ = pole (rate, 31.4);
        // third order: 10.2k 1500 pF, 6.8k with 15 nF to the follower, 6.8k 330 pF. One real pole and a pair of what is left
        constexpr double a = 10.2e3, b = 6.8e3, c1 = 1500e-12, c2 = 15e-9, c3 = 330e-12;
        const double s1 = a * c1 + 2.0 * b * c3 + a * c3, s2 = b * b * c2 * c3 + a * b * c2 * c3 + a * c1 * 2.0 * b * c3, s3 = a * c1 * b * b * c2 * c3;
        double lo = 0.0, hi = s1; const auto value = [&] (double t) { return s3 - s2 * t + s1 * t * t - t * t * t; };              // t: seconds of the real pole
        for (int i = 0; i < 100; ++i) { const double t = 0.5 * (lo + hi); (value (t) > 0.0 ? lo : hi) = t; }
        const double t = 0.5 * (lo + hi); single_.set (rate, 1.0 / (2.0 * dsp::kPi * t)); twoPoles (pair_, rate, s1 - t, s3 / t);
        after_ = pole (rate, 32.2); sink_ = pole (rate, 588.0); reset();
    }
    void reset() noexcept { line_.reset(); front_.reset(); pair_.reset(); single_.reset(); a_ = b_ = c_ = d_ = e_ = f_ = 0.0; }
    double process (double volts, double clock) noexcept
    {
        a_ += into_ * (volts - a_); const double x = front_.process (0.909 * (volts - a_));
        b_ += lift_ * (x - b_); c_ += top_ * (68.0 / 33.0 * x + 68.0 / 3.3 * (x - b_) - c_);
        const double y = line_.process (rail (x + c_), clock, 0.0);
        d_ += from_ * (y - d_); const double z = pair_.process (single_.low (0.98 * (y - d_)));
        e_ += after_ * (z - e_); const double u = z - e_, most = 33.0 / 6.8, least = most * 6.8 / 39.8; f_ += sink_ * (u - f_);
        return rail (u + least * u + (most - least) * f_);
    }
private:
    static double rail (double v) noexcept { const double u = std::abs (v); return u < 5.0 ? v : std::copysign (5.0 + 1.6 * std::tanh ((u - 5.0) / 1.6), v); }
    modulation::Bucket line_; dsp::Biquad front_, pair_; dsp::OnePole single_;
    double into_ = 0, lift_ = 0, top_ = 0, from_ = 0, after_ = 0, sink_ = 0, a_ = 0, b_ = 0, c_ = 0, d_ = 0, e_ = 0, f_ = 0;
};

// A field effect transistor and a second one of the other kind with feedback: 1 + 68k / 4.7k, below 15.6 kHz. It rests at 13.7 V of 23.5.
class Pair
{
public:
    void prepare (double rate) { near_ = pole (rate, 3.2); foot_ = pole (rate, 7.2); top_ = pole (rate, 15.6e3); reset(); }
    void reset() noexcept { a_ = b_ = c_ = 0.0; }
    double process (double volts) noexcept
    {
        a_ += near_ * (volts - a_); const double x = volts - a_; b_ += foot_ * (x - b_); c_ += top_ * (68.0 / 4.7 * (x - b_) - c_); const double y = x + c_, end = y > 0.0 ? 9.5 : 12.8, u = std::abs (y) / end;
        return u < 0.8 ? y : std::copysign (end * (0.8 + 0.2 * std::tanh ((u - 0.8) / 0.2)), y);
    }
private:
    double near_ = 0, foot_ = 0, top_ = 0, a_ = 0, b_ = 0, c_ = 0;
};

// The tank, an Accutronics 8AB2D1A. Its springs are those of every tank of this length and so of the JCM900 in LaneNineties.cpp; coils and what drives
// them are its own: three short springs, 10 ohm in (1 ohm of wire), 2575 ohm out, medium decay. An amplifier with a pair of
// transistors behind it gives the coil a voltage through 6.8 ohm and 47 uF; the pickup works into 6.8k, which takes the top; then 46 times,
// the dial and a follower. It hears the plain sound of channel 2 and goes to both sides alike.
class ShortTank
{
public:
    void prepare (double fs)
    {
        const reverb::Coil coils[3] { { 0.0212, 4850.0 }, { 0.0249, 5150.0 }, { 0.0284, 4700.0 } }; bank_.prepare (fs, 0.032, 3); bank_.set (coils, 3); bank_.decay (0, 2.2, 0.95, 0.7); bank_.decay (1, 2.45, 0.95, 0.7); bank_.decay (2, 2.3, 0.95, 0.7); bank_.settle();
        const double henry = std::sqrt (99.0) / (2.0 * dsp::kPi * 1000.0), farad = 47.0e-6; ring_.bandpass (fs, 1.0 / (2.0 * dsp::kPi * std::sqrt (henry * farad)), std::sqrt (henry / farad) / kOhm);
        pickup_ = pole (fs, 2640.0); foot_ = pole (fs, 22.6); wire_ = pole (fs, 203.0); core_.prepare(); core_.set (kCore, true); clear();
    }
    void clear() noexcept { bank_.clear(); core_.clear(); ring_.reset(); a_ = b_ = c_ = loud_ = 0.0; }
    double process (double volts) noexcept
    {
        const double pushed = 6.4 * std::tanh (17.6 * volts / 6.4);                                        // half the supply less what the two transistors keep
        float p[3]; bank_.process (core_.process (ring_.process (pushed) / kOhm), p);
        a_ += pickup_ * (kPick * (p[0] - 0.9 * p[1] + 0.85 * p[2]) - a_); b_ += foot_ * (a_ - b_);
        const double v = a_ + 45.3 * (a_ - b_), u = 11.0 * std::tanh (v / 11.0); c_ += wire_ * (u - c_); const double y = 0.87 * (u - c_); loud_ = std::max (std::abs (y), 0.9998 * loud_); return y;
    }
    bool still() const noexcept { return loud_ < 1.0e-6; }
private:
    static constexpr double kOhm = 6.8 + 1.0 + 0.5, kCore = 0.150, kPick = 0.145;                          // amperes at which the core gives up; volts for an ampere
    reverb::SpringBank bank_; reverb::CoilDriver core_; dsp::Biquad ring_; double pickup_ = 0, foot_ = 0, wire_ = 0, a_ = 0, b_ = 0, c_ = 0, loud_ = 0;
};

// Both power amplifiers and the supply they share: 40 V at rest behind 2 ohm, 3300 uF a side.
class Power
{
public:
    void prepare (double rate) { dt_ = 1.0 / rate; foot_ = pole (rate, 10.3); reset(); }
    void reset() noexcept { up_ = down_ = kRest; low_[0] = low_[1] = 0.0; }
    void play (double& l, double& r) noexcept
    {
        const double a = side (l, 0), b = side (r, 1), least = 0.06;
        up_ += dt_ / kFarad * ((kRest - up_) / kSource - (std::max (a, 0.0) + std::max (b, 0.0)) / kLoad - least) + dt_ / kFarad * least;
        down_ += dt_ / kFarad * ((kRest - down_) / kSource - (std::max (-a, 0.0) + std::max (-b, 0.0)) / kLoad - least) + dt_ / kFarad * least;
        l = a; r = b;
    }
    double volts() const noexcept { return std::min (up_, down_); }
    static constexpr double kLoad = 8.0;
private:
    // 21.6 times. The end is where the last transistor and its 0.33 ohm keep back 1.5 V and a twenty-fourth; the last tenth is rounded.
    double side (double x, int k) noexcept
    {
        low_[k] += foot_ * (x - low_[k]); const double y = 21.61 * x - 20.61 * low_[k], end = ((y > 0.0 ? up_ : down_) - 1.5) / 1.041, u = std::abs (y) / end;
        if (u < 0.9) return y;
        const double t = std::min (u - 0.9, 0.2); return std::copysign (end * (0.9 + t - 2.5 * t * t), y);
    }
    static constexpr double kRest = 40.0, kSource = 2.03, kFarad = 3300.0e-6;
    double dt_ = 0, foot_ = 0, up_ = kRest, down_ = kRest, low_[2] {};
};

// --- the amplifier -----------------------------------------------------------------------------------------------------------------------
enum Param { channel, input1, bri1, vol1, tre1, mid1, bas1, input2, bri2, vol2, tre2, mid2, bas2, dist, reverbDial, speed, depth, chorus, powerAmp, level, params };
constexpr double kInternalRate = 192000.0, kInputVolts = 0.4 * kFullScaleVolts;
constexpr int kControlInterval = 32;
constexpr double kTrim = -14.5, kLineTrim = -19.0;                       // dB, to the level of bypass at the default

class TwoCone final : public Effect
{
public:
    explicit TwoCone (const std::vector<ParamSpec>& specs) { for (size_t i = 0; i < (size_t) params; ++i) { front_[i] = specs[i].def; } }

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate; factor_ = 4; while (factor_ > 1 && sampleRate * factor_ > 1.2 * kInternalRate) factor_ /= 2;
        const double rate = sampleRate * factor_;
        first_.prepare (kFirstData, rate, { "out" }, {}); second_.prepare (kSecondData, rate, { "out" }, {}); mixer_.prepare (kMixerData, rate, { "outL", "outR", "pa", "pb" }, { "one", "wet", "rev" });
        out1_ = first_.node ("out"); out2_ = second_.node ("out"); left_ = mixer_.node ("pa"); right_ = mixer_.node ("pb"); lineL_ = mixer_.node ("outL"); lineR_ = mixer_.node ("outR");
        for (auto& s : slide_) s.prepare (sampleRate / kControlInterval, 12.0);
        for (auto& s : key_) s.prepare (sampleRate / kControlInterval, 15.0);                          // the gates of the transistors take 32 to 46 ms, their passage a third of it
        for (auto& s : swell_) s.prepare (sampleRate, 6.0);
        wander_.prepare (sampleRate); delayed_.prepare (rate); tank_.prepare (sampleRate); power_.prepare (rate); pair_.prepare (rate); line_[0].set (sampleRate, 1721.0); line_[1].set (sampleRate, 1721.0);
        over_.setFactor (factor_); overR_.setFactor (factor_); tap_.setFactor (factor_);
        ready_ = true; reset();
    }

    void reset() noexcept override
    {
        if (! ready_) return;
        steer(); for (auto& s : slide_) s.snap (s.target()); for (auto& s : key_) s.snap (s.target()); for (auto& s : swell_) s.snap (s.target());
        first_.wake(); second_.wake(); mixer_.wake(); turn(); first_.settle(); second_.settle(); mixer_.settle(); wander_.reset(); delayed_.reset(); tank_.clear(); power_.reset(); pair_.reset(); over_.reset(); overR_.reset(); tap_.reset(); line_[0].reset(); line_[1].reset();
        springs_ = front_[reverbDial] > 0.0f; one_ = wants (0); two_ = wants (1); idle1_ = idle2_ = 0; wet_ = back_ = next_ = 0.0; clock_ = 100.0e3; counter_ = 0; quiet_ = 0; loudest_ = 0.0f;
    }

    void setParameter (int index, float value) noexcept override { if (index >= 0 && index < params) { front_[(size_t) index] = value; turned_ = true; } }

    void process (Block& b) noexcept override
    {
        if (! ready_ || asleep (b)) return;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0) { counter_ = kControlInterval; control(); }
            double x = 0.5 * ((double) b.left[i] + b.right[i]); if (! (std::abs (x) < 1.0e3)) x = 0.0;     // one jack: what comes on two sides goes in as one
            run (x * kInputVolts, b.left[i], b.right[i]);
            loudest_ = std::max (loudest_, std::max (std::abs (b.left[i]), std::abs (b.right[i])));
        }
    }

    double tailSeconds() const noexcept override { return 3.0; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Supply V"; }
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

private:
    bool wants (int k) const noexcept { const int c = (int) std::lround (front_[channel]); return c == 2 || c == k; }
    // From the front to the places of the dials. A key or a transistor slides between its two resistances in decades.
    void steer() noexcept
    {
        turned_ = false; const auto on = [this] (Param p) { return front_[p] > 0.5f; };
        for (int k = 0; k < 4; ++k) { slide_[(size_t) k].set (0.1 * front_[(size_t) (vol1 + k)]); slide_[(size_t) (4 + k)].set (0.1 * front_[(size_t) (vol2 + k)]); }
        slide_[8].set (0.1 * front_[dist]); slide_[9].set (0.1 * front_[reverbDial]);
        const int mode = (int) std::lround (front_[chorus]); key_[0].set (on (bri1) ? 7.0 : 0.0); key_[1].set (on (bri2) ? 7.0 : 0.0); key_[2].set (front_[dist] > 0.05f ? 5.3 : 0.0); key_[3].set (mode == 1 ? 5.3 : 0.0); key_[4].set (mode == 1 ? 0.0 : 5.3);
        swell_[0].set (wants (0) ? (on (input1) ? kLowJack : 1.0) : 0.0); swell_[1].set (wants (1) ? (on (input2) ? kLowJack : 1.0) : 0.0);
        swell_[2].set (dsp::dbToGain (front_[level])); swell_[3].set (on (powerAmp) ? 1.0 : 0.0);
        if (mode != 1) wander_.dials (mode, front_[speed], front_[depth]);
    }
    void turn() noexcept
    {
        const auto ohms = [this] (int k) { return std::pow (10.0, -key_[(size_t) k].value()); }; const auto at = [this] (int k) { return slide_[(size_t) k].value(); };
        first_.dial (bright1, ohms (0)); first_.dial (volume1, at (0)); first_.dial (treble1, at (1)); first_.dial (middle1, at (2)); first_.dial (bass1, at (3)); first_.refresh();
        second_.dial (bright2, ohms (1)); second_.dial (volume2, at (4)); second_.dial (treble2, at (5)); second_.dial (middle2, at (6)); second_.dial (bass2, at (7)); second_.dial (distortion, at (8)); second_.dial (dirt, ohms (2)); second_.refresh();
        mixer_.dial (plainRight, ohms (3)); mixer_.dial (delayed, ohms (4)); mixer_.refresh();
    }
    void control() noexcept
    {
        if (turned_) steer();
        bool moved = false; const auto slide = [&moved] (dsp::Smoother& s) { if (s.value() == s.target()) return; s.next(); if (! s.moving()) s.snap (s.target()); moved = true; };
        for (auto& s : slide_) slide (s); for (auto& s : key_) slide (s);
        if (moved) turn();
        // A channel that nothing goes into runs until it is silent, then it stands still.
        if (wants (0) && ! one_) { first_.wake(); turn(); first_.settle(); one_ = true; } if (wants (1) && ! two_) { second_.wake(); turn(); second_.settle(); two_ = true; }
        idle1_ = wants (0) ? 0 : idle1_ + 1; idle2_ = wants (1) ? 0 : idle2_ + 1; const int long_ = (int) (0.6 * fs_ / kControlInterval); if (idle1_ > long_) one_ = false; if (idle2_ > long_) two_ = false;
        if (front_[reverbDial] > 0.0f) { if (! springs_) { tank_.clear(); next_ = 0.0; } springs_ = true; } else if (springs_ && slide_[9].value() < 1.0e-4 && tank_.still()) springs_ = false;
        shown_.store ((float) power_.volts(), std::memory_order_relaxed);
    }
    bool asleep (Block& b) noexcept
    {
        float most = 0.0f; for (int i = 0; i < b.numSamples; ++i) most = std::max (most, std::max (std::abs (b.left[i]), std::abs (b.right[i])));
        bool still = most < 1.0e-7f && loudest_ < 3.0e-6f && ! turned_ && (! springs_ || tank_.still());
        for (const auto& s : slide_) still = still && s.value() == s.target(); for (const auto& s : key_) still = still && s.value() == s.target();
        quiet_ = still ? std::min (quiet_ + b.numSamples, 1 << 28) : 0; loudest_ = 0.0f; if (quiet_ < (int) (2.5 * fs_)) return false;
        std::fill_n (b.left, b.numSamples, 0.0f); std::fill_n (b.right, b.numSamples, 0.0f); return true;
    }

    void run (double volts, float& outL, float& outR) noexcept
    {
        const double in1 = swell_[0].next(), in2 = swell_[1].next(), gain = swell_[2].next(), power = swell_[3].next();
        const double wide = clock_, from = back_, way = (next_ - from) / factor_; double taps[8] {}, rights[8] {}; int step = 0;
        const bool line = power < 1.0;
        const double l = over_.process (volts, [&] (double in)
        {
            double one = 0.0, two = 0.0; if (one_) { first_.step (in1 * in); one = first_.at (out1_); } if (two_) { second_.step (in2 * in); two = second_.at (out2_); }
            taps[step] = two; mixer_.feed (0, one); mixer_.feed (1, wet_); mixer_.feed (2, from + way * (step + 1)); mixer_.step (pair_.process (two));
            wet_ = delayed_.process (two, wide);
            double a = 0.909 * mixer_.at (left_), b = 0.909 * mixer_.at (right_); power_.play (a, b);
            if (line) { a = power * kVolt * a + (1.0 - power) * kLineVolt * mixer_.at (lineL_); b = power * kVolt * b + (1.0 - power) * kLineVolt * mixer_.at (lineR_); } else { a *= kVolt; b *= kVolt; }
            rights[step++] = b; return a;
        });
        step = 0; const double r = overR_.process (0.0, [&] (double) { return rights[step++]; }); step = 0; const double dry = tap_.process (0.0, [&] (double) { return taps[step++]; });
        clock_ = wander_.next (l / kVolt); back_ = next_; next_ = springs_ && std::abs (dry) < 1.0e3 ? slide_[9].value() * tank_.process (dry) : 0.0;
        if (! (std::abs (l) < kBroken && std::abs (r) < kBroken)) { reset(); outL = outR = 0.0f; return; }
        // The jacks for the desk have a filter of 6.8k and 6.8 nF in place of the loudspeaker.
        double a = l, b = r; if (line) { const double x = line_[0].low (l), y = line_[1].low (r); a = power * l + (1.0 - power) * x; b = power * r + (1.0 - power) * y; }
        outL = boundedOutput (bounded (a) * gain); outR = boundedOutput (bounded (b) * gain);
    }

    static inline const double kVolt = dsp::dbToGain (kTrim) / std::sqrt (2.0 * 60.0 * Power::kLoad), kLineVolt = dsp::dbToGain (kLineTrim);
    double fs_ = 48000.0, wet_ = 0.0, back_ = 0.0, next_ = 0.0, clock_ = 100.0e3; int factor_ = 4, counter_ = 0, quiet_ = 0, idle1_ = 0, idle2_ = 0; float loudest_ = 0.0f;
    bool ready_ = false, turned_ = true, one_ = false, two_ = true, springs_ = false;
    int out1_ = 0, out2_ = 0, left_ = 0, right_ = 0, lineL_ = 0, lineR_ = 0;
    Board first_, second_, mixer_; Wander wander_; Delayed delayed_; ShortTank tank_; Power power_; Pair pair_;
    std::array<float, params> front_ {}; std::array<dsp::Smoother, 10> slide_; std::array<dsp::Smoother, 5> key_; std::array<dsp::Smoother, 4> swell_;
    dsp::Oversampler over_, overR_, tap_; dsp::OnePole line_[2]; std::atomic<float> shown_ { 40.0f };
};

ParamSpec dial (const char* id, const char* name, float def) { ParamSpec p; p.id = id; p.name = name; p.min = 0.0f; p.max = 10.0f; p.def = def; return p; }
ParamSpec key (const char* id, const char* name, std::vector<std::string> places, float def) { ParamSpec p; p.id = id; p.name = name; p.unit = Unit::choice; p.max = (float) places.size() - 1.0f; p.def = def; p.choices = std::move (places); return p; }
} // namespace

const BlockData& firstChannel() { return kFirstData; }
const BlockData& secondChannel() { return kSecondData; }
const BlockData& mixer() { return kMixerData; }

void registerTwoCone (Registry& registry)
{
    EffectInfo info; info.id = "amp.two-cone-120"; info.name = "Two Cone Chorus 120"; info.category = "Amp"; info.reference = "Roland JC-120 (JC-120UT, 1996 on), both channels, reverb, chorus and vibrato"; info.method = Method::circuit;
    info.note = "Both channels, the distortion, the reverb, chorus and vibrato and the two power amplifiers of the combo as it has been made since 1996, after a drawing traced from one and the makers' service notes of September 2000. The plain sound leaves by the left loudspeaker, the delayed one by the right, with the chorus and with the vibrato; at Off both sides are plain. Put a cabinet behind it: it keeps the two sides apart. The transistor stages, the diodes and the tone networks are solved as circuits. The delay is a line of 1024 buckets with its filters; the oscillator that moves it is worked out from its parts and stands still until the left loudspeaker is heard. Speed and Depth belong to the vibrato only, as in the manual. Channel says which jack is used; Both is a cable in each. There is one jack for a channel: a sound with two sides goes in as their mean. Not on the drawing, and ours or from relatives: a resistor missing there (68k, as on the other side), typical transistors, the supply of the power amplifiers (printed for the head of 1984), the range of the clock (printed for the combo of about 1980), the lengths of the springs, the core of the tank and how loud it comes back. The delay adds no noise. The effects loop is empty and its switches are left out, as are the pedals. Power Amp at Off gives the line outputs with their own filter; Power Amp and Level are added.";
    info.params = {
        key ("channel", "Channel", { "Channel 1", "Channel 2", "Both" }, 1.0f),
        key ("input1", "Channel 1 Input", { "High", "Low" }, 0.0f), key ("bright1", "Channel 1 Bright", { "Off", "On" }, 0.0f), dial ("volume1", "Channel 1 Volume", 4.5f), dial ("treble1", "Channel 1 Treble", 5.0f), dial ("middle1", "Channel 1 Middle", 6.0f), dial ("bass1", "Channel 1 Bass", 5.0f),
        key ("input2", "Channel 2 Input", { "High", "Low" }, 0.0f), key ("bright2", "Channel 2 Bright", { "Off", "On" }, 0.0f), dial ("volume2", "Channel 2 Volume", 1.3f), dial ("treble2", "Channel 2 Treble", 5.0f), dial ("middle2", "Channel 2 Middle", 6.0f), dial ("bass2", "Channel 2 Bass", 5.0f),
        dial ("distortion", "Distortion", 0.0f), dial ("reverb", "Reverb", 2.0f), dial ("speed", "Vibrato Speed", 5.0f), dial ("depth", "Vibrato Depth", 5.0f), key ("chorus", "Vib / Chorus", { "Vibrato", "Off", "Chorus" }, 2.0f),
    };
    ParamSpec p; p.id = "powerAmp"; p.name = "Power Amp"; p.unit = Unit::onOff; p.def = 1.0f; info.params.push_back (p);
    p = {}; p.id = "level"; p.name = "Level"; p.unit = Unit::decibel; p.min = -60.0f; p.max = 20.0f; p.def = 0.0f; info.params.push_back (p);
    const auto specs = info.params; registry.add ({ std::move (info), [specs] { return std::make_unique<TwoCone> (specs); } });
}
} // namespace mr::amp::cone
