// The blocks that split the signal: crossovers against the Linkwitz-Riley formula, static
// curves per band, independence of the bands, and the balance of each voice and type.
#include "DynamicsTestTools.h"

#include <algorithm>

using namespace dyntest;

namespace
{
// A fourth-order Linkwitz-Riley section is a squared Butterworth filter. Bilinear, as the
// blocks are: the corner is exact, the top is warped.
double lr (double hz, double corner, bool high)
{
    const double w = std::tan (kPi * hz / kFs) / std::tan (kPi * corner / kFs), w4 = w * w * w * w;
    return high ? w4 / (1 + w4) : 1 / (1 + w4);
}
double gainAt (Rig& r, double hz, double amplitude, double seconds = 0.6)
{
    r.fx->reset();
    return db (level (r.run (sine (hz, amplitude, seconds)).l, hz, 0.4 * seconds, seconds) / amplitude);
}

void threeBand()
{
    section ("Three Rooms");
    Rig r ("dynamics.three-band");
    r.set ("compLevel", 0);
    for (const char* b : { "low", "mid", "high" }) r.set (std::string (b) + "Comp", 0);
    double worst = 0; for (double f : { 20.0, 90.0, 250.0, 600.0, 1500.0, 5000.0, 12000.0, 20000.0 }) worst = std::max (worst, std::abs (gainAt (r, f, 0.1)));
    within ("sum of the bands from 20 Hz to 20 kHz, worst error, dB", worst, 0, 0.1);
    r.set ("lowMid", 200).set ("midHigh", 2500);
    const auto only = [&r] (const char* band) -> Rig& { for (const char* b : { "low", "mid", "high" }) r.set (std::string (b) + "Mute", std::string (b) != band); return r; };
    worst = 0;
    for (double f : { 100.0, 200.0, 400.0, 1250.0, 2500.0, 5000.0 })
    {
        worst = std::max (worst, std::abs (gainAt (only ("low"), f, 0.5) - db (lr (f, 200, false))));
        worst = std::max (worst, std::abs (gainAt (only ("mid"), f, 0.5) - db (lr (f, 200, true) * lr (f, 2500, false))));
        worst = std::max (worst, std::abs (gainAt (only ("high"), f, 0.5) - db (lr (f, 200, true) * lr (f, 2500, true))));
    }
    within ("each band against the formula, eighteen points, dB", worst, 0, 0.1);
    close ("low band at its crossover, dB", gainAt (only ("low"), 200, 0.5), -6.02, 0.1);
    close ("mid band at the same place, dB", gainAt (only ("mid"), 200, 0.5), -6.02, 0.1);
    close ("high band at the upper crossover, dB", gainAt (only ("high"), 2500, 0.5), -6.02, 0.1);
    close ("slope two octaves beyond the split, dB per octave", gainAt (only ("low"), 800, 0.5) - gainAt (r, 400, 0.5), -24, 1.5);
    only ("");
    r.set ("lowMute", 0).set ("midMute", 0).set ("highMute", 0);
    // Band centres far from the splits: the whole tone lies in one band.
    for (const char* b : { "low", "mid", "high" }) r.set (std::string (b) + "Comp", 1);
    const char* names[3] { "low", "mid", "high" }; const double centre[3] { 40, 700, 9137 };
    r.set ("lowMid", 250).set ("midHigh", 2000);
    for (int i = 0; i < 3; ++i)
    {
        // The neighbours are muted: their skirts, 36 dB down, would add to a tone that is held 15 dB lower.
        for (const char* b : names) r.set (std::string (b) + "Mute", b != std::string (names[i])).set (std::string (b) + "Threshold", -30);
        close (std::string ("static curve of the ") + names[i] + " band, -10 dBFS at 4:1 from -30: output, dBFS", gainAt (r, centre[i], dbToGain (-10), 1.0) - 10, -25, 0.3);
    }
    for (const char* b : names) r.set (std::string (b) + "Mute", 0);
    const auto alone = r.run (sine (8000, 0.01, 0.8)), with = r.run (sum (sine (8000, 0.01, 0.8), sine (60, 0.7, 0.8)));
    close ("a loud 60 Hz tone changes the 8 kHz tone by, dB", db (level (with.l, 8000, 0.4, 0.8) / level (alone.l, 8000, 0.4, 0.8)), 0, 0.2);
    // Splits asked for on top of each other stay half an octave apart, and the sum stays flat.
    for (const char* b : names) r.set (std::string (b) + "Comp", 0);
    r.set ("lowMid", 3000).set ("midHigh", 500);
    worst = 0; for (double f : { 100.0, 3000.0, 4243.0, 9000.0 }) worst = std::max (worst, std::abs (gainAt (r, f, 0.1)));
    within ("crossed splits: the sum is still flat, dB", worst, 0, 0.1);
    r.set ("compLevel", -24).set ("cleanLevel", 0); close ("clean path alone is unity, dB", gainAt (r, 1000, 0.5), 0, 0.05);
    r.set ("cleanLevel", -24); within ("both paths off: silence, dB", gainAt (r, 1000, 0.5), -300, -120);
}

void multiLimiter()
{
    section ("Three Locks");
    Rig r ("dynamics.multi-limiter");
    r.set ("level", 0).set ("threshold", 0);
    double worst = 0; for (double f : { 25.0, 80.0, 150.0, 400.0, 1200.0, 3000.0, 15000.0 }) worst = std::max (worst, std::abs (gainAt (r, f, 0.05)));
    within ("sum of the bands without limiting, worst error, dB", worst, 0, 0.1);
    r.set ("threshold", -20);
    const auto alone = r.run (sine (3000, 0.02, 0.8)), with = r.run (sum (sine (3000, 0.02, 0.8), sine (60, 0.8, 0.8)));
    close ("60 Hz loud: change of a quiet 3 kHz tone, dB", db (level (with.l, 3000, 0.4, 0.8) / level (alone.l, 3000, 0.4, 0.8)), 0, 0.3);
    r.set ("ratio", 17);
    const double held[3] { -20, -24, -30 }, hz[3] { 22, 424, 15000 };
    for (int i = 0; i < 3; ++i)
    {
        const double a = gainAt (r, hz[i], dbToGain (-15), 1.0) - 15, b = gainAt (r, hz[i], dbToGain (-5), 1.0) - 5;
        // In the middle the skirts of both neighbours, 36 dB down, pass unlimited and add to the held tone.
        const auto expected = [&] (double in) { return i == 1 ? db (dbToGain (held[1]) + dbToGain (in) * (lr (hz[1], 150, false) + lr (hz[1], 1200, true))) : held[i]; };
        close ("INF:1 at " + std::to_string ((int) hz[i]) + " Hz, -15 dBFS: output, dBFS", a, expected (-15), 0.3);
        close ("INF:1 at " + std::to_string ((int) hz[i]) + " Hz, -5 dBFS: output, dBFS", b, expected (-5), 0.3);
        if (i != 1) close ("constant above the threshold, change in dB", b - a, 0, 0.2);
    }
}

void pedalVoices()
{
    section ("Voiced Sustain");
    const char* names[5] { "Stereo", "Light", "Hi-Band", "Fat", "Mild" };
    Rig r ("dynamics.pedal-voices");
    r.set ("level", 0).set ("sustain", 60);
    for (int v = 0; v < 5; ++v)
    {
        r.set ("voice", v); double lo = 1e9, hi = -1e9;
        for (double f : { 60.0, 250.0, 500.0, 2000.0, 5000.0, 12000.0 }) { const double g = gainAt (r, f, dbToGain (-80)); lo = std::min (lo, g); hi = std::max (hi, g); }
        within (std::string (names[v]) + ": spread of the response without reduction, dB", hi - lo, 0, 0.2);
    }
    // 20 dB of reduction from a steady tone, the balance read with quiet probes.
    const auto balance = [&r] (int voice, double a, double b)
    {
        r.set ("voice", voice).set ("sustain", 100);
        double lo = -60, hi = 10; for (int n = 0; n < 14; ++n) { const double m = 0.5 * (lo + hi); r.fx->reset(); (r.run (sine (150, dbToGain (m), 0.5)).shown.back() < 20 ? lo : hi) = m; }
        r.fx->reset();
        const auto o = r.run (sum (sine (150, dbToGain (lo), 1.0), sum (sine (a, 1e-4, 1.0), sine (b, 1e-4, 1.0))));
        return db (level (o.l, a, 0.5, 1.0) / level (o.l, b, 0.5, 1.0));
    };
    close ("Fat at 20 dB of reduction, 500 Hz against 5 kHz, dB", balance (3, 500, 5000), 6, 0.7);
    close ("Mild at 20 dB, 8 kHz against 500 Hz, dB", balance (4, 8000, 500), -7.5, 0.8);
    close ("Stereo at 20 dB: neutral, dB", balance (0, 8000, 500), 0, 0.1);
    r.set ("voice", 0).set ("sustain", 100); const double full = gainAt (r, 1000, dbToGain (-60));
    r.set ("voice", 1); close ("Light against Stereo for a -60 dBFS tone at Sustain 100, dB", gainAt (r, 1000, dbToGain (-60)) - full, -15, 0.5);
    r.set ("voice", 2).set ("sustain", 60);
    const double low = r.run (sine (300, dbToGain (-30), 0.8)).shown.back(); r.fx->reset(); const double high = r.run (sine (6000, dbToGain (-30), 0.8)).shown.back();
    close ("Hi-Band: 6 kHz is reduced more than 300 Hz, dB at 4:1", high - low, 0.75 * 8, 0.7);
    r.set ("voice", 0);
    const auto o = r.run (sine (1000, 0.3, 0.8), sine (700, 0.01, 0.8));
    close ("a loud left side: difference of the gains, dB", db (level (o.l, 1000, 0.4, 0.8) / 0.3) - db (level (o.r, 700, 0.4, 0.8) / 0.01), 0, 0.05);
    r.set ("sustain", 0); close ("Sustain 0: unity for a -20 dBFS tone, dB", gainAt (r, 1000, 0.1), 0, 0.1);
    r.set ("directMix", 100); close ("Direct Mix at 100 adds the input: +6 dB", gainAt (r, 1000, 0.1), 6.02, 0.1);
}

// Noise whose third-octave bands are equally strong.
Samples pink (double rmsDb, double seconds)
{
    dsp::Noise n (4711); double b0 = 0, b1 = 0, b2 = 0, sum2 = 0; std::vector<double> y;
    for (size_t i = 0; i < at (seconds); ++i)
    {
        const double w = n.next();
        b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
        y.push_back (b0 + b1 + b2 + w * 0.1848); sum2 += y.back() * y.back();
    }
    const double k = dbToGain (rmsDb) / std::sqrt (sum2 / (double) y.size()); Samples x; for (double v : y) x.push_back ((float) (k * v)); return x;
}
double bandRms (const Samples& x, double lo, double hi)
{
    dsp::Biquad a, b, c, d; a.highpass (kFs, lo, 0.7071); b.highpass (kFs, lo, 0.7071); c.lowpass (kFs, hi, 0.7071); d.lowpass (kFs, hi, 0.7071);
    double s = 0; size_t n = 0; for (size_t i = 0; i < x.size(); ++i) { const double y = d.process (c.process (b.process (a.process (x[i])))); if (i > x.size() / 3) { s += y * y; ++n; } } return db (std::sqrt (s / (double) n));
}

void registerSustain()
{
    section ("String Sense");
    Rig r ("dynamics.register-sustain");
    r.set ("sustain", 0); double worst = 0; for (double f : { 100.0, 180.0, 400.0, 2000.0, 9000.0 }) worst = std::max (worst, std::abs (gainAt (r, f, 0.05)));
    within ("Sustain 0: worst distance from unity, dB", worst, 0, 0.1);
    r.set ("sustain", 50);
    const auto alone = r.run (sine (2000, 0.004, 1.5)), with = r.run (sum (sine (2000, 0.004, 1.5), sine (100, 0.4, 1.5)));
    const double mine = db (level (with.l, 2000, 1.0, 1.5) / level (alone.l, 2000, 1.0, 1.5));
    Rig p ("dynamics.pedal-voices"); p.set ("sustain", 50).set ("level", 0).set ("voice", 0);
    const auto a = p.run (sine (2000, 0.004, 1.5)), b = p.run (sum (sine (2000, 0.004, 1.5), sine (100, 0.4, 1.5)));
    const double single = db (level (b.l, 2000, 1.0, 1.5) / level (a.l, 2000, 1.0, 1.5));
    within ("a loud 100 Hz tone pulls a quiet 2 kHz tone down by, dB", -mine, 0, 6);
    within ("quiet tone against loud tone: the bands stand as far apart as they may, 6 dB less what leaks", db (level (with.l, 2000, 1.0, 1.5) / 0.004) - db (level (with.l, 100, 1.0, 1.5) / 0.4), 5, 6.1);
    within ("with one gain for everything it is, dB", -single, 12, 40);
    const Samples x = pink (-26, 6.0); const auto o = r.run (x);
    const double edges[5][2] { { 50, 140 }, { 220, 560 }, { 900, 1900 }, { 3200, 9000 }, { 0, 0 } }; double lo = 1e9, hi = -1e9;
    for (int i = 0; i < 4; ++i) { const double g = bandRms (o.l, edges[i][0], edges[i][1]) - bandRms (x, edges[i][0], edges[i][1]); lo = std::min (lo, g); hi = std::max (hi, g); std::printf ("      %4.0f to %4.0f Hz: %+.2f dB\n", edges[i][0], edges[i][1], g); }
    within ("steady pink noise: distance of the bands from their middle, dB", 0.5 * (hi - lo), 0, 1.5);
    within ("and it is lifted, dB", lo, 1, 18);
    const auto q = r.run (steps (300, { { 0.004, 0.6 }, { 0.2, 1.0 } }));
    within ("a loud note gets less lift than a quiet one, dB", db (level (q.l, 300, 0.4, 0.6) / 0.004) - db (level (q.l, 300, 1.2, 1.6) / 0.2), 8, 15.5);
}

void registerBass()
{
    section ("Low String Sense");
    Rig r ("dynamics.register-bass");
    r.set ("level", 0).set ("ratio", 17).set ("threshold", 40);                                        // -20 dBFS
    const auto o = r.run (sine (25, dbToGain (-10), 2.0));
    close ("INF:1, a tone 10 dB over the threshold: reduction, dB", -db (level (o.l, 25, 1.0, 2.0) / dbToGain (-10)), 10, 0.5);
    const auto e = r.run (sine (41, dbToGain (-10), 3.0));
    within ("third harmonic of a 41 Hz tone at 10 dB of reduction, dB", db (level (e.l, 123, 1.5, 3.0) / level (e.l, 41, 1.5, 3.0)), -300, -50);
    close ("below the threshold: unity, dB", gainAt (r, 100, dbToGain (-22), 1.0), 0, 0.1);
    r.set ("ratio", 10);
    close ("4:1, 12 dB over: reduction, dB", -gainAt (r, 25, dbToGain (-8), 1.0), 9, 0.5);
    const auto alone = r.run (sine (2000, 0.02, 1.2)), with = r.run (sum (sine (2000, 0.02, 1.2), sine (60, 0.9, 1.2)));
    within ("a loud 60 Hz tone takes a quiet 2 kHz tone down by at most half the spread and a bit, dB", -db (level (with.l, 2000, 0.8, 1.2) / level (alone.l, 2000, 0.8, 1.2)), 0, 14);
    r.set ("threshold", 0); close ("Threshold 0: nothing happens at -6 dBFS, dB", gainAt (r, 200, 0.5, 1.0), 0, 0.05);
}

void mastering()
{
    section ("Final Coat");
    const char* names[11] { "Natural Comp", "Mixer Comp", "Live Comp", "Natural Lim", "Hard Lim", "Solo", "Metal", "Acoustic", "Rock", "Low Boost", "Brighten" };
    const double eq[11][3] { { 0, 0, 0 }, { -2, 0, -2 }, { 2.5, 0, 2.5 }, { 0, 0, 0 }, { 0, 0, 0 }, { -1.5, 2.5, 0 }, { -2.5, 0, 2 }, { 0, 1, 2.5 }, { 1.5, 1.5, 1 }, { 3.5, 0, 0 }, { 0, 0, 3.5 } }, limit[11] { -3, -3, -3, -6, -10, -4, -6, -3, -5, -3, -3 };
    Rig r ("dynamics.mastering");
    close ("latency at 48 kHz, samples", r.fx->latencySamples(), 48, 0);
    Samples x = silence (0.05); x[100] = 0.001f; r.set ("natural", 50); const auto imp = r.run (x); size_t top = 0; while (top < imp.l.size() && std::abs (imp.l[top]) < 1e-7f) ++top;
    close ("first sound of an impulse, samples", (double) top - 100, 48, 0);
    Samples loud = steps (130, { { 2.0, 0.3 }, { 0.1, 0.1 }, { 2.0, 0.2 } }); const auto hi = steps (5200, { { 2.0, 0.2 } }); loud.insert (loud.end(), hi.begin(), hi.end()); dsp::Noise n (9); for (int i = 0; i < 9600; ++i) loud.push_back ((float) (2.0 * n.next()));
    double worstEq = 0; bool below = true;
    for (int t = 0; t < 11; ++t)
    {
        r.set ("type", t).set ("natural", 0).set ("dynamics", 0);
        const auto o = r.run (loud); below = below && db (peak (o.l)) <= limit[t] + 0.1;
        // Quiet probes: the split of the limits falls away and the equalizer is left. Counted from their sum.
        const double g[3] { gainAt (r, 60, dbToGain (-50)), gainAt (r, 700, dbToGain (-50)), gainAt (r, 10000, dbToGain (-50)) };
        double base = 0; for (int i = 0; i < 3; ++i) base += (g[i] - eq[t][i]) / 3;
        double e = 0; for (int i = 0; i < 3; ++i) e = std::max (e, std::abs (g[i] - base - eq[t][i]));
        std::printf ("      %-13s peak at +6 dBFS input %6.2f dBFS (limiter %g), balance %+.2f %+.2f %+.2f dB\n", names[t], db (peak (o.l)), limit[t], g[0] - base, g[1] - base, g[2] - base);
        worstEq = std::max (worstEq, e);
    }
    yes ("no type exceeds its limiter threshold by more than 0.1 dB", below);
    within ("balance at 60 Hz, 700 Hz and 10 kHz against the type table, worst error, dB", worstEq, 0, 0.7);
    r.set ("type", 0);
    double range[3]; int k = 0;
    for (double d : { -20.0, 0.0, 20.0 }) { r.set ("dynamics", d); const auto o = r.run (steps (500, { { dbToGain (-36), 1.0 }, { dbToGain (-10), 1.0 } })); range[k++] = db (level (o.l, 500, 1.6, 2.0) / level (o.l, 500, 0.6, 1.0)); }
    std::printf ("      26 dB of level steps become %.1f, %.1f and %.1f dB at Dynamics -20, 0 and +20\n", range[0], range[1], range[2]);
    yes ("Dynamics narrows the range strictly", range[0] > range[1] && range[1] > range[2]);
    r.set ("dynamics", 0).set ("natural", 0);
    const auto o = r.run (sine (5000, dbToGain (-40), 0.6));
    close ("enhancer at Natural 0: second harmonic of 5 kHz, dB", db (level (o.l, 10000, 0.3, 0.6) / level (o.l, 5000, 0.3, 0.6)), -30, 3);
    r.set ("natural", 50); const auto p = r.run (sine (5000, dbToGain (-40), 0.6)); within ("and off at +50, dB", db (level (p.l, 10000, 0.3, 0.6) / level (p.l, 5000, 0.3, 0.6)), -300, -90);
    r.set ("tone", 6); const double tilt = gainAt (r, 10000, 1e-3) - gainAt (r, 60, 1e-3); r.set ("tone", 0); close ("Tone at +6: highs over lows, dB", tilt - (gainAt (r, 10000, 1e-3) - gainAt (r, 60, 1e-3)), 6, 0.7);
    r.set ("mix", 0); close ("Mix at 0: unity, dB", gainAt (r, 1000, 0.5), 0, 0.01);
}
} // namespace

int main()
{
    threeBand();
    multiLimiter();
    pedalVoices();
    registerSustain();
    registerBass();
    mastering();
    return finish();
}
