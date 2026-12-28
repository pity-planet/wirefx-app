// The small preamplifier with three switches, the way into a tape echo, the British amplifier in a small box and the console channel: the two that
// were traced once more on paper, written from the board and the drawing and not from the netlist; the other two against the figures their makers print.
#include "DriveTestPaper.h"

#include <map>

using namespace drivetest;

namespace
{
const std::vector<std::string> kIds { "drive.levanter", "drive.gorse", "drive.ironstone" };

Cx tlc() { return open (1.0e5, 7.3e5); }
// k: drive, low, high, level, all 0..1. The switches as in the manual: Tweed, British, California; Clean, Hi Gain, Hot-Wired; Classic, Center, Off-Axis.
Cx levanter (const Knobs& k, int amp, int mod, int mic)
{
    Paper s (40);
    s.r (1, 0, 1.0e6); s.c (1, 2, 22.0e-9); s.r (2, 3, 10.0e3); s.r (3, 0, 1.0e6);
    s.amp (3, 4, 5, tl()); s.r (5, 4, 100.0e3); s.r (4, 6, 22.0e3); s.c (6, 0, 47.0e-9); s.amp (3, 7, 7, tl());
    s.r (7, 8, 100.0e3); s.c (7, 9, 22.0e-9); s.r (9, 0, 2.2e3); s.c (9, 10, 22.0e-9); s.r (10, 0, 22.0e3); s.c (10, 8, 22.0e-9);
    if (amp == 0) s.c (8, 11, 22.0e-9); else s.c (5, 11, amp == 1 ? 2.2e-9 : 10.0e-9);
    s.p (12, 13, 11, 100.0e3, k[0]); s.r (12, 0, 3.3e3);
    s.amp (13, 14, 15, tlc()); s.r (14, 15, 330.0e3); s.c (14, 15, 220.0e-12); s.c (14, 16, 22.0e-9); s.r (16, 0, amp == 2 ? 22.0e3 : 11.0e3);
    s.amp (15, 17, 18, tlc()); s.r (17, 18, 330.0e3); s.c (17, 18, 220.0e-12); s.r (17, 19, 1.0e3); s.c (19, 20, 2.2e-6); s.r (20, 0, mod == 0 ? 10.0e3 : 1.0 / (1.0 / 10.0e3 + 1.0 / 1.0e3));
    s.r (18, 21, 10.0e3); s.r (21, 0, 22.0e3); s.r (21, 22, 22.0e3); s.r (22, 23, 10.0e3); s.c (23, 0, 47.0e-9); s.r (22, 24, 22.0e3); s.c (24, 0, 560.0e-12); s.c (22, 25, 10.0e-9); s.amp (24, 25, 25, tlc());
    s.r (25, 26, 33.0e3); s.c (26, 27, 2.2e-9); s.r (26, 28, 33.0e3); s.c (28, 0, 1.0e-9); s.amp (28, 27, 27, tlc());
    s.r (27, 29, mod == 0 ? 1.0 : 10.0e3); if (mod == 2) s.c (27, 29, 10.0e-9);
    s.r (29, 0, 22.0e3); s.r (29, 30, 22.0e3); s.c (29, 31, mic == 1 ? 9.4e-9 : 4.7e-9); s.r (31, 0, 6.2e3); if (mic == 0) s.r (30, 0, 22.0e3); else s.c (31, 30, 22.0e-9);
    s.p (0, 32, 30, 100.0e3, k[3]); const int a = 33, b = 34, c = 35, d = 36, e = 37, f = 38, g = 39;
    s.c (32, a, 10.0e-9); s.r (a, b, 100.0e3); s.amp (0, b, c, tl()); s.r (b, c, 330.0e3); s.c (c, d, 100.0e-9);
    // Low and High, both between the same two points. Their own nodes come after those of the followers.
    Paper t (24); t.r (1, 2, 1.0e-3); t.c (2, 3, 100.0e-9); t.r (3, 4, 10.0e3); t.p (6, 5, 4, 100.0e3, k[1]); t.c (4, 5, 22.0e-9); t.c (6, 5, 22.0e-9); t.r (6, 7, 10.0e3); t.r (5, 8, 10.0e3);
    t.c (3, 9, 10.0e-9); t.p (11, 10, 9, 100.0e3, k[2]); t.c (11, 7, 10.0e-9); t.r (10, 8, 3.3e3); t.amp (0, 8, 7, tl()); t.r (7, 12, 1.0e3); t.follow (12, 13, 0.995, 60.0, 4.0e6); t.r (13, 0, 10.0e3); t.c (13, 14, 2.2e-6); t.r (14, 0, 100.0e3); t.r (14, 15, 1.0e3); t.r (15, 0, 1.0e6);
    (void) e; (void) f; (void) g; (void) d; return s.at (c) * t.at (15);
}
// k: volume, tone, drive. sw: the four switches.
Cx gorse (const Knobs& k, bool one, bool two, bool cut, bool boost)
{
    Paper s (26); s.r (1, 0, 2.2e6); s.c (1, 2, 22.0e-9); s.r (2, 3, 10.0e3); s.r (3, 0, 470.0e3); s.amp (3, 4, 5, tl()); s.c (4, 5, 390.0e-12); s.r (5, 6, 4.7e3); s.r (6, 4, pot (500.0e3, k[2]));
    s.c (4, 7, 220.0e-9); s.r (7, 0, 3.3e3); if (one) s.r (7, 0, 1.5e3); if (two) s.r (7, 0, 4.7e3);
    s.r (5, 8, 15.0e3); s.r (8, 0, 0.5 * silicon()); s.c (8, 0, 1.0e-9); s.r (8, 9, 10.0e3); s.amp (9, 10, 11, tl()); s.r (10, 11, 180.0e3); s.c (10, 11, 56.0e-12); if (! boost) s.r (10, 11, 82.0e3); s.c (10, 12, 100.0e-9); s.r (12, 0, 47.0e3);
    s.c (11, 13, 10.0e-6); s.r (13, 14, 390.0); if (cut) { s.r (14, 15, 270.0); s.c (15, 0, 100.0e-9); } s.r (14, 16, pot (50.0e3, 1.0 - reverse (k[1]))); s.c (16, 17, 10.0e-9); s.r (17, 0, 4.7e3);
    s.p (0, 18, 16, 100.0e3, audioUp (k[0])); s.c (18, 19, 100.0e-9); s.r (19, 0, 470.0e3);
    // a follower whose gate stands at half the supply: 2N5457, 22k below
    double lo = 0.0, hi = 1.8; for (int i = 0; i < 80; ++i) { const double v = 0.5 * (lo + hi), id = 0.003 * std::pow (1.0 - v / 1.8, 2.0) * (1.0 + 0.01 * (4.35 - v)); (id > (4.35 + v) / 22.0e3 ? lo : hi) = v; }
    const double gm = 2.0 * ((4.35 + lo) / 22.0e3) / (1.8 - lo); s.follow (19, 20, 1.0, 1.0 / gm); s.r (20, 0, 22.0e3); s.c (20, 21, 10.0e-6); s.r (21, 0, 22.0e3); s.r (21, 22, 1.0e3); s.r (22, 0, 1.0e6);
    return s.at (22);
}
template <class Fn> void onPaper (const std::string& what, Subject& s, const std::vector<std::string>& knobs, Fn&& fn, double most = 0.25)
{
    const std::vector<double> hz { 60.0, 250.0, 700.0, 2000.0, 6000.0 }; double worst = 0.0;
    for (double p : { 0.1, 0.5, 0.9 })
    {
        Knobs k; for (size_t i = 0; i < knobs.size(); ++i) { k.push_back (i % 2 == 1 && i + 1 < knobs.size() ? 1.0 - p : p); s.set (knobs[i], 10.0 * k.back()); }
        s.reset(); const auto g = gains (s, hz);
        for (size_t i = 0; i < hz.size(); ++i) { jw = Cx (0.0, 2.0 * kPi * hz[i]); const double got = db (std::abs (g[i])), want = db (std::abs (fn (k))); if (std::abs (got - want) > most) std::printf ("      %.0f %%, %.0f Hz: %.2f dB, by hand %.2f dB\n", 100 * p, hz[i], got, want); worst = std::max (worst, std::abs (got - want)); }
    }
    within (what + ": largest error, dB", worst, 0.0, most);
}
double percent (Subject& s, double dbu, double hz) { return harmonics (s, 0.7746 * std::sqrt (2.0) * std::pow (10.0, dbu / 20.0), hz); }
double still (Subject& s, double hz, double peak = 0.01) { s.reset(); Samples x (36000); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kFs)); return db (std::abs (line (s.run (x), hz, 9600)) / peak); }
} // namespace

int main (int argc, char** argv)
{
    size_t first = 0; while (first < Subject::all().size() && Subject::all()[first]->info.id != kIds[0]) ++first;
    const size_t last = first + kIds.size(); bool row = last <= Subject::all().size(); for (size_t i = 0; row && i < kIds.size(); ++i) row = Subject::all()[first + i]->info.id == kIds[i];
    yes ("all four are there, one after the other", row); if (! row) return finish();

    section ("The traced circuits once more on paper, 15 frequencies and settings for each set of switches");
    {
        Subject s ("drive.levanter"); static const char* const names[] { "Tweed, Clean, Classic", "British, Hi Gain, Center", "California, Hot-Wired, Off-Axis" };
        for (int n = 0; n < 3; ++n) { s.set ("amp", n); s.set ("mod", n); s.set ("mic", n); onPaper (std::string ("levanter: ") + names[n], s, { "drive", "low", "high", "level" }, [n] (const Knobs& k) { return levanter (k, n, n, n); }, n == 0 ? 0.5 : 0.25); }        // 700 Hz lies at the bottom of the hole, where a hair of frequency counts
    }
    {
        Subject s ("drive.gorse");
        for (int n : { 1, 0, 5, 11 }) { s.set ("mid1", n & 1); s.set ("mid2", (n >> 1) & 1); s.set ("cut", (n >> 2) & 1); s.set ("boost", (n >> 3) & 1); onPaper ("gorse: switches " + std::to_string (n), s, { "volume", "tone", "drive" }, [n] (const Knobs& k) { return gorse (k, n & 1, n & 2, n & 4, n & 8); }); }
    }

    section ("The small preamplifier");
    {
        Subject s ("drive.levanter"); s.set ("drive", 2.0); within ("Clean is clean with a stroke of a quarter of a volt, %", harmonics (s, 0.1), 0.0, 1.0);
        const auto gainOf = [&] (int mod) { s.set ("mod", mod); s.reset(); return gain (s, 400.0); }; const double clean = gainOf (0), more = gainOf (1); within ("one stage more, dB", more - clean, 8.0, 18.0);
        s.defaults(); s.set ("amp", 0.0); s.reset(); within ("the small amplifier has its hole in the middle, dB at 700 Hz against 200 Hz", gain (s, 700.0) - gain (s, 200.0), -30.0, -8.0);
        s.set ("amp", 1.0); s.reset(); within ("  the British one has none so deep", gain (s, 700.0) - gain (s, 200.0), -6.0, 20.0);
        // The three places as the manual tells them: Center has more upper middle and more lows than Classic, Off-Axis is Center with less upper middle.
        s.defaults(); s.set ("drive", 2.0); double at[3][3] {}; for (int m = 0; m < 3; ++m) { s.set ("mic", (float) m); s.reset(); at[m][0] = gain (s, 100.0); at[m][1] = gain (s, 2000.0); at[m][2] = gain (s, 3000.0); }
        within ("Center against Classic: more lows, dB at 100 Hz", at[1][0] - at[0][0], 2.0, 8.0); within ("  and more upper middle, dB at 3 kHz", at[1][2] - at[0][2], 1.0, 6.0); within ("Off-Axis against Center: less of it, dB at 2 kHz", at[2][1] - at[1][1], -8.0, -2.0);
        for (const auto& [name, hz] : std::vector<std::pair<const char*, double>> { { "low", 80.0 }, { "high", 5000.0 } }) { s.defaults(); s.set ("drive", 1.0); s.set (name, 0.0); s.reset(); const double less = gain (s, hz); s.set (name, 10.0); s.reset(); within (std::string (name) + " adds and takes away, dB", gain (s, hz) - less, 12.0, 45.0); }
    }

    section ("The British amplifier in a small box");
    {
        Subject s ("drive.gorse"); s.set ("drive", 0.0); within ("Drive at the left: nearly clean with 0.1 V, %", harmonics (s, 0.05), 0.0, 6.0); s.set ("drive", 5.0); within ("  in the middle it is dirty, %", harmonics (s, 0.05), 20.0, 60.0);
        s.defaults(); s.set ("drive", 0.0); s.reset(); const double lead = gain (s, 2000.0) - gain (s, 100.0); s.set ("mid1", 0.0); s.reset(); within ("Super Bass is the darker one, dB between 2 kHz and 100 Hz", gain (s, 2000.0) - gain (s, 100.0) - lead, -10.0, -1.0);
        s.defaults(); const double plain = loudest (s, 0.05); s.set ("boost", 1.0); s.reset(); within ("the boost, dB", db (loudest (s, 0.05) / plain), 4.5, 7.5);
    }

    section ("The console channel: what stands on its panel and in its data sheet");
    {
        Subject s ("drive.ironstone"); s.set ("equ", 0.0); double worst = 0.0, worstIn = 0.0;
        for (int in = 0; in < 2; ++in) for (int k = 0; k < 20; ++k) { s.set ("equ", in); s.set ("sensitivity", k); const double want = k < 13 ? 80.0 - 5.0 * k : -10.0 + 5.0 * (k - 13), got = still (s, 1000.0, std::pow (10.0, (-20.0 - want) / 20.0)); if (std::abs (got - want) > 1.5) std::printf ("      %d: %.1f dB, printed %.1f\n", k, got, want); (in ? worstIn : worst) = std::max (in ? worstIn : worst, std::abs (got - want)); }
        within ("all 20 positions of Sensitivity against the print, equaliser out: worst, dB", worst, 0.0, 2.1); within ("  and in", worstIn, 0.0, 2.0);
        s.defaults(); s.set ("equ", 0.0); const double mid = still (s, 1000.0); double off = 0.0; for (double hz : { 20.0, 40.0, 100.0, 5000.0, 10000.0 }) off = std::max (off, std::abs (still (s, hz) - mid)); within ("20 Hz to 10 kHz without equaliser, dB (printed: 0.5 up to 20 kHz)", off, 0.0, 0.6);
        s.set ("sensitivity", 19.0); double most = 0.0; for (double hz : { 50.0, 200.0, 1000.0 }) most = std::max (most, percent (s, 0.0, hz)); within ("distortion at +20 dBu into 600 ohms, % (printed: at most 0.07)", most, 0.0, 0.07);
        within ("  at +26 dBu it still holds, %", percent (s, 6.0, 1000.0), 0.0, 0.5); within ("  at +32 it does not, %", percent (s, 12.0, 1000.0), 5.0, 50.0); s.set ("sensitivity", 8.0); within ("  a loud guitar in the microphone input: all over, %", percent (s, -6.0, 200.0), 20.0, 120.0);
        const auto curve = [&] (const char* name, double hz) { s.set (name, 5.0); const double flat = still (s, hz); s.set (name, 10.0); const double up = still (s, hz) - flat; s.set (name, 0.0); const double down = still (s, hz) - flat; s.set (name, 5.0); return std::pair<double, double> (up, down); };
        s.defaults(); { const auto [up, down] = curve ("high", 12000.0); within ("High Frequency to the right, dB at 12 kHz (printed: 16)", up, 14.0, 18.5); within ("  to the left", down, -20.0, -14.0); }
        static const double lows[] { 35.0, 60.0, 110.0, 220.0 }, mids[] { 360.0, 700.0, 1600.0, 3200.0, 4800.0, 7200.0 }, cuts[] { 50.0, 80.0, 160.0, 300.0 };
        for (int k = 0; k < 4; ++k) { s.set ("low-hz", k + 1); const auto [up, down] = curve ("low", 0.5 * lows[k]); within ("Low Frequency " + std::to_string ((int) lows[k]) + ", dB an octave below", up, 12.0, 19.0); within ("  and down", down, -23.0, -12.0); } s.defaults();
        for (int k = 0; k < 6; ++k)
        {
            s.set ("presence-hz", k + 1); s.set ("presence", 10.0); double top = -1.0e9, at = 0.0; for (double f = 0.7 * mids[k]; f < 1.45 * mids[k]; f *= 1.03) { const double d = still (s, f); if (d > top) { top = d; at = f; } }
            within ("Presence " + std::to_string ((int) mids[k]) + ": its peak, share of the printed frequency", at / mids[k], 0.90, 1.10); s.set ("presence", 5.0); const double flat = still (s, at); within ("  and its height, dB (printed: 18)", top - flat, 16.0, 21.0);
        }
        s.defaults(); for (int k = 0; k < 4; ++k) { s.set ("cut", 0.0); const double here = still (s, cuts[k]), below = still (s, 0.5 * cuts[k]), under = still (s, 0.25 * cuts[k]); s.set ("cut", k + 1); within ("HP Filter " + std::to_string ((int) cuts[k]) + ", dB at its frequency", still (s, cuts[k]) - here, -4.5, 1.5); const double one = still (s, 0.5 * cuts[k]) - below, two = still (s, 0.25 * cuts[k]) - under; within ("  dB for the octave below that (printed: 18)", one - two, 14.0, 24.0); }
        s.defaults(); s.set ("fader", -20.0); const double less = still (s, 1000.0); s.set ("fader", 0.0); close ("Fader, dB", still (s, 1000.0) - less, 20.0, 0.1);
        s.set ("impedance", 0.0); s.set ("sensitivity", 8.0); const double low = still (s, 1000.0, 0.001); s.set ("impedance", 1.0); within ("the other mic impedance: half the turns, less loss, dB", low - still (s, 1000.0, 0.001), 3.0, 6.5);
        s.defaults(); Samples x (9600); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.1 * std::sin (2.0 * kPi * 500.0 * (double) i / kFs)); s.reset(); const Samples a = s.run (x); s.set ("phase", 1.0); s.reset(); Samples b = s.run (x); for (auto& v : b) v = -v; within ("Phase turns the wave over and does nothing else", furthest (a, b), 0.0, 1.0e-6);
    }

    if (argc > 1 && std::string (argv[1]) == "--short") return finish();
    section ("Not the same block twice: the nearest of all drives, each driven");
    {
        std::map<std::string, std::vector<double>> pictures; for (const auto& d : Subject::all()) pictures[d->info.id] = portrait (*d);
        for (const auto& id : kIds) { double d = 1.0e9; std::string near; for (const auto& [other, p] : pictures) if (other != id) if (const double e = between (pictures[id], p); e < d) { d = e; near = other; } within (id + ": from " + near + ", dB", d, id == "drive.slipway" || id == "drive.ironstone" ? 0.1 : 1.0, 100.0); }
    }

    checkContract (first, last);
    return checkFolding (first, last);
}
