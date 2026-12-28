#pragma once
// The high-frequency horn of a bass cabinet, step 11 of "responseSteps" in
// research/specs/cab.json, written down a second time. The horn passes neither the cone
// nor its near field and reaches the microphone later and from the side, so it has a
// minimum phase of its own and both parts have to be added in time.
// Uses the numbers in CabTestData.h and nothing of Source/dsp/effects/cab.

#include "CabTestTheory.h"

namespace cabtest
{
class HornTheory
{
public:
    explicit HornTheory (const SpecCabinet& c) : cones_ (c), c_ (c) {}
    const Theory& cones() const { return cones_; }
    bool has (const Stand& s) const { return c_.hornFrom > 0.0 && s.horn > -30.0; }

    // Against the direct sound of the cone: level, delay in seconds, angle to the microphone.
    struct Way { double level, late, angle; };
    Way way (const Stand& s) const
    {
        const double d = s.distance + c_.grille, q = std::hypot (c_.hornAt, d), a = cones_.radius(), own = std::hypot (d, a) - d;
        const double angle = std::atan (c_.hornAt / d), degrees = angle * 180.0 / kPi;
        const double beam = std::max (-20.0, -6.0 * (degrees / 45.0) * (degrees / 45.0));
        return { std::sqrt ((double) c_.columns * c_.rows) * a * a / (2.0 * q * own) * fromDb (beam + s.horn), (q - d) / kC, angle };
    }
    // Butterworth, second order each: high-pass at the crossover, low-pass at 16 kHz.
    Complex filter (double f) const
    {
        const Complex x (0.0, f / c_.hornFrom), y (0.0, f / 16000.0);
        return x * x / (1.0 + std::sqrt (2.0) * x + x * x) / (1.0 + std::sqrt (2.0) * y + y * y);
    }
    // The microphone hears the horn from the side, at a distance where nothing is lifted.
    double magnitude (const Stand& s, double f) const
    {
        return fromDb (curveDb (*s.mic, f)) / proximity (*s.mic, f, s.mic->curveAt + s.mic->depth, 0.0) * offAxis (*s.mic, f, std::min (1.4, 0.7 * way (s).angle));
    }

    // Horn alone, in the scale of Theory::circle().
    std::vector<double> horn (const Stand& s, int n = 16384, double fs = 48000.0) const
    {
        const Way w = way (s);
        const size_t half = (size_t) n / 2;
        std::vector<Complex> x ((size_t) n), h ((size_t) n);
        const auto hertz = [&] (size_t i) { return std::max ((double) i, 0.35) * fs / n; };
        for (size_t i = 0; i <= half; ++i) x[i] = std::log (std::max (magnitude (s, hertz (i)), 1.0e-7));
        for (size_t i = 1; i < half; ++i) x[(size_t) n - i] = x[i];
        x = Theory::transform (x, true);
        for (size_t i = 1; i < half; ++i) { x[i] *= 2.0; x[(size_t) n - i] = 0.0; }
        x = Theory::transform (x, false);
        for (size_t i = 0; i <= half; ++i) h[i] = std::exp (x[i]) * filter (hertz (i)) * c_.hornSign * w.level * std::polar (1.0, -2.0 * kPi * hertz (i) * w.late);
        h[0] = h[0].real(); h[half] = h[half].real();
        for (size_t i = 1; i < half; ++i) h[(size_t) n - i] = std::conj (h[i]);
        h = Theory::transform (h, true);
        std::vector<double> out ((size_t) n);
        for (size_t i = 0; i < out.size(); ++i) out[i] = h[i].real();
        return out;
    }
    std::vector<double> circle (const Stand& s, int n = 16384) const
    {
        auto all = cones_.circle (s, n);
        if (has (s)) { const auto h = horn (s, n); for (size_t i = 0; i < all.size(); ++i) all[i] += h[i]; }
        return all;
    }
    // As a block plays it: 2048 samples, a half cosine over the last quarter, levelled.
    std::vector<double> impulse (const Stand& s) const { return cut (circle (s)); }
    static std::vector<double> cut (std::vector<double> h)
    {
        h.resize (2048);
        for (size_t i = 1536; i < 2048; ++i) h[i] *= 0.5 + 0.5 * std::cos (kPi * ((double) i - 1536.0) / 512.0);
        const double l = pinkLevel ([&] (double f) { return std::abs (gain (h, f)); });
        for (auto& x : h) x /= l;
        return h;
    }
    static Complex gain (const std::vector<double>& h, double f)
    {
        const Complex step = std::polar (1.0, -2.0 * kPi * f / 48000.0);
        Complex sum = 0.0, turn = 1.0;
        for (double x : h) { sum += x * turn; turn *= step; }
        return sum;
    }

private:
    Theory cones_;
    SpecCabinet c_;
};
} // namespace cabtest
