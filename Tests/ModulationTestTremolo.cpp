// The three tremolo circuits: operating points, oscillator speeds, depth and shape
// of the pulse, against the specification, hand calculations and the core's solver.
#include "ModulationTestTools.h"

#include "../Source/dsp/core/Circuit.h"
#include "../Source/dsp/effects/modulation/Neon.h"
#include "../Source/dsp/effects/modulation/Valve.h"

using namespace modulationtest;
namespace mod = mr::modulation;

namespace
{
constexpr double kRate = 48000.0;

// Gain over time, one value per millisecond, from a tone that is long gone up.
std::vector<double> gains (Unit& u, double hz, double seconds, double from = 1.0, int cycles = 2, bool right = false, double amp = 0.003)
{
    u.settle();
    const Stereo out = u.run (sine ((int) ((from + seconds) * kRate), kRate, hz, amp));
    const Track t = follow (right ? out.r : out.l, kRate, hz, cycles, 48, (int) (from * kRate));
    std::vector<double> g;
    for (const auto& v : t.v) g.push_back (std::abs (v) / amp);
    return g;
}
double low (const std::vector<double>& v) { return *std::min_element (v.begin(), v.end()); }
double high (const std::vector<double>& v) { return *std::max_element (v.begin(), v.end()); }
double mean (const std::vector<double>& v) { double s = 0.0; for (double x : v) s += x / (double) v.size(); return s; }

void neon()
{
    std::printf ("--- neon tremolo\n");
    const mod::NeonCycle& c = mod::neonCycle();
    const auto middle = [&c] (double mod::NeonCycle::Volts::* v) { return 0.5 * (c.volts[0].*v + c.volts[1].*v); };
    within ("oscillator plate, V (schematic)", middle (&mod::NeonCycle::Volts::plate), 270.0, 20.0);
    within ("oscillator cathode, V (schematic)", middle (&mod::NeonCycle::Volts::cathode), 2.1, 20.0);
    within ("lamp driver plate, V (schematic)", middle (&mod::NeonCycle::Volts::driverPlate), 345.0, 20.0);
    within ("lamp driver cathode, V (schematic)", middle (&mod::NeonCycle::Volts::driverCathode), 17.0, 20.0);
    // The solved valve oscillator runs a little faster than the phase of its ladder alone.
    within ("solved oscillator, slow end, Hz against the ladder's 3.10", c.hertz[0], 3.10, 25.0);
    within ("solved oscillator, fast end, Hz against the ladder's 10.99", c.hertz[1], 10.99, 10.0);
    for (int e = 0; e < 2; ++e)
    {
        int lit = 0; const double top = *std::max_element (c.milliamps[(size_t) e].begin(), c.milliamps[(size_t) e].end());
        for (double v : c.milliamps[(size_t) e]) lit += v > 0.05 * top;
        between (e == 0 ? "lamp lit for a part of the slow cycle, percent" : "lamp lit for a part of the fast cycle, percent", 100.0 * lit / 257.0, 15.0, 45.0);
    }

    Unit u ("neon-tremolo");
    for (auto [knob, want] : { std::pair (0.0, 3.10), std::pair (10.0, 10.99) })
    {
        u.set ("speed", knob);
        within (text ("oscillator at Speed %.0f, Hz (specification)", knob), swing (gains (u, 1000.0, 3.0), 0.001).hz, want, 1.0);
    }
    // INTENSITY across the signal, 38k ahead of it, the cell at 2.5k in full light.
    const auto node = [] (double cell) { const double z = 50.0e3 * cell / (50.0e3 + cell); return z / (38.0e3 + z); };
    for (auto [cell, want] : { std::pair (1.0e3, 27.06), std::pair (5.0e3, 14.5), std::pair (20.0e3, 6.341) }) near (text ("network: depth with the cell at %.0fk, dB (specification)", cell / 1000.0), db (node (1.0e7) / node (cell)), want, 0.05);
    u.set ("speed", 10).set ("intensity", 10);
    const auto g = gains (u, 1000.0, 2.0);
    near ("depth at full Intensity and speed, dB against the network at 2.5k", db (high (g) / low (g)), db (node (6.0e5) / node (2.5e3)), 2.0);
    const auto bass = gains (u, 200.0, 2.0, 1.0, 1), treble = gains (u, 5000.0, 2.0, 1.0, 5);
    near ("same depth at 5 kHz as at 1 kHz, dB", db (high (treble) / low (treble)) - db (high (g) / low (g)), 0.0, 0.5);
    near ("same average at 200 Hz as at 5 kHz, dB", db (mean (bass) / mean (treble)), 0.0, 0.2);
    // Fast attack, slow return.
    u.set ("speed", 0);
    const auto s = gains (u, 2000.0, 1.5);
    const double lo = low (s), hi = high (s), a = lo + 0.2 * (hi - lo), b = lo + 0.8 * (hi - lo);
    size_t bottom = 0; for (size_t i = 200; i < s.size() - 400; ++i) if (s[i] < s[bottom] || bottom == 0) bottom = i;
    size_t p = bottom, q = bottom, down = 0, up = 0;
    while (p > 0 && s[p] < b) { if (s[p] < a) down = p; --p; }
    while (q + 1 < s.size() && s[q] < b) { if (s[q] < a) up = q; ++q; }
    between ("fall and return of the volume, ratio of their times", (double) (q - up) / (double) (down - p), 1.5, 20.0);
    u.set ("intensity", 10);
    const double full = mean (gains (u, 1000.0, 2.0));
    u.set ("intensity", 0);
    const double none = mean (gains (u, 1000.0, 2.0));
    between ("Intensity lowers the average level, dB", db (full / none), -12.0, -1.0);
    between ("Intensity at 0: remaining tremolo, dB", db (high (gains (u, 1000.0, 1.0)) / low (gains (u, 1000.0, 1.0))), 0.0, 0.1);
    u.set ("intensity", 10).set ("follow", 100).set ("speed", 3);
    const double quiet = swing (gains (u, 1000.0, 2.0, 1.0, 2, false, 0.001), 0.001).hz, loud = swing (gains (u, 1000.0, 2.0, 1.0, 2, false, 0.5), 0.001).hz;
    between ("Follow: a loud note runs faster, ratio", loud / quiet, 2.0, 3.1);
}

void valve()
{
    std::printf ("--- valve bias tremolo\n");
    // ECC82 at 250 V and -8.5 V: 10.5 mA, 2.2 mA/V and 7.7k in every data sheet.
    const auto p = mod::kEcc82.at (-8.5, 250.0);
    within ("ECC82: plate current at 250 V, -8.5 V, mA", 1000.0 * p.amperes, 10.5, 20.0);
    within ("ECC82: transconductance there, mA/V", 1000.0 * p.perGrid, 2.2, 20.0);
    within ("ECC82: plate resistance there, kilohms", 0.001 / p.perPlate, 7.7, 20.0);
    double worst = 0.0;
    for (double grid : { -12.0, -4.0, -0.5 }) for (double plate : { 40.0, 120.0, 250.0 })
    {
        const auto c = mod::kEcc82.at (grid, plate);
        const double dg = (mod::kEcc82.at (grid + 1e-4, plate).amperes - mod::kEcc82.at (grid - 1e-4, plate).amperes) / 2e-4, dp = (mod::kEcc82.at (grid, plate + 1e-3).amperes - mod::kEcc82.at (grid, plate - 1e-3).amperes) / 2e-3;
        worst = std::max ({ worst, std::abs (dg - c.perGrid) / std::max (1e-7, std::abs (dg)), std::abs (dp - c.perPlate) / std::max (1e-7, std::abs (dp)) });
    }
    between ("ECC82: slopes against differences, relative error", worst, 0.0, 1.0e-4);

    mod::Modulator m; m.prepare (96000.0);
    between ("modulator plate, V (80 on the drawing, 71 on a rebuild, 15 %)", m.plate(), 71.0 * 0.85, 80.0 * 1.15);
    between ("modulator cathode, V (3.9 on the drawing, 3.2 on a rebuild, 15 %)", m.cathode(), 3.2 * 0.85, 3.9 * 1.15);
    // The same stage in the core's general solver.
    {
        mr::circuit::Circuit c;
        c.input ("a"); c.input ("b");
        c.supply ("v", "0", 210.0);
        c.R ("v", "q", 12.0e3); c.R ("q", "j", 47.0e3); c.C ("q", "j", 33.0e-9);
        c.R ("j", "pa", 10.0e3); c.R ("j", "pb", 10.0e3); c.R ("k", "0", 1.5e3);
        mr::circuit::TriodeModel t; t.mu = 21.5; t.ex = 1.3; t.kg1 = 1180.0; t.kp = 84.0; t.kvb = 300.0; t.gridG = 1.0e-12;
        c.triode ("pa", "a", "k", t); c.triode ("pb", "b", "k", t);
        c.output ("q");
        yes ("modulator in the core's solver: bias found", c.prepare (96000.0));
        const double none[2] { 0.0, 0.0 }; c.processMulti (none);
        const double rest = c.out (0);
        double error = 0.0, size = 0.0;
        for (int i = 0; i < 96000; ++i)
        {
            const double s = i / 96000.0, sweep = 3.0 * std::sin (2.0 * kPi * 7.0 * s), x = 1.2 * std::sin (2.0 * kPi * 440.0 * s) + 0.4 * std::sin (2.0 * kPi * 3100.0 * s);
            const double u[2] { sweep + x, -sweep + 0.5 * x };
            c.processMulti (u);
            const double y = m.run (u[0], u[1]);
            if (i < 9600) continue;
            error = std::max (error, std::abs (y - (c.out (0) - rest))); size = std::max (size, std::abs (y));
        }
        between ("modulator against the core's solver, largest difference, dB", db (error / size), -300.0, -50.0);
        between ("core's solver: failures", (double) c.stats().failures, 0.0, 0.0);
    }

    Unit u ("valve-bias-tremolo");
    u.set ("intensity", 10);
    for (double hz : { 3.0, 7.17, 12.0 }) { u.set ("speed", hz); within (text ("oscillator at %.2f, Hz", hz), swing (gains (u, 1000.0, 3.0), 0.001).hz, hz, 1.0); }
    u.set ("speed", 7.17);
    const auto deep = gains (u, 1000.0, 2.0);
    between ("Tremolo at full Intensity, dB between loud and soft", db (high (deep) / low (deep)), 10.0, 60.0);
    u.set ("intensity", 0);
    const auto still = gains (u, 1000.0, 1.0);
    between ("Intensity at 0, dB between loud and soft", db (high (still) / low (still)), 0.0, 0.05);
    // Both filter paths return to the splitter's tail, which carries the signal upside
    // down at the same size; the ladder then takes the bass away.
    const std::string grid = "C h g 100n\nR g j 470k\nR j 0 1M\nC 0 j 100n\n";
    Nodal highPath ("V plate\nV tail\nC plate a 500p\nR a h 68k\nR h tail 330k\nC h tail 100p\nR h 0 180k\nC h 0 200p\n" + grid), lowPath ("V plate\nV tail\nC plate a 2n\nR a h 68k\nR h tail 330k\nC h tail 500p\nR h 0 180k\nC h 0 750p\n" + grid);
    highPath.drive ("tail", -1.0); lowPath.drive ("tail", -1.0);
    const Nodal ladder ("V in\nR in q 12k\nC q n1 5n\nR n1 0 1M\nC n1 n2 5n\nR n2 0 1M\nC n2 n3 5n\nR n3 0 1M\nC n3 n4 5n\nR n4 0 1M\nC n4 n5 5n\nR n5 0 500k");
    const auto level = [&u] (double f) { return db (std::abs (response (u, f, 0.003, 0.5))); };
    const double top = level (5000.0);
    for (double f : { 200.0, 500.0, 1500.0 })
        near (text ("Tremolo: %.0f Hz against 5 kHz, dB, high path and ladder", f), level (f) - top, highPath.gain (f, "g") + ladder.gain (f, "n5") - highPath.gain (5000.0, "g") - ladder.gain (5000.0, "n5"), f < 300.0 ? 2.5 : 1.0); // at 200 Hz the 33 nF in the plate load and the grounded path count as well
    // VIBRATO: phase moves, volume much less.
    u.set ("mode", 1).set ("intensity", 10).settle();
    const Track t = follow (u.run (sine (48000 * 3, kRate, 1000.0, 0.003)).l, kRate, 1000.0, 3, 48, 48000);
    double least = 10.0, most = -10.0, soft = 1.0e9, loud = 0.0;
    const double reference = std::arg (t.v[0]);
    for (const auto& v : t.v) { const double a = std::arg (v * std::polar (1.0, -reference)); least = std::min (least, a); most = std::max (most, a); soft = std::min (soft, std::abs (v)); loud = std::max (loud, std::abs (v)); }
    // It can move from one path to the other and no further.
    const double apart = std::abs (std::arg (highPath.at (1000.0, "g") / lowPath.at (1000.0, "g"))) * 180.0 / kPi;
    between (text ("Vibrato: phase sweep at 1 kHz, degrees (paths are %.0f apart)", apart), (most - least) * 180.0 / kPi, 0.4 * apart, apart + 3.0);
    between ("Vibrato: volume moves less than in Tremolo, dB", db (loud / soft), 0.0, 0.7 * db (high (deep) / low (deep)));
    Unit q ("valve-bias-tremolo");
    q.settle();
    const Stereo idle = q.run (Signal (96000));
    between ("leak of the oscillator at the output, dBFS", db (rms (idle.l, 48000, 48000)), -200.0, -68.0);
}

void square()
{
    std::printf ("--- square tremolo\n");
    Unit u ("square-tremolo");
    u.set ("depth", 10).set ("wave", 0).set ("level", 0);
    for (auto [knob, want] : { std::pair (0.0, 0.996), std::pair (10.0, 12.7) })
    {
        u.set ("rate", knob);
        within (text ("oscillator at Rate %.0f, Hz (specification)", knob), swing (gains (u, 1000.0, 5.0), 0.001).hz, want, 1.0);
    }
    // Triangle of 3.9 V x 33 / 47, times 10 / 12 (Wave 0) or 110 / 12 and clipped at 3.9 V;
    // the control voltage is 0.46 - 0.15 of it against 1 V.
    u.set ("rate", 0);
    const auto soft = gains (u, 1000.0, 3.0);
    const double tri = 3.9 * 33.0 / 47.0 * 10.0 / 12.0;
    near ("Wave 0: loud against soft, dB", db (high (soft) / low (soft)), db ((0.46 + 0.15 * tri) / (0.46 - 0.15 * tri)), 1.2);
    double above = 0.0; const double half = 0.5 * (high (soft) + low (soft));
    for (double v : soft) above += std::abs (v - half) > 0.7 * (high (soft) - half);
    between ("Wave 0: share of the time near an end, percent (triangle: 30)", 100.0 * above / (double) soft.size(), 22.0, 36.0);
    u.set ("wave", 10);
    const auto hard = gains (u, 1000.0, 3.0);
    between ("Wave 10: goes silent, dB", db (low (hard) / high (hard)), -400.0, -50.0);
    above = 0.0; const double h2 = 0.5 * (high (hard) + low (hard));
    for (double v : hard) above += std::abs (v - h2) > 0.7 * (high (hard) - h2);
    between ("Wave 10: share of the time near an end, percent (square: 100)", 100.0 * above / (double) hard.size(), 85.0, 100.0);
    // 100k and 0.1 uF with 1M beside them: 2.2 x 9.1 ms from 10 to 90 % of a step. At full
    // speed the square's own flanks take 6 ms.
    u.set ("rate", 10);
    const auto steep = gains (u, 4000.0, 1.0, 1.0, 4);
    size_t i = 0; while (i + 1 < steep.size() && ! (steep[i] < 0.1 * high (steep) && steep[i + 1] >= 0.1 * high (steep))) ++i;
    size_t j = i; while (j < steep.size() && steep[j] < 0.9 * high (steep)) ++j;
    between ("Wave 10: rise from 10 to 90 percent, ms", (double) (j - i), 14.0, 30.0);
    u.set ("depth", 0);
    const auto level = [&u] (double f) { return db (std::abs (response (u, f, 0.003))); };
    double lo = 40.0, hi = 200.0; const double top = level (5000.0) - 3.01;
    for (int k = 0; k < 14; ++k) { const double f = std::sqrt (lo * hi); (level (f) < top ? lo : hi) = f; }
    within ("bass -3 dB point, Hz (specification)", std::sqrt (lo * hi), 82.98, 5.0);
    u.set ("depth", 10).set ("wave", 0).set ("rate", 3).set ("phase", 180);
    const auto l = gains (u, 1000.0, 2.0, 1.0, 2, false), r = gains (u, 1000.0, 2.0, 1.0, 2, true);
    double cross = 0.0, el = 0.0, er = 0.0; const double ml = mean (l), mr = mean (r);
    for (size_t k = 0; k < l.size(); ++k) { cross += (l[k] - ml) * (r[k] - mr); el += std::pow (l[k] - ml, 2.0); er += std::pow (r[k] - mr, 2.0); }
    between ("Stereo Phase at 180: left and right move against each other", cross / std::sqrt (el * er), -1.001, -0.97);
    u.set ("phase", 0).set ("range", 1);
    for (auto [knob, want] : { std::pair (3.0, 0.4901), std::pair (10.0, 20.0) }) { u.set ("rate", knob); within (text ("Wide: oscillator at Rate %.0f, Hz", knob), swing (gains (u, 2000.0, 6.0), 0.001).hz, want, 1.0); }
}
} // namespace

int main()
{
    neon(); valve(); square();
    return finish();
}
