// The three moving-medium and bucket types without a netlist: delay.amber, delay.reel, delay.oilcan.
#include "DelayTestTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
double vu = fromDb (-18);

// Level of a steady tone in the wet signal, against the input.
double gain (Unit& u, double hz, double amp, double seconds = 1.6)
{
    u.settle();
    const int n = (int) (seconds * fs);
    return level (u.run (sine (n, fs, hz, amp)).l, n - 24000, 24000, fs, hz) - db (amp);
}

void amber()
{
    std::printf ("--- delay.amber\n");
    const auto bare = [] (Unit& u) -> Unit& { return u.set ("mix", 100).set ("feedback", 0).set ("moddepth", 0).set ("highcut", 20000); };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        near ("energy centre of the repeat at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs ("delay.amber", 400, 120, [&] (Unit& u) { bare (u).set ("time", 400); }, rate), 400, 0.05);
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.amber", 400, 150, [&] (Unit& u) { bare (u).set ("note", 10); }), 400, 0.1);
    for (double ms : { 60.0, 150.0, 1000.0 }) near ("energy centre at " + std::to_string ((int) ms) + " ms", firstRepeatMs ("delay.amber", ms, 120, [&] (Unit& u) { bare (u).set ("time", ms); }), ms, 0.25);

    Unit u ("delay.amber");
    bare (u).set ("time", 400);
    const auto corner = [&]
    {
        const double low = gain (u, 200, 0.02);
        double a = 400, b = 12000;
        for (int i = 0; i < 14; ++i) { const double m = std::sqrt (a * b); (gain (u, m, 0.02) - low > -3.01 ? a : b) = m; }
        return std::sqrt (a * b);
    };
    near ("corner at 400 ms: 900 / 0.4, Hz", corner(), 2250, 225);
    u.set ("stages", 0); near ("chip size 4096: an octave lower, Hz", corner(), 1125, 113);
    u.set ("stages", 1).set ("time", 1500); near ("corner stops at 1.2 kHz for long times, Hz", corner(), 1200, 150);

    // Every pass is darker.
    u.defaults(); bare (u).set ("feedback", 90).set ("time", 400).settle();
    const auto two = [&] (double hz) { u.settle(); const auto y = u.run (burst ((int) (2.2 * fs), fs, hz, 0.05, 0, 9600, 1200)).l; std::vector<double> v; for (int k = 1; k <= 4; ++k) v.push_back (level (y, 19200 * k + 1200, 7200, fs, hz)); return v; };
    const auto high = two (3000), low = two (300);
    double least = 1.0e9;
    for (size_t k = 0; k + 1 < 4; ++k) least = std::min (least, (low[k + 1] - high[k + 1]) - (low[k] - high[k]));
    between ("3 kHz against 300 Hz: smallest extra loss per pass, repeats 1 to 4, dB", least, 2, 30);
    near ("Feedback 90 %: 300 Hz falls from repeat 1 to 2 by, dB", low[1] - low[0], db (0.9), 0.6);

    // The ceiling: 100 % feedback fed for a while ends near -6 dBFS.
    u.set ("feedback", 100).settle();
    u.run (sine ((int) (6 * fs), fs, 250, 0.5));
    const auto held = u.quiet ((int) (4 * fs));
    between ("100 % feedback after a loud tone, 3 s later, peak dBFS", db (peak (held.l, (int) (3 * fs))), -12, -3);

    u.defaults(); bare (u).set ("output", 1).set ("mix", 50).settle();
    const auto s = sine (48000, fs, 440, 0.25);
    const auto o = u.run (s, s);
    double wet = 0, dry = 0;
    for (int i = 0; i < 48000; ++i) { dry = std::max (dry, (double) std::abs (o.l[(size_t) i] - s[(size_t) i])); if (i < 18800) wet = std::max (wet, (double) std::abs (o.r[(size_t) i])); }
    between ("Direct / Effect: anything but dry sound on the left, dBFS", db (dry), -400, -90);
    between ("Direct / Effect: dry sound on the right, dBFS", db (wet), -400, -90);

    u.set ("time", 1000).set ("duckpost", 0).settle();
    const auto in = sine ((int) (1.5 * fs), fs, 500, 0.25);
    const auto open = u.run (in);
    u.set ("duckpost", 100).settle();
    const auto down = u.run (in);
    between ("Duck Post 100, Sens 50, -12 dBFS going in: repeats against no ducking, dB", db (rms (down.r, 60000, 9600) / rms (open.r, 60000, 9600)), -60, -20);
    // The clock follows the dial: halving the time lifts what is inside by an octave.
    u.defaults(); bare (u).set ("time", 800).settle();
    Signal l = sine ((int) (2 * fs), fs, 400, 0.1), r = l;
    u.run (l.data(), r.data(), (int) fs); u.set ("time", 400); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) fs);
    near ("time halved: pitch of what was in the chain, Hz", pitch (l, (int) (1.20 * fs), 7000, fs, 800), 800, 8);
}

void reel()
{
    std::printf ("--- delay.reel\n");
    const auto still = [] (Unit& u) -> Unit& { return u.set ("mix", 100).set ("feedback", 0).set ("wow", 0).set ("age", 0); };
    Unit u ("delay.reel");
    still (u).set ("time", 250).set ("heads", 6).settle();
    const auto h = u.run (pulse (48000, 0.1, 100)).l;
    for (int k = 1; k <= 3; ++k) near ("head " + std::to_string (k) + ", ms", (centre (h, 100 + 12000 * k - 3000, 6000) - 100) * 1000 / fs, 250 * k, 1);
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.reel", 400, 150, [&] (Unit& v) { still (v).set ("heads", 0).set ("note", 10); }), 400, 0.1);
    for (double rate : { 44100.0, 96000.0 }) near ("first head at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs ("delay.reel", 250, 120, [&] (Unit& v) { still (v).set ("heads", 0).set ("time", 250); }, rate), 250, 0.1);

    // Losses against theory: 1 + 19 a micrometres at 190 mm/s, coating 10, gap 3.
    const auto theory = [] (double f, double away, double speed)
    {
        const double wave = speed * 1000 / f, t = 2 * kPi * 10 / wave, x = kPi * 3 / wave;
        return -54.6 * away / wave + db ((1 - std::exp (-t)) / t) + db (std::sin (x) / x);
    };
    u.set ("heads", 0);
    double worst = 0;
    for (double age : { 0.0, 100.0 }) for (double f : { 1000.0, 3000.0, age > 0 ? 5000.0 : 9000.0 })
    {
        u.set ("age", age);
        worst = std::max (worst, std::abs (gain (u, f, 0.01) - gain (u, 300, 0.01) - theory (f, 1 + 0.19 * age, 190) + theory (300, 1 + 0.19 * age, 190) + (age > 0 ? 0.03 : 0)));
    }
    between ("response of a repeat against reproduce theory, largest error, dB", worst, 0, 0.6);

    // The motor needs 0.8 s: pitch of a tone while 250 ms become 125 ms. The head reads
    // at speed v (t) what was written one distance earlier; both follow from the exponential.
    u.set ("age", 0).set ("time", 250).settle();
    Signal l = sine ((int) (5 * fs), fs, 500, 0.1), r = l;
    u.run (l.data(), r.data(), (int) fs); u.set ("time", 125); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) (4 * fs));
    const auto speed = [] (double t) { return t < 0 ? 4.0 : 8.0 - 4.0 * std::exp (-t / 0.8); };   // units per second
    const auto way = [] (double t) { return t < 0 ? 4.0 * t : 8.0 * t - 3.2 * (1 - std::exp (-t / 0.8)); };
    const auto hz = track (l, (int) fs, (int) (3 * fs), fs, 650, 320); // wide enough for 500 to 1000 Hz
    double off = 0, top = 0;
    for (size_t i = 0; i < hz.size(); ++i)
    {
        const double t = (16.0 * (double) (i + 1) + 160 - 8) / fs;
        double a = t - 0.3, b = t; // when was this written? way (t) - way (w) = 1
        for (int k = 0; k < 50; ++k) { const double m = 0.5 * (a + b); (way (t) - way (m) > 1 ? a : b) = m; }
        off = std::max (off, std::abs (hz[i] - 500 * speed (t) / speed (a)));
        top = std::max (top, hz[i]);
    }
    between ("250 to 125 ms: pitch against the 0.8 s law all the way, largest error, Hz", off, 0, 5);
    between ("and never more than an octave up, Hz", top, 500, 1000);

    // Third harmonic rises with Drive, and full feedback stays bounded and alive.
    const auto third = [&] (double drive) { u.defaults(); still (u).set ("heads", 0).set ("drive", drive).settle(); const auto y = u.run (sine (72000, fs, 400, vu)).l; return level (y, 40000, 30000, fs, 1200) - level (y, 40000, 30000, fs, 400); };
    near ("Drive 30, -18 dBFS: 0 VU, third harmonic 1 %, dB", third (30), -40, 1.5);
    between ("Drive 100: third harmonic, dB", third (100), -25, -8);
    u.defaults().set ("feedback", 100).set ("mix", 100).set ("heads", 6).settle();
    u.run (noise ((int) (2 * fs), 0.4, 9));
    Pair late; for (int s = 0; s < 10; ++s) late = u.quiet ((int) fs);
    between ("100 % feedback on three heads, ten seconds later, peak dBFS", db (peak (late.l)), -40, 0);

    // Two machines in Stereo: different, and both in the middle on average.
    u.defaults().set ("mode", 1).set ("mix", 100).set ("feedback", 0).settle();
    const auto two = u.run (noise ((int) (4 * fs), 0.2, 4));
    double diff = 0; for (size_t i = 24000; i < two.l.size(); ++i) diff += std::pow ((double) two.l[i] - two.r[i], 2);
    between ("Stereo, mono going in: difference of the sides against one side, dB", 10 * std::log10 (diff / ((double) two.l.size() - 24000)) - db (rms (two.l, 24000, (int) two.l.size() - 24000)), -20, 3);
    near ("Stereo: level left against right, dB", db (rms (two.l, 24000, 160000) / rms (two.r, 24000, 160000)), 0, 0.2);
    u.set ("mode", 0).settle();
    const auto one = u.run (noise (48000, 0.2, 4));
    yes ("Mono: both sides the same", one.l == one.r);
    // Wow: 30 on the dial is 0.1 % rms.
    u.defaults(); still (u).set ("wow", 100).set ("heads", 0).set ("time", 250).settle();
    const auto w = u.run (sine ((int) (20 * fs), fs, 1000, 0.05)).l;
    const auto pitchOf = track (w, (int) fs, (int) (18 * fs), fs, 1000, 1440);
    double sum = 0; for (double f : pitchOf) sum += std::pow (f / 1000 - 1, 2);
    // Written and read with the same error the two subtract: slow parts cancel, fast ones add. Bounds only.
    between ("Wow 100: pitch error of the repeat, % rms", 100 * std::sqrt (sum / (double) pitchOf.size()), 0.6, 2.0);
}

void oilcan()
{
    std::printf ("--- delay.oilcan\n");
    Unit u ("delay.oilcan");
    const auto still = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("wobble", 0); };
    still (u).set ("time", 180).set ("angle", 60).set ("persist", 80).settle();
    const auto h = u.run (burst (48000, fs, 500, 0.1, 0, 1920, 900)).l;
    for (int k = 0; k < 3; ++k)
    {
        const double want = 180 + 300 * k;
        near ("echo " + std::to_string (k + 1) + ", ms", (centre (h, (int) ((want - 60) * 48), 7000) - 960) * 1000 / fs, want, 0.01 * want);
    }
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.oilcan", 400, 150, [&] (Unit& v) { still (v).set ("persist", 0).set ("note", 10); }), 400, 0.5);

    u.set ("persist", 45).settle();
    const auto p = u.run (burst (48000, fs, 500, 0.1, 0, 4800, 1500)).l;
    near ("Persistence 45 %, 500 Hz: loss per turn, dB", level (p, 8640 + 14400, 4800, fs, 500) - level (p, 8640, 4800, fs, 500), db (0.45), 0.5);
    // The same at 2 kHz: duller each time.
    u.settle(); const auto p2 = u.run (burst (48000, fs, 2000, 0.1, 0, 4800, 1500)).l;
    between ("2 kHz loses more per turn than 500 Hz by, dB", (level (p, 8640 + 14400, 4800, fs, 500) - level (p, 8640, 4800, fs, 500)) - (level (p2, 8640 + 14400, 4800, fs, 2000) - level (p2, 8640, 4800, fs, 2000)), 0.8, 3);

    // Wobble is locked to the turn: 300 ms, 3.33 Hz.
    u.set ("wobble", 100).set ("persist", 0).settle();
    const auto w = u.run (sine ((int) (8 * fs), fs, 1000, 0.05)).l;
    const auto hz = track (w, (int) fs, (int) (6.5 * fs), fs, 1000, 960);
    double best = 0, at = 0;
    for (double f = 1.5; f < 8; f += 0.01)
    {
        Complex sum = 0; double mean = 0;
        for (double v : hz) mean += v / (double) hz.size();
        for (size_t i = 0; i < hz.size(); ++i) sum += (hz[i] - mean) * (0.5 - 0.5 * std::cos (2 * kPi * (double) i / (double) hz.size())) * std::polar (1.0, -2 * kPi * f * (double) i * 16 / fs);
        if (std::abs (sum) > best) { best = std::abs (sum); at = f; }
    }
    near ("wobble rate, Hz", at, 1 / 0.3, 0.02 / 0.3);
    u.defaults().set ("persist", 95).set ("mix", 100).settle();
    double early = 0, late = 0;
    for (int s = 0; s < 30; ++s) { const auto y = u.run (sine ((int) fs, fs, 220, 0.3)); (s < 20 ? early : late) = std::max (s < 20 ? early : late, peak (y.l)); }
    between ("Persistence 95 % under a steady tone: last 10 s against the first 20, peak", late / early, 0.5, 1.02);
    between ("and its level, dBFS", db (late), -30, 12);
    const auto end = u.quiet ((int) (12 * fs));
    // 36.7 turns of 300 ms at 95 %, each with the leak's 0.017 dB at 220 Hz.
    near ("then silence: fallen after 11 s by, dB", db (rms (end.l, (int) (11.2 * fs), 28800) / rms (end.l, (int) (0.2 * fs), 28800)), 11 / 0.3 * (db (0.95) - 0.017), 0.5);
    // The medium runs to its new speed in 0.5 s, so an echo does not jump.
    u.defaults(); still (u).set ("persist", 0).settle();
    Signal l = sine ((int) (2 * fs), fs, 500, 0.05), r = l;
    u.run (l.data(), r.data(), (int) fs); u.set ("time", 90); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) fs);
    const auto glide = track (l, (int) fs, (int) (0.9 * fs), fs, 700, 320);
    between ("time halved: highest pitch, one octave at the most, Hz", *std::max_element (glide.begin(), glide.end()), 510, 1000);
}
} // namespace

int main()
{
    amber(); reel(); oilcan();
    common ("delay.amber", { .loud = 8.0 });
    common ("delay.reel", { .loud = 8.0 });
    common ("delay.oilcan", { .loud = 16.0 });
    return finish();
}
