// The drives of IconDrivesA.cpp against answers that do not come from the solver: every circuit is
// put on paper once more, part by part from its schematic, and solved for small signals with complex
// numbers; then what each of them is known for, as a number; then the contract of the family, the
// folding, and how far each is from its nearest neighbour.
//   DriveTestIconsA            checks
//   DriveTestIconsA --near     the distances to the five nearest of all drives
#include "DriveTestContractCheck.h"
#include "DriveTestFoldingCheck.h"
#include "DriveTestFormulas.h"
#include "DriveTestPaper.h"

#include <functional>
#include <map>

using namespace drivetest;

namespace
{
constexpr double kBuffer = 75.0;                  // what an emitter follower at 0.35 mA leaves in series; follow() adds the 10 k below it
constexpr double kBase = 501.0 * 5.0e3;           // what its base takes with 10 k below it and 10 k behind it
const double kPower = 1.81 * kVt / 7.0e-9, kGermanium = 1.35 * kVt / 2.0e-7;

// Behind the clipper of the three with bass and treble around an op-amp: node a to node b, inverting.
void baxandall (Paper& s, int a, int b, int first, double bass, double treble)
{
    const int j = first, k = first + 1, l = first + 2, m = first + 3, p = first + 4, q = first + 5, n = first + 6;
    s.r (a, j, 4.7e3); s.p (k, l, j, 50.0e3, bass); s.c (j, l, 33.0e-9); s.c (k, l, 33.0e-9); s.r (k, b, 4.7e3); s.r (l, m, 33.0e3);
    s.c (a, p, 4.7e-9); s.p (q, n, p, 50.0e3, treble); s.c (q, b, 4.7e-9); s.r (n, m, 10.0e3); s.amp (0, m, b, jrc());
}
Cx scoria (const Knobs& k)
{
    Paper s (30); s.c (1, 2, 10.0e-9); s.r (2, 0, 1.0e6); s.amp (2, 3, 4, tl()); s.c (3, 4, 100.0e-12); s.c (3, 5, 47.0e-9); s.r (5, 0, 3.3e3); s.r (3, 6, 3.3e3); s.p (6, 4, 7, 100.0e3, k[0]);
    s.c (7, 8, 68.0e-9); s.r (8, 9, 10.0e3); s.amp (0, 9, 10, tl()); s.c (9, 10, 47.0e-12); s.r (9, 10, 680.0e3); s.c (10, 11, 100.0e-9); s.r (11, 12, 10.0e3); s.r (12, 0, silicon() / 2.0);
    s.c (12, 13, 22.0e-9); s.r (12, 14, 6.8e3); s.c (14, 15, 220.0e-9); s.c (14, 16, 22.0e-9); s.p (15, 17, 13, 25.0e3, k[3]); s.r (16, 15, pot (100.0e3, audioUp (k[1]))); s.r (16, 0, 1.0e3);
    s.amp (17, 18, 19, tl()); s.r (18, 19, 220.0e3); s.c (18, 19, 2.2e-9); s.c (18, 20, 220.0e-9); s.r (20, 0, 47.0e3); s.r (19, 21, 100.0); s.r (21, 22, 33.0e3); s.r (22, 23, 33.0e3); s.c (21, 23, 1.0e-9);
    s.c (21, 24, 100.0e-9); s.c (22, 25, 47.0e-9); s.r (24, 0, pot (100.0e3, k[2])); s.r (25, 0, pot (100.0e3, 1.0 - k[2])); s.c (23, 26, 220.0e-9); s.r (26, 27, 100.0e3); s.amp (0, 27, 28, tl()); s.r (27, 28, 100.0e3); s.c (27, 28, 1.0e-9);
    return s.at (28) * audioUp (k[4]);
}
Cx marram (const Knobs& k)
{
    Paper s (16); s.c (1, 2, 10.0e-9); s.r (2, 0, 1.0e6); s.amp (2, 3, 4, tl()); s.c (3, 5, 10.0e-6); s.r (5, 0, 220.0 + pot (50.0e3, 1.0 - reverse (k[0]))); s.r (3, 6, 100.0e3); s.r (4, 6, 10.0e3); s.c (6, 7, 82.0e-9); s.r (7, 0, 1.0e3);
    s.r (4, 8, 10.0e3); s.c (8, 0, 22.0e-9); s.p (6, 9, 8, 50.0e3, k[1]); s.c (9, 10, 47.0e-9); s.p (0, 11, 10, 50.0e3, audioUp (k[2])); s.r (11, 0, 1.001e6);
    return s.at (11);
}
Cx larkspur (const Knobs& k)
{
    Paper s (24); s.c (1, 2, 22.0e-9); s.r (2, 3, 1.0e3); s.r (3, 0, 1.0e6); s.follow (3, 4, 1.0, kBuffer, kBase); s.c (4, 5, 1.0e-6); s.r (5, 0, 10.0e3); s.amp (5, 6, 7, jrc()); s.c (6, 7, 51.0e-12); s.c (6, 8, 68.0e-9); s.r (8, 0, 4.7e3);
    s.r (6, 7, 22.0e3 + pot (500.0e3, k[0]) + 1.0); s.r (6, 7, 1.0 / (1.6e-14 / kVt + 1.0 / (kPower + kVt / 1.6e-14)));
    s.r (7, 9, 1.0e3); s.c (9, 0, 220.0e-9); s.r (9, 0, 10.0e3); s.p (9, 10, 11, 25.0e3, k[1]); s.c (10, 12, 220.0e-9); s.r (12, 0, 220.0); s.amp (9, 11, 13, jrc()); s.r (11, 13, 1.0e3);
    s.c (13, 14, 1.0e-6); s.r (14, 15, 1.0e3); s.p (0, 16, 15, 100.0e3, k[2]); s.c (16, 17, 100.0e-9); s.r (17, 0, 510.0e3); s.follow (17, 18, 1.0, kBuffer + 100.0); s.r (18, 0, 82.0e3);
    return s.at (18);
}
Cx bramble (const Knobs& k)
{
    Paper s (36); s.r (1, 2, 1.0e3); s.c (2, 3, 22.0e-9); s.r (3, 0, 470.0e3); s.follow (3, 4, 1.0, kBuffer, kBase); s.c (4, 5, 1.0e-6); s.r (5, 0, 10.0e3); s.amp (5, 6, 7, jrc()); s.c (6, 7, 47.0e-12); s.c (6, 8, 47.0e-9); s.r (8, 0, 4.7e3); s.r (6, 7, 10.0e3 + pot (1.0e6, k[0])); s.r (6, 7, silicon());
    s.r (7, 9, 1.0e3); s.c (9, 0, 220.0e-9); s.r (9, 0, 10.0e3); s.r (9, 10, 1.0e3); s.c (10, 11, 220.0e-9); s.r (11, 0, 220.0); s.r (10, 12, 18.0e3); s.amp (9, 12, 13, jrc()); s.r (12, 13, 1.0e3);
    s.c (13, 14, 1.0e-6); s.r (14, 15, 1.0e3); s.r (15, 16, 47.0e3); s.r (15, 16, pot (100.0e3, 1.0 - k[3])); s.c (16, 17, 100.0e-9); s.r (17, 18, 10.0e3); s.amp (0, 18, 19, jrc()); s.c (18, 19, 150.0e-12); s.r (18, 19, 47.0e3);
    baxandall (s, 19, 20, 21, k[2], k[1]); s.c (20, 28, 1.0e-6); s.p (0, 29, 28, 100.0e3, k[3]); s.c (29, 30, 100.0e-9); s.r (30, 0, 470.0e3); s.follow (30, 31, 1.0, kBuffer + 470.0); s.r (31, 0, 100.0e3);
    return s.at (31);
}
Cx sumac (const Knobs& k)
{
    Paper s (28); s.r (1, 2, 10.0e3); s.c (2, 3, 22.0e-9); s.r (3, 0, 1.0e6); s.follow (3, 4, 1.0, kBuffer, kBase); s.c (4, 5, 47.0e-9); s.r (5, 6, 10.0e3); s.amp (0, 6, 7, jrc()); s.c (6, 7, 150.0e-12); s.r (6, 7, 47.0e3 + pot (1.0e6, k[0])); s.r (6, 7, silicon());
    s.r (7, 8, 1.0e3); s.c (8, 0, 100.0e-9); baxandall (s, 8, 9, 10, k[2], k[1]); s.c (9, 18, 1.0e-6); s.p (0, 19, 18, 100.0e3, k[3]); s.c (19, 20, 100.0e-9); s.r (20, 0, 470.0e3); s.follow (20, 21, 1.0, kBuffer + 470.0); s.r (21, 0, 100.0e3);
    return s.at (21);
}
Cx tamarisk (const Knobs& k)
{
    Paper s (28); s.r (1, 2, 10.0e3); s.c (2, 3, 1.0e-6); s.r (3, 0, 1.0e6); s.follow (3, 4, 1.0, kBuffer, 501.0 * 6.9e3); s.c (4, 5, 1.0e-6); s.r (5, 6, 22.0e3); s.amp (0, 6, 7, jrc()); s.c (6, 7, 150.0e-12); s.r (6, 7, 47.0e3 + pot (250.0e3, k[0])); s.r (6, 7, 1.5 * silicon());
    baxandall (s, 7, 9, 10, k[2], k[1]); s.c (9, 18, 1.0e-6); s.p (0, 19, 18, 100.0e3, k[3]); s.c (19, 20, 100.0e-9); s.r (20, 0, 470.0e3); s.follow (20, 21, 1.0, kBuffer + 470.0); s.r (21, 0, 100.0e3);
    return s.at (21);
}
Cx tephra (const Knobs& k)
{
    Paper s (40); s.c (1, 2, 22.0e-9); s.r (2, 0, 330.0e3); s.r (2, 3, 10.0e3); s.c (3, 0, 47.0e-12); s.amp (3, 4, 5, tl()); s.r (4, 0, 22.0e3); s.r (4, 5, 39.0e3); s.c (5, 6, 10.0e-9); s.r (6, 0, 4.7e3 + pot (100.0e3, 1.0 - reverse (k[1]))); s.r (6, 7, 10.0e3); s.c (7, 0, 1.0e-9);
    s.amp (7, 8, 9, tl()); s.r (8, 10, 22.0e3); s.c (10, 0, 100.0e-9); s.c (8, 9, 47.0e-12); s.r (8, 9, 22.0e3 + pot (1.0e6, audioUp (k[0]))); s.c (9, 11, 47.0e-9); s.r (11, 12, 22.0e3); s.amp (0, 12, 13, tl()); s.r (12, 13, 220.0e3); s.r (12, 14, 22.0e3); s.c (14, 13, 120.0e-12); s.r (14, 13, silicon());
    s.r (13, 15, 27.0e3); s.amp (0, 15, 16, tl()); s.r (15, 17, 10.0e3); s.c (17, 16, 220.0e-12); s.r (17, 16, pot (100.0e3, k[6])); s.r (16, 18, pot (10.0e3, 1.0 - reverse (k[4])) + 2.2e3); s.c (18, 0, 10.0e-9); s.p (19, 20, 18, 100.0e3, k[3]); s.c (19, 0, 4.7e-9);
    s.amp (20, 21, 22, tl()); s.c (21, 22, 22.0e-9); s.r (21, 23, 33.0e3); s.r (23, 22, 33.0e3); s.c (23, 24, 220.0e-9); s.r (24, 0, pot (100.0e3, 1.0 - reverse (k[2]))); s.r (22, 25, 2.2e3); s.p (0, 26, 25, 50.0e3, audioUp (k[5])); s.r (26, 0, 470.0e3);
    return s.at (26) * 1.0e6 / 1.0022e6;
}
Cx gneiss (const Knobs& k)
{
    const Cx chip = open (3.0e5, 1.5e7); Paper s (26); s.c (1, 2, 22.0e-9); s.r (2, 0, 470.0e3); s.r (2, 3, 1.0e3); s.c (3, 0, 220.0e-12); s.amp (3, 4, 5, chip); s.c (4, 5, 100.0e-12); s.r (4, 6, 1.1e3); s.c (6, 0, 150.0e-9); s.p (4, 5, 7, 100.0e3, k[0]);
    s.c (7, 8, 100.0e-9); s.r (8, 9, 6.81e3); s.amp (0, 9, 10, chip); s.c (9, 10, 100.0e-12); s.r (9, 10, 1.0e6); s.c (10, 11, 2.2e-6); s.r (11, 12, 470.0); s.r (12, 0, 10.0e6);
    s.r (12, 13, pot (25.0e3, 1.0 - k[1])); s.c (13, 0, 1.2e-9); s.r (13, 14, 6.81e3); s.r (14, 15, 3.92e3); s.c (15, 0, 18.0e-9); s.c (14, 16, 1.0e-6); s.r (16, 0, 1.0e6);
    return s.at (16) * audioUp (k[2]);
}
Cx verbena (const Knobs& k)
{
    const Cx chip = open (3.2e5, 4.0e6); Paper s (30); s.c (1, 2, 22.0e-9); s.r (2, 3, 1.0e3); s.r (3, 0, 510.0e3); s.follow (3, 4, 1.0, kBuffer + 220.0, 501.0 * 9.9e3); s.c (4, 5, 1.0e-6); s.r (5, 0, 1.0e6); s.amp (5, 6, 7, chip); s.c (6, 7, 51.0e-12); s.r (6, 8, 2.7e3); s.c (8, 0, 220.0e-9); s.r (6, 7, pot (500.0e3, audioUp (k[0]))); s.r (6, 7, silicon());
    s.r (7, 9, 47.0e3); s.c (9, 10, 68.0e-9); s.r (10, 0, pot (50.0e3, audioUp (k[2]))); s.c (10, 0, 15.0e-9); s.c (9, 11, 33.0e-9); s.r (11, 0, 10.0e3 + pot (250.0e3, audioUp (k[1]))); s.c (7, 12, 330.0e-12); s.p (11, 13, 12, 250.0e3, audioUp (k[3])); s.r (13, 0, 1.0e6);
    s.amp (13, 14, 15, chip); s.r (14, 16, 10.0e3); s.c (16, 0, 1.0e-6); s.c (14, 15, 1.0e-9); s.r (14, 15, 47.0e3); s.c (15, 17, 1.0e-6); s.r (17, 18, 1.0e3); s.p (0, 19, 18, 100.0e3, k[4]); s.c (19, 20, 100.0e-9); s.r (20, 0, 510.0e3); s.follow (20, 21, 1.0, kBuffer + 470.0); s.r (21, 0, 100.0e3);
    return s.at (21);
}
Cx catkin (const Knobs& k)
{
    // The JFET: its source finds the place where it hands on what 10 k take.
    double lo = 0.0, hi = 0.8; const auto id = [] (double v, double source) { return 6.0e-4 * std::pow (1.0 - v / 0.8, 2.0) * (1.0 + 0.01 * (8.7 - source)); };
    for (int i = 0; i < 60; ++i) { const double v = 0.5 * (lo + hi); (id (v, 4.35 + v) > (4.35 + v) / 10.0e3 ? lo : hi) = v; }
    const double gm = 2.0 * id (lo, 4.35 + lo) / (0.8 - lo);
    Paper s (32); s.r (1, 2, 1.0e3); s.c (2, 0, 120.0e-12); s.c (2, 3, 47.0e-9); s.r (3, 0, 1.0e6); s.follow (3, 4, 1.0, 1.0 / gm); s.r (4, 0, 10.0e3); s.c (4, 5, 470.0e-9); s.r (5, 0, 100.0e3);
    s.amp (5, 6, 7, jrc()); s.c (6, 7, 220.0e-12); s.r (6, 8, 1.0e3); s.c (8, 0, 220.0e-9); s.r (6, 7, 10.0e3 + pot (100.0e3, k[0])); s.r (6, 7, 0.5 * silicon()); s.r (7, 9, 5.0e3); s.c (9, 0, 47.0e-9); s.r (9, 0, 100.0e3); s.p (9, 10, 11, 100.0e3, k[2]); s.c (10, 12, 47.0e-9); s.r (12, 0, 1.0e3); s.amp (9, 11, 13, jrc()); s.r (11, 13, 5.0e3);
    s.r (13, 14, 22.0e3); s.p (14, 15, 16, 100.0e3, k[1]); s.c (15, 17, 470.0e-9); s.r (17, 18, 1.0e3); s.c (17, 19, 47.0e-9); s.r (19, 0, 100.0e3); s.follow (19, 18, 1.0075, kBuffer, 201.0 * 10.0e3); s.r (18, 0, 10.0e3); s.amp (14, 16, 20, jrc()); s.r (16, 20, 22.0e3); s.c (16, 20, 47.0e-12);
    s.c (20, 21, 10.0e-6); s.p (0, 22, 21, 100.0e3, audioUp (k[3])); s.c (22, 23, 1.0e-6); s.r (23, 0, 100.0e3); s.follow (23, 24, 1.0, kBuffer + 100.0, 201.0 * 9.0e3); s.r (24, 0, 100.0e3);
    return s.at (24);
}
Cx teasel (const Knobs& k)
{
    const Cx chip = open (1.0e6, 8.0e6); Paper s (18); s.c (1, 2, 47.0e-9); s.r (2, 0, 430.0e3); s.amp (2, 3, 4, chip); s.c (3, 4, 100.0e-12); s.r (3, 4, 5.6e3 + pot (500.0e3, audioUp (k[0]))); s.r (3, 4, 1.0 / (1.0 / (3.0 * silicon()) + 1.0 / (2.0 * silicon())));
    s.r (3, 5, 3.3e3); s.c (5, 0, 47.0e-9); s.r (5, 6, 12.0e3); s.c (6, 0, 470.0e-9); s.r (4, 7, 5.6e3); s.c (7, 0, 10.0e-9); s.amp (7, 8, 9, chip); s.r (8, 9, 4.7e3); s.r (8, 0, 3.9e3); s.c (9, 10, 1.0e-6); s.r (10, 11, 3.3e3); s.r (11, 12, pot (10.0e3, audioUp (k[1]))); s.c (12, 0, 220.0e-9); s.p (0, 13, 11, 100.0e3, audioUp (k[2]));
    return s.at (13);
}
Cx mimosa (const Knobs& k)
{
    Paper s (18); s.c (1, 2, 47.0e-9); s.c (2, 0, 22.0e-12); s.r (2, 0, 1.0e6); s.amp (2, 3, 4, jrc()); s.c (3, 4, 47.0e-12); s.r (3, 4, 3.3e3 + pot (500.0e3, k[0])); s.r (3, 4, silicon()); s.r (3, 5, 9.1e3); s.r (3, 5, 680.0 + pot (10.0e3, k[4])); s.c (5, 0, 47.0e-9); s.r (5, 6, pot (50.0e3, 1.0 - k[1])); s.c (6, 0, 1.0e-6);
    s.r (4, 7, 1.2e3 + pot (10.0e3, 1.0 - k[2])); s.c (7, 0, 47.0e-9); s.amp (7, 8, 9, jrc()); s.r (8, 0, 3.3e3); s.r (8, 9, 3.3e3); s.c (8, 9, 150.0e-12); s.c (9, 10, 1.0e-6); s.p (0, 11, 10, 10.0e3, k[3]);
    return s.at (11);
}
Cx yucca (const Knobs& k)
{
    const Cx chip = open (3.0e5, 1.5e7); Paper s (16); s.c (1, 2, 47.0e-9); s.r (2, 0, 1.0e6); s.amp (2, 3, 4, chip); s.r (3, 5, 1.0e3); s.c (5, 0, 220.0e-9); s.r (3, 4, 10.0e3 + pot (100.0e3, k[0])); s.r (3, 4, silicon() / 1.5);
    s.r (4, 6, 1.0e3); s.c (6, 0, 150.0e-9); s.p (6, 7, 8, 5.0e3, k[1]); s.c (7, 9, 150.0e-9); s.r (9, 0, 470.0); s.amp (6, 8, 10, chip); s.r (8, 10, 1.0e3); s.c (10, 11, 1.0e-6); s.p (0, 12, 11, 100.0e3, audioUp (k[2]));
    return s.at (12);
}
Cx clover (const Knobs& k)
{
    const Cx chip = open (2.0e5, 9.0e6); Paper s (22); s.c (1, 2, 4.7e-9); s.r (2, 0, 360.0e3); s.r (2, 3, 6.8e3); s.amp (3, 4, 5, chip); s.c (4, 5, 100.0e-12); s.r (4, 5, 3.0e3 + pot (500.0e3, audioUp (k[0]))); s.r (4, 6, 1.0e3); s.c (6, 0, 220.0e-9); s.r (6, 7, 5.6e3); s.c (7, 0, 22.0e-6);
    s.c (5, 8, 1.0e-6); s.r (8, 9, 2.0e3); s.r (9, 0, kPower / 2.0); s.c (9, 10, 22.0e-9); s.r (10, 4, pot (50.0e3, k[1]) + 15.0e3); s.r (9, 11, 10.0e3); s.c (11, 0, 22.0e-9); s.c (11, 12, 4.7e-9); s.r (12, 4, 150.0e3);
    s.c (11, 13, 22.0e-9); s.r (13, 0, 1.0e6); s.amp (13, 14, 15, chip); s.c (14, 15, 1.0e-9); s.r (14, 15, 5.6e3); s.r (14, 16, 2.7e3); s.c (16, 0, 22.0e-6); s.c (15, 17, 1.0e-6); s.r (17, 18, 47.0e3); s.c (17, 18, 4.7e-9); s.p (0, 19, 18, 50.0e3, k[2]);
    return s.at (19);
}

} // namespace

int main (int argc, char** argv)
{
    size_t first = 0; while (first < Subject::all().size() && Subject::all()[first]->info.id != "drive.scoria") ++first;
    const size_t last = first + 17; yes ("all seventeen are there, one after the other", last <= Subject::all().size() && Subject::all()[last - 1]->info.id == "drive.sprig");
    if (argc > 1 && std::string (argv[1]) == "--near")
    {
        std::map<std::string, std::vector<double>> pictures; for (const auto& d : Subject::all()) pictures[d->info.id] = portrait (*d);
        for (size_t i = first; i < last; ++i) { const auto& id = Subject::all()[i]->info.id; std::vector<std::pair<double, std::string>> n; for (const auto& [other, p] : pictures) if (other != id) n.push_back ({ between (pictures[id], p), other }); std::sort (n.begin(), n.end()); std::printf ("%-15s", id.c_str()); for (size_t k = 0; k < 5; ++k) std::printf ("  %s %.2f", n[k].second.c_str(), n[k].first); std::printf ("\n"); }
        return 0;
    }

    section ("The circuits once more on paper, 15 frequencies and settings each");
    { Subject s ("drive.gneiss"); s.set ("voice", 0.0); }
    checkTheory ({ { "drive.scoria", scoria, { "gain", "bass", "contour", "treble", "volume" } }, { "drive.marram", marram, { "drive", "presence", "level" } }, { "drive.larkspur", larkspur, { "drive", "tone", "volume" } },
                   { "drive.bramble", bramble, { "gain", "treble", "bass", "volume" } }, { "drive.sumac", sumac, { "gain", "treble", "bass", "volume" } }, { "drive.tamarisk", tamarisk, { "gain", "treble", "bass", "volume" } },
                   { "drive.tephra", tephra, { "gain", "tight", "bass", "treble", "presence", "volume", "trim" } }, { "drive.gneiss", gneiss, { "distortion", "tone", "level" } }, { "drive.verbena", verbena, { "distortion", "bass", "middle", "treble", "level" } },
                   { "drive.catkin", catkin, { "gain", "low", "high", "level" } }, { "drive.teasel", teasel, { "drive", "freq", "loudness" } }, { "drive.mimosa", mimosa, { "gain", "bass", "treble", "volume", "trim" } },
                   { "drive.yucca", yucca, { "drive", "glass", "volume" } }, { "drive.clover", clover, { "drive", "focus", "volume" } } });

    section ("What each is known for");
    {
        Subject s ("drive.scoria"); double height = 0.0; const double hz = peakHz (s, [&] (bool scooped) { s.set ("contour", scooped ? 0.0 : 10.0); }, 150.0, 2500.0, height);
        within ("scoria: Contour digs near, Hz", hz, 300.0, 900.0); within ("  how deep, dB", height, 12.0, 40.0);
        s.defaults(); s.set ("gain", 10.0); within ("  full Gain breaks up from, V", onset (s), 0.0, 0.004);
    }
    {
        Subject s ("drive.marram"); s.set ("drive", 5.0); const double low = onset (s, 150.0), high = onset (s, 1500.0);
        within ("marram: the top of a note breaks up before its bottom, dB", db (low / high), 6.0, 30.0);
        s.set ("level", 10.0); s.set ("presence", 0.0); s.set ("drive", 10.0); within ("  even harmonics, the supply is not the same way off on both sides, dB", harmonic (s, 0.2, 2), -40.0, -6.0);
        s.set ("mode", 1.0); s.run (Samples (4800, 0.0f)); const double soft = harmonic (s, 0.2, 2); s.set ("mode", 0.0); s.run (Samples (4800, 0.0f)); within ("  fewer of them in Bluesberry, dB", harmonic (s, 0.2, 2) - soft, 1.0, 40.0);
        s.defaults(); s.set ("drive", 0.0); within ("  no drive at all: 9.5 dB over the input at most, dB", gain (s, 1000.0), -20.0, 12.0);
    }
    {
        Subject s ("drive.larkspur"); s.set ("drive", 2.0); const double without = gain (s, 800.0); s.set ("boost-on", 1.0); s.set ("boost", 10.0); s.run (Samples (4800, 0.0f)); within ("larkspur: Boost adds, dB", gain (s, 800.0) - without, 6.0, 25.0);
        s.defaults(); const double pair = loudest (s, 0.5); s.set ("mode", 2.0); s.run (Samples (4800, 0.0f)); within ("  Comp-Cut is louder, dB", db (loudest (s, 0.5) / pair), 6.0, 24.0);
        s.defaults(); s.set ("drive", 5.0); within ("  uneven diodes: second harmonic, dB", harmonic (s, 0.1, 2), -40.0, -8.0);
        s.defaults(); s.set ("drive", 5.0); const double hump = gain (s, 700.0) - 0.5 * (gain (s, 150.0) + gain (s, 3000.0)); s.set ("mode", 1.0); s.run (Samples (4800, 0.0f)); within ("  Flat Mids takes off the hump, dB", hump - (gain (s, 700.0) - 0.5 * (gain (s, 150.0) + gain (s, 3000.0))), 1.0, 20.0);
    }
    for (const auto& [id, hz1, hz2] : { std::tuple { "drive.bramble", 60.0, 6000.0 }, std::tuple { "drive.sumac", 60.0, 6000.0 }, std::tuple { "drive.tamarisk", 60.0, 6000.0 } })
    {
        Subject s (id); const auto turn = [&] (const char* knob, double hz) { s.defaults(); s.set (knob, 10.0); const double up = gain (s, hz); s.set (knob, 0.0); const double down = gain (s, hz); s.set (knob, 5.0); const double mid = gain (s, hz); return std::pair { up - mid, mid - down }; };
        const auto bass = turn ("bass", hz1), treble = turn ("treble", hz2); within (std::string (id) + ": Bass lifts, dB", bass.first, 8.0, 20.0); close ("  and cuts as much", bass.second, bass.first, 2.0); within ("  Treble lifts, dB", treble.first, 6.0, 20.0); close ("  and cuts as much", treble.second, treble.first, 2.0);
    }
    {
        Subject r ("drive.tamarisk"); r.set ("volume", 10.0); r.set ("gain", 0.0); within ("tamarisk: least gain, dB", gain (r, 1000.0), 4.0, 8.0); r.set ("gain", 10.0); within ("  most gain, published 20 dB and more", gain (r, 1000.0), 19.0, 25.0);
        r.defaults(); r.set ("gain", 0.0); within ("  clean with a stroke of 0.3 V, %", harmonics (r, 0.3), 0.0, 1.0);
        Subject n ("drive.bramble"), o ("drive.bramble"); o.set ("clip", 1.0); o.run (Samples (4800, 0.0f)); n.set ("gain", 6.0); o.set ("gain", 6.0); within ("bramble: two diodes each way are louder than one, dB", db (loudest (n, 0.5) / loudest (o, 0.5)), 3.0, 7.0);
    }
    {
        Subject s ("drive.tephra"); s.set ("gain", 10.0); within ("tephra: full Gain breaks up from, V", onset (s), 0.0, 0.003); s.defaults(); const double loose = gain (s, 100.0) - gain (s, 1000.0); s.set ("tight", 10.0); within ("  Tight takes the bass off, dB at 100 Hz", loose - (gain (s, 100.0) - gain (s, 1000.0)), 6.0, 24.0);
        Subject g ("drive.gneiss"); g.set ("distortion", 10.0); within ("gneiss: full Distortion breaks up from, V", onset (g), 0.0, 0.002); std::vector<double> loud; for (int v = 0; v < 3; ++v) { g.set ("voice", v); g.run (Samples (4800, 0.0f)); loud.push_back (loudest (g, 0.3)); }
        yes ("  Germanium is the quietest voice", loud[2] < loud[0] && loud[2] < loud[1]);
    }
    {
        Subject s ("drive.saffron"), o ("drive.poppy"); s.set ("level", 10.0); o.set ("level", 10.0); s.set ("drive", 0.0); o.set ("drive", 0.0); double a = 0.0, b = 0.0; for (double v : { 0.5, 1.0, 2.0, 4.0 }) { a = std::max (a, loudest (s, v)); b = std::max (b, loudest (o, v)); }
        within ("saffron: how much more comes out than of the Overdriver, dB", db (a / b), 2.0, 9.0); double cleanA = 0.0, cleanB = 0.0; for (double v = 0.02; v < 4.0; v *= 1.1) { if (harmonics (s, v) < 3.0) cleanA = std::max (cleanA, loudest (s, v)); if (harmonics (o, v) < 3.0) cleanB = std::max (cleanB, loudest (o, v)); } within ("  and how much more of it is clean, dB", db (cleanA / cleanB), 3.0, 12.0);
        Subject m ("drive.verbena"); m.set ("level", 10.0); m.set ("distortion", 10.0); m.set ("bass", 10.0); m.set ("middle", 10.0); m.set ("treble", 10.0); within ("verbena: most at the output, V", loudest (m, 0.5), 2.0, 4.4);
    }
    {
        Subject s ("drive.catkin"); double height = 0.0; const double hz = peakHz (s, [&] (bool up) { s.set ("low", up ? 10.0 : 5.0); }, 40.0, 400.0, height); within ("catkin: Low works at, Hz (107 by its parts)", hz, 95.0, 120.0); within ("  and lifts, dB", height, 10.0, 26.0);
        s.defaults(); s.set ("high", 10.0); const double up = gain (s, 4000.0); s.set ("high", 0.0); within ("  High from end to end at 4 kHz, dB", up - gain (s, 4000.0), 12.0, 40.0);
        Subject g ("drive.bulrush"); const double g100 = peakHz (g, [&] (bool on) { g.set ("low", on ? 10.0 : 5.0); }, 40.0, 400.0, height); within ("bulrush: 100Hz works at, Hz", g100, 90.0, 112.0); within ("  and lifts, published 12 dB", height, 10.5, 13.5);
        g.defaults(); g.set ("low", 5.0); const double mid = gain (g, 100.0); g.set ("low", 0.0); within ("  and cuts as much, dB", mid - gain (g, 100.0), 10.5, 13.5);
        g.defaults(); g.set ("curve", 0.0); const double flat = gain (g, 5000.0) - gain (g, 200.0); g.set ("curve", 10.0); within ("  Curve takes off above 1 kHz, published up to 6 dB", flat - (gain (g, 5000.0) - gain (g, 200.0)), 4.5, 6.3);
    }
    {
        Subject t ("drive.teasel"), y ("drive.yucca"); t.set ("drive", 5.0); y.set ("drive", 5.0); within ("teasel: three diodes against two, second harmonic, dB", harmonic (t, 0.2, 2), -45.0, -10.0); within ("yucca: two against one, second harmonic, dB", harmonic (y, 0.1, 2), -40.0, -8.0);
        Subject j ("drive.mimosa"); j.set ("trim", 0.0); const double most = gain (j, 1000.0); j.set ("trim", 10.0); within ("mimosa: Trim is worth, dB", most - gain (j, 1000.0), 4.0, 20.0);
        Subject c ("drive.clover"); c.set ("drive", 4.0); c.set ("focus", 0.0); const double dull = gain (c, 3000.0) - gain (c, 200.0), late = onset (c, 1000.0); c.set ("focus", 10.0); within ("clover: Focus makes it brighter, dB", gain (c, 3000.0) - gain (c, 200.0) - dull, 1.5, 15.0); within ("  and it breaks up earlier, dB", db (late / onset (c, 1000.0)), 1.0, 15.0);
        Subject b ("drive.sprig"); b.set ("body", 0.0); const double full = gain (b, 100.0) - gain (b, 2000.0); b.set ("body", 10.0); within ("sprig: Body takes the bass off, dB", full - (gain (b, 100.0) - gain (b, 2000.0)), 4.0, 25.0); b.set ("volume", 10.0); b.set ("drive", 10.0); within ("  at most at the output, published 3 V", loudest (b, 0.3), 2.4, 3.6);
    }

    section ("Soft playing is clean, hard playing is not: 200 Hz at 0.035 V and at 0.55 V, defaults and the pad of 6 dB, %");
    for (size_t i = first; i < last; ++i) { Subject s (Subject::all()[i]->info.id); within (s.info().id + ", soft", harmonics (s, 0.0175), 0.0, 6.0); within ("  hard", harmonics (s, 0.275), 9.0, 99.0); }

    section ("Every knob thrown from one end to the other under a low note: what splashes above 10 kHz, dBFS");
    for (size_t i = first; i < last; ++i)
    {
        const auto& info = Subject::all()[i]->info; double worst = -200.0; std::string which;
        for (const auto& p : info.params) if (p.unit != mr::Unit::choice && p.unit != mr::Unit::onOff) for (const bool up : { true, false })
        {
            Subject s (info.id); s.set (p.id, up ? p.min : p.max); const auto note = [] (size_t from) { Samples x (9600); for (size_t k = 0; k < x.size(); ++k) x[k] = (float) (0.03 * std::sin (2.0 * kPi * 110.0 * (double) (from + k) / kFs)); return x; };
            const auto above = [] (const Samples& y) { double z[6] {}, most = 0.0; const double c = std::exp (-2.0 * kPi * 10000.0 / kFs); for (size_t k = 0; k < y.size(); ++k) { double v = y[k]; for (int n = 0; n < 6; ++n) { const double low = z[n] + (1.0 - c) * (v - z[n]); z[n] = low; v -= low; } if (k > 200) most = std::max (most, std::abs (v)); } return db (most); };
            s.run (note (0)); const double before = above (s.run (note (9600))); s.set (p.id, up ? p.max : p.min); const double at = above (s.run (note (19200))); s.run (note (28800)); const double after = above (s.run (note (38400)));
            const double splash = std::max (before, after) > at - 3.0 ? -200.0 : at; if (splash > worst) { worst = splash; which = p.id; }
        }
        within (info.id + (which.empty() ? "" : ", most by " + which), worst, -300.0, -60.0);
    }

    section ("Not the same block twice");
    {
        std::map<std::string, std::vector<double>> pictures; for (const char* id : { "drive.moss", "drive.tansy", "drive.willow", "drive.amber", "drive.birch", "drive.juniper", "drive.brick", "drive.poppy", "drive.dune", "drive.ember", "drive.cliff", "drive.maple" }) for (const auto& d : Subject::all()) if (d->info.id == id) pictures[id] = portrait (*d);
        for (size_t i = first; i < last; ++i) pictures[Subject::all()[i]->info.id] = portrait (*Subject::all()[i]);
        for (size_t i = first; i < last; ++i) { const auto& id = Subject::all()[i]->info.id; double d = 1.0e9; std::string near; for (const auto& [other, p] : pictures) if (other != id) if (const double e = between (pictures[id], p); e < d) { d = e; near = other; } within (id + ": from " + near + ", dB", d, 1.2, 100.0); }
    }

    checkContract (first, last);
    // Tephra by hand folds 79.8 dB down; its netlist folds less, 91 dB down, at twice the cost.
    size_t tephra = first; while (Subject::all()[tephra]->info.id != "drive.tephra") ++tephra;
    checkFolding (first, tephra); checkFolding (tephra, tephra + 1, -75.0);
    return checkFolding (tephra + 1, last);
}
