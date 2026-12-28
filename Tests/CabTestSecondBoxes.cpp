// The low end of the bass cabinets 53 to 82 of the specification: the calculation against
// the figures the makers publish, and driver, box and port of every block, found from the
// sound that comes out of it.
#include "CabTestHorn.h"

using namespace cabtest;

namespace
{
// What the makers print, or a shop or a forum for them; the addresses are in the
// specification ("lowEnd.published"). 0: not given. `given` is false where a frequency
// comes without a level and was taken as the one of the column it stands in.
struct Published { const char* id; double f3, f6, f10; bool given; double percent; };
const Published kPublished[] {
    { "cab.yellow-b410",  0,  0, 35, false, 2 },
    { "cab.pacific-b410", 0,  0, 40, false, 3 },
    { "cab.north-b212",   0,  0, 36, true,  2 },
    { "cab.north-b410",   0,  0, 36, true,  2 },
    { "cab.orchard-b118", 42, 0, 0,  true,  10 },  // forum, for a cabinet of the maker without its name; the note says it is missed
    { "cab.orchard-b410", 50, 0, 0,  true,  2 },
    { "cab.ridge-b610",   48, 0, 0,  false, 2 },
    { "cab.flag-b115",    50, 0, 33, true,  2 },
    { "cab.flag-b410",    60, 0, 43, true,  7 },   // steeper than this driver falls in a sealed box of this size; the note gives both
    { "cab.flag-b810",    58, 0, 40, true,  2 },
    { "cab.flag-b410d",   48, 0, 28, true,  3 },
    { "cab.flag-b410x",   0,  0, 33, false, 2 },
    { "cab.flag-b112",    70, 0, 35, true,  9 },   // the driver is a stand-in; the note gives both
    { "cab.work-b115",    0, 40, 0,  true,  2 },
    { "cab.hall-b410",    40, 0, 0,  true,  2 },
};

void published()
{
    // The far field of driver, box and port. A microphone close to the cone hears
    // something else, so this is the second calculation; boxes() and CabTestSecondTheory
    // hold the blocks against it.
    std::printf ("\nLow end against the published figures, amplifier with a damping of 50\n");
    for (const auto& p : kPublished)
    {
        const Theory t (specOf (p.id));
        const auto at = [&] (double drop) { double f = 400; while (f > 12 && t.farDb (f, 50) - t.farDb (1000, 50) > -drop) f /= 1.0005; return f; };
        for (const auto& [hz, drop] : { std::pair { p.f3, 3.0 }, { p.f6, 6.0 }, { p.f10, 10.0 } })
            if (hz > 0) between (std::string (p.id) + ": -" + std::to_string ((int) drop) + " dB, published " + std::to_string ((int) hz) + (p.given ? " Hz" : " Hz without a level"), at (drop), hz * (1 - p.percent / 100), hz * (1 + p.percent / 100));
    }
    const Theory tower (specOf ("cab.tower-b808"));
    double f = 400; while (tower.farDb (f, 50) - tower.farDb (1000, 50) > -10) f /= 1.0005;
    near ("cab.tower-b808: 42 Hz at -10 dB instead of the published 28, as the note says", f, 42, 1);
}

// The damping of the amplifier acts on the driver only, so the quotient of a response at
// two dampings contains driver, box and port but no microphone, cone or room. The second
// calculation, cut to the same 42.7 ms, is made to fit that quotient by moving one value;
// where the fit is best is the value the block has.
void boxes()
{
    std::printf ("\nBass cabinets: driver, box and port, found from the sound at two dampings of the amplifier\n");
    struct Worst { double percent = 0; std::string where; void take (double factor, const char* id) { const double p = 100 * std::abs (factor - 1); if (p > percent) { percent = p; where = id; } } } tuning, volume, resonance;
    double rest = 0; int ports = 0, sealed = 0, open = 0;
    for (const auto& c : cabinetsFrom (42, 41))
    {
        if (! c.lined) continue;
        const std::string type = c.type;
        ++(type == "vented" ? ports : (type == "closed" ? sealed : open));
        Unit u (c.id);
        if (c.hornFrom > 0) u.set ("horn", -30);
        u.set ("reflections", 0);
        const Signal tight = u.set ("damping", 50).impulse (2048).first, loose = u.set ("damping", 2).impulse (2048).first;
        std::vector<double> hz, got;
        for (double f = 28; f < 200; f *= 1.06) { hz.push_back (f); got.push_back (db (std::abs (gain (tight, 48000, f) / gain (loose, 48000, f)))); }
        Stand s { &byKey (kSpecMics, c.mic) }; s.distance = c.distance / 100; s.reflections = 0;
        const double own = c.resonance > 0 ? c.resonance : byKey (kSpecDrivers, c.driver).resonance;
        const auto error = [&] (double fb, double litres, double fs)
        {
            SpecCabinet other = c; other.tuning *= fb; other.litres *= litres; other.resonance = own * fs;
            const Theory t (other);
            s.damping = 50; const auto a = t.impulse (s); s.damping = 2; const auto b = t.impulse (s);
            double e = 0;
            for (size_t i = 0; i < hz.size(); ++i) e += std::pow (db (std::abs (HornTheory::gain (a, hz[i]) / HornTheory::gain (b, hz[i]))) - got[i], 2);
            return e;
        };
        const auto vertex = [] (double low, double middle, double high, double step) { return 1 + 0.5 * step * (low - high) / (low - 2 * middle + high); }; // of a parabola
        const double middle = error (1, 1, 1), fs = vertex (error (1, 1, 0.97), middle, error (1, 1, 1.03), 0.03);
        const double fb = type == "vented" ? vertex (error (0.97, 1, 1), middle, error (1.03, 1, 1), 0.03) : 1.0, vb = type != "open" ? vertex (error (1, 0.93, 1), middle, error (1, 1.07, 1), 0.07) : 1.0;
        std::printf ("      %-18s driver %5.2f Hz (%5.2f)", c.id, fs * own, own);
        if (type != "open") std::printf (", box %5.1f litres (%5.1f)", vb * c.litres, c.litres);
        if (type == "vented") std::printf (", port %5.2f Hz (%4.1f)", fb * c.tuning, c.tuning);
        std::printf ("\n");
        resonance.take (fs, c.id); volume.take (vb, c.id); tuning.take (fb, c.id);
        rest = std::max (rest, std::sqrt (middle / (double) hz.size())); // the Q would show here
    }
    between ("with a port", ports, 19, 19);
    between ("sealed", sealed, 8, 8);
    between ("open", open, 3, 3);
    between ("resonance of the driver, largest error (" + resonance.where + "), %", resonance.percent, 0, 0.5);
    between ("inside volume, largest error (" + volume.where + "), %", volume.percent, 0, 1.0);
    between ("tuning of the port, largest error (" + tuning.where + "), %", tuning.percent, 0, 0.5);
    between ("what is left of the quotient at the values of the specification, dB RMS", rest, 0, 0.03);
}
} // namespace

int main()
{
    published();
    boxes();
    return finish();
}
