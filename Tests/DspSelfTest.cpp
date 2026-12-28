// Measures the shared DSP blocks: filters, resampler, delay, LFO, envelope.
#include "../Source/dsp/core/CircuitEffect.h"
#include "bench/AllocationHooks.h"

#include <cstdio>

using namespace mr;
using namespace mr::dsp;

namespace
{
int failed = 0, total = 0;
void between (const char* name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-46s %-12.6g range %.6g .. %.6g\n", ok ? "ok  " : "FAIL", name, got, lo, hi);
}

template <typename Fn>
double toneLevel (double fsIn, double fIn, double fMeasure, Fn&& fn, int n = 48000, int settle = 9600)
{
    double re = 0, im = 0;
    for (int i = 0; i < n + settle; ++i)
    {
        const double y = fn (std::sin (2 * kPi * fIn * i / fsIn));
        if (i >= settle) { const double p = 2 * kPi * fMeasure * i / fsIn; re += y * std::cos (p); im += y * std::sin (p); }
    }
    return 2.0 * std::hypot (re, im) / n;
}

// RC low-pass with a level pot, as the smallest useful circuit block.
class RcBlock : public CircuitEffect
{
public:
    RcBlock() : CircuitEffect (1, 2) {}
protected:
    void build (circuit::Circuit& c) override { c.input ("i"); c.R ("i", "a", 1.0e3); c.C ("a", "0", 100.0e-9); pot_ = c.pot ("0", "o", "a", 1.0e6, circuit::Taper::linear); c.output ("o"); }
    void control (circuit::Circuit& c, int, double v) noexcept override { c.setPot (pot_, v); }
private:
    int pot_ = 0;
};
} // namespace

int main()
{
    const double fs = 48000.0;

    { Biquad b; b.peak (fs, 1000, 1, 12); between ("peak filter gain at centre, dB", gainToDb (b.magnitude (fs, 1000)), 11.99, 12.01); }
    { Biquad b; b.lowShelf (fs, 200, 0.707, 9); between ("low shelf at 5 Hz, dB", gainToDb (b.magnitude (fs, 5)), 8.95, 9.05); between ("low shelf at 10 kHz, dB", gainToDb (b.magnitude (fs, 10000)), -0.05, 0.05); }
    { Biquad b; b.highShelf (fs, 3000, 0.707, -9); between ("high shelf at 23 kHz, dB", gainToDb (b.magnitude (fs, 23000)), -9.05, -8.95); between ("high shelf at 20 Hz, dB", gainToDb (b.magnitude (fs, 20)), -0.05, 0.05); }
    { Biquad b; b.lowpass (fs, 1000, 0.7071); between ("low-pass at cutoff, dB", gainToDb (toneLevel (fs, 1000, 1000, [&] (double x) { return b.process (x); })), -3.05, -2.97); }
    { OnePole p; p.set (fs, 1000); between ("one-pole at cutoff, dB", gainToDb (toneLevel (fs, 1000, 1000, [&] (double x) { return p.low (x); })), -3.05, -2.97); }
    { Svf s; s.set (fs, 1000, 4); between ("state-variable low-pass at cutoff = Q", toneLevel (fs, 1000, 1000, [&] (double x) { return s.process (x).low; }), 3.97, 4.03); }

    for (int factor : { 2, 4, 8 })
    {
        Oversampler o; o.setFactor (factor);
        std::printf ("oversampling x%d\n", factor);
        between ("  passband 1 kHz, dB", gainToDb (toneLevel (fs, 1000, 1000, [&] (double x) { return o.process (x, [] (double v) { return v; }); })), -0.01, 0.01);
        o.reset(); between ("  passband 18 kHz, dB", gainToDb (toneLevel (fs, 18000, 18000, [&] (double x) { return o.process (x, [] (double v) { return v; }); })), -0.1, 0.1);
        // Cubing 11 kHz makes 33 kHz, which folds to 15 kHz without oversampling.
        o.reset(); between ("  alias of a cubed 11 kHz tone, dB", gainToDb (toneLevel (fs, 11000, 15000, [&] (double x) { return o.process (x, [] (double v) { return v * v * v; }); })), -200, -90);
    }

    {
        DelayLine d; d.prepare (4800); double worst = 0;
        for (int i = 0; i < 9600; ++i) { d.push (std::sin (2 * kPi * 1000 * i / fs)); if (i > 200) worst = std::max (worst, std::abs (d.read (100.37) - std::sin (2 * kPi * 1000 * (i - 100.37) / fs))); }
        between ("fractional delay error at 1 kHz", worst, 0, 1.0e-4);
    }
    {
        Lfo l; l.prepare (fs); l.setRate (2.0); double hi = -2, lo = 2; int up = 0; double prev = -1;
        for (int i = 0; i < 48000 * 5; ++i) { const double v = l.next(); hi = std::max (hi, v); lo = std::min (lo, v); up += prev < 0 && v >= 0; prev = v; }
        between ("LFO cycles in 5 s at 2 Hz", up, 9, 11); between ("LFO peak", hi, 0.9999, 1.0); between ("LFO trough", lo, -1.0, -0.9999);
    }
    { Envelope e; e.prepare (fs); e.set (10, 100); double v = 0; for (int i = 0; i < 480; ++i) v = e.process (1.0); between ("envelope after one attack time", v, 0.62, 0.64); }

    {
        RcBlock fx; fx.setParameter (0, 1.0f); fx.prepare (fs, 256);
        std::vector<float> l (48000), r (48000);
        const auto level = [&] (double f, bool stereo)
        {
            fx.reset();
            for (int i = 0; i < 48000; ++i) { l[(size_t) i] = (float) (0.5 * std::sin (2 * kPi * f * i / fs)); r[(size_t) i] = stereo ? 0.0f : l[(size_t) i]; }
            for (int i = 0; i < 48000; i += 256) { Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = std::min (256, 48000 - i); fx.process (b); }
            double p = 0, q = 0; for (int i = 24000; i < 48000; ++i) { p = std::max (p, (double) std::abs (l[(size_t) i])); q = std::max (q, (double) std::abs (r[(size_t) i])); }
            return std::pair (p, q);
        };
        between ("circuit block at 1.59 kHz, dB", gainToDb (level (1591.5, false).first / 0.5), -3.1, -2.95);
        between ("circuit block, silent right side stays silent", level (1000, true).second, 0, 1.0e-6);
        fx.setParameter (0, 0.5f); between ("circuit block, control reaches the pot, dB", gainToDb (level (100, false).first / 0.5), -6.2, -5.9);

        // The second channel starts as a copy of the first. That happens on the audio
        // thread, each time a mono signal turns into a stereo one.
        fx.reset();
        double apart = 0.0;
        const bench::AllocationWatch watch;
        for (int i = 0; i < 48000; ++i)
        {
            const bool stereo = (i / 1200) % 2 == 1;
            float a = (float) (0.5 * std::sin (2 * kPi * 100.0 * i / fs)), c = stereo ? a + 1.0e-7f : a;
            Block b; b.left = &a; b.right = &c; b.numSamples = 1; fx.process (b);
            apart = std::max (apart, (double) std::abs (a - c));
        }
        between ("mono, stereo, mono...: allocations", (double) watch.count(), 0, 0);
        between ("  the sides start from the same state", apart, 0, 1.0e-5);
    }
    {
        circuit::Circuit c; c.input ("i"); c.R ("i", "o", 1.0e3); c.R ("o", "0", 1.0e3); c.output ("o");
        c.prepare (fs); c.prepare (2 * fs); between ("a circuit can be prepared for another rate", c.process (1.0), 0.499999, 0.500001);
        bool refused = false;
        try { c.R ("o", "x", 1.0e3); } catch (const std::logic_error&) { refused = true; }
        between ("  but not extended after that", refused, 1, 1);
    }

    {
        // Different sides, then the same silence on both: each side has to fade from
        // where it was. Copying left over right would make the right side jump.
        RcBlock fx; fx.setParameter (0, 1.0f); fx.prepare (fs, 64);
        float l[64], r[64]; Block b; b.left = l; b.right = r; b.numSamples = 64;
        for (int k = 0; k < 400; ++k) { std::fill_n (l, 64, 0.5f); std::fill_n (r, 64, -0.5f); fx.process (b); }
        const float lastRight = r[63];
        std::fill_n (l, 64, 0.0f); std::fill_n (r, 64, 0.0f); fx.process (b);
        between ("sides stay apart when the inputs become equal", r[0] - lastRight, 0.0, 0.2);
        between ("  left side at the same moment", l[0], 0.3, 0.5);
        for (int k = 0; k < 400; ++k) { std::fill_n (l, 64, 0.1f); std::fill_n (r, 64, 0.1f); fx.process (b); }
        between ("  and join again: difference", std::abs (l[63] - r[63]), 0.0, 0.0);
    }

    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
