// The Echoplex Preamp and the Clarksdale, back with stages of their own: the figures that a maker prints, what each dial and switch is said to do, and the
// traits by which each is told from the drives that are nearest to it.
#include "DriveTestPaper.h"

using namespace drivetest;

namespace
{
const std::vector<std::string> kIds { "drive.slipway", "drive.ratline" };

Samples tone (double hz, double peak, size_t n) { Samples x (n); for (size_t i = 0; i < n; ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kFs)); return x; }
// Level of a soft tone 20 ms after a hard stroke of a tenth of a second, dB against the same tone alone.
double sinks (const std::string& id, double after) { double got[2]; for (int k = 0; k < 2; ++k) { Subject s (id); s.reset(); auto x = tone (400.0, 0.04, 48000); if (k) for (size_t i = 24000; i < 28800; ++i) x[i] *= 20.0f; const auto y = s.run (x); const auto from = (size_t) ((0.6 + after) * kFs); double c = 0.0, e = 0.0; for (int i = 0; i < 960; ++i) { const double h = 0.5 - 0.5 * std::cos (2.0 * kPi * i / 960.0), p = 2.0 * kPi * 400.0 * i / kFs; c += h * y[from + (size_t) i] * std::cos (p); e += h * y[from + (size_t) i] * std::sin (p); } got[k] = db (std::hypot (c, e)); } return got[1] - got[0]; }
// Second, third ... harmonic of 220 Hz against the first, dB.
double part (Subject& s, double peak, int n) { s.reset(); const auto y = s.run (tone (220.0, peak, 28800)); return db (std::abs (line (y, 220.0 * n, 9600)) / std::abs (line (y, 220.0, 9600))); }
double louder (Subject& s, double peak, double hz = 220.0) { s.reset(); return db (std::abs (line (s.run (tone (hz, peak, 28800)), hz, 9600)) / peak); }
// A strummed chord at three strengths in 21 third octaves, each brought to the same mean, and six harmonics of 220 Hz down to -60 dB.
std::vector<double> picture (const EffectDef& d)
{
    std::vector<double> v; Subject s (d.info.id);
    for (double a : { 0.0158, 0.0631, 0.2512 })
    {
        Samples x (36000); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs, u = std::fmod (t, 0.34); double z = 0.0; for (double f : { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 }) for (int h = 1; h < 14; ++h) z += std::exp (-(2.0 + 0.4 * h) * u) * std::sin (2.0 * kPi * f * h * t + h) / h / 4.0; x[i] = (float) (a * z); }
        s.reset(); const auto y = s.run (x); std::vector<double> band; double mean = 0.0;
        for (int k = 0; k < 21; ++k) { mr::dsp::Biquad b; b.bandpass (kFs, 80.0 * std::pow (2.0, k / 3.0), 4.32); double e = 0.0; for (float f : y) { const double o = b.process (f); e += o * o; } band.push_back (10.0 * std::log10 (e / (double) y.size() + 1.0e-12)); mean += band.back() / 21.0; }
        for (double b : band) v.push_back (b - mean); for (int h = 2; h < 8; ++h) v.push_back (std::max (-60.0, part (s, a, h)));
    }
    return v;
}
} // namespace

int main (int argc, char** argv)
{
    size_t first = 0; while (first < Subject::all().size() && Subject::all()[first]->info.id != kIds[0]) ++first;
    const size_t last = first + kIds.size(); bool row = last <= Subject::all().size(); for (size_t i = 0; row && i < kIds.size(); ++i) row = Subject::all()[first + i]->info.id == kIds[i];
    yes ("both are there, one after the other", row); if (! row) return finish();

    section ("Echoplex Preamp: the figures its maker prints");
    {
        Subject s ("drive.slipway"); const std::vector<double> hz { 100.0, 160.0, 250.0, 400.0, 700.0, 1000.0, 1600.0, 2500.0, 4000.0 };
        const auto mean = [&] { s.reset(); double m = 0.0; for (const Cx& g : gains (s, hz)) m += db (std::abs (g)) / (double) hz.size(); return m; };
        close ("Gain at 5, mean from 100 Hz to 4 kHz, dB", mean(), 0.0, 0.7); s.set ("gain", 9.0); close ("  at 9 (printed: 11)", mean(), 11.0, 0.8);
        s.set ("gain", 5.0); s.set ("cable", 0.0); s.reset(); const double open = gain (s, 8000.0); s.set ("cable", 3.0); s.reset(); const double ratio = std::pow (10.0, (open - gain (s, 8000.0)) / 10.0);
        within ("output with Gain in the middle, k, from what 1 nF takes (printed: 55)", 1.0e-3 * std::sqrt (ratio - 1.0) / (2.0 * kPi * 8000.0 * 1.0e-9), 44.0, 64.0);
        s.defaults(); double before = -1.0e9; bool rises = true; for (double g = 1.5; g <= 9.0; g += 0.5) { s.set ("gain", g); s.reset(); const double d = gain (s, 1000.0); rises = rises && d > before; before = d; } yes ("Gain only ever rises", rises);
        { s.defaults(); const double soft = louder (s, 0.01, 1000.0), most = louder (s, 0.795, 1000.0); within ("at the printed highest input, -5 dBV, 1 kHz is short by, dB", soft - most, 0.5, 2.5); s.reset(); within ("  the top stays open: 5 kHz against 1 kHz, dB", gain (s, 5000.0) - gain (s, 1000.0), 1.0, 5.0); }
        section ("  and its own ways");
        s.defaults(); const double h1 = part (s, 0.016, 2), h2 = part (s, 0.063, 2); within ("the second harmonic of a soft note, dB", h1, -50.0, -36.0); within ("  comes with the touch, dB for 12 dB more", h2 - h1, 8.0, 14.0); within ("  and leads the third", h2 - part (s, 0.063, 3), 6.0, 40.0);
        s.set ("gain", 8.0); within ("  and grows with Gain, dB from 5 to 8", part (s, 0.063, 2) - h2, 1.5, 12.0);
        s.defaults(); s.reset(); within ("low mids against 1 kHz, dB at 250 Hz", gain (s, 250.0) - gain (s, 1000.0), 4.0, 7.5); within ("the low B keeps its weight, dB at 31 Hz against 1 kHz", gain (s, 31.0) - gain (s, 1000.0), -1.5, 3.0);
        within ("20 ms after a hard stroke a soft note is lower, dB", sinks ("drive.slipway", 0.02), -5.0, -1.5); within ("  after 100 ms it is on its way back", sinks ("drive.slipway", 0.10), -1.3, -0.2); within ("  and after 350 ms it is back", sinks ("drive.slipway", 0.35), -0.1, 0.1);
        within ("  the booster made from the same machine, drive.linen, stands still, dB", sinks ("drive.linen", 0.02), -0.4, 0.4);
    }
    section ("Clarksdale");
    {
        Subject s ("drive.ratline"); const auto way = [&] (const char* knob, double hz) { s.defaults(); s.set (knob, 0.0); s.reset(); const double less = gain (s, hz); s.set (knob, 10.0); s.reset(); return gain (s, hz) - less; };
        within ("Bass from end to end, dB at 40 Hz", way ("bass", 40.0), 18.0, 28.0); within ("  and little at 1 kHz", way ("bass", 1000.0), -1.5, 1.5); within ("Mid, dB at 700 Hz", way ("mid", 700.0), 16.0, 26.0); within ("Treble, dB at 5 kHz", way ("treble", 5000.0), 6.0, 16.0); within ("  and little at 200 Hz", way ("treble", 200.0), -1.0, 1.0);
        const auto lows = [&] (double g) { s.defaults(); s.set ("gain", g); s.reset(); return gain (s, 80.0) - gain (s, 1000.0); }; within ("little gain leaves most of the lows, dB at 80 Hz against 1 kHz", lows (1.0), -3.5, 1.0); within ("  much gain makes them tight", lows (10.0), -21.0, -6.0);
        s.defaults(); s.reset(); within ("a gentle hump where everything stands in the middle, dB at 700 Hz above 90 Hz", gain (s, 700.0) - gain (s, 90.0), 1.5, 5.0); within ("  and above 5 kHz", gain (s, 700.0) - gain (s, 5000.0), 1.5, 6.0);
        // The knee: how many dB of input it takes to come from a tenth of a dB less to three dB less. One pair of diodes in a loop needs 12.
        const auto knee = [&] (Subject& q) { const double top = louder (q, 0.0005); double a = 0.0, b = 0.0; for (double d = -66.0; d < 6.0; d += 0.5) { const double less = top - louder (q, std::pow (10.0, d / 20.0)); if (a == 0.0 && less > 0.1) a = d; if (b == 0.0 && less > 3.0) { b = d; break; } } return b - a; };
        s.defaults(); const double wide = knee (s); Subject green ("drive.fern"); green.set ("drive", 4.0); within ("Smooth: from the first tenth of a dB to three dB, dB of touch", wide, 13.0, 40.0); within ("  wider than " + green.info().reference + ", dB", wide - knee (green), 1.0, 30.0);
        s.defaults(); const double smooth = part (s, 0.03, 3); s.set ("lift", 0.0); within ("Lift clips later: the third harmonic of a soft stroke, dB less", smooth - part (s, 0.03, 3), 8.0, 90.0); s.defaults(); s.reset(); const double plain = gain (s, 3000.0) - gain (s, 200.0); s.set ("lift", 0.0); s.reset(); within ("  and stands out, dB at 3 kHz against 200 Hz", gain (s, 3000.0) - gain (s, 200.0) - plain, 3.0, 8.0);
        s.defaults(); s.set ("volume", 10.0); s.set ("gain", 6.0); within ("more to give than the string brings: highest peak from a stroke of 0.25 V, V", loudest (s, 0.25), 0.8, 6.0);
        const auto big = [&] (int volts) { s.defaults(); s.set ("lift", 0.0); s.set ("gain", 6.0); s.set ("bass", 9.0); s.set ("mid", 9.0); s.set ("volume", 10.0); s.set ("voltage", volts); s.reset(); return loudest (s, 0.5); }; const double nine = big (0); within ("18 V have more room, dB", db (big (1) / nine), 0.3, 8.0);
    }

    if (argc > 1 && std::string (argv[1]) == "--short") return finish();
    section ("Not the same block twice: the nearest of all drives");
    {
        std::vector<std::vector<double>> all; for (const auto& d : Subject::all()) all.push_back (picture (*d));
        for (size_t me = first; me < last; ++me) { double least = 1.0e9; std::string near; for (size_t i = 0; i < all.size(); ++i) if (i != me) { double d = 0.0; for (size_t k = 0; k < all[i].size(); ++k) d += std::abs (all[i][k] - all[me][k]) / (double) all[i].size(); if (d < least) { least = d; near = Subject::all()[i]->info.reference; } } within (Subject::all()[me]->info.reference + ": from " + near + ", dB", least, 1.0, 100.0); }
    }

    checkContract (first, last);
    return checkFolding (first, last);
}
