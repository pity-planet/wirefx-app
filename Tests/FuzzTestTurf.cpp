// The small green Russian reissue: against a second solver with its parts written down once more, and
// against the Sovtek version it repeats. What is left of the lows and the mids behind the gain?
#include "FuzzTestContract.h"

using namespace fuzztest;

namespace
{
double wire (Reference& r, double sustain, double tone, double level, int kind)
{
    const Transistor q { 1.8e-14, 290.0, 4.0 };
    const double factor = addGuitar (r, kind, 1.0);
    r.supply ("9", 9.0); r.R ("jack", "0", 2.2e6);
    const auto stage = [&] (const std::string& n, double load, double foot) { r.R ("b" + n, "0", 100.0e3); r.R ("b" + n, "c" + n, 470.0e3); r.C ("b" + n, "c" + n, 500.0e-12); r.R ("9", "c" + n, load); r.R ("e" + n, "0", foot); r.Q ("c" + n, "b" + n, "e" + n, q); };
    r.R ("jack", "x1", 39.0e3); r.C ("x1", "b1", 110.0e-9); stage ("1", 12.0e3, 390.0);
    r.C ("c1", "s3", 110.0e-9); r.R ("s1", "0", 1.0e3); r.pot ("s1", "s2", "s3", 100.0e3, sustain);
    r.C ("s2", "x2", 110.0e-9); r.R ("x2", "b2", 10.0e3); stage ("2", 12.0e3, 390.0); r.C ("b2", "y2", 47.0e-9); r.D ("y2", "c2"); r.D ("c2", "y2");
    r.C ("c2", "x3", 110.0e-9); r.R ("x3", "b3", 10.0e3); stage ("3", 12.0e3, 390.0); r.C ("b3", "y3", 47.0e-9); r.D ("y3", "c3"); r.D ("c3", "y3");
    r.R ("c3", "lp", 20.0e3); r.C ("lp", "0", 10.0e-9); r.C ("c3", "hp", 3.9e-9); r.R ("hp", "0", 22.0e3); r.pot ("lp", "tw", "hp", 100.0e3, tone);
    r.C ("tw", "b4", 110.0e-9); r.R ("b4", "0", 100.0e3); r.R ("9", "b4", 470.0e3); r.R ("9", "c4", 10.0e3); r.R ("e4", "0", 2.7e3); r.Q ("c4", "b4", "e4", q);
    r.C ("c4", "o", 110.0e-9); r.pot ("0", "out", "o", 100.0e3, level);
    if (! r.solve()) std::printf ("      the reference found no operating point\n");
    return factor;
}
// Level of a tone behind the pedal, and the same for a strum in three bands.
std::array<double, 3> bands (const char* id)
{
    Unit u (id); u.defaults();
    constexpr int n = 65536; std::vector<float> in ((size_t) (2 * n));
    for (size_t i = 0; i < in.size(); ++i) { const double t = (double) i / 48000.0, s = std::fmod (t, 0.6); double v = 0.0; for (double f : { 82.4, 123.5, 164.8, 246.9 }) for (int h = 1; h < 9; ++h) v += std::sin (2.0 * kPi * f * h * t + h) / h; in[i] = (float) (0.03 * v * std::exp (-2.5 * s)); }
    const auto y = u.play (in); std::vector<Complex> d ((size_t) n);
    for (size_t i = 0; i < d.size(); ++i) d[i] = y[i + (size_t) n] * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / n));
    mr::bench::Fft::of (n).forward (d);
    std::array<double, 3> e {}; const double edge[4] { 60.0, 250.0, 1000.0, 4000.0 };
    for (int b = 0; b < 3; ++b) { double s = 0.0; for (int k = (int) (edge[b] * n / 48000.0); k < (int) (edge[b + 1] * n / 48000.0); ++k) s += std::norm (d[(size_t) k]); e[(size_t) b] = 10.0 * std::log10 (s); }
    return e;
}
} // namespace

int main()
{
    contract ("fuzz.turf");

    title ("fuzz.turf: reference solver");
    Unit u ("fuzz.turf"); u.defaults();
    auto& net = u.inside().net (0);
    Reference still; wire (still, 0.7, 0.5, 0.47, 0);
    for (const char* n : { "b1", "c1", "e1", "c2", "c3", "c4", "e4" }) near (std::string ("operating point of ") + n + ", V", net.voltage (n), still.dc (n), 0.002);
    double most = 0.0;
    for (double sustain : { 0.0, 5.0, 10.0 }) for (double tone : { 0.0, 5.0, 10.0 }) for (int kind : { 0, 2 })
    {
        Reference r; const double factor = wire (r, sustain / 10.0, tone / 10.0, 0.8, kind);
        u.set ({ { "sustain", sustain }, { "tone", tone }, { "level", 8.0 }, { "guitar", 10.0 }, { "pickup", (double) kind }, { "trim", 0.0 } });
        most = std::max (most, worst (u, r, factor, "out", { 60.0, 220.0, 900.0, 3000.0, 6000.0 }));
    }
    between ("response, 3 sustain x 3 tone x 2 guitars x 5 frequencies, dB", most, 0, 0.25);

    title ("behind the gain, against the Sovtek version (fuzz.peat): four notes, both as they come");
    const auto now = bands ("fuzz.turf"), was = bands ("fuzz.peat");
    const char* names[] { "lows 60 to 250 Hz, dB", "mids 250 Hz to 1 kHz, dB", "1 to 4 kHz, dB" };
    for (size_t b = 0; b < 3; ++b) between (names[b], now[b] - was[b], -1.5, 1.5);
    std::printf ("      lows against mids: reissue %.1f dB, Sovtek %.1f dB\n", now[0] - now[1], was[0] - was[1]);
    return finish();
}
