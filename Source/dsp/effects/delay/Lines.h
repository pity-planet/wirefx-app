#pragma once
// Delay memory of this family. The core's four-point read loses treble on every
// pass; these lines read between samples with a 32-point kernel instead, and at
// whole samples they return what was written.

#include "EchoBlock.h"

namespace mr::delay
{
// Windowed sine kernels at 512 places between two samples.
template <int Points>
class Kernel
{
public:
    static constexpr int kPoints = Points, kPlaces = 512;
    // Built while the program loads. An object inside the function would take a lock on
    // every new audio thread.
    static const Kernel& get() noexcept { return built; }

    // `x` points at the oldest of Points samples in the order they were written.
    // The value lies `f` (0..1) before the sample x[Points / 2].
    double read (const float* x, double f) const noexcept
    {
        const double p = f * kPlaces;
        const int i = std::min ((int) p, kPlaces - 1);
        const float t = (float) (p - i);
        const float* a = table_.data() + (size_t) i * Points;
        const float* b = a + Points;
        float s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0, s5 = 0, s6 = 0, s7 = 0;
        for (int n = 0; n < Points; n += 8)
        {
            s0 += x[n]     * (a[n]     + t * (b[n]     - a[n]));
            s1 += x[n + 1] * (a[n + 1] + t * (b[n + 1] - a[n + 1]));
            s2 += x[n + 2] * (a[n + 2] + t * (b[n + 2] - a[n + 2]));
            s3 += x[n + 3] * (a[n + 3] + t * (b[n + 3] - a[n + 3]));
            s4 += x[n + 4] * (a[n + 4] + t * (b[n + 4] - a[n + 4]));
            s5 += x[n + 5] * (a[n + 5] + t * (b[n + 5] - a[n + 5]));
            s6 += x[n + 6] * (a[n + 6] + t * (b[n + 6] - a[n + 6]));
            s7 += x[n + 7] * (a[n + 7] + t * (b[n + 7] - a[n + 7]));
        }
        return (double) ((s0 + s1) + (s2 + s3)) + (double) ((s4 + s5) + (s6 + s7));
    }

private:
    Kernel()
    {
        static_assert (Points % 8 == 0);
        // Kaiser window; the longer kernel can afford a deeper stop band.
        const double beta = Points >= 32 ? 9.0 : 6.5;
        const auto bessel = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= x / (2.0 * k); s += t * t; } return s; };
        table_.resize ((size_t) (kPlaces + 1) * Points);
        for (int i = 0; i <= kPlaces; ++i)
        {
            double row[Points], sum = 0.0;
            for (int n = 0; n < Points; ++n)
            {
                const double d = n - Points / 2 + (double) i / kPlaces, r = d / (Points / 2);
                const double s = std::abs (d) < 1.0e-12 ? 1.0 : std::sin (kPi * d) / (kPi * d);
                row[n] = std::abs (r) >= 1.0 ? 0.0 : s * bessel (beta * std::sqrt (1.0 - r * r)) / bessel (beta);
                sum += row[n];
            }
            for (int n = 0; n < Points; ++n) table_[(size_t) (i * Points + n)] = (float) (row[n] / sum);
        }
    }
    static const Kernel built;
    std::vector<float> table_;
};
template <int Points>
const Kernel<Points> Kernel<Points>::built;

// One channel of memory. Delay 0 is the sample written last.
class Line
{
public:
    static constexpr int kNearest = 16; // shortest delay that can be read between samples

    // Room for delays up to `samples`.
    void prepare (double samples)
    {
        Kernel<32>::get();
        size_ = (int) std::ceil (samples) + kPad;
        data_.assign ((size_t) (size_ + kPad), 0.0f);
        w_ = 0;
        longest_ = samples;
    }
    void clear() noexcept { std::fill (data_.begin(), data_.end(), 0.0f); w_ = 0; }
    void write (double x) noexcept
    {
        if (++w_ == size_) w_ = 0;
        if (std::abs (x) < 1.0e-20) x = 0.0;
        data_[(size_t) w_] = (float) x;
        if (w_ < kPad) data_[(size_t) (size_ + w_)] = (float) x; // the start again behind the end, so that kernels never wrap
    }
    // Adds to a sample that was written `delay` samples ago.
    void add (int delay, double x) noexcept
    {
        const int p = place (delay);
        data_[(size_t) p] += (float) x;
        if (p < kPad) data_[(size_t) (size_ + p)] = data_[(size_t) p];
    }
    double at (int delay) const noexcept { return data_[(size_t) place (delay)]; }
    double read (double delay) const noexcept
    {
        const double d = std::clamp (delay, (double) kNearest, longest_);
        const int i = (int) d;
        const double f = d - i;
        if (f == 0.0) return at (i);
        return Kernel<32>::get().read (data_.data() + place (i + 16), f);
    }
    double longest() const noexcept { return longest_; }

private:
    static constexpr int kPad = 48;
    int place (int delay) const noexcept { const int p = w_ - delay; return p < 0 ? p + size_ : p; }
    std::vector<float> data_ = std::vector<float> (2 * kPad, 0.0f);
    int size_ = kPad, w_ = 0;
    double longest_ = 16.0;
};

// A place on a line that a digital unit moves without bending the pitch: the new
// place fades in over 40 ms, and changes during a fade wait for its end. Without
// modulation it rests on whole samples, so a loop that holds loses nothing.
class FadeTap
{
public:
    void prepare (double sampleRate, double ms = 40.0) noexcept { step_ = 1000.0 / (ms * sampleRate); }
    void to (double samples, bool now) noexcept
    {
        want_ = std::round (samples);
        if (now) { here_ = want_; fade_ = -1.0; }
    }
    bool moving() const noexcept   { return fade_ >= 0.0 || want_ != here_; }
    double delay() const noexcept  { return here_; }

    // `sweep` moves the reading place, in samples.
    double read (const Line& line, double sweep = 0.0) noexcept
    {
        if (fade_ < 0.0 && want_ != here_) { next_ = want_; fade_ = 0.0; }
        double y = line.read (here_ + sweep);
        if (fade_ >= 0.0)
        {
            fade_ = std::min (1.0, fade_ + step_);
            y += fade_ * fade_ * (3.0 - 2.0 * fade_) * (line.read (next_ + sweep) - y);
            if (fade_ >= 1.0) { here_ = next_; fade_ = -1.0; }
        }
        return y;
    }

private:
    double want_ = 0.0, here_ = 0.0, next_ = 0.0, fade_ = -1.0, step_ = 0.001;
};

// Ducking in front of a line, with foresight. A gate that hears a note only when it
// begins lets its attack through. So the input waits here for 3 ms, and by the time
// it is added to its place in the line, the gain for it is known. Nothing gets late:
// the line is read further back than that. For shorter delays the wait shrinks.
class Intake
{
public:
    void prepare (double fs)
    {
        most_ = (int) (0.003 * fs);
        size_t n = 16; while ((int) n < most_ + 4) n <<= 1;
        wait_.assign (n, 0.0f);
        grow_ = (int) (0.1 * fs);
    }
    void clear() noexcept { std::fill (wait_.begin(), wait_.end(), 0.0f); in_ = open_ = 0; }
    // Shortest delay at which the line is read, sweep included.
    void nearest (double samples, bool now) noexcept
    {
        want_ = std::clamp ((int) samples - Line::kNearest - 2, 0, most_);
        if (now || want_ < lag_) lag_ = want_; else later_ = grow_; // a fade may still read the old place
    }
    void write (Line& line, double x, double gain, double feedback) noexcept
    {
        if (want_ != lag_ && --later_ <= 0) lag_ = want_;
        line.write (feedback);
        wait_[in_ & (wait_.size() - 1)] = (float) x;
        ++in_;
        for (; in_ - open_ > (size_t) lag_; ++open_) line.add ((int) (in_ - open_) - 1, gain * wait_[open_ & (wait_.size() - 1)]);
    }

private:
    std::vector<float> wait_ = std::vector<float> (16, 0.0f);
    size_t in_ = 0, open_ = 0; // samples taken in, samples already in the line
    int most_ = 0, lag_ = 0, want_ = 0, later_ = 0, grow_ = 0;
};

// --- filters on repeats -----------------------------------------------------------------
// They have to be exactly absent at the end of their travel, or a loop that holds
// would lose treble. Coefficients follow the dial every 16 samples.
constexpr int kFilterStep = 16;

// Second-order Butterworth cut.
class Cut
{
public:
    enum class Kind { low, high }; // the end that is taken away
    explicit Cut (Kind kind) noexcept : kind_ (kind) {}

    void prepare (double fs) noexcept
    {
        fs_ = fs;
        pitch_.prepare (fs / kFilterStep, 15.0);
        blend_.prepare (fs, 10.0);
    }
    void clear() noexcept { svf_.reset(); count_ = 0; }
    void set (double hz, bool active, bool now) noexcept
    {
        const double p = std::log (hz);
        pitch_.to (p, now || (blend_.value() == 0.0 && ! blend_.moving())); // unheard: no need to travel
        blend_.to (active ? 1.0 : 0.0, now);
        tune();
    }
    double process (double x) noexcept
    {
        const double b = blend_.next();
        if (b == 0.0 && ! blend_.moving()) return x;
        if (pitch_.moving() && --count_ <= 0) { count_ = kFilterStep; pitch_.next(); tune(); }
        const auto o = svf_.process (x);
        const double y = kind_ == Kind::high ? o.low : o.high;
        return b == 1.0 ? y : x + b * (y - x);
    }

private:
    void tune() noexcept { svf_.set (fs_, std::exp (pitch_.value()), kButterworth); }
    Kind kind_;
    double fs_ = 48000.0;
    int count_ = 0;
    Glide pitch_, blend_;
    dsp::Svf svf_;
};

// Shelf of second order; flat means untouched.
class Shelf
{
public:
    enum class Kind { low, high };
    Shelf (Kind kind, double hz) noexcept : kind_ (kind), hz_ (hz) {}

    void prepare (double fs) noexcept { fs_ = fs; gain_.prepare (fs / kFilterStep, 15.0); }
    void clear() noexcept             { filter_.reset(); count_ = 0; }
    void set (double db, bool now) noexcept { gain_.to (db, now); tune(); }
    double process (double x) noexcept
    {
        if (gain_.moving()) { if (--count_ <= 0) { count_ = kFilterStep; gain_.next(); tune(); } }
        else if (gain_.value() == 0.0) { filter_.reset(); return x; }
        return filter_.process (x);
    }
    double magnitude (double hz, double db) const noexcept
    {
        dsp::Biquad b; design (b, db);
        return b.magnitude (fs_, hz);
    }

private:
    void tune() noexcept { design (filter_, gain_.value()); }
    void design (dsp::Biquad& b, double db) const noexcept
    {
        if (kind_ == Kind::low) b.lowShelf (fs_, hz_, kButterworth, db); else b.highShelf (fs_, hz_, kButterworth, db);
    }
    Kind kind_;
    double hz_, fs_ = 48000.0;
    int count_ = 0;
    Glide gain_;
    dsp::Biquad filter_;
};

// Largest gain of a bass and a treble shelf together. Shelves inside a loop raise
// its gain; the feedback has to stay below the inverse for the loop not to grow.
inline double shelvesPeak (const Shelf& bass, double bassDb, const Shelf& treble, double trebleDb, double fs) noexcept
{
    double top = 1.0;
    if (bassDb == 0.0 && trebleDb == 0.0) return top;
    for (double f = 15.0; f < 0.49 * fs; f *= 1.35) top = std::max (top, bass.magnitude (f, bassDb) * treble.magnitude (f, trebleDb));
    return top;
}

// --- parts of the digital blocks --------------------------------------------------------------
// Slow sine or triangle that moves a reading place.
class Sweep
{
public:
    void prepare (double fs) noexcept { fs_ = fs; depth_.prepare (fs, 30.0); }
    void clear() noexcept             { phase_ = 0.0; }
    void set (double hz, double depth, bool now) noexcept { step_ = hz / fs_; depth_.to (depth, now); }
    void next() noexcept              { depth_.next(); phase_ += step_; phase_ -= std::floor (phase_); }
    double depth() const noexcept     { return depth_.value(); }
    double sine (double turn = 0.0) const noexcept { const double d = depth_.value(); return d == 0.0 ? 0.0 : d * std::sin (2.0 * kPi * (phase_ + turn)); }
    double triangle (double turn = 0.0) const noexcept
    {
        double p = phase_ + turn; p -= std::floor (p);
        return depth_.value() * (p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0));
    }

private:
    double fs_ = 48000.0, phase_ = 0.0, step_ = 0.0;
    Glide depth_;
};

// How far the repeats open out. Every block has a way of its own to get there.
inline ParamSpec widthParam (double def = 60.0) { return percentParam ("width", "Repeat Width", def); }

// Dry and wet gain of the mix control together with the level behind it.
struct Balance
{
    Glide dry, wet;
    void prepare (double fs) noexcept { dry.prepare (fs, 10.0); wet.prepare (fs, 10.0); }
    void set (double mix, double levelDb, bool now) noexcept
    {
        const double g = dsp::dbToGain (levelDb);
        dry.to (g * dryGain (mix), now); wet.to (g * wetGain (mix), now);
    }
    void next() noexcept { dry.next(); wet.next(); }
};
} // namespace mr::delay
