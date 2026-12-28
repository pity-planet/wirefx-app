// Four pedals of one maker once more on paper, written from the drawings and not from the netlists; what each is known for in
// numbers; the two channels in one box; and none of them may be another one of the family.
#include "DriveTestPaper.h"

#include <map>

using namespace drivetest;

namespace
{
const std::vector<std::string> kIds { "drive.bowline", "drive.halyard", "drive.marlinspike", "drive.bulwark", "drive.carrick" };

Cx chip() { return open (3.0e5, 1.5e7); }      // 4580
Cx old() { return open (1.6e5, 1.0e6); }       // 1458
// What a J201 follower leaves in series: gate at half the supply, a resistor to ground.
double follower (double rest, double supply, double below, double& hands)
{
    double lo = 0.0, hi = 0.8; const auto id = [&] (double v) { return 6.0e-4 * std::pow (1.0 - v / 0.8, 2.0) * (1.0 + 0.01 * (supply - rest - v)); };
    for (int i = 0; i < 60; ++i) { const double v = 0.5 * (lo + hi); (id (v) > (rest + v) / below ? lo : hi) = v; }
    const double i = id (lo), gm = 2.0 * i / (0.8 - lo), ro = 1.0 / (0.01 * i); hands = gm / (gm + 1.0 / ro); return 1.0 / (gm + 1.0 / ro);
}
void source (Paper& s, int in, int out, double below) { double hands = 1.0; const double left = follower (4.45, 8.9, below, hands); s.follow (in, out, hands * (10.0e3 + 75.0) / 10.0e3, left); s.r (out, 0, below); }

Cx bowline (const Knobs& k)
{
    // k: gain, tone, volume. EQ Shape to the right, Presence off.
    Paper s (26); s.r (1, 2, 100.0); s.r (2, 0, 1.0e6); s.c (2, 0, 100.0e-12); s.c (2, 3, 22.0e-9); s.r (3, 4, 1.0e3); s.r (4, 0, 511.0e3); source (s, 4, 5, 10.0e3); s.c (5, 6, 1.0e-6); s.r (6, 0, 10.0e3);
    s.amp (6, 7, 8, chip()); s.r (7, 9, 2.2e3); s.c (9, 0, 220.0e-9); s.r (7, 8, 10.0e3 + pot (500.0e3, audioUp (k[0]))); s.r (7, 8, silicon()); s.c (7, 8, 51.0e-12);
    s.r (8, 10, 1.0e3); s.r (10, 0, 10.0e3); s.c (10, 0, 220.0e-9);
    // the C track of Tone: the share from the end at the node in front of it
    const double share = 1.0 - audio (1.0 - k[1]); s.amp (10, 11, 12, chip()); s.r (11, 12, 1.0e3); s.p (10, 13, 11, 25.0e3, share); s.c (13, 14, 220.0e-9); s.r (14, 0, 220.0);
    s.c (12, 15, 1.0e-6); s.r (15, 16, 1.0e3); s.p (0, 17, 16, 100.0e3, k[2]); s.c (17, 18, 1.0e-6); s.r (18, 0, 511.0e3); source (s, 18, 19, 10.0e3); s.r (19, 20, 100.0); s.c (20, 21, 1.0e-6); s.r (21, 0, 10.0e3); s.r (21, 0, 1.0e6);
    return s.at (21);
}
Cx halyard (const Knobs& k)
{
    // k: gain, bass, tone, volume. Smooth.
    Paper s (18); s.c (1, 2, 22.0e-9); s.r (2, 0, 470.0e3); s.amp (2, 3, 4, old()); s.c (3, 4, 100.0e-12); s.r (3, 4, 10.0e3 + pot (1.0e6, audioUp (k[0]))); s.r (3, 4, 2.0 * silicon());
    s.r (3, 5, 1.0e3); s.c (5, 0, 47.0e-9); s.r (5, 6, pot (10.0e3, audio (1.0 - k[1]))); s.c (6, 0, 2.2e-6);
    s.r (4, 7, 47.0e3); s.r (7, 0, 470.0e3); s.amp (7, 8, 9, old()); s.r (8, 9, 47.0e3); s.c (8, 9, 100.0e-12); s.r (8, 10, 33.0e3); s.c (10, 0, 2.2e-6);
    s.c (9, 11, 1.0e-6); s.r (11, 12, 1.0e3); s.p (14, 13, 12, 25.0e3, k[2]); s.c (13, 0, 22.0e-9); s.p (0, 15, 14, 100.0e3, audioUp (k[3])); s.r (15, 0, 1.0e6);
    return s.at (15);
}
Cx marlinspike (const Knobs& k)
{
    // k: gain, treble, mid, bass, volume. Hard, no Boost.
    Paper s (46); s.r (1, 2, 1.0e3); s.c (2, 0, 220.0e-12); s.c (2, 3, 220.0e-9); s.r (3, 0, 470.0e3); s.amp (3, 4, 4, chip()); s.r (4, 5, 10.0e3); s.c (5, 6, 33.0e-9); s.r (6, 0, 470.0e3);
    s.amp (6, 7, 8, chip()); s.c (7, 8, 560.0e-12); s.r (7, 9, 1.0e3); s.c (9, 0, 220.0e-9); s.p (7, 8, 10, 100.0e3, audioUp (k[0])); s.c (10, 11, 1.0e-6); s.r (11, 12, 10.0e3); s.amp (0, 12, 13, chip()); s.r (12, 13, 470.0e3); s.c (12, 13, 220.0e-12);
    s.c (13, 14, 220.0e-9); s.r (14, 15, 1.0e3); s.r (15, 0, silicon()); s.r (15, 16, 47.0e3); s.c (16, 17, 1.0e-6); s.amp (0, 17, 18, chip()); s.r (17, 18, 100.0e3); s.c (17, 18, 220.0e-12); { constexpr double one = 1.752 * kVt / 2.52e-9; s.r (17, 18, one); s.r (17, 18, 2.0 * one); }
    s.c (18, 19, 1.0e-6); s.r (19, 20, 1.0e3); s.c (20, 21, 4.7e-9); s.p (23, 22, 21, 50.0e3, audioUp (k[1])); s.c (23, 0, 47.0e-9);
    s.r (20, 24, 10.0e3); s.p (26, 25, 24, 100.0e3, k[3]); s.c (24, 25, 47.0e-9); s.c (25, 26, 100.0e-9); s.r (26, 0, 1.0e3); s.r (25, 22, 4.7e3); s.r (22, 27, 470.0e3); s.c (27, 28, 1.0e-6); s.r (28, 0, 470.0e3);
    s.amp (28, 29, 30, chip()); s.r (29, 30, 47.0e3); s.c (29, 30, 470.0e-12); s.r (29, 31, 47.0e3); s.c (31, 0, 47.0e-9);
    s.c (30, 32, 1.0e-6); s.r (32, 33, 33.0e3); s.r (33, 34, 33.0e3); s.c (32, 34, 1.0e-9); s.c (32, 35, 100.0e-9); s.c (33, 36, 47.0e-9); s.p (36, 0, 35, 100.0e3, audioUp (k[2])); s.amp (0, 34, 37, chip()); s.r (34, 37, 680.0e3); s.c (34, 37, 330.0e-12);
    s.c (37, 38, 1.0e-6); s.r (38, 39, 10.0e3); s.c (39, 0, 4.7e-9); s.p (0, 40, 39, 100.0e3, audioUp (k[4])); s.r (40, 0, 1.0e6);
    return s.at (40);
}

double lifted (Subject& s, double hz, const std::function<void()>& change) { const double before = gain (s, hz); change(); s.run (Samples (9600, 0.0f)); return gain (s, hz) - before; }
} // namespace

int main (int argc, char** argv)
{
    size_t first = 0; while (first < Subject::all().size() && Subject::all()[first]->info.id != kIds[0]) ++first;
    const size_t last = first + kIds.size(); bool row = last <= Subject::all().size(); for (size_t i = 0; row && i < kIds.size(); ++i) row = Subject::all()[first + i]->info.id == kIds[i];
    yes ("all five are there, one after the other", row); if (! row) return finish();

    section ("Three circuits once more on paper, 15 frequencies and settings each");
    checkTheory ({ { "drive.bowline", bowline, { "gain", "tone", "volume" } }, { "drive.halyard", halyard, { "gain", "bass", "tone", "volume" } }, { "drive.marlinspike", marlinspike, { "gain", "treble", "mid", "bass", "volume" } } });

    section ("What each is known for");
    {
        Subject s ("drive.bowline"); const auto mids = [&] (int shape) { s.defaults(); s.set ("shape", shape); s.run (Samples (4800, 0.0f)); return gain (s, 700.0) - gain (s, 100.0); };
        const double even = mids (0), back = mids (1), push = mids (2); yes ("bowline: EQ Shape puts the middle in front of the bass in the order middle, left, right", back < even && even < push); within ("  from the middle position to the right, dB", push - back, 4.0, 12.0);
        s.defaults(); within ("  Presence adds, dB at 4 kHz", lifted (s, 4000.0, [&] { s.set ("presence", 1.0); }), 2.0, 15.0); s.defaults(); within ("  and nothing below, dB at 200 Hz", lifted (s, 200.0, [&] { s.set ("presence", 1.0); }), -0.5, 1.0);
        s.defaults(); s.set ("gain", 0.0); within ("  Gain at 0 is nearly clean with a stroke of 0.1 V, %", harmonics (s, 0.1), 0.0, 6.0);
    }
    {
        Subject s ("drive.halyard"); const auto loud = [&] (int voice, double supply = 1.0) { s.defaults(); s.set ("gain", 5.0); s.set ("voltage", supply); s.set ("voice", voice); s.run (Samples (4800, 0.0f)); return loudest (s, 0.3); }; const double smooth = loud (0), open = loud (1), crunch = loud (2);
        within ("halyard on 18 V: Open is much louder than Smooth, dB", db (open / smooth), 3.0, 16.0); within ("  and than Crunch, dB", db (open / crunch), 3.0, 20.0); within ("  on 9 V the second stage is the ceiling, dB", db (loud (1, 0.0) / loud (0, 0.0)), 0.5, 6.0);
        s.defaults(); s.set ("bass", 0.0); const double thin = gain (s, 100.0) - gain (s, 1500.0); s.set ("bass", 10.0); within ("  Bass in front of the diodes, dB at 100 Hz against 1500 Hz", gain (s, 100.0) - gain (s, 1500.0) - thin, 8.0, 30.0);
        s.defaults(); s.set ("gain", 10.0); const double full = gain (s, 1000.0) - gain (s, 7000.0); s.set ("gain", 0.0); within ("  the slow chip loses treble with full Gain, dB at 7 kHz", full - (gain (s, 1000.0) - gain (s, 7000.0)), 4.0, 20.0);
    }
    {
        Subject s ("drive.marlinspike"); within ("marlinspike: Brutal opens the top, dB at 5 kHz", lifted (s, 5000.0, [&] { s.set ("voicing", 1.0); }), 1.0, 12.0); s.defaults(); within ("  Boost adds, dB at 400 Hz", lifted (s, 400.0, [&] { s.set ("boost", 1.0); }), 10.0, 40.0);
        s.set ("contour", 0.0); const double low = gain (s, 100.0) - gain (s, 3000.0); s.set ("contour", 10.0); within ("  Boost Contour from the lows to the highs, dB", low - (gain (s, 100.0) - gain (s, 3000.0)), 15.0, 60.0);
        s.defaults(); within ("  one diode against two: second harmonic of a soft note, dB", harmonic (s, 0.02, 2), -45.0, -10.0); s.set ("gain", 0.0); const double least = gain (s, 500.0); s.set ("gain", 10.0); within ("  one track on two stages, from end to end, dB", gain (s, 500.0) - least, 30.0, 90.0);
    }
    {
        Subject s ("drive.bulwark"); s.pedal().observe ({ "d1", "d3", "d5" }); s.pedal().prepare (kFs, 128); const auto volts = [&] (const char* n) { return s.pedal().net().voltage (s.pedal().state(), n); };
        within ("bulwark: the first pair rests a little above half the supply, V", volts ("d1"), 4.6, 5.3); within ("  the second as well, V", volts ("d3"), 4.6, 5.3); within ("  the last drain where builders set the trimmer, V", volts ("d5"), 3.8, 4.9);
        within ("  Boost adds, dB at 700 Hz", lifted (s, 700.0, [&] { s.set ("boost", 1.0); }), 8.0, 45.0); s.defaults(); within ("  Bright adds, dB at 5 kHz", lifted (s, 5000.0, [&] { s.set ("voice", 1.0); }), 3.0, 25.0);
        s.defaults(); s.set ("contour", 0.0); const double scoop = gain (s, 700.0) - gain (s, 90.0); s.set ("contour", 10.0); within ("  Mid Contour from scooped to a hump, dB at 700 Hz against 90 Hz", gain (s, 700.0) - gain (s, 90.0) - scoop, 3.0, 20.0);
        s.defaults(); within ("  no diodes: second harmonic of a soft note over the third, dB", harmonic (s, 0.03, 2) - harmonic (s, 0.03, 3), 6.0, 80.0);
    }
    {
        Subject s ("drive.carrick"); const auto loud = [&] (std::vector<std::pair<const char*, double>> set, double v = 0.2) { s.defaults(); s.set ("gain", 4.0); for (const auto& [n, x] : set) s.set (n, x); s.run (Samples (4800, 0.0f)); return loudest (s, v); };
        const double smooth = loud ({}), fat = loud ({ { "voice", 1.0 } }); within ("carrick: Fat is a little louder than Smooth, dB", db (fat / smooth), 1.0, 9.0); s.defaults(); const double early = onset (s); s.set ("voice", 1.0); s.run (Samples (4800, 0.0f)); within ("  and breaks up later, dB", db (onset (s) / early), 2.0, 20.0);
        const double throaty = loud ({ { "channel1", 0.0 }, { "channel2", 1.0 } }), natural = loud ({ { "channel1", 0.0 }, { "channel2", 1.0 }, { "voice2", 1.0 } }); within ("  Throaty is the louder one, dB", db (throaty / natural), 0.5, 9.0);
        s.defaults(); s.set ("channel1", 0.0); s.run (Samples (4800, 0.0f)); within ("  both channels off: what goes in comes out, dB", gain (s, 700.0), -0.1, 0.1);
        const auto stacked = [&] (double order) { s.defaults(); s.set ("channel2", 1.0); s.set ("gain", 7.0); s.set ("gain2", 2.0); s.set ("order", order); s.run (Samples (4800, 0.0f)); return loudest (s, 0.1); }; const double a = stacked (0.0), b = stacked (2.0); within ("  the order is heard, dB between both", std::abs (db (a / b)), 0.5, 20.0);
        s.defaults(); s.set ("channel2", 1.0); s.set ("order", 1.0); s.reset(); Samples l (24000), r; for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (0.05 * std::sin (2.0 * kPi * 300.0 * (double) i / kFs)); r = l; s.run (l, r);
        const double left = std::abs (line (l, 900.0, 9600)) / std::abs (line (l, 300.0, 9600)), right = std::abs (line (r, 900.0, 9600)) / std::abs (line (r, 300.0, 9600)); s.defaults(); s.set ("channel2", 0.0); s.reset(); Samples one (24000); for (size_t i = 0; i < one.size(); ++i) one[i] = (float) (0.05 * std::sin (2.0 * kPi * 300.0 * (double) i / kFs)); one = s.run (one);
        close ("  Apart: the left side is channel 1 alone, dB", db (std::abs (line (l, 300.0, 9600)) / std::abs (line (one, 300.0, 9600))), 0.0, 0.05); yes ("  and the right side is another one", std::abs (db (left / right)) > 1.0);
    }

    if (argc > 1 && std::string (argv[1]) == "--short") return finish();
    section ("Not the same block twice: the nearest of all drives");
    {
        std::map<std::string, std::vector<double>> pictures; for (const auto& d : Subject::all()) pictures[d->info.id] = portrait (*d);
        for (const auto& id : kIds) { double d = 1.0e9; std::string near; for (const auto& [other, p] : pictures) if (other != id) if (const double e = between (pictures[id], p); e < d) { d = e; near = other; } within (id + ": from " + near + ", dB", d, 1.2, 100.0); }
    }

    checkContract (first, last);
    return checkFolding (first, last);
}
