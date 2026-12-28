// Vowel Shift, Tube Talk and Vowel Pluck: formants against the published table, the
// movement between them, and the driver and tube of the talk box on their own.
#include "FilterTestTools.h"
#include "../Source/dsp/effects/filter/Speech.h"

using namespace filtertest;

namespace
{
constexpr double kHz[5][3] { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
constexpr double kDb[5][3] { { -1, -5, -28 }, { -2, -17, -24 }, { -4, -24, -28 }, { 0, -7, -34 }, { -3, -19, -43 } };
constexpr double kWide[3] { 80, 100, 150 };
const char* const kNames[] { "a", "e", "i", "o", "u" };

// First and second formant of a static vowel, and the level between them.
void formants (const std::string& who, const Response& r, int v)
{
    const auto first = r.peak (kHz[v][0] * 0.8, std::sqrt (kHz[v][0] * kHz[v][1])), second = r.peak (std::max (kHz[v][1] * 0.8, std::sqrt (kHz[v][0] * kHz[v][1]) * 1.02), kHz[v][1] * 1.15);
    share (who + " " + kNames[v] + ": first formant, Hz", first.hz, kHz[v][0], 4.0);
    share (who + " " + kNames[v] + ": second formant, Hz", second.hz, kHz[v][1], 4.0);
    if (v == 0 || v == 2) near (who + " " + kNames[v] + ": second against first without the lift, dB", second.db - first.db - 6.0, v == 0 ? -4.0 : -20.0, 2.0);
}

// The parallel form, written down a second time: place 0 is vowel a, place 1 vowel b. The
// block works by the trapezoidal rule, which bends the axis: tan (pi f / fs) for pi f / fs.
double parallelGain (int a, int b, double place, double hz)
{
    const auto bent = [] (double f) { return std::tan (kPi * f / 48000.0); };
    Complex sum = 0.0;
    for (int i = 0; i < 3; ++i)
    {
        const double f = kHz[a][i] * std::pow (kHz[b][i] / kHz[a][i], place), level = kDb[a][i] + place * (kDb[b][i] - kDb[a][i]) + 6.0 * i;
        const Complex h = fromDb (level) / Complex (1.0, f / kWide[i] * (bent (hz) / bent (f) - bent (f) / bent (hz)));
        sum += i == 1 ? -h : h;
    }
    return std::abs (sum);
}
// Level of a tone over time, one value per millisecond.
std::vector<double> envelope (const Signal& s, double fs, double hz)
{
    std::vector<double> e;
    const int n = (int) std::lround (std::max (2.0, std::round (0.006 * hz)) / hz * fs), step = (int) (fs / 1000.0);
    for (int at = 0; at + n <= (int) s.size(); at += step) e.push_back (amplitude (s, at, n, fs, hz));
    return e;
}

void shift()
{
    std::puts ("--- filter.vowel-shift");
    Subject u ("filter.vowel-shift");
    double off = 0.0;
    for (int v = 0; v < 5; ++v)
    {
        const Response r (u.set ("vowel1", v).set ("vowel2", v));
        formants ("static", r, v);
        const double shift = r.gainDb (kHz[v][0]) - db (parallelGain (v, v, 0.0, kHz[v][0]));
        for (double f = 100.0; f < 4000.0; f *= 1.1) off = std::max (off, std::abs (r.gainDb (f) - shift - db (parallelGain (v, v, 0.0, f))));
    }
    between ("whole curve of all five against the formula, worst error in dB", off, 0.0, 0.05);
    for (double fs : { 44100.0, 96000.0, 192000.0 })
    {
        Subject other ("filter.vowel-shift", fs);
        formants (std::to_string ((int) fs), Response (other.set ("vowel1", 2).set ("vowel2", 2)), 2);
    }
    near ("Level at 40 against 80, dB", Response (u.set ("level", 40.0)).gainDb (300.0) - Response (u.set ("level", 80.0)).gainDb (300.0), -12.04, 0.05);

    // The cycle. A tone at the first formant of a is loud near a and soft near i; it crosses
    // the level for the middle of the way when the mouth does.
    u.set ("vowel1", 0).set ("vowel2", 2);
    const auto timing = [&] (double manual, double rate, double& share)
    {
        const double tone = 730.0, fs = 48000.0;
        u.set ("manual", manual).set ("rate", rate).settle();
        const auto e = envelope (u.run (sine ((int) (fs * 6.0), fs, tone, 0.01)).l, fs, tone);
        // The same tone with the mouth held still gives the scale.
        const double top = Response (u.set ("depth", 0.0)).gainDb (tone) - db (parallelGain (0, 2, 0.0, tone));
        u.set ("depth", 100.0);
        const double half = 0.01 * fromDb (top) * parallelGain (0, 2, 0.5, tone);
        std::vector<double> down; int above = 0, from = -1, to = -1;
        for (size_t i = 50; i < e.size(); ++i) if (e[i - 1] >= half && e[i] < half) { down.push_back ((double) i - 1.0 + (e[i - 1] - half) / (e[i - 1] - e[i])); if (from < 0) from = (int) i; to = (int) i; }
        for (int i = from; i < to; ++i) above += e[(size_t) i] >= half ? 1 : 0;
        share = 100.0 * above / std::max (1, to - from);
        return 1000.0 * (double) (down.size() - 1) / (down.back() - down.front());
    };
    double part = 0.0, more = 0.0, less = 0.0;
    share ("cycles per second at 1.5", timing (50.0, 1.5, part), 1.5, 0.5);
    near ("share of vowel 1 at Manual 50, %", part, 50.0, 2.0);
    timing (80.0, 1.5, more); timing (20.0, 1.5, less);
    near ("share of vowel 1 at Manual 80, %", more, 74.0, 3.0);
    near ("share of vowel 1 at Manual 20, %", less, 26.0, 3.0);
    share ("cycles per second at 4", timing (50.0, 4.0, part), 4.0, 0.5);

    // Picking: nothing moves before the note, the way takes what Rate says, and the mouth
    // is back once the note has died.
    u.set ("mode", 0).set ("rate", 1.0).set ("sens", 50.0).settle();
    const double way = 2000.0 * std::pow (10.0, -std::log (50.0) / std::log (100.0));       // 0.1 Hz: 2000 ms, 10 Hz: 40 ms
    Signal in = sine (96000, 48000.0, 730.0, 0.2);
    const Signal probe = sine (96000, 48000.0, 730.0, 0.001);
    for (size_t i = 0; i < in.size(); ++i) in[i] = i >= 12000 && i < 72000 ? in[i] : probe[i];
    const auto e = envelope (u.run (in).l, 48000.0, 730.0);
    const double before = e[200] / 0.001, held = e[1300] / 0.2, after = e[1985] / 0.001;
    near ("before the note at vowel 1, dB against the formula", db (held / before), db (parallelGain (0, 2, 1.0, 730.0) / parallelGain (0, 2, 0.0, 730.0)), 0.3);
    near ("half a second after the note back at vowel 1, dB", db (after / before), 0.0, 0.5);
    size_t reached = 260;
    while (reached < e.size() && e[reached] / 0.2 > before * parallelGain (0, 2, 0.5, 730.0) / parallelGain (0, 2, 0.0, 730.0)) ++reached;
    near ("half of the way, ms after the pick", (double) reached + 3.0 - 250.0, 0.5 * way, 0.05 * way);
    Signal soft = sine (48000, 48000.0, 730.0, fromDb (-50.0));
    const auto still = envelope (u.settle().run (soft).l, 48000.0, 730.0);
    near ("a note under the threshold moves nothing, dB", db (still[900] / fromDb (-50.0) / before), 0.0, 0.1);
}

void tube()
{
    std::puts ("--- filter.tube-talk: driver and tube");
    mr::filter::voicing::DriverAndTube d;
    d.prepare (48000.0);
    Signal h (48000, 0.0f);
    for (size_t i = 0; i < h.size(); ++i) h[i] = (float) (d.process (i == 0 ? 1.0e-3 : 0.0) / 1.0e-3);
    const Response r (h, 48000.0);
    // Ripples: average over one period of them for the band, neighbours for the spacing.
    const auto level = [&] (double hz) { double sum = 0.0; for (int i = 0; i < 16; ++i) sum += std::norm (r.at (hz + 171.5 * (i - 7.5) / 16.0)); return 5.0 * std::log10 (sum / 16.0) * 2.0; };
    between ("80 Hz against 1 kHz, dB", r.gainDb (80.0) - level (1000.0), -40.0, -12.0);
    between ("10 kHz against 1 kHz, dB", level (10000.0) - level (1000.0), -40.0, -12.0);
    std::vector<double> tops;
    for (double f = 420.0; f < 1800.0; f += 1.0) if (r.gainDb (f) > r.gainDb (f - 1.0) && r.gainDb (f) >= r.gainDb (f + 1.0)) tops.push_back (f);
    share ("spacing of the ripples, Hz", (tops.back() - tops.front()) / (double) (tops.size() - 1), 171.5, 3.0);
    const double valley = r.gainDb (0.5 * (tops[1] + tops[2])), top = 0.5 * (r.gainDb (tops[1]) + r.gainDb (tops[2]));
    near ("height of the ripples, dB", top - valley, db (1.2 / 0.8), 0.5);
    share ("closed at one end: the peak near 600 Hz stands at 3.5 spacings, Hz", tops[1], 3.5 * 171.5, 3.0);

    std::puts ("--- filter.tube-talk");
    Subject u ("filter.tube-talk");
    for (int v = 0; v < 5; ++v)
    {
        // The ripples of the tube lie over the vowel: take them out with the driver's own response.
        const Response both (u.set ("start", v).set ("end", v));
        Signal mouth (48000, 0.0f);
        {
            mr::filter::voicing::SerialMouth m; m.prepare (48000.0); m.reset(); m.aim (mr::filter::voicing::Mouth::of (v), 0);
            for (size_t i = 0; i < mouth.size(); ++i) mouth[i] = (float) m.process (i == 0 ? 1.0 : 0.0);
        }
        const Response alone (mouth, 48000.0);
        formants ("mouth", alone, v);
        double off = 0.0;
        for (double f = 150.0; f < 6000.0; f *= 1.07) off = std::max (off, std::abs (both.gainDb (f) - r.gainDb (f) - alone.gainDb (f) - db (3.6)));
        between (std::string ("  block against driver plus mouth, worst error in dB, ") + kNames[v], off, 0.0, 0.05);
        // More of the string is left around the formants than in the parallel form.
        double more = 0.0; int count = 0;
        for (double f = 80.0; f < 5000.0; f *= 1.05, ++count) more += alone.gainDb (f) - alone.gainDb (kHz[v][0]) - db (parallelGain (v, v, 0.0, f) / parallelGain (v, v, 0.0, kHz[v][0]));
        between ("  against the parallel form, mean from 80 Hz to 5 kHz in dB", more / count, 3.0, 30.0);
    }
    u.set ("start", 0).set ("end", 2).set ("auto", 4);
    const double there = Response (u.set ("position", 0.0)).gainDb (730.0), other = Response (u.set ("position", 100.0)).gainDb (730.0);
    near ("Pedal 0: the start vowel, dB at 730 Hz", there, Response (Subject ("filter.tube-talk").set ("start", 0).set ("end", 0)).gainDb (730.0), 0.01);
    near ("Pedal 100: the end vowel, dB at 730 Hz", other, Response (Subject ("filter.tube-talk").set ("start", 2).set ("end", 2)).gainDb (730.0), 0.01);
    // In a pattern Position is where the mouth returns to: at 100 it stays at the end vowel.
    const auto resting = envelope (u.set ("auto", 0).set ("position", 100.0).settle().run (sine (48000, 48000.0, 730.0, 0.05)).l, 48000.0, 730.0);
    between ("pattern 1 with Position at 100: movement, dB", db (*std::max_element (resting.begin() + 200, resting.end()) / *std::min_element (resting.begin() + 200, resting.end())), 0.0, 0.05);
    u.set ("position", 0.0);
    // Four patterns: two seconds at 2 Hz of a tone at the first formant of a.
    std::vector<std::vector<double>> moves;
    for (int p = 0; p < 4; ++p) moves.push_back (envelope (u.set ("auto", p).set ("speed", 2.0).settle().run (sine (96000, 48000.0, 730.0, 0.05)).l, 48000.0, 730.0));
    double closest = 1.0e9;
    for (int a = 0; a < 4; ++a) for (int b = a + 1; b < 4; ++b)
    {
        double sum = 0.0;
        for (size_t i = 100; i < 1900; ++i) sum += std::abs (db (moves[(size_t) a][i] / moves[(size_t) b][i]));
        closest = std::min (closest, sum / 1800.0);
    }
    between ("two most similar patterns: mean difference in level, dB", closest, 1.5, 100.0);
    // Where in the cycle of 500 ms the mouth stands at the end vowel, seen as the lowest level
    // of the start vowel's formant: half way, after nine tenths, and twice for two words.
    const auto turn = [&] (int p, int from, int to) { const auto& m = moves[(size_t) p]; return (double) (std::min_element (m.begin() + 1000 + from, m.begin() + 1000 + to) - m.begin() - 1000); };
    near ("pattern 1 turns after, ms", turn (0, 0, 500), 250.0, 12.0);
    near ("pattern 2 turns after, ms", turn (1, 0, 500), 450.0, 12.0);
    near ("pattern 3, first word turns after, ms", turn (2, 0, 180), 80.0, 12.0);
    near ("  second word, ms", turn (2, 180, 330), 255.0, 12.0);
    const double rested = *std::max_element (moves[2].begin() + 1000, moves[2].begin() + 1500);
    near ("  back at the start vowel between the words, dB", db (moves[2][1185] / rested), 0.0, 0.8);
    between ("  and under way again 40 ms later, dB", db (moves[2][1225] / rested), -60.0, -4.0);
    // Pattern 4 holds either vowel for half a cycle: it moves in the first 120 ms of every 250.
    double unrest = 0.0, moves4 = 0.0;
    for (size_t k = 1; k < 7; ++k)
    {
        const auto& m = moves[3];
        const auto [lo, hi] = std::minmax_element (m.begin() + (ptrdiff_t) (250 * k + 150), m.begin() + (ptrdiff_t) (250 * k + 240));
        unrest = std::max (unrest, db (*hi / *lo)); moves4 = std::max (moves4, std::abs (db (m[250 * k + 200] / m[250 * k - 50])));
    }
    between ("pattern 4, second half of every hold: movement, dB", unrest, 0.0, 0.3);
    between ("  and between holds at least once, dB", moves4, 5.0, 60.0);
    double again = 0.0;
    for (size_t i = 100; i < 1400; ++i) again = std::max (again, std::abs (db (moves[0][i] / moves[0][i + 500])));
    between ("pattern 1 repeats after 1 / Speed: largest difference, dB", again, 0.0, 0.3);
    u.set ("auto", 4).set ("position", 0.0);
    between ("strongest folded harmonic of a 1 kHz tone at -10 dBFS, dB", aliasDb (u, 1000.0, -10.0), -300.0, -80.0);
    const Signal loud = u.settle().run (sine (28800, 48000.0, 730.0, 0.7)).l;
    between ("a loud tone brings harmonics: third against first, dB", db (amplitude (loud, 14400, 14400, 48000.0, 2190.0) / amplitude (loud, 14400, 14400, 48000.0, 730.0)), -40.0, -10.0);
}

void pluck()
{
    std::puts ("--- filter.vowel-pluck");
    Subject u ("filter.vowel-pluck");
    // A static vowel while a note holds the low-pass open: the response to a faint click in
    // the middle of a loud tone, taken as the difference of two runs.
    u.set ("mode", 0).set ("speed", 100.0);
    const auto during = [&] (int first, int second, double atSeconds)
    {
        u.set ("start", first).set ("end", second).settle();
        const int at = (int) (atSeconds * 48000.0);
        Signal tone = sine (at + 24000, 48000.0, 150.0, 0.3), with = tone;
        with[(size_t) at] += 1.0e-3f;
        const Signal a = u.settle().run (with).l, b = u.settle().run (tone).l;
        Signal h (24000);
        for (size_t i = 0; i < h.size(); ++i) h[i] = (a[i + (size_t) at] - b[i + (size_t) at]) / 1.0e-3f;
        return Response (h, 48000.0);
    };
    for (int v = 0; v < 5; ++v) formants ("held note", during (v, v, 1.0), v);

    // Time to 90 % of the way, from u to a. The gain for a tone at 730 Hz grows all the
    // way, so it can be read back as a place. The low-pass opens at the same pace.
    const double tone = 730.0;
    const auto opened = [&] (double place)
    {
        const double x = tone / (900.0 * std::pow (6000.0 / 900.0, place));
        return parallelGain (4, 0, place, tone) / std::abs (Complex (1.0 - x * x, x / 0.8));
    };
    const auto placeOf = [&] (double gain) { double lo = 0.0, hi = 1.0; for (int i = 0; i < 40; ++i) (opened (0.5 * (lo + hi)) < gain ? lo : hi) = 0.5 * (lo + hi); return 0.5 * (lo + hi); };
    u.set ("start", 4).set ("end", 0);
    for (double speed : { 60.0, 180.0, 800.0 })
    {
        Signal in ((size_t) (48.0 * (100.0 + 12.0 * speed)), 0.0f);
        const Signal on = sine ((int) in.size(), 48000.0, tone, 0.2);
        for (size_t i = 4800; i < in.size(); ++i) in[i] = on[i - 4800];
        const auto e = envelope (u.set ("speed", speed).settle().run (in).l, 48000.0, tone);
        const double end = e.back();
        size_t t = 100;
        while (t < e.size() && placeOf (e[t] / end * opened (1.0)) < 0.9) ++t;
        // Each value covers 6 ms and the filters ring for a while: both look at the past.
        near ("Speed " + std::to_string ((int) speed) + ": ms to 90 % of the way", (double) t + 3.0 - 100.0 - 4.0, speed, std::max (0.06 * speed, 5.0));
    }

    {
        // The way back runs 1.6 times slower: from 0.8 to 0.2 of the way in ln 4 times that.
        constexpr double speed = 400.0;
        const Signal in = sine (96000, 48000.0, tone, 0.2);
        const auto e = envelope (u.set ("mode", 1).set ("speed", speed).settle().run (in).l, 48000.0, tone);
        const size_t top = (size_t) (std::max_element (e.begin(), e.end()) - e.begin());
        const double most = e[top] / opened (0.97);
        const auto falls = [&] (double place) { size_t i = top; while (i < e.size() && placeOf (e[i] / most) > place) ++i; return (double) i; };
        share ("Up/Down: ms from 0.8 to 0.2 on the way back", falls (0.2) - falls (0.8), std::log (4.0) * 1.6 * speed / std::log (10.0), 6.0);
        u.set ("mode", 0);
    }

    // Two seconds after a short note: Up stays at the end vowel, Up/Down is back at the start.
    const auto later = [&] (int mode)
    {
        u.set ("mode", mode).set ("speed", 100.0).settle();
        Signal in (110400, 0.0f);
        const Signal note = sine (4800, 48000.0, 300.0, 0.3);
        std::copy (note.begin(), note.end(), in.begin());
        in[100800] = 1.0e-3f;                               // too faint to be a note
        const Signal out = u.run (in).l;
        Signal h (out.begin() + 100800, out.end());
        for (float& x : h) x /= 1.0e-3f;
        return Response (h, 48000.0).peak (200.0, 1000.0).hz;
    };
    share ("two seconds after the note, Up: first formant of a, Hz", later (0), 730.0, 4.0);
    share ("two seconds after the note, Up/Down: first formant of u, Hz", later (1), 300.0, 4.0);

    // A second pick over a ringing note starts the word again.
    u.set ("mode", 0).set ("speed", 180.0).settle();
    Signal in = sine (72000, 48000.0, tone, 0.05);
    for (size_t i = 36000; i < in.size(); ++i) in[i] *= 6.0f;
    const auto e = envelope (u.run (in).l, 48000.0, tone);
    between ("place just before the second pick", placeOf (e[740] / e[740] * opened (1.0)), 0.9, 1.01);
    between ("place 15 ms after it", placeOf (e[765] / 6.0 / e[740] * opened (1.0)), 0.0, 0.45);
    between ("place 600 ms after it", placeOf (e[1350] / 6.0 / e[740] * opened (1.0)), 0.95, 1.01);
}
} // namespace

int main()
{
    shift(); tube(); pluck();
    std::puts ("--- contract");
    contract ("filter.vowel-shift", true); contract ("filter.tube-talk"); contract ("filter.vowel-pluck", true);
    return finish();
}
