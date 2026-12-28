// The pedal that tunes a guitar down and the one that bends without a treadle, against what their manuals print and what was
// measured on them: intervals, bands, delays, the course of a bend, the way back, and that at rest nothing touches the string.
#include "PitchTestTools.h"
using namespace pitchtest;

namespace
{
constexpr double kFs = 48000.0;

// Milliseconds until a burst has half of its later strength.
double arrival (Unit& u, double hz)
{
    Signal x = silence (28800);
    for (int i = 9600; i < 28800; ++i) x[(size_t) i] = (float) (0.3 * std::sin (2.0 * kPi * hz * (i - 9600) / kFs));
    const Signal y = u.fresh (x);
    double top = 0.0;
    for (int i = 14400; i < 28800; ++i) top = std::max (top, (double) std::abs (y[(size_t) i]));
    int i = 9600; while (i < 28800 && std::abs (y[(size_t) i]) < 0.5 * top) ++i;
    return (i - 9600) / 48.0;
}
// Strongest line that is not one of the wanted ones, against the first, in dB.
double strange (const Signal& y, double wanted)
{
    const double own = level (y, 48000, 48000, kFs, wanted); double worst = 0.0;
    for (double hz = 40.0; hz < 20000.0; hz += 20.0) if (std::abs (hz - wanted) > 70.0) worst = std::max (worst, level (y, 48000, 48000, kFs, hz));
    return db (worst) - db (own);
}
// Strength of a string with its slow tremble: all that lies within 10 Hz, over two seconds.
double strength (const Signal& y, int from, double hz) { double s = 0.0; for (int k = -20; k <= 20; ++k) { const double a = level (y, from, 96000, kFs, hz + 0.5 * k); s += a * a; } return std::sqrt (s / 1.5); }
bool equal (const Signal& a, const Signal& b) { for (size_t i = 0; i < a.size(); ++i) if (a[i] != b[i]) return false; return true; }
double difference (const Signal& a, const Signal& b) { double s = 0.0, t = 1.0e-12; for (size_t i = 0; i < a.size(); ++i) { s += (a[i] - b[i]) * (double) (a[i] - b[i]); t += a[i] * (double) a[i]; } return 10.0 * std::log10 (s / t + 1.0e-12); }
} // namespace

int main()
{
    const int sec = 48000;

    std::printf ("Lower Deck\n");
    {
        Unit u ("pitch.lower-deck");
        for (int s = 0; s < 8; ++s)
        {
            const double down = s < 7 ? s + 1.0 : 12.0;
            u.set ("selector", s);
            double worst = 0.0, most = 0.0;
            for (double hz : { 82.4069, 220.0, 659.255 })
            {
                const Signal y = u.fresh (tone (2 * sec, kFs, hz, 0.15, 8)); const double want = hz * std::exp2 (-down / 12.0);
                worst = std::max (worst, std::abs (cents (pitch (y, sec / 2, sec, kFs, want), want)));
                most = std::max (most, std::abs (db (level (y, sec / 2, sec, kFs, want)) - db (0.15)));
            }
            between (text ("position %s: cents off, three strings", u.info().params[0].choices[(size_t) s].c_str()), worst, 0.0, 1.0);
            between ("   level of the fundamental off, dB", most, 0.0, 0.5);
        }
        // A bass with a low B, an octave under itself: 15.4 Hz and all that belongs to it.
        u.set ("selector", 7);
        const Signal low = u.fresh (tone (3 * sec, kFs, 30.8677, 0.2, 10));
        for (int k = 1; k <= 4; ++k) between (text ("low B an octave down, partial %d, dB off", k), db (level (low, sec, 2 * sec, kFs, 15.43385 * k)) - db (0.2 / k), -2.5, 2.5);
        // The six strings of an open E: every note a semitone and an octave lower, no string gone.
        const std::initializer_list<double> strings { 82.4069, 123.471, 164.814, 207.652, 246.942, 329.628 };
        for (int s : { 0, 1, 7 })
        {
            u.set ("selector", s); const double r = std::exp2 (-(s < 7 ? s + 1.0 : 12.0) / 12.0); const Signal y = u.fresh (chord (3 * sec, kFs, strings, 0.06, 6));
            double least = 100.0; for (double hz : { 82.4069, 123.471, 207.652 }) least = std::min (least, db (strength (y, sec, hz * r)) - db (0.06));
            between (text ("open E, position %d: weakest of three strings, dB", s), least, -6.0, 3.0);
        }
        // Measured on the pedal by a player: 17.32 ms one semitone down, 12.68 ms an octave down.
        u.set ("selector", 0); near ("delay one semitone down, ms", arrival (u, 3000.0), 17.32, 1.5);
        u.set ("selector", 7); near ("delay an octave down, ms", arrival (u, 3000.0), 12.68, 2.0);
        // The manual: 20 Hz to 11 kHz.
        u.set ("selector", 0);
        between ("10 kHz comes through, dB", db (level (u.fresh (sine (2 * sec, kFs, 10000.0, 0.2)), sec / 2, sec, kFs, 10000.0 * std::exp2 (-1.0 / 12.0))) - db (0.2), -3.0, 1.0);
        { const Signal y = u.fresh (sine (2 * sec, kFs, 13500.0, 0.2)); double top = 0.0; for (double hz = 100.0; hz < 20000.0; hz += 20.0) top = std::max (top, level (y, sec, 48000, kFs, hz)); between ("13.5 kHz does not, and nothing in its place, dB", db (top) - db (0.2), -200.0, -55.0); }
        for (int s : { 1, 7 }) { u.set ("selector", s); const double r = std::exp2 (-(s < 7 ? s + 1.0 : 12.0) / 12.0); between (text ("1 kHz, position %d: strongest strange line, dB", s), strange (u.fresh (sine (2 * sec, kFs, 1000.0, 0.3)), 1000.0 * r), -200.0, -60.0); }
        // OCT + DRY adds the string itself, and only there Dry does something.
        const Signal a = tone (2 * sec, kFs, 220.0, 0.15, 3);
        u.set ("selector", 8); const Signal both = u.fresh (a);
        near ("OCT + DRY: the string, dB", db (level (both, sec / 2, sec, kFs, 660.0)) - db (0.05), 0.0, 0.3);
        near ("OCT + DRY: the octave, dB", db (level (both, sec / 2, sec, kFs, 110.0)) - db (0.15), 0.0, 0.5);
        u.set ("dry", -12); between ("Dry down by 12 dB", db (level (u.fresh (a), sec / 2, sec, kFs, 660.0)) - db (0.05), -12.5, -11.5);
        u.set ("level", -6); between ("Level down by 6 dB", db (level (u.fresh (a), sec / 2, sec, kFs, 110.0)) - db (0.15), -6.6, -5.4);
        u.set ("footswitch", 0); yes ("switched off the string goes through untouched", equal (u.fresh (a), a));
        for (const char* p : { "selector", "footswitch", "dry", "level" })
        {
            Unit v ("pitch.lower-deck"); v.set ("selector", 8); const auto& spec = v.info().params[(size_t) v.index (p)];
            v.set (p, spec.min); const Signal one = v.fresh (a); v.set (p, spec.max); between (text ("%s from end to end, dB of difference", p), difference (one, v.fresh (a)), -30.0, 60.0);
        }
    }

    std::printf ("Wall Bounce\n");
    for (int mode : { 0, 1 })
    {
        Unit u ("pitch.wall-bounce"); u.set ("mode", mode);
        const double steps[6] { 2, 5, 7, 10, 12, 24 };
        for (int up : { 0, 1 })
        {
            double worst = 0.0, most = 0.0;
            for (int p = 0; p < 6; ++p)
                for (double hz : { 110.0, 440.0 })
                {
                    u.set ("range", up).set ("pitch", p); const double want = hz * std::exp2 ((up ? 1.0 : -1.0) * steps[p] / 12.0);
                    const Signal y = u.fresh (tone (2 * sec, kFs, hz, 0.15, 5));
                    worst = std::max (worst, std::abs (cents (pitch (y, sec / 2, sec, kFs, want), want))); most = std::max (most, std::abs (db (level (y, sec / 2, sec, kFs, want)) - db (0.15)));
                }
            between (text ("%s, %s: cents off, six intervals", mode ? "Chords" : "Classic", up ? "up" : "down"), worst, 0.0, 3.0);
            between ("   level of the fundamental off, dB", most, 0.0, 1.0);
        }
        u.set ("range", 1).set ("pitch", 4);
        between ("1 kHz an octave up: strongest strange line, dB", strange (u.fresh (sine (2 * sec, kFs, 1000.0, 0.3)), 2000.0), -200.0, -55.0);
        // The bands of the two modes: 16 kHz and 11 kHz.
        u.set ("range", 0).set ("pitch", 0);
        Signal bright = tone (2 * sec, kFs, 450.0, 0.2, 4); { const Signal top = sine (2 * sec, kFs, 13500.0, 0.05); for (size_t i = 0; i < top.size(); ++i) bright[i] += top[i]; }
        const double high = db (level (u.fresh (bright), sec / 2, sec, kFs, 13500.0 * std::exp2 (-2.0 / 12.0))) - db (0.05);
        between (mode ? "13.5 kHz is over the edge, dB" : "13.5 kHz is inside, dB", high, mode ? -500.0 : -3.0, mode ? -40.0 : 1.0);

        // A bend: the pitch moves evenly, and Shift says how long it takes. 400 Hz up an octave in 1.2 s.
        u.set ("range", 1).set ("pitch", 4).set ("shift", 1200).set ("return", 600).set ("footswitch", 0).settle();
        const Signal x = sine (5 * sec, kFs, 400.0, 0.2);
        Take t { u, x }; t.play (sec); u.set ("footswitch", 1); t.play (2 * sec); u.set ("footswitch", 0); t.rest();
        for (double at : { 0.3, 0.6, 0.9 }) { const double want = 400.0 * std::exp2 (at / 1.2); between (text ("%.1f s into the bend: cents off", at), cents (pitch (t.l, (int) ((1.0 + at + 0.008) * kFs) - 1200, 2400, kFs, want), want), -45.0, 45.0); }
        near ("there after 1.2 s, cents", cents (pitch (t.l, (int) (2.3 * kFs), sec / 2, kFs, 800.0), 800.0), 0.0, 2.0);
        const double back = 400.0 * std::exp2 (0.5); between ("half way home after half of Return: cents off", cents (pitch (t.l, (int) (3.308 * kFs) - 1200, 2400, kFs, back), back), -60.0, 60.0);
        bool same = true; for (int i = 4 * sec; i < 5 * sec; ++i) same = same && std::abs (t.l[(size_t) i] - x[(size_t) i]) < 1.0e-6f; yes ("at home the string itself again", same);
        // Let go half way: it turns back from where it is and needs half of the time.
        u.settle(); Take h { u, x }; h.play (sec); u.set ("footswitch", 1); h.play ((int) (0.6 * kFs)); u.set ("footswitch", 0); h.rest();
        bool home = true; for (int i = (int) (1.95 * kFs); i < 3 * sec; ++i) home = home && std::abs (h.l[(size_t) i] - x[(size_t) i]) < 1.0e-5f; yes ("let go half way: home in half of Return", home);

        for (const char* p : { "shift", "return", "pitch", "range", "footswitch", "level" })
        {
            Unit v ("pitch.wall-bounce"); v.set ("mode", mode).set ("footswitch", 0); const auto& spec = v.info().params[(size_t) v.index (p)]; Signal y[2];
            for (int end : { 0, 1 }) { v.set ("footswitch", 0); v.set (p, end ? spec.max : spec.min); v.settle(); Take k { v, tone (2 * sec, kFs, 220.0, 0.15, 6) }; k.play (sec / 2); if (std::string (p) != "footswitch") v.set ("footswitch", 1); k.play (sec / 2); if (std::string (p) != "footswitch") v.set ("footswitch", 0); k.rest(); y[end] = k.l; }
            between (text ("%s from end to end, dB of difference", p), difference (y[0], y[1]), -30.0, 60.0);
        }
    }
    {
        Unit u ("pitch.wall-bounce"); const Signal x = chord (2 * sec, kFs, { 110.0, 138.591, 164.814 }, 0.08, 6);
        u.set ("mode", 0); const Signal one = u.fresh (x); u.set ("mode", 1); between ("Classic and Chords on a chord, dB of difference", difference (one, u.fresh (x)), -20.0, 60.0);
        u.set ("pitch", 6); const Signal y = u.fresh (tone (2 * sec, kFs, 220.0, 0.15, 5)); near ("OCT + DRY: the string is there, dB", db (level (y, sec / 2, sec, kFs, 220.0)) - db (0.15), 0.0, 0.3);
        // Three strings two octaves up in the mode for chords: none is lost.
        u.set ("pitch", 5); const Signal z = u.fresh (x); double least = 100.0; for (double hz : { 110.0, 138.591, 164.814 }) least = std::min (least, db (level (z, sec / 2, sec, kFs, 4.0 * hz)) - db (0.08)); between ("two octaves up: weakest of three strings, dB", least, -3.0, 3.0);
        u.set ("range", 0).set ("pitch", 4); const Signal low = u.fresh (tone (3 * sec, kFs, 41.2034, 0.2, 10)); between ("low E of a bass an octave down, dB", db (level (low, sec, 2 * sec, kFs, 20.6017)) - db (0.2), -2.5, 2.5);
    }
    return finish();
}
