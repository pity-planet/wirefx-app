// The second third of the blocks: transfer functions worked out by hand, clipping levels
// against the devices and rails that set them, and what has been published about controls.
#include "DriveTestFormulas.h"

using namespace drivetest;

namespace
{
double inParallel (double a, double b) { return a * b / (a + b); }

// Non-inverting stage whose tone pot hangs between its two inputs, with a shunt at the wiper:
// near the plus input it cuts, near the minus input it lifts. From the source behind `zg`.
Cx toneStage (Cx zg, Cx toGround, double plusSide, double minusSide, Cx shunt, Cx feedback, Cx a)
{
    const double both = inParallel (plusSide, minusSide);
    // Both ends of the pot are at the same voltage; what the wiper takes splits between them.
    const Cx taken = 1.0 / (shunt + both), fromPlus = taken * both / plusSide, fromMinus = taken * both / minusSide;
    const Cx plus = 1.0 / (1.0 + zg * (1.0 / toGround + fromPlus)), closed = 1.0 + feedback * fromMinus;
    const Cx noise = 1.0 + feedback / (minusSide + par (shunt, plusSide + par (zg, toGround)));
    return plus * closed / (1.0 + noise / a);
}
// Emitter follower: its gain into `load`, and the impedance it shows.
Cx follower (double volts, double re, Cx load, double beta, Cx& input)
{
    const double r = kVt / (volts / re);          // of the emitter, at the resting current
    const Cx z = par (re, load);
    input = (beta + 1.0) * (r + z);
    return z / (z + r);
}
// A MOSFET that takes its bias from its own drain, solved for the resting point and then for
// small signals by eliminating the source and the drain.
Cx mosfetStage (double supply, double drain, double source, double gateToDrain, double gateToGround, Cx in, Cx load)
{
    double lo = 0.0, hi = supply;
    const double share = gateToGround / (gateToGround + gateToDrain);
    const auto current = [&] (double vd) { return (supply - vd) / drain - vd / (gateToDrain + gateToGround); };
    for (int i = 0; i < 100; ++i)
    {
        const double vd = 0.5 * (lo + hi), id = current (vd), vs = source * id;
        const double law = 0.1 * std::pow (std::max (share * vd - vs - 2.1, 0.0), 2.0) * (1.0 + 0.01 * (vd - vs));
        (law < id ? lo : hi) = vd;
    }
    const double id = current (lo), vs = source * id, over = share * lo - vs - 2.1, gm = 2.0 * id / over, gds = 0.01 * id / (1.0 + 0.01 * (lo - vs));
    // Drain current i = gm (vg - vs) + gds (vd - vs) with vs = source i.
    const double forward = gm / (1.0 + source * (gm + gds)), back = gds / (1.0 + source * (gm + gds));
    const Cx dd = 1.0 / drain + 1.0 / load + 1.0 / gateToDrain + back, gain = (1.0 / gateToDrain - forward) / dd;
    const Cx gate = 1.0 / in / (1.0 / in + 1.0 / gateToGround + (1.0 - gain) / gateToDrain);
    return gate * gain;
}
double symmetric (double x) { return x < 0.5 ? 0.5 * audio (2.0 * x) : 1.0 - 0.5 * audio (2.0 * (1.0 - x)); }

Cx willow (const Knobs& k) // gain, tone, voice, level
{
    const Cx a = open (2.0e5, 4.0e6), in = 470.0e3 / (470.0e3 + cap (470.0e-9)); // the diodes are blocked by MOSFETs of next to no leakage
    const double feedback = pot (500.0e3, audio (k[0])) + inParallel (1.0e3, pot (500.0e3, 1.0 - audio (k[0])));
    const Cx clip = plusStage (par (cap (100.0e-12), feedback), 1.0e3 + pot (10.0e3, 1.0 - k[2]) + cap (100.0e-9), a);
    const Cx treble = cap (3.3e-9) / (cap (3.3e-9) + 10.0e3 + pot (50.0e3, 1.0 - k[1]));
    const double low = pot (100.0e3, k[3]), high = pot (100.0e3, 1.0 - k[3]);
    return in * clip * treble * low / (low + high + 1.0e3 + cap (470.0e-9));
}

Cx needle (const Knobs& k) // drive, bright, level
{
    const Cx a = open (1.0e5, 3.0e6);
    Cx base, load;
    const Cx one = follower (3.08, 10.0e3, 10.0e3 + cap (1.0e-6), 200.0, base);
    const Cx in = par (510.0e3, base), clip = plusStage (par (cap (47.0e-12), silicon() / 2.0, 10.0e3 + pot (500.0e3, audio (k[0]))), 1.0e3 + par (cap (120.0e-12), cap (100.0e-9)), a);
    const Cx bright = toneStage (1.0e3, par (cap (220.0e-9), 10.0e3), pot (5.0e3, k[1]), pot (5.0e3, 1.0 - k[1]), 220.0 + cap (220.0e-9), 3.9e3, a);
    const Cx out = 100.0 + cap (10.0e-6) + 10.0e3, two = follower (3.08, 10.0e3, out, 200.0, load);
    const Cx next = par (510.0e3, load), side = cap (100.0e-9) + next;
    const Cx foot = par (pot (100.0e3, audio (k[2])), side), top = 1.0e3 + cap (1.0e-6) + pot (100.0e3, 1.0 - audio (k[2]));
    return in / (in + 1.0e3 + cap (27.0e-9)) * one * 10.0e3 / (10.0e3 + cap (1.0e-6)) * clip * bright * foot / (foot + top) * next / side * two * 10.0e3 / out;
}

Cx sorrel (const Knobs& k) // gain, tone, level
{
    const Cx a = open (2.0e5, 3.0e6), in = 10.0e6 / (10.001e6 + cap (33.0e-9)) * 10.0e3 / (10.0e3 + cap (1.0e-6));
    const Cx clip = plusStage (par (cap (56.0e-12), 47.0e3 + pot (1.0e6, k[0])), 4.7e3 + cap (100.0e-9), a); // red LEDs at rest carry nothing
    const Cx tone = toneStage (1.0e3, par (cap (47.0e-9), 10.0e3), pot (20.0e3, symmetric (k[1])), pot (20.0e3, 1.0 - symmetric (k[1])), 330.0 + cap (470.0e-9), par (1.0e3, cap (56.0e-12)), a);
    const Cx next = 1.0e6 + cap (1.0e-6), foot = par (pot (100.0e3, k[2]), next), top = 1.0e3 + cap (1.0e-6) + pot (100.0e3, 1.0 - k[2]);
    return in * clip * tone * foot / (foot + top) * 1.0e6 / next * 100.0e3 / (100.1e3 + cap (10.0e-6));
}

Cx ridge (const Knobs& k) // boost, level in dB
{
    return mosfetStage (9.0, 5.1e3, pot (5.0e3, 1.0 - reverse (k[0])), 1.0e6, 1.0e6, cap (100.0e-9), 47.0e3 + cap (11.0e-6)) * 47.0e3 / (47.0e3 + cap (11.0e-6)) * std::pow (10.0, 10.0 * k[1] / 20.0);
}

// Highest and lowest voltage between two nodes while a sine plays, against their resting point.
struct Swing { double high = -1.0e9, low = 1.0e9; };
Swing swing (Subject& s, const char* a, const char* b, double volts, double hz = 240.0)
{
    auto& p = s.pedal();
    p.observe (b != nullptr ? std::vector<std::string> { a, b } : std::vector<std::string> { a });
    p.prepare (kFs, 1);
    const double rest = p.net().voltage (p.state(), a) - (b != nullptr ? p.net().voltage (p.state(), b) : 0.0);
    Swing w;
    for (int i = 0; i < 9600; ++i)
    {
        float l = (float) (volts / kFullScaleVolts * std::sin (2.0 * kPi * hz * i / kFs)), r = l;
        Block block; block.left = &l; block.right = &r; block.numSamples = 1;
        s.fx().process (block);
        if (i < 4800) continue;
        const double v = p.net().voltage (p.state(), a) - (b != nullptr ? p.net().voltage (p.state(), b) : 0.0) - rest;
        w.high = std::max (w.high, v); w.low = std::min (w.low, v);
    }
    return w;
}
} // namespace

int main()
{
    section ("Hand-made transfer functions, 15 frequencies and settings each");
    checkTheory ({ { "drive.willow", willow, { "gain", "tone", "voice", "level" } }, { "drive.needle", needle, { "drive", "bright", "level" } },
                   { "drive.sorrel", sorrel, { "gain", "tone", "level" } }, { "drive.ridge", ridge, { "boost", "level" } } });

    section ("Clipping levels");
    {
        // What the diodes of a string need together, each from its own law.
        const auto needs = [] (double amperes, std::vector<std::pair<double, double>> string) { double v = 0.0; for (const auto& [is, n] : string) v += n * kVt * std::log (amperes / is + 1.0); return v; };
        Subject w ("drive.willow");
        w.set ("gain", 10.0); w.set ("voice", 10.0);
        const auto s = swing (w, "c", "a", 0.3);
        // At the peak the string carries what the gain leg asks for: 0.3 V through 1 k and 100 nF.
        jw = Cx (0.0, 2.0 * kPi * 240.0);
        const double i = 0.3 / std::abs (1.0e3 + 1.0 + cap (100.0e-9));
        close ("drive.willow: two diodes and a MOSFET, V", -s.low, needs (i, { { 1.0e-7, 1.03 }, { 2.0e-7, 1.35 }, { 1.6e-14, 1.0 } }), 0.04);
        close ("drive.willow: one diode and a MOSFET, V", s.high, needs (i, { { 1.0e-7, 1.03 }, { 1.6e-14, 1.0 } }), 0.04);

        Subject p ("drive.sorrel");
        p.set ("gain", 10.0);
        const double leg = 0.5 / std::abs (4.7e3 + cap (100.0e-9));
        p.set ("mode", 0.0); auto led = swing (p, "e", "c", 0.5);
        close ("drive.sorrel: red LEDs, V", led.high, needs (leg, { { 2.8e-19, 1.9 } }), 0.06);
        p.set ("mode", 1.0); auto free = swing (p, "e", nullptr, 0.5);
        close ("drive.sorrel: no diodes, upper rail, V", free.high, 9.0, 0.12); close ("  lower rail, V", free.low, -8.5, 0.12);
        p.set ("mode", 2.0); auto uneven = swing (p, "e", "c", 0.5);
        close ("drive.sorrel: one silicon diode, V", -uneven.low, needs (leg, { { 2.52e-9, 1.752 } }), 0.04);
        close ("  against two, V", uneven.high, needs (leg, { { 2.52e-9, 2.0 * 1.752 } }), 0.08);

        Subject d ("drive.dune");
        d.set ("drive", 9.0); d.set ("spectrum", 10.0);
        d.set ("voltage", 0.0); const auto nine = swing (d, "x", nullptr, 1.3, 250.0);
        d.set ("voltage", 1.0); const auto eighteen = swing (d, "x", nullptr, 1.3, 250.0);
        close ("drive.dune: recovery stage on 9 V, from rail to rail, V", nine.high - nine.low, 7.0, 0.05);
        within ("  on 18 V only the diodes in front set the level, V", eighteen.high - eighteen.low, 7.4, 8.5);
        d.set ("spectrum", 5.0); d.set ("drive", 3.0);
        const double on18 = db (std::abs (gains (d, { 1000.0 })[0])); d.set ("voltage", 0.0);
        close ("  and nothing changes while it is quiet, dB", db (std::abs (gains (d, { 1000.0 })[0])), on18, 0.1);

        for (const auto& [id, node, high] : { std::tuple { "drive.pier", "j", 4.15 }, std::tuple { "drive.twin-ridge", "l", 4.5 }, std::tuple { "drive.copper", "p", 4.5 } })
        {
            Subject r (id);
            r.set ("drive", 10.0);
            const auto x = swing (r, node, nullptr, 1.5);
            close (std::string (id) + ": the driven op-amp stops at the supply, V", x.high, high, 0.12); close ("  and at ground, V", x.low, -high, 0.12);
        }
        Subject q ("drive.quay");
        q.set ("drive", 10.0); q.set ("presence", 10.0);
        const auto z = swing (q, "l", nullptr, 1.5);
        double held = 3.0; // the stage before runs into its rail: 4.15 V through 10 k, less what goes past the zeners
        for (int n = 0; n < 50; ++n) held = 12.2 * kVt * std::asinh ((4.15 / 10.0e3 - held / 220.0e3) / (2.0 * 1.7e-8));
        close ("drive.quay: the zeners hold, V", z.high, held, 0.05);
        close ("  on both sides, V", z.high + z.low, 0.0, 0.1);
    }

    section ("Resting points against published ones");
    {
        Subject n ("drive.nettle");
        const auto collector = [&] (double fuzz) { n.set ("fuzz", fuzz); n.reset(); return -n.pedal().net().voltage (n.pedal().state(), "e"); };
        const double least = collector (0.0), middle = collector (5.0), most = collector (10.0);
        within ("drive.nettle: second collector at least fuzz, near 1.5 V", least, 1.42, 1.5);
        yes ("  and it falls as Fuzz rises", most < middle && middle < least);
    }

    section ("Published behaviour of the controls");
    {
        double height = 0.0;
        Subject q ("drive.quay");
        q.set ("blend", 0.0);                     // the equaliser on the clean signal
        const auto mid = [&] (bool up) { q.set ("mid", up ? 10.0 : 5.0); };
        q.set ("midshift", 0.0); double at = peakHz (q, mid, 250.0, 700.0, height);
        within ("drive.quay: mid peak in the lower position, published 400 to 450 Hz", at, 400.0, 460.0);
        q.set ("midshift", 1.0); at = peakHz (q, mid, 500.0, 1400.0, height);
        within ("drive.quay: in the upper one, published 800 to 900 Hz", at, 800.0, 910.0);

        Subject c ("drive.cobalt");
        c.set ("blend", 0.0);
        at = peakHz (c, [&] (bool up) { c.set ("low-mid", up ? 10.0 : 5.0); }, 200.0, 600.0, height);
        close ("drive.cobalt: low mids, published 340 Hz", at, 340.0, 20.0); within ("  their lift, published 24 dB", height, 22.0, 26.0);
        at = peakHz (c, [&] (bool up) { c.set ("high-mid", up ? 10.0 : 5.0); }, 1800.0, 6000.0, height);
        close ("drive.cobalt: high mids, published 3.3 kHz", at, 3300.0, 200.0); within ("  their lift, published 14 dB", height, 12.5, 15.5);

        Subject t ("drive.twin-ridge");
        t.set ("blend", 10.0);
        at = peakHz (t, [&] (bool up) { t.set ("bite", up ? 1.0 : 0.0); }, 1500.0, 5000.0, height);
        close ("drive.twin-ridge: Bite, published 2.8 kHz", at, 2800.0, 280.0);
        t.set ("growl", 1.0); const double full = db (std::abs (gains (t, { 60.0 })[0])); t.set ("growl", 0.0);
        within ("drive.twin-ridge: Growl lifts the bass, dB at 60 Hz", full - db (std::abs (gains (t, { 60.0 })[0])), 4.0, 12.0);

        Subject p ("drive.pier");
        p.set ("blend", 0.0);
        p.set ("presence", 0.0); const auto dull = gains (p, { 250.0, 4000.0 }); p.set ("presence", 10.0); const auto bright = gains (p, { 250.0, 4000.0 });
        close ("drive.pier: Presence at Blend 0 changes 4 kHz by, dB", db (std::abs (bright[1] / dull[1])), 0.0, 0.05);

        Subject r ("drive.cassia");
        r.set ("gain-1", 3.0); r.set ("gain-2", 3.0);
        const auto shelf = [&] (const char* knob, double hz) { r.set (knob, 10.0); const double up = db (std::abs (gains (r, { hz })[0])); r.set (knob, 0.0); const double down = db (std::abs (gains (r, { hz })[0])); r.set (knob, 5.0); const double flat = db (std::abs (gains (r, { hz })[0])); return std::pair { up - flat, down - flat }; };
        // The document says 10 dB at both ends; its values give a little more in the bass.
        const auto [bassUp, bassDown] = shelf ("bass", 100.0); within ("drive.cassia: Bass at 100 Hz, published 10 dB, up", bassUp, 9.0, 12.5); within ("  and down", bassDown, -12.5, -9.0);
        const auto [trebleUp, trebleDown] = shelf ("treble", 10000.0); within ("drive.cassia: Treble at 10 kHz, published 10 dB, up", trebleUp, 9.0, 11.0); within ("  and down", trebleDown, -11.0, -9.0);
    }

    section ("An octave up");
    for (const char* id : { "drive.thicket", "drive.hollow" })
    {
        Subject s (id);
        s.set (id == std::string ("drive.thicket") ? "blend" : "bass", id == std::string ("drive.thicket") ? 10.0 : 0.0); // only the rectified side
        const size_t n = 24000;
        Samples x (n);
        for (size_t i = 0; i < n; ++i) x[i] = (float) (0.1 * std::sin (2.0 * kPi * 440.0 * (double) i / kFs));
        s.reset();
        const Samples y = s.run (x);
        within (std::string (id) + ": 880 Hz against 440 Hz, dB", db (std::abs (line (y, 880.0, 9600) / line (y, 440.0, 9600))), -6.0, 40.0);
    }

    section ("The gate of drive.needle");
    {
        Subject s ("drive.needle");
        s.set ("gate", -40.0);
        // Loud, then 60 dBFS, then loud again.
        const auto play = [&] (double quietDb)
        {
            Samples x (28800);
            for (size_t i = 0; i < x.size(); ++i) x[i] = (float) ((i >= 9600 && i < 19200 ? std::pow (10.0, quietDb / 20.0) : 0.1) * std::sin (2.0 * kPi * 500.0 * (double) i / kFs));
            s.reset();
            return s.run (x);
        };
        const auto level = [] (const Samples& y, size_t from, size_t count) { double p = 0.0; for (size_t i = from; i < from + count; ++i) p = std::max (p, (double) std::abs (y[i])); return db (p); };
        const Samples shut = play (-50.0); Samples open;
        const double loud = level (shut, 7200, 2400);
        within ("a note 10 dB below the threshold is gone, dBFS", level (shut, 16800, 2400), -400.0, -100.0);
        s.set ("gate", -90.0); open = play (-50.0);
        within ("with the gate off it is there, dBFS", level (open, 16800, 2400), -40.0, 0.0);
        s.set ("gate", -40.0);
        within ("back within 3 ms of a new note, dB", level (shut, 19200 + 144, 480) - loud, -2.0, 1.0);
        within ("threshold -40 with hysteresis: -42 dBFS goes on, dBFS", level (play (-42.0), 16800, 2400), -40.0, 0.0);
        s.set ("gate", -85.0); s.set ("gate-range", 0.0);
        within ("Normal does not go below -70: -76 dBFS is shut, dBFS", level (play (-76.0), 16800, 2400), -400.0, -110.0);
        s.set ("gate-range", 1.0);
        within ("Extended lets it through, dBFS", level (play (-76.0), 16800, 2400), -80.0, -30.0);
    }
    return finish();
}
