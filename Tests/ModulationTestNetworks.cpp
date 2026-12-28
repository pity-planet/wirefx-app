// The linear networks of the modulation circuits against a separate nodal solver
// and against the figures of the specification.
#include "ModulationTestTools.h"

#include "../Source/dsp/effects/modulation/Networks.h"

using namespace modulationtest;
using mr::modulation::Net;
namespace nets = mr::modulation::networks;

namespace
{
constexpr double kRate = 96000.0;

double measured (Net& n, double hz, int output = 0, int input = 0, double other = 0.0)
{
    const int cycles = std::max (4, (int) (0.05 * hz)), count = (int) std::lround (cycles * kRate / hz), skip = (int) (0.3 * kRate);
    n.reset();
    Complex sum = 0.0; double weight = 0.0;
    double u[Net::kInputs] {};
    for (int i = 0; i < skip + count; ++i)
    {
        const double s = 1.0e-3 * std::sin (2.0 * kPi * hz * i / kRate);
        for (double& v : u) v = other * s;
        u[input] = s;
        n.processAll (u);
        if (i < skip) continue;
        const double w = 1.0 - std::cos (2.0 * kPi * (i - skip + 0.5) / count);
        sum += w * n.out (output) * std::polar (1.0, -2.0 * kPi * hz * i / kRate); weight += w;
    }
    return db (std::abs (sum) * 2.0 / weight / 1.0e-3);
}

// Largest difference over the band. The solver bends the top of the axis a little,
// so 10 kHz gets twice the tolerance.
void compare (const std::string& name, Net& n, const Nodal& theory, const std::string& node, double tolerance = 0.25, int output = 0, int input = 0)
{
    double worst = 0.0, at = 0.0;
    for (double f : { 30.0, 80.0, 250.0, 700.0, 1500.0, 3000.0, 5000.0, 7000.0, 10000.0 })
    {
        const double want = theory.gain (f, node);
        if (want < -60.0) continue;
        const double e = std::abs (measured (n, f, output, input) - want) * (f > 9000.0 ? 0.5 : 1.0);
        if (e > worst) { worst = e; at = f; }
    }
    between (name + text (", worst error in dB (at %.0f Hz)", at), worst, 0.0, tolerance);
}
template <typename Fn> Net made (Fn&& fn, double exact = 0.0)
{
    Net n; fn (n);
    if (! n.prepare (kRate, exact)) { std::printf ("FAIL  a network is singular\n"); ++failed; }
    return n;
}
std::string lowpass (const char* c1, const char* c2, const char* c3) // from a to e
{
    return std::string ("R a fa 10k\nC fa 0 ") + c1 + "\nR fa fb 10k\nC fb e " + c2 + "\nR fb fc 10k\nC fc 0 " + c3 + "\nF fc e\n";
}
// -3 dB and -6 dB points against 500 Hz, found by bisection on the running network.
double drop (Net& n, double decibels)
{
    const double top = measured (n, 200.0) - decibels;
    double lo = 500.0, hi = 40000.0;
    for (int i = 0; i < 18; ++i) { const double f = std::sqrt (lo * hi); (measured (n, f) > top ? lo : hi) = f; }
    return std::sqrt (lo * hi);
}
} // namespace

int main()
{
    // --- compact chorus -----------------------------------------------------------------
    {
        Net e = made (nets::compactEmphasis);
        compare ("compact: input and emphasis", e, Nodal ("V in\nC in a 47n\nR a b 1k\nR b 0 470k\nF b e\nC e c 1u\nR c m 47k\nC c d 6.8n\nR d m 10k\nR m p 47k\nC m p 100p\nO 0 m p"), "p");
        for (auto [f, want] : { std::pair (100.0, 0.2423), std::pair (1000.0, 7.676), std::pair (10000.0, 14.53) })
            near (text ("compact: emphasis at %.0f Hz, dB (specification)", f), measured (e, f), want, 0.25);
        Net a = made (nets::compactAntiAlias, 7000.0), r = made (nets::compactRecovery, 7000.0), m = made (nets::compactMixer);
        compare ("compact: first filter with its coupling", a, Nodal ("V p\nC p a 33n\nR a 0 100k\n" + lowpass ("3.3n", "8.2n", "470p")), "e");
        compare ("compact: second filter with its coupling", r, Nodal ("V p\nC p a 33n\nR a 0 330k\n" + lowpass ("3.3n", "8.2n", "470p")), "e");
        const char* mixer = "V dry\nV wet\nR dry m 47k\nC wet w 33n\nR w m 47k\nR m p 47k\nC m d 6.8n\nR d p 10k\nC m p 100p\nO 0 m p\nR p q 470\nC q o 1u\nR o 0 100k";
        compare ("compact: mixer, direct input", m, Nodal (mixer).drive ("wet", 0.0), "o", 0.25, 0, 0);
        compare ("compact: mixer, wet input", m, Nodal (mixer).drive ("dry", 0.0), "o", 0.25, 0, 1);
        for (double f : { 100.0, 1000.0, 10000.0 }) between (text ("compact: direct path at %.0f Hz, dB", f), measured (e, f) + measured (m, f), -0.75, 0.25);
        Net bare = made ([] (Net& n) { n.input ("a"); nets::followerLowpass (n, "a", "e", 10.0e3, 3.3e-9, 8.2e-9, 470.0e-12); n.output ("e"); }, 7000.0);
        within ("compact: filter -3 dB point, Hz", drop (bare, 3.0), 6808.0, 3.0);
        within ("compact: filter -6 dB point, Hz", drop (bare, 6.0), 8206.0, 3.0);
        for (auto [f, want] : { std::pair (1000.0, -0.09712), std::pair (3000.0, -0.3224), std::pair (5000.0, -1.638), std::pair (8000.0, -11.37) })
        {
            // Emphasis, both bare filters and mixer; the wet coupling is not part of the figure.
            const double coupling = db (std::abs (47.0e3 / (47.0e3 + 1.0 / Complex (0.0, 2.0 * kPi * f * 33.0e-9))));
            near (text ("compact: wet path at %.0f Hz, dB (specification)", f), measured (e, f) + 2.0 * measured (bare, f) + measured (m, f, 0, 1) - coupling, want, 0.5);
        }
    }
    // --- ensemble chorus -------------------------------------------------------------------
    {
        Net a = made (nets::ensembleAntiAlias, 6000.0), r = made (nets::ensembleRecovery, 6000.0);
        compare ("ensemble: emphasis and first filter", a, Nodal ("V p\nR p a 22k\nC p a 6.8n\nR a 0 10k\nR a b 10k\nC b e 4.7n\nR b c 10k\nC c 0 1n\nF c e\nC e i 100n\nR i 0 100k"), "i");
        compare ("ensemble: reconstruction filter", r, Nodal ("V p\nR p a 22k\nC a 0 4.7n\nR a b 6.8k\nC b e 1n\nR b c 15k\nC c e 1n\nR c d 15k\nC d 0 470p\nF d e"), "e");
        for (auto [f, want] : { std::pair (100.0, -10.07), std::pair (1000.0, -7.676), std::pair (5000.0, -1.466), std::pair (10000.0, -5.98) })
            near (text ("ensemble: emphasis and first filter at %.0f Hz (specification)", f), measured (a, f), want, 0.5);
        for (auto [f, want] : { std::pair (1000.0, -1.698), std::pair (3000.0, -7.158), std::pair (5000.0, -10.91), std::pair (10000.0, -17.84) })
            near (text ("ensemble: reconstruction filter at %.0f Hz (specification)", f), measured (r, f), want, 0.5);
        int link = 0;
        Net o = made ([&link] (Net& n) { link = nets::ensembleOutput (n); });
        const std::string jacks = "V p\nV e\nR p a 12k\nC a b 0.47u\nR b 0 1.5k\nR b direct 3.3k\nR direct 0 4.7k\nC e c 0.47u\nR c d 2.2k\nR d 0 100k\nR d wet 2.2k\nR wet 0 4.7k\n";
        compare ("ensemble: mono jack, direct", o, Nodal (jacks + "R direct wet 1").drive ("e", 0.0), "direct", 0.1, 0, 0);
        compare ("ensemble: mono jack, wet", o, Nodal (jacks + "R direct wet 1").drive ("p", 0.0), "direct", 0.1, 0, 1);
        o.set (link, 1.0e9);
        // 4 V from the preamp give 240 mV at the direct jack, 750 mV at the last follower
        // give 350 mV at the wet one (factory waveform chart).
        within ("ensemble: direct jack for 4 V, mV", 4000.0 * fromDb (measured (o, 440.0, 0, 0)), 240.0, 10.0);
        within ("ensemble: wet jack for 750 mV, mV", 750.0 * fromDb (measured (o, 440.0, 1, 1)), 350.0, 12.0);
        between ("ensemble: direct sound in the wet jack in stereo, dB", measured (o, 440.0, 1, 0), -200.0, -90.0);
    }
    // --- tone chorus ----------------------------------------------------------------------------
    {
        nets::TonePot pot {};
        Net t = made ([&pot] (Net& n) { pot = nets::toneStage (n); });
        const double want[3][4] { { -0.0139, 0.374, -1.99, -13.7 }, { -0.587, -2.33, -1.94, 1.32 }, { -1.15, -3.45, 2.88, 7.52 } };
        for (int k = 0; k < 3; ++k)
        {
            t.set (pot.treble, 100.0e3 * (1.0 - 0.5 * k) + 1.0); t.set (pot.bass, 100.0e3 * 0.5 * k + 1.0);
            int i = 0;
            for (double f : { 100.0, 500.0, 1000.0, 5000.0 }) near (text ("tone chorus: Tone %.0f at %.0f Hz, dB (specification)", 5.0 * k, f), measured (t, f), want[k][i++], 0.5);
        }
        Net r = made (nets::toneRecovery, 7000.0), m = made (nets::toneMixer), a = made (nets::toneAntiAlias, 7000.0), e = made (nets::toneEmphasis);
        compare ("tone chorus: input and emphasis", e, Nodal ("V in\nR in a 1k\nC a b 1u\nR b 0 470k\nF b e\nC e c 1u\nR c m 47k\nC c d 6.8n\nR d m 10k\nR m p 47k\nC m p 100p\nO 0 m p"), "p");
        compare ("tone chorus: first filter", a, Nodal ("V p\nC p a 33n\nR a 0 100k\n" + lowpass ("3.3n", "8.2n", "470p")), "e");
        compare ("tone chorus: second filter", r, Nodal ("V p\nC p a 22n\nR fa 0 1M\n" + lowpass ("4.7n", "8.2n", "470p")), "e");
        compare ("tone chorus: mixer, wet input", m, Nodal ("V dry\nV wet\nR dry m 47k\nC wet w 22n\nR w m 49k\nR m p 47k\nC m d 6.8n\nR d p 10k\nC m p 100p\nO 0 m p\nC p q 0.47u\nR q o 1k\nR o 0 100k").drive ("dry", 0.0), "o", 0.25, 0, 1);
    }
    // --- pitch vibrato -----------------------------------------------------------------------------
    {
        // The specification counts one of the two 15k resistors; the drawing has both.
        Net one = made ([] (Net& n) { nets::vibratoEmphasis (n, false); }), both = made ([] (Net& n) { nets::vibratoEmphasis (n); });
        for (auto [f, want] : { std::pair (100.0, 0.2767), std::pair (1000.0, 7.545), std::pair (10000.0, 12.19) })
            near (text ("vibrato: emphasis with one resistor at %.0f Hz (specification)", f), measured (one, f), want, 0.5);
        compare ("vibrato: input and emphasis as drawn", both, Nodal ("V in\nR in a 10k\nC a b 22n\nR b 0 1M\nF b e\nC e c 1u\nR c m 47k\nC c d 6.8n\nR d m 7.5k\nR m p 47k\nC m p 33p\nO 0 m p"), "p");
        Net r = made ([] (Net& n) { nets::vibratoRecovery (n, false); }, 9000.0), rr = made ([] (Net& n) { nets::vibratoRecovery (n); }, 9000.0);
        const std::string first = "V p\nC p a 47n\nR a 0 330k\n" + lowpass ("2.7n", "4.7n", "220p");
        // The figures leave out the coupling, which costs 0.5 dB against 2.7 nF.
        const double coupling = db (std::abs (Nodal (first).at (300.0, "a")));
        for (auto [f, want] : { std::pair (1000.0, -0.06208), std::pair (5000.0, -0.9865), std::pair (10000.0, -1.182) })
            near (text ("vibrato: both filters, one capacitor, at %.0f Hz (specification)", f), measured (r, f) - coupling, want, 0.5);
        compare ("vibrato: both filters as drawn", rr, Nodal (first + "R e g 10k\nC g o 3.9n\nR g h 10k\nC h 0 197p\nF h o"), "o");
        Net o = made (nets::vibratoOutput);
        compare ("vibrato: output stage", o, Nodal ("V wet\nC wet a 100n\nR a m 47k\nR m p 47k\nC m d 6.8n\nR d p 10k\nC m p 33p\nO 0 m p\nR p q 1k\nC q o 1u\nR o 0 100k"), "o");
    }
    // --- slate flanger ---------------------------------------------------------------------------------
    {
        Net e = made (nets::slateEmphasis), m = made (nets::slateMixer), r = made ([] (Net& n) { nets::slateRecovery (n, 1.0); }, 12000.0);
        for (auto [f, want] : { std::pair (100.0, 0.2184), std::pair (1000.0, 7.743), std::pair (10000.0, 19.93) })
            near (text ("slate: emphasis at %.0f Hz (specification)", f), measured (e, f), want, 0.25);
        for (double f : { 100.0, 1000.0, 10000.0 })
        {
            // Three couplings, 33n into 470k and twice 1u into 10k, are not part of the figure.
            const double coupling = 0.5 * db (1.0 / (1.0 + 10.2 * 10.2 / f / f)) + db (1.0 / (1.0 + 15.9 * 15.9 / f / f));
            near (text ("slate: direct path at %.0f Hz (specification)", f), measured (e, f) + measured (m, f, 0, 0) - coupling, -3.522, 0.25);
        }
        for (auto [f, want] : { std::pair (1000.0, 0.002016), std::pair (5000.0, -0.2673), std::pair (10000.0, -1.234) })
            near (text ("slate: both filters at %.0f Hz (specification)", f), measured (r, f), want, 0.5);
        nets::Pot pot {};
        Net l = made ([&pot] (Net& n) { pot = nets::slateLimiter (n); });
        l.set (pot.low, 50.0e3); l.set (pot.high, 1.0);
        // At a microvolt the diodes are nearly open, 2.52 nA at 45 mV: 9 megohms each way.
        const char* limiter = "V in\nV wet\nR in m 150k\nC wet h 100n\nR h w 1\nR w 0 50k\nC w x 15n\nR x m 120k\nO 0 m o\nR m o 100k\nC m o 100p\nR m d 27k\nR d o 8.985M\nR o s 1k\nC s 0 10n\nC s i 100n\nR i 0 100k";
        double worst = 0.0;
        for (int input = 0; input < 2; ++input) for (double f : { 60.0, 88.42, 1000.0, 7000.0 })
            worst = std::max (worst, std::abs (measured (l, f, 0, input) - Nodal (limiter).drive (input == 0 ? "wet" : "in", 0.0).gain (f, "i")));
        between ("slate: summing stage and regeneration, small signal, dB", worst, 0.0, 0.25);
        // Limiter: beyond the diodes the output is what 27k and one silicon diode allow.
        double u[2] { 0.0, 0.0 }, top = 0.0, current = 0.0;
        for (int i = 0; i < 9600; ++i) { u[0] = 6.0 * std::sin (2.0 * kPi * 200.0 * i / kRate); l.processAll (u); if (std::abs (l.out (1)) > top) { top = std::abs (l.out (1)); current = std::abs (u[0]) / 150.0e3; } }
        between ("slate: volts across the diodes at the peak", top - 27.0e3 * (current - top / 100.0e3), 0.40, 0.80);
        between ("slate: peak of a 6 V signal after the limiter, volts (4 without)", top, 1.0, 1.8);
    }
    // --- long-range flanger --------------------------------------------------------------------------------
    {
        Net e = made (nets::rangeEmphasis), m = made ([] (Net& n) { nets::rangeMixer (n); });
        for (auto [f, want] : { std::pair (100.0, 6.077), std::pair (1000.0, 9.396), std::pair (10000.0, 21.09) })
            near (text ("long range: emphasis at %.0f Hz (specification)", f), measured (e, f), want + (f < 200.0 ? db (1.0 / std::sqrt (1.0 + 15.9 * 15.9 / f / f)) : 0.0), 0.25);
        Net l = made (nets::rangeLimiter);
        for (auto [f, want] : { std::pair (100.0, -2.115), std::pair (1000.0, -5.251), std::pair (10000.0, -2.516) })
            near (text ("long range: direct path at %.0f Hz (specification)", f), measured (e, f) + measured (l, f, 0, 0) + measured (m, f, 0, 0), want, 0.5);
        int sw = 0;
        Net r = made ([&sw] (Net& n) { sw = nets::rangeRecovery (n); }, 4700.0);
        const std::string stage = "V in\nR in a 25k\nC a b 100n\nR b m 22k\nO 0 m r\nR m r 43k\nC m r 100p\nR r g 10k\nR g 0 1M\nR g s 10k\nR g t 10k\nO t s q\nR s q 30k\nR q x 22k\nC x o 1.5n\nR x y 68k\nC y 0 510p\nF y o\n";
        compare ("long range: wet path, Even", r, Nodal (stage + "R t 0 1"), "o", 0.3);
        const double even = measured (r, 300.0);
        r.set (sw, 1.0e9);
        compare ("long range: wet path, Odd", r, Nodal (stage + "R t 0 1000M"), "o", 0.3);
        near ("long range: Odd as loud as Even, dB", measured (r, 300.0), even, 0.15);
        // Natural frequency of the low-pass: a quarter turn behind the stage before it.
        const Nodal bare ("V q\nR q x 22k\nC x o 1.5n\nR x y 68k\nC y 0 510p\nF y o");
        within ("long range: phase of the low-pass at 4705 Hz, degrees", std::arg (bare.at (4705.0, "o")) * 180.0 / kPi, -90.0, 1.0);
        nets::Pot pot {};
        Net b = made ([&pot] (Net& n) { pot = nets::rangeEnhance (n, 8.3e3); });
        b.set (pot.low, 10.0e3); b.set (pot.high, 1.0);
        compare ("long range: feedback path", b, Nodal ("V in\nR in h 8.3k\nR h w 1\nR w 0 10k\nC w o 100n\nR o 0 68k"), "o", 0.1);
    }
    // --- glass and battery flanger ----------------------------------------------------------------------------
    {
        // The glass one after the drawing of the 1979 unit (EH-5150), with the loss of its delay chip.
        nets::GlassParts g {};
        Net e = made ([&g] (Net& n) { g = nets::glassPath (n, 20.0e3); });
        e.set (g.colour.low, 6.0e3); e.set (g.colour.high, 4.0e3);
        const char* glass = "V in\nV line\nC in a 27n\nR a m1 390k\nR m1 o1 390k\nO k m1 o1\nC o1 b 33n\nR b m2 100k\nR m2 i 100k\nC m2 i 56p\nR p2 0 100k\nR p2 c 240k\nC c i 500p\nO p2 m2 i\n"
                            "R line l 10k\nC l 0 4.0809n\nF l w\nR w m3 160k\nC i d 100n\nR d m3 160k\nR m3 q 100k\nR m3 e 68k\nC e q 1n\nC m3 q 180p\nO 0 m3 q\nC q t 33n\nR q t 68k\nR t s 20k\nR s k 4k\nR k 0 6k";
        compare ("glass: jack into the delay line, Color at 6", e, Nodal (glass).drive ("line", 0.0), "i", 0.25, 0, 0);
        compare ("glass: jack to jack, no delayed sound", e, Nodal (glass).drive ("line", 0.0), "q", 0.25, 1, 0);
        compare ("glass: delay line to the jack", e, Nodal (glass).drive ("in", 0.0), "q", 0.25, 1, 1);
        compare ("glass: delay line back into itself", e, Nodal (glass).drive ("in", 0.0), "i", 0.25, 0, 1);
        // The maker's test procedure: 0.5 V at 3 kHz is almost twice that at the delay chip.
        e.set (g.colour.low, 1.0); e.set (g.colour.high, 10.0e3);
        between ("glass: lift at 3 kHz into the delay chip (maker: almost x2)", fromDb (measured (e, 3000.0)), 1.7, 2.3);
        Net be = made (nets::batteryEmphasis);
        nets::BatteryMix p {};
        Net b = made ([&p] (Net& n) { p = nets::batteryMix (n, 5.1e3); });
        const char* thin = "V in\nV dry\nC in w 82n\nR w x 8.2k\nC dry d 22n\nR d x 13k\nR x y 510\nC y 0 47n\nR x 0 1M\nR w t 5.1k\nR t u 470\nC u 0 47n\nR t k 5k\nR k 0 5k\nC k plus 2.2n\nR plus 0 100k";
        compare ("battery: mix, wet input", b, Nodal (thin).drive ("dry", 0.0), "x", 0.25, 0, 0);
        compare ("battery: mix, direct input", b, Nodal (thin).drive ("in", 0.0), "x", 0.25, 0, 1);
        for (auto [f, want] : { std::pair (50.0, -24.44), std::pair (100.0, -18.96), std::pair (1000.0, -10.03), std::pair (10000.0, -8.499) })
        {
            const double given = Nodal ("V in\nC in a 22n\nR a x 13k\nR x s 510\nC s 0 47n\nR 0 x 8.2k").gain (f, "x"), here = Nodal (thin).drive ("in", 0.0).gain (f, "x");
            const double jack = db (std::abs (270.0e3 / (270.0e3 + 1.0 / Complex (0.0, 2.0 * kPi * f * 39.0e-9)))); // not part of the figure
            near (text ("battery: direct path at %.0f Hz (specification)", f), measured (be, f) - jack + measured (b, f, 0, 1) + given - here, want, 0.5);
        }
    }
    // --- paired chorus ---------------------------------------------------------------------------------------------
    {
        Net e = made (nets::pairedEmphasis), low = made (nets::pairedLowBand);
        for (auto [f, want] : { std::pair (100.0, -2.954), std::pair (1000.0, 2.399), std::pair (10000.0, 11.41) })
            near (text ("paired: emphasis at %.0f Hz (specification)", f), measured (e, f), want, 0.25);
        Net plain = made ([] (Net& n) { nets::pairedOutput (n, false, false); });
        for (auto [f, want] : { std::pair (100.0, -0.001654), std::pair (1000.0, -0.04553), std::pair (10000.0, -0.2441) })
            near (text ("paired: direct path without cross-feed at %.0f Hz (specification)", f), measured (e, f) + measured (plain, f, 0, 0), want, 0.25);
        Net bare = made ([] (Net& n) { n.input ("a"); nets::followerLowpass (n, "a", "e", 10.0e3, 470.0e-12, 1.8e-9, 220.0e-12); n.output ("e"); }, 22070.0);
        within ("paired: filter -3 dB point, Hz (specification)", drop (bare, 3.0), 22070.0, 3.0);
        Net f1 = made ([] (Net& n) { nets::pairedFilter (n, true); }, 9000.0);
        compare ("paired: reconstruction filter", f1, Nodal ("V p\nC p a 22n\nR a 0 340k\n" + lowpass ("470p", "1.8n", "220p")), "e");
        within ("paired: low band corner, Hz (specification)", [&low] { double lo = 30.0, hi = 400.0; const double top = measured (low, 5.0) - 3.01; for (int i = 0; i < 16; ++i) { const double f = std::sqrt (lo * hi); (measured (low, f) > top ? lo : hi) = f; } return std::sqrt (lo * hi); }(), 103.1, 10.0);
        const std::string stages = "V dryA\nV dryB\nV low\nV wetA\nV wetB\nR dryA mA 33k\nR dryB mB 33k\nR low mA 220k\nR low mB 220k\nC wetA a 18n\nR a mA 47k\nC wetB b 18n\nR b mB 47k\nC s t 18n\nR t mA 39k\nR s 0 1M\n"
            "R mA A 47k\nC mA dA 4.7n\nR dA A 10k\nC mA A 47p\nO 0 mA A\nR mB B 47k\nC mB dB 4.7n\nR dB B 10k\nC mB B 47p\nO 0 mB B\n"
            "C B x 3.3n\nR x mA 180k\nC x y 1.2n\nR y mA 33k\nC A u 3.3n\nR u mB 180k\nC u v 1.2n\nR v mB 33k\n";
        const auto only = [&stages] (const std::string& on, const char* sw) { Nodal n (stages + sw); for (const char* v : { "dryA", "dryB", "low", "wetA", "wetB" }) n.drive (v, on == v ? 1.0 : 0.0); return n; };
        int mono = 0;
        Net o = made ([&mono] (Net& n) { mono = nets::pairedOutput (n); });
        compare ("paired: own wet signal, stereo", o, only ("wetA", "R wetB s 1000M"), "A", 0.25, 0, 3);
        compare ("paired: other wet signal, stereo", o, only ("wetB", "R wetB s 1000M"), "A", 0.3, 0, 4);
        compare ("paired: direct sound, stereo", o, only ("dryA", "R wetB s 1000M"), "A", 0.25, 0, 0);
        compare ("paired: direct sound in the other output", o, only ("dryA", "R wetB s 1000M"), "B", 0.3, 1, 0);
        o.set (mono, 1.0);
        compare ("paired: other wet signal, mono", o, only ("wetB", "R wetB s 1"), "A", 0.25, 0, 4);
        within ("paired: own wet high-pass, Hz (18n with 47k)", 1.0 / (2.0 * kPi * 47.0e3 * 18.0e-9), 188.1, 1.0);
    }
    // --- phasers and tremolos -------------------------------------------------------------------------------------------
    {
        nets::ColourSwitch sw {};
        Net i = made ([&sw] (Net& n) { sw = nets::currentInput (n); });
        const std::string node = "V in\nV last\nR in a 100k\nR last d 3.3k\nR d 0 4.7k\nR d f 27k\nC f g 100n\nR g a 270k\nC a b 6.8n\nR b 0 470k\n";
        compare ("current phaser: input, Color off", i, Nodal (node + "R g 0 1").drive ("last", 0.0), "b", 0.1, 0, 0);
        i.set (sw.through, 1.0); i.set (sw.ground, 1.0e9);
        compare ("current phaser: input, Color on", i, Nodal (node + "R g a 1").drive ("last", 0.0), "b", 0.1, 0, 0);
        compare ("current phaser: feedback, Color on", i, Nodal (node + "R g a 1").drive ("in", 0.0), "b", 0.1, 0, 1);

        Net h = made (nets::valveHighPath); int ground = 0; Net l = made ([&ground] (Net& n) { ground = nets::valveLowPath (n); }), ladder = made (nets::valveLadder);
        l.set (ground, 1.0e9);
        // The figures of the specification end at the filters; the grid circuit behind them
        // takes another 0.6 to 1.9 dB, and both are compared.
        const std::string grid = "V mod\nC h g 100n\nR g j 470k\nR j 0 1M\nC mod j 100n\n";
        const std::string highPath = "V plate\nC plate a 500p\nR a h 68k\nR h 0 330k\nC h 0 100p\nR h 0 180k\nC h 0 200p\n", lowPath = "V plate\nC plate a 2n\nR a h 68k\nR h 0 330k\nC h 0 500p\nR h 0 180k\nC h 0 750p\n";
        const Nodal highAlone (highPath), lowAlone (lowPath);
        Nodal highFull (highPath + grid), lowFull (lowPath + grid);
        highFull.drive ("mod", 0.0); lowFull.drive ("mod", 0.0);
        compare ("valve: high path to the grid", h, highFull, "g", 0.25, 0, 0);
        compare ("valve: low path to the grid", l, lowFull, "g", 0.25, 0, 0);
        for (auto [f, want] : { std::pair (200.0, -22.81), std::pair (1000.0, -10.63), std::pair (5000.0, -6.792) }) near (text ("valve: high path at %.0f Hz (specification)", f), measured (h, f, 1) + highAlone.gain (f, "h") - highFull.gain (f, "h"), want, 0.5);
        for (auto [f, want] : { std::pair (200.0, -12.0), std::pair (1000.0, -6.903), std::pair (5000.0, -10.53) }) near (text ("valve: low path at %.0f Hz (specification)", f), measured (l, f, 1) + lowAlone.gain (f, "h") - lowFull.gain (f, "h"), want, 0.5);
        near ("valve: phase between the paths at 1 kHz, degrees (specification)", std::arg (highAlone.at (1000.0, "h") / lowAlone.at (1000.0, "h")) * 180.0 / kPi, 46.16, 2.3);
        const std::string sections = "R q n9 1M\nC q n1 5n\nR n1 0 1M\nC n1 n2 5n\nR n2 0 1M\nC n2 n3 5n\nR n3 0 1M\nC n3 n4 5n\nR n4 0 1M\nC n4 n5 5n\nR n5 0 500k";
        compare ("valve: thump filter behind 12k", ladder, Nodal ("V in\nR in q 12k\n" + sections), "n5");
        Nodal alone ("V q\n" + sections);
        for (auto [f, want] : { std::pair (8.0, -70.98), std::pair (50.0, -25.34), std::pair (100.0, -16.26), std::pair (1000.0, -1.123) })
        {
            const double here = Nodal ("V in\nR in q 12k\n" + sections).gain (f, "n5");
            near (text ("valve: thump filter at %.0f Hz (specification)", f), measured (ladder, f) + alone.gain (f, "n5") - here, want, 0.5);
        }
        l.set (ground, 1.0);
        between ("valve: low path in Tremolo at 1 kHz, dB", measured (l, 1000.0, 1), -60.0, -25.0);

        Net s = made (nets::squareOutput);
        const double top = measured (s, 5000.0) - 3.01;
        double lo = 20.0, hi = 400.0; for (int k = 0; k < 16; ++k) { const double f = std::sqrt (lo * hi); (measured (s, f) < top ? lo : hi) = f; }
        within ("square tremolo: bass -3 dB point, Hz (specification)", std::sqrt (lo * hi), 82.98, 10.0);

        nets::TowerMix parts {};
        Net w = made ([&parts] (Net& n) { parts = nets::towerOutput (n); }), sum = made (nets::towerSum);
        const char* tower = "V in\nV dry\nC in a 0.47u\nR a k 5k\nR k 0 5k\nR k p 6.2k\nR p 0 4.7k\nC p 0 3.3n\nR a m 4.7k\nR m z 4.7k\nC m z 1n\nO 0 m z\nC z y 0.15u\nR y o 12k\nR dry o 12k\nC o 0 470p";
        compare ("two tower: wet to the mix", w, Nodal (tower).drive ("dry", 0.0), "o", 0.25, 0, 0);
        compare ("two tower: feedback path", w, Nodal (tower).drive ("dry", 0.0), "p", 0.25, 1, 0);
        compare ("two tower: summing stage", sum, Nodal ("V in\nV plus\nR in m 4.7k\nR m o 4.7k\nC m o 1n\nO plus m o").drive ("in", 0.0), "o", 0.25, 0, 1);
    }
    return finish();
}
