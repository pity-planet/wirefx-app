// The types that are neither a maker's standard voice nor a bass preamp: Paper Horn, Grid
// Crusher, Morph, Quarry, Ferric, Workshop and Heavy Finish against their numbers.
#include "DriveTestLate.h"

using namespace drivetest;

namespace
{
const std::vector<double> kFrequencies { 41.0, 90.0, 180.0, 400.0, 1000.0, 2500.0, 6000.0 };
Samples strum (double peak, double seconds = 1.0)
{
    Samples x ((size_t) (seconds * kFs));
    for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs; x[i] = (float) (peak * std::exp (-1.5 * t) * (0.5 * std::sin (2.0 * kPi * 110.0 * t) + 0.3 * std::sin (2.0 * kPi * 165.0 * t) + 0.2 * std::sin (2.0 * kPi * 440.0 * t + 1.0))); }
    return x;
}
double peakOf (const Samples& x) { double p = 0.0; for (float v : x) p = std::max (p, (double) std::abs (v)); return p; }
double nullDb (const Samples& a, const Samples& b) { double e = 0.0, all = 0.0; for (size_t i = 0; i < a.size(); ++i) { const double d = (double) a[i] - b[i]; e += d * d; all += (double) a[i] * a[i]; } return 10.0 * std::log10 (e / all + 1.0e-30); }

void workshop()
{
    section ("drive.workshop");
    Subject s ("drive.workshop");
    struct Base { const char* id; const char* name; const char* control; double full; };
    constexpr Base base[5] { { "drive.fern", "Early", "drive", 10.0 }, { "drive.thistle", "Turbo", "drive", 10.0 }, { "drive.grain", "Grain", "drive", 120.0 }, { "drive.shale", "Orange", "dist", 10.0 }, { "drive.granite", "Orange Turbo", "dist", 10.0 } };
    for (int t = 0; t < 5; ++t)
    {
        Subject own (base[t].id);
        if (t == 4) own.set ("turbo", 1.0);
        double worst = 0.0;
        for (double drive : { 30.0, 90.0 })
        {
            s.set ("type", t); s.set ("drive", drive); own.set (base[t].control, base[t].full * drive / 120.0);
            const auto a = play (s, 220.0, -18.0, 0.4), b = play (own, 220.0, -18.0, 0.4);
            worst = std::max (worst, std::abs (a.level - b.level));
            for (int k = 2; k < 8; ++k) if (b.h[k] > -50.0) worst = std::max (worst, std::abs (a.h[k] - b.h[k]));
        }
        within (std::string (base[t].name) + " with everything in the middle against its block, level and harmonics, dB", worst, 0.0, 0.5);
    }
    using namespace paper;
    for (int t = 5; t < 7; ++t) for (double drive : { 0.0, 120.0 })
    {
        s.defaults(); s.set ("type", t); s.set ("drive", drive);
        const bool a = t == 5;
        against (std::string (a ? "Metal A" : "Metal B") + " at Drive " + std::to_string ((int) drive), s, kFrequencies, 0.25, [&] (double hz)
        { return (a ? 34.0 + 26.0 * drive / 120.0 : 36.0 + 30.0 * drive / 120.0) + db (std::abs (high2 (hz, a ? 250.0 : 180.0) * low2 (hz, 6500.0, 8.0 * kFs) * peak (hz, 600.0, 0.8, a ? 1.5 : -8.0) * low2 (hz, a ? 5000.0 : 6500.0))); }, 1.0e-6);
    }
    s.defaults(); s.set ("drive", 0.0);
    const auto plain = gains (s, kFrequencies);
    s.set ("pre-bottom", 50.0); s.set ("pre-top", -50.0); s.set ("post-low", -25.0); s.set ("post-high", 25.0); s.set ("tone", 25.0); s.set ("bottom", -25.0);
    const auto turned = gains (s, kFrequencies);
    double worst = 0.0;
    for (size_t i = 0; i < kFrequencies.size(); ++i)
    {
        const double hz = kFrequencies[i], want = db (std::abs (lowShelf (hz, 150.0, 0.7071, 12.0) * highShelf (hz, 2500.0, 0.7071, -12.0) * lowShelf (hz, 120.0, 0.7071, -6.0) * highShelf (hz, 3500.0, 0.7071, 6.0) * peak (hz, 3200.0, 0.5, 6.0) * peak (hz, 110.0, 0.7, -6.0)));
        worst = std::max (worst, std::abs (db (std::abs (turned[i] / plain[i])) - want));
    }
    within ("six filters at once against paper, largest error, dB", worst, 0.0, 0.1);
    s.defaults();
    // Character: the share of harmonics from the fifth up has to follow it, the level must not.
    double least = 100.0, jump = 0.0;
    for (int t = 0; t < 7; ++t)
    {
        double bright[3], level[3];
        for (int c = 0; c < 3; ++c)
        {
            s.set ("type", t); s.set ("character", 50.0 * (c - 1)); s.reset();
            const Samples y = s.run (tone (220.0, -18.0)); double e = 0.0;
            for (int k = 5; k < 30; ++k) e += std::norm (line (y, 220.0 * k, 19200));
            bright[c] = 10.0 * std::log10 (e / std::norm (line (y, 220.0, 19200))); level[c] = rmsDb (y, 19200, y.size());
        }
        least = std::min (least, bright[2] - bright[0]); jump = std::max ({ jump, std::abs (level[2] - level[1]), std::abs (level[0] - level[1]) });
    }
    within ("Character from -50 to +50 brightens every type by at least, dB", least, 0.5, 40.0); within ("  and changes the level by at most, dB", jump, 0.0, 2.0);
}
} // namespace

int main()
{
    using namespace paper;
    section ("drive.paper-horn");
    {
        Subject s ("drive.paper-horn");
        const double half = std::pow (2.0, 0.8), low = 1400.0 / half, high = 1400.0 * half;
        const auto band = [&] (double hz) { const double fs = 4.0 * kFs; return high2 (hz, low, fs, 0.5412) * high2 (hz, low, fs, 1.3066) * low2 (hz, high, fs, 0.5412) * low2 (hz, high, fs, 1.3066) * high1 (hz, 100.0) * high1 (hz, 40.0, fs) * peak (hz, 900.0, 5.0, 6.0) * peak (hz, 1700.0, 5.0, 6.0) * peak (hz, 3100.0, 5.0, 6.0); };
        s.set ("drive", 0.0);
        against ("band and horn by formula", s, { 300.0, 600.0, 900.0, 1300.0, 1700.0, 2400.0, 3100.0, 5000.0 }, 0.25, [&] (double hz) { return db (1.1 * std::abs (band (hz))); });
        s.set ("drive", 50.0);
        const double top = gainDb (s, 1400.0);
        within ("200 Hz against the middle, dB", gainDb (s, 200.0) - top, -200.0, -24.0); within ("6 kHz against the middle, dB", gainDb (s, 6000.0) - top, -200.0, -24.0);
        // Where the band passes the second and the third harmonic.
        for (double hz : { 700.0, 900.0 }) { const auto l = play (s, hz, -18.0); within ("Drive 50: second harmonic of " + std::to_string ((int) hz) + " Hz above the third, dB", l.h[2] - l.h[3], 0.1, 60.0); }
        s.set ("drive", 0.0); close ("the microphone bends more the louder it is: second harmonic over 20 dB, dB", play (s, 900.0, -24.0).h[2] - play (s, 900.0, -44.0).h[2], 20.0, 2.0);
        s.set ("drive", 50.0);
        s.set ("mix", 0.0); close ("Mix 0: the input, dB", gainDb (s, 5000.0), 0.0, 0.05);
    }

    section ("drive.grid");
    {
        Subject s ("drive.grid");
        s.set ("rate", 48000.0);
        for (double bits : { 6.0, 8.0, 12.0, 16.0 })
        {
            s.set ("bits", bits); s.reset();
            const Samples x = tone (997.0, -3.0103, 1.0), y = s.run (x);
            double noise = 0.0; for (size_t i = 0; i < x.size(); ++i) { const double d = (double) y[i] - x[i]; noise += d * d; }
            close ("signal against noise at " + std::to_string ((int) bits) + " bits, dB", -3.0103 - 10.0 * std::log10 (noise / (double) x.size()), 6.02 * bits + 1.76, 1.0);
        }
        s.set ("bits", 24.0); s.set ("rate", 8000.0); s.reset();
        const Samples y = s.run (tone (1000.0, -12.0, 1.0));
        close ("8 kHz: 7 kHz image of 1 kHz, dB", db (std::abs (line (y, 7000.0, 24000) / line (y, 1000.0, 24000))), db (1.0 / 7.0), 1.0);
        // A rate that does not divide the host's: what lies between the images, against the
        // plain way of taking the next sample.
        s.set ("rate", 11025.0); s.reset();
        const Samples x = tone (1000.0, -12.0, 1.0), smooth = s.run (x); Samples rough (x.size());
        { double phase = 1.0, held = 0.0; for (size_t i = 0; i < x.size(); ++i) { if (phase >= 1.0) { phase -= 1.0; held = x[i]; } rough[i] = (float) held; phase += 11025.0 / 48000.0; } }
        const auto stray = [] (const Samples& z)
        {
            double all = 0.0; for (size_t i = 24000; i < z.size(); ++i) all += 2.0 * (double) z[i] * z[i] / 24000.0;
            for (int k = 0; k < 9; ++k) for (double f : { k * 11025.0 - 1000.0, k * 11025.0 + 1000.0 }) if (f > 0.0) { double q = std::fmod (f, 48000.0); q = std::min (q, 48000.0 - q); all -= std::norm (line (z, q, 24000)); }
            return 10.0 * std::log10 (std::max (all, 1.0e-12) / std::norm (line (z, 1000.0, 24000)));
        };
        const double ours = stray (smooth), naive = stray (rough); std::printf ("      tones that belong to neither the signal nor its images: %.1f dB, the plain way %.1f dB\n", ours, naive);
        within ("sub-sample holding is better by, dB", naive - ours, 6.0, 100.0);
        s.set ("rate", 48000.0); s.reset(); within ("24 bits at the host's rate: null against the input, dB", nullDb (x, s.run (x)), -400.0, -100.0);
        s.set ("rate", 8000.0); s.set ("smooth", 100.0); s.reset(); const Samples soft = s.run (x);
        within ("Smooth at 100: the 7 kHz image falls by, dB", db (std::abs (line (y, 7000.0, 24000) / line (soft, 7000.0, 24000))) - db (std::abs (line (y, 1000.0, 24000) / line (soft, 1000.0, 24000))), 15.0, 60.0);
    }

    section ("drive.morph");
    {
        Subject s ("drive.morph");
        const Samples x = strum (0.4);
        double least = 1.0e9, most = -1.0e9;
        for (double mid = 0.0; mid <= 100.0; mid += 12.5) { s.set ("mid", mid); s.reset(); const double l = rmsDb (s.run (x), 0, 36000); least = std::min (least, l); most = std::max (most, l); }
        within ("level of a strum while Mid sweeps, spread, dB", most - least, 0.0, 3.0);
        const auto fall = [&s] { return play (s, 440.0, -50.0).level - play (s, 440.0, -60.0).level; };
        s.set ("drive", 0.0); s.set ("mid", 50.0); const double usual = fall(); s.set ("mid", 100.0);
        close ("Mid 100: from -50 to -60 dBFS steeper than Mid 50 by, dB", fall() - usual, 20.0, 1.0);
        s.set ("mid", 0.0); within ("Mid 0 is uneven: second harmonic, dBc", play (s, 440.0, -18.0).h[2], -30.0, -8.0);
        s.set ("mid", 50.0); s.set ("drive", 0.0); const double low = gainDb (s, 1000.0); s.set ("drive", 100.0); close ("gain from Drive 0 to 100, dB", db (std::abs (gains (s, { 1000.0 }, kFs, 1.0e-6)[0])) - low, 50.0, 0.5);
        // Bass and Treble: the network on paper, an inverting amplifier with two bridged tracks.
        s.set ("drive", 0.0); s.set ("mid", 50.0);
        const auto network = [] (double hz, double bass, double treble)
        {
            // Nodes h i j m m2 o and the virtual ground l, driven by g = 1; solved for the current into l.
            const Cx jw (0.0, 2.0 * kFs * std::tan (kPi * hz / kFs)); const double pot = 1.0e5, end = 1.0;
            Cx a[8][9] {}; enum { h, i, j, m, m2, o, l, k };
            const auto link = [&] (int p, int q, Cx y) { a[p][p] += y; if (q >= 0) { a[q][q] += y; a[p][q] -= y; a[q][p] -= y; } };
            const auto drive = [&] (int p, Cx y) { a[p][p] += y; a[p][8] += y; };
            drive (h, 1.0 / 4.7e3); link (h, i, jw * 100.0e-9); link (i, j, 1.0 / (pot * bass + end)); link (j, h, 1.0 / (pot * (1.0 - bass) + end)); link (i, k, 1.0 / 4.7e3); link (j, l, 1.0 / 39.0e3);
            drive (m, jw * 10.0e-9); link (m2, o, 1.0 / (pot * treble + end)); link (o, m, 1.0 / (pot * (1.0 - treble) + end)); link (m2, k, jw * 10.0e-9); link (o, l, 1.0 / 5.6e3);
            const Cx into = 1.0 / (jw * 100.0e-9); // l to the amplifier's input, which 470 k ties to its output
            a[l][l] += 1.0 / into; for (int c = 0; c < 9; ++c) a[k][c] = 0.0; a[k][l] = 1.0 / into; a[k][k] = 1.0 / 470.0e3;
            for (int p = 0; p < 8; ++p) { int best = p; for (int r = p; r < 8; ++r) if (std::abs (a[r][p]) > std::abs (a[best][p])) best = r; std::swap (a[p], a[best]); for (int r = 0; r < 8; ++r) if (r != p) { const Cx f = a[r][p] / a[p][p]; for (int c = p; c < 9; ++c) a[r][c] -= f * a[p][c]; } }
            return db (std::abs (a[k][8] / a[k][k]));
        };
        const auto level = gains (s, kFrequencies); double worst = 0.0;
        for (const auto [b, t] : { std::pair { 0.0, 100.0 }, std::pair { 100.0, 0.0 }, std::pair { 75.0, 25.0 } })
        {
            s.set ("bass", b); s.set ("treble", t); const auto g = gains (s, kFrequencies);
            for (size_t n = 0; n < kFrequencies.size(); ++n) worst = std::max (worst, std::abs (db (std::abs (g[n] / level[n])) - (network (kFrequencies[n], b / 100.0, t / 100.0) - network (kFrequencies[n], 0.5, 0.5))));
        }
        within ("tone network at three positions against a hand-made solution, dB", worst, 0.0, 0.1);
    }

    section ("drive.quarry");
    {
        Subject s ("drive.quarry");
        // A constant offset holds the expander open; the high-passes keep it from the stages.
        const auto small = [&s] (double hz, double a) { Samples x (48000); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.01 + a * std::sin (2.0 * kPi * hz * (double) i / kFs)); s.reset(); return db (std::abs (line (s.run (x), hz, 24000)) / a); };
        s.set ("drive", 100.0); within ("small-signal gain at Drive 100, dB", small (1500.0, 1.0e-6), 75.0, 80.0);
        s.set ("drive", 0.0); const double least = small (1500.0, 1.0e-4); close ("small-signal gain at Drive 0, dB", least, 35.0, 1.0);
        close ("below -62 dBFS: 12 dB less for 6 dB less, dB", play (s, 1000.0, -68.0).level - play (s, 1000.0, -74.0).level, 12.0, 0.3);
        s.defaults(); s.set ("drive", 0.0); const auto flat = [&] (const char* id, double hz) { s.set (id, 50.0); const double g = small (hz, 1.0e-4); s.set (id, 100.0); const double up = small (hz, 1.0e-4); s.set (id, 50.0); return up - g; };
        close ("Bass at 100, 100 Hz, dB", flat ("bass", 100.0), 15.0, 0.2); close ("Mid at 100, 700 Hz, dB", flat ("mid", 700.0), 15.0, 0.2); close ("Treble at 100, 3.2 kHz, dB", flat ("treble", 3200.0), 15.0, 0.2);
        s.set ("drive", 50.0); within ("smoother than Iron at the same tone: ninth harmonic, dB", play (s, 220.0, -18.0).h[9], -80.0, -19.0);
    }

    section ("drive.ferric");
    {
        Subject s ("drive.ferric");
        const Samples x = strum (0.5);
        s.set ("saturation", 0.0); s.set ("texture", 0.0); s.reset(); const Samples a = s.run (x); s.set ("texture", 100.0); s.reset(); const Samples b = s.run (x);
        within ("Texture at Saturation 0: null, dB", nullDb (a, b), -400.0, -60.0);
        s.set ("saturation", 40.0); s.reset(); const Samples c = s.run (x); s.set ("texture", 0.0); s.reset(); within ("Texture at Saturation 40: difference, dB", nullDb (c, s.run (x)), -40.0, 0.0);
        s.defaults(); double least = 1.0e9; for (double hz : { 110.0, 440.0, 1500.0 }) { const auto l = play (s, hz, -18.0); for (int k = 2; k < 9; ++k) if (k != 3) least = std::min (least, l.h[3] - l.h[k]); }
        within ("third harmonic above every other by at least, dB", least, 6.0, 400.0);
        // The corners, from outside: how much weaker an input at another frequency gives the
        // same squeeze as 1 kHz does is what the equalisation in front lifts it by.
        const auto lifted = [&s] (int speed, double hz)
        {
            const auto needs = [&] (double f)
            {
                s.set ("speed", speed); s.set ("texture", 100.0); s.set ("saturation", 0.0); const double linear = gainDb (s, f); s.set ("saturation", 60.0);
                double lo = -40.0, hi = 0.0; for (int i = 0; i < 12; ++i) { const double m = 0.5 * (lo + hi); if (play (s, f, m, 0.4).level - m - linear > -4.0) lo = m; else hi = m; }
                return 0.5 * (lo + hi);
            };
            return needs (1000.0) - needs (hz);
        };
        const auto curve = [] (double hz, double corner) { return db (std::abs (Cx (1.0, hz / corner) / Cx (1.0, hz / 20000.0) * 5.0 * Cx (1.0, hz / 50.05) / Cx (1.0, 5.0 * hz / 50.05))); };
        for (double hz : { 50.0, 3183.0, 6000.0 }) close ("NAB lift at " + std::to_string ((int) hz) + " Hz, 7.5 ips, dB", lifted (1, hz), curve (hz, 3183.1) - curve (1000.0, 3183.1), 0.4);
        close ("  at 1768 Hz, 3.75 ips (90 us), dB", lifted (0, 1768.0), curve (1768.0, 1768.4) - curve (1000.0, 1768.4), 0.4);
        s.defaults(); s.set ("saturation", 0.0);
        for (int v = 0; v < 3; ++v) { constexpr double loss[3] { 7000.0, 13000.0, 20000.0 }, bump[3] { 40.0, 60.0, 100.0 }; s.set ("speed", v); close ("speed " + std::to_string (v) + ": loss at " + std::to_string ((int) loss[v]) + " Hz, dB", gainDb (s, loss[v]), -3.0, 0.2); close ("  bump at " + std::to_string ((int) bump[v]) + " Hz, dB", gainDb (s, bump[v]), 2.0, 0.1); }
        s.defaults(); double quiet = 1.0e9, loud = -1.0e9; for (double v = 0.0; v <= 100.0; v += 12.5) { s.set ("saturation", v); const double l = play (s, 220.0, -18.0).level; quiet = std::min (quiet, l); loud = std::max (loud, l); }
        within ("make-up holds -18 dBFS over the whole of Saturation, spread, dB", loud - quiet, 0.0, 1.5);
    }

    workshop();

    section ("drive.heavy-finish");
    {
        Subject s ("drive.heavy-finish");
        Samples burst (24000, 0.0f); for (size_t i = 4800; i < 14400; ++i) burst[i] = (float) std::sin (2.0 * kPi * 330.0 * (double) (i - 4800) / kFs);
        double top = 0.0; for (double d : { -20.0, 0.0, 20.0 }) for (double n : { -50.0, 50.0 }) for (double t : { -6.0, 6.0 }) { s.set ("dynamics", d); s.set ("natural", n); s.set ("tone", t); s.reset(); top = std::max (top, peakOf (s.run (burst))); }
        within ("full-scale burst at eight settings: highest peak, dBFS", db (top), -12.0, -0.499);
        // The gain does the work, not the safety stop at the end: a tone 6 dB too loud stays a sine.
        s.defaults(); s.set ("natural", 50.0); s.set ("dynamics", -20.0); within ("limiting 6 dB: distortion of 330 Hz, percent", play (s, 330.0, 3.0).thd, 0.0, 0.3);
        s.defaults(); s.reset();
        // Noise far below the thresholds: where it lines up with the input is the delay.
        dsp::Noise random (7u); Samples x (12000), y; for (auto& v : x) v = (float) (1.0e-4 * random.next()); y = s.run (x);
        double best = 0.0; int at = 0; for (int d = 0; d < 300; ++d) { double e = 0.0; for (size_t i = 400; i < x.size(); ++i) e += (double) y[i] * x[i - (size_t) d]; if (std::abs (e) > best) { best = std::abs (e); at = d; } }
        close ("latency against latencySamples()", at, s.fx().latencySamples(), 1.0); close ("  which is 2 ms", s.fx().latencySamples(), 96.0, 1.0);
        const auto rise = [&s] { return play (s, 1000.0, -12.0).level - play (s, 1000.0, -18.0).level; };
        const double usual = rise(); s.set ("dynamics", 20.0); const double hard = rise(); s.set ("dynamics", -20.0); const double soft = rise(); std::printf ("      1 kHz from -18 to -12 dBFS comes out %.1f, %.1f and %.1f dB louder at Dynamics -20, 0 and 20\n", soft, usual, hard);
        within ("Dynamics squeezes, 0 against -20, dB", soft - usual, 1.0, 5.0); within ("  and 20 against 0, dB", usual - hard, 0.3, 5.0);
        s.defaults(); const double tilt0 = gainDb (s, 60.0) - gainDb (s, 9000.0); s.set ("tone", 6.0); close ("Tone at 6 tilts 60 Hz against 9 kHz by, dB", tilt0 - (gainDb (s, 60.0) - gainDb (s, 9000.0)), 6.0, 0.6);
        // Left loud, right soft: the right gets the left's gain.
        s.defaults(); s.reset(); Samples l = tone (1000.0, -9.0), r = tone (1000.0, -39.0); s.run (l, r);
        close ("left and right share the gain: 30 dB apart stay, dB", rmsDb (l, 19200, l.size()) - rmsDb (r, 19200, r.size()), 30.0, 0.05);
        s.set ("natural", -50.0); const double rich = play (s, 5000.0, -18.0).h[2]; s.set ("natural", 50.0); within ("Natural at 50 switches the enhancer off: second harmonic of 5 kHz falls by, dB", rich - play (s, 5000.0, -18.0).h[2], 30.0, 400.0);
    }
    return finish();
}
