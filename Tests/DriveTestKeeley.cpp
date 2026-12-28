// The boost with two transistors against the drawing worked out by hand, and the box with two sides: what its maker's card promises, in numbers.
#include "DriveTestPaper.h"

#include <map>

using namespace drivetest;

namespace
{
const std::vector<std::string> kIds { "drive.sickle", "drive.tandem" };

// One 2N5458 with 680 ohms below and 4.7k above on 17.5 V: current by bisection, then slope and channel.
struct Fet { double amps, gm, ro, drain; };
Fet fet()
{
    double lo = 0.0, hi = 2.9; const auto id = [&] (double v) { return 6.0e-3 * std::pow (1.0 - v / 2.9, 2.0) * (1.0 + 0.01 * (17.5 - 5380.0 * v / 680.0)); };
    for (int i = 0; i < 60; ++i) { const double v = 0.5 * (lo + hi); (id (v) > v / 680.0 ? lo : hi) = v; }
    const double i = lo / 680.0; return { i, 2.0 * i / (2.9 - lo), 1.0 / (0.01 * i), 17.5 - 4700.0 * i };
}
// Volts out of a stage per volt in, with `below` ohms at the source and `load` at the drain.
Cx stage (const Fet& f, Cx below, Cx load) { return -f.gm * f.ro * load / (load + f.ro + below * (1.0 + f.gm * f.ro)); }
double byHand (double hz, bool pulled, double volume)
{
    const Fet f = fet(); const Cx s (0.0, 2.0 * kPi * hz); const auto beside = [] (Cx a, Cx b) { return a * b / (a + b); }; const auto cap = [&] (double c) { return 1.0 / (s * c); };
    const Cx first = stage (f, pulled ? beside (680.0, cap (10.0e-6)) : Cx (680.0), beside (4700.0, 1.0e6 + cap (220.0e-9))) * 1.0e6 / (1.0e6 + cap (220.0e-9)), in = 1.0e6 / (1.0e6 + cap (220.0e-9));
    const double track = 250.0e3, lower = beside (track * volume, 1.0e6).real(); const Cx end = beside (track * (1.0 - volume) + lower, cap (pulled ? 16.0e-9 : 1.0e-9)), load = beside (4700.0, end + cap (220.0e-9));
    return db (std::abs (in * first * stage (f, 680.0, load) * end / (end + cap (220.0e-9)) * lower / (track * (1.0 - volume) + lower)));
}
double tone (Subject& s, double hz, double peak) { s.reset(); Samples x (24000); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kFs)); return std::abs (line (s.run (x), hz, 9600)); }
} // namespace

int main (int argc, char** argv)
{
    size_t first = 0; while (first < Subject::all().size() && Subject::all()[first]->info.id != kIds[0]) ++first;
    const size_t last = first + kIds.size(); bool row = last <= Subject::all().size(); for (size_t i = 0; row && i < kIds.size(); ++i) row = Subject::all()[first + i]->info.id == kIds[i];
    yes ("both are there, one after the other", row); if (! row) return finish();

    section ("Sickle Boost against the drawing");
    {
        Subject s ("drive.sickle"); s.pedal().observe ({ "b", "e" }); s.pedal().prepare (kFs, 128); const auto volts = [&] (const char* n) { return s.pedal().net().voltage (s.pedal().state(), n); };
        close ("first drain, V", volts ("b"), fet().drain, 0.02); close ("second drain, V", volts ("e"), fet().drain, 0.02); within ("  near half of the supply, where builders are told to put it, V", volts ("b"), 7.9, 9.6);
        double worst = 0.0; for (bool pulled : { false, true }) for (double volume : { 0.12, 0.5, 1.0 }) for (double hz : { 40.0, 80.0, 200.0, 700.0, 2000.0, 5000.0, 9000.0 })
        { s.defaults(); s.set ("volume", 10.0 * volume); s.set ("boost", pulled ? 1.0 : 0.0); s.reset(); worst = std::max (worst, std::abs (gain (s, hz) - byHand (hz, pulled, volume))); }
        within ("42 places of both knobs and frequencies, furthest from the hand, dB", worst, 0.0, 0.35);
        s.defaults(); s.set ("volume", 10.0); s.reset(); within ("all the way up, dB at 700 Hz", gain (s, 700.0), 23.0, 26.0); s.set ("boost", 1.0); s.reset(); within ("pulled: the maker's 30 dB", gain (s, 700.0), 29.0, 33.0);
        within ("  and fatter: 5 kHz against 700 Hz, dB", gain (s, 5000.0) - gain (s, 700.0), -9.0, -5.0);
        s.defaults(); within ("no diodes: second harmonic of a soft note over the third, dB", harmonic (s, 0.03, 2) - harmonic (s, 0.03, 3), 10.0, 90.0);
    }

    section ("Tandem Drive against the card");
    {
        Subject s ("drive.tandem"); const auto at = [&] (std::vector<std::pair<const char*, double>> set) { s.defaults(); for (const auto& [n, x] : set) s.set (n, x); s.reset(); };
        at ({ { "drive", 0.0 } }); within ("both sides off: what goes in comes out, dB", gain (s, 700.0), -0.01, 0.01);
        at ({ { "gain", 0.0 } }); within ("Drive: full range, 80 Hz against 700 Hz, dB", gain (s, 80.0) - gain (s, 700.0), -4.0, 0.5); within ("  and 5 kHz, dB", gain (s, 5000.0) - gain (s, 700.0), -4.0, 1.0);
        const double least = gain (s, 700.0); at ({ { "gain", 10.0 } }); within ("  Gain from a crunch to filthy, dB", gain (s, 700.0) - least, 40.0, 60.0);
        at ({ { "gain", 7.0 } }); const double loud = tone (s, 220.0, 0.25), soft = tone (s, 220.0, 0.025); within ("  sustain: a tenth of the stroke, dB less", db (loud / soft), -3.0, 6.0);
        at ({ { "gain", 7.0 } }); const double after = [&] { Samples x (48000, 0.0f); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) ((i < 12000 ? 0.6 : 0.02) * std::sin (2.0 * kPi * 330.0 * (double) i / kFs)); const auto y = s.run (x); double early = 0.0, late = 0.0; for (size_t i = 12200; i < 13200; ++i) early += y[i] * y[i]; for (size_t i = 40000; i < 41000; ++i) late += y[i] * y[i]; return 10.0 * std::log10 (late / early); }();
        within ("  after a hard stroke a soft note comes up, dB", after, 0.3, 30.0);
        at ({ { "drive", 0.0 }, { "boost", 1.0 }, { "gain2", 0.0 } }); within ("Boost: almost clean at the left, % at 0.1", harmonics (s, 0.44), 0.0, 3.0);
        const auto hump = [&] { return gain (s, 800.0) - 0.5 * (gain (s, 80.0) + gain (s, 6000.0)); }; const double flat = hump(); within ("  a little less below and on top, dB", flat, 3.0, 12.0);
        at ({ { "drive", 0.0 }, { "boost", 1.0 }, { "gain2", 6.0 } }); within ("  the middle comes in with Gain, dB more", hump() - flat, 4.0, 20.0);
        at ({ { "drive", 0.0 }, { "boost", 1.0 }, { "level2", 10.0 } }); within ("  this one is loud, dB", gain (s, 800.0), 20.0, 40.0);
        const auto stacked = [&] (double order, double level) { at ({ { "boost", 1.0 }, { "gain", 4.0 }, { "gain2", 1.0 }, { "order", order }, { "level2", level } }); return tone (s, 220.0, 0.08); };
        within ("Drive first, then the boost: a lift for the solo, dB", db (stacked (0.0, 7.0) / stacked (0.0, 4.0)), 5.0, 20.0); within ("Boost first: more dirt and hardly louder, dB", db (stacked (1.0, 7.0) / stacked (1.0, 4.0)), -3.0, 5.0);
        for (const char* t : { "tone", "tone2" }) { at ({ { "drive", t[4] == 0 ? 1.0 : 0.0 }, { "boost", t[4] == 0 ? 0.0 : 1.0 }, { t, 0.0 } }); const double dark = gain (s, 4000.0) - gain (s, 300.0); s.set (t, 10.0); s.reset(); within (std::string ("  ") + t + " to the right for more treble, dB at 4 kHz", gain (s, 4000.0) - gain (s, 300.0) - dark, 10.0, 30.0); }
    }

    if (argc > 1 && std::string (argv[1]) == "--short") return finish();
    section ("Not the same block twice: the nearest of all drives");
    {
        std::map<std::string, std::vector<double>> pictures; for (const auto& d : Subject::all()) pictures[d->info.id] = portrait (*d);
        for (const auto& id : kIds) { double d = 1.0e9; std::string near; for (const auto& [other, p] : pictures) if (other != id) if (const double e = between (pictures[id], p); e < d) { d = e; near = other; } within (id + ": from " + near + ", dB", d, 0.8, 100.0); }
    }
    checkContract (first, last);
    return checkFolding (first, last);
}
