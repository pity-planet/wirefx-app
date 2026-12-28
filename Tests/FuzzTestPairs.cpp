// The two-transistor feedback fuzzes and the plug-in fuzz with the collapsing rail.
#include "FuzzTestTools.h"

using namespace fuzztest;

namespace
{
struct Values { Transistor q1, q2; double cIn, load1, top, load2, feedback, tail, bypass, cOut, level; };
const Transistor kGe75 { 1.0e-6, 75.0, 1.2 }, kGe125 { 1.0e-6, 125.0, 1.2 }, kBc108 { 2.0e-14, 350.0, 4.0 };
const Values kClay  { kGe75, kGe125, 2.2e-6, 33.0e3, 470.0, 8200.0, 100.0e3, 0.0, 20.0e-6, 1.0e-8, 500.0e3 };
const Values kShale { kBc108, kBc108, 2.2e-6, 33.0e3, 330.0, 8200.0, 100.0e3, 0.0, 20.0e-6, 1.0e-8, 500.0e3 };
const Values kAnvil { kGe75, kGe125, 1.5e-7, 10.0e3, 1000.0, 8200.0, 47.0e3, 820.0, 15.0e-6, 4.7e-9, 50.0e3 };

struct Dial { double fuzz = 1.0, level = 1.0, share = 1.0; int kind = 2; };

double wire (Reference& r, const Values& v, const Dial& d)
{
    const double factor = addGuitar (r, d.kind, d.share);
    r.supply ("9", 9.0);
    r.C ("jack", "b1", v.cIn); r.Q ("c1", "b1", "0", v.q1); r.R ("9", "c1", v.load1);
    r.Q ("c2", "c1", "e2", v.q2); r.R ("9", "t", v.top); r.R ("t", "c2", v.load2); r.R ("b1", "e2", v.feedback);
    if (v.tail > 0.0) r.R ("tail", "0", v.tail);
    r.pot (v.tail > 0.0 ? "tail" : "0", "w", "e2", 1000.0, d.fuzz);
    r.C ("w", "0", v.bypass); r.C ("t", "o", v.cOut); r.pot ("0", "out", "o", v.level, d.level);
    if (! r.solve()) std::printf ("      the reference found no operating point\n");
    return factor;
}

// Bias, small-signal response and extremes of the controls against the reference solver.
void againstReference (Unit& u, const char* fuzz, const Values& v)
{
    title (u.info().id + ": reference solver");
    u.defaults();
    Reference still; wire (still, v, {});
    auto& net = u.inside().net (0);
    for (const char* n : { "b1", "c1", "c2", "e2", "t" }) near (std::string ("operating point of ") + n + ", V", net.voltage (n), still.dc (n), 0.002);

    const std::initializer_list<double> hz { 50.0, 220.0, 1000.0, 3500.0, 9000.0 };
    u.set ({ { "trim", 0.0 } });
    double most = 0.0;
    for (int kind : { 0, 1, 2 }) for (double f : { 0.0, 5.0, 10.0 }) for (double volume : { 10.0, 6.0 })
    {
        const Dial d { f / 10.0, 1.0, audio (volume / 10.0), kind };
        Reference r; const double factor = wire (r, v, d);
        u.set ({ { fuzz, f }, { "level", 10.0 }, { "guitar", volume }, { "pickup", (double) kind } });
        most = std::max (most, worst (u, r, factor, "out", hz));
    }
    between ("response, 3 sources x 3 fuzz x 2 guitar volumes x 5 frequencies, dB", most, 0, 0.25);
    most = 0.0;
    for (double level : { 2.0, 5.0, 8.0 })
    {
        Reference r; const double factor = wire (r, v, { 0.7, audio (level / 10.0), 1.0, 0 });
        u.set ({ { fuzz, 7.0 }, { "level", level }, { "guitar", 10.0 }, { "pickup", 0.0 } });
        most = std::max (most, worst (u, r, factor, "out", hz));
    }
    between ("response at three positions of the level control, dB", most, 0, 0.25);
    // The bias trimmer moves the second collector to where the resistor puts it.
    for (auto [knob, ohms] : { std::pair { 0.0, 3300.0 }, { 10.0, 16000.0 } })
    {
        Values w = v; w.load2 = ohms;
        Reference r; wire (r, w, {});
        u.set ({ { "bias", knob } });
        near ("bias " + std::to_string ((int) knob) + ": second collector, V", net.voltage ("c2"), r.dc ("c2"), 0.005);
    }
}

double dc (Unit& u, const char* node) { return u.inside().net (0).voltage (node); }
double peakToPeak (const Tone& t) { return t.high - t.low; }

// -3 dB point below 1 kHz.
double lowCorner (Unit& u)
{
    const double top = u.gain (1000.0);
    double lo = 10.0, hi = 1000.0;
    for (int i = 0; i < 14; ++i) { const double mid = std::sqrt (lo * hi); (u.gain (mid) < top - 3.0103 ? lo : hi) = mid; }
    return std::sqrt (lo * hi);
}

void clay()
{
    title ("fuzz.clay: specification");
    Unit u ("fuzz.clay");
    between ("dc-c1, V", dc (u, "c1"), 0.506, 0.594);
    between ("dc-c2, V", dc (u, "c2"), 5.134, 6.026);
    between ("dc-c1-published, V", dc (u, "c1"), 0.4, 0.7);
    between ("dc-c2-published, V", dc (u, "c2"), 4.2, 6.0);
    arrange (u, { { "fuzz", 10.0 } });
    const double full = u.gain (1000.0);
    between ("gain-full, dB", full, 51.5, 52.5);
    between ("low-corner, Hz", lowCorner (u), 75.6, 92.4);
    between ("clip, V", peakToPeak (watch (u.inside().net (0), "c2", 220.0, 1.0)), 7.552, 8.516);
    arrange (u, { { "fuzz", 0.0 } });
    between ("gain-min, dB", u.gain (1000.0), 29.57, 30.57);
    arrange (u, { { "fuzz", 10.0 }, { "guitar", 10.0 }, { "pickup", 0.0 } });
    const double single = u.gain (1000.0);
    between ("source-loss, dB", full - single, 8.8, 10.8);
    arrange (u, { { "fuzz", 10.0 }, { "guitar", 5.0 }, { "pickup", 0.0 } });
    between ("cleanup, dB", single - u.gain (1000.0), 20.5, 22.5);
    checkGains (u);
    checkWaves (u, 0);
    againstReference (u, "fuzz", kClay);

    title ("fuzz.clay: germanium leakage");
    // The reverse current of the first transistor scales with the factor below; in the
    // reference that is a smaller reverse gain of the same device.
    const auto& net = u.inside().net (0);
    double last = 0.0;
    for (auto [knob, factor] : { std::pair { 0.0, 1.0e-6 }, { 2.0, 1.0 }, { 5.0, 8.0 }, { 7.0, 32.0 } })
    {
        // Lower br also scales the collector side, which the block leaves alone: the
        // extra current appears between collector and base only.
        Reference r;
        r.input ("in"); r.R ("in", "jack", 1000.0); r.supply ("9", 9.0); r.C ("jack", "b1", 2.2e-6);
        r.Q ("c1", "b1", "0", { 1.0e-6, 75.0, 1.2 / factor });
        r.R ("9", "c1", 33.0e3); r.Q ("c2", "c1", "e2", kGe125); r.R ("9", "t", 470.0); r.R ("t", "c2", 8200.0); r.R ("b1", "e2", 100.0e3); r.R ("e2", "0", 1002.0);
        r.solve();
        u.defaults(); u.set ({ { "leak", knob } });
        near ("leakage " + std::to_string ((int) knob) + ": second collector, V", net.voltage ("c2"), r.dc ("c2"), 0.005);
        between ("  and it rises with leakage, V", net.voltage ("c2") - last, 0.0, 9.0);
        last = net.voltage ("c2");
    }
}

void shale()
{
    title ("fuzz.shale: specification");
    Unit u ("fuzz.shale");
    between ("dc-c1, V", dc (u, "c1"), 1.187, 1.393);
    between ("dc-c2, V", dc (u, "c2"), 3.082, 3.618);
    between ("dc-c1-published, V", dc (u, "c1"), 1.1, 1.5);
    between ("dc-e2-published, V", dc (u, "e2"), 0.6, 0.85);
    arrange (u, { { "fuzz", 10.0 } });
    const double full = u.gain (1000.0);
    between ("gain-full, dB", full, 56.1, 57.1);
    between ("low-corner, Hz", lowCorner (u), 169.2, 206.8);
    between ("clip, V", peakToPeak (watch (u.inside().net (0), "c2", 220.0, 1.0)), 7.561, 8.527);
    arrange (u, { { "fuzz", 0.0 } });
    between ("gain-min, dB", u.gain (1000.0), 26.99, 27.99);
    arrange (u, { { "fuzz", 10.0 }, { "guitar", 10.0 }, { "pickup", 0.0 } });
    const double single = u.gain (1000.0);
    between ("source-loss, dB", full - single, 10.24, 12.24);
    arrange (u, { { "fuzz", 10.0 }, { "guitar", 5.0 }, { "pickup", 0.0 } });
    between ("cleanup, dB", single - u.gain (1000.0), 19.66, 21.66);
    checkGains (u);
    checkWaves (u, 0);
    againstReference (u, "fuzz", kShale);
}

void anvil()
{
    title ("fuzz.anvil: specification");
    Unit u ("fuzz.anvil");
    between ("dc-c1, V", dc (u, "c1"), 0.7342, 0.8618);
    between ("dc-c2, V", dc (u, "c2"), 5.216, 6.124);
    arrange (u, { { "attack", 10.0 } });
    const double full = u.gain (1000.0);
    between ("gain-full, dB", full, 60.83, 61.83);
    between ("low-corner, Hz", lowCorner (u), 579.6, 708.4);
    between ("clip, V", peakToPeak (watch (u.inside().net (0), "c2", 220.0, 1.0)), 6.834, 7.706);
    arrange (u, { { "attack", 0.0 } });
    between ("gain-min, dB", u.gain (1000.0), 26.73, 27.73);
    arrange (u, { { "attack", 10.0 }, { "guitar", 10.0 }, { "pickup", 0.0 } });
    const double single = u.gain (1000.0);
    between ("source-loss, dB", full - single, 16.83, 18.83);
    arrange (u, { { "attack", 10.0 }, { "guitar", 5.0 }, { "pickup", 0.0 } });
    between ("cleanup, dB", single - u.gain (1000.0), 21.7, 23.7);
    checkGains (u);
    checkWaves (u, 0);
    againstReference (u, "attack", kAnvil);
}
} // namespace

int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    if (only.empty() || only == "clay") clay();
    if (only.empty() || only == "shale") shale();
    if (only.empty() || only == "anvil") anvil();
    return finish();
}
