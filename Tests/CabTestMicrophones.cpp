// The microphones without a cabinet: 25 real ones, the ideal one and the pair. Against the
// specification, the curves the makers publish, and a second calculation of all settings.
#include "CabTestBlocks.h"
#include "CabTestClicks.h"
#include "CabTestPhase.h"

#include <map>

using namespace cabtest;

namespace
{
constexpr double kFs = 48000.0;
constexpr double kSource = 0.05;        // radius of the small source, metres

double at (const Signal& h, double f) { return db (std::abs (gain (h, kFs, f))); }

std::vector<const SpecBlock*> microphoneBlocks()
{
    std::vector<const SpecBlock*> list;
    for (const auto& b : kSpecBlocks) if (std::string (b.kind) == "microphone" && std::string (b.id) != "cab.mic-flat") list.push_back (&b);
    return list;
}
std::string keyOf (const SpecBlock& b) { return std::string (b.id).substr (std::string ("cab.mic-").size()); }

// --- the switches a second time ------------------------------------------------------------
// Tables of the specification, straight lines over log f. Below its first point a cut goes on
// with its first slope; a lift is over.
double tableDb (const std::vector<P2>& t, double f)
{
    if (f >= t.back().hz) return 0.0;
    size_t i = 0;
    if (f <= t[0].hz) { if (t[0].db == 0.0) return 0.0; } else while (f > t[i + 1].hz) ++i;
    const double share = std::log (f / t[i].hz) / std::log (t[i + 1].hz / t[i].hz);
    return t[i].db * (1 - share) + t[i + 1].db * share;
}
// What the specification says in words. s in units of the corner frequency.
double highPassDb (double f, double corner, int order)
{
    const Complex s (0.0, f / corner);
    return db (std::abs (order == 1 ? s / (s + 1.0) : s * s / (s * s + std::sqrt (2.0) * s + 1.0)));
}
double switchDb (const std::string& block, const std::string& control, int position, double f)
{
    for (const auto& s : kSpecSwitches) if (block == s.block && control == s.control && position == s.position) return tableDb (s.table, f);
    if (control == "rolloff" && block == "cab.mic-m421") // first-order low shelf at 500 Hz, -1.5 dB for every step
    {
        const double g = fromDb (-1.5 * position), root = std::sqrt (g);
        const Complex s (0.0, f / 500.0);
        return db (std::abs ((s + root) / (s + 1.0 / root)));
    }
    if (control == "tilt") return position == 1 && f < 400 ? -2.25 * std::log2 (400 / f) : 0.0;
    if (control == "basscut" && position > 0)
    {
        if (block == "cab.mic-c414s") return position == 1 ? highPassDb (f, 40, 2) : (position == 2 ? highPassDb (f, 80, 2) : highPassDb (f, 160, 1));
        if (block == "cab.mic-c414t" || block == "cab.mic-c451") return highPassDb (f, position == 1 ? 75 : 150, 2);
        if (block == "cab.mic-c47f") return highPassDb (f, 200, 1);
        if (block == "cab.mic-c67") return highPassDb (f, 100, 1);
    }
    return 0.0;
}
const std::map<std::string, double> kPatterns { { "omni", 1.0 }, { "subcardioid", 0.7 }, { "cardioid", 0.5 }, { "hypercardioid", 0.25 }, { "figure8", 0.0 } };

// One setting of a microphone block and the same setting for the second calculation.
struct Setting
{
    const SpecBlock* block; const SpecMic* mic;
    double distance = 0.1, angle = 0.0, pressure = -1.0;
    std::vector<std::pair<std::string, int>> switches;

    double magnitude (double f) const
    {
        SpecMic m = *mic;
        if (pressure >= 0) m.pressure = pressure;
        double sum = curveDb (*mic, f);
        for (const auto& [control, position] : switches) sum += switchDb (block->id, control, position, f);
        return fromDb (sum) * proximity (m, f, std::hypot (distance + mic->depth, kSource), angle) / proximity (*mic, f, mic->curveAt + mic->depth, 0.0) * offAxis (*mic, f, std::min (1.5, angle));
    }
    std::vector<double> response() const { return finished (circleOf ([this] (double f) { return magnitude (f); }, [] (double) { return 1.0; })); }
};
Setting plain (const SpecBlock& b)
{
    Setting s { &b, &byKey (kSpecMics, keyOf (b)) };
    for (const auto& c : b.controls) if (std::string (c.unit) == "choice" && std::string (c.id) != "pattern") s.switches.push_back ({ c.id, (int) c.start });
    return s;
}

// --- checks -----------------------------------------------------------------------------------
void answers()
{
    std::printf ("Answers of the specification, all measured on the sound\n%-16s %-12s %-14s %-20s %-20s %s\n", "block", "table dB", "own curve dB", "proximity 100 Hz", "45 degrees, 8 kHz", "nearest relative");
    std::map<std::string, std::vector<double>> curves; // at 10 cm, by key
    for (const auto& m : kSpecMics)
    {
        SpecBlock none {}; Setting s { &none, &m };
        const Signal h = toSignal (s.response());
        for (double f : kHz) curves[m.key].push_back (at (h, f));
    }
    double table = 0, own = 0, close = 0, side = 0, off = 0, least = 99, pink = 0;
    std::vector<std::vector<double>> measured;
    for (const auto* b : microphoneBlocks())
    {
        Unit u (b->id);
        const std::string key = keyOf (*b);
        const SpecMic& m = byKey (kSpecMics, key);
        const auto& answer = byKey (kSpecMicAnswers, key);
        const Signal h = u.impulse (4096).first;
        pink = std::max (pink, std::abs (db (pinkLevel ([&] (double f) { return std::abs (gain (h, kFs, f)); }))));
        double t = 0; std::vector<double> curve;
        for (int i = 0; i < 23; ++i) { curve.push_back (at (h, kHz[i])); t = std::max (t, std::abs (curve.back() - answer.table[i])); }

        // Where the maker measured, the block has to give the maker's curve back.
        const Signal far = u.set ("distance", 100 * m.curveAt).impulse (4096).first;
        double c = 0;
        for (const auto& p : m.curve) if (p.hz >= 40 && p.hz <= 16000) c = std::max (c, std::abs (at (far, p.hz) - at (far, 1000) - p.db));

        // Every setting has the same loudness, so the proximity effect is counted against 8 kHz, where there is none.
        const auto lift = [&] (double cm) { const Signal x = u.set ("distance", cm).set ("angle", 0).impulse (4096).first; return at (x, 100) - at (x, 8000); };
        const double near100 = lift (2) - lift (100);
        // The loss at the side is counted against 1 kHz, where a large capsule already loses a little and the proximity
        // effect depends a little on the angle too: both are added back.
        const auto loss = [&] (double degrees) { const Signal x = u.set ("distance", 100).set ("angle", degrees).impulse (4096).first; return at (x, 8000) - at (x, 1000); };
        const double side45 = loss (45) - loss (0) + db (offAxis (m, 1000, kPi / 4)) + db (proximity (m, 1000, std::hypot (1 + m.depth, kSource), kPi / 4) / proximity (m, 1000, std::hypot (1 + m.depth, kSource), 0));

        double relative = 0; const char* neighbour = "";
        for (const auto& n : kSpecNeighbours)
            if (std::string (n.block) == b->id)
            {
                double sum = 0;
                for (size_t i = 0; i < 23; ++i) sum += std::pow (curve[i] - curves[n.neighbour][i], 2);
                relative = std::sqrt (sum / 23); neighbour = n.neighbour;
                off = std::max (off, std::abs (relative - n.db));
            }
        std::printf ("%-16s %-12.2f %-14.2f %5.1f (%4.1f)         %5.1f (%4.1f)         %.2f to %s\n", b->id, t, c, near100, answer.proximity100, side45, answer.side45at8k, relative, neighbour);
        table = std::max (table, t); own = std::max (own, c); close = std::max (close, std::abs (near100 - answer.proximity100)); side = std::max (side, std::abs (side45 - answer.side45at8k));
        for (const auto& other : measured) { double sum = 0; for (size_t i = 0; i < 23; ++i) sum += std::pow (curve[i] - other[i], 2); least = std::min (least, std::sqrt (sum / 23)); }
        measured.push_back (curve);
    }
    between ("tables at 10 cm, largest error dB", table, 0, 0.3);
    between ("the maker's own curve at the maker's distance, 40 Hz to 16 kHz, dB", own, 0, 0.5);
    between ("proximity effect at 100 Hz, 2 cm against 1 m, largest error dB", close, 0, 0.3);
    between ("45 degrees to the side at 8 kHz, largest error dB", side, 0, 0.3);
    between ("distance to the most similar microphone, largest error dB", off, 0, 0.1);
    between ("closest pair of microphone blocks, dB RMS", least, 0.3, 99);
    between ("loudness of pink noise, dB", pink, 0, 0.5);
}

// Curves the makers publish for small distances. With a point as the source the formula meets
// them. The source of the block is 10 cm wide, so closer than that its lows rise less; the
// note of the blocks says so.
void makersCurves()
{
    std::printf ("\nProximity effect against the curves of the makers, against 1 kHz\n");
    for (const auto& c : kSpecClose)
    {
        const SpecMic& m = byKey (kSpecMics, c.mic);
        double formula = 0, off = 0;
        for (size_t i = 0; i < c.published.size(); ++i)
        {
            const double f = c.published[i].hz, r = c.metres + m.depth;
            const auto rise = [&] (double hz) { return curveDb (m, hz) + db (proximity (m, hz, r, 0) / proximity (m, hz, m.curveAt + m.depth, 0)); };
            formula = std::max (formula, std::abs (rise (f) - c.formula[i].db));
            off += std::abs (rise (f) - c.published[i].db) / (double) c.published.size();
        }
        // In the block the source is not a point: the same law with the distance hypot (r, 5 cm).
        Unit u (c.block);
        const Signal h = u.set ("distance", 100 * c.metres).impulse (4096).first;
        double block = 0, heard = 0;
        for (const auto& p : c.published)
        {
            const double got = at (h, p.hz) - at (h, 1000), r = std::hypot (c.metres + m.depth, kSource);
            const auto rise = [&] (double hz) { return curveDb (m, hz) + db (proximity (m, hz, r, 0) / proximity (m, hz, m.curveAt + m.depth, 0)); };
            block = std::max (block, std::abs (got - rise (p.hz) + rise (1000)));
            heard += std::abs (got - p.db) / (double) c.published.size();
        }
        const std::string name = std::string (c.block) + " at " + std::to_string ((int) std::lround (1000 * c.metres)) + " mm";
        between (name + ": the formula against the table of the specification, dB", formula, 0, 0.15);
        between (name + ": the formula for a point against the maker, mean dB", off, 0, c.meanError);
        between (name + ": the block against the formula, dB", block, 0, 0.3);
        between (name + ": the block against the maker, mean dB", heard, 0, c.metres < kSource ? 4 : 1.5);
    }
    // Closer than 6 mm the maker of the first one gives 6 to 10 dB at 100 Hz.
    const SpecMic& m = byKey (kSpecMics, "m57");
    between ("cab.mic-m57: boost at 100 Hz and 6 mm, dB; the maker says 6 to 10", db (proximity (m, 100, 0.006 + m.depth, 0) / proximity (m, 100, m.curveAt + m.depth, 0)), 6, 10);
}

void allSettings()
{
    std::printf ("\nEvery position of every switch, at random distances and angles, against the second calculation\n%-16s %-10s %-24s %-24s %s\n", "block", "settings", "40 Hz to 16 kHz, dB", "from -40 to -15 dB", "samples, dB");
    Random r; r.s = 97;
    double worst = 0, worstLow = 0, worstTime = -200, worstLevel = 0;
    for (const auto* b : microphoneBlocks())
    {
        Unit u (b->id);
        std::vector<const SpecControl*> choices;
        size_t positions = 1;
        for (const auto& c : b->controls) if (std::string (c.unit) == "choice") { choices.push_back (&c); positions *= c.choices.size(); }
        const size_t runs = std::max<size_t> (positions, 8);
        double high = 0, low = 0, time = -200;
        for (size_t k = 0; k < runs; ++k)
        {
            Setting s = plain (*b);
            u.defaults();
            s.switches.clear();
            size_t rest = k % positions;
            for (const auto* c : choices)
            {
                const int at = (int) (rest % c->choices.size()); rest /= c->choices.size();
                u.set (c->id, at);
                if (std::string (c->id) == "pattern") s.pressure = kPatterns.at (c->choices[(size_t) at]); else s.switches.push_back ({ c->id, at });
            }
            const double cm = std::pow (100.0, r.next()), degrees = k % 4 == 3 ? 0.0 : r.in (0, 85);
            s.distance = cm / 100; s.angle = degrees * kPi / 180;
            const Signal got = u.set ("distance", cm).set ("angle", degrees).impulse (2048).first;
            const auto want = s.response(); const Signal other = toSignal (want);
            time = std::max (time, apart (got, want));
            for (double f = 40; f < 16000; f *= 1.03)
            {
                const double x = at (got, f), y = at (other, f);
                if (y > -15) high = std::max (high, std::abs (x - y)); else if (y > -40) low = std::max (low, std::abs (x - y));
            }
            worstLevel = std::max (worstLevel, std::abs (db (pinkLevel ([&] (double f) { return std::abs (gain (got, kFs, f)); }))));
        }
        std::printf ("%-16s %-10d %-24.4f %-24.4f %.1f\n", b->id, (int) runs, high, low, time);
        worst = std::max (worst, high); worstLow = std::max (worstLow, low); worstTime = std::max (worstTime, time);
    }
    between ("largest error above -15 dB, dB", worst, 0, 0.05);
    between ("largest error between -40 and -15 dB, dB", worstLow, 0, 0.1);
    between ("largest difference of the samples, as energy, dB", worstTime, -200, -70);
    between ("loudness of pink noise at any setting, dB", worstLevel, 0, 0.5);
}

void aside()
{
    std::printf ("\nStraight from the side\n");
    for (const char* id : { "cab.mic-r121", "cab.mic-r4038", "cab.mic-m57", "cab.mic-m906" })
    {
        Unit u (id);
        const Signal a = u.set ("angle", 80).impulse (4096).first, b = u.set ("angle", 90).impulse (4096).first;
        double off = 0; for (double f = 60; f < 4000; f *= 1.2) off = std::max (off, std::abs (at (a, f) - at (b, f)));
        const bool eight = std::string (id).find ("mic-r") != std::string::npos;
        // The hole of a figure of eight has the same colour as everything around it. Others lose their proximity effect there.
        between (std::string (id) + ": 90 against 80 degrees, dB", off, eight ? 0 : 0.2, eight ? 0.3 : 6);
        between (std::string (id) + ": loudness at 90 degrees, dB", db (pinkLevel ([&] (double f) { return std::abs (gain (b, kFs, f)); })), -0.5, 0.5);
    }
}

// The five reflections of the room for a point 0.6 m above the floor, written as the specification has them.
Complex roomArrivals (double f, double d, double amount)
{
    const double y = 0.6, side[4] { 2 * y, 2 * (2.7 - y), 2 * 1.7, 2 * (4.1 - 1.7) }, rho[5] { 0.75, 0.55, 0.55, 0.55, 0.5 }, lp[5] { 8000, 4000, 5000, 5000, 4000 };
    const double own = std::hypot (d, kSource) - d;
    Complex sum = 1.0;
    for (int i = 0; i < 5; ++i)
    {
        const double q = i < 4 ? std::hypot (side[i], d) : d + 2 * (5.2 - 0.6 - d);
        sum += 2 * amount * rho[i] * kSource * kSource / (2 * q * own) * std::polar (1.0, -2 * kPi * f * (q - d) / kC) / Complex (1.0, f / lp[i]);
    }
    return sum;
}

void ideal()
{
    std::printf ("\nReference microphone\n");
    Unit u ("cab.mic-flat");
    Random r; r.s = 3;
    Signal l (20000), k (20000);
    for (auto& x : l) x = (float) r.in (-0.7, 0.7);
    for (auto& x : k) x = (float) r.in (-0.7, 0.7);
    Signal a = l, b = k;
    u.settle(); u.run (a.data(), b.data(), (int) a.size());
    double off = 0; for (size_t i = 0; i < a.size(); ++i) off = std::max ({ off, (double) std::abs (a[i] - l[i]), (double) std::abs (b[i] - k[i]) });
    between ("default settings: output against input, dBFS", db (off), -400, -120);
    const Signal h = u.set ("distance", 300).impulse (2048).first;
    off = std::abs (h[0] - 1.0f); for (size_t i = 1; i < h.size(); ++i) off = std::max (off, (double) std::abs (h[i]));
    between ("any distance without Room: unchanged, dB", db (off), -400, -120);

    const Signal room = u.set ("distance", 30).set ("room", 100).impulse (4096).first;
    double most = 0; for (size_t i = 20; i < 600; ++i) most = std::max (most, (double) std::abs (room[i]));
    size_t first = 20; while (std::abs (room[first]) < 0.3 * most) ++first;
    near ("Room: the floor is heard after, ms", (double) first / 48.0, 2.73, 1.1 / 48);
    double worst = -200;
    for (double cm : { 5.0, 30.0, 120.0, 300.0 })
        for (double amount : { 0.1, 0.5, 1.0 })
        {
            const auto want = finished (circleOf ([] (double) { return 1.0; }, [&] (double f) { return roomArrivals (f, cm / 100, amount); }));
            worst = std::max (worst, apart (u.set ("distance", cm).set ("room", 100 * amount).impulse (2048).first, want));
        }
    between ("Room at twelve settings against the second calculation, dB", worst, -200, -70);
}

void pair()
{
    std::printf ("\nBarrel and Ribbon Pair\n");
    Unit u ("cab.mic-pair"), barrel ("cab.mic-m57"), ribbon ("cab.mic-r121");
    Random r; r.s = 21;
    double ends = 0, all = -200;
    for (int k = 0; k < 12; ++k)
    {
        const double d1 = std::pow (100.0, r.next()), d2 = std::pow (100.0, r.next()), degrees = r.in (0, 90), blend = r.in (0, 1);
        const bool align = k % 2 == 0, invert = k % 3 == 0;
        const Signal a = barrel.set ("distance", d1).set ("angle", degrees).impulse (4096).first, b = ribbon.set ("distance", d2).set ("angle", degrees).impulse (4096).first;
        u.defaults(); u.set ("distance", d1).set ("distance2", d2).set ("angle", degrees);
        const Signal first = u.set ("blend", 0).impulse (4096).first, last = u.set ("blend", 100).impulse (4096).first;
        for (double f = 40; f < 16000; f *= 1.05) ends = std::max ({ ends, std::abs (at (first, f) - at (a, f)), std::abs (at (last, f) - at (b, f)) });
        // Any other setting: the sum of both, the farther one late or not, turned over or not, levelled again.
        const Signal both = u.set ("blend", 100 * blend).set ("align", align).set ("invert2", invert).impulse (4096).first;
        const double late = align ? 0.0 : (d2 - d1) / 100 / kC;
        const auto sum = [&] (double f) { return (1 - blend) * gain (a, kFs, f) * std::polar (1.0, -2 * kPi * f * std::max (0.0, -late)) + (invert ? -blend : blend) * gain (b, kFs, f) * std::polar (1.0, -2 * kPi * f * std::max (0.0, late)); };
        const double level = pinkLevel ([&] (double f) { return std::abs (sum (f)); });
        for (double f : kLevelHz) all = std::max (all, db (std::abs (gain (both, kFs, f) - sum (f) / level)));
    }
    between ("Blend 0 and 100 against the blocks of the two microphones, dB", ends, 0, 0.05);
    between ("twelve random settings against the sum of the two, dB", all, -200, -40);

    u.defaults();
    const Signal b = u.set ("blend", 100).impulse (4096).first, a = u.set ("blend", 0).impulse (4096).first;
    near ("80 Hz at 5 cm, ribbon against barrel, dB", at (b, 80) - at (a, 80), 7.3, 0.5);

    // 5 and 20 cm: half a wave of 15 cm. The two microphones are not alike, so the notch is counted against their sum without phase.
    const Signal far = ribbon.set ("distance", 20).set ("angle", 0).impulse (4096).first;
    const auto dip = [&] (bool align)
    {
        const Signal h = u.set ("blend", 50).set ("distance", 5).set ("distance2", 20).set ("align", align).impulse (4096).first;
        double least = 99, where = 0;
        for (double f = 700; f < 1700; f *= 1.002) { const double v = at (h, f) - db (0.5 * std::abs (gain (a, kFs, f)) + 0.5 * std::abs (gain (far, kFs, f))); if (v < least) { least = v; where = f; } }
        return std::pair<double, double> { where, least };
    };
    near ("Align off at 5 and 20 cm: first notch, Hz", dip (false).first, 343 / 0.3, 0.05 * 343 / 0.3);
    between ("its depth, dB", dip (false).second, -99, -12);
    between ("Align on: deepest dip there, dB", dip (true).second, -2, 3);
}

void turning()
{
    std::printf ("\nTurning a dial for one second while 220 Hz plays\n");
    const Turn nothing = [] (Unit&, double) {};
    clicks ("Distance of a ribbon", "cab.mic-r121", nothing, [] (Unit& u, double t) { u.set ("distance", 1 + 99 * t); }, 60);
    clicks ("Angle",     "cab.mic-m57",   nothing, [] (Unit& u, double t) { u.set ("angle", 90 * t); }, 30);
    clicks ("Pattern and Bass Cut", "cab.mic-c414s", nothing, [] (Unit& u, double t) { const int k = std::min (19, (int) (20 * t)); u.set ("pattern", k % 5).set ("basscut", k / 5); }, 20);
    clicks ("Presence and Bass Cut", "cab.mic-m7", nothing, [] (Unit& u, double t) { const int k = std::min (3, (int) (4 * t)); u.set ("rolloff", k % 2).set ("presence", k / 2); }, 4);
    clicks ("Blend, Align and Invert of the pair", "cab.mic-pair", [] (Unit& u, double) { u.set ("distance2", 30); }, [] (Unit& u, double t) { const int k = std::min (7, (int) (8 * t)); u.set ("blend", 100 * t).set ("align", k & 1).set ("invert2", k >= 6); }, 64);
    clicks ("Room and Distance of the reference", "cab.mic-flat", nothing, [] (Unit& u, double t) { u.set ("room", 100 * t).set ("distance", 5 + 295 * t); }, 60);
}

void rates()
{
    std::printf ("\nSample rates, against 48 kHz from 40 Hz to 16 kHz\n");
    for (double fs : { 44100.0, 88200.0, 96000.0, 192000.0 })
    {
        double worst = 0; std::string where;
        for (const char* id : { "cab.mic-m57", "cab.mic-r121", "cab.mic-c414t", "cab.mic-m6", "cab.mic-pair" })
        {
            Unit base (id), u (id, fs);
            const Signal h = base.impulse (4096).first, x = u.impulse ((int) (4096 * fs / kFs)).first;
            for (double f = 40; f < 16000; f *= 1.04) { const double e = std::abs (db (std::abs (gain (x, fs, f))) - at (h, f)); if (e > worst) { worst = e; where = id; } }
        }
        between (std::to_string ((int) fs) + " Hz, largest difference (" + where + "), dB", worst, 0, 0.2); // of the pair, whose two halves add up by phase
        Unit flat ("cab.mic-flat", fs);
        Signal l (3000), r; Random n; for (auto& x : l) x = (float) n.in (-0.7, 0.7);
        const Signal in = l; r = l; flat.settle(); flat.run (l.data(), r.data(), (int) l.size());
        double off = 0; for (size_t i = 0; i < l.size(); ++i) off = std::max (off, (double) std::abs (l[i] - in[i]));
        between ("      reference microphone: output against input, dBFS", db (off), -400, -120);
    }
}

void time()
{
    std::printf ("\nTime\n");
    using Clock = std::chrono::steady_clock;
    Unit u ("cab.mic-m7");
    u.set ("rolloff", 1).set ("presence", 1);
    double whole = 1.0e9;
    for (int k = 0; k < 40; ++k) { u.set ("distance", 5 + k); const auto t0 = Clock::now(); u.settle(); whole = std::min (whole, std::chrono::duration<double, std::micro> (Clock::now() - t0).count()); }
    between ("a whole new response with both switches on, microseconds", whole, 0, 5000);
}
} // namespace

int main()
{
    answers();
    makersCurves();
    allSettings();
    aside();
    ideal();
    pair();
    turning();
    rates();
    time();
    return finish();
}
