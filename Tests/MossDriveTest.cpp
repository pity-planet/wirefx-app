// Compares the example block with a transfer function solved separately by hand.
#include "../Source/dsp/core/CircuitEffect.h"

#include <chrono>
#include <complex>
#include <cstdio>

namespace mr { void addMossDrive (Registry&); }
using namespace mr;
using C = std::complex<double>;

namespace
{
int failed = 0, total = 0;
void between (const char* name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-46s %-12.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name, got, lo, hi);
}

C par (C a, C b) { return a * b / (a + b); }

// Small-signal gain with ideal op-amps; the diodes are their zero-bias resistance.
C theory (double f, double drive, double tone, double level, bool afterClipperOnly = false)
{
    using circuit::Taper; using circuit::taperFraction;
    const C s (0.0, 2.0 * dsp::kPi * f);
    const auto cap = [&] (double c) { return 1.0 / (s * c); };
    const C h1 = 510.0e3 / (510.0e3 + cap (20.0e-9));
    const C h2 = 10.0e3 / (10.0e3 + cap (1.0e-6));
    const double rd = 1.752 * circuit::kVt / 2.52e-9 / 2.0;
    const double rf = 51.0e3 + 500.0e3 * taperFraction (Taper::audio, drive) + 1.0;
    const C h3 = 1.0 + par (par (rf, cap (62.3e-12)), rd) / (4.7e3 + cap (47.0e-9));
    const double gp = 1.0 / (20.0e3 * tone + 1.0), gm = 1.0 / (20.0e3 * (1.0 - tone) + 1.0);
    const C shunt = 1.0 / (220.0 + cap (220.0e-9));
    const C w = (gp + gm) / (gp + gm + shunt);                                   // wiper / input node
    const C q = 1.0e-3 / (1.0e-3 + s * 220.0e-9 + 1.0e-4 + (1.0 - w) * gp);      // input node / clipper output
    const C h4 = q * (1.0 + 1.0e3 * (1.0 - w) * gm);
    const double k = level;                                                      // a straight track: parts lists of the TS808 and a tracing of a TS9
    const double low = par (100.0e3 * k + 1.0, 510.0e3).real(), high = 100.0e3 * (1.0 - k) + 1.0;
    const C h5 = low / (low + high + 1.0e3 + cap (1.0e-6));
    return afterClipperOnly ? h4 * h5 : h1 * h2 * h3 * h4 * h5;
}

struct Run { double fundamental, thd, dc, seconds; };
Run measure (Effect& fx, double fs, double f, double amp)
{
    const int n = (int) fs, settle = n / 2;
    std::vector<float> l ((size_t) (n + settle)), r;
    for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (amp * std::sin (2.0 * dsp::kPi * f * (double) i / fs));
    r = l; fx.reset();
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < l.size(); i += 128) { Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min<size_t> (128, l.size() - i); fx.process (b); }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    double h[8] {}, dc = 0;
    for (int k = 1; k < 8; ++k) { double re = 0, im = 0; for (int i = settle; i < settle + n; ++i) { const double p = 2.0 * dsp::kPi * f * k * i / fs; re += l[(size_t) i] * std::cos (p); im += l[(size_t) i] * std::sin (p); } h[k] = 2.0 * std::hypot (re, im) / n; }
    for (int i = settle; i < settle + n; ++i) dc += l[(size_t) i] / n;
    double sum = 0; for (int k = 2; k < 8; ++k) sum += h[k] * h[k];
    return { h[1], std::sqrt (sum) / h[1], dc, secs / ((n + settle) / fs) };
}
} // namespace

int main()
{
    Registry reg; addMossDrive (reg);
    const double fs = 48000.0;
    auto fx = reg.find ("drive.moss")->create();
    const auto& ps = reg.find ("drive.moss")->info.params;
    const auto set = [&] (double d, double t, double l) { fx->setParameter (0, (float) (d * 10)); fx->setParameter (1, (float) (t * 10)); fx->setParameter (2, (float) (l * 10)); };

    set (0, 0.5, 1); fx->prepare (fs, 128);
    double worst = 0;
    for (double d : { 0.0, 0.5, 1.0 }) for (double t : { 0.0, 0.5, 1.0 }) for (double f : { 60.0, 250.0, 720.0, 2000.0, 6000.0 })
    {
        set (d, t, 0.8); fx->reset();
        const double got = dsp::gainToDb (measure (*fx, fs, f, 1.0e-5).fundamental / 1.0e-5), want = dsp::gainToDb (std::abs (theory (f, d, t, 0.8)));
        if (std::abs (got - want) > 0.25) std::printf ("      drive %.1f tone %.1f %5.0f Hz: %.2f dB, theory %.2f dB\n", d, t, f, got, want);
        worst = std::max (worst, std::abs (got - want));
    }
    between ("largest error against theory, dB (45 points)", worst, 0, 0.25);

    for (size_t i = 0; i < ps.size(); ++i) fx->setParameter ((int) i, ps[i].def);
    fx->reset();
    // The clean signal is added to the clipped one, so THD in percent falls again at
    // high level. The harmonics themselves have to grow while the gain drops.
    double last = 0, lastGain = 1.0e9; bool rising = true, compressing = true;
    for (double db : { -60.0, -40.0, -24.0, -12.0 })
    {
        const Run r = measure (*fx, fs, 220.0, dsp::dbToGain (db));
        std::printf ("      220 Hz at %5.0f dBFS: gain %6.2f dB, THD %6.2f %%, DC %.1e, CPU %.2f %%\n", db, dsp::gainToDb (r.fundamental) - db, 100 * r.thd, r.dc, 100 * r.seconds);
        const double harmonics = r.thd * r.fundamental, gain = r.fundamental / dsp::dbToGain (db);
        rising = rising && harmonics > last; last = harmonics;
        compressing = compressing && gain < lastGain; lastGain = gain;
    }
    between ("harmonics grow with level", rising, 1, 1);
    between ("gain falls with level", compressing, 1, 1);
    // At full drive the clipper is nearly a square wave of one diode drop, 0.4 to 0.6 V,
    // whose fundamental is 4 / pi times that. Undo the tone stage to see it.
    fx->setParameter (0, 10.0f); fx->setParameter (1, 5.0f); fx->setParameter (2, 10.0f); fx->reset();
    const Run hard = measure (*fx, fs, 1000.0, dsp::dbToGain (-40.0));
    between ("fundamental at the clipper, volts", hard.fundamental * kFullScaleVolts / std::abs (theory (1000.0, 1.0, 0.5, 1.0, true)), 0.45, 0.80);
    for (size_t i = 0; i < ps.size(); ++i) fx->setParameter ((int) i, ps[i].def);
    fx->reset();
    const Run loud = measure (*fx, fs, 220.0, dsp::dbToGain (-20.0));
    between ("DC offset", std::abs (loud.dc), 0, 1.0e-3);
    // The best of several runs: other programs may be busy as well.
    double least = loud.seconds;
    for (int i = 0; i < 7; ++i) least = std::min (least, measure (*fx, fs, 220.0, dsp::dbToGain (-20.0)).seconds);
    between ("CPU share of one core, %", 100 * least, 0, 8);
    const auto& st = static_cast<CircuitEffect&> (*fx).solverStats();
    between ("solver failures", (double) st.failures, 0, 0);
    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
