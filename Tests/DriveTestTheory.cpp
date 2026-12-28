// Transfer functions worked out by hand from the schematics, against the running blocks
// at low, middle and high control positions; and what has been published about the tone
// controls of three of them.
#include "DriveTestFormulas.h"

using namespace drivetest;

namespace
{
Cx fern (const Knobs& k)
{
    const Cx a = open (2.0e5, 1.0e6);
    const Cx in = 220.0e3 / (221.0e3 + cap (100.0e-9)), couple = 10.0e3 / (10.0e3 + cap (47.0e-9));
    const Cx clip = plusStage (par (33.0e3 + pot (1.0e6, audio (k[0])), cap (47.0e-12), silicon(), silicon (2.0)), 4.7e3 + cap (47.0e-9), a);
    const Cx low = minusStage (par (10.0e3, cap (18.0e-9)), 10.0e3, a);
    const Cx load = 470.0e3 + cap (100.0e-9), foot = par (pot (10.0e3, k[1]), load), top = 4.7e3 + cap (1.0e-6) + pot (10.0e3, 1.0 - k[1]);
    return in * couple * clip * low * foot / (foot + top) * 470.0e3 / load * 100.0e3 / (100.47e3 + cap (1.0e-6));
}

Cx plusOne (const Knobs& k, double is, double n, double couple, double level) // pebble and gravel
{
    const Cx in = 1.0e6 / (1.01e6 + cap (10.0e-9));
    const Cx gain = plusStage (1.0e6, 4.7e3 + pot (500.0e3, 1.0 - reverse (k[0])) + cap (47.0e-9), open (2.0e5, 1.0e6));
    const double low = pot (level, audio (k[1])), high = pot (level, 1.0 - audio (k[1]));
    const Cx node = par (cap (1.0e-9), n * kVt / is / 2.0, low + high);
    return in * gain * node / (node + 10.0e3 + cap (couple)) * low / (low + high);
}
Cx pebble (const Knobs& k) { return plusOne (k, 2.0e-7, 1.35, 1.0e-6, 50.0e3); }
Cx gravel (const Knobs& k) { return plusOne (k, 2.52e-9, 1.752, 4.7e-6, 100.0e3); }

Cx flint (const Knobs& k)
{
    const Cx shunt = par (1.0e6, 1.0e3 + cap (1.0e-9)), in = shunt / (shunt + cap (22.0e-9)) * cap (1.0e-9) / (1.0e3 + cap (1.0e-9));
    const Cx gain = plusStage (par (cap (100.0e-12), pot (100.0e3, audio (k[0]))), par (47.0 + cap (2.2e-6), 560.0 + cap (4.7e-6)), open (3.0e5, 1.0e6));
    const Cx gate = 1.0e6 + cap (22.0e-9), filter = par (cap (3.3e-9), gate), path = pot (100.0e3, audio (k[1])) + 1.5e3;
    const Cx diodes = par (silicon() / 2.0, path + filter), mid = diodes / (diodes + 1.0e3 + cap (4.7e-6)) * filter / (filter + path) * 1.0e6 / gate;
    const double low = pot (100.0e3, audio (k[2])), high = pot (100.0e3, 1.0 - audio (k[2]));
    Cx follower; jfetFollower (6.0e-3, -2.9, 10.0e3, low + high + cap (1.0e-6), follower);
    return in * gain * mid * follower * low / (low + high + cap (1.0e-6));
}

Cx ember (const Knobs& k)
{
    const Cx a = open (2.0e5, 3.0e6), in = 470.0e3 / (480.0e3 + cap (22.0e-9));
    const Cx first = plusStage (par (cap (220.0e-12), 18.0e3 + pot (1.0e6, audio (k[0]))), 2.2e3 + cap (68.0e-9), a);
    const Cx clip = cap (1.0e-9) / (10.0e3 + cap (1.0e-9)), second = plusStage (par (150.0e3, cap (220.0e-12)), 39.0e3 + cap (100.0e-9), a);
    const double low = pot (100.0e3, k[2]), high = pot (100.0e3, 1.0 - k[2]);
    const Cx node = par (low + high, cap (47.0e-9) + pot (10.0e3, k[1]) + 1.0e3);
    return in * first * clip * second * node / (node + 33.0e3 + cap (1.0e-6)) * low / (low + high);
}

Cx birch (const Knobs& k)
{
    const Cx a = open (1.6e5, 1.0e6), shunt = par (510.0e3, cap (47.0e-12)), in = shunt / (shunt + cap (39.0e-9));
    const double g = audio (k[0]);
    const Cx feedback = par (cap (100.0e-12), silicon() / 2.0, pot (1.0e6, g) + par (3.3e3, pot (1.0e6, 1.0 - g)));
    const Cx leg = 3.3e3 + par (cap (39.0e-9), pot (50.0e3, 1.0 - reverse (k[1])) + cap (1.0e-6));
    const Cx treble = cap (10.0e-9) / (cap (10.0e-9) + 1.0e3 + pot (50.0e3, 1.0 - k[2]));
    const Cx two = plusStage (par (10.0e3, cap (2.2e-9)), 10.0e3, a);
    const double low = pot (25.0e3, audio (k[3])); const Cx high = par (pot (25.0e3, 1.0 - audio (k[3])), 18.0e3);
    return in * plusStage (feedback, leg, a) * treble * two * low / (low + high + cap (1.0e-6));
}

Cx juniper (const Knobs& k)
{
    const Cx a = open (3.0e5, 1.5e7), in = 1.0e6 / (1.0e6 + cap (22.0e-9));
    const Cx first = plusStage (par (cap (100.0e-12), 10.0e3 + pot (100.0e3, k[0])), par (27.0e3, 33.0e3 + cap (10.0e-9)) + cap (10.0e-9), a);
    const Cx diodes = 6.8e3 + 2.0 * 1.9 * kVt / 2.8e-10 / 2.0;
    const Cx second = minusStage (par (220.0e3, cap (47.0e-12), diodes), par (pot (100.0e3, 1.0 - k[0]), 100.0e3) + 10.0e3 + cap (100.0e-9), a);
    // Tone: two nodes, the wiper o and the output's top p.
    const Cx left = 1.0 / (1.0 + 1.0e3 + pot (25.0e3, 1.0 - k[1])), bottom = 1.0 / (pot (25.0e3, k[1]) + cap (10.0e-9)), link = 1.0 / 6.8e3;
    const double low = pot (100.0e3, audio (k[2])), high = pot (100.0e3, 1.0 - audio (k[2]));
    const Cx load = 1.0e6 + cap (2.0e-6), foot = par (Cx (low), load);
    const Cx right = 1.0 / (high + foot) + 1.0 / (1.0 + cap (10.0e-9)); // Presence at 0
    const Cx p = left * link / ((left + bottom + link) * (link + right) - link * link);
    return in * first * second * p * foot / (high + foot) * 1.0e6 / load;
}

Cx drizzle (const Knobs& k)
{
    // Bias: the gate sits at half the drain. Then a transconductance with 470 ohms below it.
    double lo = 0.0, hi = 9.0;
    double id = 0.0, vs = 0.0;
    for (int i = 0; i < 100; ++i)
    {
        const double vd = 0.5 * (lo + hi); id = (9.0 - vd) / 10.0e3 - vd / 940.0e3; vs = 470.0 * id;
        const double law = 0.1 * std::pow (std::max (0.5 * vd - vs - 2.1, 0.0), 2.0) * (1.0 + 0.01 * (vd - vs));
        (law < id ? lo : hi) = vd;
    }
    const double vd = lo, over = 0.5 * vd - vs - 2.1, gm = 2.0 * id / over, gds = 0.01 * id / (1.0 + 0.01 * (vd - vs));
    const double low = pot (100.0e3, audio (k[0])), high = pot (100.0e3, 1.0 - audio (k[0]));
    const Cx zg = 1.0e3 + cap (1.0e-6), load = low + high + cap (10.0e-6);
    // Nodes gate, drain, source.
    const Cx gg = 1.0 / zg + 2.0 / 470.0e3, dd = 1.0 / 470.0e3 + 1.0e-4 + 1.0 / load + gds, ss = 1.0 / 470.0 + gm + gds;
    const Cx fromGate = gm - 1.0 / 470.0e3, lift = gm / ss, back = gds / ss; // vs = lift vg + back vd
    const Cx drainOfGate = -(fromGate - (gm + gds) * lift) / (dd - (gm + gds) * back);
    const Cx vg = 1.0 / zg / (gg - drainOfGate / 470.0e3);
    return vg * drainOfGate * low / load;
}

} // namespace

int main()
{
    section ("Hand-made transfer functions, 15 frequencies and settings each");
    const std::vector<Case> cases {
        { "drive.fern", fern, { "drive", "level" } }, { "drive.pebble", pebble, { "distortion", "level" } }, { "drive.gravel", gravel, { "gain", "level" } },
        { "drive.flint", flint, { "distortion", "filter", "level" } }, { "drive.ember", ember, { "drive", "tone", "level" } },
        { "drive.birch", birch, { "gain", "bass", "treble", "level" } }, { "drive.juniper", juniper, { "drive", "tone", "level" } }, { "drive.drizzle", drizzle, { "boost" } } };
    checkTheory (cases);

    section ("Bias against the published voltages");
    {
        Subject h ("drive.heather"); h.reset();
        within ("drive.heather: collector, published -6.8 to -7.1 V, give or take 0.1 V", h.pedal().net().voltage (h.pedal().state(), "c"), -7.2, -6.7);
        Subject t ("drive.thistle"); t.reset();
        close ("drive.thistle: published 2.6 V reference finds itself at the output of stage 1, V", t.pedal().net().voltage (t.pedal().state(), "i"), 2.6, 0.05);
    }

    section ("Published behaviour of the tone controls");
    {
        double height = 0.0;
        Subject c ("drive.canyon");
        c.set ("mid-freq", 0.0);
        double at = peakHz (c, [&] (bool up) { c.set ("middle", up ? 10.0 : 5.0); }, 150.0, 400.0, height);
        close ("drive.canyon: lowest mid frequency, published 240 Hz", at, 240.0, 12.0); within ("  its lift, published 15 dB", height, 13.5, 16.5);
        c.set ("mid-freq", 10.0);
        at = peakHz (c, [&] (bool up) { c.set ("middle", up ? 10.0 : 5.0); }, 3500.0, 6500.0, height);
        close ("drive.canyon: highest mid frequency, published 4.7 kHz", at, 4700.0, 250.0); within ("  its lift, published 15 dB", height, 13.5, 16.5);
        c.set ("middle", 5.0);
        peakHz (c, [&] (bool up) { c.set ("low", up ? 10.0 : 0.0); }, 60.0, 200.0, height); within ("drive.canyon: range of Low, published 40 dB", height, 34.0, 42.0);

        Subject g ("drive.glacier");
        at = peakHz (g, [&] (bool up) { g.set ("low", up ? 10.0 : 5.0); }, 50.0, 160.0, height);
        close ("drive.glacier: Low, published near 88 Hz", at, 88.0, 6.0); within ("  its lift, published 20 dB", height, 18.0, 21.0);
        g.set ("low", 5.0);
        at = peakHz (g, [&] (bool up) { g.set ("high", up ? 10.0 : 5.0); }, 600.0, 2000.0, height);
        within ("drive.glacier: High, published near 1 kHz", at, 900.0, 1350.0); within ("  its lift, published 20 dB", height, 18.0, 23.0);

        Subject l ("drive.linen");
        l.set ("level", 0.0);
        l.set ("boost", 0.0);  const double least = db (std::abs (gains (l, { 250.0 })[0]));
        l.set ("boost", 10.0); const double most = db (std::abs (gains (l, { 250.0 })[0]));
        within ("drive.linen: least gain, published 3 dB for a typical transistor", least, 3.0, 6.0); within ("drive.linen: most, published 20 dB", most, 16.5, 20.5);
        // 3.3 nF behind 1 k + 15 k and the 8.2 k at the drain. Without the drain it would be the published 3.2 kHz.
        const auto dark = gains (l, { 250.0, 1993.0 });
        close ("drive.linen: loss at the corner of its treble filter, dB", db (std::abs (dark[1] / dark[0])), -3.0, 0.25);
    }
    return finish();
}
