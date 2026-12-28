// The drives named after winds. Eight of them once more on paper, written from the drawings and not from the netlists;
// what each is known for in numbers; and none of them may be another one.
#include "DriveTestPaper.h"

#include <map>

using namespace drivetest;

namespace
{
const std::vector<std::string> kWinds { "drive.simoom", "drive.harmattan", "drive.buran", "drive.papagayo", "drive.tehuano", "drive.williwaw", "drive.norther", "drive.solano", "drive.zephyr", "drive.cierzo", "drive.kona", "drive.tramontane", "drive.foehn", "drive.mistral" };

Cx lm() { return open (3.0e5, 1.5e7); }
Cx opa() { return open (1.0e6, 8.0e6); }
// A transistor that hands on its input: base or gate, output, one over its slope, the resistor below it, how often its base takes less than it gives.
// follow() takes 75 ohms with 10 k below for granted; they are taken out again.
void hand (Paper& s, int in, int out, double left, double below, double beta = 1.0e9) { s.follow (in, out, (10.0e3 + 75.0) / 10.0e3, left); s.r (in, out, left * beta); s.r (out, 0, below); }
// The same for a JFET whose gate rests at half the supply: its source finds the place where it hands on what the resistor takes.
double jfetLeft (double idss, double off, double rest, double supply, double below) { double lo = 0.0, hi = off; const auto id = [&] (double v) { return idss * std::pow (1.0 - v / off, 2.0) * (1.0 + 0.01 * (supply - rest - v)); }; for (int i = 0; i < 60; ++i) { const double v = 0.5 * (lo + hi); (id (v) > (rest + v) / below ? lo : hi) = v; } return (off - lo) / (2.0 * id (lo)); }
double emitterLeft (double rest, double below) { return kVt / ((rest - 0.6) / below); }
// A coil made with one transistor: from node a through the first capacitor; `next` is the first of two free nodes.
void coil (Paper& s, int a, int next, double first, double second, double base, double across, double below, double beta) { s.c (a, next, first); s.c (next, next + 1, second); s.r (next + 1, 0, base); s.r (next, next + 2, across); hand (s, next + 1, next + 2, emitterLeft (4.4, below), below, beta); }

// The two of one maker differ in these.
struct Modern { double cut, load, loadOut, treble, trebleIn, foot, footCap, near; };
void stackAndMid (Paper& s, int in, const Knobs& k, double first, double shunt, double toBass, double toTreble, double inside, double leg)
{
    // k: gain, bass, middle, treble, volume. Nodes 60 to 81; the output is 81.
    s.r (in, 60, first); s.c (60, 0, shunt); s.r (60, 61, toBass); s.p (63, 62, 61, 100.0e3, audioUp (k[1])); s.c (61, 62, 47.0e-9); s.c (62, 63, 100.0e-9); s.r (63, 0, 2.0e3);
    s.r (62, 64, 4.7e3); s.c (60, 65, toTreble); s.p (66, 64, 65, 50.0e3, audioUp (k[3])); s.c (66, 0, 47.0e-9);
    s.r (64, 67, 100.0e3); s.c (67, 68, 47.0e-9); s.r (68, 0, 470.0e3); s.amp (68, 69, 70, tl()); s.c (69, 70, 2.2e-9); s.r (69, 71, inside); s.r (71, 70, 22.0e3); s.r (71, 72, leg); s.c (72, 0, 220.0e-9);
    s.c (70, 73, 10.0e-9); s.c (74, 73, 10.0e-9); s.r (73, 0, 10.0e3); s.p (74, 75, 70, 100.0e3, k[2]); s.r (75, 76, 1.5e3); s.amp (76, 77, 78, tl()); s.c (77, 78, 100.0e-12); s.r (77, 78, 470.0e3); s.r (77, 0, 10.0e3);
    s.c (78, 79, 220.0e-9); s.r (79, 80, 2.0e3); s.p (0, 81, 80, 50.0e3, audioUp (k[4])); s.r (81, 0, 1.0e6);
}
void modernFront (Paper& s, double k, double bass)
{
    s.c (1, 2, 22.0e-9); s.r (2, 0, 470.0e3); s.r (2, 3, 10.0e3); s.c (3, 0, 100.0e-12); s.amp (3, 4, 5, tl()); s.r (4, 5, 82.0e3); s.r (4, 0, 47.0e3);
    s.c (5, 6, bass); s.r (6, 0, 33.0e3); s.r (6, 7, 10.0e3); s.c (7, 0, 1.0e-9); s.amp (7, 8, 9, tl()); s.c (8, 9, 100.0e-12); s.r (8, 9, 56.0e3 + pot (1.0e6, k)); s.r (8, 10, 33.0e3); s.c (10, 0, 220.0e-9);
}
Cx papagayo (const Knobs& k)
{
    Paper s (82); modernFront (s, k[0], 2.2e-9);
    s.c (9, 11, 22.0e-9); s.r (11, 12, 22.0e3); s.amp (0, 12, 13, tl()); s.r (12, 13, 56.0e3); s.c (12, 13, 100.0e-12); s.r (12, 13, silicon()); s.r (13, 14, 4.7e3); s.amp (0, 14, 15, tl()); s.r (14, 15, 82.0e3); s.c (14, 15, 100.0e-12);
    s.c (15, 16, 22.0e-9); s.r (16, 17, 4.7e3); s.c (17, 0, 10.0e-9); stackAndMid (s, 17, k, 56.0e3, 4.7e-9, 82.0e3, 4.7e-9, 22.0e3, 150.0e3);
    return s.at (81);
}
Cx tehuano (const Knobs& k)
{
    Paper s (82); modernFront (s, k[0], 4.7e-9);
    s.c (9, 11, 4.7e-6); s.r (11, 12, 10.0e3); s.amp (0, 12, 13, tl()); s.r (12, 13, 150.0e3); s.c (12, 13, 100.0e-12);
    s.c (13, 16, 22.0e-9); s.r (16, 17, 4.7e3); s.c (17, 0, 10.0e-9); stackAndMid (s, 17, k, 56.0e3, 1.0e-9, 100.0e3, 2.2e-9, 10.0e3, 1.0e6);
    return s.at (81);
}
Cx williwaw (const Knobs& k)
{
    // k: drive, bass, middle, treble, volume
    Paper s (28); s.c (1, 2, 22.0e-9); s.r (2, 3, 1.0e3); s.r (3, 0, 1.0e6); s.c (3, 0, 1.0e-9); s.amp (3, 4, 5, lm()); s.c (4, 5, 100.0e-12); s.p (4, 5, 6, 100.0e3, k[0]); s.r (4, 7, 1.0e3); s.c (7, 0, 220.0e-9);
    s.c (6, 8, 100.0e-9); s.r (8, 9, 10.0e3); s.amp (0, 9, 10, lm()); s.r (9, 10, 1.0e6); s.c (9, 10, 100.0e-12); s.c (10, 11, 2.2e-6); s.r (11, 12, 470.0); s.c (12, 13, 2.2e-6);
    s.r (13, 14, 6.8e3); s.p (16, 15, 14, 25.0e3, k[1]); s.c (14, 16, 47.0e-9); s.r (16, 20, 6.8e3); s.r (15, 21, 68.0e3); s.r (13, 17, 2.2e3); s.p (19, 18, 17, 25.0e3, k[2]); s.c (17, 19, 10.0e-9); s.r (19, 20, 2.2e3); s.r (18, 22, 15.0e3);
    s.c (22, 21, 10.0e-9); s.p (20, 23, 13, 100.0e3, k[3]); s.c (23, 24, 2.2e-9); s.r (24, 22, 10.0e3); s.amp (0, 21, 20, tl()); s.c (20, 25, 2.2e-6); s.r (25, 26, 6.8e3); s.c (26, 0, 22.0e-9); s.p (0, 27, 26, 100.0e3, audioUp (k[4])); s.r (27, 0, 1.0e6);
    return s.at (27);
}
Cx buran (const Knobs& k)
{
    // k: dist, low, high, level
    Paper s (42); s.r (1, 2, 10.0e3); s.c (2, 3, 47.0e-9); s.r (3, 0, 1.0e6); hand (s, 3, 4, jfetLeft (0.003, 1.8, 4.4, 8.8, 10.0e3), 10.0e3); s.r (4, 5, 4.7e3); s.c (5, 0, 6.8e-9); s.c (5, 6, 47.0e-9); s.r (6, 0, 47.0e3);
    s.amp (6, 7, 8, jrc()); s.c (7, 8, 47.0e-12); s.r (8, 7, 220.0 + pot (50.0e3, audioUp (k[0]))); s.r (7, 10, 220.0); s.c (10, 0, 10.0e-6); s.r (8, 11, 10.0e3); s.c (11, 0, 10.0e-9);
    s.amp (11, 12, 13, jrc()); s.c (12, 13, 100.0e-12); s.r (12, 13, 220.0e3); s.r (12, 13, silicon() / 1.5); s.r (12, 14, 22.0e3); s.c (14, 0, 47.0e-9);
    s.c (13, 15, 1.0e-6); s.r (15, 16, 2.2e3); s.r (16, 0, silicon() / 2.0); s.r (16, 17, 10.0e3); s.c (16, 17, 10.0e-9); s.r (17, 18, 5.6e3); s.c (18, 0, 47.0e-9); s.c (17, 19, 1.0e-6); s.r (19, 0, 1.0e6); s.amp (19, 20, 20, jrc());
    s.r (20, 21, 3.3e3); s.amp (21, 22, 23, jrc()); s.r (22, 23, 3.3e3); s.c (22, 23, 10.0e-9);
    s.p (21, 24, 22, 10.0e3, k[1]); coil (s, 24, 25, 1.47e-6, 68.0e-9, 100.0e3, 330.0, 10.0e3, 200.0);
    s.p (21, 28, 22, 10.0e3, k[2]); coil (s, 28, 29, 39.0e-9, 8.2e-9, 100.0e3, 1.0e3, 10.0e3, 200.0); coil (s, 28, 32, 22.0e-9, 1.2e-9, 100.0e3, 330.0, 10.0e3, 200.0);
    s.c (23, 35, 10.0e-6); s.p (0, 36, 35, 50.0e3, audioUp (k[3])); s.c (36, 37, 1.0e-6); s.r (37, 0, 100.0e3); hand (s, 37, 38, emitterLeft (4.4, 10.0e3), 10.0e3, 200.0); s.c (38, 39, 10.0e-6); s.r (39, 0, 100.0e3); s.r (39, 40, 1.0e3); s.r (40, 0, 1.0e6);
    return s.at (40);
}
Cx harmattan (const Knobs& k)
{
    // k: grunge, butt, face, loud
    Paper s (46); s.r (1, 2, 10.0e3); s.c (2, 0, 120.0e-12); s.c (2, 3, 47.0e-9); s.r (3, 0, 1.0e6); hand (s, 3, 4, jfetLeft (6.0e-4, 0.8, 4.4, 8.8, 10.0e3), 10.0e3); s.c (4, 5, 33.0e-9); s.r (5, 0, 100.0e3);
    s.amp (5, 6, 7, jrc()); s.c (6, 7, 120.0e-12); s.r (6, 7, 220.0e3); coil (s, 6, 8, 27.0e-9, 10.0e-9, 47.0e3, 2.0e3, 10.0e3, 450.0); s.r (7, 11, 10.0e3); s.r (11, 0, 10.0e3); s.c (11, 0, 47.0e-9);
    s.c (11, 12, 33.0e-9); s.r (12, 0, 100.0e3); s.amp (12, 13, 14, jrc()); s.c (13, 14, 1.0e-9); s.r (13, 14, 10.0e3 + pot (100.0e3, centred (k[0]))); s.r (13, 15, 470.0); s.c (15, 0, 10.0e-6);
    s.c (14, 16, 10.0e-6); s.r (16, 17, 2.0e3); s.r (17, 0, silicon() / 2.0); s.r (17, 18, 47.0e3); s.c (18, 19, 10.0e-6); s.r (19, 0, 100.0e3); s.amp (19, 20, 21, jrc()); s.c (20, 21, 50.0e-12); s.r (20, 21, 3.3e3);
    coil (s, 20, 22, 330.0e-9, 47.0e-9, 47.0e3, 330.0, 10.0e3, 450.0); coil (s, 20, 25, 15.0e-9, 1.0e-9, 47.0e3, 1.0e3, 10.0e3, 450.0);
    s.r (21, 28, 22.0e3); s.amp (28, 29, 30, jrc()); s.c (29, 30, 50.0e-12); s.r (29, 30, 22.0e3); s.p (28, 31, 29, 100.0e3, centred (k[2])); s.c (31, 32, 8.2e-9); s.r (32, 0, 2.0e3);
    s.p (28, 33, 29, 100.0e3, centred (k[1])); s.c (33, 34, 330.0e-9); s.c (34, 35, 47.0e-9); s.r (35, 0, 100.0e3); s.r (34, 36, 1.0e3); s.amp (35, 36, 36, jrc());
    s.c (30, 37, 10.0e-6); s.p (0, 38, 37, 100.0e3, centred (k[3])); s.c (38, 39, 220.0e-9); s.r (39, 0, 100.0e3); hand (s, 39, 40, emitterLeft (4.4, 10.0e3), 10.0e3, 450.0); s.c (40, 41, 220.0e-9); s.r (41, 0, 100.0e3); s.r (41, 42, 100.0); s.r (42, 0, 1.0e6);
    return s.at (42);
}
Cx solano (const Knobs& k)
{
    // k: drive, bass, treble, level
    Paper s (30); s.r (1, 2, 1.0e3); s.c (2, 3, 100.0e-9); s.r (3, 0, 470.0e3); s.amp (3, 4, 5, opa()); s.r (4, 5, silicon()); s.c (4, 5, 100.0e-12); s.r (4, 5, 4.7e3 + pot (1.0e6, audioUp (k[0]))); s.c (4, 7, 220.0e-9); s.r (7, 0, 4.7e3);
    s.r (5, 8, 1.0e3); s.c (8, 9, 10.0e-6); s.r (9, 10, 150.0e3); s.r (10, 0, 1.0e6); s.amp (10, 11, 12, opa()); s.r (11, 12, 150.0e3); s.c (11, 12, 100.0e-12);
    const auto band = [&] (int low, double at, double share, double first, double second) { s.p (10, low, 11, 100.0e3, share); s.c (low, low + 1, first); s.r (low + 1, low + 2, 6.2e3); s.r (low + 2, 0, 6.2e3); s.c (low + 2, low + 3, second); hand (s, low + 1, low + 3, at, 33.0e3, 600.0); };
    band (13, emitterLeft (4.35, 33.0e3), k[1], 100.0e-9, 1.0e-6); band (17, emitterLeft (4.35, 33.0e3), k[2], 4.7e-9, 47.0e-9);
    s.r (12, 21, 1.0e3); s.c (21, 22, 1.0e-6); s.p (0, 23, 22, 100.0e3, audioUp (k[3])); s.r (23, 0, 1.0e6);
    return s.at (23);
}
Cx norther (const Knobs& k)
{
    // k: gain A, tone, volume; voice 5, bandwidth 1
    Paper s (26); s.c (1, 2, 100.0e-9); s.r (2, 3, 1.0e3); s.r (3, 0, 560.0e3); hand (s, 3, 4, emitterLeft (4.4, 10.0e3), 10.0e3, 800.0); s.c (4, 5, 1.0e-6); s.r (5, 0, 22.0e3);
    s.amp (5, 6, 7, lm()); s.c (6, 7, 47.0e-12); s.r (6, 7, 22.0e3 + pot (500.0e3, audioUp (k[0]))); s.r (6, 7, silicon() / 2.0); s.c (6, 9, 33.0e-9); s.r (9, 0, 1.0e3);
    s.r (7, 10, 1.0e3); s.c (10, 0, 150.0e-9); s.r (10, 0, 10.0e3); s.amp (10, 11, 12, lm()); s.r (11, 12, 1.0e3); s.p (10, 13, 11, 5.0e3, k[1]); s.r (13, 14, 330.0); s.c (14, 0, 330.0e-9);
    s.c (12, 15, 1.0e-6); s.r (15, 16, 1.0e3); s.p (0, 17, 16, 100.0e3, k[2]); s.c (17, 18, 100.0e-9); s.r (18, 0, 560.0e3); hand (s, 18, 19, emitterLeft (4.4, 10.0e3), 10.0e3, 800.0); s.r (19, 20, 100.0); s.c (20, 21, 10.0e-6); s.r (21, 0, 10.0e3);
    return s.at (21);
}
// Three transistors in a row, each alone: its gain with the resistors around it, and nothing that one does to the next but its load.
Cx tramontane (const Knobs& k)
{
    // k: gain, tone, volume
    const auto stage = [] (Cx load, bool held) // J201, 16.5 k from 8.8 V, 1 k below
    {
        double lo = 0.0, hi = 0.8; const auto drain = [] (double v) { double id = 0.0; for (int n = 0; n < 40; ++n) id = 6.0e-4 * std::pow (1.0 - v / 0.8, 2.0) * (1.0 + 0.01 * (8.8 - 16.5e3 * id - v)); return id; };
        for (int i = 0; i < 60; ++i) { const double v = 0.5 * (lo + hi); (drain (v) > v / 1.0e3 ? lo : hi) = v; }
        const double id = drain (lo), gm = 2.0 * id / (0.8 - lo), ro = (1.0 + 0.01 * (8.8 - 16.5e3 * id - lo)) / (0.01 * id / (1.0 + 0.01 * (8.8 - 16.5e3 * id - lo)) * (1.0 + 0.01 * (8.8 - 16.5e3 * id - lo)));
        const Cx foot = held ? par (Cx (1.0e3), cap (47.0e-6)) : Cx (1.0e3), all = par (Cx (16.5e3), load);
        return -gm * ro * all / (ro + all + foot * (1.0 + gm * ro));
    };
    const double g = audioUp (k[0]); Cx load, share;
    {   // from the first drain: 470 pF, the Gain control with 220 pF over its upper part
        const Cx low = pot (500.0e3, g) + 1.0e3, high = par (Cx (pot (500.0e3, 1.0 - g)), cap (220.0e-12)); load = cap (470.0e-12) + low + high; share = low / load;
    }
    const Cx first = stage (load, false) * share;
    const Cx in2 = cap (22.0e-9) + 110.0e3, second = stage (in2, true) * 100.0e3 / in2;
    const Cx end = par (Cx (pot (100.0e3, audioUp (k[2])) + pot (100.0e3, 1.0 - audioUp (k[2]))), cap (10.0e-9) + pot (25.0e3, audioUp (k[1]))), node = par (cap (2.2e-9), 15.0e3 + end), whole = cap (1.0e-6) + 15.0e3 + node;
    const Cx third = stage (whole, false) * node / whole * end / (15.0e3 + end);
    const double low = pot (100.0e3, audioUp (k[2])), high = pot (100.0e3, 1.0 - audioUp (k[2]));
    const Cx out = par (Cx (low), 1.0e6); return first * second * third * out / (out + high);
}

double lowNote (Subject& s) { return gain (s, 100.0); }
} // namespace

int main (int argc, char** argv)
{
    size_t first = 0; while (first < Subject::all().size() && Subject::all()[first]->info.id != kWinds[0]) ++first;
    const size_t last = first + kWinds.size(); bool row = last <= Subject::all().size(); for (size_t i = 0; row && i < kWinds.size(); ++i) row = Subject::all()[first + i]->info.id == kWinds[i];
    yes ("all fourteen are there, one after the other", row); if (! row) return finish();
    if (argc > 1 && std::string (argv[1]) == "--near")
    {
        std::map<std::string, std::vector<double>> pictures; for (const auto& d : Subject::all()) pictures[d->info.id] = portrait (*d);
        for (const auto& id : kWinds) { std::vector<std::pair<double, std::string>> n; for (const auto& [other, p] : pictures) if (other != id) n.push_back ({ between (pictures[id], p), other }); std::sort (n.begin(), n.end()); std::printf ("%-17s", id.c_str()); for (size_t k = 0; k < 4; ++k) std::printf ("  %s %.2f", n[k].second.c_str(), n[k].first); std::printf ("\n"); }
        return 0;
    }

    section ("Eight circuits once more on paper, 15 frequencies and settings each");
    checkTheory ({ { "drive.papagayo", papagayo, { "gain", "bass", "middle", "treble", "volume" } }, { "drive.tehuano", tehuano, { "gain", "bass", "middle", "treble", "volume" } }, { "drive.williwaw", williwaw, { "drive", "bass", "middle", "treble", "volume" } },
                   { "drive.buran", buran, { "dist", "low", "high", "level" } }, { "drive.harmattan", harmattan, { "grunge", "butt", "face", "loud" } }, { "drive.solano", solano, { "drive", "bass", "treble", "level" } },
                   { "drive.norther", norther, { "gain", "tone", "volume" } }, { "drive.tramontane", tramontane, { "gain", "tone", "volume" } } });

    section ("What each is known for");
    double height = 0.0;
    {
        Subject s ("drive.simoom"); const double low = peakHz (s, [&] (bool up) { s.set ("low", up ? 10.0 : 5.0); }, 40.0, 400.0, height); within ("simoom: Low works at, Hz (107 by its parts)", low, 95.0, 120.0); within ("  and lifts, dB", height, 8.0, 26.0);
        s.defaults(); const double mid = peakHz (s, [&] (bool up) { s.set ("mid", up ? 10.0 : 5.0); }, 400.0, 3000.0, height); within ("  Mid at, Hz (1017 by its parts)", mid, 920.0, 1120.0); within ("  and lifts, dB", height, 6.0, 26.0);
        s.defaults(); within ("  Gain at 10 as on the original: breaks up from, V", onset (s), 0.0, 0.004);
    }
    {
        Subject s ("drive.harmattan"); s.set ("grunge", 10.0); within ("harmattan: full Grunge breaks up from, V", onset (s), 0.0, 0.002); s.defaults(); const double low = peakHz (s, [&] (bool up) { s.set ("butt", up ? 10.0 : 5.0); }, 40.0, 400.0, height); within ("  Butt works at, Hz (128 by its parts)", low, 112.0, 145.0); within ("  and lifts, dB", height, 8.0, 26.0);
    }
    {
        Subject s ("drive.buran"); s.set ("dist", 8.0); within ("buran: uneven diodes inside, even ones behind: second harmonic of a soft note, dB", harmonic (s, 0.01, 2), -60.0, -12.0); s.defaults(); const double low = peakHz (s, [&] (bool up) { s.set ("low", up ? 10.0 : 5.0); }, 40.0, 400.0, height); within ("  Low works at, Hz (88 by its parts)", low, 78.0, 100.0); within ("  and lifts, dB", height, 10.0, 28.0);
    }
    {
        Subject g ("drive.papagayo"), h ("drive.tehuano"); within ("papagayo: tight, dB of 100 Hz below 1500 Hz", gain (g, 1500.0) - gain (g, 100.0), 10.0, 30.0); within ("  and tighter than tehuano, dB", (gain (g, 1500.0) - gain (g, 100.0)) - (gain (h, 1500.0) - gain (h, 100.0)), 3.0, 25.0);
        for (auto* s : { &g, &h }) { const double off = gain (*s, 300.0); s->set ("aggression", 2.0); s->run (Samples (4800, 0.0f)); within (s->info().id + ": Aggression on red adds, dB at 300 Hz", gain (*s, 300.0) - off, 10.0, 19.0); }
    }
    {
        Subject s ("drive.williwaw"); s.set ("drive", 0.0); const double least = gain (s, 700.0); s.set ("drive", 10.0); within ("williwaw: one control on two stages, from end to end, dB", gain (s, 700.0) - least, 35.0, 90.0);
    }
    {
        Subject s ("drive.norther"); const auto voice = [&] (int v) { s.defaults(); s.set ("voice", v); s.run (Samples (4800, 0.0f)); return loudest (s, 0.5); }; const double open = voice (0), led = voice (1), uneven = voice (3), silicon = voice (4), schottky = voice (5), zener = voice (7);
        yes ("norther: loudness in the order of what the voices let pass: open, zener, LED, uneven, silicon, Schottky", open >= zener && zener > led && led > uneven && uneven > silicon && silicon > schottky); within ("  from the loudest to the quietest, dB", db (open / schottky), 8.0, 24.0);
        s.defaults(); s.set ("bandwidth", 0.0); const double thin = lowNote (s); s.set ("bandwidth", 7.0); s.run (Samples (9600, 0.0f)); within ("  Bandwidth 8 lets in more bass than 1, dB at 100 Hz", lowNote (s) - thin, 10.0, 40.0);
        s.defaults(); const double plain = gain (s, 700.0); s.set ("boost-on", 1.0); s.set ("boost", 10.0); s.run (Samples (9600, 0.0f)); within ("  Boost adds, dB", gain (s, 700.0) - plain, 8.0, 30.0);
    }
    {
        Subject s ("drive.solano"); const double low = peakHz (s, [&] (bool up) { s.set ("bass", up ? 10.0 : 5.0); }, 30.0, 400.0, height); within ("solano: Bass works at, Hz (81 by its parts)", low, 72.0, 92.0); s.defaults(); const double high = peakHz (s, [&] (bool up) { s.set ("treble", up ? 10.0 : 5.0); }, 500.0, 6000.0, height); within ("  Treble at, Hz (1730 by its parts)", high, 1550.0, 1950.0);
    }
    {
        Subject s ("drive.zephyr"); s.set ("clean", 0.0); within ("zephyr: the overdrive alone, %", harmonics (s, 0.1), 3.0, 40.0); s.set ("clean", 10.0); within ("  the clean way alone, %", harmonics (s, 0.1), 0.0, 0.1); s.set ("volume", 10.0); s.set ("clean", 5.0); const auto mix = harmonics (s, 0.1); within ("  both together, %", mix, 0.1, 8.0);
    }
    {
        Subject s ("drive.cierzo"); s.set ("volume", 10.0); s.set ("crunch", 10.0); s.set ("tone", 0.0); const double most = loudest (s, 1.0); s.set ("channel", 1.0); s.set ("high-gain", 10.0); s.run (Samples (4800, 0.0f)); within ("cierzo: both channels end at the same LEDs, dB apart", db (loudest (s, 1.0) / most), -1.0, 1.5);
        s.defaults(); const double crunch = gain (s, 700.0); s.set ("channel", 1.0); s.run (Samples (4800, 0.0f)); within ("  High Gain over Crunch at the same place, dB", gain (s, 700.0) - crunch, 6.0, 24.0); s.defaults(); const double plain = gain (s, 700.0); s.set ("boost-on", 1.0); s.set ("boost", 10.0); s.run (Samples (4800, 0.0f)); within ("  Boost adds, dB", gain (s, 700.0) - plain, 15.0, 30.0);
    }
    {
        Subject s ("drive.kona"); const double tight = loudest (s, 0.3); s.set ("crunch", 1.0); s.run (Samples (4800, 0.0f)); within ("kona: Crunch is louder, dB", db (loudest (s, 0.3) / tight), 2.0, 12.0);
    }
    {
        Subject s ("drive.tramontane"); const double thin = lowNote (s); s.set ("bass", 1.0); s.run (Samples (4800, 0.0f)); within ("tramontane: Bass Boost adds, dB at 100 Hz", lowNote (s) - thin, 6.0, 18.0); s.defaults(); within ("  no diodes: second harmonic of a soft note, dB", harmonic (s, 0.02, 2), -60.0, -20.0); within ("    and over the third, dB", harmonic (s, 0.02, 2) - harmonic (s, 0.02, 3), 3.0, 60.0);
    }
    {
        Subject s ("drive.foehn"); s.set ("overdrive", 1.0); within ("foehn: low Overdrive is clean with a stroke of 0.05 V, %", harmonics (s, 0.05), 0.0, 3.0); s.set ("overdrive", 10.0); within ("  and rough at the end, %", harmonics (s, 0.3), 12.0, 60.0); s.defaults(); const double in = gain (s, 500.0) - gain (s, 100.0); s.set ("tone-on", 0.0); s.run (Samples (9600, 0.0f)); within ("  past the tone control the middle is not taken out, dB", (gain (s, 500.0) - gain (s, 100.0)) - in, 3.0, 25.0);
    }
    {
        Subject s ("drive.mistral"); within ("mistral: the loudspeaker, dB of 8 kHz below 1 kHz", gain (s, 1000.0) - gain (s, 8000.0), 20.0, 60.0); const double edge = gain (s, 4000.0); s.set ("edge", 1.0); s.run (Samples (4800, 0.0f)); within ("  Speaker Edge adds, dB at 4 kHz", gain (s, 4000.0) - edge, 1.0, 15.0);
        s.defaults(); const double top = gain (s, 3000.0) - gain (s, 150.0); s.set ("presence", 10.0); within ("  Presence Drive pushes the treble more than the bass, dB", (gain (s, 3000.0) - gain (s, 150.0)) - top, 3.0, 30.0);
    }

    if (argc > 1 && std::string (argv[1]) == "--short") { checkContract (first, first + 3); return checkFolding (first, first + 3); }
    section ("Not the same block twice: the nearest of all drives");
    {
        std::map<std::string, std::vector<double>> pictures; for (const auto& d : Subject::all()) pictures[d->info.id] = portrait (*d);
        for (const auto& id : kWinds) { double d = 1.0e9; std::string near; for (const auto& [other, p] : pictures) if (other != id) if (const double e = between (pictures[id], p); e < d) { d = e; near = other; } within (id + ": from " + near + ", dB", d, 1.2, 100.0); }
    }

    checkContract (first, last);
    return checkFolding (first, last);
}
