// Cabinets 83 to 90 of the specification, three of them with a horn and one a folded horn:
// against their answers in the specification and against the equations calculated a second
// time (CabTestTheory.h, CabTestHorn.h). Everything is measured on the sound of the blocks.
#include "CabTestClicks.h"
#include "CabTestHorn.h"
#include "CabTestMeasure.h"
#include "CabTestPhase.h"

using namespace cabtest;

namespace
{
constexpr double kFs = 48000.0;
const auto kBlocks = cabinetsFrom (83, 8);

double at (const Signal& h, double f) { return db (std::abs (gain (h, kFs, f))); }
// Corners from the formulas for boxes. That the blocks sound as this calculation says is
// checked below, sample by sample.
void lowEnd()
{
    std::printf ("\nLow end: corners and resonances, and what the makers publish\n");
    double corners = 0, closed = 0, q = 0, drivers = 0;
    const std::map<std::string, double> published { { "cab.hall-b810", 37.0 }, { "cab.nord-b410", 70.0 }, { "cab.light-b112", 45.0 } };
    for (const auto& c : kBlocks)
    {
        const Theory t (c);
        const auto at = [&] (double drop) { double f = 400; while (f > 12 && t.farDb (f, 50) - t.farDb (1000, 50) > -drop) f /= 1.0005; return f; };
        corners = std::max ({ corners, 100 * std::abs (at (3) / c.f3 - 1), 100 * std::abs (at (10) / c.f10 - 1) });
        if (const auto p = published.find (c.id); p != published.end()) near (std::string (c.id) + ": -3 dB against the maker's figure, Hz", at (3), p->second, 0.02 * p->second);
        if (c.fc > 0)
        {
            const auto& d = byKey (kSpecDrivers, c.driver);
            const double stiffer = std::sqrt (1 + d.vas * c.columns * c.rows / c.litres);
            closed = std::max (closed, 100 * std::abs (d.resonance * stiffer / c.fc - 1));
            q = std::max (q, std::abs (t.qts (50) * stiffer - c.qtc));
        }
        if (c.toDriver > 0)
        {
            const double across = std::min ((c.width - 36) / c.columns, 1.15 * c.frame), up = std::min ((c.height - 36) / c.rows, 1.15 * c.frame), next = (c.columns > 1 ? std::min (across, up) : up) / 1000;
            drivers = std::max (drivers, std::abs ((std::hypot (next, 0.33) - 0.33) / 0.343 - c.toDriver));
        }
    }
    between ("-3 and -10 dB corners, largest error %", corners, 0, 2);
    between ("resonance in closed boxes, largest error %", closed, 0, 0.3);
    between ("Q in closed boxes, largest error", q, 0, 0.011);
    between ("delay of the nearest other driver, ms", drivers, 0, 0.006);
}

void secondCalculation()
{
    std::printf ("\nAgainst the second calculation at the default and at twelve random settings\n%-16s %-22s %-22s %s\n", "block", "50 Hz to 10 kHz, dB", "from -40 to -15 dB", "samples, dB");
    Random r; r.s = 8310;
    double worst = 0, worstLow = 0, worstTime = -200, circle = -200;
    for (const auto& c : kBlocks)
    {
        Unit u (c.id);
        const HornTheory theory (c);
        const auto whole = [&] (const Stand& s, int n)
        {
            auto h = theory.cones().circle (s, n);
            if (theory.has (s)) { const auto more = theory.horn (s, n); for (size_t i = 0; i < h.size(); ++i) h[i] += more[i]; }
            return finished (std::move (h));
        };
        double high = 0, low = 0, time = -200;
        for (int k = 0; k <= 12; ++k)
        {
            Stand s;
            u.defaults();
            if (k == 0) { s.mic = &byKey (kSpecMics, c.mic); s.distance = c.distance / 100; }
            else
            {
                const int mic = r.below ((int) kSpecMics.size());
                const double position = r.in (0, 10), cm = std::pow (60.0, r.next()), degrees = r.in (0, 60), room = r.in (0, 100), damping = std::pow (50.0, r.next());
                s.mic = &kSpecMics[(size_t) mic]; s.position = position / 10; s.distance = cm / 100; s.angle = degrees * kPi / 180; s.reflections = room / 100; s.damping = damping;
                s.horn = k % 4 == 0 ? -30 : r.in (-20, 6);
                u.set ("mic", mic).set ("position", position).set ("distance", cm).set ("angle", degrees).set ("reflections", room).set ("damping", damping);
                if (c.hornFrom > 0) u.set ("horn", s.horn);
            }
            const Signal got = u.impulse (2048).first;
            const auto want = whole (s, 8192);
            const Signal other = toSignal (want);
            time = std::max (time, apart (got, want));
            if (k == 0) circle = std::max (circle, apart (got, whole (s, 32768)));
            for (double f = 50; f < 10000; f *= 1.03)
            {
                const double a = at (got, f), b = at (other, f);
                if (b > -15) high = std::max (high, std::abs (a - b)); else if (b > -40) low = std::max (low, std::abs (a - b));
            }
        }
        std::printf ("%-16s %-22.4f %-22.4f %.1f\n", c.id, high, low, time);
        worst = std::max (worst, high); worstLow = std::max (worstLow, low); worstTime = std::max (worstTime, time);
    }
    between ("largest error above -15 dB, dB", worst, 0, 0.05);
    between ("largest error between -40 and -15 dB, dB", worstLow, 0, 0.1);
    between ("largest difference of the samples, as energy, dB", worstTime, -200, -70);
    // What the length of the transform costs: a little phase near the resonance of the 8x10 at 28.5 Hz.
    between ("the same against a calculation on a circle four times as long, dB", circle, -200, -30);
}

void horns()
{
    std::printf ("\nHorn control\n");
    for (const auto& c : kBlocks)
    {
        if (c.hornFrom <= 0) continue;
        Unit u (c.id);
        const std::string id = c.id;
        // Below the crossover there is no horn. With 300 Hz as the measure, what the horn adds has to follow the control.
        const auto heard = [&] (double dB, double f) { const Signal h = u.set ("horn", dB).impulse (4096).first; return gain (h, kFs, f) / gain (h, kFs, 300); };
        const double f = 9000;
        near (id + ": 12 dB more on the control, what the horn adds at 9 kHz, dB", db (std::abs ((heard (0, f) - heard (-30, f)) / (heard (-12, f) - heard (-30, f)))), 12, 0.2);
    }
}

// The mouth of the folded horn is two metres behind the faint direct sound.
void foldedHorn()
{
    std::printf ("\nFolded horn\n");
    const SpecCabinet& c = specOf ("cab.fold-b118");
    near ("length of the path, ms", c.path / 0.343, c.toMouth, 0.006);
    Unit u (c.id);
    for (const auto& [name, phrase] : { std::pair<const char*, Signal> { "guitar", guitar() }, { "bass", bass() } })
        between (std::string ("a ") + name + " at the settings a new block has, against bypass, dB", loudness (u, phrase), -3, 3);
    // The specification calculated its table without the walls of the room, which the block has.
    // With the walls it stays inside the tolerance of the specification, without them it fits.
    const auto off = [&] (double room, bool high)
    {
        u.defaults();
        const Signal x = u.set ("reflections", room).impulse (4096).first;
        double worst = 0;
        for (int i = 0; i < 23; ++i) if ((c.table[i] > -15) == high) worst = std::max (worst, std::abs (at (x, kHz[i]) - c.table[i]));
        return worst;
    };
    between ("table above -15 dB at the default settings, largest error dB", off (10, true), 0, 0.7);
    between ("      below -15 dB", off (10, false), 0, 2.0);
    between ("the same without the walls, above -15 dB", off (0, true), 0, 0.1);
    between ("      below -15 dB", off (0, false), 0, 0.2);
    const auto tilt = [&] (const char* mic, const char* id, double cm, double room, double v, double f1, double f2)
    {
        u.defaults();
        const Signal x = u.mic ("mic", mic).set ("distance", cm).set ("reflections", room).set (id, v).impulse (4096).first;
        return at (x, f1) - at (x, f2);
    };
    near ("centre to rim at 4 kHz, dB", tilt ("m57", "position", 5, 10, 0, 4000, 250) - tilt ("m57", "position", 5, 10, 10, 4000, 250), c.centreToRim, 1);
    near ("far to near at 100 Hz, dB", tilt (c.mic, "distance", 10, 0, 2.5, 100, 1000) - tilt (c.mic, "distance", 10, 0, 30, 100, 1000), c.farToNear, 1);

    u.defaults();
    const Signal h = u.set ("reflections", 0).impulse (4096).first;
    // Everything below 300 Hz comes out of the mouth. Smoothed over 2 ms, because one period is long.
    std::vector<double> smooth (h.size());
    const double pole = std::exp (-2 * kPi * 300 / kFs);
    double y1 = 0, y2 = 0;
    for (size_t i = 0; i < h.size(); ++i) { y1 = (1 - pole) * h[i] + pole * y1; y2 = (1 - pole) * y1 + pole * y2; smooth[i] = y2; }
    const size_t mouth = (size_t) (c.path / kC * kFs);
    double before = 0, all = 0, highBefore = 0;
    for (size_t i = 0; i < smooth.size(); ++i) { all += smooth[i] * smooth[i]; if (i < mouth) { before += smooth[i] * smooth[i]; highBefore = std::max (highBefore, (double) std::abs (h[i])); } }
    between ("energy of the lows before the mouth is heard, dB", 10 * std::log10 (before / all), -60, -10);
    double after = 0; for (size_t i = mouth; i < mouth + 200; ++i) after = std::max (after, (double) std::abs (h[i]));
    between ("the faint direct sound against the mouth, dB", db (highBefore / after), -20, 6);
    // Without a delay the sum of both would have no notches. With 5.83 ms they stand 171.5 Hz apart.
    std::vector<double> dips;
    double b = at (h, 400), a = b, f1 = 400;
    for (double f = 402; f < 1500; f += 2) { const double x = at (h, f); if (b < a && b < x) dips.push_back (f1); a = b; b = x; f1 = f; }
    double spacing = 0; for (size_t i = 1; i < dips.size(); ++i) spacing += (dips[i] - dips[i - 1]) / ((double) dips.size() - 1);
    near ("distance between the notches of direct sound and mouth, Hz", spacing, kC / c.path, 0.05 * kC / c.path);
}

void turning()
{
    std::printf ("\nTurning a dial for one second while 220 Hz plays\n");
    const Turn nothing = [] (Unit&, double) {};
    clicks ("Horn", "cab.hall-b810", nothing, [] (Unit& u, double t) { u.set ("horn", -30 + 36 * t); }, 6);
    clicks ("Position and Distance of a horn cabinet", "cab.light-b112", nothing, [] (Unit& u, double t) { u.set ("position", 10 * t).set ("distance", 60 - 59 * t); }, 40);
    clicks ("Position and Microphone of the folded horn", "cab.fold-b118", nothing, [] (Unit& u, double t) { u.set ("position", 10 * t).set ("mic", std::min (29.0, std::floor (30 * t))); }, 60);
}
} // namespace

int main()
{
    built (kBlocks);
    tables (kBlocks.first (7)); // the folded horn has checks of its own
    lowEnd();
    secondCalculation();
    horns();
    foldedHorn();
    differences (kBlocks);
    identity (kBlocks);
    turning();
    return finish();
}
