// Two compact pitch pedals, eleven years apart.
//
// Lever Shifter   one voice out of a memory that is read faster or slower and looks for its seams; the note is
//                 watched only for the harmony. Its pedal is a tremolo arm that dives and comes back, or shivers.
// Four Hands      up to two voices beside the guitar. Harmonies follow the period of the note; shifts and
//                 detuning take chords apart by their partials; the pedal throws the pitch octaves away.
#include "BlockTools.h"
#include "KeyMap.h"
#include "SpliceReader.h"

namespace mr::pitch
{
namespace
{
const std::vector<std::string> kKeys { "C (Am)", "Db (Bbm)", "D (Bm)", "Eb (Cm)", "E (C#m)", "F (Dm)", "F# (D#m)", "G (Em)", "Ab (Fm)", "A (F#m)", "Bb (Gm)", "B (G#m)" };

// Moves in a straight line, in semitones, and arrives when it should.
class Way
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; }
    void snap (double v) noexcept { v_ = to_ = v; step_ = 0.0; }
    void go (double to, double seconds) noexcept { to_ = to; step_ = std::abs (to - v_) / std::max (1.0, seconds * fs_); }
    double next() noexcept { const double d = to_ - v_; return v_ = std::abs (d) <= step_ ? to_ : v_ + std::copysign (step_, d); }
    double value() const noexcept { return v_; }
private:
    double fs_ = 48000.0, v_ = 0.0, to_ = 0.0, step_ = 0.0;
};

// --- Lever Shifter -------------------------------------------------------------------------
class LeverShifter : public PitchBlock
{
public:
    enum Param { balance, shift, key, time, mode, press, level };
    enum Mode { pitchShifter, detune, harmonist, arm, flutter };
    using PitchBlock::PitchBlock;
    double tailSeconds() const noexcept override { return 0.1; }
    void reset() noexcept override
    {
        memory_.reset(); tracker_.reset(); nearest_.reset(); voice_.setBase (0.0); voice_.reset(); dull_.reset(); wait_.reset();
        dry_.snap(); wet_.snap(); level_.snap(); way_.snap (goal()); down_ = isOn (press); shiver_ = down_ ? 1.0 : 0.0; phase_ = 0.0; in_ = 1.0; mode_ = whole (mode); alone_ = mode_ == arm || mode_ == flutter ? 1.0 : 0.0; count_ = 0; voice_.setSpeed (ratioOf (way_.value())); voice_.reset();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i); memory_.push ((float) x);
            if (whole (mode) != mode_) { in_ -= edge_; if (in_ <= 0.0) { in_ = 0.0; mode_ = whole (mode); way_.snap (goal()); } } else in_ = std::min (1.0, in_ + edge_);
            if (mode_ == harmonist) { tracker_.push (x); if (tracker_.fresh() && tracker_.sure()) { nearest_.update (midiOf (tracker_.hertz())); way_.go (goal(), 0.006); } }
            if (isOn (press) != down_) { down_ = ! down_; if (mode_ == arm) way_.go (goal(), down_ ? seconds() : 0.7 * seconds()); if (mode_ == flutter && down_) { shiver_ = 1.0; phase_ = 0.0; } }
            double p = way_.next();
            if (mode_ == flutter)
            {
                // An arm that was struck: it swings past its place, less each time, at the speed of the knob.
                phase_ += 14.0 / (1.0 + 2.2 * value (time)) * 1.6 / fs(); phase_ -= std::floor (phase_); shiver_ *= down_ ? hold_ : fall_;
                p = 0.25 * value (shift) * shiver_ * std::sin (2.0 * kPi * phase_);
            }
            if (--count_ <= 0) { count_ = 8; voice_.setSpeed (ratioOf (p)); }
            const double y = in_ * dull_.process (wait_.process (voice_.next (memory_.newest()))), d = dry_.next(), w = wet_.next(), g = level_.next();
            const bool alone = mode_ == arm || mode_ == flutter;                     // the arm moves the guitar itself
            alone_ += edge_ * ((alone ? 1.0 : 0.0) - alone_);
            const double dry = d * (1.0 - alone_), wet = w + (1.0 - w) * alone_;
            b.left[i] = (float) (g * (dry * b.left[i] + wet * y)); b.right[i] = (float) (g * (dry * b.right[i] + wet * y));
        }
        showVoiceDelay (voice_.delay());
    }
private:
    double seconds() const noexcept { return 0.03 * std::pow (60.0, value (time) / 10.0); }
    double goal() const noexcept
    {
        const double s = value (shift);
        switch (whole (mode))
        {
            case detune:    return s / 24.0 * 0.5;                                     // half a semitone at the ends
            case harmonist: { const int steps = (int) std::lround (s * 7.0 / 12.0), note = nearest_.note(); return note < -999 ? std::round (s) : scaleShift (kScales[0], whole (key), note, steps); }
            case arm:       return isOn (press) ? s : 0.0;
            case flutter:   return 0.0;
            default:        return std::round (s);
        }
    }
    void setUp (int) override
    {
        memory_.prepare ((int) (0.25 * fs()) + 1024); tracker_.prepare (fs()); voice_.prepare (fs()); voice_.setSeam (SpliceReader::Seam::smart); voice_.setSegment (0.022);
        dull_.lowpass (fs(), std::min (11000.0, 0.45 * fs()), 0.7071); wait_.prepare (fs(), 60.0); way_.prepare (fs());
        for (auto* g : { &dry_, &wet_, &level_ }) g->prepare (fs(), 12.0);
        edge_ = 1.0 / (0.005 * fs()); hold_ = std::exp (-1.0 / (0.55 * fs())); fall_ = std::exp (-1.0 / (0.06 * fs()));
    }
    void changed (int index) noexcept override
    {
        const double b = value (balance) / 10.0; dry_.set (std::min (1.0, 2.0 - 2.0 * b)); wet_.set (std::min (1.0, 2.0 * b)); level_.set (gain (level));
        // In Detune the time knob holds the voice back, up to 50 ms.
        wait_.setSamples (whole (mode) == detune ? 0.005 * value (time) * fs() : 0.0);
        if (index == shift || index == key || index == mode) way_.go (goal(), 0.012);
    }
    History memory_; Tracker tracker_; NearestNote nearest_; SpliceReader voice_; dsp::Biquad dull_; FadeDelay wait_; Way way_; Glide dry_, wet_, level_;
    double edge_ = 0.005, in_ = 1.0, alone_ = 0.0, shiver_ = 0.0, phase_ = 0.0, hold_ = 1.0, fall_ = 1.0;
    int mode_ = 0, count_ = 0; bool down_ = false;
};

// --- Four Hands -------------------------------------------------------------------------------
struct Two { double a, b; bool both; };                    // what leaves at the left and at the right, and whether there are two
constexpr Two kHarmony[11] { { 7, -7, true }, { -3, -5, true }, { -7, 0, false }, { -5, 0, false }, { -2, 0, false }, { 2, 0, false }, { 4, 0, false }, { 5, 0, false }, { 7, 0, false }, { 2, 4, true }, { 2, -3, true } };
constexpr Two kPitch[11]   { { 7, -5, true }, { -24, 0, false }, { -12, 0, false }, { -7, 0, false }, { -5, 0, false }, { 3, 0, false }, { 5, 0, false }, { 7, 0, false }, { 12, 0, false }, { 24, 0, false }, { 12, -5, true } };
constexpr Two kDetune[11]  { { .15, -.15, true }, { -.20, 0, false }, { -.15, 0, false }, { -.10, 0, false }, { -.05, 0, false }, { .05, 0, false }, { .10, 0, false }, { .15, 0, false }, { .20, 0, false }, { .05, -.05, true }, { .10, -.10, true } };
struct Throw { double a, b; double shake; };
constexpr Throw kBend[11]  { { 2, 2, 0 }, { -36, -36, 0 }, { -24, -24, 1 }, { -24, -24, 0 }, { -12, -12, 0 }, { 12, 12, 0 }, { 24, 24, 0 }, { 36, 36, 0 }, { 48, 48, 0 }, { 24, 24, 1 }, { 24, -24, 0 } };

class FourHands : public PitchBlock
{
public:
    enum Param { balance, harmony, key, mode, pitch, detune, bend, press, rise, fall, outputs, level };
    enum Mode { major, minor, shifter, detuned, sBend };
    using PitchBlock::PitchBlock;
    int latencySamples() const noexcept override { return 0; }
    double tailSeconds() const noexcept override { return 0.15; }
    void reset() noexcept override
    {
        tracker_.reset(); nearest_.reset(); memory_.reset(); mode_ = whole (mode); in_ = 1.0; wait_ = 0; down_ = isOn (press); shake_ = phase_ = 0.0; alone_ = mode_ == sBend ? 1.0 : 0.0;
        for (auto& v : voices_) { v.note.reset(); v.chord.reset(); v.bend.setBase (0.0); v.bend.reset(); v.way.snap (0.0); v.level = 0.0; }
        aim (true); for (auto* g : { &dry_, &wet_, &apart_, &level_ }) g->snap();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i); tracker_.push (x); memory_.push ((float) x);
            if (whole (mode) != mode_) { in_ -= edge_; if (in_ <= 0.0) { in_ = 0.0; mode_ = whole (mode); aim (true); wait_ = mode_ == shifter || mode_ == detuned ? (int) (0.05 * fs()) : 0; } } else if (wait_ > 0) --wait_; else in_ = std::min (1.0, in_ + edge_);
            if (mode_ <= minor && tracker_.fresh() && tracker_.sure()) { nearest_.update (midiOf (tracker_.hertz())); aim (false); }
            if (mode_ == sBend && isOn (press) != down_) { down_ = ! down_; for (int k = 0; k < 2; ++k) { const auto& t = kBend[(size_t) whole (bend)]; voices_[(size_t) k].way.go (down_ ? (k == 0 ? t.a : t.b) : 0.0, 0.001 * value (down_ ? rise : fall)); } }
            alone_ += edge_ * ((mode_ == sBend ? 1.0 : 0.0) - alone_);
            const bool shakes = mode_ == sBend && down_ && kBend[(size_t) whole (bend)].shake > 0.0;
            shake_ += edge_ * 0.02 * ((shakes ? 1.0 : 0.0) - shake_); phase_ += 6.2 / fs(); phase_ -= std::floor (phase_);
            const double sway = shake_ > 1.0e-3 ? shake_ * 1.2 * std::sin (2.0 * kPi * phase_) : 0.0;
            double y[2] {};
            for (int k = 0; k < 2; ++k)
            {
                auto& v = voices_[(size_t) k]; const double want = k == 0 || two_ ? 1.0 : 0.0; v.level += edge_ * 0.6 * (want - v.level); if (v.level < 1.0e-4 && want == 0.0) { v.level = 0.0; continue; }
                const double p = v.way.next() + sway;
                if (mode_ <= minor) { v.note.setSpeed (ratioOf (p)); y[k] = v.level * v.note.next (tracker_); }
                else if (mode_ == sBend) { v.bend.setSpeed (ratioOf (p)); y[k] = v.level * v.bend.next (memory_.newest()); }
                else { double l = x, r = x; v.chord.setSpeed (ratioOf (p)); v.chord.process (l, r, false); y[k] = v.level * l; }
            }
            // One voice goes to the left with the guitar at the right; two go one to each side.
            const double s = apart_.next(), d = dry_.next(), w = wet_.next(), g = level_.next(), alone = 1.0 - alone_, both = voices_[1].level, m = (mode_ == sBend ? 0.5 : 1.0 - 0.15 * both) * (y[0] + y[1]);
            const double left = s * y[0] + (1.0 - s) * m, right = s * y[1] + (1.0 - s) * m;
            const double dryL = d * alone * (1.0 - s * (1.0 - both)), dryR = d * alone, wet = in_ * in_ * (3.0 - 2.0 * in_) * (alone_ + (1.0 - alone_) * w);
            b.left[i] = (float) (g * (dryL * b.left[i] + wet * left)); b.right[i] = (float) (g * (dryR * b.right[i] + wet * right));
        }
        showVoiceDelay (mode_ <= minor ? voices_[0].note.baseDelay() : mode_ == sBend ? voices_[0].bend.delay() : voices_[0].chord.delay());
    }
private:
    void aim (bool now) noexcept
    {
        double a = 0.0, c = 0.0; two_ = false;
        if (mode_ <= minor)
        {
            const auto& t = kHarmony[(size_t) whole (harmony)]; const auto& scale = kScales[mode_ == major ? 0 : 5]; const int note = nearest_.note() < -999 ? whole (key) : nearest_.note();
            a = scaleShift (scale, whole (key), note, (int) t.a); c = scaleShift (scale, whole (key), note, (int) t.b); two_ = t.both;
        }
        else if (mode_ == sBend) { const auto& t = kBend[(size_t) whole (bend)]; a = down_ ? t.a : 0.0; c = down_ ? t.b : 0.0; two_ = true; }
        else { const auto& t = (mode_ == shifter ? kPitch : kDetune)[(size_t) whole (mode_ == shifter ? pitch : detune)]; a = t.a; c = t.b; two_ = t.both; }
        for (int k = 0; k < 2; ++k) { auto& v = voices_[(size_t) k]; const double to = k == 0 ? a : c; if (now) v.way.snap (to); else v.way.go (to, 0.006); }
    }
    void setUp (int) override
    {
        tracker_.prepare (fs()); memory_.prepare ((int) (0.25 * fs()) + 1024);
        for (auto& v : voices_) { v.note.prepare (fs()); v.chord.prepare (fs(), false); v.chord.setTracking (PolyShifter::Tracking::xFast); v.bend.prepare (fs()); v.bend.setSeam (SpliceReader::Seam::smart); v.bend.setSegment (0.020); v.way.prepare (fs()); }
        for (auto* g : { &dry_, &wet_, &apart_, &level_ }) g->prepare (fs(), 12.0); edge_ = 1.0 / (0.005 * fs());
    }
    void changed (int index) noexcept override
    {
        const double b = value (balance) / 10.0; dry_.set (std::min (1.0, 2.0 - 2.0 * b)); wet_.set (std::min (1.0, 2.0 * b)); apart_.set (whole (outputs)); level_.set (gain (level));
        if (index == harmony || index == key || index == pitch || index == detune || index == bend) aim (false);
    }
    struct Voice { MonoVoice note; PolyShifter chord; SpliceReader bend; Way way; double level = 0.0; };
    Tracker tracker_; NearestNote nearest_; History memory_; std::array<Voice, 2> voices_; Glide dry_, wet_, apart_, level_;
    double edge_ = 0.005, in_ = 1.0, alone_ = 0.0, shake_ = 0.0, phase_ = 0.0; int mode_ = 0, wait_ = 0; bool down_ = false, two_ = false;
};
} // namespace

void addShiftPedals (Registry& r)
{
    {
        EffectInfo i;
        i.id = "pitch.lever-shifter"; i.name = "Lever Shifter"; i.category = "Pitch"; i.reference = "BOSS PS-5 Super Shifter"; i.method = Method::behavioural;
        i.note = "After the published controls: five modes, Balance, Pitch, Key and one knob for time or speed. The voice is read out of a short memory, bent to 11 kHz, as a pedal of its time would do it; how the original does it is not published. "
                 "In Harmonist, Pitch counts as an interval of the major key. T. Arm and Flutter answer Pedal and move the guitar itself. The reach of Detune, the times and the shape of the flutter are ours. Level is an addition.";
        i.params = { knob ("balance", "Balance", Unit::none, 0.0f, 10.0f, 5.0f), knob ("shift", "Pitch", Unit::semitones, -24.0f, 24.0f, 12.0f), pick ("key", "Key", kKeys, 0), knob ("time", "D. Time / Speed", Unit::none, 0.0f, 10.0f, 4.0f),
                     pick ("mode", "Mode", { "Pitch Shifter", "Detune", "Harmonist", "T. Arm", "Flutter" }, 0), toggle ("press", "Pedal", false), knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f) };
        addBlock<LeverShifter> (r, i);
    }
    {
        EffectInfo i;
        i.id = "pitch.four-hands"; i.name = "Four Hands"; i.category = "Pitch"; i.reference = "BOSS PS-6 Harmonist"; i.method = Method::behavioural;
        i.note = "All five modes with the intervals, cents and octaves of the owner's manual, and its outputs: one voice left and the guitar right, or a voice on each side. The pedal has one Shift knob with four scales; here each scale is a control of its own, and so are Rise and Fall Time. "
                 "S-Bend answers Pedal. How the original makes its voices is not published: ours follow the note for harmonies and the partials of a chord for the rest, which costs 11 ms. Outputs and Level are additions.";
        i.params = { knob ("balance", "Balance", Unit::none, 0.0f, 10.0f, 5.0f),
                     pick ("harmony", "Shift: Harmony", { "+1 & -1 oct", "-4th & -6th", "-1 oct", "-6th", "-3rd", "3rd", "5th", "6th", "+1 oct", "3rd & 5th", "3rd & -4th" }, 5), pick ("key", "Key", { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }, 9),
                     pick ("mode", "Mode", { "Major", "Minor", "Pitch Shifter", "Detune", "S-Bend" }, 1),
                     pick ("pitch", "Shift: Pitch", { "+7 & -5", "-24", "-12", "-7", "-5", "+3", "+5", "+7", "+12", "+24", "+12 & -5" }, 8), pick ("detune", "Shift: Detune", { "+15 & -15", "-20", "-15", "-10", "-5", "+5", "+10", "+15", "+20", "+5 & -5", "+10 & -10" }, 10),
                     pick ("bend", "Shift: S-Bend", { "+2 semitones", "-3 oct", "-2 oct, vibrato", "-2 oct", "-1 oct", "+1 oct", "+2 oct", "+3 oct", "+4 oct", "+2 oct, vibrato", "+2 & -2 oct" }, 5), toggle ("press", "Pedal", false),
                     knob ("rise", "Rise Time", Unit::milliseconds, 0.0f, 3000.0f, 250.0f, 0.35f, true), knob ("fall", "Fall Time", Unit::milliseconds, 0.0f, 3000.0f, 250.0f, 0.35f, true), pick ("outputs", "Outputs", { "Mono", "A and B" }, 0), knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f) };
        addBlock<FourHands> (r, i);
    }
}
} // namespace mr::pitch
