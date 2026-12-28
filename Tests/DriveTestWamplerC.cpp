// Three pedals of one maker: the traced one once more on paper, written from the drawing and not from the netlist; what the two others are
// known for in numbers; and none of them may be another one of the family.
#include "DriveTestPaper.h"

#include <map>
#include <tuple>

using namespace drivetest;

namespace
{
const std::vector<std::string> kIds { "drive.topsail", "drive.firebox", "drive.windlass" };

// Voltage and slope of an insulated-gate stage that sits at half its own drain: BS170 with 2.1 V and 0.2 A/V2.
double slope (double supply, double drain, double source)
{
    double lo = 0.0, hi = 0.01; for (int i = 0; i < 80; ++i) { const double x = 0.5 * (lo + hi), vd = supply - drain * x, over = 0.5 * vd - source * x - 2.1, id = over > 0.0 ? 0.1 * over * over * (1.0 + 0.01 * (vd - source * x)) : 0.0; (id > x ? lo : hi) = x; }
    return std::sqrt (0.4 * lo);
}
// A current of g amperes for a volt between a and b, from d to e.
void stage (Paper& s, int& spare, int d, int e, int a, int b, double g) { constexpr double kMuch = 1.0e6; s.amp (b, a, spare, Cx (kMuch)); s.r (spare++, d, kMuch / g); s.amp (a, b, spare, Cx (kMuch)); s.r (spare++, e, kMuch / g); }
// A follower whose gate is at ground: what it leaves in series, and its gain.
void follow (Paper& s, int in, int out, double idss, double vp, double below)
{
    double lo = 0.0, hi = -vp; for (int i = 0; i < 80; ++i) { const double v = 0.5 * (lo + hi), id = idss * std::pow (1.0 + v / vp, 2.0) * (1.0 + 0.01 * (8.6 - v)); (id > v / below ? lo : hi) = v; }
    const double gm = 2.0 * (lo / below) / (-vp - lo); s.follow (in, out, 1.0, 1.0 / gm); s.r (out, 0, below);
}
// The Thirty Something, 30: k: bass, treble, cut, gain, volume, all 0..1. Boost out, the trimmer a tenth back.
Cx topsail (const Knobs& k)
{
    Paper s (46); int spare = 40; const double one = slope (8.6, 22.0e3, 2.2e3), two = slope (8.6, 10.0e3, 470.0);
    s.r (1, 2, 10.0e3); s.c (2, 0, 100.0e-12); s.r (2, 3, 100.0e3); s.r (3, 0, 1.0e6); s.c (3, 4, 100.0e-9); s.r (4, 5, 1.0e6); s.r (4, 0, 1.0e6); s.c (4, 6, 1.0e-9 + 20.0e-12); s.c (4, 5, 8.0e-12);
    stage (s, spare, 5, 6, 4, 6, one); s.r (5, 0, 22.0e3); s.r (6, 0, 2.2e3); s.c (6, 0, 47.0e-9); s.r (6, 0, 1.0e6);
    s.c (5, 8, 22.0e-9); s.p (10, 9, 8, 1.0e6, audioUp (k[3])); s.r (10, 0, 100.0e3); follow (s, 9, 11, 0.012, -1.6, 10.0e3);
    s.c (11, 12, 22.0e-9); s.r (12, 13, 470.0e3); s.c (12, 13, 560.0e-12); s.r (13, 0, 470.0e3); s.c (13, 14, 22.0e-9); s.r (14, 15, 1.0e6); s.r (14, 0, 1.0e6); s.c (14, 16, 20.0e-12); s.c (14, 15, 8.0e-12);
    stage (s, spare, 15, 16, 14, 16, two); s.r (15, 0, 10.0e3); s.r (16, 0, 470.0); s.c (16, 0, 47.0e-6);
    s.r (15, 17, 100.0e3); s.c (17, 18, 22.0e-9); s.c (17, 19, 22.0e-9); s.c (15, 20, 47.0e-12); s.p (19, 21, 20, 1.0e6, audioUp (k[1])); s.p (19, 18, 0, 1.0e6, audioUp (k[0])); s.r (18, 0, 10.0e3);
    // J201 with 1k at its source, 17k above
    double lo = 0.0, hi = 0.8; for (int i = 0; i < 80; ++i) { const double v = 0.5 * (lo + hi), vd = 8.6 - 17.0 * v; (6.0e-4 * std::pow (1.0 - v / 0.8, 2.0) * (1.0 + 0.01 * (vd - v)) > v / 1.0e3 ? lo : hi) = v; }
    stage (s, spare, 23, 22, 21, 22, 2.0 * (lo / 1.0e3) / (0.8 - lo)); s.r (22, 0, 1.0e3); s.r (23, 0, 17.0e3);
    s.c (23, 24, 1.0e-6); s.r (24, 25, 10.0e3); s.r (25, 26, 10.0e3); s.c (25, 27, 2.2e-9); s.c (26, 27, 4.7e-9); s.r (27, 0, pot (50.0e3, 1.0 - k[2])); s.p (0, 28, 26, 1.0e6, audioUp (k[4]));
    follow (s, 28, 29, 0.012, -1.6, 10.0e3); s.r (29, 30, 10.0e3); s.c (30, 31, 47.0e-9); s.r (31, 0, 1.0e6); s.amp (31, 32, 32, tl());
    s.r (32, 33, 3.3e3); s.r (33, 34, 9.0e3); s.r (34, 35, 1.0e3); s.r (33, 36, 10.0e3); s.r (36, 35, 200.0); s.amp (33, 35, 37, tl()); s.r (35, 37, 3.3e3);
    // the two coils: 330 ohms and what the op-amps make of 100k with 8.2 and 15 nF
    const auto coil = [&] (int at, double farads, double small) { const Cx turn = 1.0 / cap (small); s.z (at, 0, cap (farads) + 330.0 * (1.0 + turn * 100.0e3) / (1.0 + turn * 330.0)); };
    coil (34, 150.0e-9, 8.2e-9); coil (36, 330.0e-9, 15.0e-9);
    s.c (37, 38, 1.0e-6); s.r (38, 0, 100.0e3); s.r (38, 0, 1.0e6); return s.at (38);
}

double lifted (Subject& s, double hz, const std::function<void()>& change) { const double before = gain (s, hz); change(); s.run (Samples (9600, 0.0f)); return gain (s, hz) - before; }
} // namespace

int main (int argc, char** argv)
{
    size_t first = 0; while (first < Subject::all().size() && Subject::all()[first]->info.id != kIds[0]) ++first;
    const size_t last = first + kIds.size(); bool row = last <= Subject::all().size(); for (size_t i = 0; row && i < kIds.size(); ++i) row = Subject::all()[first + i]->info.id == kIds[i];
    yes ("all three are there, one after the other", row); if (! row) return finish();

    section ("The traced circuit once more on paper, 15 frequencies and settings");
    checkTheory ({ { "drive.topsail", topsail, { "bass", "treble", "cut", "gain", "volume" } } });

    section ("What each is known for");
    {
        Subject s ("drive.topsail"); s.pedal().observe ({ "d", "d4", "d5" }); s.pedal().prepare (kFs, 128); const auto volts = [&] (const char* n) { return s.pedal().net (1).voltage (s.pedal().state (1), n); };
        within ("topsail: the last drain where the trace measured 4 V, V", volts ("d5"), 3.8, 4.6); within ("  the first two sit where their gates put them, V", volts ("d"), 4.6, 5.5); within ("  the second one, V", volts ("d4"), 4.3, 5.4);
        s.defaults(); s.set ("gain", 4.0); const double late = onset (s); s.set ("headroom", 1.0); s.run (Samples (9600, 0.0f)); within ("  at 15 it breaks up earlier than at 30, dB", db (late / onset (s)), 6.0, 30.0);
        s.defaults(); within ("  Top Cut to the right takes treble, dB at 5 kHz", lifted (s, 5000.0, [&] { s.set ("cut", 10.0); }), -20.0, -4.0); s.defaults(); within ("  and hardly any bass, dB at 150 Hz", lifted (s, 150.0, [&] { s.set ("cut", 10.0); }), -1.5, 1.5);
        s.defaults(); within ("  the hump of the two fixed coils, dB at 450 Hz against 1.4 kHz", gain (s, 450.0) - gain (s, 1400.0), 2.0, 16.0);
        s.defaults(); within ("  Boost adds more at 2 kHz than at 100 Hz, dB", lifted (s, 2000.0, [&] { s.set ("boost", 1.0); }) - (s.defaults(), lifted (s, 100.0, [&] { s.set ("boost", 1.0); })), 5.0, 25.0);
        s.defaults(); s.set ("main", 0.0); s.run (Samples (9600, 0.0f)); within ("  both foot switches off: what goes in comes out, dB", gain (s, 700.0), -0.1, 0.1); s.set ("boost", 1.0); s.run (Samples (9600, 0.0f)); within ("  the booster alone, dB at 1 kHz", gain (s, 1000.0), 5.0, 30.0);
    }
    {
        Subject s ("drive.firebox"); s.set ("gain", 5.0); const double tight = loudest (s, 0.3), tightSoft = loudest (s, 0.003); s.set ("clip", 0.0); s.run (Samples (9600, 0.0f)); const double open = loudest (s, 0.3), openSoft = loudest (s, 0.003);
        within ("firebox: Open is louder when played hard, dB", db (open / tight), 1.5, 14.0); within ("  and squeezes less from soft to hard, dB", db (open / openSoft) - db (tight / tightSoft), 0.5, 14.0);
        s.defaults(); s.set ("gain", 0.0); for (const auto& [name, hz, least] : std::vector<std::tuple<const char*, double, double>> { { "bass", 80.0, 8.0 }, { "mids", 700.0, 8.0 }, { "treble", 5000.0, 6.0 } }) { s.set (name, 5.0); const double flat = gain (s, hz); s.set (name, 0.0); s.run (Samples (9600, 0.0f)); const double less = gain (s, hz); s.set (name, 10.0); s.run (Samples (9600, 0.0f)); const double more = gain (s, hz); s.set (name, 5.0); s.run (Samples (9600, 0.0f)); within (std::string ("  ") + name + " adds and takes away, dB from end to end", more - less, least, 40.0); yes ("  with the middle in between", more > flat && flat > less); }
        s.defaults(); within ("  lows held back in front of the diodes, dB at 80 Hz against 700 Hz", gain (s, 80.0) - gain (s, 700.0), -45.0, -10.0);
    }
    {
        Subject s ("drive.windlass"); s.pedal().observe ({ "k1", "k2" }); s.pedal().prepare (kFs, 128); const auto volts = [&] (const char* n) { return s.pedal().net().voltage (s.pedal().state(), n); };
        within ("windlass: the first transistor rests high, V", volts ("k1"), 4.6, 6.2); within ("  the second one low, V", volts ("k2"), 2.6, 4.2);
        s.defaults(); s.set ("gain", 0.0); within ("  Gain at 0 is clean with a stroke of 0.2 V, %", harmonics (s, 0.2), 0.0, 3.0); s.defaults(); within ("  no diodes: an even harmonic with a soft note, dB", harmonic (s, 0.02, 2), -45.0, -8.0);
        s.defaults(); s.set ("gain", 0.5); within ("  the bass stays, dB at 80 Hz against 400 Hz", gain (s, 80.0) - gain (s, 400.0), -14.0, 0.0);
        for (const auto& [name, hz] : std::vector<std::pair<const char*, double>> { { "bass", 90.0 }, { "mid", 520.0 }, { "high", 5000.0 } }) { s.set (name, 0.0); s.run (Samples (9600, 0.0f)); const double less = gain (s, hz); s.set (name, 10.0); s.run (Samples (9600, 0.0f)); within (std::string ("  ") + name + " adds and takes away, dB from end to end", gain (s, hz) - less, 12.0, 45.0); s.set (name, 5.0); }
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
