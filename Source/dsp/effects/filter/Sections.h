#pragma once
// Equaliser sections that keep the shape of their analogue model up to the top of
// the hearing range, cuts that can be switched off, a cross-fade between two
// voicings and an estimate of loudness. Used by the simple equalisers and by the
// vowel, pickup and body voicings.

#include "FilterBlock.h"
#include "Swept.h"

#include <complex>

namespace mr::filter::voicing
{
using Complex = std::complex<double>;

// `db` at hz. q is the centre over the width between the points at half the gain in
// dB, so a cut is the mirror image of a boost.
inline Shape bell (double hz, double q, double db) noexcept
{
    const double a = std::pow (10.0, db / 40.0);
    return { hz, a * q, 1.0, a * a, 1.0, 0.0 };
}
inline Shape flat() noexcept                         { return { 1000.0, 1.0, 1.0, 1.0, 1.0, 0.0 }; }
inline Shape lowPass (double hz, double q) noexcept  { return { hz, q, 1.0, 0.0, 0.0, 0.0 }; }
inline Shape highPass (double hz, double q) noexcept { return { hz, q, 0.0, 0.0, 1.0, 0.0 }; }

// Response of the analogue model.
inline Complex responseOf (const Shape& s, double hz) noexcept
{
    const double u = hz / s.hz, v = u / s.q;
    return Complex (s.low - s.high * u * u, s.band * v) / Complex (1.0 - u * u, v) + s.dry;
}

// 1 / H of a section that has neither a zero nor a pole on the axis.
inline Shape upsideDown (const Shape& s) noexcept
{
    return { s.hz * std::sqrt (s.low / s.high), s.q * std::sqrt (s.low * s.high) / s.band, 1.0 / s.low, 1.0 / s.band, 1.0 / s.high, 0.0 };
}

// The section to hand to SweptFilter so that the result has the analogue gain at zero,
// at the centre and near the top of the hearing range. The poles go where sampling the
// analogue impulse response would put them. A plain bilinear section squeezes everything
// above its centre: a bell of 12 dB at 8 kHz is then 3 dB off near the top. This one stays
// within 0.05 dB up to 20 kHz at 88.2 kHz and above, and mostly within 0.25 dB at 48 kHz.
inline Shape fitted (const Shape& wanted, double fs) noexcept
{
    const auto inSamples = [fs] (Shape s)       // s.hz becomes tan (pi hz / fs)
    {
        const double w = std::min (2.0 * kPi * s.hz / fs, 3.0), z = 0.5 / s.q, a = 0.5 * z * w;
        double sum, difference;                 // cosh (z w) +- cos (w sqrt (1 - z^2)), without cancellation
        if (z < 1.0)
        {
            const double turn = std::sin (0.5 * w * std::sqrt (1.0 - z * z)), rise = std::sinh (a);
            difference = rise * rise + turn * turn; sum = 1.0 + rise * rise - turn * turn;
        }
        else
        {
            const double b = z + std::sqrt (z * z - 1.0), slow = 0.5 * w / b, fast = 0.5 * w * b;
            difference = std::sinh (fast) * std::sinh (slow); sum = std::cosh (fast) * std::cosh (slow);
        }
        const double g2 = difference / sum, g = std::sqrt (g2), k = std::tanh (2.0 * a) * (1.0 + g2) / g;
        // With X = tan^2 (pi f / fs) the squared response is
        // ((low g^2 - high X)^2 + band^2 k^2 g^2 X) / ((g^2 - X)^2 + k^2 g^2 X):
        // two frequencies give high and band.
        const double centre = w * fs / (2.0 * kPi), second = centre < 12000.0 ? std::min (18000.0, 0.42 * fs) : 0.5 * centre;
        const auto place = [fs] (double hz) { const double t = std::tan (kPi * hz / fs); return t * t; };
        const double x0 = place (centre), x1 = place (second), width = k * k * g2, start = s.low * g2;
        const auto numerator = [&] (double hz, double x) { return std::norm (responseOf (s, hz)) * ((g2 - x) * (g2 - x) + width * x); };
        const double n0 = numerator (centre, x0), n1 = numerator (second, x1), r = x1 / x0;
        const double high = std::sqrt (std::max (0.0, (n1 - r * n0 + start * start * (r - 1.0)) / (x1 * (x1 - x0)))), edge = start - high * x0;
        const double band2 = (n0 - edge * edge) / (width * x0);
        return Shape { g, 1.0 / k, s.low, std::sqrt (std::max (band2, 0.0)), high, 0.0 };
    };
    const Shape s { wanted.hz, wanted.q, wanted.low + wanted.dry, wanted.band + wanted.dry, wanted.high + wanted.dry, 0.0 };
    const bool dip = s.low > 0.0 && s.high > 0.0 && s.band > 0.0 && s.band * s.band < 0.999999999 * s.low * s.high;
    Shape d = dip ? upsideDown (inSamples (upsideDown (s))) : inSamples (s);
    d.hz = std::atan (d.hz) * fs / kPi;
    return d;
}

// A gain that travels in a straight line from one control tick to the next.
class Ramp
{
public:
    void aim (double goal, int samples) noexcept
    {
        goal_ = goal; left_ = std::max (samples, 0);
        if (left_ == 0) now_ = goal; else step_ = (goal - now_) / left_;
    }
    double next() noexcept
    {
        if (left_ > 0) now_ = --left_ == 0 ? goal_ : now_ + step_;
        return now_;
    }
private:
    double now_ = 0.0, step_ = 0.0, goal_ = 0.0;
    int left_ = 0;
};

// Low cut and high cut, 12 dB per octave. The outer end of each control means "off":
// the filter then fades out of the path within 10 ms.
class Cuts
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; low_.prepare (fs_); high_.prepare (fs_); reset(); }
    void reset() noexcept { low_.reset(); high_.reset(); }
    // Every control tick: `samples` until the next call; 0 at the start.
    void aim (double lowHz, bool lowOn, double highHz, bool highOn, int samples) noexcept
    {
        if (samples == 0 || lowHz != lowHz_)   low_.aim (fitted (highPass (lowHz, 0.7071), fs_), samples);
        if (samples == 0 || highHz != highHz_) high_.aim (fitted (lowPass (highHz, 0.7071), fs_), samples);
        lowHz_ = lowHz; highHz_ = highHz;
        const auto travel = [&] (Share& s, bool on)
        {
            if (samples == 0) { s.now = on ? 1.0 : 0.0; s.step = 0.0; return; }
            const double most = samples / (0.010 * fs_);
            s.step = std::clamp ((on ? 1.0 : 0.0) - s.now, -most, most) / samples;
        };
        travel (lowShare_, lowOn); travel (highShare_, highOn);
    }
    double process (double x) noexcept
    {
        x = apply (low_, lowShare_, x);
        return apply (high_, highShare_, x);
    }

private:
    struct Share { double now = 0.0, step = 0.0; };
    static double apply (SweptFilter& f, Share& s, double x) noexcept
    {
        s.now += s.step;
        return x + std::clamp (s.now, 0.0, 1.0) * (f.process (x) - x);
    }
    double fs_ = 48000.0, lowHz_ = 0.0, highHz_ = 0.0;
    SweptFilter low_, high_;
    Share lowShare_, highShare_;
};

// Two copies of a voicing. A new type starts in the idle copy and takes over within
// 20 ms, because coefficients that jump are heard as a click. A voice needs
// reset(), become (type) and process (x, ...).
template <typename Voice>
class Switched
{
public:
    template <typename Fn> void both (Fn&& fn) { fn (voice_[0]); fn (voice_[1]); }
    void prepare (double sampleRate) noexcept { total_ = std::max (1, (int) (0.020 * sampleRate)); }
    void reset() noexcept { both ([] (Voice& v) { v.reset(); }); left_ = 0; }
    // Once per control tick; a choice made during a fade waits for its end.
    void choose (int type, bool atOnce) noexcept
    {
        if (atOnce) { type_ = type; voice_[live_].become (type); left_ = 0; }
        else if (left_ == 0 && type != type_)
        {
            live_ = 1 - live_; type_ = type; left_ = total_;
            voice_[live_].reset(); voice_[live_].become (type);
        }
    }
    int type() const noexcept { return type_; }
    template <typename... More>
    double process (double x, More&&... more) noexcept
    {
        const double now = voice_[live_].process (x, more...);
        if (left_ == 0) return now;
        const double before = voice_[1 - live_].process (x, more...);
        const double t = (double) left_-- / total_;
        return now + (before - now) * t * t * (3.0 - 2.0 * t);
    }

private:
    std::array<Voice, 2> voice_;
    size_t live_ = 0;
    int type_ = 0, left_ = 0, total_ = 960;
};

// Gain of a response for the spectrum of plucked strings: even power per third octave
// between `from` and `knee`, 9 dB less per octave above. For fixed make-up gains.
template <typename Response>
double typicalGain (Response&& response, double from, double knee)
{
    double sum = 0.0, all = 0.0;
    for (double hz = from; hz < 12000.0; hz *= 1.02930223664) // a 24th of an octave: narrow modes count
    {
        const double weight = hz < knee ? 1.0 : std::pow (knee / hz, 3.0);
        sum += weight * std::norm (response (hz)); all += weight;
    }
    return std::sqrt (sum / all);
}

// Make-up for a voicing whose colour can be turned up from 0 to 1. The power of a sum
// a + b t is a parabola in t, so three points give the gain that keeps it at 1.
class EvenLoudness
{
public:
    template <typename Power> void measure (Power&& power)      // power (t), against the input
    {
        const double p0 = power (0.0), half = power (0.5), p1 = power (1.0);
        c_ = p0; a_ = 2.0 * (p0 + p1) - 4.0 * half; b_ = p1 - p0 - a_;
    }
    double gain (double t) const noexcept { return 1.0 / std::sqrt (std::max (c_ + t * (b_ + t * a_), 1.0e-6)); }
private:
    double a_ = 0.0, b_ = 0.0, c_ = 1.0;
};

// Level controls without a unit: silent at 0, unity in the middle, +12 dB at the top.
inline double levelGain (double value, double middle) noexcept { return (value / middle) * (value / middle); }
// Tone controls from -50 to 50.
inline double toneDb (double value, double range) noexcept { return value * range / 50.0; }

inline ParamSpec tone (std::string id, std::string name, float def = 0.0f)
{
    return { std::move (id), std::move (name), Unit::none, -50.0f, 50.0f, def, 1.0f, {}, false };
}
inline EffectInfo describe (std::string id, std::string name, std::string category, std::string reference, std::string note, Method method, std::vector<ParamSpec> params)
{
    return { std::move (id), std::move (name), std::move (category), std::move (reference), std::move (note), method, std::move (params) };
}
} // namespace mr::filter::voicing
