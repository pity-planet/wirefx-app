// The spring tanks against the physics of a coil and the numbers of their specification.
#include "ReverbTestTools.h"
#include "../Source/dsp/effects/reverb/Springs.h"

using namespace reverbtest;

namespace
{
// Bending waves along a thin curved rod, w ~ b |k2 - b2| / sqrt (b2 + k2): group delay
// at x times the highest frequency they reach, against that at low frequencies. Worked
// out by finite differences, without the family's formula.
double rod (double x)
{
    const auto w = [] (double b) { return b * std::abs (1.0 - b * b) / std::sqrt (1.0 + b * b); };
    double top = 0.0, at = 0.0;
    for (double b = 0.0; b < 0.9; b += 1.0e-5) if (w (b) > top) { top = w (b); at = b; }
    double b = 0.0;
    while (b < at && w (b) < x * top) b += 1.0e-5;
    return (w (1.0e-4) / 1.0e-4) / ((w (b + 1.0e-5) - w (b - 1.0e-5)) / 2.0e-5);
}

// Delay of a frequency through the first pass: slope of the phase of what comes before `untilMs`.
double delayAt (const Signal& h, double hz, double untilMs)
{
    Complex a = 0.0, b = 0.0;
    const auto n = (size_t) (untilMs * 48.0);
    for (size_t i = 0; i < n; ++i)
    {
        // The end is faded, not cut: the slowest part of the chirp is still under way.
        const double fade = i > n * 3 / 4 ? 0.5 + 0.5 * std::cos (kPi * (double) (i - n * 3 / 4) / ((double) n / 4.0)) : 1.0;
        const Complex v = std::polar (h[i] * fade, -2.0 * kPi * hz * (double) i / 48000.0); a += v; b += v * ((double) i / 48.0);
    }
    return (b / a).real();
}

Signal firstPass (const mr::reverb::Coil& coil)
{
    mr::reverb::SpringBank bank; bank.prepare (48000.0, 0.12, 1); bank.set (&coil, 1); bank.decay (0, 100.0, 1.0, 0.98);
    Signal h;
    for (int i = 0; i < 12000; ++i) { float y[4] {}; bank.process (i == 0 ? 1.0f : 0.0f, y); h.push_back (y[0]); }
    return h;
}

// Round trips show as peaks of the autocorrelation of the low end.
std::vector<double> correlogram (Signal h, double low, double high, double longestMs)
{
    for (double q : { 0.541196, 1.306563 }) { Biquad::make (Biquad::low, 48000.0, high, q).run (h); Biquad::make (Biquad::high, 48000.0, low, q).run (h); }
    std::vector<double> r;
    for (int lag = 0; lag < (int) (longestMs * 48.0); ++lag) { double s = 0.0; for (size_t i = 0; i + (size_t) lag < h.size(); i += 3) s += h[i] * h[i + (size_t) lag]; r.push_back (s); }
    return r;
}
// Place of the highest value within `reach` ms of `ms`, and its height against lag 0.
Peak tripNear (const std::vector<double>& r, double ms, double reach)
{
    int best = (int) ((ms - reach) * 48.0);
    for (int i = best; i <= (int) ((ms + reach) * 48.0) && i < (int) r.size(); ++i) if (r[(size_t) i] > r[(size_t) best]) best = i;
    return { best / 48.0, r[(size_t) best] / r[0] };
}

void coil()
{
    using namespace mr::reverb;
    const double table[7][2] { { 0.1, 1.005 }, { 0.25, 1.033 }, { 0.5, 1.157 }, { 0.7, 1.406 }, { 0.8, 1.675 }, { 0.9, 2.304 }, { 0.95, 3.211 } };
    double worst = 0.0, printed = 0.0;
    for (const auto& t : table) { worst = std::max (worst, std::abs (coilDelay (t[0]) / rod (t[0]) - 1.0)); printed = std::max (printed, std::abs (coilDelay (t[0]) / t[1] - 1.0)); }
    between ("coil: group delay against the rod equation, worst of 7", worst, 0.0, 0.005);
    between ("coil: and against the table of the specification", printed, 0.0, 0.005);

    // Every spring in use: the chain follows the coil within 1 ms rms up to 0.9 of the transition.
    const Coil all[7] { { 0.033, 4100 }, { 0.037, 4300 }, { 0.041, 4500 }, { 0.024, 5200 }, { 0.031, 5600 }, { 0.038, 5000 }, { 0.046, 5400 } };
    for (const Coil& c : all)
    {
        SpringBank bank; bank.prepare (48000.0, 0.05, 1); bank.set (&c, 1);
        double e = 0.0; int n = 0;
        for (double x = 0.05; x <= 0.9; x += 0.025, ++n) { const double d = bank.fit (0).delay (2.0 * reverbtest::kPi * x * c.transition / bank.innerRate()) / bank.innerRate() - c.seconds * rod (x); e += d * d; }
        between ("coil of " + std::to_string ((int) std::lround (1000 * c.seconds)) + " ms: chain of " + std::to_string (bank.fit (0).sections) + " against the wire, ms rms", 1000.0 * std::sqrt (e / n), 0.0, 1.0);
    }
}

void arrivals (const std::string& id, const mr::reverb::Coil& c, const double (&want)[3])
{
    const Signal h = firstPass (c);
    const double hz[3] { 500.0, 2000.0, 3000.0 };
    for (int i = 0; i < 3; ++i) close (id + ": " + std::to_string ((int) hz[i]) + " Hz comes through one spring after, ms", delayAt (h, hz[i], 2.9 * 1000.0 * c.seconds), want[i], 1.5);
}

void comboSpring()
{
    const std::string id = "reverb.combo-spring";
    arrivals (id, { 0.033, 4100.0 }, { 33.3, 37.9, 48.6 });
    Unit u (id); u.wet().set ("density", 5);
    const Pair h = u.impulse (5.0);
    for (int b : { 2, 3, 4 }) share (id + ": decay at " + std::to_string ((int) kBand[b]) + " Hz, s", bandDecay (h, kBand[b]), 3.2, 0.10);
    for (int b : { 2, 3, 4, 5 }) share (id + ": display against the sound at " + std::to_string ((int) kBand[b]) + " Hz", u.fx().readout (b) / bandDecay (h, kBand[b]), 1.0, 0.10);
    const auto p = spectrum (h.l, 48000.0, 0.0, 262144);
    const auto mean = [&p] (double from, double to) { double s = 0.0; int n = 0; for (size_t k = (size_t) (from * 262144 / 48000); k < (size_t) (to * 262144 / 48000); ++k, ++n) s += p[k]; return powerDb (s / n); };
    close (id + ": 100 Hz against 1 kHz, dB", mean (85, 118) - mean (850, 1180), -21.8, 2.0);
    const auto r = correlogram (h.l, 150.0, 700.0, 100.0);
    for (double ms : { 66.0, 82.0 }) { const Peak q = tripNear (r, ms, 4.0); close (id + ": round trip, ms", q.ms, ms, 2.0); between (id + ": and how clear it is", q.height, 0.15, 1.0); }
    checkDucker (id);
    // The time knob over its range.
    for (double t : { 0.5, 1.5, 8.0 }) { Unit v (id); v.wet().set ("time", t); const Pair g = v.impulse (t * 1.2 + 0.5); share (id + ": decay at 1 kHz with Time " + std::to_string (t).substr (0, 3), bandDecay (g, 1000.0), v.fx().readout (3), 0.10); }
}

void dripTank()
{
    const std::string id = "reverb.drip-tank";
    const double trips[3] { 66.0, 82.0, 74.0 };
    for (int count = 1; count <= 3; ++count)
    {
        Unit u (id); u.wet().set ("springs", count).set ("drip", 0).set ("dwell", 0);
        const auto r = correlogram (u.impulse (4.0, 0.05).l, 150.0, 700.0, 100.0);
        for (int k = 0; k < 3; ++k)
        {
            const Peak q = tripNear (r, trips[k], 2.0);
            const std::string what = id + ": " + std::to_string (count) + " spring(s), round trip of " + std::to_string ((int) trips[k]) + " ms";
            if (k < count) { close (what + " at", q.ms, trips[k], 2.0); between (what + ", height", q.height, 0.15, 1.0); }
            else between (what + " is not there, height", q.height, -1.0, 0.12);
        }
    }
    {
        // What the 41 ms spring adds at 1.5 against what it adds at 2.
        Pair h[3]; const double count[3] { 1.0, 1.5, 2.0 };
        for (int k = 0; k < 3; ++k) { Unit u (id); u.wet().set ("springs", count[k]).set ("drip", 0).set ("dwell", 0); h[k] = u.impulse (4.0, 0.02); }
        double part = 0.0, whole = 0.0;
        for (size_t i = 0; i < h[0].size(); ++i) { const double a = h[1].l[i] - h[0].l[i], b = h[2].l[i] - h[0].l[i]; part += a * a; whole += b * b; }
        close (id + ": the 41 ms spring at Spring Count 1.5 against 2, dB", powerDb (part / whole), -3.0, 0.5);
    }
    {
        double e[2];
        for (int k = 0; k < 2; ++k)
        {
            // A picked note: attack within a millisecond, then a slow fall.
            Unit u (id); u.wet().set ("springs", 2).set ("dwell", 0).set ("drip", 100 * k); u.reset();
            Signal x (24000);
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / 48000.0; for (int n = 1; n < 24; ++n) x[i] += 0.004 / n * std::sin (2.0 * kPi * 196.0 * n * t) * std::exp (-t * (4.0 + n)) * std::min (1.0, t / 0.001); }
            const Pair h = u.run (x);
            Signal b = h.l; for (double q : { 0.541196, 1.306563 }) { Biquad::make (Biquad::high, 48000.0, 2500.0, q).run (b); Biquad::make (Biquad::low, 48000.0, 3900.0, q).run (b); }
            e[k] = powerDb (energy (b, 48000.0, 0.0, 0.15));
        }
        between (id + ": Drip 0 to 100, 2.5 to 3.9 kHz in the first 150 ms, dB", e[1] - e[0], 10.0, 16.0);
    }
    {
        double t[2];
        for (int k = 0; k < 2; ++k)
        {
            Unit u (id); u.wet().set ("dwell", 100 * k); u.reset();
            Signal x (48000 * 6);
            for (size_t i = 0; i < x.size(); ++i) { const double s = (double) i / 48000.0; x[i] = 0.3 * std::sin (2.0 * kPi * 330.0 * s) * std::exp (-s * 1.6); }
            const Pair h = u.run (x);
            double loudest = 0.0; std::vector<double> e;
            for (double s = 0.0; s < 5.9; s += 0.05) { e.push_back (energy (h, s, s + 0.05)); loudest = std::max (loudest, e.back()); }
            size_t i = e.size(); while (i > 0 && e[i - 1] < 1.0e-4 * loudest) --i;
            t[k] = 0.05 * (double) i;
        }
        between (id + ": time to fall 40 dB, Dwell 100 against 0", t[1] / t[0], 1.4, 4.0);
    }
    Unit u (id); u.wet();
    const Pair h = u.impulse (4.0, 0.02);
    for (int b : { 2, 3, 4 }) share (id + ": decay at " + std::to_string ((int) kBand[b]) + " Hz against the display, s", bandDecay (h, kBand[b]), u.fx().readout (b), 0.10);
}

void boxedSprings()
{
    const std::string id = "reverb.boxed-springs";
    arrivals (id, { 0.024, 5200.0 }, { 24.1, 26.0, 29.5 });
    Unit u (id); u.wet();
    const Pair h = u.impulse (5.0);
    for (int b : { 2, 3, 4 }) { share (id + ": decay at " + std::to_string ((int) kBand[b]) + " Hz, s", bandDecay (h, kBand[b]), 3.0, 0.10); share (id + ": display there, s", u.fx().readout (b), bandDecay (h, kBand[b]), 0.10); }
    between (id + ": correlation of the sides", std::abs (correlation (h, 0.1, 0.6)), 0.0, 0.2);
    {
        // Eight places along each wire send 2 to 6 % back. Between the first arrivals, at 24
        // and 38 ms, and the third way through the shorter spring at 72 ms there would be
        // nothing else below 2 kHz.
        Unit v (id); v.wet();
        Signal l = v.impulse (0.4).l;
        for (double q : { 0.541196, 1.306563 }) Biquad::make (Biquad::low, 48000.0, 1200.0, q).run (l);
        const double wait = 0.020;
        between (id + ": what the wire scatters back between the repeats, dB", powerDb (energy (l, 48000.0, wait + 0.048, wait + 0.068) / energy (l, 48000.0, wait + 0.022, wait + 0.043)), -32.0, -14.0);
    }
    const auto p = spectrum (h.l, 48000.0, 0.0, 262144);
    const auto mean = [&p] (double from, double to) { double s = 0.0; int n = 0; for (size_t k = (size_t) (from * 262144 / 48000); k < (size_t) (to * 262144 / 48000); ++k, ++n) s += p[k]; return powerDb (s / n); };
    close (id + ": 100 Hz against 1 kHz, dB", mean (85, 118) - mean (850, 1180), 0.0, 3.0);
    // Distortion of the drive. A harmonic may sit on a resonance and the tone in a gap,
    // so several tones are tried and the powers added up.
    double tone = 0.0, over = 0.0;
    for (int k = 0; k < 6; ++k)
    {
        const double hz = (680.0 + 7.0 * k) * 48000.0 / 32768.0;
        u.reset();
        const Pair s = u.run (sine (3.0, 48000.0, hz, fromDb (-12.0)));
        const auto q = spectrum (s.l, 48000.0, 2.2, 32768);
        const auto line = [&] (int n) { double e = 0.0; const int c = n * (680 + 7 * k); for (int j = -3; j <= 3; ++j) e += q[(size_t) (c + j)]; return e; };
        tone += line (1); for (int n = 2; n <= 5; ++n) over += line (n);
    }
    between (id + ": distortion at -12 dBFS, 1 kHz, %", 100.0 * std::sqrt (over / tone), 0.0, 0.5);
}

void looseCoil()
{
    const std::string id = "reverb.loose-coil";
    const auto trip = [&id] (double length, double tension)
    {
        Unit u (id); u.wet().set ("length", length).set ("tension", tension);
        // The law of the specification, from turns and transition frequency.
        const double fc = 2600.0 + 280.0 * tension, want = 2000.0 * 0.3354 * (200.0 + 50.0 * length) / fc;
        const auto r = correlogram (u.impulse (5.0).l, 110.0, 0.12 * fc, want * 1.2);
        return tripNear (r, want, 0.08 * want).ms / 2.0;
    };
    const double byLength[3] { 13.9, 31.2, 48.5 }, byTension[3] { 58.0, 37.7, 27.9 };
    for (int k = 0; k < 3; ++k) share (id + ": one way, Length " + std::to_string (5 * k) + ", Tension 8, ms", trip (5.0 * k, 8.0), byLength[k], 0.03);
    for (int k = 0; k < 3; ++k) share (id + ": one way, Length 5, Tension " + std::to_string (5 * k) + ", ms", trip (5.0, 5.0 * k), byTension[k], 0.03);
    using namespace mr::reverb;
    for (int k = 0; k < 3; ++k)
    {
        const double fc = 2600.0 + 1400.0 * k; const Coil c { 0.3354 * 450.0 / fc, fc };
        SpringBank bank; bank.prepare (48000.0, 0.12, 1, true); bank.set (&c, 1);
        double most = 0.0, at = 0.0;
        for (double hz = 500.0; hz < 5950.0; hz += 5.0) if (const double d = bank.fit (0).delay (2.0 * reverbtest::kPi * hz / bank.innerRate()); d > most) { most = d; at = hz; }
        share (id + ": slowest frequency, Tension " + std::to_string (5 * k) + ", Hz", at, fc, 0.05);
    }
    Unit u (id); u.wet();
    const Pair h = u.impulse (4.0);
    share (id + ": decay at 1 kHz, s", bandDecay (h, 1000.0), 2.7, 0.10);
    share (id + ": display at 1 kHz, s", u.fx().readout (3), 2.7, 0.10);
    {
        // Another coil while the old one rings: no jump, and the new law holds afterwards.
        Unit v (id); v.wet().reset();
        Signal x = noise (1.0, 48000.0, 0.05);
        v.run (x); v.set ("length", 9.0);
        const Pair s = v.run (noise (1.0, 48000.0, 0.05, 5));
        double jump = 0.0, usual = 0.0;
        for (size_t i = 1; i < s.size(); ++i) { jump = std::max (jump, std::abs (s.l[i] - s.l[i - 1])); usual += (s.l[i] - s.l[i - 1]) * (s.l[i] - s.l[i - 1]) / (double) s.size(); }
        between (id + ": largest step while the coil is changed, against the usual one", jump / std::sqrt (usual), 0.0, 6.5);
        share (id + ": decay on the display afterwards, s", v.fx().readout (0), 84.0 * 0.3354 * 650.0 / 4840.0, 0.03);
    }
}
} // namespace

int main()
{
    coil(); comboSpring(); dripTank(); boxedSprings(); looseCoil();
    return finish();
}
