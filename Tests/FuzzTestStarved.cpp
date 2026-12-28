// Two circuits that live from their supply: the rail that collapses, and the five
// controls that starve a germanium pair until it gates or howls.
#include "FuzzTestTools.h"

using namespace fuzztest;

namespace
{
void reedReference (Reference& r, double attack, double volts, int kind, double share)
{
    addGuitar (r, kind, share);
    r.supply ("9", volts);
    r.pot ("0", "w", "jack", 100.0e3, attack); r.C ("w", "b1", 22.0e-9);
    r.R ("9", "rail", 18.0e3);
    r.R ("rail", "m", 560.0e3); r.C ("m", "0", 22.0e-9); r.R ("m", "b1", 560.0e3); r.R ("b1", "0", 150.0e3);
    r.Q ("c1", "b1", "0", { 3.0e-15, 60.0, 4.0 }); r.R ("rail", "c1", 18.0e3); r.C ("rail", "c1", 50.0e-12);
    r.Q ("0", "c1", "rail", { 1.4e-15, 180.0, 4.0, true });
    r.C ("rail", "d", 22.0e-9); r.D ("d", "0"); r.D ("0", "d");
    r.pot ("0", "out", "d", 100.0e3, 1.0);
    // The 10 Hz high-pass of the block, behind an ideal buffer.
    r.O ("out", "f", "f", 1.0e9); r.C ("f", "next", 1.0e-6); r.R ("next", "0", 1.0 / (2.0 * kPi * 10.0 * 1.0e-6));
    if (! r.solve()) std::printf ("      the reference found no operating point\n");
}

void reed()
{
    title ("fuzz.reed: specification");
    Unit u ("fuzz.reed");
    auto& net = u.inside().net (0);
    between ("dc-c1, V", net.voltage ("c1"), 4.8, 5.6);
    between ("dc-rail, V", net.voltage ("rail"), 5.5, 6.2);
    between ("dc-b1, V", net.voltage ("b1"), 0.56, 0.64);
    arrange (u, { { "attack", 10.0 } });
    const double full = u.gain (1000.0);
    between ("gain-full, dB", full, 63.41, 64.41);
    arrange (u, { { "attack", 10.0 }, { "pickup", 0.0 } });
    const Tone t = watch (net, "out", 220.0, 0.05, 80);
    between ("clamp, V", std::max (-t.low, t.high), 0.48, 0.68);
    arrange (u, { { "attack", 5.0 } });
    between ("gain-half, dB", u.gain (1000.0), 50.41, 51.41);
    for (auto [volts, rail, gain] : { std::tuple { 7.5, 5.74, 57.13 }, { 6.0, 5.47, 23.06 } })
    {
        arrange (u, { { "attack", 10.0 }, { "starve", volts } });
        char name[80];
        std::snprintf (name, sizeof name, "battery %.1f V: rail, V", volts);         near (name, net.voltage ("rail"), rail, 0.01);
        std::snprintf (name, sizeof name, "battery %.1f V: gain at 1 kHz, dB", volts); near (name, u.gain (1000.0), gain, 0.3);
        if (volts == 6.0) between ("starve, dB", full - u.gain (1000.0), 36.85, 44.85);
    }
    checkGains (u, 0.3); // the block's 10 Hz high-pass takes 0.06 dB at 82 Hz
    checkWaves (u, 0, 0.02, 80);

    title ("fuzz.reed: reference solver");
    double most = 0.0;
    for (double attack : { 2.0, 6.0, 10.0 }) for (int kind : { 0, 1, 2 }) for (double volts : { 9.0, 7.0 })
    {
        const double volume = volts == 9.0 ? 10.0 : 7.0;
        Reference r; reedReference (r, audio (attack / 10.0), volts, kind, audio (volume / 10.0));
        u.set ({ { "attack", attack }, { "level", 10.0 }, { "guitar", volume }, { "pickup", (double) kind }, { "starve", volts }, { "trim", 0.0 } });
        most = std::max (most, worst (u, r, audio (volume / 10.0), "next", { 60.0, 220.0, 1000.0, 3500.0, 9000.0 }));
    }
    between ("response, 3 attack x 3 sources x 2 battery voltages x 5 frequencies, dB", most, 0, 0.25);
    // The collapsing rail: a loud note pulls the only supply below a volt.
    arrange (u, { { "attack", 10.0 } });
    const Tone rail = watch (net, "rail", 220.0, 0.3, 80);
    between ("a loud note pulls the rail down to, V", rail.low, 0.4, 1.2);
}

// Pitch of the output without a signal, after a short click has set it off.
struct Howl { double hz, volts; };
Howl howl (Unit& u, double seconds = 0.35)
{
    std::vector<float> in ((size_t) (seconds * u.fs()), 0.0f);
    for (size_t i = 0; i < 8; ++i) in[i] = 0.01f;
    const auto y = u.play (in);
    const size_t from = y.size() / 2;
    float lo = 1.0e9f, hi = -1.0e9f;
    for (size_t i = from; i < y.size(); ++i) { lo = std::min (lo, y[i]); hi = std::max (hi, y[i]); }
    const double middle = 0.5 * (lo + hi);
    std::vector<double> up;
    for (size_t i = from + 1; i < y.size(); ++i)
        if (y[i - 1] < middle && y[i] >= middle) up.push_back ((double) i - (y[i] - middle) / (y[i] - y[i - 1]));
    const double pp = (hi - lo) * mr::kFullScaleVolts;
    return { up.size() > 2 && pp > 0.02 ? (double) (up.size() - 1) / (up.back() - up.front()) * u.fs() : 0.0, pp };
}

void geyserReference (Reference& r, double drive, double gate, double comp, double stab, int kind)
{
    addGuitar (r, kind, 1.0);
    const Transistor a { 1.0e-6, 75.0, 1.2, true }, b { 1.0e-6, 125.0, 1.2, true };
    r.supply ("9", 9.0); r.R ("9", "va", 5.0e3 * (1.0 - stab) + 1.0);
    r.C ("jack", "b1", 10.0e-6); r.R ("b1", "c1", 220.0e3); r.R ("va", "c1", 10.0e3); r.Q ("c1", "b1", "0", { 6.7e-15, 200.0, 0.74 });
    r.C ("c1", "b2", 1.0e-7); r.R ("b2", "e3", 47.0e3); r.Q ("c2", "b2", "va", a); r.R ("c2", "g", 470.0); r.R ("g", "0", 10.0e3 * (1.0 - gate) + 1.0);
    r.Q ("c3", "c2", "e3", b); r.R ("e3", "va", 10.0e3 * (1.0 - comp) + 1.0); r.pot ("va", "w", "e3", 10.0e3, drive); r.C ("w", "va", 10.0e-6);
    r.R ("c3", "v3", 5.1e3); r.pot ("0", "vw", "v3", 5.0e3, 1.0); r.C ("vw", "out", 10.0e-6); r.R ("out", "0", 220.0e3);
    r.C ("c2", "b2", 100.0e-12); r.C ("b2", "va", 410.0e-12); r.C ("c3", "c2", 100.0e-12); r.C ("c2", "e3", 410.0e-12); r.C ("c1", "b1", 4.0e-12); r.C ("b1", "0", 18.0e-12);
    r.O ("out", "f", "f", 1.0e9); r.C ("f", "next", 1.0e-6); r.R ("next", "0", 1.0 / (2.0 * kPi * 10.0 * 1.0e-6));
    if (! r.solve()) std::printf ("      the reference found no operating point\n");
}

void geyser()
{
    title ("fuzz.geyser: specification");
    Unit u ("fuzz.geyser");
    auto& net = u.inside().net (0);
    arrange (u, { { "gate", 0.0 }, { "comp", 1.0 }, { "drive", 5.0 }, { "stab", 10.0 } });
    between ("dc-c1, V", net.voltage ("c1"), 1.362, 1.598);
    between ("dc-c3, V", net.voltage ("c3"), 1.258, 1.602);
    between ("gain, dB", u.gain (1000.0), 63.3, 65.3);
    // Gains near 108 dB want a very small signal.
    arrange (u, { { "drive", 10.0 }, { "gate", 0.0 }, { "comp", 1.0 }, { "stab", 10.0 } });
    const double high = u.gain (1000.0, 1.0e-7);
    arrange (u, { { "drive", 0.0 }, { "gate", 0.0 }, { "comp", 1.0 }, { "stab", 10.0 } });
    between ("drive-range, dB", high - u.gain (1000.0), 45.49, 48.49);
    double open = 0.0;
    for (double gate : { 0.0, 10.0 })
    {
        arrange (u, { { "comp", 6.0 }, { "drive", 5.0 }, { "gate", gate }, { "stab", 10.0 } });
        const Tone t = watch (net, "out", 220.0, 1.0e-3, 80);
        if (gate == 0.0) open = t.high - t.low; else between ("gate, dB", db ((t.high - t.low) / open), -23.62, -17.62);
    }
    for (auto [gate, out] : { std::pair { 0.0, std::array { 0.271, 2.45, 3.42, 3.49 } }, { 8.0, std::array { 0.0591, 1.08, 3.34, 3.34 } }, { 10.0, std::array { 0.0228, 0.228, 2.17, 3.21 } } })
    {
        arrange (u, { { "comp", 6.0 }, { "drive", 5.0 }, { "gate", gate }, { "stab", 10.0 } });
        double most = 0.0, volts = 1.0e-4;
        for (double want : out) { const Tone t = watch (net, "out", 220.0, volts, 25, 2); take (most, db ((t.high - t.low) / want)); volts *= 10.0; }
        between ("gate " + std::to_string ((int) gate) + ": output for 0.1, 1, 10 and 100 mV, dB", most, 0, 0.3);
    }
    for (const auto& row : kGains)
    {
        if (std::string (row.block) != "fuzz.geyser") continue;
        arrange (u, row.knobs);
        // At full Drive the gain is above 90 dB and the test signal has to be tiny.
        // Stability 5 howls: its row is a calculation around an operating point that no
        // running circuit stays at, so there the two solvers are compared instead.
        if (row.knobs[3].value == 5.0)
        {
            Reference r; geyserReference (r, 0.5, 0.0, 0.1, 0.5, 2);
            double most = 0.0;
            for (size_t i = 0; i < row.hz.size(); ++i) take (most, r.gain (row.hz[i], "out") - row.db[i]);
            between ("gain around the unstable point, reference against the specification, dB", most, 0, 0.1);
            near ("supply voltage there, V", net.voltage ("va"), r.dc ("va"), 0.002);
            continue;
        }
        double most = 0.0;
        for (size_t i = 0; i < row.hz.size(); ++i) take (most, u.gain (row.hz[i], row.db[2] > 90.0 ? 1.0e-7 : 1.0e-5, 0.6) - row.db[i]);
        between ("gain at 5 frequencies against the specification," + describe (row.knobs) + ", dB", most, 0, 0.3);
    }
    checkWaves (u, 0, 0.02, 40);

    title ("fuzz.geyser: reference solver");
    double most = 0.0;
    for (double drive : { 0.0, 6.0 }) for (double gate : { 0.0, 7.0 }) for (double comp : { 1.0, 6.0 }) for (int kind : { 0, 2 })
    {
        Reference r; geyserReference (r, drive / 10.0, gate / 10.0, comp / 10.0, 1.0, kind);
        u.set ({ { "drive", drive }, { "gate", gate }, { "comp", comp }, { "stab", 10.0 }, { "level", 10.0 }, { "guitar", 10.0 }, { "pickup", (double) kind }, { "trim", 0.0 } });
        most = std::max (most, worst (u, r, 1.0, "next", { 60.0, 220.0, 1000.0, 3500.0, 9000.0 }));
    }
    between ("response, 2 drive x 2 gate x 2 comp x 2 sources x 5 frequencies, dB", most, 0, 0.25);

    title ("fuzz.geyser: self-oscillation, single coil");
    const auto at = [&u] (double stab, double drive, double gate, double guitar) { u.set ({ { "stab", stab }, { "drive", drive }, { "gate", gate }, { "comp", 1.0 }, { "level", 10.0 }, { "guitar", guitar }, { "pickup", 0.0 }, { "trim", 0.0 } }); return howl (u); };
    between ("quiet-stable, V peak to peak", at (10.0, 5.0, 0.0, 10.0).volts, 0, 0.005);
    const double middle = at (6.0, 5.0, 0.0, 10.0).hz;
    between ("howl, Hz", middle, 400, 750);
    const double d3 = at (6.0, 3.0, 0.0, 10.0).hz, d7 = at (6.0, 7.0, 0.0, 10.0).hz;
    between ("howl-drive", d7 / d3, 0.25, 0.5);
    const double s8 = at (8.0, 5.0, 0.0, 10.0).hz, s4 = at (4.0, 5.0, 0.0, 10.0).hz;
    between ("howl-stab", s4 / s8, 0.35, 0.65);
    // The specification ran at half the internal rate; pitches of such a loop move a little.
    near ("pitch at Stability 8, against 898 Hz, ratio", s8 / 898.0, 1, 0.12);
    near ("pitch at Stability 6, against 542 Hz, ratio", middle / 542.0, 1, 0.12);
    near ("pitch at Stability 4, against 430 Hz, ratio", s4 / 430.0, 1, 0.12);
    near ("pitch at Drive 3, against 821 Hz, ratio", d3 / 821.0, 1, 0.12);
    near ("pitch at Drive 7, against 293 Hz, ratio", d7 / 293.0, 1, 0.12);
    near ("pitch at Gate 5, against 1060 Hz, ratio", at (6.0, 5.0, 5.0, 10.0).hz / 1060.0, 1, 0.12);
    between ("turning the guitar down lowers the pitch, ratio", at (6.0, 5.0, 0.0, 5.0 + (0.3 - 0.15) / 1.7 * 10.0).hz / middle, 0.75, 0.97);
    u.turn ("pickup", 2.0).turn ("guitar", 10.0).turn ("gate", 0.0);
    for (auto [stab, hz] : { std::pair { 6.0, 1220.0 }, { 4.0, 825.0 } })
    {
        u.turn ("stab", stab).fx().reset();
        near ("from a buffer, Stability " + std::to_string ((int) stab) + ": pitch against the specification, ratio", howl (u).hz / hz, 1, 0.12);
    }
    u.turn ("stab", 8.0).fx().reset();
    between ("from a buffer it is still quiet at Stability 8, V peak to peak", howl (u).volts, 0, 0.02);
    between ("solver failures", (double) u.failures(), 0, 0);
}
} // namespace

int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    if (only.empty() || only == "reed") reed();
    if (only.empty() || only == "geyser") geyser();
    return finish();
}
