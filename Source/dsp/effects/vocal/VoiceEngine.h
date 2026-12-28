#pragma once
// The engine behind True Note, Chord Voices, Shadow Take, Register Shift and Side
// Stage. It finds the note of one singer or one string, marks its pulses, and lets
// any number of voices repeat short pieces of the sound around those marks at
// another distance: that changes the pitch and leaves the formants where they are.
//
//   History      the last fraction of a second of sound
//   PitchTracker period of the note, with the moment it belongs to
//   PulseMarks   positions one period apart, on the pulses of the vocal cords
//   NoteFollower slow pitch, note of the scale, how long it has been held
//   Listener     the four above together: one for a whole block
//   GrainVoice   one voice reading from a History
//
// Time is counted in samples since reset(), never in blocks. Positions are samples
// as well, with a fraction.

#include "VocalDsp.h"

namespace mr::vocal
{
// --- ranges ----------------------------------------------------------------------------
// Lowest frequency that is followed, half a semitone below E3, A2, D2 and B0.
inline constexpr std::array<double, 4> kLowestHz { 160.0, 106.0, 71.0, 30.0 };
inline constexpr double kHighestHz = 1400.0;

inline int longestPeriod (double fs, int range) noexcept { return (int) std::ceil (fs / kLowestHz[(size_t) std::clamp (range, 0, 3)]); }
// Shortest distance between input and voice: one longest period and room for the interpolation.
inline int voiceDelay (double fs, int range) noexcept    { return longestPeriod (fs, range) + 4; }

inline ParamSpec rangeParam()
{
    return choiceParam ("range", "Range", { "High voice (E3 up)", "Mid voice (A2 up)", "Low voice, guitar (D2 up)", "Bass (B0 up)" }, 2);
}

// --- keys and scales ---------------------------------------------------------------------
struct Scale
{
    const char* name;
    int size;
    std::array<int, 12> step;               // semitones above the key

    // Cents, MIDI note 69 being 6900. The note of this scale nearest to `cents`.
    double nearest (double cents, int key) const noexcept;
    // The note `steps` places further up in the scale. `note` has to be a note of it.
    double move (double note, int key, int steps) const noexcept;
};
enum ScaleId { major, minor, harmonicMinor, melodicMinor, dorian, phrygian, lydian, mixolydian, majorPentatonic, minorPentatonic, blues, chromatic, numScales };
const Scale& scaleOf (int id) noexcept;
ParamSpec keyParam (std::string id, std::string name, int def);

// Nothing below -600 dB leaves a block: such numbers would only slow the processor down.
inline double audible (double x) noexcept          { return std::abs (x) > 1.0e-30 ? x : 0.0; }
inline double ratioOfCents (double cents) noexcept { return std::exp2 (cents / 1200.0); }
inline double equalPower (double place) noexcept   { return std::cos (0.25 * kPi * (1.0 + std::clamp (place, -1.0, 1.0))); } // left side; right side: -place

// --- sound -----------------------------------------------------------------------------------
class History
{
public:
    void prepare (int samples) { size_t n = 64; while ((int) n < samples + 8) n <<= 1; data_.assign (2 * n, 0.0f); size_ = n; reset(); }
    void reset() noexcept      { std::fill (data_.begin(), data_.end(), 0.0f); newest_ = (int64_t) size_; } // so that every position is positive
    void push (double x) noexcept
    {
        const float v = std::abs (x) < 1.0e6 ? (float) x : 0.0f; // the running sums would keep a NaN for ever
        const size_t i = (size_t) ++newest_ & (size_ - 1);
        data_[i] = data_[i + size_] = v;
    }
    int64_t newest() const noexcept { return newest_; }
    int     size() const noexcept   { return (int) size_; }
    // p[-k] is the sample k before the one at `position`, for k < size().
    const float* at (int64_t position) const noexcept { return data_.data() + size_ + ((size_t) position & (size_ - 1)); }
    double sample (int64_t position) const noexcept   { return data_[(size_t) position & (size_ - 1)]; }
    // Four points, third order. A whole position gives the sample itself.
    double read (double position) const noexcept
    {
        const double p = std::clamp (position, (double) (newest_ - (int64_t) size_ + 3), (double) (newest_ - 2));
        const int64_t i = (int64_t) p;
        const double f = p - (double) i;
        const float* x = data_.data() + ((size_t) (i - 1) & (size_ - 1));
        const double a = x[0], b = x[1], c = x[2], d = x[3];
        const double c1 = 0.5 * (c - a), c2 = a - 2.5 * b + 2.0 * c - 0.5 * d, c3 = 0.5 * (d - a) + 1.5 * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }

private:
    std::vector<float> data_ = std::vector<float> (128, 0.0f); // twice, so that a stretch is never cut in two
    size_t size_ = 64;
    int64_t newest_ = 64;
};

// --- pitch -------------------------------------------------------------------------------------
class PitchTracker
{
public:
    struct Estimate
    {
        double position = 0.0;              // middle of the sound it was made from
        double period = 0.0;                // samples; the last known one when there is no note
        double clarity = 0.0;               // 1: perfectly periodic
        bool note = false;
    };

    void prepare (double sampleRate);       // for every range
    void setRange (int range) noexcept;     // forgets everything
    void reset() noexcept;
    // Once per sample, after the sound got it. True when there is a new estimate.
    bool push (const History& sound) noexcept;

    const Estimate& latest() const noexcept { return list_[(size_t) (count_ - 1) & kMask]; }
    // The estimate that belongs to a position, between two of the same note in proportion.
    Estimate at (double position) const noexcept;

    int    hop() const noexcept     { return hop_; }        // samples between two estimates
    int    longest() const noexcept { return longest_; }

private:
    static constexpr int kMask = 1023;
    void estimate (const History& sound) noexcept;
    double rightOctave (const double* coarse, double lag, double height, int first) const noexcept; // in coarse samples
    double oddLines (const double* coarse, double period) const noexcept;
    double refine (const History& sound, double guess, double& clarity) const noexcept;

    double fs_ = 48000.0;
    int divide_ = 4, longest_ = 677, hop_ = 85, window_ = 170, shortest_ = 7; // the last two in coarse samples
    int phase_ = 0, untilNext_ = 85, refresh_ = 0;
    std::array<dsp::Biquad, 2> low_;
    std::vector<double> coarse_, sum_, match_; // coarse sound, newest first; products per lag; similarity per lag
    size_t coarseSize_ = 0, coarseAt_ = 0;
    std::array<Estimate, kMask + 1> list_ {};
    int64_t count_ = 1;
    bool holding_ = false;
};

// --- pulses ---------------------------------------------------------------------------------------
class PulseMarks
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept { count_ = 0; checked_ = -1; period_ = 0.005 * fs_; seeded_ = false; }
    double nearest (double position, const History&, const PitchTracker&) noexcept;
    double after (double mark, const History&, const PitchTracker&) noexcept;

private:
    static constexpr int kMask = 1023;
    double  mark (int64_t i) const noexcept { return list_[(size_t) i & kMask]; }
    void    extend (const History&, const PitchTracker&) noexcept;
    int64_t firstFrom (double position) const noexcept; // count_ when there is none

    double fs_ = 48000.0, period_ = 240.0;
    std::array<double, kMask + 1> list_ {};
    int64_t count_ = 0, checked_ = -1;
    bool seeded_ = false;
};

// --- notes -----------------------------------------------------------------------------------------
struct NoteInfo
{
    double pitch = 6900.0;                  // cents, MIDI note 69 = 6900
    double slow = 6900.0;                   // without the vibrato
    double target = 6900.0;                 // the note of the scale
    double held = 0.0;                      // seconds since the note began
    bool note = false;
    bool fresh = false;                     // first estimate of a note
    bool afterPause = false;                // and there was no pitch before it
};

class NoteFollower
{
public:
    void prepare (double sampleRate, int hop) noexcept;
    void reset() noexcept;
    void setScale (const Scale& scale, int key, double reference) noexcept { scale_ = &scale; key_ = key; reference_ = reference; again_ = true; }
    // Once per estimate, with the one that belongs to `position`. Positions are one hop apart.
    const NoteInfo& push (const PitchTracker::Estimate&, double position) noexcept;
    const NoteInfo& latest() const noexcept { return now_; }
    const NoteInfo& at (double position) const noexcept;

private:
    static constexpr int kMask = 1023;
    void calm() noexcept;
    void watchVibrato (double away) noexcept;

    double fs_ = 48000.0, reference_ = 440.0, far_ = 0.0, gap_ = 1.0, position_ = 0.0;
    int hop_ = 85, key_ = 0;
    int window_ = 101, cycle_ = 101, since_ = 0;   // estimates: length of the mean, where it goes, since the vibrato last rose through it
    double swing_ = 0.0, top_ = 0.0;               // cents: how far the last cycle went, and this one so far
    bool low_ = false, rose_ = false;              // below the mean; it has risen through it in this note
    int64_t pushed_ = 0, begin_ = 0, entries_ = 0; // pitches of all notes; first of this note; results
    const Scale* scale_ = &scaleOf (chromatic);
    bool again_ = false;
    NoteInfo now_;
    std::array<double, kMask + 1> pitches_ {};
    std::array<NoteInfo, kMask + 1> list_ {};
};

// What all voices of a block have in common.
class Listener
{
public:
    // `reach`: how much further back than the shortest distance a voice may read.
    void prepare (double sampleRate, double reachSeconds);
    void setRange (int range) noexcept;
    void reset() noexcept;
    // True when notes.latest() is new.
    bool push (double mono) noexcept
    {
        sound.push (mono);
        if (! tracker.push (sound)) return false;
        const double position = (double) (sound.newest() - delay_);
        notes.push (tracker.at (position), position);
        return true;
    }
    int delay() const noexcept { return delay_; }

    History sound;
    PitchTracker tracker;
    PulseMarks marks;
    NoteFollower notes;

private:
    double fs_ = 48000.0;
    int delay_ = 681;
};

// --- one voice ---------------------------------------------------------------------------------------
// Falling half of a raised cosine, 1 at 0 and 0 at 1.
double fallCurve (double x) noexcept;

class GrainVoice
{
public:
    struct Shape
    {
        double ratio = 1.0;                 // pitch
        double formant = 1.0;               // reading speed on a note: moves the formants
        double plain = 1.0;                 // reading speed of sound without a pitch
    };

    void reset (const Listener& in, double distance) noexcept
    {
        const double t = (double) in.sound.newest();
        now_ = next_ = { t, t - distance, 1.0, 1.0 };
        span_ = perSpan_ = 1.0; fall_ = 1.0; rise_ = 0.0;
        period_ = 0.0; pitched_ = false; placed_ = joined_ = true;
    }

    // Once per sample, after the listener got it. distance (t) is how far behind the
    // input the voice shall be at time t, shape (t, position) how it shall sound then.
    template <typename Distance, typename ShapeOf>
    void advance (Listener& in, double fs, Distance&& distance, ShapeOf&& shape) noexcept
    {
        const double t = (double) in.sound.newest();
        if (t >= next_.out) { now_ = next_; begin (in, fs, distance, shape); }
        if (! placed_ && t + 1.0 > next_.out - span_) place (in, distance);

        const double u = (t - now_.out) * perSpan_;
        fall_ = u < 1.0 ? fallCurve (u) : 0.0;
        // Where both halves have the same length they add up to exactly 1.
        rise_ = joined_ ? 1.0 - fall_ : (next_.out - t < span_ ? fallCurve ((next_.out - t) * perSpan_) : 0.0);
        fall_ *= now_.gain; rise_ *= next_.gain;
    }

    double read (const History& h) const noexcept
    {
        const double t = (double) h.newest();
        double y = 0.0;
        if (fall_ != 0.0) y += fall_ * h.read (now_.in + now_.speed * (t - now_.out));
        if (rise_ != 0.0) y += rise_ * h.read (next_.in + next_.speed * (t - next_.out));
        return y;
    }

    double distance() const noexcept { return now_.out - now_.in; }
    bool   pitched() const noexcept  { return pitched_; }

private:
    struct Grain { double out = 0.0, in = 0.0, speed = 1.0, gain = 1.0; }; // where it is played, where it comes from

    template <typename Distance, typename ShapeOf>
    void begin (Listener& in, double fs, Distance&& distance, ShapeOf&& shape) noexcept
    {
        const double t = now_.out, d = distance (t), position = t - d;
        const auto e = in.tracker.at (position);
        const Shape s = shape (t, position);
        if (e.note && pitched_)
        {
            const double mark = in.marks.nearest (position, in.sound, in.tracker);
            const double step = std::clamp (in.marks.after (mark, in.sound, in.tracker) - mark, 0.5 * e.period, 2.0 * e.period);
            // The mark lies up to half a period beside the position, where a vibrato has another
            // pitch. Without this the voice would follow it in small steps.
            const double off = in.tracker.at (position + 0.5 * step).period - in.tracker.at (mark + 0.5 * step).period;
            const double beside = std::abs (off) < 0.1 * step ? off : 0.0;
            next_ = { t + std::max ((step + beside) / s.ratio, 4.0), 0.0, s.formant, std::sqrt (std::max (1.0, 1.0 / s.ratio)) };
            span_ = std::min (step, next_.out - t);
            period_ = step;
            placed_ = false;                // decided as late as possible, when more pulses are known
        }
        else if (e.note)
        {
            // A note is entered on one of its marks: from here on ratio 1 is a pure delay.
            double mark = in.marks.nearest (position + e.period, in.sound, in.tracker);
            if (mark - position < 0.4 * e.period) mark = in.marks.after (mark, in.sound, in.tracker);
            next_ = { mark + d, mark, s.formant, std::sqrt (std::max (1.0, 1.0 / s.ratio)) };
            if (next_.out - t < 4.0 || next_.out - t > 3.0 * e.period) next_ = { t + e.period, t + e.period - d, s.formant, next_.gain };
            span_ = next_.out - t;
            period_ = e.period;
            placed_ = true;
            keepBehind();
        }
        else
        {
            const double step = std::min (period_ > 0.0 ? period_ : 0.005 * fs, 0.012 * fs);
            next_ = { t + step, 0.0, s.plain, 1.0 };
            next_.in = next_.out - distance (next_.out);
            span_ = step;
            placed_ = true;
            keepBehind();
        }
        joined_ = span_ == next_.out - t;
        perSpan_ = 1.0 / span_;
        pitched_ = e.note;
    }

    template <typename Distance>
    void place (Listener& in, Distance&& distance) noexcept
    {
        next_.in = in.marks.nearest (next_.out - distance (next_.out), in.sound, in.tracker);
        placed_ = true;
        keepBehind();
    }

    // Nothing may be read that has not arrived.
    void keepBehind() noexcept
    {
        const double step = std::max (period_ > 0.0 ? period_ : span_, 8.0), room = std::abs (next_.speed - 1.0) * std::max (span_, step) + 3.0;
        while (next_.out - next_.in < room) next_.in -= step;
    }

    Grain now_, next_;
    double span_ = 1.0, perSpan_ = 1.0, fall_ = 1.0, rise_ = 0.0, period_ = 0.0;
    bool pitched_ = false, placed_ = true, joined_ = true;
};

// --- helpers of the voices ------------------------------------------------------------------------------
// Gain that makes a voice as loud as the sound it was made from.
class LevelMatch
{
public:
    // `most` is the largest factor, and its inverse the smallest.
    void prepare (double fs, double ms = 60.0, double most = 2.0) noexcept { c_ = onePole (ms, fs); most_ = most; reset(); }
    void reset() noexcept             { source_ = voice_ = 1.0e-10; }
    double process (double sourcePower, double voicePower) noexcept
    {
        source_ += c_ * (sourcePower + 1.0e-10 - source_);  // -100 dBFS, so that silence stays silent
        voice_  += c_ * (voicePower + 1.0e-10 - voice_);
        return std::clamp (std::sqrt (source_ / voice_), 1.0 / most_, most_);
    }

private:
    double c_ = 1.0, most_ = 2.0, source_ = 1.0e-10, voice_ = 1.0e-10;
};

// Moving the formants of a sound with few harmonics can leave an offset that was not
// there before. This takes off what a voice has below 3 Hz more than its source, and
// nothing at all from a voice that is a copy of it.
class OffsetGuard
{
public:
    void prepare (double fs) noexcept { c_ = 1.0 - std::exp (-2.0 * kPi * 3.0 / fs); fall_ = std::exp (-1000.0 / (5.0 * fs)); reset(); }
    void reset() noexcept             { first_ = second_ = near_ = 0.0; }
    double process (double voice, double source) noexcept
    {
        first_ += c_ * (voice - source - first_);
        second_ += c_ * (first_ - second_);
        // An offset larger than the sound belongs to a sound that has just stopped. Left
        // alone it would go on for a third of a second.
        near_ = std::max (std::abs (voice) + std::abs (source), near_ * fall_);
        if (near_ < 0.5 * std::abs (second_)) { first_ *= fall_; second_ *= fall_; }
        if (std::abs (second_) < 1.0e-20) second_ = 0.0;
        return voice - second_;
    }

private:
    double c_ = 0.0, fall_ = 0.0, first_ = 0.0, second_ = 0.0, near_ = 0.0;
};

// A distance that moves on three slow sines. Every sine has the same share of the
// pitch deviation, so the slope is `cents` rms in total.
class Wander
{
public:
    void set (double fs, double cents, double rate, int seed) noexcept
    {
        constexpr double hz[3] { 0.23, 0.41, 0.67 }, start[3] { 0.10, 0.45, 0.80 };
        reach_ = 0.0;
        for (size_t i = 0; i < 3; ++i)
        {
            const double w = 2.0 * kPi * hz[i] * rate / fs;
            w_[i] = w;
            a_[i] = cents * std::sqrt (2.0 / 3.0) * std::log (2.0) / 1200.0 / w;
            p_[i] = 2.0 * kPi * (start[i] + seed * (0.381966 + 0.1459 * (double) i));
            reach_ += a_[i];
        }
    }
    double reach() const noexcept { return reach_; }     // samples; offset() stays within plus and minus this
    double offset (double t) const noexcept { double s = 0.0; for (size_t i = 0; i < 3; ++i) s += a_[i] * std::sin (w_[i] * t + p_[i]); return s; }
    double slope (double t) const noexcept  { double s = 0.0; for (size_t i = 0; i < 3; ++i) s += a_[i] * w_[i] * std::cos (w_[i] * t + p_[i]); return s; }

private:
    std::array<double, 3> a_ {}, w_ {}, p_ {};
    double reach_ = 0.0;
};

// The singer's own sound beside the voices: straight through, or waiting for them.
// Another delay is reached by a crossfade.
class LeadPath
{
public:
    void prepare (double fs, int longestDelay) { for (auto& s : side_) s.prepare (longestDelay + 4); step_ = 100.0 / fs; reset(); }
    void set (int delay) noexcept { wanted_ = delay; }
    void reset() noexcept         { for (auto& s : side_) s.reset(); from_ = to_ = wanted_; place_ = 1.0; }
    void process (double& l, double& r) noexcept
    {
        if (place_ >= 1.0 && wanted_ != to_) { from_ = to_; to_ = wanted_; place_ = 0.0; }
        if (place_ < 1.0 && (place_ += step_) >= 1.0) from_ = to_;
        double* const x[2] { &l, &r };
        for (size_t s = 0; s < 2; ++s)
        {
            side_[s].push (*x[s]);
            const int64_t n = side_[s].newest();
            const double b = side_[s].sample (n - to_);
            if (from_ == to_) { *x[s] = b; continue; }
            const double a = side_[s].sample (n - from_);
            *x[s] = a + place_ * (b - a);
        }
    }

private:
    std::array<History, 2> side_;
    double step_ = 1.0, place_ = 1.0;
    int from_ = 0, to_ = 0, wanted_ = 0;
};
} // namespace mr::vocal
