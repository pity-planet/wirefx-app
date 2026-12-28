// Trails and movement: delay.aura, gyre, reverie and room, against the numbers of the
// specification.
#include "DelayTestSecondTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
int ms (double t) { return (int) std::lround (0.001 * t * fs); }
double both (const Pair& o, int from, int n) { return std::sqrt (0.5 * (std::pow (rms (o.l, from, n), 2) + std::pow (rms (o.r, from, n), 2))); }

// Time to fall by 60 dB, from the straight line through the loudness between two depths.
double rt60 (const Pair& o, int from, double top, double bottom)
{
    const int step = 2400;
    const double start = db (both (o, from, step));
    double n = 0, st = 0, sd = 0, stt = 0, std = 0;
    for (int i = from; i + step < (int) o.l.size(); i += step / 4)
    {
        const double d = db (both (o, i, step)) - start, at = i / fs;
        if (d < -bottom) break;
        if (d <= -top) { n += 1; st += at; sd += d; stt += at * at; std += at * d; }
    }
    return n < 4 ? std::nan ("") : -60 / ((n * std - st * sd) / (n * stt - st * st));
}
// Tones close together: a single one would show the beating of the hall's own tones.
Signal cluster (int n, double hz, double amp, int length)
{
    Signal s ((size_t) n);
    for (int k = -4; k <= 4; ++k) { const auto one = burst (n, fs, hz * (1 + 0.031 * k), amp / 3, 0, length, ms (10)); for (size_t i = 0; i < s.size(); ++i) s[i] += one[i]; }
    return s;
}
double centroid (const Signal& s, int from, int n) // of the energy between 100 Hz and 8 kHz, in Hz, from third octaves
{
    double sum = 0, weight = 0;
    for (double f = 100; f < 8000; f *= std::exp2 (1.0 / 12)) { const double e = std::pow (std::abs (tone (s, from, n, fs, f)), 2) * f; sum += e * std::log2 (f); weight += e; }
    return std::exp2 (sum / weight);
}
Signal string (int n, double hz, double amp) // a rich plucked note of 200 ms
{
    Signal s ((size_t) n);
    for (int i = 0; i < std::min (n, ms (300)); ++i)
        for (int k = 1; k * hz < 9000; ++k) s[(size_t) i] += (float) (amp * 0.6 / k * std::sin (2 * kPi * k * hz * i / fs) * std::exp (-i / 4800.0) * std::min ({ 1.0, i / 48.0, (ms (300) - i) / 480.0 }));
    return s;
}

void aura()
{
    std::printf ("--- delay.aura\n");
    Unit u ("delay.aura");
    // Decay 0.4 x 20^(Feedback / 100) s.
    for (double fb : { 0.0, 50.0, 100.0 })
    {
        const double want = 0.4 * std::pow (20.0, fb / 100);
        for (double spread : { 0.0, 50.0, 100.0 })
        {
            u.defaults().set ("direct", 0).set ("effect", 100).set ("feedback", fb).set ("spreadtime", spread).settle();
            auto x = noise ((int) ((0.5 + want * 1.1) * fs), 0.2, 5); std::fill (x.begin() + ms (400), x.end(), 0.0f);
            near ("Feedback " + std::to_string ((int) fb) + ", Spread Time " + std::to_string ((int) spread) + ": -60 dB after, s", rt60 (u.run (x), ms (420), 5, 45), want, 0.2 * want);
        }
    }
    near ("tailSeconds(), s", u.fx().tailSeconds(), 8.1, 0.3);

    // Hold: nothing gets lost, nothing gets in.
    u.defaults().set ("direct", 0).set ("effect", 100).set ("feedback", 100).settle();
    u.run (string ((int) fs, 220, 0.4));
    u.set ("trigger", 1); u.quiet (ms (300));
    const auto a = u.quiet ((int) fs);
    Pair b;
    for (int s = 0; s < 58; ++s) { b = u.run (noise ((int) fs, 0.5, (uint32_t) s + 1)); if (s == 18) near ("Hold: level after 20 s of noise going in, dB", db (both (b, 0, 48000) / both (a, 0, 48000)), 0, 1); }
    near ("Hold: level after 60 s, dB", db (both (b, 0, 48000) / both (a, 0, 48000)), 0, 0.5);
    {
        Unit v ("delay.aura");
        Pair o[2];
        for (int k = 0; k < 2; ++k)
        {
            v.defaults().set ("direct", 0).settle(); v.run (string ((int) fs, 220, 0.4)); v.set ("trigger", 1); v.quiet (ms (300));
            o[k] = k == 0 ? v.quiet ((int) fs) : v.run (noise ((int) fs, 0.5, 2));
        }
        yes ("Hold: the input has no influence at all", o[0].l == o[1].l && o[0].r == o[1].r);
        near ("tailSeconds() while held", v.fx().tailSeconds(), 30, 0);
    }
    // Touch: the trail of the same note, soft and hard.
    const auto colour = [&] (double level, double touch) { u.defaults().set ("direct", 0).set ("touch", touch).settle(); return centroid (u.run (string ((int) (1.5 * fs), 196, fromDb (level))).l, ms (320), ms (800)); };
    const double soft = colour (-30, 60), hard = colour (-10, 60);
    between ("spectral centre of the trail, hard against soft, octaves", std::log2 (hard / soft), 1.0 / 3, 4);
    near ("with Touch at 0, octaves", std::log2 (colour (-10, 0) / colour (-30, 0)), 0, 0.02);
    {
        const auto width = [&] (double level) { u.defaults().set ("direct", 0).set ("touch", 100).settle(); const auto o = u.run (string ((int) (1.5 * fs), 196, fromDb (level))); double m = 0, s = 0; for (int i = ms (320); i < ms (1100); ++i) { m += std::pow (o.l[(size_t) i] + o.r[(size_t) i], 2); s += std::pow (o.l[(size_t) i] - o.r[(size_t) i], 2); } return 10 * std::log10 (s / m); };
        between ("the picture gets wider when hard: side against middle, dB more", width (-10) - width (-30), 3, 30);
    }
    // A steady tone builds up in the trail. It must not break up.
    for (double fb : { 45.0, 100.0 })
    {
        double worst = -300;
        for (double hz : { 110.0, 233.0, 440.0 })
        {
            u.defaults().set ("direct", 0).set ("feedback", fb).settle();
            const auto y = u.run (sine ((int) (9 * fs), fs, hz, 0.25)).l;
            worst = std::max (worst, level (y, (int) (7 * fs), 72000, fs, 3 * hz) - level (y, (int) (7 * fs), 72000, fs, hz));
        }
        between ("steady tone of -12 dBFS, Feedback " + std::to_string ((int) fb) + ": third harmonic, dB", worst, -300, -50);
    }
    // Modes.
    const auto x = sine ((int) fs, fs, 440, 0.2);
    u.defaults().set ("mode", 1).settle();
    auto o = u.run (x);
    double off = 0; for (int i = ms (50); i < (int) fs; ++i) off = std::max (off, (double) std::abs (o.l[(size_t) i] - x[(size_t) i]));
    between ("Direct / Effect: left is the dry sound, largest difference", off, 0, 1.0e-6);
    between ("Direct / Effect: before the first arrival nothing on the right, dBFS", db (peak (o.r, 0, ms (10))), -500, -60);
    between ("Direct / Effect: the trail is there, dBFS", db (rms (o.r, ms (500), ms (400))), -40, 0);
    u.set ("mode", 0).settle(); o = u.run (x);
    yes ("Mono: both sides alike", o.l == o.r);
    u.set ("mode", 2).settle(); o = u.run (x);
    yes ("Stereo: they differ", o.l != o.r);
    // Tone: 12 dB at the ends.
    const auto high = [&] (double t, double hz) { u.defaults().set ("direct", 0).set ("touch", 0).set ("tone", t).settle(); return db (rms (u.run (sine ((int) fs, fs, hz, 0.1)).l, ms (500), ms (450))); };
    const auto tilt = [] (double hz) { return 2 * db (std::abs (Complex (900, 3.981 * hz) / Complex (3.981 * 900, hz))); }; // (g s + w) / (s + g w), +12 dB against -12 dB
    for (double hz : { 100.0, 900.0, 4000.0 }) near ("Tone +50 against -50 at " + std::to_string ((int) hz) + " Hz, dB", high (50, hz) - high (-50, hz), tilt (hz), 0.5);
}

// Turns per second, from the loudness of one side: the swing of a high tone as it passes.
double turning (const Signal& s, int from, int n)
{
    // Loudness in dB in steps of 1 ms without its trend, then the strongest line between 0.5 and 20 Hz.
    std::vector<double> e;
    for (int i = from; i + 480 <= from + n; i += 48) e.push_back (db (rms (s, i, 480)));
    const double half = 0.5 * ((double) e.size() - 1);
    double mean = 0, lean = 0, square = 0;
    for (size_t i = 0; i < e.size(); ++i) { mean += e[i] / (double) e.size(); lean += e[i] * ((double) i - half); square += std::pow ((double) i - half, 2); }
    for (size_t i = 0; i < e.size(); ++i) e[i] -= mean + lean / square * ((double) i - half);
    double best = 0, top = -1;
    for (double f = 0.5; f < 20; f += 0.01)
    {
        Complex c = 0; for (size_t i = 0; i < e.size(); ++i) c += (0.5 - 0.5 * std::cos (2 * kPi * (double) i / (double) e.size())) * e[i] * std::polar (1.0, -2 * kPi * f * (double) i / 1000);
        if (std::abs (c) > top) { top = std::abs (c); best = f; }
    }
    return best;
}

void gyre()
{
    std::printf ("--- delay.gyre\n");
    Unit u ("delay.gyre");
    const auto x = noise ((int) (8 * fs), 0.1, 4);
    const auto play = [&] (double from, double to, const Signal& in) // Trigger on from `from` to `to` seconds
    {
        u.settle();
        Signal l = in, r = in;
        const int a = (int) (from * fs), b = (int) (to * fs), n = (int) in.size();
        u.set ("trigger", 0); u.run (l.data(), r.data(), a);
        u.set ("trigger", 1); u.run (l.data() + a, r.data() + a, b - a);
        u.set ("trigger", 0); u.run (l.data() + b, r.data() + b, n - b);
        return Pair { l, r };
    };
    u.set ("effect", 100);
    auto o = play (1, 4.5, x);
    yes ("Trigger off: output equals input", std::equal (x.begin(), x.begin() + (int) fs, o.l.begin()));
    near ("top speed, turns per second", turning (o.l, (int) (3.0 * fs), (int) (1.45 * fs)), 9, 0.3);

    // The speed around Rise Time: loudness of the left side turns with the phase, so count its peaks.
    // v(t) = 0.3 x 30^(t / T') with 90 % of 9 Hz at 1.5 s; turns up to t: integral of v.
    {
        u.set ("rise", 4000).set ("top", 5); // slow enough to follow
        const auto y = play (0.0, 7.9, x);
        const double k = std::log (0.9 * 5 / 0.3);
        // Near 4 s the speed is 4.5 turns per second.
        near ("Rise 4 s, top 5: speed around 4 s, turns per second", turning (y.l, (int) (3.6 * fs), (int) (0.8 * fs)), 4.5, 0.45);
        near ("the same around 3 s", turning (y.l, (int) (2.6 * fs), (int) (0.8 * fs)), 0.3 * std::exp (k * 0.75), 0.4);
        near ("and at the top", turning (y.l, (int) (5 * fs), (int) (2.5 * fs)), 5, 0.1);
        u.set ("rise", 1500).set ("top", 9);
    }
    // Fall: gone after Fall Time, spinning slower on the way.
    int last = 0;
    for (int i = (int) (4.5 * fs); i < (int) (8 * fs); ++i) if (o.l[(size_t) i] != x[(size_t) i] || o.r[(size_t) i] != x[(size_t) i]) last = i;
    near ("Fall 1200 ms: the input passes untouched again after, ms", last / 48.0 - 4500, 1200, 120);
    {
        // The pitch falls by an octave towards the end: a tone, only the effect.
        u.set ("fall", 3000).set ("top", 2).set ("rise", 100);
        const auto y = play (0.5, 2.0, sine ((int) (6 * fs), fs, 2000, 0.1));
        const auto early = track (y.l, (int) (2.05 * fs), (int) (0.4 * fs), fs, 1900, 480), late = track (y.l, (int) (4.5 * fs), (int) (0.4 * fs), fs, 1150, 480);
        const auto middle = [] (std::vector<double> v) { std::sort (v.begin(), v.end()); return v[v.size() / 2]; };
        near ("falling pitch: half a semitone per 125 ms at 3 s; after 0.25 s, cents", cents (middle (early), 2000), -100, 130);
        near ("after 2.7 s, cents", cents (middle (late), 2000), -1080, 150);
        u.set ("fall", 1200).set ("top", 9).set ("rise", 1500);
    }
    // Fade: 40 dB after Fade Time, speed as before. What the effect adds is the output minus the input.
    u.set ("mode", 1).set ("fade", 1500);
    o = play (0.5, 4.0, x);
    Signal d (x.size()); for (size_t i = 0; i < x.size(); ++i) d[i] = o.l[i] - x[i];
    const auto part = [&] (double t) { return db (rms (d, (int) (t * fs) - 2667, 5333)); }; // one turn
    near ("Fade 1500 ms: effect after 1.5 s against the start, dB", part (5.5) - part (3.9), -40, 4);
    near ("half way, dB", part (4.75) - part (3.9), -20, 3);
    near ("speed while it fades, turns per second", turning (d, (int) (4.05 * fs), (int) (0.8 * fs)), 9, 0.5);
    yes ("and in the end the input passes untouched", std::equal (x.begin() + (int) (7 * fs), x.end(), o.l.begin() + (int) (7 * fs)));
    // 1 to 12 ms: a click sent when the effect stands still would tell; the first echo of clicks over a slow turn.
    u.defaults().set ("effect", 100).set ("top", 2).set ("rise", 10000).set ("trigger", 1).settle();
    Signal clicks ((size_t) (3.4 * fs)); for (size_t i = 0; i < clicks.size(); i += 4800) clicks[i] = 0.5f;
    const auto y = u.run (clicks);
    double lo = 1e9, hi = 0;
    for (size_t i = 9600; i + 4800 < clicks.size(); i += 4800)
    {
        int at = 0; double top = 0;
        for (int k = 30; k < 700; ++k) if (std::abs (y.l[i + (size_t) k]) > top) { top = std::abs (y.l[i + (size_t) k]); at = k; }
        lo = std::min (lo, at / 48.0); hi = std::max (hi, at / 48.0);
    }
    between ("shortest line, ms", lo, 0.9, 1.6); between ("longest line, ms", hi, 11, 12.3);
}

void reverie()
{
    std::printf ("--- delay.reverie\n");
    Unit u ("delay.reverie");
    const auto x = noise ((int) fs, 0.2, 5);
    u.settle(); const auto off = u.run (x);
    yes ("Trigger off: output equals input", off.l == x && off.r == x);
    const auto chord = [] (int n) { Signal s ((size_t) n); for (double hz : { 130.8, 164.8, 196.0, 261.6 }) for (int i = 0; i < n; ++i) s[(size_t) i] += (float) (0.06 * std::sin (2 * kPi * hz * i / fs)); return s; };
    u.set ("direct", 0).set ("effect", 100).set ("trigger", 1).settle();
    const auto o = u.run (chord ((int) (45 * fs)));
    const double one = both (o, (int) (0.5 * fs), ms (400)), five = both (o, (int) (4.6 * fs), ms (400)), later = both (o, (int) (26 * fs), ms (9000)), last = both (o, (int) (35 * fs), ms (9000)); // one turn of the drift
    between ("held with a chord: level after 5 s against the first half second, dB", db (five / one), 3, 40);
    near ("it settles: 35 to 44 s against 26 to 35 s, dB", db (last / later), 0, 0.5);
    between ("where it settles, dBFS", db (last), -30, -6);
    between ("largest peak, dBFS", db (std::max (peak (o.l), peak (o.r))), -30, -6);

    {   // Held against its limit the cloud stays clean: harmonics of a tone after 20 s.
        u.set ("octave", 0).set ("drift", 0).settle();
        const auto y = u.run (sine ((int) (22 * fs), fs, 330, 0.2)).l;
        const double own = level (y, (int) (20 * fs), 72000, fs, 330);
        between ("a tone held for 20 s, dBFS", own, -20, -6);
        between ("its third harmonic, dB", level (y, (int) (20 * fs), 72000, fs, 990) - own, -300, -50);
    }

    // Ebb: 60 dB in T ln (0.001) / ln (0.4) = 3.0 s at 400 ms.
    for (double t : { 400.0, 200.0 })
    {
        u.defaults().set ("direct", 0).set ("effect", 100).set ("time", t).set ("highcut", 20000).set ("drift", 0).set ("octave", 0).set ("trigger", 1).settle();
        u.run (chord ((int) (3 * fs)));
        u.set ("trigger", 0);
        const auto e = u.run (chord ((int) (3.6 * fs)));
        const double want = 0.001 * t * std::log (0.001) / std::log (0.4);
        near ("released at " + std::to_string ((int) t) + " ms: -60 dB after, s (input goes on)", rt60 (e, ms (600), 5, 45), want, 0.15 * want);
    }
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        near ("400 ms at " + std::to_string ((int) rate) + " Hz, centre of energy, ms", firstRepeatMs ("delay.reverie", 400, 120, [] (Unit& v) { single (v).set ("direct", 0).set ("effect", 100).set ("drift", 0).set ("octave", 0).set ("trigger", 1).set ("time", 400); }, rate), 400, 6);
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.reverie", 400, 150, [] (Unit& v) { single (v).set ("direct", 0).set ("effect", 100).set ("drift", 0).set ("octave", 0).set ("trigger", 1).set ("time", 900).set ("note", 10); }), 400, 6);

    // Octave Glow: -12 dB per pass at 35 %.
    u.defaults().set ("direct", 0).set ("effect", 100).set ("drift", 0).set ("highcut", 20000).set ("trigger", 1).settle();
    const auto g = u.run (burst ((int) (1.6 * fs), fs, 500, 0.1, ms (400), ms (330), ms (30))).l; // the loop has opened by then
    const double first = level (g, ms (860), ms (240), fs, 500);
    near ("Octave Glow 35: octave in the second pass, dB", level (g, ms (1260), ms (240), fs, 1000) - first, -12, 1.5);
    near ("plain part of the second pass, dB", level (g, ms (1260), ms (240), fs, 500) - first, db (0.98), 0.4);
    near ("input at half level, dB", first - db (0.1), -6.02, 0.3);
}

void room()
{
    std::printf ("--- delay.room\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        Unit u ("delay.room", rate);
        single (u).set ("effect", 100).set ("room", 0).set ("time", 380).settle();
        const int at = (int) (0.05 * rate), n = (int) (0.6 * rate);
        const auto h = u.run (pulse (n, 0.25, at)).l;
        near ("380 ms at " + std::to_string ((int) rate) + " Hz, ms", (centre (h, at + 10, n - at - 10) - at) * 1000 / rate, 380, 0.05);
    }
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.room", 400, 150, [] (Unit& u) { single (u).set ("effect", 100).set ("room", 0).set ("note", 10); }), 400, 0.1);
    Unit u ("delay.room");
    // The tail of a burst of 500 Hz: the dry sound sends into the hall.
    for (double want : { 0.5, 2.0, 6.0 })
    {
        u.defaults(); single (u).set ("effect", 100).set ("room", 100).set ("decay", want).set ("time", 10).settle();
        const auto o = u.run (cluster ((int) ((0.4 + want) * fs), 500, 0.2, ms (200)));
        near ("Decay " + std::to_string (want).substr (0, 3) + " s at 500 Hz: RT60, s", rt60 (o, ms (260), 5, 45), want, 0.1 * want);
    }
    // Repeats stay equally clear: peak against rms of repeats 1 and 4.
    u.defaults(); single (u).set ("effect", 100).set ("room", 0).set ("feedback", 90).set ("time", 200).set ("highcut", 8000).settle();
    const auto d = u.run (pulse (ms (1100), 0.5)).l;
    const auto crest = [&] (int k) { return db (peak (d, ms (200 * k - 50), ms (100)) / rms (d, ms (200 * k - 50), ms (100))); };
    near ("crest factor of repeat 4 against repeat 1, dB", crest (4) - crest (1), 0, 1);
    near ("and its height, dB", db (peak (d, ms (750), ms (100)) / peak (d, ms (150), ms (100))), 3 * db (0.9), 0.1);
    // Mono in, a stereo hall.
    u.defaults(); single (u).set ("effect", 100).set ("room", 100).set ("time", 10).settle();
    auto x = noise ((int) (1.5 * fs), 0.2, 9); std::fill (x.begin() + ms (400), x.end(), 0.0f);
    const auto o = u.run (x);
    double lr = 0, ll = 0, rr = 0;
    for (int i = ms (430); i < ms (1300); ++i) { const double a = o.l[(size_t) i], b = o.r[(size_t) i]; lr += a * b; ll += a * a; rr += b * b; }
    near ("tail, correlation between the sides", lr / std::sqrt (ll * rr), 0, 0.3);
    near ("tail, left against right, dB", 10 * std::log10 (ll / rr), 0, 1.5);
    // Dry sound goes in 6 dB softer than a repeat.
    const auto hall = [&] (double feed, double t) { u.defaults(); single (u).set ("effect", 100).set ("room", feed).set ("decay", 0.5).set ("time", t).settle(); auto x = noise ((int) (1.6 * fs), 0.2, 12); std::fill (x.begin() + ms (100), x.end(), 0.0f); return u.run (x); };
    const auto with = hall (100, 800), without = hall (0, 800);
    Signal a (with.l.size()); for (size_t i = 0; i < a.size(); ++i) a[i] = with.l[i] - without.l[i];
    near ("hall behind the dry sound against hall behind the repeat, dB", db (rms (a, 0, ms (300)) / rms (a, ms (800), ms (300))), -6, 0.7);
}
} // namespace

// With any argument only the numbers of the specification, without the general checks.
int main (int argc, char**)
{
    aura(); gyre(); reverie(); room();
    if (argc > 1) return finish();
    fades ("delay.room", [] (Unit& u) { single (u).set ("effect", 100).set ("room", 0); });
    ducksPost ("delay.reverie", [] (Unit& u) { single (u).set ("direct", 0).set ("effect", 100).set ("drift", 0).set ("octave", 0).set ("trigger", 1).set ("time", 800); }, 800);
    const auto hold = [] (Unit& u) { u.set ("trigger", 1); };
    health ("delay.aura", { .steady = [] (Unit& u) { u.set ("touch", 0).set ("direct", 0); }, .tiltDb = 3.0, .centred = false }); // a trail of many paths: single tones differ
    health ("delay.gyre", { .play = hold, .steady = [] (Unit& u) { u.set ("effect", 0); }, .centred = false });
    health ("delay.reverie", { .play = hold, .steady = [] (Unit& u) { single (u).set ("direct", 100).set ("effect", 0); } });
    health ("delay.room", { .steady = [] (Unit& u) { single (u).set ("room", 0); }, .loud = 16.0, .centred = false }); // Level at +12 dB
    return finish();
}
