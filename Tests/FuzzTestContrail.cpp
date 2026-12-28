// Fuzz into an eight-stage phaser: the circuits, the filter against a nodal solution of
// the drawing, and the speed of the sweep measured from outside.
#include "FuzzTestTools.h"
#include "../Source/dsp/effects/fuzz/JetPhaser.h"

using namespace fuzztest;

namespace
{
void fuzzReference (Reference& r)
{
    r.input ("in"); r.supply ("va", 9.0);
    r.R ("in", "0", 100.0e3); r.R ("in", "a", 15.0e3); r.C ("a", "b1", 22.0e-9); r.R ("b1", "0", 220.0e3); r.R ("b1", "m", 470.0e3); r.C ("m", "0", 10.0e-6); r.R ("m", "c1", 470.0e3);
    r.R ("va", "vd", 1000.0); r.C ("vd", "0", 47.0e-6); r.R ("vd", "c1", 15.0e3); r.Q ("c1", "b1", "0", { 1.0e-14, 300.0, 3.0 });
    r.C ("c1", "q", 10.0e-9); r.R ("q", "p", 10.0e3); r.R ("p", "0", 10.0e3); r.O ("p", "n", "o1", 1.0e5, 1.0e6); /* with the bandwidth of the LM2902 */ r.R ("n", "0", 10.0e3); r.R ("n", "o1", 2.2e6); r.C ("n", "o1", 470.0e-12);
    if (! r.solve()) std::printf ("      the reference found no operating point\n");
}

// Everything behind the pot, with all eight stages drawn out: op-amps, the 250 pF that
// the block leaves out, the 150 ohm of the conducting diode.
void phaserReference (Reference& r, double drain, double track)
{
    r.input ("in");
    r.C ("in", "i2", 22.0e-9); r.R ("i2", "p2", 100.0e3); r.R ("p2", "fb", 10.0e3); r.R ("fb", "0", 10.0e3); r.C ("fb", "0", 250.0e-12);
    r.O ("p2", "n2", "s0", 1.0e6); r.R ("n2", "0", 27.0e3); r.R ("n2", "s0", 56.0e3); r.C ("n2", "s0", 100.0e-12);
    for (int i = 1; i <= 8; ++i)
    {
        const std::string n = std::to_string (i), from = "s" + std::to_string (i - 1);
        r.R (from, "m" + n, 100.0e3); r.R ("m" + n, "s" + n, i == 8 ? 330.0e3 : 100.0e3);
        r.C (from, "q" + n, 10.0e-9); r.R ("q" + n, "0", drain); r.R ("q" + n, "0", 100.0e3); r.R ("q" + n, "0", 800.0e3);
        r.O ("q" + n, "m" + n, "s" + n, 1.0e6);
    }
    r.R ("s8", "dd", 150.0); r.C ("dd", "fp", 10.0e-6); r.pot ("0", "fw", "fp", 10.0e3, track); r.R ("fw", "fb", 100.0e3);
    r.R ("s0", "mix", 5600.0); r.R ("s8", "mix", 10.0e3); r.R ("mix", "0", 100.0e3);
    r.solve();
}

constexpr double kRate = 192000.0;
double phaserGain (double drain, double track, double hz)
{
    mr::fuzz::JetPhaser p;
    p.prepare (kRate); p.setDrain (drain); p.setResonance (track); p.reset();
    const int n = (int) std::lround (kRate / hz), settle = (int) (0.12 * hz) + 6, periods = std::max (2, 2000 / n);
    Complex s;
    for (int i = 0; i < n * (settle + periods); ++i) { const double phase = 2.0 * kPi * (i % n) / n, y = p.tick (std::sin (phase)); if (i >= n * settle) s += y * std::polar (1.0, -phase); }
    return db (2.0 * std::abs (s) / (n * periods));
}
std::vector<double> notches (double drain, double from, double to, double depth)
{
    std::vector<double> hz, g, found;
    for (double f = from; f < to; f *= 1.01)
    {
        // Only whole numbers of samples per period, each once.
        const double exact = kRate / std::round (kRate / f);
        if (! hz.empty() && hz.back() == exact) continue;
        hz.push_back (exact); g.push_back (phaserGain (drain, 0.0, exact));
    }
    for (size_t i = 1; i + 1 < g.size(); ++i) if (g[i] < g[i - 1] && g[i] <= g[i + 1] && g[i] < depth) found.push_back (hz[i]);
    return found;
}

// Loudness of a steady tone behind the phaser, 500 values a second.
std::vector<double> envelope (Unit& u, const std::vector<float>& in)
{
    const auto y = u.play (in);
    const size_t step = (size_t) (u.fs() / 500.0);
    std::vector<double> e;
    for (size_t i = 0; i + step <= y.size(); i += step) { double s = 0.0; for (size_t k = 0; k < step; ++k) s += (double) y[i + k] * y[i + k]; e.push_back (std::sqrt (s / (double) step)); }
    return e;
}
std::vector<float> sine (Unit& u, double hz, double seconds, double amp)
{
    std::vector<float> s ((size_t) (seconds * u.fs()));
    for (size_t i = 0; i < s.size(); ++i) s[i] = (float) (amp * std::sin (2.0 * kPi * hz * (double) i / u.fs()));
    return s;
}
// How often a second the pattern in e repeats, from the best lag between two times.
double repeats (const std::vector<double>& e, size_t from, size_t length, double fastest, double slowest)
{
    double best = -1.0, lag = 0.0;
    std::vector<double> c;
    const size_t lo = (size_t) (500.0 / fastest), hi = (size_t) (500.0 / slowest) + 1;
    for (size_t k = lo; k <= hi; ++k)
    {
        double ab = 0.0, aa = 0.0, bb = 0.0, ma = 0.0, mb = 0.0; size_t n = 0;
        for (size_t i = from; i < from + length && i + k < e.size(); ++i, ++n) { ma += e[i]; mb += e[i + k]; }
        ma /= (double) n; mb /= (double) n;
        for (size_t i = from; i < from + n; ++i) { ab += (e[i] - ma) * (e[i + k] - mb); aa += (e[i] - ma) * (e[i] - ma); bb += (e[i + k] - mb) * (e[i + k] - mb); }
        c.push_back (ab / std::sqrt (aa * bb + 1.0e-30));
        if (c.back() > best + 0.02) { best = c.back(); lag = (double) k; } // the shortest of several equally good ones
    }
    return 500.0 / lag;
}
} // namespace

int main()
{
    title ("fuzz.contrail: fuzz and clipper");
    Unit u ("fuzz.contrail");
    auto &gain = u.inside().net (0), &clip = u.inside().net (1);
    between ("dc-c1, V", gain.voltage ("c1"), 3.873, 4.547);
    const auto inner = [] (mr::fuzz::Net& n, const char* node, double hz, double volts) { const int k = (int) std::lround (n.rate() / hz); return db (watch (n, node, hz, volts, (int) (0.2 * hz) + 10, std::max (2, 2000 / k)).h[1] / volts); };
    between ("fuzz-gain, dB", inner (gain, "o1", 220.0, 1.0e-6), 60.61, 61.81);
    Reference f; fuzzReference (f);
    double most = 0.0;
    for (double hz : { 60.0, 240.0, 1000.0, 3200.0, 9600.0 }) take (most, inner (gain, "o1", hz, 1.0e-6) - f.gain (hz, "o1"));
    between ("fuzz stage against the reference at 5 frequencies, dB", most, 0, 0.25);
    for (const char* n : { "b1", "c1", "vd" }) near (std::string ("operating point of ") + n + ", V", gain.voltage (n), f.dc (n), 0.005);
    {
        // 50 mV through both parts.
        gain.reset(); clip.reset();
        const double rest = gain.out (0);
        const int n = (int) std::lround (gain.rate() / 220.0);
        std::vector<double> y;
        for (int i = 0; i < 84 * n; ++i) { clip.process (gain.process (0.05 * std::sin (2.0 * kPi * i / n)) - rest); if (i >= 80 * n) y.push_back (clip.voltage ("k")); }
        const Tone t = Unit::analyse (y, 1.0 / n);
        between ("clamp, V", std::max (-t.low, t.high), 0.53, 0.64);
        for (const auto& row : kWaves)
            if (std::string (row.block) == "fuzz.contrail")
            {
                double wrong = std::max (std::abs (t.low - row.low), std::abs (t.high - row.high)) / (row.high - row.low);
                for (size_t k = 0; k < 5; ++k) take (wrong, std::max (wrong, std::abs (t.h[k + 1] - row.harmonics[k]) / row.harmonics[0]));
                between ("wave at the diodes against the specification: extremes and harmonics", wrong, 0, 0.03);
            }
    }
    // Tone taps, from the diodes to the wiper at full Jet Level.
    const auto tap = [&] (double hz) { return inner (clip, "w", hz, 1.0e-4) - inner (clip, "k", hz, 1.0e-4); };
    u.set ({ { "mode", 0.0 }, { "jet", 10.0 } });
    between ("dark-tap, dB", tap (5000.0) - tap (100.0), -13.68, -11.68);
    for (auto [hz, want] : { std::pair { 100.0, -5.82 }, { 1000.0, -8.96 }, { 5000.0, -18.5 } }) near ("dark tap at " + std::to_string ((int) hz) + " Hz, dB", tap (hz), want, 0.3);
    u.set ({ { "mode", 2.0 } });
    between ("bright-tap, dB", tap (5000.0) - tap (100.0), 14.32, 16.32);
    for (auto [hz, want] : { std::pair { 100.0, -18.1 }, { 1000.0, -15.6 }, { 5000.0, -2.78 } }) near ("bright tap at " + std::to_string ((int) hz) + " Hz, dB", tap (hz), want, 0.3);

    title ("fuzz.contrail: phaser");
    most = 0.0; int compared = 0;
    for (double drain : { 2.0e3, 5.0e3, 2.0e4 }) for (double track : { 0.0, 0.5, 1.0 })
    {
        Reference r; phaserReference (r, drain, track);
        for (double hz : { 60.0, 100.0, 160.0, 250.0, 400.0, 640.0, 1000.0, 1600.0, 2400.0, 3200.0, 4800.0, 6400.0, 9600.0 })
        {
            // Inside a notch a decibel means nothing: only what is less than 20 dB down counts.
            const double f0 = kRate / std::round (kRate / hz), want = r.gain (f0, "mix");
            if (want < -26.0) continue;
            const double got = phaserGain (drain, track, f0);
            if (std::abs (got - want) > 0.25) std::printf ("      drain %.0f, resonance %.1f, %6.0f Hz: %.2f dB, drawing %.2f dB\n", drain, track, f0, got, want);
            take (most, got - want); ++compared;
        }
    }
    between ("response against the drawing, " + std::to_string (compared) + " points, dB", most, 0, 0.5);
    const auto five = notches (5.0e3, 300.0, 9000.0, -8.0);
    between ("notches, Hz", five.empty() ? 0.0 : five[0], 658.9, 743.1);
    if (five.size() >= 3) { near ("second notch, Hz", five[1], 2380, 60); near ("third notch, Hz", five[2], 5430, 140); }
    const auto twenty = notches (2.0e4, 150.0, 16000.0, -8.0);
    between ("notch-count", (double) twenty.size(), 4, 4);

    title ("fuzz.contrail: sweep");
    // The amplifier output of the drawing drives stages of unity gain, so a steady tone
    // swells and fades once per sweep in each direction.
    const auto phase = [] (Unit& p, double rate, double fast, double mode = 4.0) { p.set ({ { "mode", mode }, { "rate", rate }, { "fast", fast }, { "resonance", 0.0 }, { "trim", 0.0 } }); };
    Unit p ("fuzz.contrail");
    phase (p, 0.15, 0.0);
    between ("rate-slow, Hz", repeats (envelope (p, sine (p, 700.0, 16.0, 0.1)), 500, 3500, 0.5, 0.11), 0.1, 0.25);
    phase (p, 2.0, 0.0);
    near ("rate control at 2 Hz, Hz", repeats (envelope (p, sine (p, 700.0, 4.0, 0.1)), 250, 1000, 8.0, 1.2), 2, 0.05);
    phase (p, 0.5, 1.0);
    between ("rate-fast, Hz", repeats (envelope (p, sine (p, 700.0, 3.0, 0.1)), 500, 700, 12.0, 4.0), 5, 7.5);
    {
        // From 2 Hz to full speed: the speed at several times gives the time constant.
        phase (p, 2.0, 0.0);
        envelope (p, sine (p, 700.0, 1.0, 0.1));
        p.turn ("fast", 1.0);
        const auto e = envelope (p, sine (p, 700.0, 5.0, 0.1));
        double sum = 0.0; int count = 0;
        for (double t : { 0.5, 0.75, 1.0, 1.25, 1.5 })
        {
            const size_t from = (size_t) (500.0 * t) - 75;
            const double hz = repeats (e, from, 150, 9.0, 2.2);
            // The window and one period of the pattern lie around t + half a period.
            const double at = t + 0.5 / hz, part = (hz - 2.0) / (6.2 - 2.0);
            if (part > 0.05 && part < 0.95) { sum += -at / std::log (1.0 - part); ++count; }
        }
        between ("speed readings used", count, 3, 5);
        between ("glide, s", count > 0 ? sum / count : 0.0, 0.8, 1.4);
    }
    // The shallow mode moves the notches less than the deep one.
    double range[2];
    for (int k = 0; k < 2; ++k)
    {
        phase (p, 0.25, 0.0, 4.0 + k); // slow, so that the filter on the sweep bus takes nothing away
        const auto e = envelope (p, sine (p, 700.0, 9.0, 0.1));
        const auto [lo, hi] = std::minmax_element (e.begin() + 500, e.end());
        range[k] = db (*hi / *lo);
    }
    double lo = 1.0e9, hi = -1.0e9;
    for (double drain = 1.8e3; drain < 5.0e4; drain *= 1.05) { Reference r; phaserReference (r, drain, 0.0); const double g = r.gain (700.0, "mix"); lo = std::min (lo, g); hi = std::max (hi, g); }
    near ("deep sweep, change of a 700 Hz tone against the drawing between 1.8 k and 50 k, dB", range[0], hi - lo, 3);
    between ("shallow sweep changes it less, dB", range[0] - range[1], 3, 80);

    title ("fuzz.contrail: block");
    // Phase modes leave the fuzz out: a clean tone stays clean.
    phase (p, 0.15, 0.0);
    const Tone clean = p.tone (300.0, 0.2, 0.5, 0.2);
    between ("Phase 1: third harmonic, dB", db (clean.h[3] / clean.h[1]), -200, -50);
    p.defaults();
    const Tone dirty = p.tone (300.0, 0.2, 0.5, 0.2);
    double upper = 0.0;
    for (int k = 2; k < 10; ++k) upper += dirty.h[(size_t) k] * dirty.h[(size_t) k];
    between ("Jet 1: harmonics against the fundamental, dB", db (std::sqrt (upper) / dirty.h[1]), -20, 40);
    double low = 0.0, high = 0.0;
    for (int m : { 0, 2 })
    {
        p.defaults().set ({ { "mode", (double) m }, { "resonance", 0.0 } });
        const auto y = p.play (sine (p, 110.0, 3.0, 0.1));
        mr::dsp::Biquad first, second; first.highpass (48000.0, 2500.0, 0.54); second.highpass (48000.0, 2500.0, 1.31);
        double l = 0.0, h = 0.0;
        for (float x : y) { const double b = second.process (first.process (x)); l += (double) x * x; h += b * b; }
        (m == 0 ? low : high) = db (std::sqrt (h / l));
    }
    between ("Jet 3 is brighter than Jet 1, dB", high - low, 6, 40);
    between ("solver failures", (double) p.failures(), 0, 0);
    return finish();
}
