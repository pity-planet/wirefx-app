// The treadle echo and the blocks that read one line at many places: delay.runaway,
// taps, prism and euclid, against the numbers of the specification.
#include "DelayTestTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
int samples (double ms) { return (int) std::lround (ms * 0.001 * fs); }
// Places of everything above a tenth of the largest value, in samples; one per 5 ms.
std::vector<int> arrivals (const Signal& h, double share = 0.1)
{
    std::vector<int> at;
    const double limit = share * peak (h);
    for (int i = 0; i < (int) h.size(); ++i) if (std::abs (h[(size_t) i]) > limit) { at.push_back (i); i += 240; }
    return at;
}
Signal sum (const Pair& p) { Signal s = p.l; for (size_t i = 0; i < s.size(); ++i) s[i] += p.r[i]; return s; }
double energy (const Signal& s, int from, int n) { return std::pow (rms (s, from, n), 2) * n; }

void runaway()
{
    std::printf ("--- delay.runaway\n");
    Unit u ("delay.runaway");
    const auto x = pluck ((int) (2 * fs), fs, 196, 0.126);
    u.set ("mix", 100).set ("treadle", 0).settle();
    between ("heel: anything of an echo, peak", peak (u.run (x).l), 0, 0);
    u.set ("mix", 50).settle();
    yes ("heel, Mix 50: the output is the input", u.run (x).l == x);

    // A quarter of the travel is half of 105 %.
    u.set ("mix", 100).set ("treadle", 25).set ("highcut", 20000).settle();
    const auto h = u.run (burst ((int) fs, fs, 1000, 0.1, 0, 4800, 400)).l;
    near ("treadle 25: second repeat against the first, dB", level (h, 28800, 4800, fs, 1000) - level (h, 14400, 4800, fs, 1000), db (0.525), 0.2);
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        near ("time 300 ms at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs ("delay.runaway", 300, 120, [] (Unit& v) { v.set ("mix", 100).set ("treadle", 5).set ("time", 300).set ("highcut", 20000); }, rate), 300, 0.1);
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.runaway", 400, 150, [] (Unit& v) { v.set ("mix", 100).set ("treadle", 5).set ("note", 10).set ("highcut", 20000); }), 400, 0.1);

    // Half travel, one note, 20 s.
    u.defaults().set ("treadle", 50).settle();
    auto note = pluck ((int) (20 * fs), fs, 196, 0.126);
    const auto howl = u.run (note).l;
    double lo = 1e9, hi = 0;
    for (int s = 14; s < 20; ++s) { const double p = peak (howl, (int) (s * fs), (int) fs); lo = std::min (lo, p); hi = std::max (hi, p); }
    between ("half travel: quietest second from 14 to 20 s, peak dBFS", db (lo), -12, -3);
    between ("the loudest, peak dBFS", db (hi), -12, -3);
    near ("Howl Level -9 is its peak, dBFS", db (hi), -9, 1);
    between ("steady: loudest second against quietest, dB", db (hi / lo), 0, 1);
    u.set ("howl", -20); const auto soft = u.quiet ((int) fs);
    near ("Howl Level -20: peak dBFS", db (peak (soft.l, 24000, 24000)), db (hi) - 11, 0.5);
    u.set ("treadle", 0);
    const auto after = u.quiet ((int) (2 * fs));
    between ("back at the heel: peak after 1 s, dBFS", db (peak (after.l, (int) fs)), -400, -90);
    between ("and after 0.1 s", db (peak (after.l, (int) (0.1 * fs), 4800)), -400, -60);

    // The second half of the travel: a quarter of the time, two octaves.
    for (double bend : { 24.0, 12.0 })
    {
        u.defaults().set ("treadle", 50).set ("mix", 100).set ("highcut", 20000).set ("bend", bend).settle();
        Signal l = burst ((int) (6 * fs), fs, 200, 0.25, 0, (int) (0.9 * fs), 2000), r = l;
        u.run (l.data(), r.data(), (int) (2 * fs));
        near ("held tone before the bend, Hz", pitch (l, (int) (1.7 * fs), 12000, fs, 200), 200, 1);
        u.set ("treadle", 100);
        u.run (l.data() + (int) (2 * fs), r.data() + (int) (2 * fs), (int) (4 * fs));
        // Joints of the turned loop make lines of their own; the strongest one near the target counts.
        const double want = 200 * std::exp2 (bend / 12);
        double best = -400, at = 0;
        for (double f = want * 0.7; f < want * 1.4; f += 0.5) if (const double v = level (l, (int) (3 * fs), (int) fs, fs, f); v > best) { best = v; at = f; }
        near ("treadle to the end, Bend " + std::to_string ((int) bend) + ": the tone has become, Hz", at, want, 0.05 * want);
        double early = 0; for (double f : track (l, (int) (2.02 * fs), 4800, fs, 200, 960)) early = std::max (early, f);
        between ("it climbs on the way: 0.1 s after the push, Hz", early, 215, want);
    }
    u.defaults().set ("treadle", 100).settle();
    // A sound that turns every sample must not slip past the limit.
    u.defaults().set ("treadle", 50).set ("mix", 100).set ("highcut", 20000).set ("howl", 0).settle();
    Signal harsh ((size_t) fs); for (size_t i = 0; i < harsh.size(); ++i) harsh[i] = i & 1 ? 0.5f : -0.5f;
    u.run (harsh); Pair late; for (int s = 0; s < 40; ++s) late = u.quiet ((int) fs);
    between ("howl at the highest frequency there is: peak after 40 s", peak (late.l), 0, 1.3);
    between ("tailSeconds() in the howl", u.fx().tailSeconds(), 30, 30);
}

void taps()
{
    std::printf ("--- delay.taps\n");
    Unit u ("delay.taps");
    const auto bare = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("feedback", 0); };
    bare (u).settle();
    auto o = u.run (pulse (48000, 0.5));
    auto at = arrivals (sum (o));
    yes ("800 ms, four taps: four arrivals", at.size() == 4);
    for (int k = 0; k < 4 && k < (int) at.size(); ++k) near ("tap " + std::to_string (k + 1) + ", ms", at[(size_t) k] * 1000 / fs, 200 * (k + 1), 0.05);
    // Levels 70, 80, 90, 100 % at constant power, and the sides 9.76 dB apart at 60 %.
    for (int k = 0; k < 3; ++k)
    {
        const auto power = [&] (int t) { return energy (o.l, t * 9600 - 100, 200) + energy (o.r, t * 9600 - 100, 200); };
        near ("level of tap " + std::to_string (k + 1) + " against tap 4, dB", 10 * std::log10 (power (k + 1) / power (4)), db (0.7 + 0.1 * k), 0.05);
    }
    near ("pan -60: left against right, dB", db (peak (o.l, 9500, 200) / peak (o.r, 9500, 200)), db (1 / std::tan (0.4 * kPi / 4)), 0.05);
    near ("pan +60, dB", db (peak (o.l, 19100, 200) / peak (o.r, 19100, 200)), -db (1 / std::tan (0.4 * kPi / 4)), 0.05);
    near ("pan 0, dB", db (peak (o.l, 38300, 200) / peak (o.r, 38300, 200)), 0, 0.001);
    between ("four taps together against one at full level, power dB", 10 * std::log10 ((energy (o.l, 0, 48000) + energy (o.r, 0, 48000)) / 2 / 0.25), -1.1, 0);

    u.set ("count", 1).settle();
    at = arrivals (sum (u.run (pulse (48000, 0.5))));
    const double six[] { 200, 400, 500, 600, 700, 800 };
    yes ("six taps: six arrivals", at.size() == 6);
    for (int k = 0; k < 6 && k < (int) at.size(); ++k) near ("arrival " + std::to_string (k + 1) + ", ms", at[(size_t) k] * 1000 / fs, six[k], 0.05);

    bare (u.defaults()).set ("time", 500).set ("scale1", 50).set ("level2", 0).set ("level3", 0).set ("level4", 0).set ("level1", 100).set ("pan1", 0).settle();
    o = u.run (pulse (48000, 0.5));
    at = arrivals (o.l);
    near ("published example: 500 ms at 50 %, ms", at[0] * 1000 / fs, 250, 0.05);
    near ("a single tap at 100 % passes at 0 dB", db (peak (o.l) / 0.5), db (0.891), 0.01);
    // Left and right stay apart in the middle, and a hard pan takes both to one side.
    const Signal none ((size_t) 48000);
    u.settle(); o = u.run (pulse (48000, 0.5), none);
    between ("left only, pan 0: right side, dBFS", db (peak (o.r)), -400, -120);
    u.set ("pan1", 100).settle(); o = u.run (pulse (48000, 0.5), none);
    between ("left only, pan 100: left side, dBFS", db (peak (o.l)), -400, -120);
    between ("and the right one has it, dB", db (peak (o.r) / 0.5), -5, -3);

    // The pattern repeats as a whole, and a pass meets the cuts once.
    bare (u.defaults()).set ("feedback", 50).set ("highcut", 2000).settle();
    const auto h = sum (u.run (pulse (96000, 0.5)));
    at = arrivals (h, 0.02);
    near ("Feedback 50 %: the second pass starts at, ms", at[4] * 1000 / fs, 1000, 0.1);
    for (int k = 1; k <= 4; ++k) near ("second pass of tap " + std::to_string (k) + " at 500 Hz, dB", response (h, 9600 * k + 38300, 900, fs, 500) - response (h, 9600 * k - 100, 900, fs, 500), db (0.5), 0.3);
    near ("at the corner of High Cut each pass loses 3 dB more", response (h, 9600 + 38300, 900, fs, 2000) - response (h, 9500, 900, fs, 2000), db (0.5) - 3.01, 0.3);

    // Diffusion: the same energy at every frequency, spread around the same moment.
    bare (u.defaults()).set ("level1", 0).set ("level2", 0).set ("level3", 0).set ("pan4", 0).set ("time", 500).settle();
    const auto dry = u.run (pulse (96000, 0.5));
    u.set ("diffusion", 100).settle();
    const auto wet = u.run (pulse (96000, 0.5));
    near ("Diffusion 100: energy against none, dB", 10 * std::log10 (energy (wet.l, 0, 96000) / energy (dry.l, 0, 96000)), 0, 0.01);
    near ("its centre, ms", centre (wet.l, 0, 96000) * 1000 / fs, 500, 0.5);
    near ("on the right as well, ms", centre (wet.r, 0, 96000) * 1000 / fs, 500, 0.5);
    double worst = 0; for (double f : { 50.0, 330.0, 1000.0, 4100.0, 12000.0 }) worst = std::max (worst, std::abs (response (wet.l, 0, 96000, fs, f) - response (dry.l, 0, 96000, fs, f)));
    between ("all-pass: largest change of level at five frequencies, dB", worst, 0, 0.05);
    between ("crest of the pulse falls by, dB", db (peak (dry.l) / peak (wet.l)), 6, 40);
    yes ("left and right are diffused differently", wet.l != wet.r);
    u.set ("diffusion", 0).set ("moddepth", 100).set ("modrate", 1).settle();

    // Mod Depth 100 is 4 ms: a tone bends by 2 pi f 4 ms.
    const auto y = u.run (sine ((int) (4 * fs), fs, 1000, 0.1)).l;
    double top = 0, low = 1e9;
    for (double f : track (y, (int) fs, (int) (2.5 * fs), fs, 1000, 960)) { top = std::max (top, f); low = std::min (low, f); }
    near ("Mod Depth 100, 1 Hz: pitch swing up, Hz", top - 1000, 1000 * 2 * kPi * 0.004, 0.8);
    near ("and down, Hz", 1000 - low, 1000 * 2 * kPi * 0.004, 0.8);
    near ("1/4 at 150 bpm: last tap, ms", firstRepeatMs ("delay.taps", 400, 150, [&] (Unit& v) { bare (v).set ("note", 10).set ("level1", 0).set ("level2", 0).set ("level3", 0); }), 400, 0.1);

    bare (u.defaults()).set ("feedback", 100).set ("time", 400).settle();
    const auto first = u.run (burst ((int) fs, fs, 1000, 0.3, 0, 9600, 400)).l;
    Pair last; for (int s = 0; s < 59; ++s) last = u.quiet ((int) fs);
    near ("100 %: level of the pattern after 60 s, dB", db (rms (last.l, 0, 19200) / rms (first, 19200, 19200)), 0, 0.02);
}

void prism()
{
    std::printf ("--- delay.prism\n");
    Unit u ("delay.prism");
    const auto bare = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("feedback", 0).set ("spread", 0); };
    bare (u).settle();
    auto h = u.run (pulse (48000, 0.5)).l;
    const auto peakHz = [&] (int tap) // of tap 0..5 in the even pattern
    {
        double best = -400, at = 0;
        for (double f = 60; f < 10000; f *= 1.002) if (const double v = response (h, 6400 * (tap + 1) - 10, 6300, fs, f); v > best) { best = v; at = f; }
        return at;
    };
    for (int k = 0; k < 6; ++k) { const double want = 250 * std::pow (16.0, k / 5.0); near ("band of tap " + std::to_string (k + 1) + ", Hz", peakHz (k), want, 0.01 * want); }
    // Six bells ring into each other, so the taps are timed by their first sample.
    const auto starts = [&]
    {
        std::vector<double> t;
        // Behind a rest of the last bell a new tap is a step from one sample to the next.
        double before = 0;
        for (int i = 2; i < (int) h.size(); ++i)
        {
            const double bend = std::abs (h[(size_t) i] - 2.0 * h[(size_t) i - 1] + h[(size_t) i - 2]);
            if (bend > 0.004 && bend > 8 * before) { t.push_back (i * 1000 / fs); i += 600; before = 0; }
            else before = std::max (bend, before * 0.99);
        }
        return t;
    };
    const double even[] { 1 / 6.0, 2 / 6.0, 3 / 6.0, 4 / 6.0, 5 / 6.0, 1 }, dotted[] { 3 / 12.0, 4 / 12.0, 7 / 12.0, 8 / 12.0, 11 / 12.0, 1 }, triplet[] { 2 / 9.0, 3 / 9.0, 5 / 9.0, 6 / 9.0, 8 / 9.0, 1 },
                 clave[] { 3 / 16.0, 6 / 16.0, 8 / 16.0, 10 / 16.0, 12 / 16.0, 1 };
    double rush[6], slow[6], all = 0, run = 0;
    for (int k = 0; k < 6; ++k) all += std::pow (0.7, k);
    for (int k = 0; k < 6; ++k) { run += std::pow (0.7, k) / all; rush[k] = run; }
    for (int k = 0; k < 6; ++k) slow[k] = k < 5 ? 1 - rush[4 - k] : 1;
    const double* patterns[] { even, dotted, triplet, rush, slow, clave };
    const char* names[] { "Even", "Dotted", "Triplet", "Rush", "Slow Down", "Clave" };
    for (int p = 0; p < 6; ++p)
    {
        u.set ("pattern", p).set ("mode", 1).set ("focus", 0.7).set ("time", 800).settle(); // short bells, the highest first
        h = u.run (pulse (48000, 0.5)).l;
        const auto t = starts();
        double off = t.size() == 6 ? 0 : 1000;
        for (size_t k = 0; k < t.size() && k < 6; ++k) off = std::max (off, std::abs (t[k] - 800 * patterns[p][k]));
        between (std::string (names[p]) + ": largest error of six taps, ms", off, 0, 0.1);
    }

    // The order of the bands, heard in a burst of noise.
    bare (u.defaults());
    const auto middle = [&] (const Signal& s, int from) // centre of the spectrum on a log scale
    {
        double weight = 0, all = 0;
        for (double f = 80; f < 9000; f *= 1.03) { const double e = std::pow (std::abs (tone (s, from, 1400, fs, f)), 2) * f; weight += e * std::log (f); all += e; }
        return std::exp (weight / all);
    };
    const int orders[4][6] { { 0, 1, 2, 3, 4, 5 }, { 5, 4, 3, 2, 1, 0 }, { 0, 5, 1, 4, 2, 3 }, { 3, 0, 5, 1, 4, 2 } };
    Signal burstOf = noise (48000, 0.3, 5); std::fill (burstOf.begin() + 1200, burstOf.end(), 0.0f);
    for (int m = 0; m < 4; ++m)
    {
        u.set ("mode", m).settle();
        const auto y = u.run (burstOf).l;
        double mid[6]; bool right = true;
        for (int k = 0; k < 6; ++k) mid[k] = middle (y, 6400 * (k + 1));
        for (int a = 0; a < 6; ++a) for (int b = 0; b < 6; ++b) if (orders[m][a] < orders[m][b] && mid[a] >= mid[b]) right = false;
        yes ("noise burst, Band Order " + std::to_string (m) + ": spectral centres in the order of the table", right);
    }
    // Focus is the Q of a band.
    for (double q : { 0.7, 2.5, 12.0 })
    {
        u.set ("mode", 0).set ("focus", q).set ("low", 1000).set ("time", 4000).settle();
        h = u.run (pulse (64000, 0.5)).l;
        const double top = response (h, 31990, 30000, fs, 1000), edge = 1000 * (std::sqrt (1 + 0.25 / (q * q)) + 0.5 / q);
        near ("Focus " + std::to_string (q).substr (0, 4) + ": 3 dB down at the edge of the band", response (h, 31990, 30000, fs, edge) - top, -3.01, 0.15);
    }
    bare (u.defaults()).set ("feedback", 50).set ("focus", 2.5).settle();
    const auto y = u.run (burst (96000, fs, 1320, 0.2, 0, 4000, 600)).l;
    near ("Feedback 50 %: fourth tap in the second pass, dB", level (y, 25600 + 38400, 4000, fs, 1320) - level (y, 25600, 4000, fs, 1320), db (0.5), 0.3);
    u.set ("feedback", 0).set ("spread", 100).settle();
    const auto two = u.run (pulse (48000, 0.5));
    between ("Tap Spread 100: first tap, right against left, dB", db (rms (two.r, 6400, 3000) / rms (two.l, 6400, 3000)), -400, -60);
    between ("last tap, left against right, dB", db (rms (two.l, 38400, 3000) / rms (two.r, 38400, 3000)), -400, -25);
    u.tempo (150).set ("spread", 0).set ("note", 10).set ("mode", 1).set ("focus", 0.7).settle();
    h = u.run (pulse (24000, 0.5)).l;
    near ("1/4 at 150 bpm: last tap, ms", starts().back(), 400, 0.1);
}

void euclid()
{
    std::printf ("--- delay.euclid\n");
    Unit u ("delay.euclid");
    const auto bare = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("feedback", 0).set ("spread", 0); };
    const auto pattern = [&] (int steps, int fill, int rotate)
    {
        bare (u).set ("time", 20).set ("steps", steps).set ("fill", fill).set ("rotate", rotate).settle();
        const auto h = u.run (pulse (961 * 17, 0.5)).l;
        std::string s;
        for (int k = 1; k <= steps; ++k) s += peak (h, 960 * k - 5, 10) > 0.01 ? 'x' : '.';
        return s;
    };
    yes ("3 in 8 is x..x..x.", pattern (8, 3, 0) == "x..x..x.");
    yes ("5 in 8 is x.x.xx.x", pattern (8, 5, 0) == "x.x.xx.x");
    yes ("3 in 8 turned by 2 is x.x..x..", pattern (8, 3, 2) == "x.x..x..");
    yes ("12 in 8: every step sounds", pattern (8, 12, 0) == "xxxxxxxx");
    // Every pair against Bjorklund's own way of building the rhythm: the remainders are dealt
    // to the groups until at most one is left. Equal up to rotation.
    const auto bjorklund = [] (int steps, int fill)
    {
        std::vector<std::string> a ((size_t) fill, "x"), b ((size_t) (steps - fill), ".");
        while (b.size() > 1)
        {
            const size_t n = std::min (a.size(), b.size());
            std::vector<std::string> joined;
            for (size_t i = 0; i < n; ++i) joined.push_back (a[i] + b[i]);
            std::vector<std::string> rest (a.size() > n ? a.begin() + (long long) n : b.begin() + (long long) n, a.size() > n ? a.end() : b.end());
            a = joined; b = rest;
        }
        std::string s;
        for (const auto& g : a) s += g;
        for (const auto& g : b) s += g;
        return s;
    };
    int wrong = 0;
    for (int steps = 1; steps <= 16; ++steps) for (int fill = 1; fill <= steps; ++fill)
    {
        const auto mine = pattern (steps, fill, 0), theirs = bjorklund (steps, fill);
        if ((theirs + theirs).find (mine) == std::string::npos) { ++wrong; std::printf ("      %d in %d: %s against %s\n", fill, steps, mine.c_str(), theirs.c_str()); }
    }
    between ("136 pairs of Steps and Fill against Bjorklund's algorithm, wrong ones", wrong, 0, 0);

    bare (u.defaults()).set ("feedback", 50).settle();
    const auto h = u.run (pulse (96000, 0.5)).l;
    const auto at = arrivals (h, 0.2);
    const double want[] { 125, 500, 875, 1125, 1500, 1875 };
    yes ("125 ms, 3 in 8, two cycles: six arrivals", at.size() == 6);
    for (size_t k = 0; k < 6 && k < at.size(); ++k) near ("arrival " + std::to_string (k + 1) + ", ms", at[k] * 1000 / fs, want[k], 0.1);
    for (int k : { 0, 1, 2 }) near ("Feedback 50 %: next cycle of fill " + std::to_string (k + 1) + ", dB", db (peak (h, samples (want[k + 3]) - 5, 10) / peak (h, samples (want[k]) - 5, 10)), db (0.5), 0.3);
    near ("fills are equally loud, dB", db (peak (h, 5995, 10) / peak (h, 23995, 10)), 0, 0.01);

    u.set ("feedback", 0).set ("spread", 100).settle();
    const auto two = u.run (pulse (48000, 0.5));
    yes ("Spread 100: left, right, left", peak (two.l, 5995, 10) > 0.01 && peak (two.r, 5995, 10) < 1e-6 && peak (two.r, 23995, 10) > 0.01 && peak (two.l, 23995, 10) < 1e-6 && peak (two.l, 41995, 10) > 0.01 && peak (two.r, 41995, 10) < 1e-6);
    near ("1/4 at 150 bpm: one step, ms", firstRepeatMs ("delay.euclid", 400, 150, [&] (Unit& v) { bare (v).set ("note", 10).set ("steps", 1).set ("fill", 1); }), 400, 0.1);
    // The cuts shape what is heard and leave the loop alone.
    bare (u.defaults()).set ("feedback", 100).set ("highcut", 1000).set ("time", 50).set ("steps", 4).set ("fill", 1).settle();
    const auto first = u.run (burst ((int) fs, fs, 2000, 0.3, 0, 2400, 200)).l;
    Pair last; for (int s = 0; s < 29; ++s) last = u.quiet ((int) fs);
    near ("100 % with High Cut 1 kHz: 2 kHz after 30 s against the start, dB", db (rms (last.l, 0, 9600) / rms (first, 9600, 9600)), 0, 0.05);
    near ("tailSeconds(): a cycle of 200 ms at 50 % needs, s", (u.set ("feedback", 50), u.fx().tailSeconds()), 0.2 + 0.2 * std::log (0.001) / std::log (0.5), 0.01);
}
} // namespace

int main()
{
    runaway(); taps(); prism(); euclid();
    common ("delay.runaway");
    common ("delay.taps", { .loud = 5.0, .centred = false });
    common ("delay.prism", { .loud = 6.0, .centred = false });
    common ("delay.euclid", { .centred = false });
    return finish();
}
