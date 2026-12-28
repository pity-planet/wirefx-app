// The two feedback blocks: which note they answer with, how exactly, how fast it comes
// and goes, and that nothing runs away.
#include "DynamicsTestTools.h"

#include <algorithm>

using namespace dyntest;

namespace
{
// A string: partials that fall off, decaying slowly.
Samples string (double hz, double peakDb, double seconds, double perSecond = 3.0)
{
    Samples x (at (seconds)); const double k = dbToGain (peakDb);
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / kFs; double s = 0;
        for (int n = 1; n <= 8 && n * hz < 6000; ++n) s += std::sin (2 * kPi * n * hz * t + 0.3 * n) / (n * std::sqrt ((double) n)) * dbToGain (-perSecond * t * (0.6 + 0.4 * n));
        x[i] = (float) (0.75 * k * s);
    }
    return x;
}
Samples difference (const Samples& a, const Samples& b) { Samples d (a.size()); for (size_t i = 0; i < a.size(); ++i) d[i] = a[i] - b[i]; return d; }

// Frequency of a steady tone near `guess`: phase advance between two windows.
double frequency (const Samples& x, double guess, double from, double to)
{
    const double w = 0.4 * (to - from), a = from, b = to - w;
    const Cx p = line (x, guess, a, a + w), q = line (x, guess, b, b + w);     // both against the same phase reference
    return guess + std::arg (q / p) / (2 * kPi * (b - a));
}
double cents (double f, double want) { return 1200 * std::log2 (f / want); }
// Strongest line between two frequencies.
double strongest (const Samples& x, double lo, double hi, double from, double to)
{
    double best = 0, f = lo;
    for (double c = lo; c <= hi; c += 1.0 / (to - from)) { const double a = level (x, c, from, to); if (a > best) { best = a; f = c; } }
    return frequency (x, f, from, to);
}
// Amplitude over 5 ms, and the time after `from` until it covers 90 % of its later value.
double riseTime (const Samples& x, double hz, double from, double to)
{
    const double w = std::max (0.02, 3.0 / hz), top = level (x, hz, to - 0.2, to);
    for (double t = from; t + w < to; t += 0.0025) if (level (x, hz, t, t + w) >= 0.9 * top) return t + 0.5 * w - from;
    return -1;
}

void heldNote()
{
    section ("Held Note: oscillators");
    Rig r ("dynamics.feedback-note");
    const Samples a2 = string (110, -12, 3.0), e4 = string (329.628, -12, 3.0);
    const auto off = r.run (a2); double e = 0; for (size_t i = 0; i < a2.size(); ++i) e = std::max (e, (double) std::abs (off.l[i] - a2[i]));
    within ("Trigger off: difference from the input", e, 0, 0);
    r.set ("trigger", 1).set ("vibDepth", 0).set ("rise", 0).set ("octRise", 0).set ("feedback", 100).set ("octFeedback", 100);
    for (const auto& [x, hz] : { std::pair { &a2, 110.0 }, { &e4, 329.628 } })
    {
        r.fx->reset();
        const Samples fb = difference (r.run (*x).l, *x);
        const std::string n = hz < 200 ? "A2" : "E4";
        const double f = frequency (fb, hz, 1.5, 2.9);
        close (n + ": pitch of the feedback, cents from the note", cents (f, hz), 0, 3);
        // The octave lies on the second harmonic of the first oscillator, so take the sum's frequency.
        close (n + ": octave against the note, cents", cents (frequency (fb, 2 * hz, 1.5, 2.9), 2 * f), 0, 1);
        // Vibrato off: the pitch stands still.
        const double p = frequency (fb, hz, 1.5, 2.2), q = frequency (fb, hz, 2.2, 2.9);
        close (n + ": drift without vibrato, cents", cents (q, p), 0, 1);
    }
    for (double p : { 20.0, 50.0 })
    {
        const double seconds = 0.05 * std::pow (100.0, p / 100);
        r.set ("rise", p).set ("octFeedback", 0);
        const Samples x = string (220, -12, 4 * seconds + 0.6), fb = difference (r.run (x).l, x);
        // It starts once the note has been steady for 80 ms or so.
        double start = 0; for (size_t i = 0; i < fb.size(); ++i) if (std::abs (fb[i]) > 1e-4f) { start = (double) i / kFs; break; }
        within ("first sound of the feedback, ms", 1e3 * start, 20, 250);
        share ("rise to 90 % at Rise Time " + std::to_string ((int) p) + ", s", riseTime (fb, 220, start, (double) x.size() / kFs), seconds, 0.15);
    }
    r.set ("rise", 10).set ("octRise", 60).set ("octFeedback", 100);
    const Samples x = string (220, -12, 3.0); const Samples fb = difference (r.run (x).l, x);
    within ("the octave comes later than the note", riseTime (fb, 440, 0.1, 3.0) / riseTime (fb, 220, 0.1, 3.0), 1.5, 40);
    // Trigger off: gone within half a second.
    r.set ("rise", 0).set ("octRise", 0);
    Samples head (x.begin(), x.begin() + 72000), tail (x.begin() + 72000, x.end());
    r.run (head); r.turn ("trigger", 0); const Samples rest = difference (r.run (tail).l, tail);
    within ("half a second after Trigger off, dBFS", db (peak (rest, 0.5)), -300, -100);
    within ("and it fades instead of stopping, dBFS after 50 ms", db (rms (rest, 0.04, 0.06)), -40, 0);
    r.set ("trigger", 0).set ("trigger", 1).set ("vibDepth", 100).set ("vibRate", 50).set ("octFeedback", 0);
    const Samples v = difference (r.run (x).l, x); double lo = 1e9, hi = 0;
    for (double t = 1.0; t < 2.6; t += 0.01) { size_t i = at (t), n = 0; double first = 0, last = 0; for (size_t k = i; k < i + 1200; ++k) if (v[k] < 0 && v[k + 1] >= 0) { const double z = (double) k + v[k] / (v[k] - v[k + 1]); if (n++ == 0) first = z; last = z; } const double f = (double) (n - 1) * kFs / (last - first); lo = std::min (lo, f); hi = std::max (hi, f); }
    close ("Vibrato Depth at 100: half of the swing, cents", 0.5 * cents (hi, lo), 50, 6);
    // Another note: the feedback moves over.
    r.set ("vibDepth", 0);
    Samples two = string (110, -12, 1.5); const Samples b = string (146.83, -12, 1.5); two.insert (two.end(), b.begin(), b.end());
    const Samples moved = difference (r.run (two).l, two);
    close ("after a new note the feedback has its pitch, cents", cents (frequency (moved, 146.83, 2.2, 2.95), 146.83), 0, 5);

    section ("Held Note: resonator");
    r.set ("mode", 0).set ("depth", 100).set ("feedback", 100).set ("octFeedback", 100);
    Samples thirty; for (int i = 0; i < 10; ++i) { const auto s = string (110, -6, 3.0, 1.0); thirty.insert (thirty.end(), s.begin(), s.end()); }
    const Samples ring = difference (r.run (thirty).l, thirty);
    within ("loudest feedback in 30 s at full Depth, dBFS", db (peak (ring)), -60, -6);
    within ("last ten seconds against the ten before, dB", db (rms (ring, 20, 30) / rms (ring, 10, 20)), -1, 1);
    const double f = strongest (ring, 90, 130, 24.0, 26.0); close ("it rings at the note, cents", cents (f, 110), 0, 10);
    const auto build = [&r, &a2] (double depth) { r.set ("depth", depth).set ("octFeedback", 0); return rms (difference (r.run (a2).l, a2), 2.0, 3.0); };
    within ("Depth 100 builds more than Depth 0, dB", db (build (100) / build (0)), 3, 60);
}

void harmonicTable()
{
    section ("Harmonic Table");
    Rig r ("dynamics.feedback-harmonics");
    // Only the generator: Dry Kill on. The note does not decay.
    r.set ("dryKill", 1).set ("gain", 0).set ("attack", 20).set ("release", 20);
    const auto answer = [&r] (const Samples& x, double from = 0.6, double to = 1.4) { r.fx->reset(); const auto o = r.run (x); return strongest (o.l, 30, 2400, from, to); };
    r.set ("type", 8);
    close ("110 Hz, High to Low: tenth harmonic, cents from 1100 Hz", cents (answer (string (110, -12, 1.5, 0)), 1100), 0, 5);
    close ("82.4 Hz: fourteenth, cents from 1153.6 Hz", cents (answer (string (82.4, -12, 1.5, 0)), 1153.6), 0, 5);
    r.set ("type", 9); close ("110 Hz, Mid to Low: fourth, cents from 440 Hz", cents (answer (string (110, -12, 1.5, 0)), 440), 0, 5);
    r.set ("type", 3); close ("196 Hz, Oct +5th: cents from 588 Hz", cents (answer (string (196, -12, 1.5, 0)), 588), 0, 5);
    const double ratio[8] { 0.5, 1, 2, 3, 4, 5, 6, 7 }; double worst = 0;
    for (int t = 0; t < 8; ++t) { r.set ("type", t); worst = std::max (worst, std::abs (cents (answer (string (220, -12, 1.5, 0)), 220 * ratio[t]))); }
    within ("all eight fixed types on 220 Hz, worst error in cents", worst, 0, 5);
    r.set ("type", 1);
    const Samples chord = sum (string (110, -18, 1.5, 0), string (164.814, -12, 1.5, 0));
    r.set ("reference", 0); close ("A2 with a louder E3, Lowest: cents from 110 Hz", cents (answer (chord), 110), 0, 5);
    r.set ("reference", 1); close ("Loudest: cents from 164.8 Hz", cents (answer (chord), 164.814), 0, 5);
    r.set ("reference", 0);

    // Glide: as the string dies the harmonic steps down and never up again.
    r.set ("type", 8).set ("silence", -80).set ("offset", -80);
    const Samples dying = string (110, -6, 6.0, 8.0); r.fx->reset(); const auto glide = r.run (dying); double last = 1e9; bool down = true; std::printf ("      glide, Hz:");
    for (double t = 0.6; t < 5.8; t += 0.4) { const double f = strongest (glide.l, 80, 1250, t, t + 0.25); std::printf (" %.0f", f); down = down && f <= last * 1.01; last = f; } std::printf ("\n");
    yes ("High to Low only ever steps down", down);
    within ("and has come a long way after 48 dB of decay, harmonic number", last / 110, 0.9, 6.1);

    // Thresholds.
    r.set ("silence", -50).set ("type", 2);
    within ("input below Silence Threshold: generator output, dBFS", db (peak (r.run (string (220, -56, 1.0, 0)).l)), -300, -100);
    r.set ("offset", -30).set ("release", 200);
    { r.fx->reset(); Samples x = string (220, -12, 1.0, 0); const Samples q = string (220, -40, 1.5, 0); x.insert (x.end(), q.begin(), q.end()); const auto o = r.run (x);
      within ("a sudden drop below Offset Threshold fades it, dBFS after 0.6 s", db (level (o.l, 440, 1.6, 1.9)), -300, -60); }
    r.set ("offset", -80);
    { r.fx->reset(); Samples x = string (220, -12, 1.0, 0); const Samples q = string (220, -40, 1.5, 0); x.insert (x.end(), q.begin(), q.end()); const auto o = r.run (x);
      within ("with the threshold lower it goes on, dBFS", db (level (o.l, 440, 1.6, 1.9)), -30, 0); }

    // Times.
    r.set ("type", 1).set ("offset", -45);
    for (double ms : { 200.0, 1500.0 })
    {
        r.set ("attack", ms); const Samples x = string (440, -12, 0.004 * ms + 0.8, 0); r.fx->reset(); const auto o = r.run (x);
        double start = 0; for (size_t i = 0; i < o.l.size(); ++i) if (std::abs (o.l[i]) > 1e-5f) { start = (double) i / kFs; break; }
        share ("rise to 90 % at Attack " + std::to_string ((int) ms) + ", ms", 1e3 * riseTime (o.l, 440, start, (double) x.size() / kFs), ms, 0.15);
    }
    r.set ("attack", 20);
    const auto tail = [&r] (int trails) { r.set ("trails", trails).set ("release", 800); Samples x = string (440, -12, 1.0, 0); x.resize (at (2.5), 0.0f); const auto o = r.run (x); return db (level (o.l, 440, 1.3, 1.4)); };
    const double with = tail (1), without = tail (0);
    within ("Trails on: still there 0.35 s after the note, dBFS", with, -50, -12); within ("Trails off: gone, dBFS", without, -300, -80);
    close ("tailSeconds() follows Release and Trails", r.set ("trails", 1).fx->tailSeconds(), 1.2, 0.05);

    // Random types.
    r.set ("release", 20).set ("type", 10).set ("onset", 9);
    Samples picks; for (int i = 0; i < 8; ++i) { Samples n = string (110, -12, 0.5, 40); picks.insert (picks.end(), n.begin(), n.end()); }
    r.fx->reset(); const auto o = r.run (picks); std::vector<int> h; std::printf ("      harmonics after each pick:");
    for (int i = 0; i < 8; ++i) { const double f = strongest (o.l, 180, 920, 0.5 * i + 0.25, 0.5 * i + 0.45); h.push_back ((int) std::lround (f / 110)); std::printf (" %d", h.back()); } std::printf ("\n");
    bool repeats = false, inside = true; for (size_t i = 0; i < h.size(); ++i) { inside = inside && h[i] >= 2 && h[i] <= 8; if (i > 0 && h[i] == h[i - 1]) repeats = true; }
    yes ("Random Onset stays between 2 and 8", inside); yes ("and never takes the same one twice in a row", ! repeats);

    // Dry signal and gain range.
    r.set ("type", 1).set ("gain", -40).set ("dryKill", 0).set ("dryLevel", 6);
    const Samples x = string (440, -30, 0.5, 0); close ("Dry Level at +6, dB", db (rms (r.run (x).l, 0.1, 0.4) / rms (x, 0.1, 0.4)), 6, 0.1);
    r.set ("dryKill", 1); within ("Dry Kill, feedback at its minimum: silence, dBFS", db (peak (r.run (x).l)), -300, -120);
}
} // namespace

int main()
{
    heldNote();
    harmonicTable();
    return finish();
}
