// utility.gain, utility.volume, utility.pan
#include "UtilityTestTools.h"

#include "../Source/dsp/core/Circuit.h"

using namespace utilitytest;

namespace
{
constexpr double fs = 48000.0;
constexpr int second = 48000;

double gainOf (Unit& u, double hz = 1000.0, double inputDb = -18.0)
{
    u.settle();
    const auto out = u.run (sine (second, fs, hz, fromDb (inputDb)));
    return level (out.l, second / 2, second / 2, fs, hz) - inputDb;
}

void gain()
{
    std::printf ("\nutility.gain\n");
    Unit u ("utility.gain");
    near ("gain -40 dB", gainOf (u.set ("gain", -40)), -40.0, 0.01);
    near ("gain +20 dB", gainOf (u.set ("gain", 20)), 20.0, 0.01);
    near ("gain -6.5 dB", gainOf (u.set ("gain", -6.5)), -6.5, 0.01);

    // From playing into the mute.
    u.set ("gain", 0).settle();
    u.set ("gain", -40.1);
    auto out = u.run (sine (second, fs, 1000.0, 0.5));
    between ("bottom stop, peak after 0.5 s, dBFS", db (peak (out.l, second / 2)), -400, -200);

    const Signal in = noise (second, 0.5, 3), other = noise (second, 0.5, 4);
    u.set ("gain", 0).settle();
    out = u.run (in, other);
    between ("defaults: output minus input, dBFS", std::max (apart (out.l, in), apart (out.r, other)), -400, -120);
    u.set ("polarity", 1).settle();
    out = u.run (in, other);
    for (size_t i = 0; i < in.size(); ++i) { out.l[i] += in[i]; out.r[i] += other[i]; }
    between ("inverted output plus input, dBFS", db (std::max (peak (out.l), peak (out.r))), -400, -120);

    // Polarity on a constant: the first step is the largest.
    u.set ("polarity", 0).settle();
    Signal dc = constant (second, 1.0), dc2 = dc;
    u.run (dc.data(), dc2.data(), 24000);
    u.set ("polarity", 1);
    u.run (dc.data() + 24000, dc2.data() + 24000, 24000);
    double step = 0.0;
    for (size_t i = 1; i < dc.size(); ++i) step = std::max (step, (double) std::abs (dc[i] - dc[i - 1]));
    near ("largest step on a polarity change", step, 2.0 * (1.0 - std::exp (-1.0 / 480.0)), 0.05 * 0.00416);
    near ("  ends at -1", dc.back(), -1.0, 1.0e-6);

    u.set ("polarity", 0).set ("gain", -40.1).settle();
    u.set ("gain", 0);
    const auto rise = u.run (constant (4800, 1.0));
    near ("from mute to 0 dB, share after 10 ms", rise.l[479], 1.0 - std::exp (-1.0), 0.01);
}

void volume()
{
    std::printf ("\nutility.volume\n");
    // Read off the printed graph, positions 0, 10 .. 100.
    const double graph[4][11] {
        { 0, 0.012, 0.028, 0.048, 0.082, 0.124, 0.179, 0.255, 0.361, 0.526, 1 },
        { 0, 0.035, 0.077, 0.129, 0.189, 0.262, 0.353, 0.459, 0.59, 0.763, 1 },
        { 0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1 },
        { 0, 0.505, 0.672, 0.781, 0.852, 0.907, 0.948, 0.973, 0.99, 0.998, 1 } };
    const char* const names[5] { "Slow 1", "Slow 2", "Normal", "Fast", "Audio" };
    const auto at = [] (Unit& u, double position)
    {
        u.set ("position", position).settle();
        return (double) u.run (constant (64, 1.0)).l[63];
    };
    Unit u ("utility.volume");
    double middle[5] {};
    for (int c = 0; c < 4; ++c)
    {
        u.set ("curve", c);
        double worst = 0.0;
        for (int i = 0; i <= 10; ++i) worst = std::max (worst, std::abs (at (u, 10.0 * i) - graph[c][i]));
        between (std::string (names[c]) + " against the printed graph, largest error", worst, 0, 0.035);
    }
    const double table[5][3] { { -31.67, -18.54, -10.09 }, { -19.7, -10.87, -5.31 }, { -12.04, -6.02, -2.5 }, { -2.75, -0.86, -0.16 }, { -22.5, -16.48, -4.81 } };
    for (int c = 0; c < 5; ++c)
    {
        double worst = 0.0;
        for (int i = 0; i < 3; ++i)
        {
            u.set ("curve", c).set ("position", 25.0 * (i + 1));
            const double got = gainOf (u);
            worst = std::max (worst, std::abs (got - table[c][i]));
            if (i == 1) middle[c] = got;
        }
        between (std::string (names[c]) + " at 25, 50, 75 %, largest error in dB", worst, 0, 0.05);
    }
    yes ("half way: Slow 1 < Slow 2 < Normal < Fast", middle[0] < middle[1] && middle[1] < middle[2] && middle[2] < middle[3]);
    {
        double worst = 0.0;
        u.set ("curve", 4);
        for (int p = 0; p <= 100; p += 5) worst = std::max (worst, std::abs (at (u, p) - mr::circuit::taperFraction (mr::circuit::Taper::audio, 0.01 * p)));
        between ("Audio against the core's audio potentiometer", worst, 0, 1.0e-6);
    }
    u.set ("curve", 2).set ("min", 20).set ("max", 80);
    const double limits[3] { -13.98, -6.02, -1.94 };
    for (int i = 0; i < 3; ++i) near ("Heel 20, Toe 80 at " + std::to_string (50 * i) + " %", gainOf (u.set ("position", 50.0 * i)), limits[i], 0.05);

    u.set ("min", 0).set ("max", 100).set ("position", 100).settle();
    u.set ("position", 0);
    auto out = u.run (sine (second, fs, 1000.0, 0.5));
    between ("heel down, peak after 0.5 s, dBFS", db (peak (out.l, second / 2)), -400, -200);
    u.set ("min", 100).set ("max", 0).set ("position", 100).settle();
    out = u.run (sine (second, fs, 1000.0, 0.5));
    between ("reversed pedal, toe down, dBFS", db (peak (out.l)), -400, -200);

    // A controller with 128 steps, heel to toe in 0.3 s.
    u.set ("min", 0).set ("max", 100).set ("position", 0).settle();
    Signal l = sine (second / 2, fs, 200.0, 0.5), r = l;
    for (int i = 0; i < 128; ++i) { u.set ("position", 100.0 * i / 127.0); u.run (l.data() + i * 112, r.data() + i * 112, 112); }
    between ("moved by a 128-step controller: largest corner", corner (l, 0, 128 * 112), 0, 0.005);
    const Signal in = noise (second, 0.5, 5);
    Unit fresh ("utility.volume");
    between ("defaults: output minus input, dBFS", apart (fresh.run (in).l, in), -400, -120);
}

void pan()
{
    std::printf ("\nutility.pan\n");
    Unit u ("utility.pan");
    const auto gains = [&] (double x) // left and right for a constant 1 on both sides
    {
        u.set ("pan", x).settle();
        const auto out = u.run (constant (64, 1.0));
        return std::pair<double, double> { out.l[63], out.r[63] };
    };
    // Solved by hand, dB. -999: silent.
    const double x[5] { 0, 25, 50, 75, 100 };
    const double table[3][5][2] {
        { { 0, 0 }, { -2.09, 1.41 }, { -5.33, 2.32 }, { -11.18, 2.84 }, { -999, 3.01 } },
        { { 0, 0 }, { -2.3, 1.67 },  { -5.68, 2.92 }, { -11.61, 3.85 }, { -999, 4.52 } },
        { { 0, 0 }, { -2.5, 1.94 },  { -6.02, 3.52 }, { -12.04, 4.86 }, { -999, 6.02 } } };
    const char* const laws[3] { "-3 dB law", "-4.5 dB law", "-6 dB law" };
    u.set ("mode", 2);
    for (int law = 0; law < 3; ++law)
    {
        u.set ("law", law);
        double worst = 0.0, silent = -400.0, mirror = 0.0, power = 0.0, sum = 0.0;
        for (int i = 0; i < 5; ++i)
        {
            const auto [l, r] = gains (x[i]);
            const auto [ml, mr] = gains (-x[i]);
            if (table[law][i][0] < -900) silent = std::max (silent, db (l)); else worst = std::max (worst, std::abs (db (l) - table[law][i][0]));
            worst = std::max (worst, std::abs (db (r) - table[law][i][1]));
            mirror = std::max ({ mirror, std::abs (l - mr), std::abs (r - ml) });
        }
        for (int p = -100; p <= 100; p += 5) { const auto [l, r] = gains (p); power = std::max (power, std::abs (l * l + r * r - 2.0)); sum = std::max (sum, std::abs (l + r - 2.0)); }
        between (std::string (laws[law]) + ": largest error in dB", worst, 0, 0.02);
        between ("  far side at 100 %, dB", silent, -400, -140);
        between ("  left and right are mirror images", mirror, 0, 1.0e-6);
        if (law == 0) between ("  power stays 2 at 41 positions", power, 0, 1.0e-4);
        if (law == 2) between ("  sum stays 2 at 41 positions", sum, 0, 1.0e-4);
    }
    u.set ("mode", 0).set ("law", 0);
    {
        const auto [l, r] = gains (50);
        near ("Balance +50, left", db (l), -6.02, 0.02);
        near ("Balance +50, right", db (r), 0.0, 0.02);
        const auto [l2, r2] = gains (-50);
        near ("Balance -50, left", db (l2), 0.0, 0.02);
        near ("Balance -50, right", db (r2), -6.02, 0.02);
    }
    const Signal a = noise (second / 4, 0.5, 6), b = noise (second / 4, 0.5, 7);
    for (int mode = 0; mode < 3; ++mode) for (int law = 0; law < (mode == 2 ? 3 : 1); ++law)
    {
        u.set ("pan", 0).set ("mode", mode).set ("law", law).settle();
        const Signal& right = mode == 2 ? a : b;
        const auto out = u.run (a, right);
        const char* const modes[3] { "Balance", "Stereo", "Mono" };
        between (std::string ("centre in ") + modes[mode] + (mode == 2 ? std::string (", ") + laws[law] : "") + ": output minus input, dBFS", std::max (apart (out.l, a), apart (out.r, right)), -400, -120);
    }
    u.set ("mode", 1).set ("pan", 100).settle();
    auto out = u.run (constant (64, 1.0), constant (64, 0.0));
    near ("Stereo +100, input left only: right, dB", db (out.r[63]), 0.0, 0.02);
    between ("  left, dB", db (out.l[63]), -400, -140);
    u.set ("pan", -100).settle();
    out = u.run (constant (64, 0.0), constant (64, 1.0));
    near ("Stereo -100, input right only: left, dB", db (out.l[63]), 0.0, 0.02);
    u.set ("mode", 0).set ("pan", 0).set ("level", -12.5).settle();
    near ("Level -12.5", db (u.run (constant (64, 1.0)).l[63]), -12.5, 0.01);
}

void speed()
{
    std::printf ("\nprocessor time at 48 kHz\n");
    const Signal a = noise (second, 0.3, 8), b = noise (second, 0.3, 9);
    for (const char* id : { "utility.gain", "utility.volume", "utility.pan" }) { Unit u (id); between (std::string (id) + ", % of a core", cpuPercent (u, a, b), 0, 2); }
}
} // namespace

int main()
{
    gain();
    volume();
    pan();
    speed();
    return finish();
}
