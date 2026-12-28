// The two octave fuzzes: transformer with two diodes, and phase splitter with two
// transistors on one load.
#include "FuzzTestTools.h"

using namespace fuzztest;

namespace
{
// --- transformer --------------------------------------------------------------------
void kestrelReference (Reference& r, double boost, int kind, double share)
{
    addGuitar (r, kind, share);
    const Transistor npn { 6.7e-15, 200.0, 0.74 };
    r.supply ("9", 9.0);
    r.C ("jack", "b1", 1.0e-7); r.C ("b1", "0", 1.5e-10); r.R ("b1", "0", 680.0e3); r.R ("b1", "bb", 820.0e3); r.R ("bb", "9", 180.0e3); r.C ("bb", "0", 33.0e-6);
    r.Q ("c1", "b1", "e1", { 6.7e-15, 300.0, 4.0, true }); r.R ("c1", "0", 220.0e3); r.R ("c1", "z", 220.0); r.C ("z", "0", 1.0e-9);
    r.R ("e1", "y", 1000.0); r.R ("y", "c3", 47.0e3); r.C ("y", "p", 1.0e-4); r.R ("p", "0", 1000.0 * (1.0 - boost) + 1.0);
    r.Q ("9", "c1", "e2", npn); r.R ("e2", "0", 22.0e3); r.Q ("c3", "e2", "e3", npn); r.R ("9", "c3", 1200.0); r.R ("e3", "0", 470.0); r.C ("e3", "0", 2.2e-4);
    r.C ("c3", "tp", 33.0e-6); r.R ("tp", "tq", 45.0); r.L ("tq", "0", 0.5);
    r.T ("tq", "s1", 0.790569); r.T ("tq", "s2", -0.790569);
    r.R ("s1", "a1", 32.5); r.R ("s2", "a2", 32.5); r.D ("a1", "d", { 2.0e-7, 1.3 }); r.D ("a2", "d", { 2.0e-7, 1.3 }); r.R ("d", "0", 500.0e3);
    if (! r.solve()) std::printf ("      the reference found no operating point\n");
}

// Small-signal gain from the plug to a node of the running circuit.
double innerGain (mr::fuzz::Net& net, const char* node, double hz, double volts = 1.0e-5)
{
    const int n = (int) std::lround (net.rate() / hz);
    return db (watch (net, node, hz, volts, (int) (0.3 * hz) + 10, std::max (2, 3000 / n)).h[1] / volts);
}

void kestrel()
{
    title ("fuzz.kestrel: specification");
    Unit u ("fuzz.kestrel");
    auto& net = u.inside().net (0);
    between ("dc-e1, V", net.voltage ("e1"), 3.9, 4.5);
    between ("dc-c1, V", net.voltage ("c1"), 2.6, 3.2);
    between ("dc-c3, V", net.voltage ("c3"), 4.4, 5.2);
    arrange (u, { { "fuzz", 0.0 } });
    between ("gain-min, dB", innerGain (net, "c3", 1000.0), 33, 33.9);
    for (const auto& row : kGains)
    {
        if (std::string (row.block) != "fuzz.kestrel") continue;
        arrange (u, row.knobs);
        double most = 0.0;
        for (size_t i = 0; i < row.hz.size(); ++i) take (most, innerGain (net, "c3", row.hz[i], 1.0e-6) - row.db[i]);
        between ("gain to the last collector at 5 frequencies," + describe (row.knobs) + ", dB", most, 0, 0.25);
    }
    const auto ratio = [] (const Tone& t) { return db (t.h[2] / t.h[1]); };
    arrange (u, { { "fuzz", 0.0 }, { "octave", 1.0 } });
    between ("octave-clean, dB", ratio (watch (net, "out", 330.0, 0.02, 80)), 30, 200);
    arrange (u, { { "fuzz", 10.0 }, { "octave", 1.0 } });
    between ("octave-driven, dB", ratio (watch (net, "out", 1000.0, 0.02, 80)), -5.14, 2.86);
    arrange (u, { { "fuzz", 5.0 }, { "octave", 0.0 } });
    between ("no-octave, dB", ratio (watch (net, "out", 330.0, 0.02, 80)), -11.12, -5.12);
    checkWaves (u, 0, 0.03, 40);

    title ("fuzz.kestrel: reference solver");
    double most = 0.0;
    for (double boost : { 0.0, 5.0, 10.0 }) for (int kind : { 0, 1, 2 }) for (double volume : { 10.0, 6.0 })
    {
        const double share = audio (volume / 10.0);
        Reference r; kestrelReference (r, boost / 10.0, kind, share);
        u.set ({ { "fuzz", boost }, { "level", 10.0 }, { "octave", 1.0 }, { "guitar", volume }, { "pickup", (double) kind } });
        for (double hz : { 60.0, 240.0, 1000.0, 3200.0, 9600.0 }) take (most, innerGain (net, "s1", hz, 1.0e-6) - r.gain (hz, "s1"));
        if (boost == 0.0 && kind == 2 && volume == 10.0) for (const char* n : { "b1", "e1", "c1", "e2", "c3", "e3" }) near (std::string ("operating point of ") + n + ", V", net.voltage (n), r.dc (n), 0.005);
    }
    between ("response up to the transformer, 3 fuzz x 3 sources x 2 volumes x 5 frequencies, dB", most, 0, 0.25);

    title ("fuzz.kestrel: block");
    // From plug to output the octave of a clean note, and no DC behind the high-pass.
    u.defaults().set ({ { "fuzz", 0.0 }, { "level", 10.0 }, { "pickup", 2.0 }, { "trim", 0.0 } });
    const Tone out = u.tone (330.0, 0.02, 2.0);
    between ("second harmonic over fundamental at the output, dB", ratio (out), 30, 200);
    near ("octave at the output against the circuit, dB", db (out.h[2] / 0.301), 0, 0.3);
    between ("DC at the output, V", std::abs (out.dc), 0, 0.003);
    between ("solver failures", (double) u.failures(), 0, 0);
}

// --- phase splitter ---------------------------------------------------------------------
const Transistor kPnp { 1.4e-15, 180.0, 4.0, true };
Transistor npn (double hfe) { return { 1.0e-14, hfe, 3.0 }; }

// Input follower and preamp as they are in the original: the follower is a real JFET
// here and an ideal one with 1/gm in the block.
void preampReference (Reference& r, double track)
{
    r.input ("in"); r.supply ("va", 8.3); r.supply ("vb", 4.15);
    r.R ("in", "n1", 10.0e3); r.C ("n1", "g1", 47.0e-9); r.R ("g1", "vb", 1.0e6); r.J ("va", "g1", "s1", 0.004, -0.55, 0.01); r.R ("s1", "0", 10.0e3);
    r.C ("s1", "g2", 1.0e-6); r.R ("g2", "vb", 22.0e3); r.J ("d2", "g2", "s", 0.004, -0.55, 0.01); r.J ("va", "g3", "s", 0.004, -0.55, 0.01);
    r.R ("va", "d2", 2200.0); r.R ("s", "0", 4700.0); r.Q ("x", "d2", "va", kPnp); r.R ("x", "0", 1000.0);
    r.R ("g3", "r7", 1500.0); r.C ("r7", "0", 2.2e-6); r.C ("g3", "x", 47.0e-12); r.R ("g3", "r8", 2200.0); r.R ("r8", "x", 50.0e3 * track + 1.0);
    if (! r.solve()) std::printf ("      the reference found no operating point\n");
}

void octaveReference (Reference& r)
{
    r.input ("x", 4.2); r.supply ("va", 8.3); r.supply ("vb", 4.15);
    r.R ("x", "n", 10.0e3); r.C ("n", "0", 33.0e-9); r.C ("n", "b5", 1.0e-6); r.R ("va", "b5", 220.0e3); r.R ("b5", "0", 100.0e3);
    r.Q ("c5", "b5", "e5", npn (260.0)); r.R ("va", "c5", 4700.0); r.R ("e5", "0", 10.0e3);
    r.R ("c5", "p1", 1000.0); r.C ("p1", "b6", 1.0e-6); r.R ("e5", "p2", 1000.0); r.C ("p2", "b7", 1.0e-6);
    for (const char* b : { "b6", "b7" }) { r.R ("va", b, 100.0e3); r.R (b, "0", 27.0e3); }
    r.Q ("cc", "b6", "ee", npn (289.0)); r.Q ("cc", "b7", "ee", npn (231.0)); r.R ("va", "cc", 10.0e3); r.R ("ee", "0", 1800.0); r.C ("ee", "0", 47.0e-6);
    r.C ("cc", "k", 1.0e-6); r.D ("k", "0"); r.D ("0", "k");
    r.C ("k", "a1", 1.0e-9); r.R ("a1", "t", 10.0e3); r.R ("k", "m", 47.0e3); r.C ("m", "0", 47.0e-9); r.R ("m", "t", 10.0e3); r.C ("t", "0", 4.7e-9);
    r.C ("t", "a2", 1.0e-6); r.R ("a2", "i2", 10.0e3); r.O ("vb", "i2", "f2", 2.0e4); r.R ("i2", "f2", 120.0e3); r.C ("i2", "f2", 47.0e-12);
    r.R ("k", "u", 10.0e3); r.C ("u", "0", 15.0e-9); r.C ("u", "u2", 1.0e-6); r.R ("u2", "i1", 10.0e3); r.O ("vb", "i1", "f1", 2.0e4); r.R ("i1", "f1", 27.0e3); r.C ("i1", "f1", 47.0e-12);
    if (! r.solve()) std::printf ("      the reference found no operating point\n");
}

// With a real emitter follower at the output.
void equaliserReference (Reference& r, double bass, double treble, double level)
{
    r.input ("in", 4.15); r.supply ("va", 8.3); r.supply ("vb", 4.15);
    r.R ("in", "a", 1000.0); r.R ("a", "vb", 100.0e3); r.R ("a", "p", 10.0e3); r.O ("p", "m", "o", 2.0e4); r.R ("m", "o", 10.0e3); r.C ("m", "o", 47.0e-12);
    r.pot ("m", "tw", "p", 50.0e3, 1.0 - treble); r.C ("tw", "r35", 15.0e-9); r.R ("r35", "0", 3300.0);
    r.pot ("m", "bw", "p", 50.0e3, 1.0 - bass); r.C ("bw", "gy", 150.0e-9); r.C ("gy", "gp", 47.0e-9); r.R ("gp", "vb", 100.0e3); r.R ("gy", "go", 3300.0); r.O ("gp", "go", "go", 2.0e4);
    r.C ("o", "l3", 1.0e-6); r.pot ("0", "lw", "l3", 50.0e3, level); r.C ("lw", "b8", 1.0e-6); r.R ("vb", "b8", 100.0e3);
    r.Q ("va", "b8", "e8", npn (260.0)); r.R ("e8", "0", 10.0e3); r.C ("e8", "e9", 1.0e-5); r.R ("e9", "0", 100.0e3); r.R ("e9", "out", 1000.0); r.R ("out", "0", 1.0e6);
    if (! r.solve()) std::printf ("      the reference found no operating point\n");
}

void quarry()
{
    title ("fuzz.quarry: specification");
    Unit u ("fuzz.quarry");
    auto& in = u.inside();
    auto &front = in.net (0), &preamp = in.net (1), &octave = in.net (2), &equaliser = in.net (3);
    const auto preampGain = [&] (double hz)
    {
        const int n = (int) std::lround (preamp.rate() / hz), settle = (int) (0.5 * hz) + 10, periods = 4;
        front.reset(); preamp.reset();
        std::vector<double> y;
        for (int i = 0; i < n * (settle + periods); ++i) { preamp.process (front.process (1.0e-4 * std::sin (2.0 * kPi * i / n))); if (i >= n * settle) y.push_back (preamp.voltage ("x")); }
        return db (Unit::analyse (y, 1.0 / n).h[1] / 1.0e-4);
    };
    arrange (u, { { "gain", 0.0 } });
    between ("gain-min, dB", preampGain (1000.0), 7.308, 8.108);
    arrange (u, { { "gain", 10.0 } });
    between ("gain-max, dB", preampGain (1000.0), 29.41, 30.61);
    for (const auto& row : kGains)
    {
        if (std::string (row.block) != "fuzz.quarry") continue;
        arrange (u, row.knobs);
        double most = 0.0;
        for (size_t i = 0; i < row.hz.size(); ++i) take (most, preampGain (row.hz[i]) - row.db[i]);
        between ("preamp gain at 5 frequencies," + describe (row.knobs) + ", dB", most, 0, 0.25);
    }
    const auto toneGain = [&] (double hz) { return innerGain (equaliser, "out", hz, 1.0e-3); };
    arrange (u, { { "bass", 10.0 } });
    double centre = 0.0, top = -1.0e9;
    for (double f = 60.0; f < 180.0; f *= 1.01) if (const double g = toneGain (f); g > top) { top = g; centre = f; }
    between ("bass-centre, Hz", centre, 95, 112);
    between ("bass-boost, dB", top, 9.471, 10.87);
    arrange (u, { { "treble", 10.0 } });
    between ("treble-boost, dB", toneGain (10000.0), 10.53, 11.93);
    const auto network = [&] (const char* node, double hz)
    {
        const int n = (int) std::lround (octave.rate() / hz), settle = (int) (0.4 * hz) + 10, periods = 4;
        octave.reset();
        Complex a, b;
        for (int i = 0; i < n * (settle + periods); ++i)
        {
            const double phase = 2.0 * kPi * i / n;
            octave.process (1.0e-3 * std::sin (phase));
            if (i >= n * settle) { a += octave.voltage ("k") * std::polar (1.0, -phase); b += octave.voltage (node) * std::polar (1.0, -phase); }
        }
        return db (std::abs (b / a));
    };
    double notch = 0.0, least = 1.0e9;
    for (double f = 850.0; f < 1350.0; f *= 1.015) if (const double g = network ("f2", f); g < least) { least = g; notch = f; }
    between ("notch-hz, Hz", notch, 1006, 1134);
    between ("notch-depth, dB", least - network ("f2", 100.0), -21.55, -17.55);
    for (auto [node, hz, want] : { std::tuple { "f1", 100.0, 2.54 }, { "f1", 1000.0, 1.71 }, { "f1", 5000.0, -5.57 }, { "f2", 100.0, 4.06 }, { "f2", 400.0, -2.12 }, { "f2", 5000.0, 1.72 } })
        near (std::string (node == std::string ("f1") ? "Fuzz I" : "Fuzz II") + " network at " + std::to_string ((int) hz) + " Hz, dB", network (node, hz), want, 0.25);
    const Tone half = watch (octave, "k", 330.0, 0.5, 80), full = watch (octave, "k", 330.0, 2.0, 80);
    between ("octave, dB", db (half.h[2] / half.h[1]), 12.4, 18.4);
    between ("clamp, V", std::max (-full.low, full.high), 0.5, 0.68);
    checkWaves (u, 2, 0.03, 40);

    title ("fuzz.quarry: reference solver");
    double most = 0.0;
    for (double gain : { 0.0, 5.0, 10.0 })
    {
        Reference r; preampReference (r, audio (gain / 10.0));
        arrange (u, { { "gain", gain } });
        for (double hz : { 60.0, 240.0, 1000.0, 3200.0, 9600.0 }) take (most, preampGain (hz) - r.gain (hz, "x"));
        if (gain == 5.0) { near ("operating point of the preamp output, V", preamp.voltage ("x"), r.dc ("x"), 0.01); near ("operating point of the pair, V", preamp.voltage ("s"), r.dc ("s"), 0.01); }
    }
    between ("preamp response at three gains and 5 frequencies, dB", most, 0, 0.25);
    Reference o; octaveReference (o);
    arrange (u, {});
    for (const char* n : { "b5", "c5", "e5", "b6", "ee", "cc" }) near (std::string ("operating point of ") + n + ", V", octave.voltage (n), o.dc (n), 0.005);
    most = 0.0;
    for (double hz : { 60.0, 240.0, 1000.0, 3200.0, 9600.0 }) for (const char* n : { "c5", "e5", "f1", "f2" }) take (most, innerGain (octave, n, hz, 1.0e-4) - o.gain (hz, n));
    between ("splitter, pair and both networks at 5 frequencies, dB", most, 0, 0.25);
    most = 0.0;
    for (double bass : { 0.0, 5.0, 10.0 }) for (double treble : { 0.0, 5.0, 10.0 })
    {
        const double level = bass == 5.0 ? 10.0 : 6.0;
        Reference r; equaliserReference (r, bass / 10.0, treble / 10.0, audio (level / 10.0));
        arrange (u, { { "bass", bass }, { "treble", treble }, { "level", level } });
        for (double hz : { 60.0, 100.0, 400.0, 1000.0, 3200.0, 9600.0 }) take (most, toneGain (hz) - r.gain (hz, "out"));
    }
    between ("equaliser at 9 settings and 6 frequencies, dB", most, 0, 0.25);

    title ("fuzz.quarry: block");
    // Gain Boost is preamp and equaliser alone, so the whole block has a known response.
    Reference p, e; preampReference (p, audio (0.5)); equaliserReference (e, 0.5, 0.5, 1.0);
    arrange (u, { { "gain", 5.0 }, { "mode", 2.0 } });
    most = 0.0;
    for (double hz : { 60.0, 240.0, 1000.0, 3200.0, 9600.0 }) take (most, u.gain (hz, 1.0e-4) - p.gain (hz, "x") - e.gain (hz, "out"));
    between ("Gain Boost from plug to output at 5 frequencies, dB", most, 0, 0.25);
    arrange (u, { { "gain", 5.0 }, { "mode", 0.0 } });
    const Tone out = u.tone (330.0, 0.2, 1.0);
    between ("Fuzz I at the output: second harmonic over fundamental, dB", db (out.h[2] / out.h[1]), 6, 30);
    between ("DC at the output, V", std::abs (out.dc), 0, 0.003);
    between ("solver failures", (double) u.failures(), 0, 0);
}
} // namespace

int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    if (only.empty() || only == "kestrel") kestrel();
    if (only.empty() || only == "quarry") quarry();
    return finish();
}
