// Pairs of lines and backward readers: delay.volley, twin, rewind and backhand,
// against the numbers of the specification.
#include "DelayTestSecondTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
int ms (double t) { return (int) std::lround (0.001 * t * fs); }

void volley()
{
    std::printf ("--- delay.volley\n");
    const auto bounce = [] (double time, double offset, double rate, int voice)
    {
        Unit u ("delay.volley", rate);
        single (u).set ("time", time).set ("offset", offset).set ("feedback", 100).set ("voice", voice).settle();
        return u.run (pulse ((int) (1.5 * rate), 0.2));
    };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const auto o = bounce (380, 100, rate, 0);
        const auto at = [&] (const Signal& s, double t) { const int w = (int) (0.1 * rate); return centre (s, (int) (0.001 * t * rate) - w, 2 * w) * 1000 / rate; };
        const std::string r = " at " + std::to_string ((int) rate) + " Hz, ms";
        near ("380 ms: left" + r, at (o.l, 380), 380, 0.2); near ("then right" + r, at (o.r, 760), 760, 0.2); near ("then left" + r, at (o.l, 1140), 1140, 0.2);
    }
    const auto o = bounce (470, 50, fs, 0);
    near ("Offset 50 %, 470 ms: left, ms", centre (o.l, ms (400), ms (140)) / 48, 470, 0.2);
    near ("then right, ms", centre (o.r, ms (650), ms (140)) / 48, 705, 0.2);
    near ("then left, ms", centre (o.l, ms (1100), ms (140)) / 48, 1175, 0.2);
    between ("first repeat on the other side, dB", db (peak (o.r, 0, ms (600)) / peak (o.l, 0, ms (600))), -500, -90);
    near ("the dark voice is not late, ms", centre (bounce (380, 100, fs, 1).l, ms (300), ms (160)) / 48, 380, 0.2);
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.volley", 400, 150, [] (Unit& u) { single (u).set ("note", 10); }), 400, 0.1);

    Unit u ("delay.volley");
    single (u).set ("time", 100).set ("feedback", 50).settle();
    const auto f = u.run (pulse (ms (450), 0.2));
    near ("feedback 50 % per side: right against left, dB", db (peak (f.r) / peak (f.l)), db (0.5), 0.01);
    near ("and the third repeat, dB", db (peak (f.l, ms (250), ms (100)) / 0.2), db (0.25), 0.01);
    u.set ("spread", 0).settle();
    const auto m = u.run (noise (ms (900), 0.2, 3));
    yes ("Spread 0: left equals right", m.l == m.r);
    u.set ("spread", 50).settle();
    const auto h = u.run (pulse (ms (150), 0.2));
    near ("Spread 50: the first repeat on the right against the left, dB", db (peak (h.r) / peak (h.l)), db (0.25 / 0.75), 0.01);

    // Movement: after 2.5 s the sides have changed places, after 5 s they are back.
    u.defaults(); single (u).set ("time", 50).set ("movement", 100).settle();
    const auto turn = u.run (noise ((int) (5.2 * fs), 0.2, 5));
    between ("Movement 100: at the start, right against left, dB", db (rms (turn.r, ms (60), 2400) / rms (turn.l, ms (60), 2400)), -500, -40);
    between ("after 2.5 s, dB", db (rms (turn.r, ms (2500) - 1200, 2400) / rms (turn.l, ms (2500) - 1200, 2400)), 40, 500);
    between ("after 5 s, dB", db (rms (turn.r, ms (5000) - 1200, 2400) / rms (turn.l, ms (5000) - 1200, 2400)), -500, -40);

    // Voice and filter.
    const auto at = [&] (double hz) { u.settle(); const auto y = u.run (pulse (ms (300), 0.02)).l; return response (y, ms (40), ms (200), fs, hz) - db (0.02); };
    u.defaults(); single (u).set ("time", 50).set ("voice", 1);
    near ("Analog voice at 3 kHz, dB", at (3000), -3.01, 0.2);
    near ("Analog voice at 300 Hz, dB", at (300), 0, 0.1);
    u.set ("voice", 0).set ("filter", 100);
    near ("Filter 100: 1 kHz, dB", at (1000), -3.01, 0.1);
    u.set ("filter", 50);
    near ("Filter 50: sqrt (20 x 1) = 4.47 kHz, dB", at (4472.1), -3.01, 0.1);
    // Third harmonic of the dark voice: tanh with slope one, x^3 / 3 of 0.7 x.
    u.set ("filter", 0).set ("voice", 1).settle();
    const auto d = u.run (sine (48000, fs, 400, 0.4)).l;
    near ("Analog voice, 400 Hz at -8 dBFS: third harmonic, dB", level (d, 24000, 19200, fs, 1200) - level (d, 24000, 19200, fs, 400), db (0.49 * 0.16 / 12 / (1 - 0.49 * 0.16 / 4)), 0.6);
}

void twin()
{
    std::printf ("--- delay.twin\n");
    const auto hits = [] (int mode, double rate, int type1, int type2, double fb1)
    {
        Unit u ("delay.twin", rate);
        single (u).set ("mode", mode).set ("time", 375).set ("time2", 500).set ("type1", type1).set ("type2", type2).set ("feedback", fb1).settle();
        return u.run (pulse ((int) (1.6 * rate), 0.2));
    };
    const auto at = [] (const Signal& s, double t, double rate) { return centre (s, (int) (0.001 * (t - 50) * rate), (int) (0.1 * rate)) * 1000 / rate; };
    const auto size = [] (const Signal& s, double t) { return peak (s, ms (t - 50), ms (100)) / 0.2; };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const auto o = hits (2, rate, 0, 0, 0);
        const std::string r = " at " + std::to_string ((int) rate) + " Hz, ms";
        near ("L / R: left" + r, at (o.l, 375, rate), 375, 0.05); near ("L / R: right" + r, at (o.r, 500, rate), 500, 0.05);
    }
    auto o = hits (2, fs, 0, 0, 0);
    between ("L / R: anything of line 1 on the right", size (o.r, 375), 0, 0);
    o = hits (0, fs, 0, 0, 0);
    for (double t : { 375.0, 500.0, 875.0 }) { near ("Series: repeat, ms", at (o.l, t, fs), t, 0.05); near ("Series: its height", size (o.l, t), 1, 0.001); }
    between ("Series: anything after 925 ms", peak (o.l, ms (925)), 0, 0);
    o = hits (1, fs, 0, 0, 0);
    for (double t : { 375.0, 500.0 }) near ("Parallel: repeat, ms", at (o.l, t, fs), t, 0.05);
    between ("Parallel: anything after 550 ms", peak (o.l, ms (550)), 0, 0);
    o = hits (2, fs, 0, 0, 90);
    near ("Feedback 1 at 90: second repeat on the left, dB", db (size (o.l, 750)), db (0.9), 0.01);
    between ("Feedback 2 at 0: anything after the one repeat on the right", peak (o.r, ms (550)), 0, 0);
    o = hits (1, fs, 1, 0, 0);
    near ("Pan: tap on the right at half the time, ms", at (o.r, 187.5, fs), 187.5, 0.05);
    between ("Pan: and nothing on the left there", size (o.l, 187.5), 0, 0);
    o = hits (2, fs, 0, 1, 0);
    near ("L / R with Pan on line 2: its tap lies on the left, ms", at (o.l, 250, fs), 250, 0.05);
    const auto dark = hits (1, fs, 2, 3, 0);
    near ("Analog keeps the time, ms", at (dark.l, 375, fs), 375, 0.1);
    near ("Tape keeps the time (wow included), ms", at (dark.l, 500, fs), 500, 1.5);
    for (double bpm : { 150.0 })
    {
        near ("Time 1 as 1/4 at 150 bpm, ms", firstRepeatMs ("delay.twin", 400, bpm, [] (Unit& u) { single (u).set ("note_time", 10); }), 400, 0.1);
        Unit u ("delay.twin"); u.tempo (bpm); single (u).set ("note_time2", 7).settle();
        near ("Time 2 as 1/8 at 150 bpm, ms", centre (u.run (pulse (ms (300), 0.2)).r, 0, ms (300)) / 48, 200, 0.1);
    }
    Unit v ("delay.twin");
    single (v).set ("mode", 1).set ("level2", 0).set ("time", 100).set ("level1", 120).settle();
    near ("Level 1 at 120 %, dB", db (peak (v.run (pulse (ms (200), 0.2)).l) / 0.2), db (1.2), 0.01);

    // The voices.
    const auto gain = [] (int type, double hz) { Unit u ("delay.twin"); single (u).set ("mode", 1).set ("level2", 0).set ("time", 100).set ("type1", type).settle(); return response (u.run (pulse (ms (400), 0.02, ms (50))).l, ms (130), ms (200), fs, hz) - db (0.02); };
    near ("Analog at 3.5 kHz, dB", gain (2, 3500), -3.01, 0.2);
    near ("Tape at 6 kHz, dB", gain (3, 6000), -3.01, 0.3);
    {   // Wow of the tape voice: 0.15 % rms of the speed, heard over one delay.
        Unit u ("delay.twin"); single (u).set ("mode", 1).set ("level2", 0).set ("time", 800).set ("type1", 3).settle();
        const auto y = u.run (sine ((int) (9 * fs), fs, 1000, 0.1)).l;
        const auto hz = track (y, (int) fs, (int) (8 * fs), fs, 1000, 960);
        double sum = 0; for (double f : hz) sum += std::pow (f / 1000 - 1, 2);
        // Two places on the tape that far apart are nearly independent: sqrt 2 more.
        between ("Tape: rms of the pitch, % (0.15 to 0.15 x sqrt 2 x 1.3)", 100 * std::sqrt (sum / (double) hz.size()), 0.12, 0.28);
    }
    // What the time knob does: Clean fades, Analog bends at once, Tape runs down in 0.8 s.
    const auto bend = [] (int type, double from, double to, double look, int n, double carrier)
    {
        Unit u ("delay.twin"); single (u).set ("mode", 1).set ("level2", 0).set ("time", from).set ("type1", type).settle();
        Signal l = sine ((int) (4 * fs), fs, 500, 0.2), r = l;
        u.run (l.data(), r.data(), (int) fs); u.set ("time", to); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) (3 * fs));
        const auto hz = track (l, (int) ((1 + look) * fs), n, fs, carrier, 960);
        return cents (hz[hz.size() / 2], 500);
    };
    near ("Clean, 400 to 600 ms: pitch right after the fade, cents", bend (0, 400, 600, 0.05, 2400, 500), 0, 1);
    near ("Analog, 600 to 400 ms: pitch 200 ms later, cents", bend (2, 600, 400, 0.19, 1920, 750), 1200 * std::log2 (1.5), 12);
    // Tape: speed v(t) = 1 / 0.4 - (1 / 0.4 - 1 / 0.6) e^(-t / 0.8), and what is heard at 0.2 s was recorded before the change.
    const double t = 0.2, v0 = 1 / 0.6, v1 = 1 / 0.4;
    near ("Tape, 600 to 400 ms: pitch 200 ms later, cents", bend (3, 600, 400, t - 0.01, 1920, 550), 1200 * std::log2 ((v1 - (v1 - v0) * std::exp (-t / 0.8)) / v0), 12);

    // Loops at 100 % hold.
    v.defaults(); single (v).set ("feedback", 100).set ("feedback2", 100).settle();
    const auto first = v.run (burst ((int) fs, fs, 1000, 0.2, 0, 15000, 300));
    Pair last; for (int s = 0; s < 29; ++s) last = v.quiet ((int) fs);
    near ("30 s at 100 %, left, dB", db (rms (last.l, 0, 36000) / rms (first.l, 18000, 18000)), 0, 0.05);
    near ("30 s at 100 %, right, dB", db (rms (last.r, 0, 24000) / rms (first.r, 24000, 24000)), 0, 0.05);
}

// Direction in which the pitch of a stretch goes, in octaves from its first to its last third.
double slope (const Signal& s, int from, int n)
{
    const auto hz = [&] (int a, int len) { int up = 0; for (int i = a + 1; i < a + len; ++i) if (s[(size_t) i - 1] <= 0 && s[(size_t) i] > 0) ++up; return up * fs / len; };
    return std::log2 (hz (from + n * 2 / 3, n / 4) / hz (from + n / 12, n / 4));
}
Signal sweep (int n, int length, int passes, double amp) // 200 Hz to 2 kHz in `length` samples, over and over
{
    Signal s ((size_t) n);
    for (int p = 0; p < passes; ++p)
    {
        double phase = 0;
        for (int i = 0; i < length && p * length + i < n; ++i)
        {
            phase += 2 * kPi * 200 * std::pow (10.0, (double) i / length) / fs;
            s[(size_t) (p * length + i)] = (float) (amp * std::sin (phase) * std::min ({ 1.0, i / 200.0, (length - i) / 200.0 }));
        }
    }
    return s;
}

void rewind()
{
    std::printf ("--- delay.rewind\n");
    Unit u ("delay.rewind");
    const int stretch = ms (600);
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        Unit v ("delay.rewind", rate); single (v).settle();
        const auto y = v.run (pulse ((int) (1.9 * rate), 0.25, (int) (0.1 * rate))).l;
        near ("click 100 ms into a stretch of 600 ms comes back after, at " + std::to_string ((int) rate) + " Hz, ms", (centre (y, 0, (int) y.size()) / rate - 0.1) * 1000, 1000, 0.5);
        near ("and nothing is lost, dB", db (peak (y) / 0.25), 0, 0.01);
    }
    single (u).settle();
    auto x = sweep (4 * stretch, stretch, 1, 0.2);
    auto y = u.run (x).l;
    near ("rising sweep: comes back falling, octaves from first to last third", slope (y, stretch, stretch), -slope (x, 0, stretch), 0.25);
    u.set ("feedback", 100).settle();
    y = u.run (x).l;
    near ("feedback 100 %: the second pass rises again, octaves", slope (y, 2 * stretch, stretch), slope (x, 0, stretch), 0.25);
    near ("and the third falls, octaves", slope (y, 3 * stretch, stretch), -slope (x, 0, stretch), 0.25);

    // Steady tones: the stretches are joined where the waves meet.
    u.set ("feedback", 0);
    double worst = 0, edge = 0;
    for (double hz : { 82.4, 110.0, 196.7, 440.0, 1318.5 }) for (double t : { 60.0, 137.0, 600.0 })
    {
        u.set ("time", t).settle();
        const auto s = u.run (sine ((int) (4 * fs), fs, hz, 0.2)).l;
        double lo = 1e9, hi = 0;
        const int period = (int) (fs / hz * std::ceil (hz / 80)), from = ms (1300); // whole waves; the first two stretches still reach back before the tone
        for (int i = from; i + 2 * period < (int) (4 * fs); i += period / 3) { const double e = rms (s, i, period); lo = std::min (lo, e); hi = std::max (hi, e); }
        worst = std::max (worst, db (hi / lo));
        edge = std::max (edge, clickiness (s, from, (int) (2.5 * fs), fs, hz, 0.2));
    }
    between ("steady tones, 82 Hz to 1.3 kHz, 60 to 600 ms: ripple, dB", worst, 0, 1);
    between ("steady tones: sharpest bend against the tone's own", edge, 0.9, 1.6);
    {
        u.set ("time", 200).settle();
        const auto s = u.run (noise ((int) (6 * fs), 0.2, 3)).l;
        double lo = 1e9, hi = 0;
        for (int i = (int) fs; i + 4800 < (int) (6 * fs); i += 480) { const double e = rms (s, i, 2400); lo = std::min (lo, e); hi = std::max (hi, e); }
        between ("noise: loudness in windows of 50 ms, range in dB", db (hi / lo), 0, 1.5);
    }
    u.set ("time", 600);

    // Auto Trigger: a plucked note 250 ms into a stretch; its attack comes back one Time later.
    u.defaults(); single (u).set ("autotrig", 1).settle();
    const int hit = ms (600 + 250);
    Signal n ((size_t) (hit + 2 * stretch));
    const auto note = pluck ((int) n.size() - hit, fs, 220, 0.4);
    for (size_t i = 0; i < note.size(); ++i) n[(size_t) hit + i] = note[i] * (float) std::exp (-(double) i / 4800);
    y = u.run (n).l;
    int end = 0; const double top = peak (y);
    for (int i = 0; i < (int) y.size(); ++i) if (std::abs (y[(size_t) i]) > 0.5 * top) end = i;
    near ("Auto Trigger: end of the turned note after the attack, ms", (end - hit) / 48.0, 600, 10);
    between ("Auto Trigger: the turned note grows, dB from 100 ms before its end", db (rms (y, end - 480, 480) / rms (y, end - 5280, 480)), 5, 40);
    {   // Without the switch the same note ends somewhere else.
        u.set ("autotrig", 0).settle();
        const auto z = u.run (n).l; int e = 0; const double p = peak (z);
        for (int i = 0; i < (int) z.size(); ++i) if (std::abs (z[(size_t) i]) > 0.5 * p) e = i;
        near ("without it the note ends 2 x (600 - 250) after the attack, ms", (e - hit) / 48.0, 700, 10);
    }

    // A new length waits for the next stretch.
    u.defaults(); single (u).settle();
    Signal l = pulse (ms (2000), 0.25, ms (100)), r = l;
    u.run (l.data(), r.data(), ms (300)); u.set ("time", 900); u.run (l.data() + ms (300), r.data() + ms (300), ms (1700));
    near ("length changed in the middle of a stretch: the click comes 2 x (600 - 100) later all the same, ms", centre (l, 0, (int) l.size()) / 48 - 100, 1000, 0.5);
    near ("1/4 at 150 bpm: click 100 ms into a stretch, ms", [] { Unit v ("delay.rewind"); v.tempo (150); single (v).set ("note", 10).settle(); const auto s = v.run (pulse (ms (1500), 0.25, ms (100))).l; return centre (s, 0, (int) s.size()) / 48 - 100; }(), 600, 0.1);

    // Mono and stereo, spread.
    u.defaults(); single (u).set ("time", 100).settle();
    auto o = u.run (noise (24000, 0.2, 3), Signal (24000));
    between ("Stereo: left sound on the right side", peak (o.r), 0, 0);
    u.set ("mode", 0).settle(); o = u.run (noise (24000, 0.2, 3), Signal (24000));
    yes ("Mono: both sides alike", o.l == o.r && peak (o.l) > 0.05);
    // Mod Depth 100 % at 1 Hz: 2 pi x 4 ms = 2.5 % of the reading speed.
    u.defaults(); single (u).set ("time", 5000).set ("moddepth", 100).set ("modrate", 1).settle();
    const auto s = u.run (sine ((int) (9 * fs), fs, 1000, 0.2)).l;
    const auto hz = track (s, (int) (6 * fs), (int) (2 * fs), fs, 1000, 960);
    near ("Mod Depth 100 at 1 Hz: highest pitch, cents", cents (*std::max_element (hz.begin(), hz.end()), 1000), 1200 * std::log2 (1 + 2 * kPi * 0.004), 4);
    near ("Mod Depth 100 at 1 Hz: lowest pitch, cents", cents (*std::min_element (hz.begin(), hz.end()), 1000), 1200 * std::log2 (1 - 2 * kPi * 0.004), 4);
    // Ducking in front.
    u.defaults(); single (u).set ("duckpre", 100).settle();
    const auto k = u.run (burst ((int) (2 * fs), fs, 1000, 0.25, ms (650), ms (400), 40)).l;
    between ("Duck Pre 100: turned loud note against the note, dB", db (peak (k) / 0.25), -200, -38);

    // A loop at 100 %: a phrase of 250 ms goes round, turned each time, for 28 s.
    for (bool hissing : { true, false })
    {
        u.defaults(); single (u).set ("feedback", 100).set ("time", 300).settle();
        auto in = burst ((int) (4 * fs), fs, 220, 0.2, 0, ms (250), 200);
        if (hissing) { const auto hiss = noise (ms (250), 0.2, 8); std::copy (hiss.begin(), hiss.end(), in.begin()); }
        const auto start = u.run (in).l;
        Pair last; for (int turn = 0; turn < 6; ++turn) last = u.quiet ((int) (4 * fs));
        between (std::string (hissing ? "noise" : "a tone") + ", 28 s at 100 %: loudness against the start, dB", db (rms (last.l, 0, (int) (3 * fs)) / rms (start, (int) fs, (int) (3 * fs))), -6, 0.5);
        between ("and its peak against the start, dB", db (peak (last.l) / peak (start, (int) fs)), -12, 1.5);
    }
}

void backhand()
{
    std::printf ("--- delay.backhand\n");
    Unit u ("delay.backhand");
    single (u).settle();
    const auto o = u.run (noise (ms (4300), 0.2, 6));
    // Where the louder side changes, from windows of 5 ms.
    std::vector<double> turns;
    bool right = false;
    for (int i = ms (620); i + 240 < ms (4300); i += 48)
    {
        const double a = rms (o.l, i, 240), b = rms (o.r, i, 240);
        if ((b > a) != right) { right = ! right; turns.push_back ((i + 120) / 48.0); }
    }
    between ("changes of side between 0.6 and 4.3 s", (double) turns.size(), 6, 6);
    double worst = 0;
    // The change lies in the middle of the overlap, 12 % of a stretch.
    // At the first one the left reader has just come to where the noise began, so it leaves at once.
    for (size_t k = 1; k < turns.size(); ++k) worst = std::max (worst, std::abs (turns[k] - (600.0 * (double) (k + 2) + 36)));
    between ("they come every 600 ms, largest error, ms", worst, 0, 5);
    near ("between them the other side is silent, dB", db (rms (o.r, ms (800), ms (300)) / rms (o.l, ms (800), ms (300))), -400, 10);

    const int stretch = ms (600);
    u.settle();
    const auto x = sweep (4 * stretch, stretch, 2, 0.2);
    const auto y = u.run (x);
    near ("rising sweeps: left falls, octaves", slope (y.l, stretch + 2000, stretch - 2000), -slope (x, 0, stretch), 0.35);
    near ("rising sweeps: right falls, octaves", slope (y.r, 2 * stretch + 4000, stretch - 4000), -slope (x, 0, stretch), 0.35);
    // Feedback goes to the other side and turns round.
    u.set ("feedback", 100).settle();
    const auto z = u.run (sweep (4 * stretch, stretch, 1, 0.2));
    near ("feedback: the second pass is on the right and rises, octaves", slope (z.r, 2 * stretch + 4000, stretch - 4000), slope (x, 0, stretch), 0.35);
    between ("and not on the left, dB", db (rms (z.l, ms (1300), ms (450)) / rms (z.r, ms (1300), ms (450))), -500, -60);
    {   // 28 s at 100 %: nothing grows.
        u.defaults(); single (u).set ("feedback", 100).set ("time", 300).settle();
        auto in = noise ((int) (4 * fs), 0.2, 8); std::fill (in.begin() + ms (250), in.end(), 0.0f);
        const auto start = u.run (in);
        Pair last; for (int k = 0; k < 6; ++k) last = u.quiet ((int) (4 * fs));
        between ("28 s at 100 %: peak against the start, dB", db (std::max (peak (last.l), peak (last.r)) / std::max (peak (start.l, (int) fs), peak (start.r, (int) fs))), -12, 0.5);
        between ("and something is left, dB", db (rms (last.l, 0, (int) (4 * fs)) / rms (start.l, (int) fs, (int) (3 * fs))), -6, 0.5);
        u.set ("time", 600);
    }
    u.set ("feedback", 0).set ("spread", 0).settle();
    const auto m = u.run (noise (ms (1500), 0.2, 6));
    yes ("Stereo Image 0: left equals right", m.l == m.r && peak (m.l) > 0.05);
    near ("1/4 at 150 bpm: click 100 ms into a stretch, ms", [] { Unit v ("delay.backhand"); v.tempo (150); single (v).set ("note", 10).settle(); const auto s = v.run (pulse (ms (1500), 0.25, ms (100))).l; return centre (s, 0, (int) s.size()) / 48 - 100; }(), 600, 0.1);
    for (double rate : { 44100.0, 96000.0 }) { Unit v ("delay.backhand", rate); single (v).settle(); const auto s = v.run (pulse ((int) (1.9 * rate), 0.25, (int) (0.1 * rate))).l; near ("click 100 ms into a stretch at " + std::to_string ((int) rate) + " Hz, ms", (centre (s, 0, (int) s.size()) / rate - 0.1) * 1000, 1000, 0.5); }
}
} // namespace

// With any argument only the numbers of the specification, without the general checks.
int main (int argc, char**)
{
    volley(); twin(); rewind(); backhand();
    if (argc > 1) return finish();
    fades ("delay.volley", [] (Unit& u) { single (u); });
    fades ("delay.twin", [] (Unit& u) { single (u).set ("mode", 1).set ("level2", 0); });
    ducksPost ("delay.twin", [] (Unit& u) { single (u).set ("time", 800); }, 800);
    ducksPost ("delay.rewind", [] (Unit& u) { single (u).set ("time", 800); }, 800);
    health ("delay.volley", { .centred = false });
    health ("delay.twin", { .centred = false });
    health ("delay.rewind");
    health ("delay.backhand", { .centred = false });
    return finish();
}
