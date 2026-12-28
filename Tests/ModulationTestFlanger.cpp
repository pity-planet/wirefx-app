// The four flangers as whole blocks: sweep ends, oscillator speeds, regeneration,
// limiters, polarity and gate.
#include "ModulationTestTools.h"

#include <tuple>

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0, kStep = 0.001;

// Delay of the wet path at rest from two neighbouring tones; `circuit` is the phase
// the filters add between them, in seconds.
double restDelay (Unit& u, double hz, double filters, double settle)
{
    const double gap = 20.0;
    return -std::arg (response (u, hz + gap, 0.005, settle) / response (u, hz, 0.005, settle)) / (2.0 * kPi * gap) - filters;
}
template <typename Fn> double groupDelay (Fn&& h, double hz) { return -std::arg (h (hz + 20.0) / h (hz)) / (2.0 * kPi * 20.0); }

std::vector<double> sweepOf (Unit& u, double hz, double seconds, double circuitPhase, double about, double from = 0.05, int cycles = 2)
{
    u.settle();
    const Track t = follow (u.run (sine ((int) ((from + seconds) * kRate), kRate, hz, 0.005)).l, kRate, hz, cycles, 48, (int) (from * kRate));
    return delays (t, hz, circuitPhase, about);
}
// Speed of the sweep without knowing its curve: how long until the output repeats.
double repeatHz (Unit& u, double guess)
{
    // Fast sweeps: let the smoothing of the control voltage settle first.
    const int from = (int) (std::max (0.4 / guess, guess > 1.0 ? 2.0 : 0.0) * kRate);
    const double seconds = from / kRate + 2.2 / guess;
    u.settle();
    const Stereo out = u.run (sine ((int) (seconds * kRate), kRate, 700.0, 0.005));
    const Track t = follow (out.l, kRate, 700.0, 2, 48, from);
    std::vector<double> y; for (const auto& v : t.v) y.push_back (std::abs (v));
    double best = 1.0e30, at = 0.0;
    std::vector<double> miss;
    const int lo = (int) (0.7 / guess / kStep), hi = (int) (1.4 / guess / kStep);
    for (int lag = lo; lag <= hi; ++lag)
    {
        double e = 0.0; int n = 0;
        for (size_t i = 0; i + (size_t) lag < y.size() && n < (int) (0.7 / guess / kStep); ++i, ++n) e += std::pow (y[i] - y[i + (size_t) lag], 2.0);
        miss.push_back (e);
        if (e < best) { best = e; at = lag; }
    }
    const size_t k = (size_t) (at - lo);
    if (k > 0 && k + 1 < miss.size()) { const double a = miss[k - 1], b = miss[k], c = miss[k + 1]; if (a + c > 2.0 * b) at += 0.5 * (a - c) / (a - 2.0 * b + c); }
    return 1.0 / (at * kStep);
}
double loudness (Unit& u, double amp, double seconds = 2.0)
{
    u.settle();
    const int n = (int) (seconds * kRate);
    return db (rms (u.run (noise (n, amp)).l, n / 2, n / 2));
}

void slate()
{
    std::printf ("--- slate flanger\n");
    const Nodal in ("V in\nC in a 33n\nR a b 1k\nC b 0 51p\nR b 0 470k\nF b e\nC e p 1u\nR p 0 10k\nO p m o\nR m o 10k\nR m g 1k\nC g 0 33n");
    const Nodal limiter ("V in\nR in m 150k\nO 0 m o\nR m o 100k\nC m o 100p\nR m d 27k\nR d o 8.985M\nR o s 1k\nC s 0 10n\nC s i 100n\nR i 0 100k");
    const Nodal rec ("V in\nR in w 1.6k\nR w 0 18.4k\nC w a 100n\nR a b 30k\nC b 0 6.8n\nR b m 5.1k\nR b o 30k\nC m o 150p\nO 0 m o\nR o x 7.5k\nC x q 6.8n\nR x y 2.4k\nC y 0 3.3n\nF y q");
    const Nodal mix ("V wet\nR wet m 82k\nO 0 m o\nR m o 100k\nR m d 10k\nC d o 3.3n\nC o q 1u\nR q 0 10k");
    const auto wet = [&] (double f) { return resampled (f, { 2 }) * in.at (f, "o") * limiter.at (f, "i") * rec.at (f, "q") * mix.at (f, "q"); };

    Unit u ("slate-flanger");
    u.set ("mix", 100).set ("regen", 0).set ("width", 0).set ("level", 0);
    for (auto [manual, want, lo, hi] : { std::tuple (10.0, 0.512, 0.4, 0.62), std::tuple (0.0, 12.8, 10.0, 17.0) })
    {
        u.set ("manual", manual);
        const double d = 1000.0 * restDelay (u, 500.0, groupDelay (wet, 500.0), 2.5);
        within (text ("delay at Manual %.0f, ms", manual), d, want + 0.0, 2.0);
        between (text ("delay at Manual %.0f, ms (specification)", manual), d, lo, hi);
    }
    u.set ("width", 6).set ("manual", 4).set ("mix", 50);
    for (auto [knob, want] : { std::pair (0.0, 0.0881), std::pair (5.0, 0.5577), std::pair (10.0, 9.456) })
    {
        // 100k / 75k / (4 R 7.5u), R = 4.7k and what audio taper leaves of 500k.
        u.set ("speed", knob);
        within (text ("oscillator at Speed %.0f, Hz (specification: 0.088 to 9.5)", knob), repeatHz (u, want), want, 2.0);
    }
    // Slow full sweep: equal times are equal ratios.
    u.set ("mix", 100).set ("width", 10).set ("speed", 0).set ("regen", 0);
    const auto d = sweepOf (u, 100.0, 13.0, std::arg (wet (100.0)), 2.56e-3, 0.05);
    const Swing s = swing (d, kStep);
    between ("ratio of longest to shortest delay (reported 20 to 33)", s.high / s.low, 20.0, 27.0);
    // At the start the triangle is in the middle, a quarter turn later at its end.
    const double quarter = 0.25 / 0.0881, eighth = 0.5 * quarter;
    const auto at = [&d] (double t) { return d[(size_t) ((t - 0.06) / kStep)]; };
    // The smoothing of 0.22 s shifts the straight stretch.
    within ("falling half: ratio over one eighth of a turn against the next", at (quarter + 0.9 + eighth) / at (quarter + 0.9), at (quarter + 0.9 + 2.0 * eighth) / at (quarter + 0.9 + eighth), 6.0);

    // Regeneration rings but stays put, at any level.
    Unit w ("slate-flanger");
    w.set ("regen", 10).set ("width", 0).set ("manual", 6);
    Signal click (96000); click[10] = 0.2f;
    w.settle();
    const Stereo ring = w.run (click);
    between ("full Regen: the ring dies away, dB from 0.05 to 1.5 s", db (rms (ring.l, 72000, 4800) / rms (ring.l, 480, 4800)), -120.0, -20.0);
    const double quiet = loudness (w, 0.01), loud = loudness (w, 1.0);
    between ("full Regen, 40 dB more in, this much more out: the limiter works, dB", loud - quiet, 15.0, 35.0);
}

void longRange()
{
    std::printf ("--- long-range flanger\n");
    const Nodal in ("V in\nC in a 10n\nR a p 1k\nR p 0 1M\nO p m o\nR m o 30k\nR m b 30k\nC b 0 4.7u\nR m c 2.7k\nC c 0 10n");
    const Nodal sum ("V in\nR in k 20k\nR k d 17.97M\nC d 0 2.2u\nR k x 27k\nC x m 0.47u\nO 0 m o\nR m o 47k\nC m o 100p\nR o i 1k\nC i 0 10n");
    const Nodal rec ("V in\nR in a 25k\nC a b 100n\nR b m 22k\nO 0 m r\nR m r 43k\nC m r 100p\nR r g 10k\nR g 0 1M\nR g s 10k\nR g t 10k\nR t 0 1\nO t s q\nR s q 30k\nR q x 22k\nC x o 1.5n\nR x y 68k\nC y 0 510p\nF y o");
    const Nodal mix ("V wet\nR wet m 68k\nO 0 m o\nR m o 27k\nR m d 5.1k\nC d o 10n\nC o q 1u\nR q 0 100k");
    const auto wet = [&] (double f) { return resampled (f, { 2 }) * in.at (f, "o") * sum.at (f, "i") * rec.at (f, "o") * mix.at (f, "q"); };

    Unit u ("long-range-flanger");
    u.set ("mix", 100).set ("enhance", 0).set ("range", 0).set ("threshold", 10).set ("level", 0);
    double worst = 0.0;
    u.set ("manual", 7);
    for (double f : { 100.0, 400.0, 1500.0, 4000.0, 7000.0 }) worst = std::max (worst, std::abs (db (std::abs (response (u, f, 0.005, 1.0))) - db (std::abs (wet (f)))));
    between ("wet path, 100 Hz to 7 kHz, worst error in dB", worst, 0.0, 0.5);
    for (auto [manual, want] : { std::pair (0.0, 14.7), std::pair (10.0, 0.394) })
    {
        u.set ("manual", manual);
        within (text ("delay at Manual %.0f, ms (factory test sheet)", manual), 1000.0 * restDelay (u, 500.0, groupDelay (wet, 500.0), 1.0), want, 2.0);
    }
    u.set ("mix", 50).set ("range", 8).set ("manual", 4);
    for (auto [knob, want] : { std::pair (0.0, 1.0 / 25.0), std::pair (10.0, 10.0) })
    {
        u.set ("speed", knob);
        if (knob == 0.0)
        {
            // 25 s of sweep: watch the delay instead and time a quarter of the turn.
            u.set ("mix", 100).set ("range", 10);
            const auto d = sweepOf (u, 100.0, 8.0, std::arg (wet (100.0)), 2.4e-3);
            size_t low = 0; for (size_t i = 0; i < d.size(); ++i) if (d[i] < d[low]) low = i;
            within ("time from the middle to the end of the slowest sweep, s (25 / 4)", 0.06 + (double) low * kStep, 6.25, 3.0);
            u.set ("mix", 50).set ("range", 8);
        }
        else within ("oscillator at Speed 10, Hz (owner's manual)", repeatHz (u, want), want, 2.0);
    }
    // One millisecond: Even has its first notch at 500 Hz, Odd a peak there. The filters
    // of the wet path add to the delay, so the clock is set for 1 ms in all.
    u.set ("range", 0).set ("enhance", 0);
    const double filters = -std::arg (wet (500.0) / resampled (500.0, { 2 }) / in.at (500.0, "o") / sum.at (500.0, "o") / Nodal ("V dry\nR dry m 68k\nO 0 m o\nR m o 27k\nR m d 5.1k\nC d o 10n\nC o q 1u\nR q 0 100k").at (500.0, "q")) / (2.0 * kPi * 500.0);
    u.set ("manual", 10.0 * std::log (512.0 / (1.0e-3 - filters) / 34.8e3) / std::log (1.3e6 / 34.8e3));
    const auto level = [&u] (double f) { return db (std::abs (response (u, f, 0.005, 1.0))); };
    double best = 1.0e9, at = 0.0;
    for (double f = 440.0; f <= 560.0; f += 4.0) { const double g = level (f); if (g < best) { best = g; at = f; } }
    within ("Even: first notch at 1 ms, Hz (owner's manual)", at, 500.0, 2.0);
    const double even = level (500.0);
    u.set ("harmonics", 1);
    const double odd = level (500.0);
    between ("Odd: 500 Hz against Even, dB", odd - even, 15.0, 80.0);
    between ("Odd: no bass left, 60 Hz against 500 Hz, dB", level (60.0) - odd, -40.0, -8.0);
    // Gate. 25 mV peak to peak at the jack, THRESHOLD closed: 10 or less come out of the wet path.
    u.set ("harmonics", 0).set ("mix", 100).set ("threshold", 0).set ("manual", 5);
    const auto millivolts = [&u] (double peakToPeak) { u.settle(); return 2000.0 * kFull * peak (u.run (sine (96000, kRate, 1000.0, peakToPeak / 2000.0 / kFull)).l, 48000, 48000); };
    between ("gate closed: wet output for 25 mVpp, mVpp (factory test sheet)", millivolts (25.0), 0.0, 10.0);
    between ("gate open: wet output for 200 mVpp, mVpp", millivolts (200.0), 60.0, 200.0);
    u.set ("threshold", 10);
    between ("gate at 10: wet output for 25 mVpp, mVpp", millivolts (25.0), 10.0, 30.0);
    // Limiter: two diodes in series each way in front of the delay line.
    u.set ("enhance", 10).set ("mix", 50).set ("manual", 6);
    const double quiet = loudness (u, 0.01), loud = loudness (u, 1.0);
    between ("full Enhance, 40 dB more in, this much more out, dB", loud - quiet, 12.0, 32.0);
    u.settle();
    Signal click (96000); click[10] = 0.2f;
    const Stereo ring = u.run (click);
    between ("full Enhance: the ring dies away, dB from 0.05 to 1.5 s", db (rms (ring.l, 72000, 4800) / rms (ring.l, 480, 4800)), -160.0, -15.0);
}

// `fast`: the shortest delay the clock can do, in ms.
void matrix (const char* name, const char* range, const char* resonance, double lowest, double highest, double matrixVolts, double leg, double fast = 0.0)
{
    std::printf ("--- %s\n", name);
    Unit u (name);
    u.set ("blend", 100).set (resonance, 0).set (range, 10).set ("matrix", 1);
    // FILTER MATRIX: 1.73 V times 1 + 100k / leg at the comparator, 1.73 V with RANGE down.
    // The clock's straight line runs from the oscillator's lowest to its highest voltage.
    const double middle = 15.0 * 32.2 / 71.2, v0 = (middle - 2.25) * 27.0 / 74.0, v1 = (middle + 2.25) * 27.0 / 74.0, gain = 100.0e3 / leg;
    const double bottom = v0 + gain * (v0 - matrixVolts), top = v1 + gain * (v1 - matrixVolts);
    const auto wanted = [&] (double volts) { return lowest + (highest - lowest) * (volts - bottom) / (top - bottom); };
    double reference = 0.0;
    for (double knob : { 0.0, 5.0, 10.0 })
    {
        u.set (range, knob);
        // The difference between two settings leaves the filters out.
        const double d = 1000.0 * restDelay (u, 1000.0, 0.0, 1.0), want = wanted (matrixVolts * (1.0 + gain * knob / 10.0));
        if (knob == 0.0) { reference = d - want; between ("filters in the wet path, ms", reference, 0.0, 0.25); }
        else within (text ("Filter Matrix: delay at Range %.0f, ms", knob), d - reference, want, 2.0);
    }
    // It stands still: the output of a steady tone does not change in ten seconds.
    u.set (range, 5).set ("blend", 50).settle();
    const Stereo still = u.run (sine ((int) (11.0 * kRate), kRate, 800.0, 0.005));
    const Complex a = tone (still.l, (int) (0.8 * kRate), 4800, kRate, 800.0), b = tone (still.l, (int) (10.8 * kRate), 4800, kRate, 800.0);
    between ("Filter Matrix: change of the comb in 10 s, percent", 100.0 * std::abs (a - b) / std::abs (a), 0.0, 0.5);

    u.set ("matrix", 0).set (range, 10);
    for (auto [knob, want] : { std::pair (5.0, 0.2946), std::pair (10.0, 11.66) })
    {
        u.set ("rate", knob);
        // 30k / 10k / (4 R 16.5u), R = 3.9k and what audio taper leaves of 1M.
        within (text ("oscillator at Rate %.0f, Hz (specification: 0.045 to 11.7)", knob), repeatHz (u, want), want, 2.0);
    }
    // Slowest sweep, 22 s: from the middle to the longest delay is a quarter of it.
    u.set ("rate", 0).set ("blend", 100);
    const auto d = sweepOf (u, 100.0, 17.5, 0.0, 1.0e-3 * wanted (middle * 27.0 / 74.0 * (1.0 + gain) - gain * matrixVolts), 0.05, 1);
    size_t high = 0, low = 0;
    for (size_t i = 0; i < d.size(); ++i) { if (d[i] > d[high]) high = i; if (d[i] < d[low]) low = i; }
    within ("oscillator at Rate 0, Hz (specification 0.0453)", 0.5 / (((double) low - (double) high) * kStep), 0.0453, 3.0);
    // The couplings turn the phase at 100 Hz by a constant, which the difference removes.
    within ("sweep from end to end, ms", 1000.0 * (d[high] - d[low]), highest - std::max (lowest, fast), 4.0);
    // Straight in time: half way up after half of the way.
    within ("linear sweep: delay half way between the ends", 1000.0 * (d[high] - d[(high + low) / 2]), 0.5 * (highest - lowest), 6.0);

    u.set (resonance, 10).set ("blend", 50).set (range, 3).set ("matrix", 1).settle();
    Signal click (96000); click[10] = 0.2f;
    const Stereo ring = u.run (click);
    between ("full feedback rings and dies away, dB from 0.05 to 1.5 s", db (rms (ring.l, 72000, 4800) / rms (ring.l, 480, 4800)), -160.0, -15.0);
}

void against()
{
    std::printf ("--- glass against battery\n");
    // Direct sound only, no feedback. The specification gives -14.4 dB for the battery
    // version; the input coupling adds a little.
    const std::string lift = "R e f 470\nR f m 4.7k\nC f m 47n\nR m o 5.6k\nC m o 1n\nO 0 m o\n";
    const Nodal glass ("V in\nC in a 27n\nR a m1 390k\nR m1 o1 390k\nO 0 m1 o1\nC o1 b 33n\nR b m2 100k\nR m2 i 100k\nC m2 i 56p\nR p2 0 100k\nR p2 c 240k\nC c i 500p\nO p2 m2 i\nC i d 100n\nR d m3 160k\nR m3 q 100k\nR m3 e 68k\nC e q 1n\nC m3 q 180p\nO 0 m3 q"), batteryIn ("V in\nC in c 39n\nR c 0 270k\nF c e\n" + lift);
    // Blend at 0 leads the 8.2k to ground.
    const Nodal batteryOut ("V dry\nR 0 x 8.2k\nC dry d 22n\nR d x 13k\nR x y 510\nC y 0 47n\nR x 0 1M");
    const double paper[2] { glass.gain (50.0, "q") - glass.gain (1000.0, "q"),
                            batteryIn.gain (50.0, "o") + batteryOut.gain (50.0, "x") - batteryIn.gain (1000.0, "o") - batteryOut.gain (1000.0, "x") };
    int i = 0;
    for (const char* name : { "glass-flanger", "battery-flanger" })
    {
        Unit u (name); u.set ("blend", 0).set (i == 0 ? "color" : "feedback", 0);
        near (std::string (name) + ": direct sound at 50 Hz against 1 kHz, dB", db (std::abs (response (u, 50.0, 0.005))) - db (std::abs (response (u, 1000.0, 0.005))), paper[i], 0.3);
        ++i;
    }
}
} // namespace

int main()
{
    slate();
    longRange();
    // Measured on a unit of 1979 with the sweep stopped: 0.55 ms with RANGE down. The maker sets
    // 35 kHz at its chip of 512 stages with RANGE up, 7.31 ms. On that line the sweep ends here:
    const double volt = (7.31 - 0.55) / (15.0 * 8.2 / 71.2 * 100.0 / 22.0), rest = 15.0 * 8.2 / 71.2, middle = 15.0 * 32.2 / 71.2;
    const auto end = [&] (double side) { const double v = (middle + side * 2.25) * 27.0 / 74.0; return 0.55 + volt * (v + 100.0 / 22.0 * (v - rest) - rest); };
    matrix ("glass-flanger", "range", "color", end (-1.0), end (1.0), rest, 22.0e3, 0.3);
    matrix ("battery-flanger", "range", "feedback", 0.4, 6.0, 15.0 * 8.2 / 71.2, 39.0e3);
    against();
    return finish();
}
