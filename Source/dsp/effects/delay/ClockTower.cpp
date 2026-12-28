// Clock Tower: twelve delay machines behind one panel, after the Strymon TimeLine. The panel is the pedal's: Time, Repeats,
// Mix, Filter, Grit, Speed and Depth for all of them, then what only one machine or a few have, then the looper of 30 s.
// Every machine is a clock work of its own:
//
//   TowerDigital.h   Digital (an expander in the loop), Dual (two whole delays), Pattern (12 places), Reverse (a grid that
//                    follows the phrase, repeats on a second line), Ice (slices that begin again), Duck, Swell, Trem, Filter
//   TowerWorn.h      Lo-Fi (clock, word, loudspeakers, record), dTape (a length of tape), dBucket (4096 or 8192 buckets)
//   TowerParts.h     Grit, Filter and Smear of the digital machines, the slow waves
//
//   in > (loop) > machine > High Pass > mix with the dry sound > boost > (loop) > out
#include "IconTake.h"
#include "TowerWorn.h"

namespace mr::delay
{
namespace
{
using namespace tower;

enum Name { digital, dual, pattern, reverse, ice, duck, swell, trem, filtered, lofi, tape, bucket, machines };

constexpr double kRates[21] { 750, 1000, 1500, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000, 11000, 12000, 14000, 16000, 19000, 24000, 32000, 48000, 96000 };
constexpr double kBits[21] { 4, 4.5, 5, 5.5, 6, 6.5, 7, 7.5, 8, 9, 10, 11, 12, 13, 14, 15, 16, 18, 20, 24, 32 };
constexpr double kThin[22] { 0, 20, 40, 60, 80, 100, 120, 140, 160, 180, 200, 230, 260, 300, 350, 400, 500, 600, 700, 800, 900, 900 };
// Time 2 against Time, the 27 of page 9.
constexpr double kRatio[27] { 1.0 / 8, 1.0 / 7, 1.0 / 6, 1.0 / 5, 1.0 / 4, 1.0 / 3, 2.0 / 5, 1.0 / 2, 2.0 / 3, 3.0 / 4, 4.0 / 5, 5.0 / 6, 7.0 / 8, 1, 5.0 / 4, 4.0 / 3, 3.0 / 2, 5.0 / 3, 2, 5.0 / 2, 3, 7.0 / 2, 4, 5, 6, 7, 8 };
constexpr double kPace[19] { 1.0 / 32, 1.0 / 16, 1.0 / 8, 1.0 / 6, 1.0 / 4, 1.0 / 3, 1.0 / 2, 2.0 / 3, 3.0 / 4, 1, 4.0 / 3, 3.0 / 2, 2, 3, 4, 6, 8, 16, 32 };

class ClockTower : public EchoBlock
{
public:
    enum Param { machine, time, repeats, mix, filter, grit, speed, depth, smear, highpass, dynamics, time2, repeats2, mix2, config, rhythm, interval, slice, blend, sense, release, gate, rise, wave, travel, pace, sweep, resonance, location, rate, bits, lofimix, vinyl, shape, tapespeed, contour, range, note, boost, hold, transport, place, half, backward, looplevel };
    static constexpr double kLoop = 30.0;
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { if (on (hold) || choice (transport) != LoopTake::stopped) return kLongestTail; return std::max (0.05, all_[(size_t) choice (machine)]->tail()); }
    int   numReadouts() const noexcept override             { return 2; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Gain reduction" : i == 1 ? "Gain" : ""; }
    float readout (int i) const noexcept override           { return i == 0 ? taken_.load (std::memory_order_relaxed) : i == 1 ? opens_.load (std::memory_order_relaxed) : 0.0f; }

private:
    void setup() override
    {
        const double fs = sampleRate(); for (auto* w : all_) w->setup (fs); for (auto& t : thin_) t.prepare (fs); dip_.prepare (fs); entry_.prepare (fs, 4.0); balance_.prepare (fs); for (auto* g : { &in_, &before_, &loop_ }) g->prepare (fs, 12.0); take_.prepare (fs, kLoop);
    }
    void clear() noexcept override { for (auto* w : all_) w->clear(); for (auto& t : thin_) t.clear(); take_.clear(); entry_.snap (1.0); taken_ = opens_ = 0.0f; loops_ = false; }
    // What is built differently counts as another machine: chips, tape speed, loudspeaker.
    int wanted() const noexcept { const int m = choice (machine); return m + machines * (m == lofi ? choice (shape) : m == tape ? choice (tapespeed) : m == bucket ? choice (range) : 0); }
    void update (bool now) noexcept override { dip_.to (wanted(), now); settle (now); take_.ask (choice (transport)); }
    void settle (bool now) noexcept
    {
        const int m = dip_.value() % machines, built = dip_.value() / machines; Hands h; const auto ten = [this] (int i) { return 0.1 * value (i); };
        h.seconds = 0.001 * timeMs (time, note); h.repeats = ten (repeats); h.filter = ten (filter); h.grit = ten (grit); h.speed = ten (speed); h.depth = ten (depth); h.smear = ten (smear);
        h.dynamics = on (dynamics); h.ratio2 = kRatio[(size_t) choice (time2)]; h.repeats2 = value (repeats2) > 0.0 ? ten (repeats2) : -1.0; h.parallel = choice (config) == 1; h.pattern = choice (rhythm); h.interval = choice (interval); h.slice = choice (slice); h.blend = ten (blend);
        h.sense = ten (sense); h.release = value (release); h.gate = choice (gate) == 1; h.rise = value (rise); h.wave = choice (wave); h.travel = choice (travel); h.pace = kPace[(size_t) choice (pace)]; h.sweep = ten (sweep); h.q = value (resonance); h.after = choice (location) == 1;
        h.rate = kRates[(size_t) choice (rate)]; h.bits = kBits[(size_t) choice (bits)]; h.lofi = ten (lofimix); h.vinyl = ten (vinyl); h.contour = ten (contour); h.hold = on (hold);
        // What is asked for comes with the change.
        h.shape = m == lofi ? built : 0; h.fast = m == tape && built == 1; h.twice = m == bucket && built == 1;
        const double share = 0.01 * value (mix), up = dsp::dbToGain (value (boost)), second = value (mix2) > 0.0 ? 0.01 * value (mix2) : share; h.wet = wetGain (share); h.wet2 = wetGain (second);
        all_[(size_t) m]->aim (h, now); balance_.dry.to (up * dryGain (share), now); balance_.wet.to (up, now); in_.to (on (hold) ? 0.0 : 1.0, now);
        const int k = choice (highpass); for (auto& t : thin_) t.set (kThin[(size_t) std::max (1, k)], k > 0, now);
        before_.to (choice (place) == 0 ? 1.0 : 0.0, now); loop_.to (dsp::dbToGain (value (looplevel)), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int from = 0; from < n; from += kStrip) strip (l + from, r + from, std::min (kStrip, n - from));
        const int m = dip_.value() % machines; taken_.store ((float) (m == duck ? duck_.takesAway() : 0.0), std::memory_order_relaxed); opens_.store ((float) (m == digital ? digital_.opens() : 0.0), std::memory_order_relaxed);
    }
    void strip (float* l, float* r, int n) noexcept
    {
        double dry[kStrip][2], in[kStrip][2], wet[kStrip][2], gain[kStrip], loop[kStrip][2] {}; const bool turns = take_.running() || loops_; bool any = false; const bool slow = on (half), back = on (backward);
        for (int i = 0; i < n; ++i)
        {
            const int had = dip_.value(); gain[i] = dip_.next(); if (dip_.value() != had) { auto& w = *all_[(size_t) (dip_.value() % machines)]; w.clear(); for (auto& t : thin_) t.clear(); entry_.snap (0.0); entry_.set (1.0); settle (true); }
            dry[i][0] = l[i]; dry[i][1] = r[i];
        }
        // Before: the loop is played into the delay. After: it holds what has left it.
        for (int i = 0; i < n; ++i)
        {
            const double before = before_.next(), level = loop_.next(), enter = entry_.next() * in_.next();
            if (turns && before > 0.0) { take_.step (dry[i][0], dry[i][1], slow, back, 1.0, loop[i][0], loop[i][1]); for (double& v : loop[i]) { any = any || v != 0.0; v *= level; } for (int c = 0; c < 2; ++c) dry[i][c] += before * loop[i][c]; }
            for (int c = 0; c < 2; ++c) in[i][c] = enter * dry[i][c]; ahead_ = before > 0.0; level_ = level;
        }
        all_[(size_t) (dip_.value() % machines)]->run (in, wet, n);
        for (int i = 0; i < n; ++i)
        {
            balance_.next(); double y[2]; for (size_t c = 0; c < 2; ++c) y[c] = balance_.dry.value() * dry[i][c] + balance_.wet.value() * gain[i] * thin_[c].process (wet[i][c]);
            if (turns && ! ahead_) { double a, b; take_.step (y[0], y[1], slow, back, 1.0, a, b); any = any || a != 0.0 || b != 0.0; y[0] += level_ * a; y[1] += level_ * b; }
            l[i] = (float) y[0]; r[i] = (float) y[1];
        }
        loops_ = take_.running() || any;
    }

    Digital digital_; Dual dual_; Pattern pattern_; Reverse reverse_; Ice ice_; Duck duck_; SwellIn swell_; Trem trem_; FilterSweep filter_; LoFi lofi_; TapeWork tape_; BucketWork bucket_;
    std::array<Work*, machines> all_ { &digital_, &dual_, &pattern_, &reverse_, &ice_, &duck_, &swell_, &trem_, &filter_, &lofi_, &tape_, &bucket_ };
    std::array<Cut, 2> thin_ { Cut { Cut::Kind::low }, Cut { Cut::Kind::low } }; Dip dip_; Glide entry_, in_, before_, loop_; Balance balance_; LoopTake take_; std::atomic<float> taken_ { 0.0f }, opens_ { 0.0f }; double level_ = 1.0; bool loops_ = false, ahead_ = true;
};
} // namespace

void addClockTower (Registry& r)
{
    EffectInfo i;
    i.id = "delay.clock-tower"; i.name = "Clock Tower"; i.reference = "Strymon TimeLine";
    i.note = "All twelve machines and the 30 s looper in one block. Ten of them stand on the same pair of lines with a common Filter, Grit and sway, as the manual describes it, and each has its own part before, behind or in the loop; dTape and dBucket are built differently from the ground up. A control with a machine's name behind it belongs to that machine, LFO Speed and LFO Depth to Trem and Filter. Repeats 2 and Mix 2 at nothing follow Repeats and Mix. On dTape the dials are tape age (Filter), bias (Grit), crinkle (Speed) and wow and flutter (Depth); on dBucket Filter is neutral in the middle and Grit is bucket loss. "
             "On Digital, Dual, Pattern, Reverse, Ice, Duck, Swell, Trem and Lo-Fi, Filter is flat at 0, an analog delay's curve in the middle, darkest a little behind it (12 to 2 o'clock on the pedal), then the bass goes and some highs return, like tape at 10. That course is published (manual, page 4), and so are names, order, choices, the 27 ratios of Dual, the 30 intervals of Ice, time ranges, sample rates, word lengths, rise and release times. The corners of the filters in Hz, the sixteen patterns, the loudspeakers and all sound are our own. Smear works on every machine but dTape and dBucket; on the pedal it is missing on a few more. Undo of the looper is left out; Infinite Repeats takes in nothing new. Persist of the pedal is the Trails switch that every block has.";
    const std::vector<std::string> shifts { "Octave down", "Major 7th down", "Minor 7th down", "Major 6th down", "Minor 6th down", "5th down", "Tritone down", "4th down", "Major 3rd down", "Minor 3rd down", "Major 2nd down", "Minor 2nd down", "-50 cents", "-25 cents", "+25 cents", "+50 cents",
        "Minor 2nd", "Major 2nd", "Minor 3rd", "Major 3rd", "4th", "Tritone", "5th", "Minor 6th", "Major 6th", "Minor 7th", "Major 7th", "Octave", "Octave + 5th", "2 Octaves" };
    i.params = {
        choiceParam ("machine", "Type", { "Digital", "Dual", "Pattern", "Reverse", "Ice", "Duck", "Swell", "Trem", "Filter", "Lo-Fi", "dTape", "dBucket" }, tape),
        timeParam ("time", "Time", 2.0, 2500.0, 420.0, 0.4), knobParam ("repeats", "Repeats", 4.0), percentParam ("mix", "Mix", 20.0), knobParam ("filter", "Filter", 2.5), knobParam ("grit", "Grit", 1.7), knobParam ("speed", "Speed", 2.0), knobParam ("depth", "Depth", 3.0),
        knobParam ("smear", "Smear", 0.0), choiceParam ("highpass", "High Pass", { "Off", "20 Hz", "40 Hz", "60 Hz", "80 Hz", "100 Hz", "120 Hz", "140 Hz", "160 Hz", "180 Hz", "200 Hz", "230 Hz", "260 Hz", "300 Hz", "350 Hz", "400 Hz", "500 Hz", "600 Hz", "700 Hz", "800 Hz", "900 Hz" }, 0),
        switchParam ("dynamics", "Repeat Dynamics (Digital)", false),
        choiceParam ("time2", "Time 2 (Dual)", { "1:8", "1:7", "1:6", "1:5", "1:4", "1:3", "2:5", "1:2", "2:3", "3:4", "4:5", "5:6", "7:8", "1:1", "5:4", "4:3", "3:2", "5:3", "2:1", "5:2", "3:1", "7:2", "4:1", "5:1", "6:1", "7:1", "8:1" }, 9), knobParam ("repeats2", "Repeats 2 (Dual)", 0.0), percentParam ("mix2", "Mix 2 (Dual)", 0.0), choiceParam ("config", "Configuration (Dual)", { "Series", "Parallel" }, 1),
        choiceParam ("pattern", "Pattern (Pattern)", { "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16" }, 0),
        choiceParam ("interval", "Interval (Ice)", shifts, 27), choiceParam ("slice", "Slice (Ice)", { "Short", "Medium", "Long" }, 1), knobParam ("blend", "Blend (Ice)", 6.0),
        knobParam ("sensitivity", "Sensitivity (Duck)", 5.0), { "release", "Release (Duck)", Unit::seconds, 0.01f, 1.0f, 0.25f, 0.4f }, choiceParam ("duckloop", "Feedback (Duck)", { "Normal", "Gate" }, 0),
        { "rise", "Rise Time (Swell)", Unit::seconds, 0.1f, 4.0f, 0.5f, 0.4f },
        choiceParam ("wave", "LFO (Trem)", { "Triangle", "Square", "Sine", "Ramp", "Saw" }, 2), choiceParam ("travel", "LFO (Filter)", { "+Sine", "-Sine", "+Triangle", "-Triangle", "+Square", "-Square", "Ramp", "Saw", "Random" }, 0),
        choiceParam ("ratio", "LFO Speed", { "1/32", "1/16", "1/8", "1/6", "1/4", "1/3", "1/2", "2/3", "3/4", "1/1", "4/3", "3/2", "2/1", "3/1", "4/1", "6/1", "8/1", "16/1", "32/1" }, 11), knobParam ("lfodepth", "LFO Depth", 6.0), { "q", "Filter Q (Filter)", Unit::none, 0.5f, 10.0f, 2.0f, 0.5f }, choiceParam ("location", "Location (Filter)", { "Pre", "Post" }, 1),
        choiceParam ("samplerate", "Sample Rate (Lo-Fi)", { "750 Hz", "1 kHz", "1.5 kHz", "2 kHz", "3 kHz", "4 kHz", "5 kHz", "6 kHz", "7 kHz", "8 kHz", "9 kHz", "10 kHz", "11 kHz", "12 kHz", "14 kHz", "16 kHz", "19 kHz", "24 kHz", "32 kHz", "48 kHz", "96 kHz" }, 9), choiceParam ("bitdepth", "Bit Depth (Lo-Fi)", { "4", "4.5", "5", "5.5", "6", "6.5", "7", "7.5", "8", "9", "10", "11", "12", "13", "14", "15", "16", "18", "20", "24", "32" }, 12), knobParam ("lofimix", "Lo-Fi Mix (Lo-Fi)", 10.0), knobParam ("vinyl", "Vinyl (Lo-Fi)", 0.0),
        choiceParam ("shape", "Filter Shape (Lo-Fi)", { "Off", "Portable Amp", "Phonograph", "Clock Radio", "Bullhorn", "Cone Megaphone", "Old Earpiece", "Cell Phone", "Intercom" }, 0),
        choiceParam ("tapespeed", "Tape Speed (dTape)", { "Normal", "Fast" }, 0), knobParam ("contour", "Low End Contour (dTape)", 0.0), choiceParam ("range", "Range (dBucket)", { "Single", "Double" }, 1),
        noteParam ("note", "Tap Division"), decibelParam ("boost", "Boost", -3.0, 3.0, 0.0), switchParam ("hold", "Infinite Repeats", false),
        choiceParam ("transport", "Looper", { "Stop", "Record", "Play", "Dub" }, 0), choiceParam ("place", "Looper Place", { "Pre", "Post" }, 1), switchParam ("half", "Looper Half Speed", false), switchParam ("backward", "Looper Reverse", false), decibelParam ("looplevel", "Looper Level", -24.0, 6.0, 0.0),
    };
    addBlock<ClockTower> (r, i);
}
} // namespace mr::delay
