// A loop that is cut into slices and played back in another order, direction,
// pitch and rhythm. One switch runs it:
//
//   empty      press: record
//   recording  press: close the loop and play
//   playing    press: another sequence. Twice within 300 ms: stop
//   stopped    press: play again
//   playing or stopped    hold for one second: erase
//
// A press that starts or ends a recording never erases, however long it lasts.
// The loop is the block's own and is gone when the block is removed.
#include "UtilityDsp.h"

namespace mr::utility
{
namespace
{
constexpr double kMonoSeconds = 60.0;       // half of it in stereo
constexpr int kMostSteps = 32;

// The recording. It stays mono, with twice the time, as long as both sides are
// the same. Where they begin to differ the right side gets the second half of the
// memory; everything before that place is still read from the left. The first
// frames may get a right side of their own again when the end runs into them.
class Tape
{
public:
    void prepare (double fs)
    {
        half_ = (int) std::lround (0.5 * kMonoSeconds * fs);
        data_.assign ((size_t) half_ * 2, 0.0f);
        clear();
    }
    void clear() noexcept        { length_ = head_ = 0; split_ = half_; stereo_ = false; }
    int  length() const noexcept { return length_; }
    bool full() const noexcept   { return length_ >= (stereo_ ? half_ : 2 * half_); }

    void record (float l, float r) noexcept
    {
        if (! stereo_ && l != r && length_ < half_) { stereo_ = true; split_ = length_; }
        put (length_++, l, r);
    }

    // Lets a sound that goes on after the end run into the beginning.
    void blend (int i, double oldPart, float l, float r) noexcept
    {
        const auto mix = [oldPart] (float old, float add) { return (float) (add + oldPart * (old - add)); };
        const float newL = mix (left (i), l), newR = mix (right (i), r);
        // The right half of the memory is free here, unless a mono recording has filled it.
        if (i == head_ && i < split_ && length_ <= half_) { ++head_; data_[(size_t) i] = newL; data_[(size_t) (half_ + i)] = newR; }
        else put (i, newL, newR);
    }

    float left (int i) const noexcept  { return data_[(size_t) i]; }
    float right (int i) const noexcept { return data_[(size_t) (apart (i) ? half_ + i : i)]; }
    // Whether `count` frames from `first` on lie in one piece on both sides, and how far
    // the right side is behind the left one there.
    bool together (int first, int count) const noexcept { return first >= split_ || (first >= head_ && first + count <= split_) || first + count <= head_ || ! (stereo_ || head_ > 0); }
    int  offset (int first) const noexcept              { return apart (first) ? half_ : 0; }
    const float* data() const noexcept { return data_.data(); }

private:
    bool apart (int i) const noexcept { return i < head_ || (stereo_ && i >= split_); }
    void put (int i, float l, float r) noexcept
    {
        if (apart (i)) { data_[(size_t) i] = l; data_[(size_t) (half_ + i)] = r; }
        else data_[(size_t) i] = l == r ? l : 0.5f * (l + r); // past the time for stereo, or in front of the split
    }

    std::vector<float> data_;
    int half_ = 0, length_ = 0;
    int head_ = 0, split_ = 0;              // the right side is stored below the first and from the second on
    bool stereo_ = false;
};

// Reads between the samples with a sinc of twelve points under a Kaiser window.
class Reader
{
public:
    void prepare()
    {
        table_.resize ((size_t) (kPhases + 1) * kTaps);
        for (int p = 0; p <= kPhases; ++p)
        {
            std::array<double, kTaps> w {};
            double sum = 0.0;
            for (int j = 0; j < kTaps; ++j)
            {
                const double d = (double) p / kPhases - (j - kBefore), u = d / (kTaps / 2);
                const double sinc = std::abs (d) < 1.0e-12 ? 1.0 : std::sin (kPi * d) / (kPi * d);
                sum += w[(size_t) j] = std::abs (u) >= 1.0 ? 0.0 : sinc * bessel (8.0 * std::sqrt (1.0 - u * u));
            }
            for (int j = 0; j < kTaps; ++j) table_[(size_t) (p * kTaps + j)] = (float) (w[(size_t) j] / sum);
        }
    }

    // Position 0 <= at < length. The loop continues at its other end.
    void read (const Tape& tape, double at, double& l, double& r) const noexcept
    {
        const int i = (int) at, length = tape.length();
        const double f = at - i;
        if (f == 0.0) { l = tape.left (i); r = tape.right (i); return; }

        const double place = f * kPhases;
        const int p = (int) place, first = i - kBefore;
        const auto part = (float) (place - p);
        const float* a = &table_[(size_t) (p * kTaps)]; const float* b = a + kTaps;
        float sumL = 0.0f, sumR = 0.0f;
        if (first >= 0 && first + kTaps <= length && tape.together (first, kTaps))
        {
            const float* x = tape.data() + first; const float* y = x + tape.offset (first);
            for (int j = 0; j < kTaps; ++j) { const float w = a[j] + part * (b[j] - a[j]); sumL += w * x[j]; sumR += w * y[j]; }
        }
        else for (int j = 0; j < kTaps; ++j)
        {
            const float w = a[j] + part * (b[j] - a[j]);
            int k = first + j;
            while (k < 0) k += length;
            while (k >= length) k -= length;
            sumL += w * tape.left (k); sumR += w * tape.right (k);
        }
        l = sumL; r = sumR;
    }

private:
    static constexpr int kTaps = 12, kBefore = 5, kPhases = 512;
    static double bessel (double x) noexcept // modified, first kind, order zero
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 40; ++k) { term *= 0.25 * x * x / ((double) k * k); sum += term; }
        return sum;
    }
    std::vector<float> table_;
};

// One stretch of the loop being played, with a fade at each end.
class Grain
{
public:
    void start (double position, double step, int fade, bool straight) noexcept
    {
        at_ = position; step_ = step;
        in_ = 0; inLength_ = fade; straightIn_ = straight;
        level_ = 1.0; leaving_ = false; active_ = true;
        if (fast()) { downL_.reset(); downR_.reset(); }
    }
    void leave (int fade, bool straight) noexcept
    {
        if (! active_) return;
        if (leaving_)
        {
            if (outLength_ - out_ <= fade) return; // sooner gone as it is
            level_ *= fadeOut();                   // goes on from where it was
        }
        out_ = 0; outLength_ = fade; straightOut_ = straight; leaving_ = true;
    }
    void stop() noexcept           { active_ = false; }
    bool active() const noexcept   { return active_; }
    bool leaving() const noexcept  { return leaving_; }
    bool goesOnAt (double position, double step) const noexcept { return active_ && ! leaving_ && step == step_ && ! fast() && std::abs (position - at_) < 1.0e-6; }

    void render (const Tape& tape, const Reader& reader, double& l, double& r) noexcept
    {
        double gain = level_;
        if (in_ < inLength_) { const double t = (double) in_++ / inLength_; gain *= straightIn_ ? t : std::sin (0.5 * kPi * t); }
        if (leaving_)
        {
            if (out_ >= outLength_) { active_ = false; return; }
            gain *= fadeOut();
            ++out_;
        }
        double a = 0.0, b = 0.0;
        reader.read (tape, at_, a, b);
        if (fast())
        {
            // At twice the rate, so that what ends up above the audible range can be
            // filtered off instead of folding back.
            double a2 = 0.0, b2 = 0.0;
            reader.read (tape, wrapped (at_ + 0.5 * step_, tape.length()), a2, b2);
            a = downL_.down (a, a2);
            b = downR_.down (b, b2);
        }
        at_ = wrapped (at_ + step_, tape.length());
        l += gain * a;
        r += gain * b;
    }

private:
    bool fast() const noexcept { return std::abs (step_) > 1.0; }
    double fadeOut() const noexcept { const double t = (double) out_ / outLength_; return straightOut_ ? 1.0 - t : std::cos (0.5 * kPi * t); }
    static double wrapped (double at, int length) noexcept
    {
        while (at >= length) at -= length;
        while (at < 0.0) at += length;
        return at;
    }

    double at_ = 0.0, step_ = 1.0;          // frames; negative steps play backwards
    double level_ = 1.0;
    int in_ = 0, inLength_ = 0, out_ = 0, outLength_ = 0;
    bool straightIn_ = false, straightOut_ = false, leaving_ = false, active_ = false;
    dsp::HalfBand<12> downL_ { 0.02 }, downR_ { 0.02 };
};

class SliceCarousel : public ParamBlock
{
public:
    enum Param { button, slices, shuffle, pitch, reverse, repeat, length, interval1, interval2, smoothing, drift, playback, lowCut, highCut };
    enum class State { empty, recording, playing, stopped };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        tape_.prepare (fs);
        reader_.prepare();
        gain_.prepare (fs, 10.0);
        low_.prepare (fs); high_.prepare (fs);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        state_ = State::empty;
        tape_.clear();
        for (auto& g : grains_) g.stop();
        gain_.snap(); low_.snap(); high_.snap();
        noise_ = dsp::Noise (kSeed);
        presses_ = 0; holding_ = false; sincePress_ = kLongAgo; heldFor_ = 0;
        seam_ = ring_ = step_ = stepLeft_ = grainLeft_ = 0;
        report();
    }

    void process (Block& b) noexcept override
    {
        for (; presses_ > 0; --presses_) press();
        const int hold = samples (1.0), seam = samples (kSeamSeconds), rest = samples (kRestSeconds);
        for (int i = 0; i < b.numSamples; ++i)
        {
            const float inL = b.left[i], inR = b.right[i];
            if (holding_ && ++heldFor_ >= hold) { holding_ = false; erase(); }
            if (sincePress_ < kLongAgo) ++sincePress_;

            if (seam_ > 0) { tape_.blend (seam - seam_, (seam - seam_ + 0.5) / seam, inL, inR); --seam_; }
            if (state_ == State::playing) schedule();
            else if (state_ == State::recording)
            {
                tape_.record (inL, inR);
                if (tape_.full()) close();
                continue;                   // what still fades out would read what is being written
            }

            double l = 0.0, r = 0.0;
            for (auto& g : grains_) if (g.active()) { g.render (tape_, reader_, l, r); ring_ = rest; }
            const double gain = gain_.next();
            if (ring_ == 0) continue;
            low_.process (l, r);
            high_.process (l, r);
            if (--ring_ == 0) { low_.snap(); high_.snap(); }
            b.left[i] = (float) (inL + gain * l);
            b.right[i] = (float) (inR + gain * r);
        }
        report();
    }

    // A playing loop has no end of its own, but it is not a tail either: after a change of
    // rig nobody could stop it any more. It ends there, as on the original. What is left
    // is the ringing of the two filters.
    double tailSeconds() const noexcept override { return ring_ > 0 ? kRestSeconds : 0.0; }

    int numReadouts() const noexcept override { return 3; }
    const char* readoutName (int i) const noexcept override
    {
        static constexpr const char* names[] { "State (0 empty, 1 recording, 2 playing, 3 stopped)", "Loop s", "Step" };
        return names[std::clamp (i, 0, 2)];
    }
    float readout (int i) const noexcept override { return shown_[(size_t) std::clamp (i, 0, 2)].load (std::memory_order_relaxed); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case button:
                if (isOn (button)) presses_ = std::min (presses_ + 1, 8);
                holding_ = false;           // press() decides whether this one can erase
                break;
            case playback: gain_.set (dsp::dbToGain (value (playback))); break;
            case lowCut:   low_.set (value (lowCut), ! atMin (lowCut)); break;
            case highCut:  high_.set (value (highCut), ! atMax (highCut)); break;
            default:       break;           // read when the next step starts
        }
    }

private:
    static constexpr uint32_t kSeed = 0x2545F491u;
    static constexpr int kLongAgo = 1 << 30;
    static constexpr double kShortestFade = 0.002, kSeamSeconds = 0.005, kStopSeconds = 0.010, kRestSeconds = 0.2;
    static constexpr double kShortestLoop = 0.050, kShortestSlice = 0.008;

    // What a step will be is settled by six numbers from 0 to 1. The dials are held
    // against them when the step begins: turning one is heard at once, and still
    // nothing changes from pass to pass while the dials rest.
    struct Draw { double repeat, shuffle, slice, pitch, interval, reverse; };

    int samples (double seconds) const noexcept { return (int) std::lround (seconds * fs_); }
    double share (int index) const noexcept { return 0.01 * value (index); }
    double random() noexcept { return 0.5 * (noise_.next() + 1.0); }
    void draw (Draw& d) noexcept { d.repeat = random(); d.shuffle = random(); d.slice = random(); d.pitch = random(); d.interval = random(); d.reverse = random(); }
    void drawAll() noexcept { for (auto& d : draws_) draw (d); }

    // --- the switch ----------------------------------------------------------
    void press() noexcept
    {
        const bool twice = sincePress_ <= samples (0.3);
        sincePress_ = 0;
        heldFor_ = 0;
        holding_ = isOn (button) && presses_ == 1 && (state_ == State::playing || state_ == State::stopped);
        switch (state_)
        {
            case State::empty:
                for (auto& g : grains_) g.stop();
                tape_.clear(); ring_ = seam_ = 0;
                state_ = State::recording;
                break;
            case State::recording: close(); break;
            case State::playing:
                if (twice) { state_ = State::stopped; fadeAll(); }
                else drawAll();             // from the next step on
                break;
            case State::stopped: play(); break;
        }
    }

    void close() noexcept
    {
        if (tape_.length() < samples (kShortestLoop)) { state_ = State::empty; tape_.clear(); return; } // a slip of the foot
        noise_ = dsp::Noise (kSeed ^ (uint32_t) tape_.length() * 2654435761u);
        seam_ = samples (kSeamSeconds);
        drawAll();
        play();
    }

    void play() noexcept
    {
        state_ = State::playing;
        fadeAll();
        step_ = -1; stepLeft_ = 0;
    }

    void erase() noexcept
    {
        fadeAll();
        state_ = State::empty;
        seam_ = 0;
    }

    void fadeAll() noexcept { for (auto& g : grains_) g.leave (samples (kStopSeconds), true); }

    // --- the sequence ----------------------------------------------------------
    int sliceCount() const noexcept { return std::clamp (tape_.length() / samples (kShortestSlice), 1, (int) std::lround (value (slices))); }
    int sliceStart (int i, int count) const noexcept { return (int) ((int64_t) tape_.length() * i / count); }

    void schedule() noexcept
    {
        if (stepLeft_ == 0) nextStep();
        else if (grainLeft_ == 0 && stepLeft_ > samples (kShortestFade)) startGrain (std::min (grainLength_, stepLeft_)); // a fast slice starts over
        --stepLeft_;
        --grainLeft_;
    }

    void nextStep() noexcept
    {
        if (++step_ >= (int) std::lround (value (length)))
        {
            step_ = 0;
            for (auto& d : draws_) if (random() < share (drift)) draw (d);
        }
        int from = step_;
        while (from > 0 && draws_[(size_t) from].repeat < share (repeat)) --from;
        const Draw& d = draws_[(size_t) from];

        const int count = sliceCount(), own = step_ % count;
        const int slice = d.shuffle < share (shuffle) ? std::min (count - 1, (int) (d.slice * count)) : from % count;
        const int start = sliceStart (slice, count), end = sliceStart (slice + 1, count);
        const double tones = d.pitch < share (pitch) ? std::round (value (d.interval < 0.5 ? interval1 : interval2)) : 0.0;
        const double speed = tones == 0.0 ? 1.0 : std::exp2 (tones / 12.0);
        const bool backwards = d.reverse < share (reverse);

        stepLeft_ = sliceStart (own + 1, count) - sliceStart (own, count);
        grainStart_ = backwards ? end - 1 : start;
        grainStep_ = backwards ? -speed : speed;
        grainLength_ = speed > 1.0 ? (int) std::ceil ((end - start) / speed) : kLongAgo;
        startGrain (std::min (grainLength_, stepLeft_));
    }

    // `span` is how long the grain will sound before something else follows.
    void startGrain (int span) noexcept
    {
        Grain* next = nullptr; bool first = true, straight = false;
        for (auto& g : grains_)
        {
            if (! g.active()) { next = &g; continue; }
            if (! g.leaving()) { first = false; straight = g.goesOnAt (grainStart_, grainStep_); }
        }
        // Straight fades of the same samples add up to the samples themselves. Other
        // neighbours have nothing in common, so their powers have to add up.
        const int shortest = samples (kShortestFade);
        const int fade = first ? shortest : std::min (std::max (shortest, (int) (0.5 * share (smoothing) * span)), span);
        for (auto& g : grains_) if (! g.leaving()) g.leave (fade, straight);
        if (next == nullptr) next = &grains_[0];
        next->start (grainStart_, grainStep_, fade, straight || first);
        grainLeft_ = grainLength_;
    }

    void report() noexcept
    {
        shown_[0].store ((float) state_, std::memory_order_relaxed);
        shown_[1].store (state_ == State::empty ? 0.0f : (float) (tape_.length() / fs_), std::memory_order_relaxed);
        shown_[2].store (state_ == State::playing ? (float) (step_ + 1) : 0.0f, std::memory_order_relaxed);
    }

    double fs_ = 48000.0;
    Tape tape_;
    Reader reader_;
    std::array<Grain, 4> grains_;
    std::array<Draw, kMostSteps> draws_ {};
    dsp::Noise noise_ { kSeed };
    Glide gain_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };

    State state_ = State::empty;
    int presses_ = 0, sincePress_ = kLongAgo, heldFor_ = 0;
    bool holding_ = false;
    int seam_ = 0, ring_ = 0;               // samples left of the blend at the loop's start, and of the filters
    int step_ = 0, stepLeft_ = 0, grainLeft_ = 0;
    int grainLength_ = 0;
    double grainStart_ = 0.0, grainStep_ = 1.0;
    std::array<std::atomic<float>, 3> shown_ {};
};
} // namespace

void addSliceCarousel (Registry& r)
{
    EffectInfo i;
    i.id = "utility.shuffle-loop";
    i.name = "Slice Carousel";
    i.reference = "Line 6 HX Shuffling Looper";
    i.method = Method::behavioural;
    i.note = "Press Switch to record, to close the loop, and for a new sequence; twice to stop; hold it for a second to erase, "
             "so bind it to a momentary switch. "
             "Holds 60 s in mono or 30 s in stereo, until the block is removed. Follows the published functions of the original; "
             "how sequences are drawn and slices are joined is our own.";
    i.params = {
        dial ("switch", "Switch", Unit::onOff, 0.0f, 1.0f, 0.0f),
        dial ("slices", "Slices", Unit::none, 1.0f, 32.0f, 8.0f),
        dial ("shuffle", "Shuffle", Unit::percent, 0.0f, 100.0f, 50.0f),
        dial ("pitch", "Pitch", Unit::percent, 0.0f, 100.0f, 10.0f),
        dial ("reverse", "Reverse", Unit::percent, 0.0f, 100.0f, 15.0f),
        dial ("repeat", "Repeat", Unit::percent, 0.0f, 100.0f, 10.0f),
        dial ("length", "Length", Unit::none, 1.0f, 32.0f, 8.0f),
        dial ("interval1", "Interval 1", Unit::semitones, -12.0f, 12.0f, -12.0f),
        dial ("interval2", "Interval 2", Unit::semitones, -12.0f, 12.0f, 12.0f),
        dial ("smoothing", "Smoothing", Unit::percent, 0.0f, 100.0f, 10.0f),
        dial ("drift", "Drift", Unit::percent, 0.0f, 100.0f, 0.0f),
        dial ("playback", "Playback", Unit::decibel, -60.0f, 6.0f, 0.0f),
        dial ("lowCut", "Low Cut", Unit::hertz, 20.0f, 1000.0f, 20.0f, 0.4f),
        dial ("highCut", "High Cut", Unit::hertz, 1000.0f, 20000.0f, 20000.0f, 0.4f),
    };
    addBlock<SliceCarousel> (r, i);
}
} // namespace mr::utility
