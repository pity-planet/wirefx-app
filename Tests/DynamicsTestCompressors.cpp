// Behavioural compressors and limiters against their published figures: static curves
// from the ratio formula, times on a tone that jumps, ranges at the ends of the knobs.
#include "DynamicsTestTools.h"

#include <algorithm>
#include <complex>

using namespace dyntest;

namespace
{
constexpr double kDbu = 12.0;                    // full scale in dBu, sine peak

double out (Rig& r, double hz, double inDb, double seconds = 1.5) { r.fx->reset(); return db (level (r.run (sine (hz, dbToGain (inDb), seconds)).l, hz, 0.6 * seconds, seconds)); }
double shown (Rig& r, double hz, double inDb, double seconds = 1.5) { r.fx->reset(); return r.run (sine (hz, dbToGain (inDb), seconds)).shown.back(); }

// Attack and release as the display shows them, 63 % of the change in dB.
struct Times { double attack, release, top; };
Times times (Rig& r, double hz, double lowDb, double highDb, double hold, double after)
{
    r.fx->reset();
    const auto o = r.run (steps (hz, { { dbToGain (lowDb), 0.3 }, { dbToGain (highDb), hold }, { dbToGain (lowDb), after } }), 1);
    const double end = 0.3 + hold;
    return { 1e3 * timeTo (o, 0.3, end - 0.0005, 0.632), 1e3 * timeTo (o, end, end + after - 0.001, 0.632), o.shownAt (end - 0.0005) };
}

void rmsVca()
{
    section ("Power Meter");
    Rig r ("dynamics.rms-vca");
    r.set ("output", 0).set ("threshold", -10).set ("ratio", 0.75);
    close ("4:1, threshold -10 dBu, input +10 dBu: output, dBu", out (r, 1000, 10 - kDbu) + kDbu, -10 + 20 / 4.0, 0.3);
    r.set ("ratio", 2.0);
    close ("-1:1, the same input: output, dBu", out (r, 1000, 10 - kDbu) + kDbu, -30, 0.5);
    r.set ("ratio", 1.0).set ("threshold", -40);
    // Loud jumps are caught faster: one first-order window for all of them.
    const double tau = 10 * std::log10 (std::exp (1.0)) / 125.0, published[3] { 15, 5, 3 };
    for (int i = 0; i < 3; ++i)
    {
        const double d = 10.0 * (i + 1), x = std::pow (10.0, d / 10), goal = std::pow (10.0, 0.632 * d / 10);
        const double hand = -1e3 * tau * std::log (1 - (goal - 1) / (x - 1));
        r.fx->reset();
        const auto o = r.run (steps (4000, { { dbToGain (-45), 0.5 }, { dbToGain (-45 + d), 0.5 } }), 1);
        const double t = 1e3 * timeTo (o, 0.5, 0.999, 0.632);
        share ("time to 63 % of a " + std::to_string ((int) d) + " dB jump, ms, against the window by hand", t, hand, 0.06);
        close ("the same against the published figure, ms", t, published[i], 0.35 * published[i]);
    }
    r.fx->reset();
    const auto o = r.run (steps (4000, { { dbToGain (9), 0.6 }, { 1e-6, 0.8 } }), 1);
    const double from = o.shownAt (0.599);
    for (const auto& [d, ms] : { std::pair { 1.0, 8.0 }, { 10.0, 80.0 }, { 50.0, 400.0 } })
    {
        size_t k = at (0.6); while (k < o.shown.size() && o.shown[k] > from - d) ++k;
        share ("release by " + std::to_string ((int) d) + " dB, ms (published)", 1e3 * ((double) k / kFs - 0.6), ms, 0.10);
    }
    within ("reduction for +21 dBu, dB (published: 60 at least)", from, 60, 62);
    r.set ("ratio", 2.0); within ("beyond infinite ratio it goes further, dB", shown (r, 1000, 0), 60, 120);

    r.set ("ratio", 0.75).set ("threshold", -10);
    const double s = shown (r, 1000, -6);
    Samples square = sine (1000, 1.0, 1.5); const float a = (float) (dbToGain (-6) / std::sqrt (2.0)); for (float& x : square) x = x >= 0 ? a : -a;
    r.fx->reset();
    close ("a square wave of the same RMS gets the same reduction, dB", r.run (square).shown.back() - s, 0, 0.2);
    r.set ("ratio", 0).set ("output", 20); close ("Output at maximum, dB", out (r, 1000, -40) + 40, 20, 0.1);
    r.set ("output", -20); close ("Output at minimum, dB", out (r, 1000, -20) + 20, -20, 0.1);
    r.set ("output", 0).set ("ratio", 0.75).set ("knee", 1);
    within ("gradual knee: some reduction at the threshold, dB", shown (r, 1000, -22), 0.5, 1.5);
    r.set ("knee", 0); close ("hard knee: none 1 dB below it", shown (r, 1000, -23.5), 0, 0.05);
    // A click is short against the window: a peak detector would take far more.
    r.set ("threshold", -20).set ("ratio", 1.0);
    Samples click = sine (1000, dbToGain (-40), 0.4); for (size_t i = at (0.2); i < at (0.2) + 24; ++i) click[i] = 0.9f;
    r.fx->reset(); const auto c = r.run (click, 1);
    Rig p ("dynamics.peak-dual-release"); p.set ("threshold", -20).set ("ratio", 100).set ("attack", 0.2);
    const auto q = p.run (click, 1);
    within ("a half millisecond click: reduction, dB", *std::max_element (c.shown.begin(), c.shown.end()), 0, 16);
    within ("the peak detector of Double Return takes more, dB", *std::max_element (q.shown.begin(), q.shown.end()) - *std::max_element (c.shown.begin(), c.shown.end()), 3, 40);
    r.set ("link", 1);
    const auto w = r.run (sine (1000, 0.5, 0.6), sine (700, 0.05, 0.6));
    close ("linked: both sides get the same gain, dB", db (level (w.l, 1000, 0.3, 0.6) / 0.5) - db (level (w.r, 700, 0.3, 0.6) / 0.05), 0, 0.05);
}

void dualRelease()
{
    section ("Double Return");
    Rig r ("dynamics.peak-dual-release");
    r.set ("output", 0).set ("ratio", 100).set ("threshold", -30);
    for (double a : { 0.2, 2.0, 20.0 }) { r.set ("attack", a).set ("release", 100); share ("attack at " + std::to_string (a).substr (0, 4) + " ms", times (r, 8000, -60, -10, 0.4, 0.5).attack, a, 0.15); }
    // The slow way back, after two seconds of overload.
    r.set ("attack", 0.2);
    for (double ms : { 100.0, 3000.0 }) { r.set ("release", ms); share ("release after 2 s of overload at " + std::to_string ((int) ms) + " ms", times (r, 8000, -90, -10, 2.0, ms > 1000 ? 12.0 : 1.0).release, ms, ms > 1000 ? 0.20 : 0.15); }
    within ("release after a 5 ms burst with the knob at 3 s, ms", times (r, 8000, -90, -10, 0.005, 6.0).release, 0, 150);
    r.set ("threshold", -10).set ("ratio", 4);
    const auto curve = [] (double over) { return 0.75 * (over - 6 * std::log1p (over / 6)); };
    for (double over : { 6.0, 20.0 }) close ("progressive ratio " + std::to_string ((int) over) + " dB above the threshold, dB", shown (r, 1000, -22 + over), curve (over), 0.1);
    const auto slope = [&curve] (double x) { return 1.0 / (1.0 - (curve (x + 0.5) - curve (x - 0.5))); };
    within ("which starts at 1:1", slope (0.6), 1.0, 1.1); within ("and approaches the set 4:1", slope (60), 3.0, 4.0);
    for (double t : { -40.0, 22.0 })
    {
        r.set ("threshold", t).set ("ratio", 100).set ("gain", t > 0 ? 15 : 0);
        const double at0 = t - kDbu - (t > 0 ? 15 : 0);
        close ("threshold at " + std::to_string ((int) t) + " dBu: nothing below", shown (r, 1000, at0 - 0.1), 0, 0.02);
        within ("and a start above", shown (r, 1000, at0 + 3), 0.3, 1.2);
    }
    r.set ("gain", 0).set ("threshold", -20).set ("attack", 5);
    const auto o = r.run (sine (1000, 0.5, 0.6), sine (700, 0.05, 0.6));
    close ("tied: equal reduction, dB", db (level (o.l, 1000, 0.3, 0.6) / 0.5) - db (level (o.r, 700, 0.3, 0.6) / 0.05), 0, 0.05);
    r.set ("link", 0);
    const auto a = r.run (sine (1000, 0.5, 0.6), sine (700, 0.02, 0.6));
    close ("untied: the quiet side is left alone, dB", db (level (a.r, 700, 0.3, 0.6) / 0.02), 0, 0.05);
}

void otaBlend()
{
    section ("Pocket Press");
    Rig r ("dynamics.ota-blend");
    r.set ("blend", 0).set ("volume", 6);
    double worst = 0; for (double f : { 100.0, 1000.0, 9000.0 }) worst = std::max (worst, std::abs (out (r, f, -20) + 20 - 6));
    within ("Blend at 0: input times Volume, error in dB", worst, 0, 0.1);
    r.set ("volume", 15); close ("Volume at maximum, dB", out (r, 1000, -40) + 40, 15, 0.2);
    r.set ("volume", 0).set ("blend", 100);
    double g[3]; for (int i = 0; i < 3; ++i) { r.set ("comp", i); g[i] = out (r, 1000, -80) + 80; }
    close ("small-signal gain, Low to Mid, dB", g[1] - g[0], 10, 0.5); close ("Mid to High, dB", g[2] - g[1], 10, 0.5);
    r.set ("comp", 2);
    double last = 1e9; bool shorter = true;
    for (int i = 0; i < 4; ++i) { r.set ("speed", i); const auto t = times (r, 1000, -80, -20, 0.5, 5.0); std::printf ("      position %d: attack %.2f ms, recovery %.0f ms\n", i + 1, t.attack, t.release); shorter = shorter && t.release < last; last = t.release; }
    yes ("recovery gets strictly shorter from 1 to 4", shorter);
    r.set ("speed", 0);
    within ("held level: output rises less than 2 dB for 20 dB of input", out (r, 1000, -15, 2.0) - out (r, 1000, -35, 2.0), 0, 2);
    r.set ("comp", 0).set ("highCut", 1);
    const double dull = out (r, 6000, -60) - out (r, 500, -60);
    r.set ("highCut", 0);
    close ("high cut: -3 dB at 6 kHz", dull - (out (r, 6000, -60) - out (r, 500, -60)), -3.0, 0.4);
    r.set ("pad", 1); const double p = out (r, 1000, -60); r.set ("pad", 0); close ("pad, dB", p - out (r, 1000, -60), -10, 0.2);
    // Even without reduction the cell bends, symmetrically.
    const auto o = r.run (sine (1000, 0.3, 1.0));
    within ("third harmonic of a loud tone, dB", db (level (o.l, 3000, 0.5, 1.0) / level (o.l, 1000, 0.5, 1.0)), -45, -15);
    within ("second harmonic, dB", db (level (o.l, 2000, 0.5, 1.0) / level (o.l, 1000, 0.5, 1.0)), -300, -70);
}

void optoBass()
{
    section ("Amber Floor");
    Rig r ("dynamics.opto-bass");
    r.set ("level", 0);
    const auto ratio = [&r] (double threshold) { const double a = shown (r, 100, threshold + 7, 2.0), b = shown (r, 100, threshold + 10, 2.0); return 3.0 / (3.0 - (b - a)); };
    r.set ("compress", 5); share ("slope at Compress 5 (published 3:1)", ratio (-24), 3.0, 0.10);
    r.set ("compress", 10); share ("slope at Compress 10 (published 10:1)", ratio (-30), 10.0, 0.15);
    r.set ("compress", 0); close ("reduction at Compress 0, dB", shown (r, 100, -10), 0, 0.1);
    r.set ("compress", 10);
    for (const auto& [k, ms] : { std::pair { 0.0, 75.0 }, { 5.0, 212.0 }, { 10.0, 600.0 } }) { r.set ("release", k); share ("release at " + std::to_string ((int) k) + ", ms", times (r, 1000, -90, -8, 1.0, 9.0).release, ms, 0.15); }
    r.set ("compress", 0).set ("level", 14); close ("Level at maximum, dB", out (r, 100, -50) + 50, 14, 0.2);
    r.set ("level", 0); const double flat = out (r, 100, -40); r.set ("pad", 1); close ("pad, dB", out (r, 100, -40) - flat, -15, 0.2);
    r.set ("pad", 0);
    // Input buffer: a sine of 1.5 V rms is well into its rounding, far below it is clean.
    const double clip = db (1.5 * std::sqrt (2.0) / kFullScaleVolts);
    close ("buffer at 1.5 V rms, gain in dB", out (r, 100, clip) - clip, 0.5 * db (1 / std::sqrt (2.0)) , 1.0);
    const auto o = r.run (sine (100, dbToGain (-40), 1.0)); within ("distortion far below that, %", 100 * thd (o.l, 100, 0.5, 1.0), 0, 0.01);
    close ("bass is not cut: 30 Hz, dB", out (r, 30, -40) + 40, 0, 0.1);
    r.set ("compress", 7).set ("release", 5);
    const auto tail = [&r] (int led) { r.set ("led", led); const auto q = r.run (steps (1000, { { 0.3, 0.6 }, { 1e-5, 8.0 } }), 16); double t = 0; for (size_t i = at (0.6) / 16; i < q.shown.size(); ++i) if (q.shown[i] < 0.5) { t = 16.0 * (double) i / kFs - 0.6; break; } return t; };
    within ("Follow light: the last 3 dB take longer by", tail (1) / tail (0), 1.5, 6);
}

void variMu()
{
    section ("Remote Cutoff");
    Rig r ("dynamics.vari-mu");
    r.set ("output", 0).set ("threshold", 5).set ("dc", 5);
    const double attack[6] { 0.2, 0.2, 0.4, 0.8, 0.4, 0.2 };
    for (int i = 0; i < 6; ++i)
    {
        // A square wave: its level is there at once.
        r.set ("time", i);
        Samples x = sine (2000, 1.0, 0.3); for (size_t k = 0; k < x.size(); ++k) x[k] = (x[k] >= 0 ? 1.0f : -1.0f) * (k < at (0.1) ? 1e-4f : 0.22f);
        const auto o = r.run (x, 1);
        close ("attack, ms, position " + std::to_string (i + 1) + " (published)", 1e3 * timeTo (o, 0.1, 0.12, 0.632), attack[i], 0.5 * attack[i]);
    }
    // The published release is taken as nearly complete: 90 % in dB.
    const double release[4] { 0.3, 0.8, 2.0, 5.0 };
    const auto inputFor = [&r] (double reduction) { double lo = -40, hi = 20; for (int n = 0; n < 22; ++n) { const double m = 0.5 * (lo + hi); (shown (r, 1000, m, 0.5) < reduction ? lo : hi) = m; } return lo; };
    for (int i = 0; i < 4; ++i)
    {
        r.set ("time", i); const double in = inputFor (10); r.fx->reset();
        const auto o = r.run (steps (1000, { { dbToGain (in), 0.6 }, { 1e-5, 14.0 } }), 16);
        close ("release from 10 dB, s, position " + std::to_string (i + 1) + " (published)", timeTo (o, 0.6, 14.5, 0.90), release[i], 0.3 * release[i]);
    }
    for (int i = 4; i < 6; ++i)
    {
        r.set ("time", i); const double in = inputFor (10), want = i == 4 ? 10 : 25; r.fx->reset();
        const auto brief = r.run (steps (1000, { { dbToGain (in), 0.05 }, { 1e-5, 12.0 } }), 16);
        r.fx->reset();
        const auto o = r.run (steps (1000, { { dbToGain (in), 12.0 }, { 1e-5, 40.0 } }), 16);
        close ("release after long limiting, s, position " + std::to_string (i + 1) + " (published)", timeTo (o, 12.0, 51.9, 0.90), want, 0.4 * want);
        within ("and after 50 ms: half is gone sooner, s", timeTo (brief, 0.05, 11.9, 0.5) / timeTo (o, 12.0, 51.9, 0.5), 0, 0.6);
    }
    r.set ("time", 1).set ("threshold", 10);   // soft enough for the tubes to be straight
    const auto ratio = [&] (double d) { r.set ("dc", d); const double a = inputFor (5), b = inputFor (15); return (b - a) / (b - a - 10); };
    const double soft = ratio (0), hard = ratio (10);
    close ("ratio between 5 and 15 dB, DC threshold at 0 (published 2:1)", soft, 2, 0.6);
    close ("ratio between 5 and 15 dB, DC threshold at 10 (published 30:1)", hard, 30, 9);
    r.set ("dc", 10).set ("threshold", 10).set ("input", 20);
    close ("reduction at the end of the tube's range, 14.1 V above idle, dB", shown (r, 1000, 6), 32, 1.5);
    r.set ("dc", 5).set ("threshold", 5).set ("input", 0);
    const auto bent = [&r] (double in) { r.fx->reset(); const auto o = r.run (sine (1000, dbToGain (in), 1.0)); return std::pair { thd (o.l, 1000, 0.5, 1.0), level (o.l, 2000, 0.5, 1.0) / level (o.l, 1000, 0.5, 1.0) }; };
    within ("distortion grows with reduction: 24 dB more input", bent (0).first / bent (-24).first, 5, 1000);
    within ("no even harmonics, dB", db (bent (0).second), -300, -70);
    r.set ("link", 2);
    const auto m = r.run (sine (1000, 0.4, 0.6), sine (1000, 0.4, 0.6)); const double mono = m.shown.back();
    Samples neg = sine (1000, 0.02, 0.6); for (float& x : neg) x = -x;
    const auto w = r.run (sum (sine (1000, 0.4, 0.6), sine (300, 0.02, 0.6)), sum (sine (1000, 0.4, 0.6), [] { auto x = sine (300, 0.02, 0.6); for (float& v : x) v = -v; return x; }()));
    const double mid = 0.5 * (level (w.l, 1000, 0.3, 0.6) + level (w.r, 1000, 0.3, 0.6)) / 0.4, side = level (w.l, 300, 0.3, 0.6) / 0.02;
    within ("sum and difference: the loud middle is reduced, dB", db (mid), -mono - 1, -mono + 1);
    close ("the quiet sides are not, dB", db (side), 0, 0.5);
}

void cleanComp()
{
    section ("Plain Ratio");
    Rig r ("dynamics.clean-comp");
    r.set ("level", 0).set ("knee", 0).set ("threshold", -30).set ("ratio", 4);
    close ("-10 dBFS at 4:1, threshold -30: output, dBFS", out (r, 1000, -10), -25, 0.1);
    double worst = 0;
    for (double in : { -28.0, -20.0, -5.0, 0.0 }) for (double k : { 2.0, 8.0, 100.0 }) { r.set ("ratio", k); worst = std::max (worst, std::abs (out (r, 1000, in) - (-30 + (in + 30) / k))); }
    within ("twelve more points of the curve, worst error, dB", worst, 0, 0.1);
    r.set ("ratio", 4).set ("knee", 6).set ("threshold", -24);
    close ("reduction at the threshold with a 6 dB knee, dB", shown (r, 1000, -24), 0.75 * 9 / 12, 0.05);
    close ("reduction 3.1 dB below it, dB", shown (r, 1000, -27.1), 0, 0.01);
    r.set ("knee", 0).set ("ratio", 100).set ("threshold", -40);
    for (double a : { 0.1, 5.0, 100.0 }) { r.set ("attack", a).set ("release", 100); share ("attack at " + std::to_string (a).substr (0, 5) + " ms", times (r, 10000, -60, -10, std::max (0.1, 0.008 * a), 0.2).attack, a, a < 1 ? 0.35 : 0.10); }
    r.set ("attack", 1);
    for (double ms : { 10.0, 200.0, 2000.0 }) { r.set ("release", ms); share ("release at " + std::to_string ((int) ms) + " ms", times (r, 10000, -60, -10, 0.3, 0.008 * ms).release, ms, 0.10); }
    r.set ("threshold", -20).set ("ratio", 4).set ("attack", 5).set ("release", 200);
    const auto o = r.run (sine (1000, dbToGain (-6.67), 1.5)); within ("distortion at 10 dB of reduction, %", 100 * thd (o.l, 1000, 0.8, 1.5), 0, 0.1);
    // External side chain: a loud key turns a quiet signal down.
    r.set ("sidechain", 1); const Samples key = sine (300, 0.5, 0.6), quiet = sine (1000, 0.01, 0.6);
    const auto k = r.run (quiet, quiet, &key);
    close ("external key at -6 dBFS: reduction of a quiet tone, dB", -db (level (k.l, 1000, 0.3, 0.6) / 0.01), 0.75 * (20 - 6.02), 0.1);
    r.set ("sidechain", 0).set ("scHp", 500);
    within ("side chain low cut: 60 Hz is heard 36 dB softer, reduction in dB", shown (r, 60, -6), 0, 0.1);
    r.set ("mix", 0); close ("Mix at 0: unity, dB", out (r, 1000, 0), 0, 0.01);
}

void fixedLaws()
{
    section ("Steady Slope, Rising Slope");
    Rig r ("dynamics.fixed-slope");
    r.set ("sens", 10).set ("level", 0);
    close ("Sensitivity 10, input -16 dBFS: output, dBFS", out (r, 1000, -16), -56 + 40 / 2.35, 0.3);
    r.set ("sens", 0); close ("Sensitivity 0, input -20 dBFS: unchanged", out (r, 1000, -20), -20, 0.1);
    r.set ("sens", 5); const double t = -32.5;
    close ("ratio between 10 and 20 dB over the threshold", 10 / (out (r, 1000, t + 20) - out (r, 1000, t + 10)), 2.35, 0.05);
    r.set ("sens", 0).set ("level", 12); close ("Level at maximum, dB", out (r, 1000, -40) + 40, 12, 0.1);
    Rig s ("dynamics.rising-slope");
    s.set ("level", 0).set ("amount", 0); close ("Amount 0, input -10 dBFS: output, dBFS", out (s, 1000, -10), -20, 0.3);
    s.set ("amount", 10); close ("Amount 10: output, dBFS", out (s, 1000, -10), -38.5, 0.3);
    close ("input at -41 dBFS: unchanged", out (s, 1000, -41), -41, 0.1);
    s.set ("level", 30); close ("Level at maximum, dB", out (s, 1000, -60) + 60, 30, 0.1);
}

void earlyLimiter()
{
    section ("Early Warning");
    Rig r ("dynamics.lookahead-limiter");
    const int want[4] { 0, 48, 144, 288 };
    for (int i = 0; i < 4; ++i)
    {
        r.set ("lookahead", i);
        close ("latencySamples() at step " + std::to_string (i), r.fx->latencySamples(), want[i], 0);
        Samples x = silence (0.05); x[100] = 0.2f; const auto o = r.run (x);
        size_t k = 0; while (k < o.l.size() && o.l[k] == 0.0f) ++k;
        close ("measured delay of an impulse against it", (double) k - 100 - want[i], 0, 0);
    }
    // Bursts, clicks, noise: nothing may leave above the threshold.
    Samples nasty = steps (997, { { 0.01, 0.05 }, { 1.0, 0.05 }, { 0.05, 0.05 }, { 2.0, 0.03 }, { 0.0, 0.05 } });
    for (size_t i = 0; i < nasty.size(); i += 997) nasty[i] += (i / 997) % 2 ? 1.5f : -1.5f;
    const Samples high = steps (11300, { { 0.01, 0.02 }, { 1.0, 0.05 }, { 0.1, 0.02 }, { 1.4, 0.02 } }); nasty.insert (nasty.end(), high.begin(), high.end());
    dsp::Noise n (77); for (int i = 0; i < 9600; ++i) nasty.push_back ((float) (1.6 * n.next()));
    r.set ("threshold", -10).set ("release", 20);
    for (int i = 1; i < 4; ++i)
    {
        r.set ("lookahead", i); const auto o = r.run (nasty);
        within ("overshoot at INF:1, look-ahead step " + std::to_string (i) + ", dB", db (peak (o.l)) + 10, -10, 0.1);
        // Between the samples: eightfold interpolation with a long sinc.
        double top = 0; for (size_t k = 40; k + 40 < o.l.size(); ++k) if (std::abs (o.l[k]) > 0.8 * dbToGain (-10)) for (int f = 1; f < 8; ++f) { double s = 0; for (int q = -32; q <= 32; ++q) { const double t = f / 8.0 - q; s += o.l[(size_t) ((int) k + q)] * std::sin (kPi * t) / (kPi * t) * (0.5 + 0.5 * std::cos (kPi * t / 33)); } top = std::max (top, std::abs (s)); }
        within ("the same between the samples, white noise included, dB", db (top) + 10, -10, 1.0);
    }
    r.set ("lookahead", 2);
    const Samples soft = sum (sine (440, 0.1, 0.5), sine (3000, 0.1, 0.5)); const auto o = r.run (soft);
    double e = 0; for (size_t k = 144; k < soft.size(); ++k) e = std::max (e, (double) std::abs (o.l[k] - soft[k - 144]));
    within ("below the threshold: a delayed copy, largest error", e, 0, 2e-7);
    r.set ("threshold", -40);
    for (double ms : { 50.0, 500.0 }) { r.set ("release", ms); const auto q = r.run (steps (10000, { { 1e-4, 0.1 }, { 0.3, 0.2 }, { 1e-4, 0.012 * ms } }), 1); share ("release at " + std::to_string ((int) ms) + " ms", 1e3 * timeTo (q, 0.306, 0.3 + 0.012 * ms - 0.01, 0.632), ms, 0.10); }
    r.set ("threshold", -20).set ("ratio", 10); close ("4:1, 12 dB over: reduction, dB", shown (r, 1000, -8), 9, 0.1);
    r.set ("lookahead", 0).set ("ratio", 17).set ("threshold", -40).set ("release", 100);
    for (double a : { 1.0, 30.0 }) { r.set ("attack", a); share ("Look-ahead off: attack at " + std::to_string ((int) a) + " ms", times (r, 10000, -60, -10, 0.3, 0.3).attack, a, 0.12); }
    r.set ("threshold", -10).set ("lookahead", 1).set ("link", 0);
    const auto u = r.run (sine (1000, 1.0, 0.4), sine (700, 0.1, 0.4)); close ("Link off: the quiet side keeps its level, dB", db (level (u.r, 700, 0.2, 0.4) / 0.1), 0, 0.01);
    r.set ("link", 1); const auto v = r.run (sine (1000, 1.0, 0.4), sine (700, 0.1, 0.4)); close ("Link on: it follows, dB", db (level (v.r, 700, 0.2, 0.4) / 0.1), -10, 0.1);
    // Changing the look-ahead while it runs may fade but not click.
    r.set ("threshold", 0); r.fx->reset(); auto x = sine (200, 0.3, 0.3); Samples left (x.begin(), x.begin() + 4800), right (x.begin() + 4800, x.end());
    auto first = r.run (left); r.turn ("lookahead", 3); auto second = r.run (right);
    double jump = std::abs (second.l[0] - first.l.back()); for (size_t i = 1; i < second.l.size(); ++i) jump = std::max (jump, (double) std::abs (second.l[i] - second.l[i - 1]));
    within ("largest step between samples while the delay changes (tone alone 0.0079)", jump, 0, 0.012);
}

void boostComp()
{
    section ("Front Push");
    Rig r ("dynamics.boost-comp");
    r.set ("comp", 0).set ("output", 0);
    const auto cap = [] (double f, double c) { return 1.0 / Cx (0, 2 * kPi * f * c); };
    const auto theory = [&cap] (double f, double pot)
    {
        const Cx fb = 1.0 / (1 / 56e3 + 1.0 / cap (f, 50e-12)), leg = pot + 2.7e3 + cap (f, 4.7e-6), in = 10e6 / (10e6 + cap (f, 0.1e-6));
        return in * (1.0 + fb / leg) * 10e3 / (10.47e3 + cap (f, 15e-6));
    };
    const double divider = db (10e3 / 10.47e3);
    r.set ("drive", 0); close ("boost at Drive 0, dB (specification 0.92)", out (r, 1000, -80) + 80 - divider, 0.92, 0.25);
    r.set ("drive", 10); close ("boost at Drive 10, dB (specification 26.75)", out (r, 1000, -80) + 80 - divider, 26.75, 0.25);
    double worst = 0;
    for (double d : { 0.0, 5.0, 10.0 }) for (double f : { 20.0, 100.0, 1000.0, 10000.0 })
    {
        const double pot = 500e3 * (1 - circuit::taperFraction (circuit::Taper::reverseAudio, d / 10));
        r.set ("drive", d); worst = std::max (worst, std::abs (out (r, f, -80) + 80 - db (std::abs (theory (f, pot)))));
    }
    within ("against the transfer function by hand, twelve points, dB", worst, 0, 0.25);
    r.set ("drive", 10);
    const auto o = r.run (sine (1000, dbToGain (-20), 0.6));
    within ("full Drive clips at the supply, V peak", peak (o.l, 0.3) * kFullScaleVolts, 2.6, 3.6);
    r.set ("drive", 3);
    close ("Comp 0: no reduction, dB", shown (r, 1000, -6), 0, 0.05);
    r.set ("comp", 10); within ("Comp 10: at most 18 dB", shown (r, 1000, 0), 12, 18);
    const double held = out (r, 1000, -10) - out (r, 1000, -30); within ("Comp 10: 20 dB of input make, dB", held, 1, 12);
    r.set ("comp", 0).set ("bass", 12); const double low = out (r, 40, -40); r.set ("bass", 0); close ("Bass at maximum, 40 Hz against flat, dB", low - out (r, 40, -40), 12, 1.2);
    r.set ("treble", -12); const double top = out (r, 15000, -40); r.set ("treble", 0); close ("Treble at minimum, 15 kHz against flat, dB", top - out (r, 15000, -40), -12, 0.8);
}
} // namespace

int main()
{
    rmsVca();
    dualRelease();
    otaBlend();
    optoBass();
    variMu();
    cleanComp();
    fixedLaws();
    earlyLimiter();
    boostComp();
    return finish();
}
