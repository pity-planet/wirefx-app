// The four transistor versions of the sustain fuzz: each against its own numbers and
// against each other.
#include "FuzzTestTools.h"

using namespace fuzztest;

namespace
{
struct Dial { double sustain = 1.0, tone = 0.5, level = 1.0, share = 1.0; int kind = 2; bool toneOn = true; };

// Typed after the designators of the published comparison table.
double wire (Reference& r, const std::string& block, const Dial& d)
{
    const auto& all = kParts.at (block);
    const auto v = [&all] (const char* name) { return all.at (name); };
    const bool strong = block == "fuzz.marl" || block == "fuzz.peat";
    const Transistor q { 1.0e-14, strong ? 400.0 : 220.0, 3.0 };
    const double factor = addGuitar (r, d.kind, d.share, block != "fuzz.heather");
    r.supply ("9", 9.0);

    r.R ("jack", "x1", v ("R1")); r.C ("x1", "b1", v ("C1"));
    r.R ("b1", "0", v ("R2")); r.R ("b1", "c1", v ("R3")); r.R ("9", "c1", v ("R4")); r.R ("e1", "0", v ("R5")); r.C ("b1", "c1", v ("C2")); r.Q ("c1", "b1", "e1", q);
    r.C ("c1", "s3", v ("C3")); r.R ("s1", "0", v ("R6")); r.pot ("s1", "s2", "s3", 100.0e3, d.sustain);

    r.C ("s2", "x2", v ("C4")); r.R ("x2", "b2", v ("R7"));
    r.R ("b2", "0", v ("R8")); r.R ("b2", "c2", v ("R9")); r.R ("9", "c2", v ("R10")); r.R ("e2", "0", v ("R11")); r.C ("b2", "c2", v ("C5")); r.Q ("c2", "b2", "e2", q);
    r.C ("b2", "y2", v ("C6")); r.D ("y2", "c2"); r.D ("c2", "y2");

    r.C ("c2", "x3", v ("C7")); r.R ("x3", "b3", v ("R12"));
    r.R ("b3", "0", v ("R13")); r.R ("b3", "c3", v ("R14")); r.R ("9", "c3", v ("R15")); r.R ("e3", "0", v ("R16")); r.C ("b3", "c3", v ("C8")); r.Q ("c3", "b3", "e3", q);
    r.C ("b3", "y3", v ("C9")); r.D ("y3", "c3"); r.D ("c3", "y3");

    r.R ("c3", "lp", v ("R17")); r.C ("lp", "0", v ("C10")); r.C ("c3", "hp", v ("C11")); r.R ("hp", "0", v ("R18"));
    r.pot ("lp", "tw", "hp", 100.0e3, d.tone);
    if (d.toneOn) r.C ("tw", "b4", v ("C12")); else { r.R ("c3", "by", 160.0e3); r.C ("by", "b4", v ("C12")); }
    r.R ("b4", "0", v ("R19")); r.R ("9", "b4", v ("R20")); r.R ("9", "c4", v ("R21")); r.R ("e4", "0", v ("R22")); r.Q ("c4", "b4", "e4", q);
    r.C ("c4", "o", v ("C13")); r.pot ("0", "out", "o", 100.0e3, d.level);
    if (! r.solve()) std::printf ("      the reference found no operating point\n");
    return factor;
}

struct Wanted { const char* id; double c1Lo, c1Hi, c3Lo, c3Hi, fullLo, fullHi, halfLo, halfHi, notchLo, notchHi, darkLo, darkHi, brightLo, brightHi, clipLo, clipHi; };
const Wanted kWanted[] {
    { "fuzz.loam",    4.02,  4.72,  3.956, 4.644, 59.88, 60.88, 46.88, 47.88, 886.4, 999.6, -13.94, -12.34, 15.44, 17.04, 1.49,   1.75 },
    { "fuzz.heather", 4.02,  4.72,  3.965, 4.655, 55.53, 56.53, 42.29, 43.29, 715.3, 806.7, -15.71, -14.11, 15.83, 17.43, 1.435,  1.685 },
    { "fuzz.marl",    6.348, 7.452, 3.809, 4.471, 53.85, 54.85, 41.61, 42.61, 940.0, 1060.0, -14.54, -12.94, 17.63, 19.23, 0.7636, 0.8964 },
    { "fuzz.peat",    4.37,  5.13,  4.287, 5.033, 48.32, 49.32, 37.47, 38.47, 1344.0, 1516.0, -12.37, -10.77, 15.79, 17.39, 1.914,  2.246 },
};

// Gain from the third collector to the output: the tone and recovery stages alone,
// measured inside the running circuit.
double toneGain (mr::fuzz::Net& net, double hz)
{
    const int n = (int) std::lround (net.rate() / hz);
    net.reset();
    Complex a, b;
    const int settle = (int) (0.12 * hz) + 6, periods = 2;
    for (int i = 0; i < n * (settle + periods); ++i)
    {
        const double phase = 2.0 * kPi * i / n;
        net.process (1.0e-6 * std::sin (phase));
        if (i >= n * settle) { a += (net.voltage ("c3")) * std::polar (1.0, -phase); b += net.voltage ("out") * std::polar (1.0, -phase); }
    }
    return db (std::abs (b / a));
}

void version (const Wanted& w)
{
    const std::string id = w.id;
    title (id + ": specification");
    Unit u (id);
    auto& net = u.inside().net (0);
    between ("dc-c1, V", net.voltage ("c1"), w.c1Lo, w.c1Hi);
    between ("dc-c3, V", net.voltage ("c3"), w.c3Lo, w.c3Hi);
    arrange (u, { { "sustain", 10.0 }, { "tone", 5.0 } });
    between ("gain-full, dB", u.gain (1000.0), w.fullLo, w.fullHi);
    const Tone third = watch (net, "c3", 220.0, 0.1, 80);
    between ("clip-third, V", third.high - third.low, w.clipLo, w.clipHi);
    double notch = 0.0, least = 1.0e9;
    for (double f = w.notchLo * 0.8; f < w.notchHi * 1.25; f *= 1.012) if (const double g = toneGain (net, f); g < least) { least = g; notch = f; }
    between ("notch-hz, Hz", notch, w.notchLo, w.notchHi);
    arrange (u, { { "sustain", 5.0 }, { "tone", 5.0 } });
    between ("gain-half, dB", u.gain (1000.0), w.halfLo, w.halfHi);
    arrange (u, { { "tone", 0.0 } });
    between ("dark-slope, dB", toneGain (net, 5000.0) - toneGain (net, 200.0), w.darkLo, w.darkHi);
    arrange (u, { { "tone", 10.0 } });
    between ("bright-slope, dB", toneGain (net, 5000.0) - toneGain (net, 200.0), w.brightLo, w.brightHi);
    checkGains (u, 0.3);
    checkWaves (u, 0, 0.02, 80);

    title (id + ": reference solver");
    u.defaults();
    Reference still; wire (still, id, {});
    for (const char* n : { "b1", "c1", "e1", "b2", "c2", "e2", "b3", "c3", "e3", "b4", "c4", "e4" }) near (std::string ("operating point of ") + n + ", V", net.voltage (n), still.dc (n), 0.002);
    double most = 0.0;
    for (double sustain : { 0.0, 5.0, 10.0 }) for (double tone : { 0.0, 5.0, 10.0 }) for (double level : { 3.0, 10.0 })
    {
        const int kind = tone == 5.0 ? 0 : (tone == 0.0 ? 1 : 2);
        Reference r; const double factor = wire (r, id, { sustain / 10.0, tone / 10.0, level / 10.0, audio (level / 10.0), kind });
        u.set ({ { "sustain", sustain }, { "tone", tone }, { "level", level }, { "guitar", level }, { "pickup", (double) kind }, { "trim", 0.0 } });
        most = std::max (most, worst (u, r, factor, "out", { 60.0, 220.0, 900.0, 3000.0, 6000.0 }));
    }
    between ("response, 3 sustain x 3 tone x 2 levels and volumes x 5 frequencies, dB", most, 0, 0.25);
}

void differences()
{
    title ("differences between the versions, from the comparison in the specification");
    std::map<std::string, double> notch, gain, low;
    for (const char* id : { "fuzz.loam", "fuzz.heather", "fuzz.marl", "fuzz.peat" })
    {
        Unit u (id);
        arrange (u, { { "sustain", 10.0 }, { "tone", 5.0 } });
        gain[id] = u.gain (1000.0);
        const Tone t = watch (u.inside().net (0), "c3", 220.0, 0.1, 80);
        low[id] = t.high - t.low;
    }
    between ("green Russian has less gain than the violet version, dB", gain["fuzz.heather"] - gain["fuzz.peat"], 5, 12);
    between ("1 uF clipping capacitors: third collector swings half as far as with 100 nF", low["fuzz.marl"] / low["fuzz.loam"], 0.4, 0.62);
    between ("47 nF clipping capacitors: it swings further", low["fuzz.peat"] / low["fuzz.loam"], 1.15, 1.5);
}

void around()
{
    title ("fuzz.peat: tone stage off, blend");
    Unit u ("fuzz.peat");
    arrange (u, { { "sustain", 5.0 }, { "toneOn", 0.0 } });
    double lo = 1.0e9, hi = -1.0e9;
    for (double f : { 100.0, 200.0, 400.0, 800.0, 1600.0, 3000.0, 5000.0 }) { const double g = toneGain (u.inside().net (0), f); lo = std::min (lo, g); hi = std::max (hi, g); }
    between ("tone-off: ripple from 100 Hz to 5 kHz, dB", hi - lo, 0, 1.5);
    Reference r; wire (r, "fuzz.peat", { 0.5, 0.5, 1.0, 1.0, 2, false });
    between ("tone off: response against the reference, dB", worst (u, r, 1.0, "out", { 60.0, 220.0, 900.0, 3000.0, 6000.0 }), 0, 0.25);
    arrange (u, { { "sustain", 7.0 }, { "tone", 5.0 } });
    const double shaped = u.tone (220.0, 0.55).level;
    arrange (u, { { "sustain", 7.0 }, { "toneOn", 0.0 } });
    near ("switching the tone stage off keeps the level at 220 Hz, dB", db (u.tone (220.0, 0.55).level / shaped), 0, 3.0);
    u.defaults().set ({ { "blend", 0.0 } });
    for (double f : { 60.0, 1000.0, 8000.0 }) near ("blend 0 is the dry signal at " + std::to_string ((int) f) + " Hz, dB", db (u.tone (f, 0.5).h[1] / 0.5), 0, 0.05);
}
} // namespace

int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    for (const auto& w : kWanted) if (only.empty() || std::string (w.id) == "fuzz." + only) version (w);
    if (only.empty() || only == "more") { differences(); around(); }
    return finish();
}
