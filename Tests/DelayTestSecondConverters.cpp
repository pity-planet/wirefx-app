// Blocks with a converter or a detector of their own: delay.rack83, courtesy and
// converter, against the numbers of the specification.
#include "DelayTestSecondTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;

void times()
{
    std::printf ("--- delay times\n");
    struct T { const char* id; double ms, tolerance; };
    for (const T& t : { T { "delay.rack83", 380, 0.1 }, T { "delay.courtesy", 440, 0.05 }, T { "delay.converter", 400, 0.1 } })
    {
        const std::string id = t.id;
        const auto plain = [&] (Unit& u) { single (u).set ("time", t.ms).maybe ("tone", 20000); };
        for (double rate : { 44100.0, 48000.0, 96000.0 }) near (id + ": energy centre of the repeat at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs (id, t.ms, 120, plain, rate), t.ms, t.tolerance);
        near (id + ": 1/4 at 150 bpm, ms", firstRepeatMs (id, 400, 150, [&] (Unit& u) { plain (u); u.set ("note", 10); }), 400, 0.1);
        for (double ms : { 1.0, 5.0 }) // the ends of the dial, where the parts of the chain hardly fit in
        {
            Unit u (id); plain (u); u.set ("time", ms).settle();
            const auto y = u.run (pulse (4800, 0.25, 2400)).l;
            near (id + ": Time " + std::to_string ((int) ms) + " ms, ms", (centre (y, 2380, 2400) - 2400) * 1000 / fs, ms, 0.1);
        }
    }
}

void rack83()
{
    std::printf ("--- delay.rack83\n");
    // Response of the repeat from a pulse; the rounding is far below at this level.
    const auto edge = [] (bool slow, double rate)
    {
        Unit u ("delay.rack83", rate);
        single (u).set ("time", 100).set ("x2", slow ? 1 : 0).settle();
        const int n = (int) (0.4 * rate), from = (int) ((slow ? 0.19 : 0.09) * rate);
        const auto h = u.run (pulse (n, 0.5)).l;
        const auto at = [&] (double f) { return response (h, from, (int) (0.02 * rate), rate, f) - db (0.5); };
        double lo = slow ? 4000 : 9000, hi = std::min (0.499 * rate, slow ? 12000.0 : 21900.0);
        const double flat = at (1000);
        for (int i = 0; i < 40; ++i) { const double m = 0.5 * (lo + hi); (at (m) - flat > -3.0103 ? lo : hi) = m; }
        return lo;
    };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        near ("bandwidth of the repeat at " + std::to_string ((int) rate) + " Hz, Hz", edge (false, rate), 17000, 0.05 * 17000);
        near ("bandwidth with Time x2, Hz", edge (true, rate), 8000, 0.05 * 8000);
    }
    near ("Time x2 at 380 ms, ms", firstRepeatMs ("delay.rack83", 760, 120, [] (Unit& u) { single (u).set ("x2", 1).set ("time", 380); }), 760, 0.1);
    {
        Unit u ("delay.rack83"); single (u).set ("time", 100).settle();
        const auto y = u.run (sine (72000, fs, 100, 0.25)).l;
        near ("gain of the repeat at 100 Hz, dB", level (y, 24000, 48000, fs, 100) - db (0.25), 0, 0.05);
    }

    // Distortion: everything but the tone, 1 kHz at -6 dBFS.
    Unit u ("delay.rack83");
    single (u).set ("time", 100).settle();
    auto y = u.run (sine (96000, fs, 1000, 0.5)).l;
    const auto rest = [&] (const Signal& s, double hz)
    {
        const int from = 24000, n = 48000;
        const Complex a = tone (s, from, n, fs, hz);
        double sum = 0;
        for (int i = from; i < from + n; ++i) sum += std::pow (s[(size_t) i] - std::imag (a * std::polar (1.0, 2 * kPi * hz * i / fs)), 2);
        return std::sqrt (sum / n);
    };
    between ("1 kHz at -6 dBFS: distortion and noise, %", 100 * rest (y, 1000) / rms (y, 24000, 48000), 0.005, 0.05);
    // Twelve bits: 4096 steps up to 12 dB above full scale after a 2:1 compressor. Uniform rounding
    // noise at -6 dBFS is 2 x 2 / 4096 / sqrt 12 x sqrt 0.5; the de-emphasis takes some of it away.
    between ("against twelve bits without emphasis, dB", db (rest (y, 1000) / (4.0 / 4096 / std::sqrt (12.0) * std::sqrt (0.5))), -7, -1);

    // Hiss follows the signal: a high-pass at 5 kHz leaves nothing of 100 Hz.
    const auto hiss = [&] (double amp)
    {
        u.settle();
        const auto s = u.run (sine (72000, fs, 100, amp)).l;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0, e = 0; Signal high (s.size());
        for (int round = 0; round < 2; ++round)
        {
            const auto& src = round == 0 ? s : high;
            const double w = 2 * kPi * 5000 / fs, c = std::cos (w), al = std::sin (w) / 1.414, a0 = 1 + al;
            x1 = x2 = y1 = y2 = 0;
            Signal out (s.size());
            for (size_t i = 0; i < s.size(); ++i)
            {
                const double x = src[i], v = ((1 + c) / 2 * (x - 2 * x1 + x2) + 2 * c * y1 - (1 - al) * y2) / a0;
                x2 = x1; x1 = x; y2 = y1; y1 = v; out[i] = (float) v;
            }
            high = out;
        }
        e = rms (high, 24000, 48000);
        return db (e);
    };
    const double loud = hiss (0.25), soft = hiss (0.25e-3), none = hiss (0.0);
    between ("no input: noise, dBFS", none, -500, -90);
    between ("100 Hz at -12 dBFS: hiss above 5 kHz against silence, dB", loud - none, 15, 500);
    // 2:1: 60 dB less signal, 30 dB less hiss.
    near ("hiss at -72 dBFS against hiss at -12 dBFS, dB", soft - loud, -30, 4);

    // Triangle on the clock. For a delay much shorter than the swing, the time runs
    // straight up and down: the pitch stands at two values. 25 % at 1 Hz of 20 ms.
    u.set ("time", 20).set ("moddepth", 100).set ("modrate", 1).settle();
    y = u.run (sine ((int) (4 * fs), fs, 1000, 0.25)).l;
    auto hz = track (y, (int) fs, (int) (3 * fs), fs, 1000, 480);
    std::sort (hz.begin(), hz.end());
    // Clock ratio over one delay: 1 +/- (4 x 1 Hz x 0.25) x 20 ms = +/- 2 %, divided by the clock itself (0.75 to 1.25).
    const auto part = [&] (double p) { return cents (hz[(size_t) (p * (double) (hz.size() - 1))], 1000); };
    between ("triangle: pitch at the lower quarter, cents", part (0.25), 1200 * std::log2 (1 - 0.02 / 0.75), 1200 * std::log2 (1 - 0.02 / 1.25));
    between ("triangle: pitch at the upper quarter, cents", part (0.75), 1200 * std::log2 (1 + 0.02 / 1.25), 1200 * std::log2 (1 + 0.02 / 0.75));
    int between0 = 0;
    for (double f : hz) if (std::abs (cents (f, 1000)) < 18) ++between0;
    between ("triangle: share of the time between the two pitches (a sine spends 40 % there)", (double) between0 / (double) hz.size(), 0, 0.12);

    // Comb with inverted feedback: 10 ms, -50 %.
    u.defaults(); single (u).set ("time", 10).set ("feedback", 50).set ("fbphase", 1).settle();
    const auto h = u.run (pulse (24000, 0.25)).l;
    for (double want : { 50.0, 150.0, 250.0 })
    {
        double best = 0, top = -500;
        for (double f = want - 20; f <= want + 20; f += 0.1) if (const double g = response (h, 0, 24000, fs, f); g > top) { top = g; best = f; }
        near ("feedback -50 %, 10 ms: peak near " + std::to_string ((int) want) + " Hz, Hz", best, want, 0.01 * want);
    }
    near ("height of the comb, dB", response (h, 0, 24000, fs, 150) - response (h, 0, 24000, fs, 100), db (1.5 / 0.5), 0.3);
    {
        Unit a ("delay.rack83"), b ("delay.rack83");
        single (a).settle(); single (b).set ("phase", 1).settle();
        const auto x = noise (48000, 0.2, 4);
        const auto p = a.run (x).l, q = b.run (x).l;
        double worst = 0; for (size_t i = 0; i < p.size(); ++i) worst = std::max (worst, (double) std::abs (p[i] + q[i]));
        between ("Delay Phase Invert: sum with the normal repeats", worst, 0, 1.0e-6);
    }

    // The time moves: stored sound bends for one pass, by the ratio of both times.
    u.defaults(); single (u).set ("time", 400).settle();
    Signal l = sine ((int) (3 * fs), fs, 500, 0.25), r = l;
    u.run (l.data(), r.data(), (int) fs);
    u.set ("time", 300);
    u.run (l.data() + (int) fs, r.data() + (int) fs, (int) (2 * fs));
    near ("400 to 300 ms: pitch of what was stored, cents", cents (pitch (l, (int) (1.18 * fs), 4000, fs, 660), 500), 1200 * std::log2 (4.0 / 3.0), 12);
    near ("400 to 300 ms: pitch afterwards, cents", cents (pitch (l, (int) (1.7 * fs), 24000, fs, 500), 500), 0, 0.5);

    // The filter switch darkens the second repeat, not the first.
    u.defaults(); single (u).set ("time", 100).set ("feedback", 100).set ("filter", 1).settle();
    const auto d = u.run (pulse (19200, 0.5)).l;
    near ("Filter on: repeat 1 at 5 kHz, dB", response (d, 4500, 3000, fs, 5000) - db (0.5), 0, 0.15);
    near ("Filter on: repeat 2 at 5 kHz, dB", response (d, 9300, 3000, fs, 5000) - db (0.5), -3.01, 0.25);

    // Holds at 100 %: what passes both filters stays.
    u.defaults(); single (u).set ("feedback", 100).settle();
    const auto start = u.run (burst ((int) (2 * fs), fs, 1000, 0.25, 0, 14000, 400)).l;
    Pair last; for (int s = 0; s < 28; ++s) last = u.quiet ((int) fs);
    near ("30 s at 100 % feedback, dB", db (rms (last.l, 0, 36480) / rms (start, 18240, 36480)), 0, 0.3);

    // Ducking in front: no attack slips through.
    u.defaults(); single (u).set ("duckpre", 100).settle();
    const auto k = u.run (burst (48000, fs, 1000, 0.25, 0, 9600, 40)).l;
    between ("Duck Pre 100: repeat of a loud note, dB against the note", db (peak (k, 18000, 12000) / 0.25), -200, -39);
}

void courtesy()
{
    std::printf ("--- delay.courtesy\n");
    {
        Unit u ("delay.courtesy", 96000);
        single (u).set ("time", 100).set ("ducking", 0).settle();
        const auto h = u.run (pulse (24000, 0.25)).l;
        double lo = 100, hi = -100;
        for (double f : { 20.0, 100.0, 1000.0, 10000.0, 20000.0 }) { const double g = response (h, 9000, 3000, 96000, f) - db (0.25); lo = std::min (lo, g); hi = std::max (hi, g); }
        between ("20 Hz to 20 kHz at 96 kHz: lowest gain, dB", lo, -0.5, 0.001);
        between ("20 Hz to 20 kHz at 96 kHz: highest gain, dB", hi, -0.5, 0.001);
    }
    // Repeats of an earlier passage under a new one; the dry sound is left out by the mix.
    const auto play = [] (double amp, double stop, int type, double release)
    {
        Unit u ("delay.courtesy");
        single (u).set ("time", 1000).set ("threshold", -34).set ("ducking", 18).set ("release", release).set ("type", type);
        // The echo carries 1 kHz of a known height, whatever the input does later.
        // It has two seconds to come back up from the passage itself.
        const int n = (int) (5 * fs);
        auto x = burst (n, fs, 1000, 0.25, 0, (int) (0.99 * fs), 100);
        const auto more = burst (n, fs, 200, amp, (int) (3.2 * fs), (int) ((stop - 3.2) * fs), 48);
        for (size_t i = 0; i < x.size(); ++i) x[i] += more[i];
        u.set ("feedback", 100).settle(); // the passage comes round again and again
        return u.run (x).l;
    };
    const double loud = fromDb (-24), soft = fromDb (-40);
    const auto at = [] (const Signal& s, double t) { return level (s, (int) (t * fs) - 480, 960, fs, 1000) - db (0.25); };
    auto y = play (loud, 3.7, 0, 300);
    near ("Duck: input 10 dB above the threshold, repeats, dB", at (y, 3.55), -18, 1);
    // 63 % of 18 dB: -6.6 dB after 300 ms; the detector holds for up to 20 ms.
    double back = 0;
    y = play (loud, 3.5, 0, 300);
    for (double t = 3.5; t < 3.97; t += 0.002) if (at (y, t) > -18 * std::exp (-1.0)) { back = t - 3.5; break; }
    near ("Duck: 63 % of the way back after the input has stopped, ms", 1000 * back, 300, 30);
    y = play (loud, 3.7, 0, 300);
    double down = 0;
    for (double t = 3.2; t < 3.5; t += 0.001) if (level (y, (int) (t * fs) - 120, 240, fs, 1000) - db (0.25) < -18 * (1 - std::exp (-1.0))) { down = t - 3.2; break; }
    near ("Duck: attack, 63 % of the way down, ms", 1000 * down, 15, 4);
    near ("Duck: input 6 dB below the threshold, repeats, dB", at (play (soft, 3.7, 0, 300), 3.55), 0, 0.5);
    near ("Gate: input silent, repeats, dB", at (play (0, 3.7, 1, 300), 3.55), -18, 1);
    near ("Gate: while the input is loud, dB", at (play (loud, 3.7, 1, 300), 3.55), 0, 0.5);

    Unit u ("delay.courtesy");
    single (u).set ("time", 100).set ("ducking", 0).set ("feedback", 100).set ("highcut", 1000).settle();
    const auto h = u.run (pulse (19200, 0.5)).l;
    near ("Feedback High Cut 1 kHz: repeat 1 at 1 kHz, dB", response (h, 4700, 4000, fs, 1000) - db (0.5), 0, 0.1);
    near ("Feedback High Cut 1 kHz: repeat 2 at 1 kHz, dB", response (h, 9500, 4000, fs, 1000) - db (0.5), -3.01, 0.5);
    u.set ("highcut", 20000).set ("lowcut", 800).settle();
    const auto g = u.run (pulse (19200, 0.5)).l;
    near ("Feedback Low Cut 800 Hz: repeat 2 at 800 Hz, dB", response (g, 9500, 4000, fs, 800) - db (0.5), -3.01, 0.5);
    u.set ("lowcut", 20).set ("feedback", 50).set ("invert", 1).settle();
    const auto v = u.run (pulse (19200, 0.5)).l;
    near ("Feedback Phase Invert: repeats 1, 2, 3 against the input", v[4800] / 0.5 * 100 + v[9600] / 0.5 * 10 + v[14400] / 0.5, 100 - 5 + 0.25, 1.0e-3);
    u.set ("invert", 0).set ("scale", 50).settle();
    const auto two = u.run (pulse (14400, 0.1));
    near ("Time Scale 50 %: right repeat, ms", centre (two.r, 0, 3600) / 48, 50, 0.05);
}

void converter()
{
    std::printf ("--- delay.converter\n");
    // Signal to noise of rounding to N bits: 6.02 N + 1.76 dB.
    for (double bits : { 6.0, 8.0, 12.0 })
    {
        Unit u ("delay.converter");
        single (u).set ("time", 100).set ("tone", 20000).set ("rate", 48000).set ("bits", bits).settle();
        const auto y = u.run (sine (96000, fs, 997, 1.0)).l;
        const Complex a = tone (y, 24000, 48000, fs, 997);
        double sum = 0;
        for (int i = 24000; i < 72000; ++i) sum += std::pow (y[(size_t) i] - std::imag (a * std::polar (1.0, 2 * kPi * 997 * i / fs)), 2);
        near (std::to_string ((int) bits) + " bits, 997 Hz at 0 dBFS: signal to noise, dB", db (std::abs (a) / std::sqrt (2.0) / std::sqrt (sum / 48000)), 6.0206 * bits + 1.76, 1);
    }
    // Images: a hold of 1/12 ms puts fs - f at sinc (11/12) / sinc (1/12) = 1/11.
    Unit u ("delay.converter");
    single (u).set ("time", 100).set ("tone", 20000).set ("bits", 24).set ("rate", 12000).settle();
    const auto y = u.run (sine (96000, fs, 1000, 0.25)).l;
    near ("rate 12 kHz, 1 kHz: mirror line, Hz", pitch (y, 24000, 48000, fs, 10995), 11000, 11);
    near ("the mirror against the tone, dB", level (y, 24000, 48000, fs, 11000) - level (y, 24000, 48000, fs, 1000), db (1.0 / 11), 0.2);
    near ("the next one at 13 kHz, dB", level (y, 24000, 48000, fs, 13000) - level (y, 24000, 48000, fs, 1000), db (1.0 / 13), 0.2);
    near ("the tone itself, dB", level (y, 24000, 48000, fs, 1000) - db (0.25), db (std::sin (kPi / 12) / (kPi / 12)), 0.05);
    // The images end at half the host's rate: 35 and 37 kHz would come back at 13 and 11, 47 and 49 at 1; a rate that does not divide shows what folds.
    u.set ("rate", 11000).settle();
    const auto z = u.run (sine (96000, fs, 1000, 0.25)).l;
    double folded = -300;
    for (int k = 3; k < 9; ++k) for (int side : { -1, 1 }) { const double f = k * 11000.0 + side * 1000.0, g = std::abs (f - 48000.0 * std::round (f / 48000.0)); if (std::fmod (g + 1000, 11000) > 1 && std::fmod (g + 10000, 11000) > 1) folded = std::max (folded, level (z, 24000, 48000, fs, g)); }
    between ("rate 11 kHz: what folds at the host's rate, dB against the tone", folded - level (z, 24000, 48000, fs, 1000), -300, -80);
    // Without a filter in front, 7 kHz at a rate of 12 kHz comes back at 5 kHz.
    u.set ("rate", 12000).settle();
    const auto w = u.run (sine (96000, fs, 7000, 0.25)).l;
    near ("rate 12 kHz, 7 kHz in: 5 kHz out, dB", level (w, 24000, 48000, fs, 5000) - db (0.25), db (std::sin (kPi * 5 / 12) / (kPi * 5 / 12)), 0.3);

    // Neutral: the same as the clear line.
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        Unit a ("delay.converter", rate), b ("delay.clear", rate);
        a.defaults().set ("bits", 24).set ("rate", 48000).set ("tone", 20000).set ("time", 100).set ("feedback", 70).set ("mix", 50).settle();
        b.defaults().set ("time", 100).set ("feedback", 70).set ("mix", 50).settle();
        const auto x = noise ((int) rate, 0.25, 9);
        const auto p = a.run (x).l, q = b.run (x).l;
        double worst = 0; for (size_t i = 0; i < p.size(); ++i) worst = std::max (worst, (double) std::abs (p[i] - q[i]));
        between ("24 bits, 48 kHz, tone open against delay.clear at " + std::to_string ((int) rate) + " Hz, dBFS", db (worst), -300, -100);
    }
    // The noise grows with every pass.
    u.defaults(); single (u).set ("time", 100).set ("tone", 20000).set ("rate", 48000).set ("bits", 8).set ("feedback", 70).settle();
    const auto n = u.run (burst (48000, fs, 997, 0.5, 0, 4300, 300)).l;
    const auto noiseOf = [&] (int k)
    {
        const int from = 4800 * k + 600, len = 3000;
        const Complex a = tone (n, from, len, fs, 997);
        double sum = 0, own = 0;
        for (int i = from; i < from + len; ++i) { const double s = std::imag (a * std::polar (1.0, 2 * kPi * 997 * i / fs)); sum += std::pow (n[(size_t) i] - s, 2); own += s * s; }
        return 10 * std::log10 (sum / own);
    };
    between ("8 bits, 70 %: noise of repeat 4 against repeat 1, relative to each, dB", noiseOf (4) - noiseOf (1), 3, 20);
    // Headroom moves the ceiling.
    for (double head : { -12.0, 0.0, 12.0 })
    {
        u.defaults(); single (u).set ("time", 100).set ("tone", 20000).set ("rate", 48000).set ("bits", 16).set ("headroom", head).settle();
        near ("Headroom " + std::to_string ((int) head) + " dB: ceiling, dBFS", db (peak (u.run (sine (24000, fs, 100, 6.0)).l)), head, 0.05);
    }
    // A trail at four bits ends; plain rounding would keep it at one step for ever.
    u.defaults(); single (u).set ("bits", 4).set ("feedback", 90).set ("time", 100).settle();
    u.run (burst (24000, fs, 220, 0.5, 0, 9600, 100));
    Pair last; for (int s = 0; s < 8; ++s) last = u.quiet ((int) fs);
    between ("4 bits, 90 %: 8 s later, dBFS", db (peak (last.l)), -500, -100);
    // Time moves: one pass bends.
    u.defaults(); single (u).set ("time", 400).set ("tone", 20000).settle();
    Signal l = sine ((int) (2 * fs), fs, 500, 0.25), r = l;
    u.run (l.data(), r.data(), (int) fs); u.set ("time", 200); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) fs);
    near ("400 to 200 ms: pitch of what was stored, cents", cents (pitch (l, (int) (1.16 * fs), 2400, fs, 990), 500), 1200, 25);
}
} // namespace

// With any argument only the numbers of the specification, without the general checks.
int main (int argc, char**)
{
    times(); rack83(); courtesy(); converter();
    if (argc > 1) return finish();
    fades ("delay.courtesy", [] (Unit& u) { single (u).set ("ducking", 0); });
    ducksPost ("delay.rack83", [] (Unit& u) { single (u).set ("time", 800); }, 800);
    health ("delay.rack83", { .rough = { "time", "note" } }); // the clock follows the time
    health ("delay.courtesy");
    health ("delay.converter", { .steady = [] (Unit& u) { single (u).set ("rate", 16000); }, .rough = { "time", "note", "bits", "rate" } });
    return finish();
}
