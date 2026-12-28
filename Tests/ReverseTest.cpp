// The reverse reverbs beside each other, with a guitar, a bass and a synthesizer: what is left of them in mono, whether the
// end of a swell clicks, how much of the played sound comes through when they are fully wet, and how the lows pile up. Then
// what Flip Anchor promises: when its first sound comes, its two speeds, and lows that are there once.
//   ReverseTest            checks, prints failures only        ReverseTest --all      every number
//   ReverseTest --table    what was measured, as csv           ReverseTest --energy   level over time, as csv
//   ReverseTest --compare  Before, Rise and Flip over one time line, as csv
//   ReverseTest --lows     one setting for three instruments: what becomes of the lows, as csv
#define main kitEffectsMain
#include "KitEffectsTest.cpp"
#undef main
#include "../Source/dsp/effects/reverb/SwellBefore.h"
#include "../Source/plugin/ReverseStarts.cpp"

#include <fstream>
#include <regex>

namespace
{
using Sets = std::vector<std::pair<const char*, double>>;
// Every reverse there is, fully wet, 600 ms long or as near to it as it goes. `rises`: one stroke gives one swell with an end.
struct Way { const char* name; const char* id; Sets set; bool rises; double end; };      // end: when the swell stops, seconds after the stroke
const std::vector<Way>& ways()
{
    static const std::vector<Way> w {
        { "Back Bloom", "reverb.back-bloom", { { "time", 600 }, { "mix", 100 } }, true, 0.6 },
        { "Vanish", "reverb.vanish", { { "length", 600 }, { "follow", 0 } }, true, 0.6 },
        { "Flip Anchor, Flip", "reverb.flip-anchor", { { "time", 300 }, { "mix", 100 } }, true, 0.6 },
        { "Flip Anchor, Rise", "reverb.flip-anchor", { { "shape", 1 }, { "time", 600 }, { "mix", 100 } }, true, 0.6 },
        { "Two Skies, reverse side", "reverb.two-skies", { { "reverse", 300 }, { "mix", 100 }, { "balance", 0 } }, false, 0.0 },
        { "Two Skies, both", "reverb.two-skies", { { "reverse", 300 }, { "mix", 100 } }, false, 0.0 },
        { "Long Return", "reverb.long-return", { { "time", 600 }, { "mix", 100 }, { "feedback", 0 }, { "body", 0 } }, false, 0.0 },
        { "Twin Reversal, Reverse > Reverse", "reverb.twin-reversal", { { "program", 0 }, { "time", 300 }, { "mix", 100 } }, false, 0.0 },
        { "Twin Reversal, Reverse > Rising", "reverb.twin-reversal", { { "program", 1 }, { "time", 300 }, { "mix", 100 } }, false, 0.0 },
        { "Twin Reversal, Reverse > Sinking", "reverb.twin-reversal", { { "program", 2 }, { "time", 300 }, { "mix", 100 } }, false, 0.0 },
        { "Twin Reversal, Reversed Cloud", "reverb.twin-reversal", { { "program", 3 }, { "time", 300 }, { "mix", 100 } }, false, 0.0 },
        { "Rack Eight, Reverse", "reverb.rack-eight", { { "mode", 4 }, { "blend", 100 }, { "balance", 0 }, { "decay", 2 } }, false, 0.0 },
        { "Velvet Blur, Reverse, no fuzz", "reverb.velvet-blur", { { "mode", 1 }, { "fuzzon", 0 }, { "blend", 100 } }, false, 0.0 },
        { "Backward Room, First", "delay.backroom", { { "order", 0 }, { "dry", 0 }, { "stretch", 300 }, { "modulation", 0 }, { "volume", 0 }, { "room", 100 } }, false, 0.0 },
        { "Shaped Tail, Inverse Log", "reverb.shaped-tail", { { "decay", 0.6 }, { "shape", 2 }, { "mix", 100 } }, false, 0.0 },
        { "Gated Burst, slow rise", "reverb.gated-burst", { { "decay", 0.6 }, { "rise", 90 }, { "mix", 100 } }, false, 0.0 },
    };
    return w;
}
Unit unitOf (const Way& w) { Unit u (w.id); for (const auto& [what, value] : w.set) u.set (what, value); u.settle(); return u; }

// A pad and a line of a synthesizer: saws a few cents apart through a low-pass, a fifth and an octave over a low root.
Signal synthLine (double fs)
{
    Signal s ((size_t) at (6.0, fs), 0.0f); mr::dsp::Svf f; f.set (fs, 1800.0, 0.9); const double roots[] { 55.0, 43.65, 65.41, 49.0 };
    for (size_t i = 0; i < s.size(); ++i)
    {
        const double t = (double) i / fs; const int k = std::min (3, (int) (t / 1.5)); const double in = t - 1.5 * k, edge = std::min (1.0, in / 0.08) * std::min (1.0, (1.5 - in) / 0.12); double v = 0.0; int n = 0;
        for (const double step : { 1.0, 1.4983, 2.0, 3.0 }) for (const double off : { -0.0035, 0.0035 }) { const double p = roots[k] * step * (1.0 + off) * t + 0.137 * n++; v += 2.0 * (p - std::floor (p)) - 1.0; }
        s[i] = (float) (edge * f.process (0.08 * v).low);
    }
    level (s, -18.0); return s;
}
struct Player { const char* name; Signal x; };
const std::vector<Player>& players() { static const std::vector<Player> p { { "guitar", guitarLine (48000.0) }, { "bass", bassLine (48000.0) }, { "synth", synthLine (48000.0) } }; return p; }

double power (const Signal& x, double from = 0.0, double to = 1.0e6) { const double r = rms (x, from, std::min (to, (double) x.size() / 48000.0)); return r * r + 1.0e-24; }
// Mono against the mean of both sides: 0 dB when they are the same, -3 dB when they have nothing to do with each other, far below when they cancel.
double inMono (const Stereo& y) { return 10.0 * std::log10 (power (middle (y)) / (0.5 * (power (y.l) + power (y.r)))); }
struct Mono { double all, worst, where; };
Mono mono (const Stereo& y)
{
    Mono m { inMono (y), 100.0, 0.0 }; const double whole = power (y.l) + power (y.r);
    for (double hz : { 31.0, 62.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0 }) { const Stereo b { band (y.l, hz * 0.7071, hz * 1.4142), band (y.r, hz * 0.7071, hz * 1.4142) }; if (power (b.l) + power (b.r) < 1.0e-4 * whole) continue; if (const double d = inMono (b); d < m.worst) { m.worst = d; m.where = hz; } }
    return m;
}
// Two low sine tones, softly begun and ended: whatever is heard above 5 kHz is a click.
double click (Unit& u, double seconds = 3.0)
{
    const Signal x = burst (seconds); const Stereo y = u.run (x); double worst = 0.0;
    for (const Signal* s : { &y.l, &y.r }) { mr::dsp::Biquad a, b; a.highpass (48000.0, 5000.0, 0.5412); b.highpass (48000.0, 5000.0, 1.3066); for (float v : *s) worst = std::max (worst, std::abs (b.process (a.process (v)))); }
    return db (worst / std::max (peak (y.l), peak (y.r)));
}
// How much of the played sound is inside the fully wet one: short noise, compared in place, up to 3 ms late. In dB of the played.
double leak (Unit& u)
{
    u.settle(); Signal x ((size_t) at (1.2), 0.0f); mr::dsp::Noise n (3); for (int i = 0; i < at (0.02); ++i) x[(size_t) (at (0.1) + i)] = (float) (0.4 * n.next());
    const Stereo y = u.run (x); double worst = 0.0;
    for (const Signal* s : { &y.l, &y.r }) for (int late = 0; late <= at (0.003); ++late) { double c = 0.0, p = 0.0; for (int i = at (0.1); i < at (0.12); ++i) { c += (double) (*s)[(size_t) (i + late)] * x[(size_t) i]; p += (double) x[(size_t) i] * x[(size_t) i]; } worst = std::max (worst, std::abs (c / p)); }
    return db (worst);
}
// Lows of the wet sound against those of the played one, over what both are as a whole: how much a reverb piles up below 120 Hz.
double pile (const Stereo& y, const Signal& x) { const double wet = (power (band (y.l, 20.0, 120.0)) + power (band (y.r, 20.0, 120.0))) / (power (y.l) + power (y.r)), dry = power (band (x, 20.0, 120.0)) / power (x); return 10.0 * std::log10 (wet / dry); }
// Unrest between the notes: the lows of one note under the next ones. Level of the band 20 to 120 Hz, share of time within 6 dB of its top.
double fill (const Signal& y) { const Signal b = band (y, 20.0, 120.0); double top = 0.0; std::vector<double> e; for (double t = 0.5; t < 6.0; t += 0.05) { e.push_back (rms (b, t, t + 0.05)); top = std::max (top, e.back()); } int n = 0; for (double v : e) n += v > 0.5 * top; return 100.0 * n / (double) e.size(); }

void together (bool csv)
{
    if (csv) std::printf ("reverse,instrument,mono dB,worst octave in mono dB,at Hz,lows of the wet against the played dB,time the lows stand %%,click dB under the top,played sound inside the wet dB\n");
    for (const auto& w : ways())
    {
        Unit c = unitOf (w); const double clicks = click (c), leaks = leak (c);
        for (const auto& p : players())
        {
            Unit u = unitOf (w); const Stereo y = u.run (p.x); const Mono m = mono (y); const std::string name = std::string (w.name) + ", " + p.name;
            if (csv) { std::printf ("\"%s\",%s,%.1f,%.1f,%.0f,%.1f,%.0f,%.1f,%.1f\n", w.name, p.name, m.all, m.worst, m.where, pile (y, p.x), fill (y.l), clicks, leaks); continue; }
            between (name + ": mono against both sides, dB", m.all, -6.0, 0.1); between (name + ": the worst octave in mono, dB", m.worst, -9.0, 0.1);
        }
        if (csv) continue;
        between (std::string (w.name) + ": highest click, dB under the top", clicks, -300.0, std::string (w.name).ends_with ("Rising") ? -40.0 : -50.0);      // Rising climbs into the band by octaves
        between (std::string (w.name) + ": the played sound inside the fully wet one, dB", leaks, -300.0, -26.0);
    }
}
void energy()
{
    std::printf ("reverse"); for (int k = 0; k < 40; ++k) std::printf (",%d ms", 50 * k); std::printf ("\n");
    for (const auto& w : ways()) { Unit u = unitOf (w); const Stereo y = u.run (burst (2.2)); std::printf ("\"%s\"", w.name); for (int k = 0; k < 40; ++k) std::printf (",%.1f", std::max (-90.0, 10.0 * std::log10 (0.5 * (power (y.l, 0.05 + 0.05 * k, 0.1 + 0.05 * k) + power (y.r, 0.05 + 0.05 * k, 0.1 + 0.05 * k))))); std::printf ("\n"); }
}
// The end of a swell: it goes up to it, and is gone soon after it.
void ends()
{
    for (const auto& w : ways())
    {
        if (! w.rises) continue; Unit u = unitOf (w); u.set (std::string (w.id) == "reverb.vanish" ? "sens" : "tail", std::string (w.id) == "reverb.vanish" ? 60 : 0); u.settle(); const Stereo y = u.run (burst (2.5)); const double stop = 0.11 + w.end;      // the stroke itself is 60 ms long
        const auto e = [&] (double t) { return 10.0 * std::log10 (0.5 * (power (y.l, t, t + 0.05) + power (y.r, t, t + 0.05))); };
        double top = -200.0, where = 0.0; for (double t = 0.05; t < 2.3; t += 0.01) if (e (t) > top) { top = e (t); where = t + 0.025; }
        between (std::string (w.name) + ": the loudest place, s before the swell stops", stop - where, -0.03, 0.17);
        between (std::string (w.name) + ": 0.2 s after the end, dB under the top", e (stop + 0.2) - top, -300.0, -24.0);
        if (! std::string (w.name).ends_with ("Flip")) between (std::string (w.name) + ": the last tenth against the first, dB", top - e (stop - 0.9 * w.end), 6.0, 90.0);      // a short stroke read backwards is a short stroke
    }
}

// Time is turned while a tone sounds. What is added to the sharpest bend of the wave must stay as quiet as on every other dial.
void turned()
{
    Signal x ((size_t) at (4.0)); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / 48000.0; x[i] = (float) (0.15 * std::min (1.0, t / 0.01) * (std::sin (2.0 * kPi * 196.0 * t) + 0.5 * std::sin (4.0 * kPi * 196.0 * t + 0.7))); }
    const auto bend = [] (const Stereo& y) { double m = 0.0; for (const auto* c : { &y.l, &y.r }) for (size_t i = (size_t) at (2.0); i < c->size(); ++i) m = std::max (m, std::abs ((double) (*c)[i] - 2.0 * (*c)[i - 1] + (*c)[i - 2])); return m; };
    for (const auto& [id, name] : { std::pair ("reverb.back-bloom", "Back Bloom"), std::pair ("reverb.long-return", "Long Return"), std::pair ("reverb.flip-anchor", "Flip Anchor, Rise") })
    {
        const auto make = [&, id = id] { Unit u (id); u.set ("time", 400).set ("mix", 100); if (std::string (id) == "reverb.flip-anchor") u.set ("shape", 1); u.settle(); return u; };
        double still = 0.0; for (const double ms : { 400.0, 900.0 }) { auto u = make(); u.set ("time", ms).settle(); still = std::max (still, bend (u.run (x))); } auto u = make(); const double moving = bend (u.run (x, [&] (double t) { if (t > 2.1 && t < 3.4) u.set ("time", 400.0 + 500.0 * (t - 2.1) / 1.3); }));
        between (std::string (name) + ": Time turned while it sounds, a click over the steady tone, dBFS", 20.0 * std::log10 (std::max (moving - still, 1.0e-6)), -300.0, -42.0);
    }
}

double centreOf (const Signal& y, double from, double to) { double s = 0.0, m = 0.0; for (int i = at (from); i < at (to); ++i) { const double v = (double) y[(size_t) i] * y[(size_t) i]; s += v; m += v * i; } return m / std::max (s, 1.0e-20) / 48000.0; }
double firstOver (const Signal& y, double dbfs, double from) { const float g = (float) std::pow (10.0, dbfs / 20.0); for (size_t i = (size_t) at (from); i < y.size(); ++i) if (std::abs (y[i]) > g) return (double) i / 48000.0; return -1.0; }

void flip()
{
    const char* id = "reverb.flip-anchor"; const Sets bare { { "mix", 100 }, { "spread", 0 }, { "tail", 0 }, { "rise", 0 }, { "lowcut", 20 }, { "tone", 16000 } }; const auto make = [&] (Sets more = {}) { Unit u (id); for (const auto& [a, b] : bare) u.set (a, b); for (const auto& [a, b] : more) u.set (a, b); u.settle(); return u; };
    // The first sound comes one Time after the note, wherever the clock of the windows was.
    for (double ms : { 125.0, 250.0, 500.0, 1000.0 })
    {
        double low = 1.0e9, high = 0.0; for (double when : { 1.10, 1.237, 1.391, 1.468 }) { Unit u = make ({ { "time", ms } }); Signal x ((size_t) at (when + 3.0), 0.0f); pluck (x, 48000.0, 196.0, 0.4, when, 2.0); const double late = 1000.0 * (firstOver (u.run (x).l, -46.0, 0.0) - when); low = std::min (low, late); high = std::max (high, late); }
        between ("Flip " + std::to_string ((int) ms) + " ms: earliest first sound after a rest, ms after the note", low, ms - 2.0, ms + 0.02 * ms + 8.0); between ("Flip " + std::to_string ((int) ms) + " ms: latest first sound, ms after the note", high, ms - 2.0, ms + 0.02 * ms + 8.0);
        Unit u = make ({ { "time", ms } }); between ("Flip " + std::to_string ((int) ms) + " ms: the display says it", u.fx->readout (0), ms - 0.1, ms + 0.1);
    }
    // A click 150 ms into a window of 400 comes back 650 ms after the window began, at double speed after 525, at three quarters after 733; up to 55 ms sooner in the first window, which waits for no all-pass.
    for (const auto& [speed, back] : std::vector<std::pair<double, double>> { { 1.0, 0.650 }, { 2.0, 0.525 }, { 0.75, 0.733 } })
    {
        Unit u = make ({ { "time", 400 }, { "speed", speed } }); Signal x ((size_t) at (2.0), 0.0f); for (int i = 0; i < 64; ++i) { x[(size_t) (at (0.2) + i)] = 0.05f * (float) std::sin (kPi * i / 64.0); x[(size_t) (at (0.35) + i)] = 0.8f * (float) (std::sin (kPi * i / 64.0) * std::sin (2.0 * kPi * 2000.0 * i / 48000.0)); }
        const Signal y = u.run (x).l; double top = 0.0; int where = 0; for (int i = at (0.55); i < at (1.05); ++i) if (std::abs (y[(size_t) i]) > top) { top = std::abs (y[(size_t) i]); where = i; } between ("Flip, speed " + std::to_string (speed).substr (0, 4) + ": where a click comes back, s after the window began", where / 48000.0 - 0.2, back - 0.056, back + 0.012);
    }
    { Unit u = make ({ { "time", 400 }, { "speed", 0.5 } }); Signal x ((size_t) at (2.6), 0.0f); for (int i = 0; i < 64; ++i) x[(size_t) (at (0.2) + i)] = 0.6f * (float) (std::sin (kPi * i / 64.0) * std::sin (2.0 * kPi * 2000.0 * i / 48000.0)); const Signal y = u.run (x).l; between ("Flip, half speed: what lies in the first half of a window is left out, dBFS", db (peak (y, 0.3, 1.0)), -300.0, -60.0); }
    // The pitch follows the speed and not the window.
    for (const auto& [speed, hz] : std::vector<std::pair<double, double>> { { 0.5, 220.0 }, { 1.0, 440.0 }, { 2.0, 880.0 } })
        for (double ms : { 200.0, 700.0 }) { Unit u = make ({ { "time", ms }, { "speed", speed } }); Signal x ((size_t) at (3.0)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.2 * std::sin (2.0 * kPi * 440.0 * (double) i / 48000.0)); const Signal y = u.run (x).l; between ("Flip, speed " + std::to_string (speed).substr (0, 3) + ", " + std::to_string ((int) ms) + " ms: level at the pitch it should have, dB", db (partial (y, hz, 1.8, 1.8 + 0.0008 * ms) / 0.2 / 1.2), -2.0, 1.5); }
    // A steady tone through windows that overlap: no gap and no bump where they meet.
    { Unit u = make ({ { "time", 230 } }); Signal x ((size_t) at (3.0)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.2 * std::sin (2.0 * kPi * 196.0 * (double) i / 48000.0)); const Signal y = u.run (x).l; double lo = 1.0e9, hi = 0.0; for (double t = 1.0; t < 2.9; t += 0.0102) { const double r = rms (y, t, t + 0.0102); lo = std::min (lo, r); hi = std::max (hi, r); } between ("Flip: unrest of a steady tone over eight windows, dB", db (hi / lo), 0.0, 1.0); }
    // Sync: a quarter at 120 and at 90, also when the tempo changes while it runs. One that is too long is halved.
    {
        const auto late = [&] (double bpm, int note) { Unit u (id); for (const auto& [a, b] : bare) u.set (a, b); u.set ("sync", note).settle(); const double when = 1.3; Signal x ((size_t) at (4.0), 0.0f); pluck (x, 48000.0, 196.0, 0.4, when, 2.0); Stereo y { x, x }; for (int i = 0; i < (int) x.size(); i += 64) { mr::Block b; b.left = y.l.data() + i; b.right = y.r.data() + i; b.numSamples = std::min (64, (int) x.size() - i); b.transport.bpm = i < at (0.5) ? 77.0 : bpm; u.fx->process (b); } return 1000.0 * (firstOver (y.l, -46.0, 0.0) - when); };
        between ("Flip, 1/4 at 120: first sound, ms", late (120.0, 10), 498.0, 520.0); between ("Flip, 1/4 at 90: first sound, ms", late (90.0, 10), 664.0, 690.0); between ("Flip, two bars at 60 are halved to fit, ms", late (60.0, 18), 1990.0, 2050.0);
    }
    // Its own rise lifts the end of a window over its beginning by as much as it says.
    { double ratio[2]; for (int k = 0; k < 2; ++k) { Unit u = make ({ { "time", 500 }, { "rise", k * 100 } }); Signal x ((size_t) at (3.0)); mr::dsp::Noise n (8); for (float& v : x) v = (float) (0.1 * n.next()); const Signal y = u.run (x).l; double a = 0.0, b = 0.0; for (int w = 2; w < 5; ++w) { a += power (y, 0.5 * w + 0.07, 0.5 * w + 0.13); b += power (y, 0.5 * w + 0.42, 0.5 * w + 0.48); } ratio[k] = 10.0 * std::log10 (b / a); } between ("Flip: what Rise at its end adds from the first to the last tenth, dB", ratio[1] - ratio[0], 13.0, 21.0); }
}

void anchor()
{
    const char* id = "reverb.flip-anchor"; const auto make = [&] (double mix, Sets more = {}) { Unit u (id); u.set ("anchor", 1).set ("mix", mix); for (const auto& [a, b] : more) u.set (a, b); u.settle(); return u; };
    // Lows once: E1 and the open B through every place of Mix, both shapes, against the string itself; the same in mono.
    for (int shape = 0; shape < 2; ++shape) for (double hz : { 30.87, 41.2, 55.0 }) for (double mix : { 0.0, 50.0, 100.0 })
    {
        Signal x ((size_t) at (4.0)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.2 * std::sin (2.0 * kPi * hz * (double) i / 48000.0)); Unit u = make (mix, { { "shape", shape }, { "time", 420 } }); const Stereo y = u.run (x);
        const std::string name = std::string (shape == 0 ? "Low Anchor, Flip, " : "Low Anchor, Rise, ") + std::to_string ((int) hz) + " Hz, Mix " + std::to_string ((int) mix); double lo = 1.0e9, hi = 0.0; for (double t = 1.0; t < 3.7; t += 0.2) { const double p = partial (middle (y), hz, t, t + 0.25) / 0.2; lo = std::min (lo, p); hi = std::max (hi, p); }
        between (name + ": the lows in mono, lowest, dB", db (lo), -1.0, 0.4); between (name + ": highest, dB", db (hi), -1.0, 0.4); between (name + ": left against right, dB", db (partial (y.l, hz, 1.0, 3.0) / partial (y.r, hz, 1.0, 3.0)), -0.3, 0.3);
    }
    // And without it the same lows go through the reverb and pile up.
    { Signal x ((size_t) at (4.0)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.2 * std::sin (2.0 * kPi * 61.74 * (double) i / 48000.0)); const auto unrest = [&] (Unit u) { const Signal y = middle (u.run (x)); double lo = 1.0e9, hi = 0.0; for (double t = 1.0; t < 3.7; t += 0.05) { const double p = rms (y, t, t + 0.05); lo = std::min (lo, p); hi = std::max (hi, p); } return db (hi / lo); }; Unit off = make (50.0, { { "time", 420 } }); off.set ("anchor", 0).settle(); between ("Low Anchor off, B1 held: how much its level moves, dB", unrest (std::move (off)), 1.2, 60.0); between ("Low Anchor on, B1 held: how much its level moves, dB", unrest (make (50.0, { { "time", 420 } })), 0.0, 1.0); }
    // What goes out before the first swell is only the dry way and the lows beside it: their sum over the whole range.
    for (double mix : { 0.0, 25.0, 50.0, 60.0, 75.0, 90.0 })
    {
        Unit u = make (mix, { { "time", 2000 }, { "tail", 0 } }); Signal x ((size_t) at (0.7), 0.0f); x[0] = 0.5f; const Signal y = middle (u.run (x)); const double dry = std::min (1.0, 2.0 - 0.02 * mix); double lo = 1.0e9, hi = -1.0e9;
        for (double hz = 25.0; hz < 12000.0; hz *= 1.06) { Complex s = 0.0; for (int i = 0; i < at (0.6); ++i) s += (double) y[(size_t) i] * std::polar (1.0, -2.0 * kPi * hz * i / 48000.0); const double g = db (std::abs (s) / 0.5); lo = std::min (lo, g); hi = std::max (hi, g); }
        between ("Low Anchor, Mix " + std::to_string ((int) mix) + ": lowest place of the dry way and the lows together, dB under the dry way", lo - db (dry), mix <= 50.0 ? -0.05 : -3.2, 0.2); between ("Low Anchor, Mix " + std::to_string ((int) mix) + ": highest place, dB", hi, -20.0, 0.1);
    }
    // Stereo in: the lows come to the middle, the top keeps its sides.
    { Signal l ((size_t) at (1.0)), r (l.size()); for (size_t i = 0; i < l.size(); ++i) { l[i] = (float) (0.2 * std::sin (2.0 * kPi * 50.0 * (double) i / 48000.0)); r[i] = (float) (0.2 * std::sin (2.0 * kPi * 3000.0 * (double) i / 48000.0)); } Unit u = make (0.0); Stereo y { l, r }; for (int i = 0; i < (int) l.size(); i += 64) { mr::Block b; b.left = y.l.data() + i; b.right = y.r.data() + i; b.numSamples = std::min (64, (int) l.size() - i); u.fx->process (b); }
      between ("Low Anchor: 50 Hz from the left only, left against right, dB", db (partial (y.l, 50.0, 0.4, 0.9) / partial (y.r, 50.0, 0.4, 0.9)), 0.0, 3.2); between ("Low Anchor: 3 kHz from the right only stays there, dB", db (partial (y.l, 3000.0, 0.4, 0.9) / partial (y.r, 3000.0, 0.4, 0.9)), -300.0, -45.0); }
    // The lows do not enter the top's way: a sine under the crossover, fully wet, everything but the middle.
    { Signal x ((size_t) at (3.0)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.2 * std::sin (2.0 * kPi * 61.7 * (double) i / 48000.0)); Unit u = make (100.0, { { "shape", 1 }, { "time", 400 } }); const Stereo y = u.run (x); Signal side (x.size()); for (size_t i = 0; i < x.size(); ++i) side[i] = 0.5f * (y.l[i] - y.r[i]); between ("Low Anchor: B1 in the reverse sound, dB under the string", db (partial (side, 61.7, 1.0, 2.9) / 0.2), -300.0, -30.0); }
    // Width of the top, and what is left of it in mono.
    { double width[3]; int k = 0; for (double w : { 0.0, 50.0, 100.0 }) { Unit u = make (100.0, { { "width", w } }); const Stereo y = u.run (players()[1].x); double m = 0.0, s = 0.0; for (size_t i = 0; i < y.l.size(); ++i) { m += (y.l[i] + y.r[i]) * (y.l[i] + y.r[i]); s += (y.l[i] - y.r[i]) * (y.l[i] - y.r[i]); } width[k++] = 10.0 * std::log10 (s / m + 1.0e-12); } between ("Top Width 0: both sides the same, dB of the difference", width[0], -300.0, -100.0); between ("Top Width: half against full, dB", width[1] - width[2], -6.6, -5.0); }
    // Hold: the top stays while new notes go by, and leaves when it is let go.
    { Unit u = make (100.0, { { "tail", 30 } }); Signal x ((size_t) at (12.0), 0.0f); pluck (x, 48000.0, 196.0, 0.4, 0.05, 1.0); const Signal y = u.run (x, [&] (double t) { u.set ("hold", t > 1.0 && t < 7.0 ? 1 : 0); }).l; between ("Hold: 6 s against 3 s, dB", db (rms (y, 5.5, 6.5) / rms (y, 2.5, 3.5)), -1.6, 1.0); between ("Hold: it is heard, dBFS", db (rms (y, 5.5, 6.5)), -50.0, -10.0); between ("Hold: 4.5 s after it was let go, dB", db (rms (y, 11.5, 12.0) / rms (y, 5.5, 6.5)), -300.0, -50.0); }
}
// The swell in front of a clip: a note after some silence, and what is rendered for it.
Signal noteAfter (double silence, double hz, double seconds, double amp = 0.35) { Signal s ((size_t) at (silence + seconds), 0.0f); pluck (s, 48000.0, hz, amp, silence, seconds - 0.05, 1.5); return s; }
void before()
{
    using namespace mr::reverb; std::string why; Before b;
    for (const auto& [name, hz, low] : std::vector<std::tuple<const char*, double, double>> { { "guitar", 196.0, 120.0 }, { "bass", 41.2, 120.0 }, { "bass, lows left in", 41.2, 20.0 } })
        for (double seconds : { 0.5, 1.5, 4.0 })
        {
            const Signal x = noteAfter (0.35, hz, 2.0); const Signal kept = x; BeforeSettings s; s.seconds = seconds; s.lowCut = low; const bool ok = renderBefore (x.data(), nullptr, (int64_t) x.size(), 48000.0, s, b, why); const std::string n = std::string ("Before, ") + name + ", " + std::to_string (seconds).substr (0, 3) + " s: "; yes (n + "is made", ok); if (! ok) continue;
            between (n + "the hit is found, ms off", 1000.0 * (b.hit / 48000.0 - 0.35), -3.0, 3.0); between (n + "it ends on the hit, samples", (double) b.left.size(), (double) b.lead, (double) b.lead); between (n + "its length in front of the hit, s", b.lead / 48000.0, seconds - 0.001, seconds + 0.001);
            const auto e = [&] (int k) { return 10.0 * std::log10 (0.5 * (power (b.left, 0.1 * k * seconds, 0.1 * (k + 1) * seconds) + power (b.right, 0.1 * k * seconds, 0.1 * (k + 1) * seconds))); }; int up = 0; for (int k = 1; k < 10; ++k) up += e (k) > e (k - 1) - 1.0; between (n + "tenths that rise, of 9", up, 8, 9); between (n + "last tenth over the first, dB", e (9) - e (0), 18.0, 90.0);
            between (n + "its last tenth of a second against the note, dB", 10.0 * std::log10 (0.5 * (power (b.left, seconds - 0.1, seconds) + power (b.right, seconds - 0.1, seconds)) / power (x, 0.35, 0.65)), -5.5, -2.5); between (n + "its last sample, dBFS", db (std::max (std::abs (b.left.back()), std::abs (b.right.back()))), -300.0, -70.0); between (n + "its first sample, dBFS", db (std::abs (b.left[0])), -300.0, -90.0);
            const Mono m = mono ({ b.left, b.right }); between (n + "mono against both sides, dB", m.all, -4.5, 0.1); between (n + "the worst octave in mono, dB", m.worst, -9.0, 0.1); yes (n + "the clip is as it was", x == kept);
            // Put together: no step where the swell stops and the note begins.
            Signal both ((size_t) (b.lead + (int64_t) x.size() - b.hit), 0.0f); for (size_t i = 0; i < b.left.size(); ++i) both[i] += b.left[i]; for (size_t i = (size_t) b.hit; i < x.size(); ++i) both[(size_t) b.lead + i - (size_t) b.hit] += x[i]; const double with = [&] { mr::dsp::Biquad h; h.highpass (48000.0, 9000.0, 0.7); double t = 0.0; for (size_t i = 0; i < both.size(); ++i) { const double v = std::abs (h.process (both[i])); if (i > (size_t) b.lead - 960 && i < (size_t) b.lead) t = std::max (t, v); } return t; }(); between (n + "treble in the last 20 ms before the hit, dBFS above 9 kHz", db (with), -300.0, -45.0);
        }
    // Its pitch is that of the clip, and what is fed later is not in front of it.
    { Signal x = noteAfter (0.0, 220.0, 0.55); x.resize ((size_t) at (2.0), 0.0f); pluck (x, 48000.0, 330.0, 0.35, 1.0, 0.9); BeforeSettings s; renderBefore (x.data(), nullptr, (int64_t) x.size(), 48000.0, s, b, why); between ("Before: the first note is in it, the second is not, dB", db (partial (b.left, 330.0, 0.9, 1.45) / partial (b.left, 220.0, 0.9, 1.45)), -300.0, -36.0); s.feed = 2.0; renderBefore (x.data(), nullptr, (int64_t) x.size(), 48000.0, s, b, why); between ("Before: with two seconds fed both are, dB", db (partial (b.left, 330.0, 0.9, 1.45) / partial (b.left, 220.0, 0.9, 1.45)), -30.0, 6.0); }
    // Under the clip it goes on softly, without a step.
    { const Signal x = noteAfter (0.2, 196.0, 2.0); BeforeSettings s; s.under = 40.0; s.feed = 1.0; renderBefore (x.data(), nullptr, (int64_t) x.size(), 48000.0, s, b, why); between ("Before, under the clip: it is as much longer as was fed, s", (double) (b.left.size() - (size_t) b.lead) / 48000.0, 0.99, 1.01); between ("Before, under the clip: right after the hit against right before it, dB", db (rms (b.left, 1.52, 1.6) / rms (b.left, 1.4, 1.48)), -14.0, -3.0); }
    // Rates, what is wrong, and stopping.
    for (double fs : { 44100.0, 96000.0 }) { Signal x ((size_t) at (2.0, fs), 0.0f); pluck (x, fs, 196.0, 0.35, 0.35, 1.5); BeforeSettings s; renderBefore (x.data(), nullptr, (int64_t) x.size(), fs, s, b, why); between ("Before at " + std::to_string ((int) fs) + " Hz: the hit, ms off", 1000.0 * (b.hit / fs - 0.35), -3.0, 3.0); between ("Before at " + std::to_string ((int) fs) + " Hz: its length, s", b.lead / fs, 1.499, 1.501); }
    { const Signal none (48000, 0.0f); BeforeSettings s; yes ("Before: silence gives a reason and nothing else", ! renderBefore (none.data(), nullptr, 48000, 48000.0, s, b, why) && b.left.empty() && ! why.empty()); why.clear(); yes ("Before: no clip does as well", ! renderBefore (nullptr, nullptr, 0, 48000.0, s, b, why) && ! why.empty()); Signal broken = noteAfter (0.1, 196.0, 1.0); broken[6000] = NAN; s.seconds = NAN; yes ("Before: a broken sample does no harm", renderBefore (broken.data(), nullptr, (int64_t) broken.size(), 48000.0, s, b, why) && sound ({ b.left, b.right }, 20.0)); s = {}; yes ("Before: it can be stopped", ! renderBefore (broken.data(), nullptr, (int64_t) broken.size(), 48000.0, s, b, why, [] (float) { return false; }) && b.left.empty()); }
    // The live sound beside it: it can only grow after the note, by its own length later.
    { const Signal x = noteAfter (1.0, 196.0, 3.0); BeforeSettings s; s.seconds = 0.8; renderBefore (x.data(), nullptr, (int64_t) x.size(), 48000.0, s, b, why); const auto top = [] (const Signal& y) { double t = 0.0, w = 0.0; for (double k = 0.0; k < y.size() / 48000.0 - 0.05; k += 0.01) if (const double r = rms (y, k, k + 0.05); r > t) { t = r; w = k + 0.05; } return w; }; Unit u ("reverb.flip-anchor"); u.set ("shape", 1).set ("time", 800).set ("mix", 100).settle(); between ("Before: its loudest place, s from the note", top (b.left) - 0.8, -0.06, 0.0); between ("Rise, live, the same length: its loudest place, s from the note", top (u.run (noteAfter (1.0, 196.0, 3.0, 0.35)).l) - 1.0, 0.6, 2.0); }
}
// One setting for three instruments, half dry and half wet, 600 ms: what it does to the lows (20 to 160 Hz) that the player
// hears, in mono. moved: how far their level is from that of the played ones, over all steps of 50 ms in which one of both sounds.
struct Lows { double moved, more; };
Lows lowsOf (Unit u, const Signal& x)
{
    const Signal wet = band (middle (u.run (x)), 20.0, 160.0), dry = band (x, 20.0, 160.0); const double top = 20.0 * std::log10 (std::sqrt (power (dry))); double sum = 0.0; int n = 0;
    for (double t = 0.6; t < 5.9; t += 0.05) { const double a = db (rms (wet, t, t + 0.05)), b = db (rms (dry, t, t + 0.05)); if (std::max (a, b) < top - 18.0) continue; const double d = std::max (a, top - 24.0) - std::max (b, top - 24.0); sum += d * d; ++n; } return { std::sqrt (sum / std::max (1, n)), 10.0 * std::log10 (power (wet) / power (dry)) };
}
void lows()
{
    std::printf ("reverse,setting,guitar lows moved dB,guitar lows more dB,bass lows moved dB,bass lows more dB,synth lows moved dB,synth lows more dB\n");
    const auto line = [] (const char* name, const std::string& setting, const char* id, const Sets& set) { std::printf ("%s,%s", name, setting.c_str()); for (const auto& p : players()) { Unit u (id); for (const auto& [a, b] : set) u.set (a, b); u.settle(); const Lows l = lowsOf (std::move (u), p.x); std::printf (",%.1f,%.1f", l.moved, l.more); } std::printf ("\n"); };
    for (int shape = 0; shape < 2; ++shape)
    {
        const char* name = shape == 0 ? "Flip" : "Rise"; const Sets base { { "shape", shape }, { "time", shape == 0 ? 300 : 600 }, { "mix", 50 }, { "tail", 10 } };
        for (double cut : { 20.0, 70.0, 120.0, 180.0, 250.0, 350.0 }) { Sets s = base; s.push_back ({ "lowcut", cut }); line (name, "Low Cut " + std::to_string ((int) cut), "reverb.flip-anchor", s); }
        for (double cross : { 90.0, 120.0, 180.0, 250.0, 350.0 }) { Sets s = base; s.push_back ({ "anchor", 1 }); s.push_back ({ "cross", cross }); line (name, "Low Anchor " + std::to_string ((int) cross), "reverb.flip-anchor", s); }
    }
    for (double cut : { 20.0, 60.0, 120.0, 250.0 }) line ("Back Bloom", "Low Cut " + std::to_string ((int) cut), "reverb.back-bloom", { { "time", 600 }, { "mix", 50 }, { "lowcut", cut } });
}
// The starts for a synthesizer, played with one: as loud as without. Those for guitar and bass are held to it by StartsTest.
double offOf (const Start& s) { Unit u (s.effectId); for (const auto& [a, b] : s.values) u.set (a, b); u.settle(); Stereo y = u.run (players()[2].x); const float g = (float) std::pow (10.0, s.levelDb / 20.0); for (auto* x : { &y.l, &y.r }) for (float& v : *x) v *= g; return loudness (y, 48000.0) - loudness ({ players()[2].x, players()[2].x }, 48000.0); }
void forKeys() { for (const auto& s : reverseStarts()) if (std::string (s.instrument) == "keys") between (std::string (s.effectId) + " \"" + s.name + "\": loudness against the synth alone, dB", offOf (s) - s.louderDb, -0.5, 0.5); }
void fit (const char* file)
{
    std::ifstream in (file, std::ios::binary); std::string line, all; int moved = 0; while (std::getline (in, line)) { for (const auto& s : reverseStarts()) if (std::string (s.instrument) == "keys" && line.find ("{ \"" + std::string (s.effectId) + "\", \"" + s.name + "\",") != std::string::npos) { char number[32]; std::snprintf (number, sizeof number, "}, %.1ff, $2", std::round (10.0 * (s.levelDb + s.louderDb - offOf (s))) / 10.0 + 0.0); line = std::regex_replace (line, std::regex (R"(\}, (-?[0-9.]+)f?, (true|false))"), number, std::regex_constants::format_first_only); ++moved; } all += line + "\n"; }
    in.close(); std::ofstream (file, std::ios::binary) << all; std::printf ("%d levels\n", moved);
}
// Before and Rise over one time line: the note comes at 1.5 s.
void compare()
{
    using namespace mr::reverb; const Signal x = noteAfter (1.5, 196.0, 2.5); BeforeSettings s; s.seconds = 1.0; Before b; std::string why; renderBefore (x.data(), nullptr, (int64_t) x.size(), 48000.0, s, b, why); Signal swell (x.size(), 0.0f); for (size_t i = 0; i < b.left.size(); ++i) swell[(size_t) (b.hit - b.lead) + i] = b.left[i];
    Unit rise ("reverb.flip-anchor"), flip ("reverb.flip-anchor"); rise.set ("shape", 1).set ("time", 1000).set ("mix", 100).settle(); flip.set ("time", 500).set ("mix", 100).settle(); const Signal a = rise.run (x).l, c = flip.run (x).l; std::printf ("s from the note,note dB,Before dB,Rise 1000 ms dB,Flip 500 ms dB\n");
    for (int k = 0; k < 75; ++k) { const double t = 0.05 * k; const auto e = [&] (const Signal& y) { return std::max (-90.0, db (rms (y, t, t + 0.05))); }; std::printf ("%.2f,%.1f,%.1f,%.1f,%.1f\n", t - 1.5, e (x), e (swell), e (a), e (c)); }
}
} // namespace

int main (int count, char** words)
{
    bool csv = false, course = false; if (count > 1 && std::strcmp (words[1], "--compare") == 0) { compare(); return 0; } if (count > 1 && std::strcmp (words[1], "--lows") == 0) { lows(); return 0; } if (count > 2 && std::strcmp (words[1], "--fit") == 0) { fit (words[2]); return 0; } for (int i = 1; i < count; ++i) { if (std::strcmp (words[i], "--all") == 0) talk = true; if (std::strcmp (words[i], "--table") == 0) csv = true; if (std::strcmp (words[i], "--energy") == 0) course = true; }
    if (csv) { together (true); return 0; } if (course) { energy(); return 0; }
    together (false); ends(); turned(); flip(); anchor(); before(); forKeys();
    std::printf ("ReverseTest: %d checks, %d failed\n", total, failed); return failed ? 1 : 0;
}
