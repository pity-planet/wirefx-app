// Gates, expanders and the two digital swells: levels at which they open and close, how
// long that takes, what they leave, and how often they change their mind.
#include "DynamicsTestTools.h"

#include <algorithm>

using namespace dyntest;

namespace
{
// Gain in dB on the display while a steady tone plays.
double held (Rig& r, double hz, double inDb, double seconds = 1.0) { r.fx->reset(); return r.run (sine (hz, dbToGain (inDb), seconds)).shown.back(); }
// Time after `from` until the display falls to `level`, seconds; -1 when it never does.
double fallTo (const Rig::Out& o, double from, double level) { for (size_t i = at (from) / (size_t) o.step; i < o.shown.size(); ++i) if (o.shown[i] <= level) return (double) i * o.step / kFs - from; return -1.0; }
double riseTo (const Rig::Out& o, double from, double level) { for (size_t i = at (from) / (size_t) o.step; i < o.shown.size(); ++i) if (o.shown[i] >= level) return (double) i * o.step / kFs - from; return -1.0; }
// Tone that decays by so many dB per second.
Samples decaying (double hz, double fromDb, double perSecond, double seconds) { Samples x = sine (hz, 1.0, seconds); for (size_t i = 0; i < x.size(); ++i) x[i] *= (float) dbToGain (fromDb - perSecond * (double) i / kFs); return x; }
int closings (const Rig::Out& o, double open = -1.0, double shut = -40.0) { int n = 0; bool on = false; for (float g : o.shown) { if (g > open) on = true; else if (on && g < shut) { on = false; ++n; } } return n; }

void softGate()
{
    section ("Quiet Floor");
    Rig r ("dynamics.soft-gate");
    r.set ("threshold", -40);
    for (double ms : { 20.0, 150.0, 1000.0 })
    {
        r.set ("decay", ms);
        const auto o = r.run (steps (1000, { { 0.3, 0.2 }, { 1e-5, 0.002 * ms + 0.05 } }), 1);
        const double shut = fallTo (o, 0.2, -0.01);
        share ("from closing to -60 dB at Decay " + std::to_string ((int) ms) + ", ms", 1e3 * (fallTo (o, 0.2, -60) - shut), ms, 0.10);
    }
    close ("gain when open, dB", held (r, 1000, -30), 0, 0.05);
    r.fx->reset();
    const auto o = r.run (steps (4000, { { 1e-5, 0.1 }, { 0.3, 0.1 } }), 1);
    close ("opening to -1 dB, ms", 1e3 * riseTo (o, 0.1, -1.0), 1.0, 0.5);
    r.set ("decay", 100);
    const auto low = r.run (steps (1000, { { dbToGain (-30), 0.3 }, { dbToGain (-44), 1.5 } }), 16);
    within ("a tone 1 dB below the closing level: gain at the end, dB", low.shown.back(), -200, -99);
    close ("and it closes once", closings (low), 1, 0);
    const auto keep = r.run (steps (1000, { { dbToGain (-30), 0.3 }, { dbToGain (-42), 1.0 } }), 16);
    close ("a tone 1 dB above it stays, dB", keep.shown.back(), 0, 0.05);
    r.set ("level", 12); close ("Level at maximum, dB", db (level (r.run (sine (1000, 0.1, 0.4)).l, 1000, 0.2, 0.4) / 0.1), 12, 0.1);
}

void hardGate()
{
    section ("Latch Door");
    Rig r ("dynamics.hard-gate");
    r.set ("open", -30).set ("close", -40).set ("hold", 50).set ("decay", 20);
    const auto o = r.run (steps (1000, { { dbToGain (-35), 0.3 }, { dbToGain (-20), 0.3 }, { dbToGain (-35), 0.5 }, { dbToGain (-60), 0.5 } }), 1);
    within ("between the thresholds on the way up: shut, dB", o.shownAt (0.29), -200, -99);
    close ("between them on the way down: open, dB", o.shownAt (1.09), 0, 0.01);
    within ("below both: shut, dB", o.shown.back(), -200, -99);
    // The 5 ms detector needs its time to fall through the closing level; Hold adds to that.
    const auto closing = [&r] (double hold) { r.set ("hold", hold); const auto q = r.run (steps (1000, { { 0.1, 0.2 }, { 0.0, 0.8 } }), 1); return 1e3 * fallTo (q, 0.2, -0.01); };
    const double none = closing (0);
    for (double h : { 40.0, 200.0, 500.0 }) close ("Hold at " + std::to_string ((int) h) + ", ms", closing (h) - none, h, 1.5);
    share ("without Hold: the detector's own fall from -20 to -40 dBFS, ms", none, 5 * std::log (10.0), 0.10);
    r.set ("hold", 0);
    for (double d : { 5.0, 50.0, 500.0 }) { r.set ("decay", d); const auto q = r.run (steps (1000, { { 0.1, 0.2 }, { 0.0, 0.1 + 0.0015 * d } }), 1); share ("Decay to -60 dB at " + std::to_string ((int) d) + ", ms", 1e3 * (fallTo (q, 0.2, -60) - fallTo (q, 0.2, -0.01)), d, 0.10); }
    r.set ("hold", 40).set ("decay", 50);
    close ("a note that decays at 20 dB per second: closings", closings (r.run (decaying (110, -10, 20, 2.5), 16)), 1, 0);
    Samples rough = decaying (110, -10, 20, 2.5); dsp::Noise n (5); for (float& x : rough) x *= (float) (1.0 + 0.3 * n.next());
    close ("the same note with 3 dB of flutter", closings (r.run (rough, 16)), 1, 0);
    r.set ("open", -40).set ("close", -46).set ("scLow", 200);
    within ("low cut at 200 Hz: 60 Hz hum 8 dB above Open stays out, dB", held (r, 60, -32), -200, -99);
    r.set ("scLow", 20); close ("without it the hum opens the gate, dB", held (r, 60, -30), 0, 0.01);
    r.set ("range", -20); const auto q = r.run (steps (1000, { { 0.1, 0.2 }, { 0.001, 0.6 } }));
    close ("Range at -20: what is left, dB", db (level (q.l, 1000, 0.6, 0.8) / 0.001), -20, 0.1);
    r.set ("range", -100).set ("close", 0); // above Open: counts as equal
    close ("Close above Open: a steady tone over Open keeps it open, dB", held (r, 1000, -38), 0, 0.01);
    r.set ("close", -46).set ("sidechain", 1);
    const Samples key = sine (500, 0.3, 0.4), quiet = sine (1000, 0.001, 0.4), nothing (key.size(), 0.0f);
    close ("external key opens for a quiet signal, dB", r.run (quiet, quiet, &key).shown.back(), 0, 0.01);
    within ("and a silent key shuts out a loud one, dB", r.run (key, key, &nothing).shown.back(), -200, -99);
    const auto edge = r.set ("sidechain", 0).run (steps (6000, { { 0.0, 0.05 }, { 0.5, 0.05 } }), 1);
    within ("opening time, ms", 1e3 * (riseTo (edge, 0.05, -0.01) - riseTo (edge, 0.05, -99.0)), 0.1, 0.3);
}

void expanders()
{
    section ("Palm Shutter");
    Rig r ("dynamics.tight-gate");
    const auto time = [&r] { const auto o = r.run (steps (1000, { { 0.9, 0.3 }, { 1e-4, 2.5 } }), 1); return 1e3 * (fallTo (o, 0.3, 0.632 * o.shown.back()) - fallTo (o, 0.3, -0.05)); };
    r.set ("gate", 0); share ("closing time at 0, ms", time(), 180, 0.10);
    r.set ("gate", 10); share ("closing time at 10, ms", time(), 12, 0.10);
    r.set ("gate", 0); close ("slope at 0: 1:2, gain 10 dB below -70, dB", held (r, 1000, -80, 2.0), -10, 0.3);
    r.set ("gate", 10); close ("slope at 10: 1:20, gain 3 dB below -20, dB", held (r, 1000, -23), -57, 0.5);
    double last = -200; bool rises = true;
    for (double g = 0; g <= 10; g += 1)
    {
        r.set ("gate", g); double lo = -100, hi = 0;
        for (int n = 0; n < 12; ++n) { const double m = 0.5 * (lo + hi); (held (r, 1000, m, 0.2) > -0.2 ? hi : lo) = m; }
        rises = rises && hi > last; last = hi;
    }
    yes ("the knob strictly raises the threshold", rises);
    r.set ("range", 1).set ("gate", 0); close ("Extended, knob at 0: -88 dBFS passes, dB", held (r, 1000, -88), 0, 0.05);
    r.set ("range", 0); within ("Normal: it does not, dB", held (r, 1000, -88, 2.0), -25, -15);

    section ("Two Step Hush");
    Rig e ("dynamics.two-step-expander");
    const double want[2][2] { { -10, -20 }, { -30, -60 } };
    for (int a = 0; a < 2; ++a)
    {
        e.set ("amount", a);
        close (a ? "More, 10 dB below the threshold, dB" : "Less, 10 dB below the threshold, dB", held (e, 1000, -50, 2.0), want[a][0], 0.4);
        close (a ? "More, 60 dB below, dB" : "Less, 60 dB below, dB", held (e, 1000, -100, 2.0), want[a][1], 0.4);
        close ("above the threshold, dB", held (e, 1000, -39), 0, 0.05);
    }
}

void decayKeeper()
{
    section ("Decay Keeper");
    Rig r ("dynamics.decay-keeper");
    r.set ("detect", 1).set ("threshold", 50);                       // -60 dBFS
    for (double p : { 50.0, 75.0, 100.0 })
    {
        const double seconds = 0.02 * std::pow (100.0, p / 100);
        r.set ("release", p);
        const auto o = r.run (decaying (1000, -30, 10, 3.0 + 1.3 * seconds + 0.5), 16);
        // The level passes the threshold after three seconds, give or take the detector.
        const double from = fallTo (o, 1.0, -6.0);
        share ("from the threshold to -60 dB at Release " + std::to_string ((int) p) + ", s", fallTo (o, 1.0, -59.9) - from, seconds, 0.15);
    }
    // How suddenly does the fall change around the threshold? Slope over 50 ms, change from one window to the next.
    const auto o = r.run (decaying (1000, -30, 10, 5.0), 16);
    double most = 0; const double cross = fallTo (o, 1.0, -6.0);
    for (double t = cross - 0.6; t < cross + 0.3; t += 0.01) { const double a = o.shownAt (t - 0.05), b = o.shownAt (t), c = o.shownAt (t + 0.05); most = std::max (most, std::abs ((c - b) - (b - a))); }
    within ("largest change of slope there, dB per 50 ms", most, 0, 4);
    r.set ("release", 75);
    const auto cut = r.run (steps (1000, { { dbToGain (-30), 0.5 }, { 1e-6, 2.0 } }), 16);
    within ("a muted note is gone long before the Release time of 632 ms, ms", 1e3 * fallTo (cut, 0.5, -60), 5, 200);
    close ("well above the threshold: untouched, dB", held (r, 1000, -40), 0, 0.01);
    r.set ("threshold", 0); close ("Threshold 0 is off, dB", held (r, 1000, -110), 0, 0.01);
    // A delay tail that the guitar no longer plays.
    r.set ("threshold", 50).set ("detect", 0).set ("release", 30);
    const Samples guitar = steps (440, { { 0.3, 0.5 }, { 0.0, 1.0 } }), tail = sine (440, 0.1, 1.5);
    within ("keyed from the rig input: a loud tail with a silent guitar, dB", db (level (r.run (tail, tail, &guitar).l, 440, 1.0, 1.5) / 0.1), -300, -80);
    r.set ("detect", 1); close ("listening to the block's input it stays, dB", db (level (r.run (tail, tail, &guitar).l, 440, 1.0, 1.5) / 0.1), 0, 0.05);
}

void rackShutter()
{
    section ("Rack Shutter");
    Rig r ("dynamics.rack-shutter");
    r.set ("colour", 0).set ("threshold", -40);
    for (double g : { 20.0, 40.5, 80.0 }) { r.set ("range", g); const auto o = r.run (steps (1000, { { 0.1, 0.2 }, { 0.001, 1.5 } })); close ("closed at Range " + std::to_string (g).substr (0, 4) + ", dB", db (level (o.l, 1000, 1.5, 1.7) / 0.001), -g, 0.2); }
    r.set ("range", 40.5);
    double last = 1e9; bool faster = true;
    std::printf ("      closing to half, ms:");
    for (double g : { 0.0, 25.0, 50.0, 75.0, 100.0 }) { r.set ("gate", g); const auto o = r.run (steps (1000, { { 0.3, 0.2 }, { 1e-5, 1.5 } }), 1); const double t = 1e3 * fallTo (o, 0.2, -20.25); std::printf (" %.1f", t); faster = faster && t < last; last = t; }
    std::printf ("\n");
    yes ("Gate closes faster the higher it stands", faster);
    r.set ("threshold", -90);
    const auto clean = r.run (sine (1000, dbToGain (-12), 0.6)); double e = 0; const Samples in = sine (1000, dbToGain (-12), 0.6); for (size_t i = 2400; i < in.size(); ++i) e = std::max (e, (double) std::abs (in[i] - clean.l[i]));
    within ("Colour off, open: difference from the input", e, 0, 1e-6);
    r.set ("colour", 1); const auto o = r.run (sine (1000, dbToGain (-12), 0.6));
    close ("Colour: second harmonic at -12 dBFS, dB", db (level (o.l, 2000, 0.3, 0.6) / level (o.l, 1000, 0.3, 0.6)), -40, 3);
    double dc = 0; for (size_t i = at (0.5); i < o.l.size(); ++i) dc += o.l[i]; within ("and no offset", std::abs (dc / (double) (o.l.size() - at (0.5))), 0, 2e-4);
}

void lowBow()
{
    section ("Low Bow");
    Rig r ("dynamics.slow-bow-bass");
    r.set ("level", 0);
    for (double p : { 0.0, 50.0, 100.0 })
    {
        const double seconds = 0.03 * std::pow (100.0, p / 100);
        r.set ("rise", p);
        const auto o = r.run (steps (82.4, { { 1e-5, 0.3 }, { 0.3, 1.2 * seconds + 0.1 } }), 1);
        // The swell starts after a mute of 3 ms.
        const double start = fallTo (o, 0.3, -90);
        share ("from the mute to -1 dB at Rise Time " + std::to_string ((int) p) + ", ms", 1e3 * riseTo (o, 0.3 + start, -1.0), 1e3 * 0.944 * seconds, 0.10);
    }
    r.set ("rise", 0);
    const auto onsets = [] (const Rig::Out& o) { int n = 0; bool low = false; for (float g : o.shown) { if (g < -60 && ! low) { low = true; ++n; } if (g > -1) low = false; } return n; };
    const auto low = r.run (sine (41.2, 0.4, 5.5), 1);
    close ("41 Hz tone for 5.5 s: triggers", onsets (low), 1, 0);
    r.fx->reset();
    close ("31 Hz tone: triggers", onsets (r.run (sine (30.9, 0.4, 5.5), 1)), 1, 0);
    // Short pulses, one per period of a low B: silence in between must not look like an ending.
    Samples pulses = silence (3.0); for (size_t i = 0; i < pulses.size(); ++i) if (i % 1553 < 48) pulses[i] = 0.4f;
    r.fx->reset();
    close ("pulses at 30.9 Hz: triggers", onsets (r.run (pulses, 1)), 1, 0);
    Samples notes; for (int i = 0; i < 6; ++i) { auto n = decaying (55.0 * (1 + 0.2 * i), -6, 60, 0.4); notes.insert (notes.end(), n.begin(), n.end()); }
    r.fx->reset();
    close ("six plucked notes without a gap: triggers", onsets (r.run (notes, 1)), 6, 0);
    // A louder note on top of a ringing one is a new note, a small change of level is not.
    r.fx->reset();
    close ("8 dB more inside a held tone: triggers", onsets (r.run (steps (110, { { dbToGain (-20), 0.6 }, { dbToGain (-12), 0.6 } }), 1)), 2, 0);
    r.fx->reset();
    close ("3 dB more: triggers", onsets (r.run (steps (110, { { dbToGain (-20), 0.6 }, { dbToGain (-17), 0.6 } }), 1)), 1, 0);
    r.set ("sens", 0);
    const auto soft = r.run (steps (110, { { 1e-5, 0.2 }, { dbToGain (-20), 0.5 } }), 1);
    close ("Sens 0: a soft pick starts no swell", onsets (soft), 0, 0);
    close ("and passes, dB", db (level (soft.l, 110, 0.4, 0.7) / dbToGain (-20)), 0, 0.05);
    r.set ("sens", 100); close ("Sens 100: the same pick does", onsets (r.run (steps (110, { { 1e-5, 0.2 }, { dbToGain (-20), 0.5 } }), 1)), 1, 0);
}

void tideIn()
{
    section ("Tide In");
    Rig r ("dynamics.auto-swell");
    r.set ("level", 0);
    for (double ms : { 50.0, 500.0, 3000.0 })
    {
        r.set ("attack", ms);
        const auto o = r.run (steps (440, { { 1e-5, 0.1 }, { 0.3, 0.0011 * ms + 0.1 } }), 1);
        // A quarter sine reaches 10 % after 0.0638 and 90 % after 0.7129 of its length. The specification says 0.61.
        const double t = 1e3 * (riseTo (o, 0.1, db (0.9)) - riseTo (o, 0.1, -20.0));
        share ("10 to 90 % of the fade at Attack " + std::to_string ((int) ms) + ", ms", t, (0.7129 - 0.0638) * ms, 0.02);
        share ("the same against 0.61 x Attack", t, 0.61 * ms, 0.08);
    }
    r.set ("attack", 20);
    for (double ms : { 100.0, 1000.0 })
    {
        r.set ("decay", ms);
        const auto o = r.run (steps (440, { { 0.3, 0.4 }, { 1e-5, 0.0012 * ms + 0.1 } }), 1);
        const double from = fallTo (o, 0.4, -0.0005);
        close ("fade-out to -40 dB at Decay " + std::to_string ((int) ms) + ", ms", 1e3 * (fallTo (o, 0.4, -40) - from), ms, 0.1 * ms);
    }
    within ("below the threshold: output, dB", db (level (r.run (sine (440, dbToGain (-46), 0.5)).l, 440, 0.2, 0.5) / dbToGain (-46)), -300, -80);
    r.set ("attack", 300);
    const auto o = r.run (steps (440, { { 0.03, 0.8 }, { 0.09, 0.8 } }), 1);
    within ("a jump of 9.5 dB inside a held note starts the fade again: lowest gain after it, dB", *std::min_element (o.shown.begin() + (std::ptrdiff_t) at (0.8), o.shown.begin() + (std::ptrdiff_t) at (0.9)), -200, -20);
    const auto s = r.run (steps (440, { { 0.03, 0.8 }, { 0.05, 0.8 } }), 1);
    within ("a rise of 4 dB does not, dB", *std::min_element (s.shown.begin() + (std::ptrdiff_t) at (0.8), s.shown.end()), -0.1, 0.0);
}
} // namespace

int main()
{
    softGate();
    hardGate();
    expanders();
    decayKeeper();
    rackShutter();
    lowBow();
    tideIn();
    return finish();
}
