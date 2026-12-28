// The op-amp sustain fuzz, whose three parts are solved one after the other.
#include "FuzzTestTools.h"

using namespace fuzztest;

namespace
{
struct Dial { double sustain = 1.0, tone = 0.5, level = 1.0, share = 1.0; int kind = 2; bool toneOn = true; double bandwidth = 1.0e6; };

double wire (Reference& r, const Dial& d)
{
    const auto& all = kParts.at ("fuzz.tuff");
    const auto v = [&all] (const char* name) { return all.at (name); };
    const double factor = addGuitar (r, d.kind, d.share);
    r.supply ("4.5", 4.5); r.supply ("4.95", 9.0 * v ("R18") / (v ("R17") + v ("R18")));
    r.R ("jack", "0", v ("R1")); r.C ("jack", "a", v ("C1")); r.R ("a", "m1", v ("R2")); r.O ("4.5", "m1", "o1", 2.0e4); r.R ("m1", "o1", v ("R3"));
    r.R ("o1", "x", v ("R4")); r.R ("x", "p2", v ("R5")); r.C ("p2", "0", v ("C2")); r.C ("x", "o2", v ("C3"));
    r.O ("p2", "m2", "o2", 2.0e4); r.R ("m2", "o2", v ("R6")); r.R ("m2", "g", v ("R7")); r.C ("g", "0", v ("C4"));
    r.pot ("sl", "sw", "o2", v ("R19"), d.sustain); r.R ("sl", "g", v ("R8"));
    r.C ("sw", "y", v ("C5")); r.R ("y", "m3", v ("R9"));
    r.O ("4.95", "m3", "o3", 2.0e5, d.bandwidth);
    r.R ("m3", "o3", v ("R10")); r.C ("m3", "o3", v ("C6"));
    r.D ("m3", "o3", { 2.52e-9, 3.0 * 1.752 }); r.D ("o3", "m3", { 2.52e-9, 3.0 * 1.752 });
    r.C ("o3", "q", v ("C7")); r.R ("q", "lp", v ("R11")); r.C ("lp", "0", v ("C9")); r.C ("o3", "hp", v ("C8")); r.R ("hp", "0", v ("R12"));
    r.pot ("lp", "tw", "hp", v ("R20"), d.tone);
    if (d.toneOn) r.pot ("0", "out", "tw", v ("R21"), d.level); else { r.R ("q", "by", 47.0e3); r.pot ("0", "out", "by", v ("R21"), d.level); }
    r.R ("out", "0", v ("R13"));
    if (! r.solve()) std::printf ("      the reference found no operating point\n");
    return factor;
}

// Runs the first two parts in series and looks at a node of the second.
Tone chain (Unit& u, const char* node, double hz, double volts, int settle, int periods)
{
    auto &a = u.inside().net (0), &b = u.inside().net (1);
    const int n = (int) std::lround (a.rate() / hz);
    a.reset(); b.reset();
    std::vector<double> y;
    for (int i = 0; i < n * (settle + periods); ++i)
    {
        b.process (a.process (volts * std::sin (2.0 * kPi * i / n)));
        if (i >= n * settle) y.push_back (b.voltage (node));
    }
    return Unit::analyse (y, 1.0 / n);
}

// Tone and level part alone.
double toneGain (Unit& u, double hz)
{
    auto& net = u.inside().net (2);
    const int n = (int) std::lround (net.rate() / hz), settle = (int) (0.08 * hz) + 4, periods = 2;
    net.reset();
    Complex s;
    for (int i = 0; i < n * (settle + periods); ++i)
    {
        const double phase = 2.0 * kPi * i / n, y = net.process (std::sin (phase));
        if (i >= n * settle) s += y * std::polar (1.0, -phase);
    }
    return db (2.0 * std::abs (s) / (n * periods));
}
} // namespace

int main()
{
    title ("fuzz.tuff: specification");
    Unit u ("fuzz.tuff");
    between ("dc-o1, V", u.inside().net (0).voltage ("o1"), 4.4, 4.6);
    near ("output of stage 2 at rest, V", u.inside().net (1).voltage ("o2"), 4.5, 0.05);
    near ("output of stage 3 at rest, V", u.inside().net (1).voltage ("o3"), 4.945, 0.05);
    arrange (u, { { "sustain", 10.0 }, { "tone", 5.0 } });
    between ("gain-full, dB", u.gain (1000.0), 57.96, 58.96);
    const double low = chain (u, "wiper", 220.0, 1.0e-5, 40, 4).h[1], high = chain (u, "wiper", 6000.0, 1.0e-5, 900, 20).h[1];
    between ("pre-lowpass, dB", db (high / low), -30.55, -28.55);
    double notch = 0.0, least = 1.0e9;
    for (double f = 400.0; f < 900.0; f *= 1.01) if (const double g = toneGain (u, f); g < least) { least = g; notch = f; }
    between ("notch-hz, Hz", notch, 560.2, 631.8);
    near ("depth of the notch, dB", least, -14.4, 0.2);
    const Tone soft = chain (u, "o3", 220.0, 0.01, 80, 2);
    between ("clip, V", soft.high - soft.low, 2.548, 2.992);
    between ("symmetry, dB", db (soft.h[2] / soft.h[1]), -200, -60);
    for (const auto& row : kWaves)
    {
        if (std::string (row.block) != "fuzz.tuff") continue;
        const Tone t = chain (u, "o3", row.hz, row.volts, 80, 2);
        double most = std::max (std::abs (t.low - row.low), std::abs (t.high - row.high)) / (row.high - row.low);
        for (size_t k = 0; k < 5; ++k) most = std::max (most, std::abs (t.h[k + 1] - row.harmonics[k]) / row.harmonics[0]);
        // The slew rate of the 741, which the specification's run did not have, rounds the
        // corners a little; and the rails are modelled in another way.
        between ("clipper output at " + std::to_string ((int) (1000.0 * row.volts)) + " mV: extremes and harmonics", most, 0, 0.04);
    }
    arrange (u, { { "tone", 5.0 } });
    const double shaped = u.tone (220.0, 0.55).level;
    arrange (u, { { "tone", 5.0 }, { "toneOn", 0.0 } });
    between ("bypass-loud, dB", db (u.tone (220.0, 0.55).level / shaped), 5, 9);
    for (const auto& row : kGains)
    {
        // The rows were calculated with an op-amp without bandwidth limit. The block has the
        // 1 MHz of the 741, which takes a decibel at 6 kHz. So the block is compared up to
        // 1 kHz, and the reference without the limit shows that nothing else is different.
        if (std::string (row.block) != "fuzz.tuff") continue;
        arrange (u, row.knobs);
        Reference r; wire (r, { row.knobs[0].value / 10.0, row.knobs[1].value / 10.0, 1.0, 1.0, 2, true, 0.0 });
        double block = 0.0, reference = 0.0;
        for (size_t i = 0; i < row.hz.size(); ++i)
        {
            if (row.hz[i] <= 1000.0) take (block, u.gain (row.hz[i]) - row.db[i]);
            take (reference, r.gain (row.hz[i], "out") - row.db[i]);
        }
        between ("gain up to 1 kHz against the specification," + describe (row.knobs) + ", dB", block, 0, 0.25);
        between ("  reference without bandwidth limit against the specification, dB", reference, 0, 0.05);
    }

    title ("fuzz.tuff: reference solver");
    double most = 0.0;
    for (double sustain : { 0.0, 5.0, 10.0 }) for (double tone : { 0.0, 5.0, 10.0 }) for (double level : { 3.0, 10.0 })
    {
        const int kind = tone == 5.0 ? 0 : (tone == 0.0 ? 1 : 2);
        Reference r; const double factor = wire (r, { sustain / 10.0, tone / 10.0, level / 10.0, audio (level / 10.0), kind });
        u.set ({ { "sustain", sustain }, { "tone", tone }, { "level", level }, { "guitar", level }, { "pickup", (double) kind }, { "toneOn", 1.0 }, { "trim", 0.0 } });
        most = std::max (most, worst (u, r, factor, "out", { 60.0, 220.0, 600.0, 1000.0, 3000.0, 6000.0 }));
    }
    between ("response, 3 sustain x 3 tone x 2 levels and volumes x 6 frequencies, dB", most, 0, 0.25);
    Reference r; wire (r, { 0.5, 0.5, 1.0, 1.0, 2, false });
    arrange (u, { { "sustain", 5.0 }, { "toneOn", 0.0 } });
    between ("tone stage off: response, dB", worst (u, r, 1.0, "out", { 60.0, 220.0, 600.0, 1000.0, 3000.0, 6000.0 }), 0, 0.25);

    title ("fuzz.tuff: rails and slew rate");
    arrange (u, { { "sustain", 10.0 } });
    const Tone hard = chain (u, "o2", 220.0, 1.0, 40, 2);
    between ("stage 2 driven hard: lowest output, V", hard.low, 1.3, 1.7);
    between ("stage 2 driven hard: highest output, V", hard.high, 7.8, 8.2);
    // Fastest change of the clipper output between two steps.
    auto &a = u.inside().net (0), &b = u.inside().net (1);
    a.reset(); b.reset();
    double fastest = 0.0, last = 0.0;
    const int n = (int) std::lround (a.rate() / 1000.0);
    for (int i = 0; i < 40 * n; ++i) { b.process (a.process (0.5 * std::sin (2.0 * kPi * i / n))); const double y = b.voltage ("o3"); if (i > 20 * n) fastest = std::max (fastest, std::abs (y - last)); last = y; }
    between ("fastest edge of the clipper, V per microsecond", fastest * a.rate() * 1.0e-6, 0.02, 0.51);
    between ("solver failures", (double) u.failures(), 0, 0);
    return finish();
}
