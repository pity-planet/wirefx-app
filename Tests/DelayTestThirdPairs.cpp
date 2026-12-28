// Blocks made of two lines that differ on purpose: delay.corona, lattice and doubler,
// against the specification and against a recursion written out in this file.
#include "DelayTestThirdTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
double energy (const Signal& s, int from, int n) { return std::pow (rms (s, from, n), 2) * n; }

void corona()
{
    std::printf ("--- delay.corona\n");
    const auto still = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("moddepth", 0); };
    Unit u ("delay.corona");
    still (u).set ("feedback", 0).set ("time", 500).set ("scale", 70).settle();
    const auto o = u.run (pulse (48000, 0.25));
    near ("500 ms, Scale 70 %: left, ms", centre (o.l, 1000, 47000) / 48, 500, 0.1);
    near ("right, ms", centre (o.r, 1000, 47000) / 48, 350, 0.1);
    sameAs400 ("delay.corona", "time", "note", [] (Unit&) {});

    // Repeats get softer in outline: crest factor within the time of one repeat.
    still (u.defaults()).set ("feedback", 90).set ("revmix", 50).set ("scale", 100).settle();
    const auto h = u.run (pulse ((int) (4 * fs), 0.5)).l;
    const auto crest = [&] (int k) { return db (peak (h, 24000 * k - 12000, 24000) / rms (h, 24000 * k - 12000, 24000)); };
    std::printf ("      crest of repeats 1 to 6:"); for (int k = 1; k <= 6; ++k) std::printf (" %.1f", crest (k)); std::printf (" dB\n");
    between ("Reverb Mix 50: crest factor falls from repeat 1 to 6 by, dB", crest (1) - crest (6), 6, 60);
    between ("the first repeat is a clean pulse, dB above its rms", crest (1), 40, 60);
    near ("the cloud gathers around the beat: energy centre of repeat 2, ms", (centre (h, 48000 - 12000, 24000) - 24000) / 48, 500, 25);

    // Reverb Mix 0: a plain delay, whatever the decay.
    u.set ("revmix", 0).set ("feedback", 50).settle();
    const auto x = noise (96000, 0.2, 4);
    const auto a = u.run (x); u.set ("revdecay", 10).settle(); const auto b = u.run (x);
    yes ("Reverb Mix 0: Reverb Decay does nothing", a.l == b.l);
    double off = 0;
    for (int i = 48000; i < 72000; ++i) off = std::max (off, std::abs (a.l[(size_t) i] - (double) x[(size_t) i - 24000] - 0.5 * x[(size_t) i - 48000]));
    between ("and the output is x (t - T) + 0.5 x (t - 2T), largest error", off, 0, 1e-6);

    // Decay of the reverb alone: what the second repeat leaves behind, by backward integration.
    for (double decay : { 0.5, 1.5, 4.0 })
    {
        still (u.defaults()).set ("time", 4000).set ("scale", 100).set ("feedback", 1).set ("revmix", 100).set ("revdecay", decay).settle();
        const auto y = u.run (burst ((int) (11.9 * fs), fs, 700, 1, 0, 960, 480)).l;
        std::vector<double> left (1, 0.0);
        const int from = (int) (8.05 * fs), n = (int) (3.7 * fs);
        for (int i = n - 1; i >= 0; i -= 1) left.push_back (left.back() + std::pow ((double) y[(size_t) (from + i)], 2));
        const auto at = [&] (double seconds) { return 10 * std::log10 (left[(size_t) (n - (int) (seconds * fs))]); };
        const double t1 = 0.05 * decay, t2 = std::min (0.55 * decay, 1.2); // the end of the window bends the curve later on
        near ("Reverb Decay " + std::to_string (decay).substr (0, 3) + " s: time for 60 dB, s", -60 * (t2 - t1) / (at (t2) - at (t1)), decay, 0.2 * decay);
    }
    // Nothing grows, at any decay, with everything open.
    for (double decay : { 0.3, 2.5, 10.0 })
    {
        u.defaults().set ("mix", 100).set ("feedback", 100).set ("revmix", 100).set ("revdecay", decay).set ("time", 300).settle();
        u.run (noise ((int) (2 * fs), 0.2, 6));
        double before = 1e9, worst = 0, first = 0, last = 0;
        for (int s = 0; s < 60; ++s)
        {
            const auto y = u.quiet ((int) fs);
            const double e = std::sqrt (energy (y.l, 0, (int) fs) + energy (y.r, 0, (int) fs));
            if (s == 0) first = e;
            if (s % 6 == 5) { worst = std::max (worst, e / before); before = e; last = e; }
        }
        between ("100 % feedback and reverb, decay " + std::to_string (decay).substr (0, 4) + " s: largest rise from one 6 s to the next over 60 s", worst, 0, 1.02);
        between ("  and what is left after 60 s, dB", db (last / first), -400, 0.1);
    }
    // Headroom.
    still (u.defaults()).set ("feedback", 0).set ("headroom", 0).settle();
    const auto third = [&] (double amp) { u.settle(); const auto y = u.run (sine (72000, fs, 500, amp)).l; return level (y, 36000, 30000, fs, 1500) - level (y, 36000, 30000, fs, 500); };
    between ("Headroom 0: third harmonic just below full scale, dB", third (0.99), -400, -110);
    u.set ("headroom", -18);
    between ("Headroom -18: third harmonic at -6 dBFS, dB", third (0.5), -25, -8);
    still (u.defaults()).set ("feedback", 0).set ("moddepth", 100).set ("modrate", 1).settle();
    const auto y = u.run (sine ((int) (4 * fs), fs, 1000, 0.1)).l;
    double top = 0; for (double f : track (y, (int) fs, (int) (2.5 * fs), fs, 1000, 960)) top = std::max (top, f);
    near ("Mod Depth 100, 1 Hz: pitch swing, 4 ms, Hz", top - 1000, 1000 * 2 * kPi * 0.004, 0.8);
}

void lattice()
{
    std::printf ("--- delay.lattice\n");
    const auto still = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("moddepth", 0); };
    Unit u ("delay.lattice");
    still (u).set ("feedback", 0).set ("feedbackb", 0).set ("cross", 100).settle();
    const auto o = u.run (pulse (72000, 0.5));
    const auto arrivals = [] (const Signal& h) { std::vector<double> at; for (int i = 0; i < (int) h.size(); ++i) if (std::abs (h[(size_t) i]) > 0.05) { at.push_back (i * 1000 / fs); i += 100; } return at; };
    const double wantL[] { 375, 875, 1250 }, wantR[] { 500, 875, 1375 };
    const auto l = arrivals (o.l), r = arrivals (o.r);
    yes ("375 and 500 ms, only crossfeed: three arrivals on either side within 1.5 s", l.size() == 3 && r.size() == 3);
    for (size_t k = 0; k < 3 && k < l.size() && k < r.size(); ++k)
    {
        near ("left arrival " + std::to_string (k + 1) + ", ms", l[k], wantL[k], 0.1);
        near ("right arrival " + std::to_string (k + 1) + ", ms", r[k], wantR[k], 0.1);
    }
    near ("Crossfeed 100 passes at 0 dB", db (peak (o.l, 42000 - 50, 100) / peak (o.l, 18000 - 50, 100)), 0, 0.01);

    // The whole block against its recursion, sample by sample. The scale comes from a power
    // iteration on the matrix, not from a formula.
    struct M { double a, b, x, ta, tb; };
    for (const M& m : { M { 0.3, 0.3, 0.3, 375, 500 }, M { 0.9, 0.2, 0.6, 111, 47 }, M { 0.1, 1.0, 1.0, 20, 333 } })
    {
        still (u.defaults()).set ("feedback", 100 * m.a).set ("feedbackb", 100 * m.b).set ("cross", 100 * m.x).set ("time", m.ta).set ("timeb", m.tb).settle();
        double p = 1, q = 0.3, gain = 0;
        for (int k = 0; k < 200; ++k) { const double s = m.a * p + m.x * q, t = m.x * p + m.b * q; gain = std::hypot (s, t); p = s / gain; q = t / gain; }
        const double scale = 1 / std::max (1.0, gain);
        const int n = 96000, da = (int) std::lround (m.ta * 48), dbb = (int) std::lround (m.tb * 48);
        const auto x1 = noise (n, 0.1, 21), x2 = noise (n, 0.1, 22);
        std::vector<double> wa ((size_t) n), wb ((size_t) n), va ((size_t) n), vb ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const auto k = (size_t) i;
            wa[k] = i >= da ? va[k - (size_t) da] : 0; wb[k] = i >= dbb ? vb[k - (size_t) dbb] : 0;
            va[k] = x1[k] + scale * (m.a * wa[k] + m.x * wb[k]); vb[k] = x2[k] + scale * (m.x * wa[k] + m.b * wb[k]);
        }
        const auto y = u.run (x1, x2);
        double off = 0; for (int i = 0; i < n; ++i) off = std::max ({ off, std::abs (y.l[(size_t) i] - wa[(size_t) i]), std::abs (y.r[(size_t) i] - wb[(size_t) i]) });
        between ("matrix " + std::to_string (m.a).substr (0, 3) + " " + std::to_string (m.x).substr (0, 3) + " " + std::to_string (m.b).substr (0, 3) + ", gain " + std::to_string (gain).substr (0, 5) + ": 2 s of noise against the recursion, largest error, dBFS", db (off), -400, -110);
    }
    u.defaults().set ("mix", 100).set ("feedback", 100).set ("feedbackb", 100).set ("cross", 100).settle();
    u.run (noise ((int) (2 * fs), 0.2, 6));
    double early = 0, late = 0;
    for (int s = 0; s < 60; ++s) { const auto y = u.quiet ((int) fs); const double p = std::max (peak (y.l), peak (y.r)); (s < 3 ? early : late) = std::max (s < 3 ? early : late, p); }
    between ("everything at 100, 60 s: later peak against early peak", late / early, 0.05, 1);

    // The two sweeps.
    const auto swings = [&] (double angle, double shape)
    {
        still (u.defaults()).set ("feedback", 0).set ("feedbackb", 0).set ("cross", 0).set ("time", 100).set ("timeb", 100).set ("moddepth", 100).set ("modrate", 1).set ("phase", angle).set ("shape", shape).settle();
        const auto y = u.run (sine ((int) (4 * fs), fs, 1000, 0.1));
        return std::pair (track (y.l, (int) fs, (int) (2.2 * fs), fs, 1000, 960), track (y.r, (int) fs, (int) (2.2 * fs), fs, 1000, 960));
    };
    for (double angle : { 0.0, 90.0, 180.0 })
    {
        const auto [p, q] = swings (angle, 0);
        double pp = 0, qq = 0, pq = 0, top = 0;
        const size_t turns = (size_t) (2 * fs / 16);
        for (size_t i = 0; i < turns; ++i) { const double s = p[i] - 1000, t = q[i] - 1000; pp += s * s; qq += t * t; pq += s * t; top = std::max (top, s); }
        near ("Phase " + std::to_string ((int) angle) + ": the sweeps agree by the cosine", pq / std::sqrt (pp * qq), std::cos (angle * kPi / 180), 0.02);
        if (angle == 180.0) { near ("  equally deep, ratio", std::sqrt (qq / pp), 1, 0.02); near ("  4 ms at 1 Hz, Hz", top, 1000 * 2 * kPi * 0.004, 0.8); }
    }
    const auto tri = swings (0, 1).first;
    int flat = 0; for (double f : tri) flat += std::abs (std::abs (f - 1000) - 16) < 0.6; // 4 ms, four times per second
    between ("Triangle: share of the time with a constant bend of 16 Hz", (double) flat / (double) tri.size(), 0.85, 1);

    still (u.defaults()).set ("feedback", 0).set ("feedbackb", 0).set ("cross", 0).set ("rate", 8000).settle();
    const auto y = u.run (sine (96000, fs, 1000, 0.1)).l;
    near ("8 kHz: image at 7 kHz against the tone, dB", level (y, 60000, 30000, fs, 7000) - level (y, 60000, 30000, fs, 1000), -16.9 + 2 * db (std::sin (kPi * 7 / 48) / (kPi * 7 / 48)), 0.3);
    u.set ("rate", 48000).set ("bits", 6).settle();
    const auto x = noise (96000, 0.4, 9); const auto z = u.run (x).l;
    double e = 0; for (int i = 24000; i < 90000; ++i) e += std::pow ((double) z[(size_t) i] - x[(size_t) (i - 18000)], 2);
    near ("6 bits: rounding error, dBFS rms", 10 * std::log10 (e / 66000), db (1 / 32.0 / std::sqrt (12.0)), 0.3);
    still (u.defaults()).set ("feedback", 90).set ("feedbackb", 90).set ("cross", 0).set ("bits", 5).set ("time", 100).set ("timeb", 130).settle();
    u.run (burst ((int) fs, fs, 300, 0.3, 0, 9600, 400));
    Pair rest; for (int s = 0; s < 14; ++s) rest = u.quiet ((int) fs);
    between ("5 bits, 90 % feedback: 15 s after the note, peak", std::max (peak (rest.l), peak (rest.r)), 0, 0);
    sameAs400 ("delay.lattice", "time", "note_time", [] (Unit&) {});
    sameAs400 ("delay.lattice", "timeb", "note_timeb", [] (Unit&) {});
    // A pass meets the cuts once.
    still (u.defaults()).set ("feedback", 50).set ("cross", 0).set ("time", 100).set ("highcut", 2000).settle();
    const auto h = u.run (pulse (24000, 0.5)).l;
    near ("High Cut 2 kHz: second repeat at 2 kHz, dB", response (h, 9500, 4000, fs, 2000) - response (h, 4700, 4000, fs, 2000), db (0.5) - 3.01, 0.3);
}

void doubler()
{
    std::printf ("--- delay.doubler\n");
    const auto still = [] (Unit& v) -> Unit& { return v.set ("moddepth", 0).set ("wow1", 0).set ("wow2", 0); };
    const auto bare = [&] (Unit& v) -> Unit& { return still (v).set ("sat1", 0).set ("sat2", 0).set ("texture", 0).set ("vol1", 0).set ("vol2", 0).set ("pan1", 0).set ("pan2", 0); };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        Unit v ("delay.doubler", rate);
        still (v).set ("pan1", -100).set ("pan2", 100).settle();
        const auto o = v.run (pulse ((int) (0.1 * rate), 0.1));
        near ("deck 1, 12 ms at " + std::to_string ((int) rate) + " Hz, ms", centre (o.l, 0, (int) (0.09 * rate)) * 1000 / rate, 12, 0.1);
        near ("deck 2, 34 ms, ms", centre (o.r, 0, (int) (0.09 * rate)) * 1000 / rate, 34, 0.1);
    }
    Unit u ("delay.doubler");
    const auto x = noise (48000, 0.2, 5);
    bare (u).set ("time1", 10).set ("time", 10).set ("vol2", -60).settle();
    const auto one = u.run (x).l;
    u.set ("vol2", 0).set ("pol2", 1).settle();
    between ("both at 10 ms, deck 2 inverted: what is left against one deck, dB", db (rms (u.run (x).l, 9600, 38000) / rms (one, 9600, 38000)), -400, -40);

    // Comb of 10 and 11 ms: notches at odd multiples of 500 Hz; inverted, at multiples of 1 kHz.
    for (int inverted : { 0, 1 })
    {
        bare (u.defaults()).set ("time1", 10).set ("time", 11).set ("pol2", inverted).settle();
        const auto h = u.run (pulse (4800, 0.5)).l;
        double least = 1e9, notch = 0, most = -1e9, top = 0;
        for (double f = 20; f < 900; f += 0.5) { const double v = response (h, 400, 4000, fs, f); if (v < least) { least = v; notch = f; } if (v > most) { most = v; top = f; } }
        if (inverted == 0) { near ("10 and 11 ms: first notch, Hz", notch, 500, 5); between ("  its depth against the rest, dB", most - least, 35, 200); }
        else { between ("inverted: the notch moves to the bottom, Hz", notch, 20, 21); near ("  and the peak to, Hz", top, 500, 5); }
    }
    // Moving a dial bends the pitch, and never turns the tape backwards.
    bare (u.defaults()).set ("vol1", -60).set ("time", 20).settle();
    Signal l = sine ((int) (3 * fs), fs, 1000, 0.1), r = l;
    u.run (l.data(), r.data(), (int) fs); u.set ("time", 200); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) (2 * fs));
    near ("20 to 200 ms: pitch while it moves as fast as it may, a fifth, Hz", pitch (l, (int) (1.025 * fs), 2000, fs, 200), 200, 2);
    near ("afterwards back at, Hz", pitch (l, (int) (2.4 * fs), 24000, fs, 1000), 1000, 0.05);

    // Wow and modulation on deck 2 alone.
    const auto bend = [&] (int seconds) { u.settle(); const auto y = u.run (sine ((int) (seconds * fs), fs, 1000, 0.1)).l; return track (y, (int) fs, (int) ((seconds - 1.5) * fs), fs, 1000, 960); };
    bare (u.defaults()).set ("vol1", -60).set ("wow2", 100);
    double sum = 0; const auto w = bend (30); for (double f : w) sum += std::pow (f / 1000 - 1, 2);
    near ("Wow and Flutter 2 at 100: pitch error, % rms", 100 * std::sqrt (sum / (double) w.size()), 1, 0.3);
    bare (u.defaults()).set ("vol1", -60).set ("moddepth", 100).set ("modrate", 2);
    const auto m = bend (4);
    near ("Mod Depth 100: pitch swing, 1.2 %, Hz", *std::max_element (m.begin(), m.end()) - 1000, 12, 0.5);
    bare (u.defaults()).set ("vol2", -60).set ("moddepth", 100).set ("modrate", 2);
    const auto steadyDeck = bend (3);
    between ("deck 1 is not modulated, Hz", *std::max_element (steadyDeck.begin(), steadyDeck.end()) - 1000, -0.01, 0.01);
    // At a slow rate the swing is bounded by 10 ms: deck 2 crosses deck 1 and comes out on the other side.
    bare (u.defaults()).set ("time1", 15).set ("time", 15).set ("vol1", -60).set ("moddepth", 100).set ("modrate", 0.1);
    double least = 1e9, most = 0;
    for (double t : { 2.5, 7.5 }) { u.settle(); u.quiet ((int) (t * fs) - 720); const double at = centre (u.run (pulse (4800, 0.1)).l, 0, 4800) / 48; least = std::min (least, at); most = std::max (most, at); }
    near ("0.1 Hz: deck 2 swings around 15 ms down to, ms", least, 5, 0.3); near ("and up to, ms", most, 25, 0.3);

    // An attack nudges deck 2.
    bare (u.defaults()).set ("vol1", -60).set ("time", 34).set ("envthresh", -20);
    const auto nudged = [&]
    {
        std::vector<double> at;
        u.settle();
        for (int k = 0; k < 6; ++k)
        {
            u.run (burst ((int) fs, fs, 500, 0.4, 0, 4800, 24)); // the pick, then time to settle
            at.push_back (centre (u.run (pulse (9600, 0.05)).l, 0, 9600) / 48);
        }
        return at;
    };
    const auto pushed = nudged();
    std::printf ("      deck 2 after six picks:"); for (double t : pushed) std::printf (" %.2f", t); std::printf (" ms\n");
    const auto [lo, hi] = std::minmax_element (pushed.begin(), pushed.end());
    between ("Env Threshold -20: nudged to between, ms", *lo, 33.9, 40.1); between ("and, ms", *hi, 34.5, 40.1); between ("spread of six nudges, ms", *hi - *lo, 0.5, 6);
    u.set ("envthresh", 0);
    double moved = 0; for (double t : nudged()) moved = std::max (moved, std::abs (t - 34));
    between ("Env Threshold 0: stays at 34 ms, largest error, ms", moved, 0, 0.05);

    // Record lift and playback cut cancel; only the curve between them notices.
    const auto steady = [&] (double hz, double amp, double of) { u.settle(); return level (u.run (sine (36000, fs, hz, amp)).l, 12000, 20000, fs, hz * of) - db (amp); };
    bare (u.defaults()).set ("vol2", -60);
    near ("one deck in the middle, dB", steady (1000, 0.1, 1), -3.01, 0.1);
    double worst = 0;
    for (double f : { 30.0, 50.0, 200.0, 3183.0, 8000.0, 15000.0 }) { u.set ("texture", 0); const double a = steady (f, 0.1, 1); u.set ("texture", 100); worst = std::max (worst, std::abs (steady (f, 0.1, 1) - a)); }
    between ("Texture 100 without saturation: largest change of the response, dB", worst, 0, 0.02);
    u.set ("texture", 0).set ("sat1", 66);
    near ("Saturate 66: third harmonic of 400 Hz at -18 dBFS is 1 %, dB", steady (400, fromDb (-18), 3) - steady (400, fromDb (-18), 1), -40, 1.5);
    near ("Saturate 100: the level of -18 dBFS stays, dB", (u.set ("sat1", 100), steady (400, fromDb (-18), 1)), -3, 1);
    const double dull = steady (6000, fromDb (-18), 1); u.set ("texture", 100);
    between ("Texture 100 under Saturate 100: 6 kHz saturate earlier, by, dB", dull - steady (6000, fromDb (-18), 1), 3, 20);
    bare (u.defaults()).set ("vol2", -60);
    double at12[3]; for (int k = 0; k < 3; ++k) { u.set ("speed", k); at12[k] = steady (12000, 0.1, 1); }
    between ("7.5 ips is duller than 15 ips at 12 kHz by, dB", at12[1] - at12[0], 2, 6); between ("15 ips than 30 ips, dB", at12[2] - at12[1], 0.3, 3);
}
} // namespace

int main()
{
    corona(); lattice(); doubler();
    common ("delay.corona", { .loud = 8.0, .centred = false });
    common ("delay.lattice", { .loud = 10.0, .centred = false });
    // Two decks comb each other, and which way depends on a fraction of a sample.
    common ("delay.doubler", { .tiltDb = 100, .centred = false });
    return finish();
}
