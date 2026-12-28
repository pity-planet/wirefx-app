// Six more pedals of one maker once again on paper, written from the drawings and not from the netlists: transistor stages by their slope and
// their own resistance at rest, everything else as parts between nodes. Then what each is known for, in numbers.
#include "DriveTestPaper.h"

#include <map>

using namespace drivetest;

namespace
{
const std::vector<std::string> kIds { "drive.hawser", "drive.mizzen", "drive.sheepshank", "drive.foresail", "drive.mainsail" };

struct Fet { double idss, vp; };
constexpr Fet kTypical { 6.0e-4, 0.8 }, kPair { 5.2e-4, 0.5 };
struct Rest { double gm, gds, amps; };
// A transistor with its gate at `gate` volts, `above` ohms to the supply and `below` ohms to ground.
Rest rest (Fet f, double supply, double above, double below, double gate = 0.0)
{
    const auto drain = [&] (double v) { double i = 0.0; for (int n = 0; n < 60; ++n) i = f.idss * std::pow (1.0 - v / f.vp, 2.0) * (1.0 + 0.01 * (supply - above * i - gate - v)); return i; };
    double lo = 0.0, hi = f.vp; for (int n = 0; n < 60; ++n) { const double v = 0.5 * (lo + hi); (drain (v) > (gate + v) / below ? lo : hi) = v; }
    const double i = drain (lo), across = 1.0 + 0.01 * (supply - above * i - gate - lo); return { 2.0 * i / (f.vp - lo), 0.01 * i / across, i };
}
// From gate to drain, with the capacitor at the source or without.
void stage (Paper& s, int gate, int inside, int drain, Fet f, double supply, double above, double farads)
{
    const Rest t = rest (f, supply, above, 1.0e3); const Cx foot = farads > 0.0 ? par (Cx (1.0e3), cap (farads)) : Cx (1.0e3), own = (1.0 + foot * (t.gm + t.gds)) / t.gds;
    s.amp (gate, 0, inside, -t.gm / t.gds * above / (own + above)); s.z (inside, drain, par (own, Cx (above)));
}
Cx chip() { return open (3.0e5, 1.5e7); }

Cx tail (Paper& s, int in, int n, const Knobs& k)
{
    // Three stages behind a fuzz. k: fuzz, brightness, volume
    s.r (in, 0, 1.0e6); s.c (in, 0, 100.0e-12); s.c (in, n, 100.0e-9); s.r (n, 0, 1.0e6); stage (s, n, n + 1, n + 2, kTypical, 8.7, 15.0e3, 0.0);
    s.c (n + 2, n + 3, 2.2e-9); s.p (n + 4, n + 5, n + 3, 500.0e3, audioUp (k[0])); s.r (n + 4, 0, 1.0e3); s.c (n + 3, n + 5, 100.0e-12); stage (s, n + 5, n + 6, n + 7, kTypical, 8.7, 15.0e3, 47.0e-6);
    s.c (n + 7, n + 8, 22.0e-9); s.r (n + 8, n + 9, 10.0e3); s.r (n + 9, 0, 100.0e3); stage (s, n + 9, n + 10, n + 11, kTypical, 8.7, 15.0e3, 0.0);
    s.c (n + 11, n + 12, 1.0e-6); s.r (n + 12, n + 13, 15.0e3); s.c (n + 13, 0, 2.2e-9); s.r (n + 13, n + 14, 15.0e3); s.c (n + 14, n + 15, 10.0e-9); s.r (n + 15, 0, pot (25.0e3, k[1]));
    s.p (0, n + 16, n + 14, 100.0e3, audioUp (k[2])); s.r (n + 16, 0, 1.0e6); return s.at (n + 16);
}
Cx hawser (const Knobs& k)
{
    // Big: a 2N5089 on 1M and 100k
    Paper s (28); s.r (1, 2, 1.0e3); s.r (2, 0, 1.0e6); s.c (2, 0, 100.0e-12); s.c (2, 3, 470.0e-9); s.r (3, 0, 1.0e6); s.r (3, 0, 100.0e3);
    double amps = 1.0e-4; for (int n = 0; n < 200; ++n) { const double base = 8.7 / 11.0 - amps / 600.0 * 1.0e6 / 11.0, v = kVt * std::log (amps / 6.0e-15); amps = 0.5 * amps + 0.5 * std::max (1.0e-7, (base - v) / 1.0e3); }
    const double gm = amps / kVt; const Cx foot = par (Cx (1.0e3), cap (47.0e-6)), in = 600.0 / gm + 601.0 * foot; s.z (3, 0, in); s.amp (3, 0, 4, -600.0 / in * 20.0e3); s.r (4, 5, 20.0e3);
    s.c (5, 6, 1.0e-6); s.r (6, 7, 10.0e3); s.c (7, 0, 4.7e-9); s.r (7, 8, 82.0e3); s.r (8, 0, 20.0e3); s.r (8, 9, 1.0e3); return tail (s, 9, 10, k);
}
Cx mizzen (const Knobs& k)
{
    // k: gain, color, bass, level. Smooth.
    Paper s (30); s.c (1, 2, 47.0e-9); s.r (2, 0, 1.0e6); s.amp (2, 3, 3, jrc()); s.c (3, 4, 100.0e-9); s.r (4, 0, 22.0e3); s.amp (4, 5, 6, jrc()); s.c (5, 6, 100.0e-12); s.r (5, 6, 1.0e3 + pot (500.0e3, audioUp (k[0]))); s.r (5, 6, silicon());
    s.r (5, 7, 2.7e3); s.c (7, 0, 120.0e-9); s.r (5, 8, 4.7e3); s.c (8, 0, 1.0e-6); s.c (6, 9, 1.0e-6); s.r (9, 10, 6.8e3); s.c (10, 0, 2.2e-9); s.r (10, 0, silicon()); s.c (10, 11, 220.0e-9); s.r (11, 0, 220.0e3);
    s.amp (11, 12, 13, jrc()); s.r (12, 13, 15.0e3); s.c (12, 13, 2.2e-9); s.r (12, 14, 2.2e3); s.c (14, 0, 10.0e-6);
    s.r (13, 15, 10.0e3); s.amp (15, 16, 17, jrc()); s.r (16, 17, 10.0e3); s.p (15, 18, 16, 25.0e3, k[1]); s.c (18, 19, 15.0e-9); s.r (19, 0, 2.7e3);
    s.c (18, 20, 4.7e-6); s.r (20, 21, 3.3e3); s.c (20, 22, 22.0e-9); s.r (22, 0, 82.0e3); s.amp (22, 21, 21, jrc());
    s.r (17, 23, 27.0e3); s.p (24, 25, 23, 100.0e3, k[2]); s.r (24, 26, 27.0e3); s.c (23, 25, 47.0e-9); s.c (25, 24, 47.0e-9); s.r (25, 27, 12.0e3); s.amp (0, 27, 26, jrc());
    s.c (26, 28, 1.0e-6); s.p (0, 29, 28, 100.0e3, audioUp (k[3])); s.r (29, 0, 1.0e6); return s.at (29);
}
Cx sheepshank (const Knobs& k)
{
    // Channel 1, Fat in the middle. k: drive, tone, volume. Two diodes of each kind in line.
    Paper s (14); s.c (1, 2, 220.0e-9); s.r (2, 0, 1.0e6); s.amp (2, 3, 4, chip()); s.c (3, 4, 47.0e-12); s.r (3, 4, 10.0e3 + pot (500.0e3, audioUp (k[0]))); s.r (3, 5, 1.0e3); s.c (5, 0, 220.0e-9);
    s.c (4, 6, 1.0e-6); s.r (6, 7, 470.0); s.p (8, 9, 7, 10.0e3, 1.0 - audio (1.0 - k[1])); s.c (9, 0, 33.0e-9); s.p (0, 10, 8, 100.0e3, audioUp (k[2])); s.r (10, 0, 1.0e6); return s.at (10);
}
Cx second (const Knobs& k)
{
    Paper s (14); s.c (1, 2, 220.0e-9); s.r (2, 0, 1.0e6); s.amp (2, 3, 4, chip()); s.c (3, 4, 100.0e-12); s.r (3, 4, 10.0e3 + pot (500.0e3, audioUp (k[0]))); s.r (3, 5, 1.0e3); s.c (5, 0, 470.0e-9); s.r (3, 11, 1.0e3); s.c (11, 0, 220.0e-9);
    s.c (4, 6, 1.0e-6); s.r (6, 7, 1.0e3); s.p (8, 9, 7, 25.0e3, 1.0 - audio (1.0 - k[1])); s.c (9, 0, 22.0e-9); s.p (0, 10, 8, 100.0e3, audioUp (k[2])); s.r (10, 0, 1.0e6); return s.at (10);
}
// The three controls of the two amplifiers: from node a to the wiper of Treble, nodes n to n + 5.
void stack (Paper& s, int a, int wiper, int n, double treble, double bass, double middle) { s.c (a, n, 2.2e-9); s.p (n + 1, wiper, n, 25.0e3, treble); s.r (a, n + 2, 5.6e3); s.c (n + 2, n + 1, 220.0e-9); s.r (n + 1, n + 3, pot (100.0e3, audioUp (bass))); s.c (n + 2, n + 4, 220.0e-9); s.p (0, n + 4, n + 3, 2.0e3, middle); }
Cx foresail (const Knobs& k)
{
    // k: gain, treble, bass, middle, volume
    Paper s (30); s.r (1, 0, 1.0e6); s.c (1, 2, 100.0e-9); s.r (2, 3, 10.0e3); s.r (3, 0, 1.0e6); s.c (3, 0, 10.0e-12); stage (s, 3, 4, 5, kTypical, 8.7, 17.3e3, 47.0e-6);
    s.c (5, 6, 1.5e-9); s.r (6, 7, 22.0e3); s.p (8, 9, 7, 500.0e3, audioUp (k[0])); s.r (8, 0, 68.0e3); s.c (7, 9, 10.0e-12); stage (s, 9, 10, 11, kTypical, 8.7, 17.3e3, 0.0);
    s.c (11, 12, 1.0e-6); stack (s, 12, 13, 14, k[1], k[2], k[3]); stage (s, 13, 20, 21, kTypical, 8.7, 17.3e3, 0.0);
    s.c (21, 22, 1.0e-6); s.r (22, 23, 10.0e3); s.c (23, 0, 1.0e-9); s.r (23, 24, 10.0e3); s.c (24, 0, 1.5e-9); s.p (0, 25, 24, 100.0e3, audioUp (k[4])); s.r (25, 0, 1.0e6); return s.at (25);
}
Cx mainsail (const Knobs& k)
{
    // Linked. k: gain, treble, bass, middle, volume
    Paper s (36); s.r (1, 2, 12.0e3); s.c (2, 0, 470.0e-12); s.c (2, 3, 100.0e-9); s.r (3, 0, 1.0e6); stage (s, 3, 4, 5, kTypical, 8.8, 16.0e3, 47.0e-6);
    s.c (5, 6, 1.5e-9); s.r (6, 7, 10.0e3); s.p (8, 9, 7, 500.0e3, audioUp (k[0])); s.r (8, 0, 68.0e3); s.c (7, 9, 100.0e-12); stage (s, 9, 10, 11, kPair, 8.8, 22.0e3, 47.0e-6);
    s.c (11, 12, 220.0e-9); stack (s, 12, 13, 14, k[1], k[2], k[3]); stage (s, 13, 20, 21, kPair, 8.8, 22.0e3, 22.0e-6);
    s.c (21, 22, 1.0e-6); s.r (22, 23, 10.0e3); s.c (23, 24, 1.5e-9); s.r (23, 25, 10.0e3); s.c (25, 24, 1.5e-9); s.r (24, 0, 1.0e6); s.r (24, 0, 22.0e3);
    s.r (25, 26, 100.0e3); s.p (0, 27, 26, 100.0e3, audioUp (k[4])); s.c (27, 28, 220.0e-9); s.r (28, 0, 0.5e6);
    const Rest t = rest (kTypical, 8.8, 0.0, 10.0e3, 4.4); const double y = t.gm + t.gds + 1.0e-4; s.amp (28, 0, 29, t.gm / y); s.r (29, 30, 1.0 / y); s.c (30, 31, 1.0e-6); s.r (31, 32, 10.0e3); s.r (32, 0, 0.5e6); return s.at (32);
}

// checkTheory() for a position of the switches that is not the default.
void switched (const char* what, const char* id, Cx (*theory) (const Knobs&), const std::vector<const char*>& knobs, const std::vector<std::pair<const char*, double>>& set)
{
    const std::vector<double> hz { 60.0, 250.0, 700.0, 2000.0, 6000.0 }; Subject x (id); for (const auto& [n, v] : set) x.set (n, v); double worst = 0.0;
    for (double p : { 0.1, 0.5, 0.9 })
    {
        Knobs k; for (size_t i = 0; i < knobs.size(); ++i) { k.push_back (i % 2 == 1 && i + 1 < knobs.size() ? 1.0 - p : p); x.set (knobs[i], 10.0 * k.back()); } const auto g = gains (x, hz);
        for (size_t i = 0; i < hz.size(); ++i) { jw = Cx (0.0, 2.0 * kPi * hz[i]); worst = std::max (worst, std::abs (db (std::abs (g[i])) - db (std::abs (theory (k))))); }
    }
    within (std::string (id) + ", " + what + ": largest error, dB", worst, 0.0, 0.25);
}
double lifted (Subject& s, double hz, const std::function<void()>& change) { const double before = gain (s, hz); change(); s.run (Samples (9600, 0.0f)); return gain (s, hz) - before; }
double from (Subject& s, const char* knob, double hz, double low = 0.0, double high = 10.0) { s.set (knob, low); s.run (Samples (9600, 0.0f)); const double a = gain (s, hz); s.set (knob, high); s.run (Samples (9600, 0.0f)); return gain (s, hz) - a; }
void rests (Subject& s, const char* what, const std::vector<std::string>& nodes, double low, double high) { s.pedal().observe (nodes); s.pedal().prepare (kFs, 128); for (const auto& n : nodes) within (std::string (what) + n + ", V", s.pedal().net().voltage (s.pedal().state(), n), low, high); }
} // namespace

int main (int argc, char** argv)
{
    size_t first = 0; while (first < Subject::all().size() && Subject::all()[first]->info.id != kIds[0]) ++first;
    const size_t last = first + kIds.size(); bool row = last <= Subject::all().size(); for (size_t i = 0; row && i < kIds.size(); ++i) row = Subject::all()[first + i]->info.id == kIds[i];
    yes ("all six are there, one after the other", row); if (! row) return finish();

    section ("Six circuits once more on paper, 15 frequencies and settings each");
    checkTheory ({ { "drive.hawser", hawser, { "gain", "bright", "volume" } }, { "drive.mizzen", mizzen, { "gain", "color", "bass", "level" } },
                   { "drive.sheepshank", sheepshank, { "drive", "tone", "volume" } }, { "drive.foresail", foresail, { "gain", "treble", "bass", "middle", "volume" } } });
    switched ("channel 2", "drive.sheepshank", second, { "drive2", "tone2", "volume2" }, { { "channel1", 0.0 }, { "channel2", 1.0 } });
    switched ("Linked", "drive.mainsail", mainsail, { "gain", "treble", "bass", "middle", "volume" }, { { "input", 2.0 } });

    section ("What each is known for");
    {
        Subject s ("drive.hawser"); const double big = gain (s, 80.0) - gain (s, 1500.0); s.set ("voice", 1.0); s.run (Samples (9600, 0.0f)); within ("hawser: Big has more below than Tight, dB at 80 Hz against 1500 Hz", big - (gain (s, 80.0) - gain (s, 1500.0)), 0.5, 20.0);
        s.set ("gain", 0.0); within ("  the first clipping stays with Fuzz at 0: a stroke of 0.5 V, %", harmonics (s, 0.5), 15.0, 90.0);
        Subject t ("drive.hawser"); rests (t, "  rests at half the supply: ", { "d2", "d3", "d4", "t4" }, 4.0, 5.0);
    }
    {
        Subject s ("drive.mizzen"); within ("mizzen: Color from end to end, dB at 100 Hz", from (s, "color", 100.0), 14.0, 24.0); within ("  at 5 kHz", from (s, "color", 5000.0), 18.0, 28.0); within ("  and in the middle, 500 Hz", from (s, "color", 500.0), -1.0, 5.0);
        s.defaults(); within ("  Bass from end to end, dB at 60 Hz", from (s, "bass", 60.0), 12.0, 24.0); within ("  and nothing at 2 kHz", from (s, "bass", 2000.0), -0.5, 0.5);
        const auto loud = [&] (double clipping, double volts) { s.defaults(); s.set ("gain", 5.0); s.set ("clipping", clipping); s.set ("voltage", 1.0); s.run (Samples (4800, 0.0f)); return db (loudest (s, volts)); };
        within ("  the open side is louder with a hard stroke, dB", loud (1.0, 0.4) - loud (0.0, 0.4), 1.5, 9.0); within ("  and gives more between soft and hard, dB", (loud (1.0, 0.4) - loud (1.0, 0.003)) - (loud (0.0, 0.4) - loud (0.0, 0.003)), 0.3, 9.0);
        s.defaults(); s.set ("gain", 4.0); const double even = harmonic (s, 0.05, 2); s.set ("clipping", 1.0); within ("  and only it is uneven: second harmonic, dB", harmonic (s, 0.05, 2) - even, 20.0, 150.0);
        s.set ("gain", 6.0); const double nine = db (loudest (s, 0.4)); s.set ("voltage", 1.0); s.run (Samples (4800, 0.0f)); within ("  18 V give it more room, dB", db (loudest (s, 0.4)) - nine, 0.3, 7.0);
    }
    {
        Subject s ("drive.sheepshank"); const auto fat = [&] (double step) { s.set ("fat", step); s.run (Samples (9600, 0.0f)); return gain (s, 150.0); }; const double off = fat (1.0), medium = fat (0.0), heavy = fat (2.0); within ("sheepshank: Fat + lets in more bass, dB at 150 Hz", medium - off, 1.5, 9.0); within ("  and Fat ++ more than that", heavy - medium, 0.8, 9.0);
        s.defaults(); s.set ("drive", 5.0); s.set ("drive2", 5.0); const double one = onset (s); s.set ("channel1", 0.0); s.set ("channel2", 1.0); s.run (Samples (4800, 0.0f)); within ("  channel 2 breaks up earlier at the same Drive, dB", db (one / onset (s)), 2.0, 20.0);
        s.defaults(); s.set ("channel1", 0.0); s.run (Samples (4800, 0.0f)); within ("  both channels off: what goes in comes out, dB", gain (s, 700.0), -0.1, 0.1);
    }
    {
        Subject s ("drive.foresail"); within ("foresail: Boost adds, dB at 500 Hz", lifted (s, 500.0, [&] { s.set ("boost", 1.0); }), 10.0, 26.0); s.defaults(); within ("  the hollow of the tone controls, dB at 500 Hz against 120 Hz", gain (s, 500.0) - gain (s, 120.0), -9.0, -2.0);
        Subject t ("drive.foresail"); rests (t, "  rests where the original was measured: ", { "d1", "d2", "d3", "d4" }, 3.9, 4.15);
    }
    {
        Subject s ("drive.mainsail"); const auto at = [&] (double input, double hz) { s.set ("input", input); s.run (Samples (9600, 0.0f)); return gain (s, hz); }; const double normal = at (0.0, 6000.0) - at (0.0, 300.0), bright = at (1.0, 6000.0) - at (1.0, 300.0), linked = at (2.0, 6000.0) - at (2.0, 300.0);
        within ("mainsail: Bright has more treble than Normal, dB at 6 kHz", bright - normal, 2.0, 12.0); yes ("  Linked stands between the two", normal < linked && linked < bright); within ("  and has more gain, dB at 300 Hz", at (2.0, 300.0) - at (0.0, 300.0), 1.5, 12.0);
        Subject t ("drive.mainsail"); rests (t, "  rests where the maker wants it: ", { "d1", "d2", "d3" }, 4.35, 4.65);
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
