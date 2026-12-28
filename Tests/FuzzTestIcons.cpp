// The fuzzes in Icon*.cpp against what is published about them, and against a second solver.
// Every netlist here is typed in again from the drawings and solved as one piece, so a wrong
// value shows up, and so does what the split into several nets costs.
//   FuzzTestIcons            all
//   FuzzTestIcons tempest    the lines of one block
#include "FuzzTestContract.h"

using namespace fuzztest;
namespace
{
std::string only;
bool wanted (const std::string& id) { return only.empty() || id == "fuzz." + only; }
double audio (double knob) { return mr::circuit::taperFraction (mr::circuit::Taper::audio, 0.1 * knob); }
double reversed (double knob) { return mr::circuit::taperFraction (mr::circuit::Taper::reverseAudio, 0.1 * knob); }

constexpr Transistor silicon (double hfe) { return { 4.0e-14, hfe, 3.0 }; }
constexpr Transistor germanium (double hfe, double leak = 0.8e-6, double is = 1.0e-6) { return { is, hfe, is / leak }; }
constexpr Junction ge { 2.0e-7, 1.3 }, lamp { 3.0e-18, 1.95 };

using Knobs = std::vector<std::pair<const char*, double>>;
void turn (Unit& u, const Knobs& k) { u.defaults(); u.turn ("pickup", 2.0); u.turn ("trim", 0.0); for (const auto& [id, v] : k) u.turn (id, v); u.fx().reset(); }

// Small-signal gain of a block at five frequencies against the reference.
void same (const std::string& id, const Knobs& knobs, const std::string& out, const std::function<void (Reference&)>& build, double tolerance)
{
    if (! wanted (id)) return;
    Unit u (id); turn (u, knobs);
    Reference r; r.input ("in"); r.R ("in", "jack", 1.0e3); r.C ("in", "jack", 500.0e-12); r.supply ("va", 9.0);
    build (r);
    std::string name = id; for (const auto& [k, v] : knobs) { char t[48]; std::snprintf (t, sizeof t, ", %s %g", k, v); name += t; }
    if (! yes (name + ": the reference finds a bias point", r.solve())) return;
    double most = 0.0;
    for (double hz : { 82.0, 220.0, 1000.0, 3000.0, 6000.0 })
    {
        const double got = u.gain (hz), want = r.gain (hz, out);
        if (std::abs (got - want) > tolerance) std::printf ("      %6.0f Hz: block %.2f dB, reference %.2f dB\n", hz, got, want);
        most = std::max (most, std::abs (got - want));
    }
    between (name + ": gain at 5 frequencies, dB apart", most, 0, tolerance);
}

// Common emitter with feedback from collector to base, as in the sustain fuzzes.
void stage (Reference& r, const std::string& b, const std::string& c, const std::string& e, const Transistor& t, const std::string& supply, double load, double foot)
{
    r.R (b, "0", 100.0e3); r.R (b, c, 470.0e3); r.C (b, c, 470.0e-12); r.R (supply, c, load); r.R (e, "0", foot); r.Q (c, b, e, t);
}
void pair (Reference& r, const std::string& a, const std::string& b, const Junction& up, const Junction& down) { r.D (a, b, up); r.D (b, a, down); }

void circuits()
{
    const auto q = silicon (220.0);
    for (double plain : { 0.0, 1.0 })
        same ("fuzz.tempest", { { "expander", 6.0 }, { "balance", 8.0 }, { "tone", plain } }, "out", [&] (Reference& r)
        {
            r.R ("jack", "n", 22e3); r.C ("n", "b1", 10e-6); r.R ("b1", "f", 100e3); r.R ("b1", "0", 100e3); r.Q ("c1", "b1", "e1", q); r.R ("va", "c1", 47e3); r.R ("e1", "0", 1.8e3); r.C ("va", "c1", 1e-9);
            r.Q ("va", "c1", "e2", q); r.R ("e2", "0", 10e3); r.R ("e2", "f", 470e3); r.C ("e2", "x", 10e-6); r.R ("x", "f", 47e3); r.C ("f", "0", 100e-9);
            r.C ("e2", "p", 10e-6); r.pot ("0", "w", "p", 50e3, 0.6); r.C ("w", "b3", 10e-6); r.R ("va", "b3", 220e3); r.R ("b3", "0", 150e3); r.Q ("c3", "b3", "e3", q); r.R ("va", "c3", 10e3); r.R ("e3", "0", 10e3);
            r.C ("c3", "m", 10e-6); r.R ("m", "b4", 470); r.C ("e3", "o", 10e-6); r.R ("o", "b5", 470); for (const char* b : { "b4", "b5" }) { r.R ("va", b, 100e3); r.R (b, "0", 22e3); }
            r.Q ("cc", "b4", "ee", silicon (235)); r.Q ("cc", "b5", "ee", silicon (205)); r.R ("va", "cc", 10e3); r.R ("ee", "0", 1.8e3); r.C ("ee", "0", 10e-6);
            r.C ("cc", "d", 10e-6); pair (r, "d", "0", ge, ge); r.C ("d", "t", 10e-6); r.R ("t", "k", 47e3); r.R ("k", "0", 10e3); r.R ("t", "s", 22e3); r.C ("s", "0", 100e-9); r.C ("t", "a", 1e-9); r.R ("a", "s", 10e3);
            r.pot ("0", "v", plain > 0.5 ? "k" : "a", 50e3, 0.8); r.C ("v", "b6", 10e-6); r.R ("va", "b6", 100e3); r.R ("b6", "0", 15e3); r.Q ("c6", "b6", "e6", q); r.R ("va", "c6", 10e3); r.R ("e6", "0", 1e3); r.C ("c6", "out", 10e-6); r.R ("out", "0", 100e3);
        }, 0.8);
    for (double fuzz : { 0.0, 5.0, 10.0 })
        same ("fuzz.hornet", { { "fuzz", fuzz }, { "volume", 8.0 } }, "out", [&] (Reference& r)
        {
            const auto t = silicon (240); r.C ("jack", "b1", 47e-9); r.R ("b1", "c1", 2.2e6); r.C ("b1", "c1", 1e-9); r.R ("va", "c1", 22e3); r.Q ("c1", "b1", "0", t);
            r.C ("c1", "b2", 47e-9); r.R ("b2", "c2", 1.2e6); r.Q ("c2", "b2", "0", t); r.R ("c2", "m", 47e3); r.R ("m", "va", 100e3); r.C ("m", "va", 47e-9);
            r.C ("c2", "3", 3.3e-9); r.C ("c1", "w", 2.2e-9); r.pot ("1", "w", "3", 50e3, 0.1 * fuzz); r.R ("1", "s", 10e3); r.C ("1", "o", 1e-9); r.R ("o", "s", 15e3); r.C ("s", "0", 100e-9); r.pot ("0", "out", "o", 50e3, 0.8);
        }, 0.3);
    for (double depth : { 1.0, 8.0 })
        same ("fuzz.rasp", { { "depth", depth } }, "w", [&] (Reference& r)
        {
            r.C ("jack", "b1", 50e-9); r.R ("b1", "c1", 470e3); r.R ("va", "c1", 470e3); r.Q ("c1", "b1", "0", silicon (130)); r.C ("c1", "b2", 50e-9); r.R ("b2", "c2", 470e3); r.R ("va", "c2", 470e3); r.Q ("c2", "b2", "0", silicon (110));
            r.C ("c1", "a", 2e-9); r.C ("c2", "b", 2e-9); r.R ("b", "0", 22e3); r.pot ("a", "w", "b", 350e3, 0.1 * depth); r.R ("w", "0", 33e3);
        }, 0.6);
    const auto flock = [&] (Reference& r, double sustain, double tone, double volume, bool octave)
    {
        const auto t = silicon (300); r.R ("jack", "0", 1e6); r.C ("jack", "b1", 100e-9); r.Q ("c1", "b1", "e1", t); r.R ("va", "c1", 47e3); r.R ("e1", "0", 1e3); r.R ("b1", "m", 47e3); r.R ("m", "0", 100e3); r.C ("m", "0", 100e-9); r.R ("m", "e2", 100e3); r.C ("b1", "e2", 1e-9);
        r.Q ("c2", "c1", "e2", t); r.R ("va", "c2", 4.7e3); r.R ("e2", "0", 4.7e3); r.C ("c2", "x", 10e-6); r.R ("x", "0", 100e3); r.C ("e2", "y", 10e-6); r.R ("y", "0", 100e3); r.R ("va", "j", 100e3); r.D ("j", "x", ge); if (octave) r.D ("j", "y", ge);
        r.C ("j", "s", 10e-6); r.pot ("0", "w", "s", 50e3, audio (sustain)); r.C ("w", "b3", 10e-6); r.R ("va", "b3", 150e3); r.R ("b3", "0", 15e3); r.Q ("c3", "b3", "e3", t); r.R ("va", "c3", 10e3); r.R ("e3", "0", 1e3); r.C ("e3", "0", 10e-6);
        r.C ("c3", "d", 10e-6); pair (r, "d", "0", ge, ge); r.C ("d", "h", 3e-9); r.R ("d", "l", 22e3); r.C ("l", "0", 47e-9); r.R ("l", "f", 4.7e3); r.pot ("f", "tw", "h", 50e3, 0.1 * tone);
        r.C ("tw", "b4", 10e-6); r.R ("va", "b4", 470e3); r.R ("b4", "0", 47e3); r.Q ("c4", "b4", "e4", t); r.R ("va", "c4", 10e3); r.R ("e4", "0", 1.5e3); r.C ("c4", "o", 10e-6); r.pot ("0", "out", "o", 50e3, audio (volume));
    };
    // With both diodes on, small signals cancel: the plain fuzz shows the values.
    same ("fuzz.flock", { { "sustain", 6.0 }, { "tone", 3.0 }, { "volume", 8.0 }, { "octave", 0.0 } }, "out", [&] (Reference& r) { flock (r, 6, 3, 8, false); }, 1.0);
    same ("fuzz.ebb", { { "sustain", 8.0 }, { "tone", 7.0 }, { "volume", 8.0 }, { "octave", 0.0 }, { "swellOn", 0.0 } }, "out", [&] (Reference& r) { flock (r, 8, 7, 8, false); }, 1.0);
    for (double second : { 0.0, 1.0 })
        same ("fuzz.simmer", { { "harmonics", 8.0 }, { "balance", 7.0 }, { "version", second } }, "out", [&] (Reference& r)
        {
            const bool b = second > 0.5; r.pot ("0", "w", "jack", 100e3, audio (8)); r.C ("w", "0", 100e-12); r.C ("w", "b1", 47e-9); auto t = germanium (80, 1.5e-6); t.pnp = true; r.Q ("c1", "b1", "e", t); r.R ("b1", "c1", b ? 51e3 : 220e3); r.R ("c1", "0", b ? 91e3 : 20e3);
            r.Q ("c2", "b2", "e", silicon (250)); r.R ("va", "c2", 91e3); r.R ("c2", "b2", b ? 3.9e6 : 750e3); r.C ("b2", "c1", b ? 2.2e-6 : 1e-6); r.C ("e", "0", 47e-6); r.C ("c1", "0", b ? 1.5e-9 : 1e-9); r.C ("c2", "o", 100e-9); r.R ("o", "r", 4.7e3); r.D ("r", "0", ge); r.D ("0", "o", ge); r.pot ("0", "out", "o", 50e3, audio (7));
        }, 0.4);
    for (double pinch : { 2.0, 7.0 })
        same ("fuzz.tundra", { { "output", 10.0 }, { "eq", 6.0 }, { "pinch", pinch }, { "wool", 6.0 } }, "out", [&] (Reference& r)
        {
            const auto t = silicon (200); r.C ("jack", "b1", 220e-9); r.C ("b1", "0", 10e-9); r.Q ("c1", "b1", "0", t); r.R ("va", "c1", 56e3); r.Q ("c2", "c1", "e2", t); r.R ("va", "c2", 22e3); r.R ("e2", "0", 2.2e3); r.R ("b1", "e2", 100e3 + 500e3 * (1 - 0.1 * pinch));
            r.C ("e2", "f", 100e-6); r.R ("f", "0", 1 + 5e3 * (1 - reversed (6))); r.C ("c2", "h", 10e-9); r.C ("c2", "m", 100e-6); r.R ("m", "h", 10e3); r.R ("m", "l", 5.1e3); r.C ("l", "0", 220e-9); r.pot ("l", "tw", "h", 10e3, 0.6); r.C ("tw", "out", 100e-9); r.R ("out", "0", 10e3);
        }, 0.4);
    same ("fuzz.thresher", { { "volume", 7.0 }, { "sustain", 6.0 }, { "tone", 4.0 }, { "blend", 0.0 } }, "out", [&] (Reference& r)
        {
            // The guitar's way through Blend: the preamplifier and the foot of the Sustain control.
            const auto t = silicon (300); r.R ("jack", "n", 15e3); r.C ("n", "b1", 100e-9); r.R ("b1", "0", 150e3); r.R ("b1", "m", 560e3); r.Q ("c1", "b1", "e1", t); r.R ("va", "c1", 47e3); r.R ("e1", "0", 1.5e3); r.Q ("va", "c1", "e2", t); r.R ("e2", "0", 10e3); r.R ("e2", "m", 120e3); r.C ("m", "0", 50e-9);
            r.C ("e2", "s", 10e-6); r.R ("s", "foot", 10e3); r.R ("foot", "0", 680); r.R ("foot", "wet", 100e3); r.R ("wet", "0", 10e3); r.C ("foot", "out", 100e-9); r.R ("out", "0", 1e6);
        }, 0.6);
    for (double timbre : { 1.0, 8.0 })
        same ("fuzz.bramble", { { "sustain", 6.0 }, { "balance", 8.0 }, { "timbre", timbre }, { "level", 10.0 } }, "out", [&] (Reference& r)
        {
            r.C ("jack", "b1", 100e-9); r.R ("b1", "0", 100e3); r.R ("va", "b1", 470e3); r.Q ("c", "b1", "e1", germanium (65)); r.R ("e1", "0", 10e3); r.Q ("c", "e1", "e2", germanium (75)); r.R ("va", "c", 10e3); r.R ("e2", "0", 3.3e3); r.C ("e2", "0", 4.7e-6); r.C ("c", "s", 4.7e-6); r.pot ("0", "b3", "s", 100e3, 0.6); r.D ("0", "b3", ge);
            r.Q ("c3", "b3", "0", germanium (90, 1.5e-6)); r.R ("va", "top", 27e3); r.pot ("0", "bw", "top", 10e3, 0.8); r.R ("bw", "c3", 15e3); r.C ("c3", "a", 100e-9); r.C ("c3", "b", 1e-9); r.R ("b", "0", 10e3); r.pot ("b", "out", "a", 100e3, 0.1 * timbre); r.R ("out", "0", 1e6);
        }, 0.4);
    for (double tone : { 2.0, 8.0 })
        same ("fuzz.moor", { { "level", 8.0 }, { "tone", tone }, { "fuzz", 4.0 }, { "shift", 7.0 } }, "out", [&] (Reference& r)
        {
            const auto g = germanium (110, 1.0e-6); r.R ("jack", "0", 1e6); r.R ("jack", "n", 39e3); r.C ("n", "b1", 100e-9); stage (r, "b1", "c1", "e1", silicon (200), "va", 15e3, 100); r.C ("c1", "s", 100e-9); r.R ("foot", "0", 2.2e3); r.pot ("foot", "w", "s", 50e3, 0.4);
            r.C ("w", "n2", 100e-9); r.R ("n2", "b2", 8.2e3); stage (r, "b2", "c2", "e2", g, "va", 15e3, 100); r.C ("c2", "k2", 100e-9); pair (r, "b2", "k2", lamp, lamp); r.C ("c2", "n3", 100e-9); r.R ("n3", "b3", 8.2e3); stage (r, "b3", "c3", "e3", g, "va", 15e3, 100); r.C ("c3", "k3", 100e-9); pair (r, "b3", "k3", lamp, lamp);
            r.R ("c3", "l", 39e3); r.C ("l", "0", 6.8e-9); r.C ("c3", "h", 6.8e-9); r.R ("h", "0", 2.2e3 + 25e3 * 0.3); r.pot ("l", "tw", "h", 100e3, 0.1 * tone); r.C ("tw", "b4", 100e-9); r.R ("b4", "0", 100e3); r.R ("va", "b4", 390e3); r.Q ("c4", "b4", "e4", silicon (200)); r.R ("va", "c4", 10e3); r.R ("e4", "0", 2.2e3); r.C ("c4", "o", 100e-9); r.pot ("0", "out", "o", 1e6, audio (8));
        }, 1.0);
    same ("fuzz.brine", { { "loudness", 8.0 }, { "filter", 6.0 }, { "sustain", 3.0 }, { "scoop", 5.0 }, { "crunch", 4.0 }, { "clip", 3.0 }, { "voice", 6.0 } }, "out", [&] (Reference& r)
        {
            const auto t = silicon (180); const Junction si; for (const char* n : { "1", "2", "3" }) { r.R ("va", std::string ("v") + n, 4.7e3); r.C (std::string ("v") + n, "0", 1e-6); }
            r.R ("jack", "0", 1e6); r.R ("jack", "n", 33e3); r.C ("n", "b1", 100e-9); stage (r, "b1", "c1", "e1", t, "v1", 10e3, 100); r.C ("c1", "s", 1e-6); r.R ("foot", "0", 1e3); r.pot ("foot", "w", "s", 100e3, 0.3); r.C ("w", "n2", 1e-6); r.R ("n2", "b2", 10e3); stage (r, "b2", "c2", "e2", t, "v2", 10e3, 100);
            r.pot ("i", "b2", "ii", 500e3, 0.3); pair (r, "ii", "k1", lamp, lamp); r.C ("k1", "c2", 47e-9); pair (r, "i", "k2", si, si); r.C ("k2", "c2", 100e-9); r.C ("c2", "n3", 1e-6); r.R ("n3", "b3", 10e3); stage (r, "b3", "c3", "e3", t, "v3", 10e3, 100); r.R ("b3", "k3", 1 + 500e3 * audio (4)); pair (r, "k3", "k4", si, si); r.C ("k4", "c3", 100e-9);
            r.C ("c3", "t", 1e-6); r.R ("t", "l", 33e3); r.C ("l", "0", 100e-9); r.C ("t", "g", 33e-9); r.C ("t", "p", 3.3e-9); r.pot ("p", "h", "g", 500e3, 0.6); r.R ("h", "0", 1.5e3 + 25e3); r.pot ("l", "tw", "h", 100e3, 0.6); r.C ("tw", "b4", 1e-6); r.R ("b4", "0", 100e3); r.R ("va", "b4", 470e3); r.Q ("c4", "b4", "e4", t); r.R ("va", "c4", 10e3); r.R ("e4", "0", 1.5e3); r.C ("c4", "o", 47e-6); r.R ("o", "z", 150); r.pot ("0", "out", "z", 100e3, 0.8);
        }, 1.0);
    for (double mode : { 0.0, 1.0, 2.0, 3.0 })
        same ("fuzz.rind", { { "volume", 8.0 }, { "tone", 6.0 }, { "curds", 5.0 }, { "mode", mode } }, "out", [&] (Reference& r)
        {
            r.supply ("vr", 8.7); r.R ("jack", "0", 2.2e6); r.C ("jack", "i", 47e-9); r.R ("i", "p", 1e3); r.C ("p", "0", 1.5e-9); r.R ("p", "0", 330e3); r.O ("p", "f", "f", 1e5); r.C ("f", "b1", 47e-9); r.Q ("c1", "b1", "e1", silicon (330)); r.R ("vr", "c1", 100e3); r.R ("e1", "0", 470); r.Q ("c2", "c1", "e2", silicon (450)); r.R ("vr", "c2", 10e3); r.C ("c1", "c2", 47e-12);
            r.R ("e1", "g", 470e3); r.C ("g", "c2", 47e-9); r.R ("b1", "e2", 100e3); r.pot ("0", "w", "e2", 1e3, 0.5); r.C ("w", "0", 4.7e-6); if (mode > 2.5) r.R ("w", "0", 1.5e3); r.C ("c2", "x", 47e-9); r.R ("x", "k", 47e3); r.D ("k", "0", {}); r.D ("0", "k", { 8.0e-14, 1.0 });
            r.R ("k", "l", 47e3); r.C ("l", "0", 10e-9); r.C ("k", "h", mode > 1.5 ? 9e-9 : 2.2e-9); r.R ("h", "0", 47e3); r.pot ("l", "tw", "h", 100e3, 0.6); r.C (mode < 0.5 ? "k" : "tw", "q", 47e-9); r.R ("q", "0", 330e3);
            r.O ("q", "m", "a", 1e5); r.R ("m", "a", 33e3); r.C ("m", "a", 100e-12); r.R ("m", "s", 10e3); r.R ("s", "z", 4.7e3); r.C ("z", "0", 100e-9); r.R ("a", "b", 470); r.C ("b", "v", 4.7e-6); r.pot ("0", "out", "v", 10e3, audio (8));
        }, 0.6);
    for (double fuzz : { 2.0, 9.0 })
        same ("fuzz.ochre", { { "volume", 10.0 }, { "fuzz", fuzz }, { "input", 7.0 }, { "contour", 4.0 } }, "out", [&] (Reference& r)
        {
            r.R ("jack", "i", 15e3); r.R ("i", "0", 1e6); r.C ("i", "0", 47e-12); r.C ("i", "b1", 2.2e-6); r.Q ("c1", "b1", "0", germanium (70)); r.R ("va", "c1", 33e3); r.Q ("c2", "c1", "e2", germanium (110)); r.R ("va", "t", 620); r.R ("t", "c2", 9e3); r.C ("c1", "c2", 100e-12); r.R ("b1", "e2", 100e3);
            r.pot ("0", "w", "e2", 1e3, reversed (fuzz)); r.C ("w", "0", 22e-6); r.C ("t", "out", 100e-9); r.R ("out", "0", 500e3);
        }, 0.4);
    same ("fuzz.forge", { { "level", 10.0 }, { "attack", 8.0 } }, "out", [&] (Reference& r)
        {
            r.C ("jack", "b1", 10e-9); r.R ("b1", "0", 1e6); r.Q ("va", "b1", "e1", germanium (75, 1.8e-6, 8e-6)); r.R ("e1", "0", 8.2e3); r.C ("e1", "b2", 25e-6); r.R ("va", "b2", 470e3); r.R ("b2", "a", 1.8e3); r.R ("a", "0", 33e3); r.R ("a", "0", 40e3); r.Q ("c2", "b2", "0", germanium (80, 3e-6, 8e-6)); r.R ("va", "c2", 2.2e3);
            r.C ("c2", "b3", 100e-9); r.R ("b3", "0", 8.2e3); r.Q ("c3", "b3", "0", germanium (90, 6.3e-6, 13e-6)); r.R ("va", "c3", 15e3); r.C ("c3", "o", 100e-9); r.R ("o", "0", 56e3); r.R ("o", "out", 2.2e6); r.R ("out", "0", 500e3);
        }, 0.4);
    for (double attack : { 2.0, 8.0 })
        same ("fuzz.bellows", { { "level", 10.0 }, { "attack", attack } }, "out", [&] (Reference& r)
        {
            r.C ("jack", "0", 10e-9); r.C ("jack", "b1", 5e-6); r.R ("b1", "0", 100e3); r.Q ("c1", "b1", "0", germanium (65, 1.2e-6, 4e-6)); r.R ("va", "c1", 10e3); r.C ("c1", "b2", 100e-9); r.Q ("c2", "b2", "0", germanium (70, 0.8e-6, 4e-6)); r.R ("va", "c2", 100e3); r.Q ("c3", "c2", "e3", germanium (105, 0.8e-6, 4e-6));
            r.R ("va", "t", 470); r.R ("t", "c3", 8.2e3); r.R ("b2", "e3", 100e3); r.pot ("0", "w", "e3", 1e3, 0.1 * attack); r.C ("w", "0", 5e-6); r.C ("t", "out", 10e-9); r.R ("out", "0", 100e3);
        }, 0.4);
    for (double tone : { 1.0, 8.0 })
        same ("fuzz.tongs", { { "volume", 10.0 }, { "fuzz", 7.0 }, { "tone", tone } }, "out", [&] (Reference& r)
        {
            r.C ("jack", "b1", 100e-9); r.R ("va", "b1", 220e3); r.R ("b1", "0", 47e3); r.C ("b1", "c", 220e-12); r.Q ("c", "b1", "e1", germanium (70)); r.R ("e1", "0", 10e3); r.Q ("c", "e1", "e2", germanium (80)); r.R ("va", "c", 10e3); r.R ("e2", "0", 3.3e3); r.C ("e2", "0", 10e-6); r.C ("c", "f", 220e-9); r.R ("f", "b3", 30e3); r.D ("0", "b3", ge);
            r.Q ("c3", "b3", "0", germanium (90, 1.5e-6)); r.R ("va", "h", 10e3); r.R ("h", "0", 10e3); r.R ("h", "c3", 18e3); r.C ("h", "a", 100e-9); r.C ("c3", "b", 2.2e-9); r.R ("b", "0", 10e3); r.pot ("b", "tw", "a", 100e3, 0.1 * tone); r.R ("tw", "out", 220e3); r.R ("out", "0", 100e3);
        }, 0.4);
    same ("fuzz.rocker", { { "treadle", 5.0 }, { "level", 10.0 } }, "o", [&] (Reference& r)
        {
            const auto t = silicon (300); r.R ("jack", "0", 1e6); r.R ("jack", "n", 22e3); r.C ("n", "b1", 10e-6); r.R ("va", "b1", 100e3); r.R ("b1", "0", 10e3); r.C ("b1", "c1", 2.2e-9); r.Q ("c1", "b1", "e1", t); r.R ("va", "c1", 47e3); r.R ("e1", "0", 1.8e3); r.C ("e1", "0", 100e-9); r.Q ("c2", "c1", "e2", t); r.R ("va", "c2", 10e3); r.R ("e2", "0", 10e3);
            r.C ("c2", "b3", 1e-6); r.C ("e2", "b4", 1e-6); for (const char* b : { "b3", "b4" }) { r.R ("va", b, 100e3); r.R (b, "0", 10e3); } r.Q ("cc", "b3", "ee", silicon (260)); r.Q ("cc", "b4", "ee", silicon (230)); r.R ("va", "cc", 10e3); r.R ("ee", "0", 1.8e3); r.C ("ee", "0", 10e-6); r.C ("cc", "d", 10e-6); pair (r, "d", "0", ge, ge);
            r.C ("d", "t", 10e-6); r.R ("t", "s", 22e3); r.C ("s", "0", 100e-9); r.C ("t", "o", 4.7e-9); r.R ("s", "o", 10e3); r.R ("o", "0", 100e3); r.pot ("0", "o", "s", 250e3, 1 - 0.985 * 0.5);
        }, 0.6);
    same ("fuzz.merlin", { { "drive", 5.0 }, { "volume", 10.0 }, { "octave", 0.0 } }, "out", [&] (Reference& r)
        {
            const Transistor two { 1.0e-24, 8000.0, 3.0 }; r.C ("jack", "b1", 10e-9); r.C ("b1", "0", 470e-12); r.R ("b1", "0", 680e3); r.R ("b1", "ref", 820e3); r.R ("ref", "va", 180e3); r.C ("ref", "0", 22e-6); r.Q ("c1", "b1", "e1", { 1e-14, 180, 4, true }); r.R ("c1", "0", 100e3); r.R ("c1", "z", 220); r.C ("z", "0", 1e-9);
            r.Q ("c2", "c1", "e2", two); r.R ("va", "c2", 39e3); r.R ("e2", "0", 39e3); r.C ("e2", "0", 100e-9); r.R ("e1", "y", 220); r.R ("y", "c2", 47e3); r.C ("y", "g", 22e-6); r.R ("g", "0", 1 + 10e3 * (1 - reversed (5))); r.C ("c2", "b3", 10e-9); r.R ("va", "b3", 470e3); r.R ("b3", "0", 330e3); r.Q ("c3", "b3", "e3", two); r.R ("va", "c3", 10e3); r.R ("e3", "0", 10e3);
            r.C ("c3", "x", 22e-6); r.R ("c3", "x", 2.2e6); r.C ("e3", "w", 22e-6); r.R ("e3", "w", 820e3); r.D ("x", "o", {}); r.R ("o", "0", 100e3); r.C ("o", "v", 10e-9); r.R ("v", "0", 1e6); r.C ("v", "b4", 10e-9); r.R ("b4", "0", 1.1e6); r.O ("b4", "out", "out", 1e5); r.R ("out", "0", 9.4e3);
        }, 1.0);
}

double rest (Unit& u, int net, const char* node) { return u.inside().net (net).voltage (node); }

// Voltages that others measured in units or gave as a range for a good one.
void voltages()
{
    if (wanted ("fuzz.tempest"))
    {
        title ("fuzz.tempest: voltages of a built unit on 9.3 V, scaled to 9");
        Unit u ("fuzz.tempest"); turn (u, {}); const double k = 9.0 / 9.27;
        near ("first base", rest (u, 0, "b1"), 0.69, 0.03); near ("first collector", rest (u, 0, "c1"), 5.54 * k, 0.15); near ("first emitter", rest (u, 0, "e1"), 0.136, 0.01); near ("second emitter", rest (u, 0, "e2"), 4.93 * k, 0.15);
        near ("third base", rest (u, 1, "b3"), 3.58 * k, 0.12); near ("third collector", rest (u, 1, "c3"), 6.26 * k, 0.15); near ("third emitter", rest (u, 1, "e3"), 3.0 * k, 0.12);
        near ("last base", rest (u, 2, "b6"), 1.16 * k, 0.05); near ("last collector", rest (u, 2, "c6"), 3.75 * k, 0.15); near ("last emitter", rest (u, 2, "e6"), 0.553 * k, 0.03);
    }
    if (wanted ("fuzz.bellows"))
    {
        title ("fuzz.bellows: ranges of a build document, turned over");
        Unit u ("fuzz.bellows"); turn (u, {});
        between ("first collector", rest (u, 0, "c1"), 8.5, 9.0); between ("second collector", rest (u, 0, "c2"), 0.15, 0.25); between ("third collector", rest (u, 0, "c3"), 7.9, 8.5); between ("third emitter", rest (u, 0, "e3"), 0.08, 0.15); near ("second base", rest (u, 0, "b2"), 0.07, 0.03); near ("first base", rest (u, 0, "b1"), 0.05, 0.03);
    }
    if (wanted ("fuzz.forge"))
    {
        title ("fuzz.forge: a unit of its kind, turned over");
        Unit u ("fuzz.forge"); turn (u, { { "attack", 10.0 } });
        near ("first base", rest (u, 0, "b1"), 0.715, 0.1); near ("first emitter", rest (u, 0, "e1"), 0.676, 0.1); between ("second collector at full Attack", rest (u, 0, "c2"), 5.0, 7.0); near ("last base", rest (u, 0, "b3"), 0.051, 0.01); between ("last collector", rest (u, 0, "c3"), 7.4, 8.1);
        u.turn ("attack", 0.0); u.fx().reset(); between ("second collector without Attack", rest (u, 0, "c2"), 8.8, 9.0);
    }
}

double share (const Tone& t, int over, int under) { return db (t.h[(size_t) over] / t.h[(size_t) under]); }
void habits()
{
    // Rectifiers double the note; the switch takes that away.
    for (const char* id : { "fuzz.flock", "fuzz.ebb", "fuzz.merlin" })
        if (wanted (id))
        {
            Unit u (id); turn (u, { { "octave", 1.0 } }); if (u.has ("swellOn")) u.turn ("swellOn", 0.0); u.fx().reset(); const double on = share (u.tone (880.0, 0.03), 2, 1); u.turn ("octave", 0.0); u.fx().reset(); const double off = share (u.tone (880.0, 0.03), 2, 1);
            between (std::string (id) + ": the octave against the note, dB", on, 3, 80); between (std::string (id) + ": and with the switch off", off, -60, on - 10);
        }
    for (const char* id : { "fuzz.tempest", "fuzz.thresher", "fuzz.rocker" }) if (wanted (id)) { Unit u (id); turn (u, {}); between (std::string (id) + ": the octave against the note, dB", share (u.tone (660.0, 0.05), 2, 1), 3, 80); }
    if (wanted ("fuzz.tempest"))
    {
        Unit u ("fuzz.tempest"); turn (u, { { "tone", 0.0 } }); const double low = u.gain (160.0), hole = u.gain (1000.0), high = u.gain (6000.0); between ("fuzz.tempest: depth of the hole at 1 kHz, dB", std::min (low, high) - hole, 8, 40);
        u.turn ("tone", 1.0); u.fx().reset(); between ("fuzz.tempest: no hole on the other side of the switch, dB", u.gain (400.0) - u.gain (1000.0), -6, 3);
    }
    if (wanted ("fuzz.tundra")) { Unit u ("fuzz.tundra"); turn (u, { { "lows", 0.0 }, { "eq", 0.0 } }); const auto note = [&] (double hz) { return db (u.tone (hz, 0.05).h[1]); };
        // For a signal of microvolts the published input capacitor takes some lows away; a played string drives the pair until they are louder than the rest.
        between ("fuzz.tundra: what a played 41 Hz loses against 160 Hz, dB", note (160.0) - note (41.0), -12, 3); between ("  and a signal of microvolts, dB", u.gain (160.0) - u.gain (41.0), 0, 8); }
    if (wanted ("fuzz.tether"))
    {
        title ("fuzz.tether: the loop");
        const auto pitch = [] (double times, double over, double hz, bool lower)
        {
            Unit u ("fuzz.tether"); u.defaults(); u.turn ("square", 0.0); u.turn (lower ? "multiplier" : "divider", 0.0); u.turn ("times", times - 1.0); u.turn ("over", over - 1.0); u.fx().reset();
            std::vector<float> in (96000); for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (0.1 * std::sin (2.0 * kPi * hz * (double) i / 48000.0)); const auto y = u.play (in);
            // Rising edges of the last second.
            double first = -1.0, last = 0.0; int n = 0; for (size_t i = 48001; i < y.size(); ++i) if (y[i - 1] < 0.0f && y[i] >= 0.0f) { last = (double) i - y[i] / (y[i] - y[i - 1]); if (first < 0.0) first = last; else ++n; } return n > 0 ? 48000.0 * n / (last - first) : 0.0;
        };
        for (double hz : { 82.4, 220.0, 659.0 }) { near ("three times " + std::to_string ((int) hz) + " Hz, cents off", 1200.0 * std::log2 (pitch (3, 2, hz, false) / (3.0 * hz)), 0.0, 1.0); near ("  and half of it", 1200.0 * std::log2 (pitch (3, 2, hz, true) / (0.5 * hz)), 0.0, 1.0); }
        near ("five times, over three, cents off", 1200.0 * std::log2 (pitch (5, 3, 196.0, true) / (196.0 / 3.0)), 0.0, 1.0);
        Unit u ("fuzz.tether"); u.defaults(); between ("silence stays silent, peak", peak (u.play (std::vector<float> (48000, 0.0f))), 0, 1.0e-6);
    }
    if (wanted ("fuzz.ebb"))
    {
        title ("fuzz.ebb: the swell");
        Unit u ("fuzz.ebb"); turn (u, { { "swell", 5.0 } }); std::vector<float> in (96000, 0.0f); for (int note = 0; note < 2; ++note) for (size_t i = 0; i < 45000; ++i) in[(size_t) note * 48000 + 1000 + i] = (float) (0.1 * std::sin (2.0 * kPi * 220.0 * (double) i / 48000.0) * std::exp (-(double) i / 60000.0));
        const auto y = u.play (in); const auto loud = [&] (double from) { double s = 0; const auto a = (size_t) ((1000.0 / 48000.0 + from) * 48000.0); for (size_t i = a; i < a + 960; ++i) s += (double) y[i] * y[i]; return 10.0 * std::log10 (s / 960 + 1e-12); };
        const double full = loud (0.6); between ("40 ms into a note, dB under its top", loud (0.04) - full, -80, -15); between ("half-way through the rise, dB", loud (0.22) - full, -20, -4); between ("the next note starts from nothing as well, dB", loud (1.04) - full, -80, -15); between ("and rises as far, dB", loud (1.6) - full, -1.5, 1.5);
    }
    if (wanted ("fuzz.triptych"))
    {
        title ("fuzz.triptych: what the manual says");
        Unit u ("fuzz.triptych"); u.defaults(); u.turn ("mode", 2.0); u.turn ("fuzz", 3.0); u.fx().reset(); const double loud = share (u.tone (880.0, 0.5), 2, 1); u.fx().reset(); const double soft = share (u.tone (880.0, 0.01), 2, 1); between ("Octave: more of it as the note dies away, dB", soft - loud, 3, 60);
        const auto bright = [&] (double mode) { u.defaults(); u.turn ("mode", mode); u.fx().reset(); const auto t = u.tone (220.0, 0.1); double top = 0, all = 0; for (size_t k = 1; k < 10; ++k) { all += t.h[k] * t.h[k]; if (k > 4) top += t.h[k] * t.h[k]; } return 10.0 * std::log10 (top / all); };
        between ("MST: more treble than Face, dB", bright (1.0) - bright (0.0), 3, 30);
        u.defaults(); u.turn ("fuzz", 5.0); u.fx().reset(); const double most = u.gain (400.0, 1.0e-4); u.turn ("fuzz", 10.0); u.fx().reset(); between ("the boost beyond the middle, dB", u.gain (400.0, 1.0e-4) - most, 8, 20);
    }
}

// A knob that is turned while a note sounds must not be louder than the note at either end.
void clicks (const std::string& id)
{
    Unit u (id); double most = 0.0; std::string worst; std::vector<float> note (24000); for (size_t i = 0; i < note.size(); ++i) note[i] = (float) (0.05 * std::sin (2.0 * kPi * 220.0 * (double) i / 48000.0));
    for (const auto& p : u.info().params)
    {
        if (p.id == "trim" || p.id == "swellOn") continue;
        const bool steps = p.unit == mr::Unit::choice || p.unit == mr::Unit::onOff; const double a = steps ? p.min : p.min + 0.3 * (p.max - p.min), b = steps ? p.max : p.min + 0.7 * (p.max - p.min);
        u.defaults(); if (u.has ("swellOn")) u.turn ("swellOn", 0.0); u.turn (p.id.c_str(), a); u.fx().reset(); u.play (note); const double before = peak (u.play (note)); u.turn (p.id.c_str(), b); const double moving = peak (u.play (note)); u.play (note); const double after = peak (u.play (note));
        const double r = db (moving / std::max (before, after)); if (r > most) { most = r; worst = p.id; }
    }
    between (id + ": loudest moment while a knob moves, dB over the note (" + worst + ")", most, 0, 4.5);
}
} // namespace

int main (int argc, char** argv)
{
    only = argc > 1 ? argv[1] : "";
    circuits(); voltages(); habits();
    for (const char* id : { "fuzz.tempest", "fuzz.hornet", "fuzz.rasp", "fuzz.flock", "fuzz.simmer", "fuzz.tundra", "fuzz.thresher", "fuzz.bramble", "fuzz.moor", "fuzz.brine", "fuzz.rind", "fuzz.rocker", "fuzz.merlin", "fuzz.ochre", "fuzz.forge", "fuzz.bellows", "fuzz.tongs", "fuzz.tether", "fuzz.ebb", "fuzz.triptych" })
        if (wanted (id)) { contract (id, std::string (id) == "fuzz.tundra" ? -58.0 : -60.0); clicks (id); }
    return finish();
}
