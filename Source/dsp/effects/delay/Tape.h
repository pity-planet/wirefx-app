#pragma once
// Moving magnetic media: tape loops, sliding heads, drums and disks.
//
// The medium is a coordinate. Every sample is stored with the place it was written
// at, and a playback head finds the sample whose place has just reached it. Speed
// changes, wow and a sliding record head all follow from that one rule.

#include "Lines.h"

#include <cstdint>

namespace mr::delay
{
// One track. Distances are in any unit the block likes, as long as advance() uses the same.
class Track
{
public:
    static constexpr int kPoints = 16, kNearest = kPoints / 2 + 1; // a head has to be this many samples behind the pen

    // `samples`: the longest time anything stays on the way to the last head.
    void prepare (double samples);
    void clear() noexcept { std::fill (data_.begin(), data_.end(), 0.0f); pen_ = begin_ = 0; x_ = 0.0; for (auto& h : heads_) h = 0; }

    // One sample goes by: the medium moves on by `step`; the record head stands `ahead`
    // of the point from which the playback distances count.
    void advance (double step, double ahead = 0.0) noexcept
    {
        x_ += step;
        ++pen_;
        place_[(size_t) pen_ & mask_] = x_ + ahead;
    }
    // What passes the playback head `head` (0..3) at `distance`. Before record() of the same sample.
    double play (int head, double distance) noexcept;
    void record (double v) noexcept
    {
        const size_t i = (size_t) pen_ & mask_;
        data_[i] = (float) v;
        if (i < kPoints) data_[mask_ + 1 + i] = (float) v;
    }
    double position() const noexcept { return x_; }

private:
    std::vector<float> data_ = std::vector<float> (64 + kPoints, 0.0f);
    std::vector<double> place_ = std::vector<double> (64, 0.0);
    size_t mask_ = 63;
    int64_t pen_ = 0, begin_ = 0;
    std::array<int64_t, 4> heads_ {};
    double x_ = 0.0;
};

// Speed error of a transport: drift below 1 Hz, and lines at the rates of turning
// parts. The result has an rms of one before the depth.
class Unsteady
{
public:
    struct Part { double hz, weight; };
    explicit Unsteady (uint32_t seed = 0x9E3779B9u) noexcept : seed_ (seed) {}
    void prepare (double fs, double drift, std::initializer_list<Part> parts) noexcept;
    void clear() noexcept;
    // Wow and Flutter in percent of the dial: 30 is 0.1 % rms, 100 is 1 % rms.
    static double dial (double share) noexcept { return share <= 0.0 ? 0.0 : 0.01 * std::pow (share, 1.9125); }
    void set (double rms, bool now) noexcept { depth_.to (rms, now); }
    // `speed`: how fast the parts turn against the speed their rates belong to.
    double next (double speed) noexcept
    {
        if (--count_ < 0) step (speed);
        value_ += slope_;
        return value_;
    }

private:
    static constexpr int kStep = 16;
    void step (double speed) noexcept;
    uint32_t seed_;
    std::array<Part, 4> parts_ {};
    std::array<double, 4> phase_ {};
    int used_ = 0, count_ = 0;
    double fs_ = 48000.0, drift_ = 0.0, pole_ = 0.0, a_ = 0.0, b_ = 0.0, value_ = 0.0, slope_ = 0.0;
    Glide depth_;
    dsp::Noise noise_;
};

// Speed of a motor: runs to its target exponentially, up and down at different rates.
class Motor
{
public:
    void prepare (double fs) noexcept { fs_ = fs; }
    void times (double upSeconds, double downSeconds) noexcept { up_ = 1.0 - std::exp (-1.0 / (upSeconds * fs_)); down_ = 1.0 - std::exp (-1.0 / (downSeconds * fs_)); }
    void to (double speed, bool now) noexcept { target_ = speed; if (now) speed_ = speed; }
    double next() noexcept
    {
        const double d = target_ - speed_;
        if (std::abs (d) < 1.0e-9 * target_) speed_ = target_; else speed_ += std::min ((d > 0.0 ? up_ : down_) * d, 1.1 * speed_ * speed_ / fs_);     // no tape is read at more than three times the speed it was written with
        return speed_;
    }
    double speed() const noexcept { return speed_; }

private:
    double fs_ = 48000.0, up_ = 1.0, down_ = 1.0, target_ = 1.0, speed_ = 1.0;
};

// --- the medium ---------------------------------------------------------------------------
// Recorded flux: 1 is saturation. The curve is the error function with slope one. At
// kZeroVu, the peak of a sine at 0 VU, the third harmonic is 1 %.
constexpr double kZeroVu = 0.391;
inline double magnetise (double x) noexcept { return std::erf (0.88622692545 * x); }

// The same at twice the rate. The half-band filters delay the low end by kPenLag samples.
class Pen
{
public:
    static constexpr double kLag = 4.015;
    Pen() { over_.setFactor (2); }
    void clear() noexcept { over_.reset(); }
    double process (double x) noexcept { return over_.process (x, [] (double v) { return magnetise (v); }); }

private:
    dsp::Oversampler over_;
};

// What a playback head picks up. Losses at wavelength w = speed / frequency:
//     distance to the medium   -54.6 d / w dB
//     thickness of the layer   (1 - e^-t) / t,  t = 2 pi c / w
//     length of the gap        sin (x) / x,     x = pi g / w
// and, for a voltage, a rise of 6 dB per octave with gain one at 1 kHz.
// All of it is one symmetrical (antisymmetrical) filter, as in the head itself, whose
// delay of lag() samples the block takes off the distance of the head.
class HeadShape
{
public:
    enum class Out { flux, voltage };
    void prepare (double fs, Out out);
    int  lag() const noexcept { return half_ + 1; }
    int  taps() const noexcept { return taps_; }
    const float* coefficients() const noexcept { return h_.data(); }
    // micrometres and mm/s
    void set (double distance, double coating, double gap, double speed) noexcept
    {
        const double d = distance / speed, c = coating / speed, g = gap / speed;
        if (std::abs (d - d_) < 2.0e-3 * d_ + 1.0e-6 && std::abs (c - c_) < 2.0e-3 * c_) return;
        d_ = d; c_ = c; g_ = g;
        design();
    }

private:
    void design() noexcept;
    double fs_ = 48000.0, d_ = -1.0, c_ = -1.0, g_ = -1.0;
    Out out_ = Out::voltage;
    int half_ = 0, taps_ = 0, bins_ = 0;
    std::vector<float> basis_, h_;      // bins x (half + 1) sines or cosines
    std::vector<double> window_;
};
class Head
{
public:
    void prepare (const HeadShape& s) { taps_ = s.taps(); x_.assign ((size_t) (2 * taps_), 0.0f); w_ = 0; }
    void clear() noexcept { std::fill (x_.begin(), x_.end(), 0.0f); w_ = 0; }
    double process (const HeadShape& s, double flux) noexcept
    {
        x_[(size_t) w_] = x_[(size_t) (w_ + taps_)] = (float) flux;
        if (++w_ == taps_) w_ = 0;
        const float* x = x_.data() + w_; // oldest first
        const float* h = s.coefficients();
        float a = 0, b = 0, c = 0, d = 0, e = 0, f = 0, g = 0, i = 0;
        for (int n = 0; n < taps_; n += 8)
        {
            a += x[n] * h[n];         b += x[n + 1] * h[n + 1]; c += x[n + 2] * h[n + 2]; d += x[n + 3] * h[n + 3];
            e += x[n + 4] * h[n + 4]; f += x[n + 5] * h[n + 5]; g += x[n + 6] * h[n + 6]; i += x[n + 7] * h[n + 7];
        }
        return (double) ((a + b) + (c + d)) + (double) ((e + f) + (g + i));
    }

private:
    std::vector<float> x_ = std::vector<float> (16, 0.0f);
    int taps_ = 8, w_ = 0;
};

// Hiss of the medium in units of flux. `share` 1 is a machine at the limit of a 60 dB
// data sheet, A-weighted against 0 VU; the dial below it follows a square law in dB.
class Hiss
{
public:
    void prepare (double fs, HeadShape::Out out) noexcept
    {
        // White noise up to half the rate; the ear's weighting leaves 13.5 kHz of it.
        full_ = kZeroVu / std::sqrt (2.0) * 1.0e-3 * std::sqrt (0.5 * fs / 13500.0) * std::sqrt (3.0);
        slope_ = out == HeadShape::Out::voltage ? fs / (2.0 * kPi * 1000.0) : 0.0;
    }
    void clear() noexcept { noise_ = dsp::Noise (0x71D67FFFu); last_ = 0.0; }
    void set (double db) noexcept { gain_ = full_ * dsp::dbToGain (db); } // against the 60 dB
    double next() noexcept
    {
        const double n = gain_ * noise_.next();
        if (slope_ == 0.0) return n;
        const double d = slope_ * (n - last_);
        last_ = n;
        return d;
    }

private:
    double full_ = 0.0, slope_ = 0.0, gain_ = 0.0, last_ = 0.0;
    dsp::Noise noise_;
};

// Short losses of contact: at random places, more and deeper with age, and at the
// splice of a loop, once per turn, together with a thump.
class Contact
{
public:
    void prepare (double fs) noexcept { fs_ = fs; clear(); }
    void clear() noexcept { noise_ = dsp::Noise (0x1B873593u); wait_ = -1.0; length_ = splice_ = 0.0; at_ = spliceAt_ = 0.0; depth_ = thump_ = 0.0; turn_ = 0; }
    void set (double age, double splice) noexcept { age_ = age; spliceDepth_ = splice; }
    // Position of the medium and length of the loop in the same unit; 0: no splice.
    void step (double position, double loop) noexcept;
    double gain() const noexcept  { return gain_; }
    double thump() const noexcept { return thump_; }

private:
    double fs_ = 48000.0, age_ = 0.0, spliceDepth_ = 0.0;
    double wait_ = -1.0, length_ = 0.0, at_ = 0.0, depth_ = 0.0, splice_ = 0.0, spliceAt_ = 0.0, gain_ = 1.0, thump_ = 0.0;
    int64_t turn_ = 0;
    dsp::Noise noise_;
};
} // namespace mr::delay
