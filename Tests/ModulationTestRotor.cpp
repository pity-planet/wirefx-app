// The parts of the rotary cabinets: rotor, moving outlet, crossover and both amplifiers,
// against geometry, formulas and laboratory figures that do not come from their code.
#include "ModulationTestTools.h"

#include "../Source/dsp/effects/modulation/Rotor.h"
#include "../Source/dsp/effects/modulation/RotaryAmp.h"

using namespace modulationtest;
namespace parts = mr::modulation::parts;

namespace
{
constexpr double kRate = 48000.0, kSound = 343.0;

void rotor()
{
    std::printf ("--- rotor\n");
    for (auto [rise, fall] : { std::pair (1.2, 1.9), std::pair (6.5, 5.3), std::pair (0.2, 8.0) })
        for (double share : { 0.5, 1.0 })
        {
            parts::Rotor r;
            r.prepare (kRate); r.times (rise, fall, 6.0, share); r.reset (0.7);
            int n = 0; while (r.hz() < 0.7 + 0.9 * 6.0) { r.advance (6.7); ++n; }
            within (text ("time to 90 %% of a rise set to %.1f s, slip share %.1f", rise, share), n / kRate, rise, 1.0);
            for (int i = 0; i < 48000 * 60; ++i) r.advance (6.7);
            n = 0; while (r.hz() > 6.7 - 0.9 * 6.0) { r.advance (0.7); ++n; }
            within (text ("time to 90 %% of a fall set to %.1f s, slip share %.1f", fall, share), n / kRate, fall, 1.0);
        }
    parts::Rotor r;
    r.prepare (kRate); r.times (1.0, 1.0, 5.0, 0.5); r.reset (400.0 / 60.0, 0.25);
    double turned = 0.0, last = r.turns();
    for (int i = 0; i < 480000; ++i) { r.advance (400.0 / 60.0); double d = r.turns() - last; d -= std::floor (d + 0.5); turned += d; last = r.turns(); }
    near ("400 turns per minute: turns in 10 s", turned, 66.6667, 0.001);
}

// Distance from the microphone to an outlet or its mirror image, worked out with points.
struct Point { double x, y, z; };
double distance (Point a, Point b) { return std::sqrt ((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

void outlet()
{
    std::printf ("--- moving outlet\n");
    // The horn of the specification at 400 rpm: 0.15 m, 6.283 m/s at the mouth.
    parts::Radiator<1> alone;
    const std::array<parts::Mirror, 1> straight { { { 0.0, 0.0, 0.0, 1.0, 1.0, 1.0 } } };
    alone.prepare (kRate, parts::kHornOutlet, straight);
    alone.place (1.5, 0.0, 1.0); alone.reset (0.0);
    const double hz = 400.0 / 60.0;
    const int n = 48000;
    Signal y ((size_t) n);
    double worst = 0.0, longest = 0.0, shortest = 1.0;
    for (int i = 0; i < n; ++i)
    {
        double l = 0.0, r = 0.0;
        const double turns = hz * i / kRate;
        alone.process (std::sin (2.0 * kPi * 2000.0 * i / kRate), turns, l, r);
        y[(size_t) i] = (float) l;
        if (i < 480) continue;
        // The straight path as it was up to 8 samples ago.
        const double a = 2.0 * kPi * hz * (i - 8.0 * (i % 8 == 7 ? 1 : 0) - 0.0) / kRate;
        const double want = distance ({ 0.0, 1.5, 0.0 }, { 0.15 * std::sin (a), 0.15 * std::cos (a), 0.0 }) / kSound;
        const double got = alone.seconds (0);
        worst = std::max (worst, std::abs (got - want));
        longest = std::max (longest, got); shortest = std::min (shortest, got);
        if (l != r) worst = 1.0;                       // both microphones in one place
    }
    between ("path against geometry, worst error in microseconds", 1.0e6 * worst, 0.0, 4.0);
    near ("delay swing, ms to either side (specification 0.4373)", 500.0 * (longest - shortest), 0.4373, 0.001);
    const Track t = follow (y, kRate, 2000.0, 2, 24, 4800);
    double most = 0.0, least = 0.0, loud = 0.0, quiet = 1.0e9;
    for (size_t i = 1; i < t.v.size(); ++i)
    {
        const double ratio = 1.0 + std::arg (t.v[i] / t.v[i - 1]) / (2.0 * kPi * t.step * 2000.0), cents = 1200.0 * std::log2 (ratio);
        most = std::max (most, cents); least = std::min (least, cents);
        loud = std::max (loud, std::abs (t.v[i])); quiet = std::min (quiet, std::abs (t.v[i]));
    }
    within ("peak pitch deviation upwards, cents (specification 32.01)", most, 32.01, 5.0);
    within ("peak pitch deviation downwards, cents", -least, 32.01, 5.0);
    // Front against back: inverse distance, 0.4 for the level, 0.35 above a corner at 2.5 kHz. At
    // 1.5 m the room takes 0.5 (1 - 0.4 / 1.5) of the difference away.
    const auto turned = [] (double side, double back) { return back + (1.0 - back) * (0.5 + 0.5 * side * (1.0 - 0.5 * (1.0 - 0.4 / 1.5))); };
    const auto shelf = [] (double top) { const Complex j (0.0, 2000.0 / 2500.0); return std::abs ((1.0 + top * j) / (1.0 + j)); };
    near ("front against back at 2 kHz, dB", db (loud / quiet), db (1.65 / 1.35 * turned (1.0, 0.4) / turned (-1.0, 0.4) * shelf (turned (1.0, 0.35)) / shelf (turned (-1.0, 0.35))), 0.25);

    // The whole horn chamber: each path of the tall box as a delayed, weighted tone.
    const parts::Box& box = parts::kTallBox;
    parts::Radiator<5> horn;
    horn.prepare (kRate, parts::kHornOutlet, box.hornPaths());
    const double metres = 0.8, half = 60.0 * kPi / 180.0;
    horn.place (metres, 120.0, 1.0); horn.reset (0.3);
    std::vector<Complex> reference[2];
    Stereo out { Signal ((size_t) n), Signal ((size_t) n) };
    const double tone1 = 1500.0, speed = 6.0, w = 0.7366, d = 0.5207, high = 0.9144, ears = 0.6096;
    for (int i = 0; i < n; ++i)
    {
        double l = 0.0, r = 0.0;
        horn.process (std::sin (2.0 * kPi * tone1 * i / kRate), 0.3 + speed * i / kRate, l, r);
        out.l[(size_t) i] = (float) l; out.r[(size_t) i] = (float) r;
    }
    const Track heard[2] { follow (out.l, kRate, tone1, 2, 240, 4800), follow (out.r, kRate, tone1, 2, 240, 4800) };
    for (int m = 0; m < 2; ++m)
    {
        const Point ear { (m == 0 ? -1.0 : 1.0) * metres * std::sin (half), metres * std::cos (half), ears };
        double error = 0.0, size = 0.0; Complex cross = 0.0; double own = 0.0;
        std::vector<Complex> want;
        for (size_t k = 0; k < heard[m].v.size(); ++k)
        {
            const double a = 2.0 * kPi * (0.3 + speed * (heard[m].first + (double) k * heard[m].step)), s = std::sin (a), c = std::cos (a);
            // Mouth, back wall, left wall, right wall, floor: position and the way it faces.
            const Point at[5] { { 0.15 * s, 0.15 * c, high }, { 0.15 * s, -d - 0.15 * c, high }, { -w - 0.15 * s, 0.15 * c, high }, { w - 0.15 * s, 0.15 * c, high }, { 0.15 * s, 0.15 * c, -high } };
            const Point way[5] { { s, c, 0 }, { s, -c, 0 }, { -s, c, 0 }, { -s, c, 0 }, { s, c, 0 } };
            // Either microphone stands beyond the side wall next to it and does not see its inside.
            const double weight[5] { 1.0, 0.5, m == 0 ? 0.0 : 0.35, m == 0 ? 0.35 : 0.0, 0.35 };
            Complex sum = 0.0;
            for (int p = 0; p < 5; ++p)
            {
                const double far = distance (ear, at[p]), front = 0.5 + 0.5 * 0.75 * ((ear.x - at[p].x) * way[p].x + (ear.y - at[p].y) * way[p].y) / far; // 0.75: at 0.8 m
                const Complex j (0.0, tone1 / 2500.0);
                sum += weight[p] / far * (0.4 + 0.6 * front) * (1.0 + (0.35 + 0.65 * front) * j) / (1.0 + j) * std::polar (1.0, -2.0 * kPi * tone1 * far / kSound);
            }
            want.push_back (sum); cross += heard[m].v[k] * std::conj (sum); own += std::norm (sum);
        }
        // One level and one delay for the whole signal are free; what is left is error.
        const Complex scale = cross / own;
        for (size_t k = 0; k < want.size(); ++k) { error += std::norm (heard[m].v[k] - scale * want[k]); size += std::norm (heard[m].v[k]); }
        between (m == 0 ? "horn in the tall box, left: against a sum of five moving images, dB" : "the same, right, dB", 10.0 * std::log10 (error / size), -200.0, -32.0); // the rest: phase of the digital low-pass
    }
    between ("horn: average power over a turn against its input, dB", 10.0 * std::log10 ((std::pow (rms (out.l, 4800, 40000), 2.0) + std::pow (rms (out.r, 4800, 40000), 2.0)) / 1.0), -2.5, 2.5);

    // Earlier reflections in the lower box: the floor path on paper, against impulse responses at rest.
    double floorMs[2];
    for (int b = 0; b < 2; ++b)
    {
        const parts::Box& x = b == 0 ? parts::kTallBox : parts::kShortBox;
        const double z = x.horn - x.microphones, up = x.horn + x.microphones, near0 = std::sqrt (0.65 * 0.65 + z * z), there = std::sqrt (0.65 * 0.65 + up * up);
        parts::Radiator<5> r;
        r.prepare (kRate, parts::kHornOutlet, x.hornPaths()); r.place (0.8, 0.0, 1.0); r.reset (0.0);
        std::vector<double> h; for (int i = 0; i < 480; ++i) { double l = 0.0, q = 0.0; r.process (i == 0 ? 1.0 : 0.0, 0.0, l, q); h.push_back (std::abs (l)); }
        const int want = (int) std::lround ((there - near0) / kSound * kRate + 1.5);
        int at = want - 12; for (int i = want - 12; i <= want + 12; ++i) if (h[(size_t) i] > h[(size_t) at]) at = i;
        near (b == 0 ? "tall box: floor reflection after the direct sound, ms" : "short box: the same, ms", (at - 1.5) / 48.0, (there - near0) / kSound * 1000.0, 0.025);
        floorMs[b] = (at - 1.5) / 48.0;
    }
    between ("the short box answers earlier by, ms", floorMs[0] - floorMs[1], 0.3, 1.5);
}

void crossover()
{
    std::printf ("--- crossover\n");
    within ("woofer corner of 5.2 mH and 12.5 uF, Hz", parts::Crossover::corner (5.2e-3, 12.5e-6), 624.3, 0.1);
    within ("horn corner of 3.2 mH and 7.8 uF, Hz", parts::Crossover::corner (3.2e-3, 7.8e-6), 1007.0, 0.1);
    parts::Crossover x; x.prepare (kRate);
    double worst = 0.0;
    for (double hz : { 100.0, 400.0, 624.3, 1007.0, 2000.0, 6000.0 })
    {
        // 16 ohms behind a series coil and across a capacitor, and the other way round.
        const Complex s (0.0, 2.0 * kPi * hz), c1 = 1.0 / (s * 12.5e-6), c2 = 1.0 / (s * 7.8e-6), l1 = s * 5.2e-3, l2 = s * 3.2e-3;
        const Complex low = 16.0 * c1 / (16.0 + c1), high = 16.0 * l2 / (16.0 + l2);
        worst = std::max ({ worst, std::abs (db (x.low.magnitude (kRate, hz)) - db (std::abs (low / (low + l1)))), std::abs (db (x.high.magnitude (kRate, hz)) - db (std::abs (high / (high + c2)))) });
    }
    between ("both sections against the parts, worst dB up to 6 kHz", worst, 0.0, 1.0);
}

struct Harmonics { double level, second, third, fifth; };
Harmonics play (parts::RotaryAmp& a, double volts, double hz = 500.0)
{
    a.reset();
    Signal y (48000);
    for (int i = 0; i < 48000 + 48000; ++i) { const double v = a.run (volts * std::sin (2.0 * kPi * hz * i / 96000.0)); if (i >= 48000) y[(size_t) (i - 48000)] = (float) v; }
    const double first = std::abs (tone (y, 0, 48000, 96000.0, hz));
    return { first, db (std::abs (tone (y, 0, 48000, 96000.0, 2.0 * hz)) / first), db (std::abs (tone (y, 0, 48000, 96000.0, 3.0 * hz)) / first), db (std::abs (tone (y, 0, 48000, 96000.0, 5.0 * hz)) / first) };
}
// Input that gives the wanted output.
double inputFor (parts::RotaryAmp& a, double wanted)
{
    double lo = 0.0, hi = 20.0;
    for (int k = 0; k < 24; ++k) { const double m = 0.5 * (lo + hi); (play (a, m).level < wanted ? lo : hi) = m; }
    return 0.5 * (lo + hi);
}

void amplifiers()
{
    std::printf ("--- amplifiers\n");
    parts::RotaryAmp tall, low;
    tall.prepare (96000.0, false); low.prepare (96000.0, true);
    const auto gain = [] (parts::RotaryAmp& a, double hz) { return db (play (a, 0.01, hz).level / 0.01); };
    near ("tall: gain for a quiet 700 Hz, dB", gain (tall, 700.0), 0.0, 0.15);
    near ("short: gain for a quiet 700 Hz, dB", gain (low, 700.0), 0.0, 0.15);
    // Above the shelf the only filter left is the input network.
    double corner = 5000.0; while (gain (tall, corner) > gain (tall, 1000.0) - 3.01 && corner < 20000.0) corner *= 1.02;
    within ("tall: top roll-off, 3 dB down at, Hz (published 9300)", corner, 9300.0, 15.0);
    // The shelf without the coupling (7 Hz) and the output transformer (18 Hz).
    const auto coupled = [] (double hz) { return db (1.0 / std::abs (Complex (1.0, -7.0 / hz)) / std::abs (Complex (1.0, -18.0 / hz))); };
    near ("tall: lift at 20 Hz against 1 kHz, dB (published 3.5 below 60 Hz)", gain (tall, 20.0) - coupled (20.0) - gain (tall, 1000.0), 3.5, 0.6);
    near ("tall: half of the lift at 60 Hz, dB", gain (tall, 60.0) - coupled (60.0) - gain (tall, 1000.0), 1.75, 0.3);
    between ("short: brighter at 8 kHz than the tall one, dB", gain (low, 8000.0) - gain (tall, 8000.0), 1.0, 4.0);

    // The largest output both can give, and what they do 6 dB below it.
    double top[2]; int k = 0;
    for (auto* a : { &tall, &low }) { double m = 0.0; for (double v = 1.0; v < 8.0; v *= 1.15) m = std::max (m, play (*a, v).level); top[k++] = m; }
    between ("feedback squares the wave up: largest fundamental against the tall one, dB", db (top[1] / top[0]), 0.5, 2.5);
    const double wanted = 0.5 * std::min (top[0], top[1]);
    const double vt = inputFor (tall, wanted), vs = inputFor (low, wanted);
    const Harmonics ht = play (tall, vt), hs = play (low, vs);
    std::printf ("      6 dB below the top: tall %.3f V in, H2 %.1f, H3 %.1f, H5 %.1f dB; short %.3f V in, H2 %.1f, H3 %.1f, H5 %.1f dB\n", vt, ht.second, ht.third, ht.fifth, vs, hs.second, hs.third, hs.fifth);
    between ("third harmonic of the short one against the tall one there, dB", hs.third - ht.third, -30.0, -3.0);
    between ("tall: third harmonic far above the second at the limit, dB", play (tall, 4.0).third - play (tall, 4.0).second, 15.0, 400.0);
    // Feedback holds out longer and then gives way faster.
    const auto compression = [] (parts::RotaryAmp& a, double volts) { return db (play (a, volts).level / volts) - db (play (a, 0.01).level / 0.01); };
    between ("2.1 V in: gain lost by the tall one, dB", compression (tall, 2.1), -1.5, -0.35);
    between ("2.1 V in: gain lost by the short one against that, share", compression (low, 2.1) / compression (tall, 2.1), 0.1, 0.8);
    between ("3 V in: the short one gives way harder, fifth harmonic against the tall one, dB", play (low, 3.0).fifth - play (tall, 3.0).fifth, 3.0, 40.0);

    // The loop is solved, not approximated: the answer against bisection with the same open stage.
    {
        parts::RotaryAmp probe; probe.prepare (96000.0, true);
        double worst = 0.0;
        for (int i = 0; i < 96000; ++i) { probe.run (5.0 * std::sin (2.0 * kPi * 100.0 * i / 96000.0) + 3.0 * std::sin (2.0 * kPi * 2310.0 * i / 96000.0)); worst = std::max (worst, probe.miss()); }
        between ("short: remaining error of the loop under a heavy signal, V", worst, 0.0, 1.0e-4);
    }
    {
        // Solved beforehand against solved on the spot: the same tone, once with a trace of an overload left.
        parts::RotaryAmp calm, shaken; calm.prepare (96000.0, true); shaken.prepare (96000.0, true);
        double most = 0.0, grids = 0.0, worst = 0.0;
        for (int i = 0; i < 2000; ++i) shaken.run (4.0 * std::sin (2.0 * kPi * 1000.0 * i / 96000.0));
        for (int i = 0; i < 26000; ++i) shaken.run (0.0);
        for (int i = 0; i < 26000; ++i) calm.run (0.0);
        between ("short: trace of the overload that sends the other one through the solver, V", shaken.power().cold (0) + shaken.power().cold (1), 2.0e-5, 2.0e-3);
        for (int i = 0; i < 480; ++i)
        {
            const double x = 2.15 * std::sin (2.0 * kPi * 1000.0 * i / 96000.0), y = calm.run (x);
            worst = std::max (worst, std::abs (y - shaken.run (x))); most = std::max (most, std::abs (y));
            grids = std::max (grids, calm.power().cold (0) + calm.power().cold (1));
        }
        between ("short: table against solver up to 2.15 V, largest difference in V", worst, 1.0e-7, 4.0e-4);
        between ("short: no grid current there, shift in V", grids, 0.0, 1.0e-9);
    }
    // After an overload the coupling capacitors need 0.1 uF times 229k to forget it.
    for (int i = 0; i < 48000; ++i) tall.run (6.0 * std::sin (2.0 * kPi * 100.0 * i / 96000.0));
    const double before = tall.power().cold (0);
    for (int i = 0; i < (int) (0.0229 * 96000.0); ++i) tall.run (0.0);
    near ("blocking: left of the shift after 22.9 ms (published 22.0 and 22.9), share", tall.power().cold (0) / before, std::exp (-1.0), 0.02);
    between ("blocking: shift under a heavy signal, V", before, 3.0, 60.0);

    // Driver valve: 56k from 300 V, 6 V under the cathode, solved by hand with the plate curves.
    double plate = 150.0;
    for (int i = 0; i < 200; ++i) plate += 0.2 * (300.0 - 56.0e3 * (mr::modulation::kEcc82.at (-6.0, plate).amperes + plate / 220.0e3) - plate);
    between ("driver: plate of the ECC82 at rest, V", plate, 90.0, 220.0);
}
} // namespace

int main()
{
    rotor();
    outlet();
    crossover();
    amplifiers();
    return finish();
}
