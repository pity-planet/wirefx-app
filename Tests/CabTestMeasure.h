#pragma once
// Cabinet blocks against the answers in research/specs/cab.json, all of them measured on
// the sound that comes out of the block. CabTestTables and CabTestSecondTables use this
// for the cabinets they are responsible for.
#include "CabTestTheory.h"

#include <fstream>
#include <map>
#include <sstream>

namespace cabtest
{
using Cabinets = std::span<const SpecCabinet>;

inline void option (Unit& u, const SpecCabinet& c) { if (c.option[0] != 0) u.set (c.option, c.optionIndex); }
inline void hornOff (Unit& u, const SpecCabinet& c) { if (c.hornFrom > 0) u.set ("horn", -30); }

// Resonance and Q of the driver in its box, from the sound alone. The damping of the
// amplifier changes nothing but the Q, so the quotient r of two responses that differ in
// it, as power, is (a + x1) / (a + x2) with a = (f0 / f - f / f0)^2 and x = 1 / Q^2. For
// a given f0 that is linear in x1 and x2; the f0 with the smallest remainder is taken.
struct Resonance { double hz, q; };
inline Resonance resonance (Unit& u, double guess)
{
    u.set ("reflections", 0);
    const Signal tight = u.set ("damping", 50).impulse (4096).first, loose = u.set ("damping", 4).impulse (4096).first;
    const double fs = u.fs();
    double far = 0; // both are levelled; far above the resonance they differ by that factor only
    for (double f = 1500; f < 5000; f *= 1.1) far += std::norm (gain (tight, fs, f) / gain (loose, fs, f)) / 13;
    std::vector<double> hz, r;
    for (double f = guess / 2; f < guess * 2; f *= 1.04) { hz.push_back (f); r.push_back (std::norm (gain (tight, fs, f) / gain (loose, fs, f)) / far); }
    double best = 1e9; Resonance found { 0, 0 };
    for (double f0 = guess / 1.3; f0 < guess * 1.3; f0 *= 1.0005)
    {
        // r x2 - x1 = a (1 - r), least squares, weighted so that it is the error of r that counts.
        double x2 = 1.0, x1 = 1.0, rest = 0;
        for (int round = 0; round < 6; ++round)
        {
            double rr = 0, r1 = 0, n = 0, br = 0, b1 = 0;
            rest = 0;
            for (size_t i = 0; i < hz.size(); ++i)
            {
                const double a = std::pow (f0 / hz[i] - hz[i] / f0, 2), b = a * (1 - r[i]), w = 1 / std::pow (a + x2, 2);
                rr += w * r[i] * r[i]; r1 += w * r[i]; n += w; br += w * b * r[i]; b1 += w * b;
                rest += std::pow ((a + x1) / (a + x2) - r[i], 2);
            }
            const double det = rr * n - r1 * r1;
            x1 = (br * r1 - b1 * rr) / det;
            x2 = std::max ((br * n - b1 * r1) / det, 1.0e-3);
        }
        if (rest < best) { best = rest; found = { f0, 1 / std::sqrt (x2) }; } // x2 is the one of the tight amplifier
    }
    return found;
}

inline double corner (Resonance m, double drop) // where the low end has fallen by `drop` dB against 1 kHz
{
    const auto level = [&] (double f) { return db (f * f / std::hypot (m.hz * m.hz - f * f, f * m.hz / m.q)); };
    double f = 400.0;
    while (f > 12.0 && level (f) - level (1000.0) > -drop) f /= 1.001;
    return f;
}

// Six plucked strings, one after the other and ringing on: harmonics falling as 1 / k^2,
// the higher ones dying away faster.
inline Signal guitar()
{
    Signal s (96000);
    const double strings[6] { 82.41, 110.0, 146.83, 196.0, 246.94, 329.63 };
    for (int n = 0; n < 6; ++n)
        for (int k = 1; k * strings[n] < 6000; ++k)
        {
            const double a = 0.1 * std::sin (kPi * k * 0.17) / (k * k) * 6, w = 2 * kPi * k * strings[n] / 48000, fall = 1.2 + 0.25 * k;
            for (int i = n * 9600; i < 96000; ++i) { const double t = (i - n * 9600) / 48000.0; s[(size_t) i] += (float) (a * std::exp (-fall * t) * std::sin (w * (i - n * 9600))); }
        }
    return s;
}
// Eight notes on the four strings of a bass, E1 to G2.
inline Signal bass()
{
    Signal s (144000);
    const double notes[8] { 41.20, 49.00, 55.00, 61.74, 73.42, 82.41, 98.00, 73.42 };
    for (int n = 0; n < 8; ++n)
        for (int k = 1; k * notes[n] < 5000; ++k)
        {
            const double a = 0.1 * std::sin (kPi * k * 0.21) / std::pow (k, 1.5), w = 2 * kPi * k * notes[n] / 48000, fall = 1.0 + 0.3 * k;
            for (int i = n * 16800; i < std::min (144000, (n + 1) * 16800 + 4800); ++i) { const double t = (i - n * 16800) / 48000.0; s[(size_t) i] += (float) (a * std::exp (-fall * t) * std::sin (w * (i - n * 16800))); }
        }
    return s;
}
inline double rms (const Signal& s) { double e = 0; for (float x : s) e += (double) x * x; return std::sqrt (e / (double) s.size()); }
inline double loudness (Unit& u, const Signal& phrase) // at the settings a new block has, against bypass, dB
{
    Signal l = phrase, r = phrase;
    u.factory().settle();
    u.run (l.data(), r.data(), (int) l.size());
    return db (rms (l) / rms (phrase));
}

// Where a signal first reaches a share of its first peak, in samples.
inline double onset (const std::vector<double>& x, double share)
{
    double peak = 0.0;
    for (double v : x) peak = std::max (peak, std::abs (v));
    size_t top = 0;
    while (std::abs (x[top]) < 0.5 * peak) ++top;
    while (top + 1 < x.size() && std::abs (x[top + 1]) > std::abs (x[top])) ++top;
    const double want = share * std::abs (x[top]);
    size_t i = 0;
    while (std::abs (x[i]) < want) ++i;
    return i == 0 ? 0.0 : (double) i - (std::abs (x[i]) - want) / (std::abs (x[i]) - std::abs (x[i - 1]));
}

inline void built (Cabinets blocks)
{
    int found = 0;
    for (const auto& c : blocks) { if (registry().find (c.id) != nullptr) ++found; else std::printf ("      %s is missing\n", c.id); }
    between ("cabinet blocks built", found, (double) blocks.size(), (double) blocks.size());
    if (found < (int) blocks.size()) std::exit (finish());
}

inline void tables (Cabinets blocks)
{
    std::printf ("\nResponse, low end, position, distance (settings of the specification)\n");
    std::printf ("%-18s %-16s %-16s %-22s %-14s %-14s %s\n", "block", "table dB", "below -15 dB", "f0 / Q measured", "centre-rim", "far-near", "first reflection, samples off");
    double worst = 0, worstLow = 0, worstF0 = 0, worstQ = 0, worstCorner = 0, worstRim = 0, worstNear = 0, worstFloor = 0, worstPlan = 0, worstLevel = 0, longest = 0;
    const Signal guitarPhrase = guitar(), bassPhrase = bass();
    double softest = 99, loudest = -99, softestBass = 99, loudestBass = -99;

    for (const auto& c : blocks)
    {
        Unit u (c.id);
        const double fs = u.fs();
        {
            const double loud = loudness (u, guitarPhrase);
            softest = std::min (softest, loud); loudest = std::max (loudest, loud);
            if (c.lined) { const double low = loudness (u, bassPhrase); softestBass = std::min (softestBass, low); loudestBass = std::max (loudestBass, low); }
            u.defaults();
            const Signal h = u.impulse (4096).first;
            worstLevel = std::max (worstLevel, std::abs (db (pinkLevel ([&] (double f) { return std::abs (gain (h, fs, f)); }))));
        }
        option (u, c);
        const Signal h = u.impulse (4096).first;
        double high = 0, low = 0;
        for (int i = 0; i < 23; ++i)
        {
            const double got = db (std::abs (gain (h, fs, kHz[i]))), error = std::abs (got - c.table[i]);
            (c.table[i] > -15.0 ? high : low) = std::max (c.table[i] > -15.0 ? high : low, error);
        }

        // Low end. A port adds a second resonance, and that of most bass cabinets has not died
        // away after 42.7 ms; CabTestSecondTables finds the values of those in another way.
        Resonance m { 0, 0 };
        if (std::string (c.type) != "vented" && ! c.lined)
        {
            const auto& d = byKey (kSpecDrivers, c.driver);
            const double f0 = c.fc > 0 ? c.fc : (c.resonance > 0 ? c.resonance : d.resonance);
            m = resonance (u, f0);
            worstF0 = std::max (worstF0, 100 * std::abs (m.hz / f0 - 1));
            if (c.qtc > 2.5) longest = 100 * std::abs (m.q / c.qtc - 1);
            else if (c.qtc > 0) worstQ = std::max (worstQ, 100 * std::abs (m.q / c.qtc - 1));
            worstCorner = std::max ({ worstCorner, 100 * std::abs (corner (m, 3) / c.f3 - 1), 100 * std::abs (corner (m, 10) / c.f10 - 1) });
        }

        const auto tilt = [&] (const Signal& x, double f1, double f2) { return db (std::abs (gain (x, fs, f1))) - db (std::abs (gain (x, fs, f2))); };
        u.defaults(); option (u, c); hornOff (u, c);
        u.mic ("mic", "m57").set ("distance", 5);
        const Signal centre = u.set ("position", 0).impulse (4096).first, rim = u.set ("position", 10).impulse (4096).first;
        const double fall = tilt (centre, 4000, 250) - tilt (rim, 4000, 250);

        u.defaults(); option (u, c); hornOff (u, c);
        u.set ("reflections", 0);
        const Signal close = u.set ("distance", 2.5).impulse (4096).first, away = u.set ("distance", 30).impulse (4096).first;
        const double lows = tilt (close, 100, 1000) - tilt (away, 100, 1000);

        // The floor is the first reflection, except in front of a tall stack, where the ceiling
        // is closer. Before it arrives, both responses differ by a factor only.
        const Signal room = u.set ("reflections", 100).impulse (4096).first;
        // The specification gives the delay for 33 cm to the cone; a cabinet whose drivers are
        // mounted from the front has less than 3 cm between grille and cone.
        const double height = Theory (c).toFloor(), d = 0.3 + c.grille;
        const bool ceiling = 2.7 - height < height;
        const double floorMs = (std::hypot (2 * (ceiling ? 2.7 - height : height), d) - d) / 0.343;
        worstPlan = std::max (worstPlan, std::abs ((std::hypot (2 * height, 0.33) - 0.33) / 0.343 - c.toFloor));
        const int before = (int) (0.6 * floorMs / 1000 * fs);
        double a = 0, b = 0;
        for (int i = 0; i < before; ++i) { a += (double) room[(size_t) i] * away[(size_t) i]; b += (double) away[(size_t) i] * away[(size_t) i]; }
        std::vector<double> late (2048), direct (2048);
        const double pole = std::exp (-2 * kPi * (ceiling ? 4000 : 8000) / fs); // both take the top off, as a low-pass of first order at 4 or 8 kHz
        for (size_t i = 0; i < late.size(); ++i) { late[i] = room[i] - a / b * away[i]; direct[i] = (1 - pole) * away[i] + (i > 0 ? pole * direct[i - 1] : 0.0); }
        late.resize ((size_t) (floorMs / 1000 * fs) + 24);
        const double floorAt = onset (late, 0.3) - onset (direct, 0.3), floorOff = floorAt - floorMs / 1000 * fs;

        std::printf ("%-18s %-16.2f %-16.2f %6.1f Hz  %5.2f       %5.1f (%4.1f)   %5.1f (%5.1f)  %+.2f\n", c.id, high, low, m.hz, m.q, fall, c.centreToRim, lows, c.farToNear, floorOff);
        worst = std::max (worst, high); worstLow = std::max (worstLow, low);
        worstRim = std::max (worstRim, std::abs (fall - c.centreToRim)); worstNear = std::max (worstNear, std::abs (lows - c.farToNear));
        worstFloor = std::max (worstFloor, std::abs (floorOff));
    }
    // The specification allows 0.7 and 2 dB. Both sides are the same equations, and the
    // tables are rounded to 0.1 dB, so anything beyond that would be a wrong number.
    between ("largest error of the 23-point tables above -15 dB, dB", worst, 0, 0.1);
    between ("largest error of the tables below -15 dB, dB", worstLow, 0, 0.2);
    between ("resonance in the box, measured (guitar cabinets without a port), largest error %", worstF0, 0, 2.0);
    between ("Q in the box, measured, largest error %", worstQ, 0, 3.0);
    // A Q of 3.2 at 123 Hz has not died away when the response ends after 42.7 ms.
    if (longest > 0) between ("the same for the one cabinet with a Q above 2.5, %", longest, 0, 6.0);
    between ("-3 and -10 dB corners from both, largest error %", worstCorner, 0, 2.0);
    between ("centre to rim at 4 kHz, largest error dB", worstRim, 0, 1.0);
    between ("far to near at 100 Hz, largest error dB", worstNear, 0, 1.0);
    between ("delay of the floor from the size of the box, against the specification, ms", worstPlan, 0, 0.006);
    between ("first reflection, of the floor or the ceiling, largest error in samples", worstFloor, 0, 1.0);
    between ("loudness of pink noise with Level at 0, largest distance from 0 dB", worstLevel, 0, 0.5);
    between ("a guitar at the settings a new block has, softest block against bypass, dB", softest, -3, 3);
    between ("the same, loudest block, dB", loudest, -3, 3);
    if (loudestBass > -99)
    {
        between ("a bass through the bass cabinets, softest block, dB", softestBass, -3, 3);
        between ("the same, loudest block, dB", loudestBass, -3, 3);
    }
}

// Two blocks that sound the same would be one block with a bug. The specification compares
// two bass cabinets with the Tom Dynamic at 10 cm and any other pair with the Barrel Dynamic at 5 cm.
inline void differences (Cabinets blocks)
{
    std::printf ("\nDifference between blocks, sixth octaves from 35 Hz to 8 kHz\n");
    std::vector<double> grid;
    for (double f = 35.0; f <= 8000.0; f *= std::pow (2.0, 1.0 / 6.0)) grid.push_back (f);
    std::map<std::pair<std::string, bool>, std::vector<double>> seen;
    const auto curve = [&] (const SpecCabinet& c, bool low) -> const std::vector<double>&
    {
        auto& v = seen[{ c.id, low }];
        if (! v.empty()) return v;
        Unit u (c.id); option (u, c);
        u.mic ("mic", low ? "m421" : "m57").set ("distance", low ? 10 : 5);
        const Signal h = u.impulse (4096).first;
        for (double f : grid) v.push_back (db (std::abs (gain (h, u.fs(), f))));
        return v;
    };
    const auto apart = [&] (const SpecCabinet& x, const SpecCabinet& y)
    {
        const bool low = x.lined && y.lined;
        const auto &p = curve (x, low), &q = curve (y, low);
        double sum = 0; int n = 0;
        for (size_t i = 0; i < grid.size(); ++i) if (std::max (p[i], q[i]) > -20.0) { sum += (p[i] - q[i]) * (p[i] - q[i]); ++n; }
        return std::sqrt (sum / n);
    };
    double least = 99, off = 0; std::string pair; int relatives = 0;
    for (size_t i = 0; i < blocks.size(); ++i)
        for (const auto& other : kSpecCabinets)
        {
            const bool mine = &other >= blocks.data() && &other < blocks.data() + blocks.size();
            if ((mine && &other <= &blocks[i]) || registry().find (other.id) == nullptr) continue;
            const double r = apart (blocks[i], other);
            if (r < least) { least = r; pair = std::string (blocks[i].id) + " and " + other.id; }
            // Nobody may be closer than the relative the specification names.
            if (std::string (other.id) == blocks[i].relative) { off = std::max (off, std::abs (r - blocks[i].relativeDb)); ++relatives; }
            else off = std::max (off, blocks[i].relativeDb - r);
            if (mine) { if (std::string (other.relative) == blocks[i].id) { off = std::max (off, std::abs (r - other.relativeDb)); ++relatives; } else off = std::max (off, other.relativeDb - r); }
        }
    between ("closest pair (" + pair + "), dB RMS", least, 0.3, 99);
    between ("distance to the nearest relative (" + std::to_string (relatives) + " of " + std::to_string (blocks.size()) + " blocks), largest error dB", off, 0, 0.1);
}

inline void identity (Cabinets blocks)
{
    std::printf ("\nIdentity\n");
    const std::string here = __FILE__;
    std::ifstream file (here.substr (0, here.find_last_of ("/\\")) + "/../Docs/catalog/cab.json");
    std::stringstream raw; raw << file.rdbuf();
    std::string map = raw.str();
    map.erase (std::remove_if (map.begin(), map.end(), [] (unsigned char ch) { return std::isspace (ch) != 0; }), map.end());
    int wrong = 0, missing = 0, unmapped = 0, controls = 0;
    const char* brands[] { "marshall", "fender", "vox ", "mesa", "orange", "ampeg", "celestion", "jensen", "shure", "neumann", "akg", "royer", "sennheiser", "boss", "roland", "hiwatt",
                           "bogner", "engl", "diezel", "eminence", "electro-voice", "line 6", "vintage 30", "greenback", "copperhead", "supro", "gibson", "silvertone", "matchless", "legend", "g12",
                           "soldano", "sunn", "markbass", "darkglass", "eden", "bergantino", "swr", "workingman", "portaflex", "powerhouse", "goliath", "svt", "lavoce", "bassman", "pulse xl", "altec", "le-son" };
    for (const auto& c : blocks)
    {
        const auto& i = registry().find (c.id)->info;
        if (i.name != c.name || i.reference != c.reference || i.method != mr::Method::behavioural || i.category != (c.lined ? "Bass Cabinet" : "Guitar Cabinet")) { ++wrong; std::printf ("      %s\n", i.id.c_str()); }
        if (i.note.find ("not captured") == std::string::npos) ++missing;
        std::string text = i.name + " " + i.note;
        for (const auto& p : i.params) { text += " " + p.name; for (const auto& s : p.choices) text += " " + s; }
        for (auto& ch : text) ch = (char) std::tolower ((unsigned char) ch);
        for (const char* b : brands) if (text.find (b) != std::string::npos) { ++wrong; std::printf ("      %s names %s\n", i.id.c_str(), b); }
        if (map.find ("\"block\":\"" + i.id + "\"") == std::string::npos) { ++unmapped; std::printf ("      %s is not in the coverage map\n", i.id.c_str()); }

        const char* first[6] { "mic", "position", "distance", "angle", "mic2", "blend" };
        bool right = i.params.size() >= 18, horn = false;
        for (size_t k = 0; right && k < 6; ++k) right = i.params[k].id == first[k];
        for (const auto& p : i.params) horn = horn || p.id == "horn";
        right = right && horn == (c.hornFrom > 0) && i.params[2].def == (float) c.distance && kSpecMics[(size_t) i.params[0].def].key == std::string (c.mic);
        if (! right) { ++controls; std::printf ("      controls of %s\n", i.id.c_str()); }
    }
    between ("name, reference, method and no product names elsewhere", wrong, 0, 0);
    between ("notes that do not say the response is calculated", missing, 0, 0);
    between ("blocks that the coverage map does not use", unmapped, 0, 0);
    between ("blocks whose first six controls, horn, microphone or distance are not those of the specification", controls, 0, 0);
}
} // namespace cabtest
