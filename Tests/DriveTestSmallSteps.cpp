// What the second third of the blocks added to the circuit solver: transistors that never
// saturate (QB for Darlingtons, QC, QN), followers with a lag of their own (UF), and steps
// that are taken again in small ones where a device bends.
#include "DriveTestTools.h"

using namespace drivetest;
using drive::Net;

namespace
{
struct Rig
{
    Net net;
    Net::State state;
    double fs;
    Rig (const std::string& text, double rate, double bend = 0.0, int parts = 8, bool whole = false) : fs (rate)
    {
        net.fineSteps (bend, parts);
        if (! net.compile (text, {}, whole) || ! net.prepare (rate, state)) { std::printf ("FAIL  %s\n", net.error().c_str()); std::exit (1); }
    }
    std::vector<double> run (const std::function<double (double)>& input, double seconds)
    {
        net.settle (state);
        std::vector<double> y ((size_t) (seconds * fs));
        for (size_t i = 0; i < y.size(); ++i) y[i] = net.process (state, input ((double) i / fs));
        return y;
    }
    Cx gain (double hz, double volts = 1.0e-3)
    {
        const auto y = run ([&] (double t) { return volts * std::sin (2.0 * kPi * hz * t); }, 30.0 / hz);
        const auto n = (size_t) std::lround (10.0 * fs / hz);
        Cx out = 0.0;
        for (size_t i = y.size() - n; i < y.size(); ++i) out += y[i] * std::polar (1.0, -2.0 * kPi * hz * (double) i / fs);
        return out / ((double) n * 0.5 * volts) * Cx (0.0, 1.0);
    }
};

double apartDb (const std::vector<double>& a, const std::vector<double>& b, size_t from)
{
    double off = 0.0, sum = 0.0, mean = 0.0;
    for (size_t i = from; i < b.size(); ++i) mean += b[i] / (double) (b.size() - from);
    for (size_t i = from; i < b.size(); ++i) { off += (a[i] - b[i]) * (a[i] - b[i]); sum += (b[i] - mean) * (b[i] - mean); }
    return 10.0 * std::log10 (off / sum + 1.0e-30);
}
// Loudest line below `top` that is no harmonic, against the first one. A whole number of
// periods goes into the run, so every harmonic and every folded one has a bin of its own.
double foldedDb (const std::vector<double>& y, int periods, double fs, double top)
{
    const size_t n = y.size() / 2, from = y.size() - n;
    const auto bin = [&] (int k) { Cx c = 0.0; for (size_t i = 0; i < n; ++i) c += y[from + i] * std::polar (1.0, -2.0 * kPi * (double) (((long long) k * (long long) i) % (long long) n) / (double) n); return std::abs (c); };
    double worst = 0.0;
    for (int k = 1; k * fs / (double) n < top; ++k) if (k % periods != 0) worst = std::max (worst, bin (k));
    return db (worst / bin (periods));
}
} // namespace

int main()
{
    const auto strum = [] (double t) { return 1.5 * std::sin (2.0 * kPi * 330.0 * t) + 0.5 * std::sin (2.0 * kPi * 1870.0 * t); };

    section ("Transistors that never saturate, against the complete law");
    {
        const auto compare = [&] (const char* what, const std::string& text)
        {
            Rig quick (text, 384000.0), whole (text, 384000.0, 0.0, 8, true);
            const auto a = quick.run (strum, 0.03), b = whole.run (strum, 0.03);
            within (std::string (what) + ", dB", apartDb (a, b, 4000), -300.0, -75.0);
        };
        compare ("QB, Darlington follower", "V V1 va 0 9; IN in; C C1 in b 10n; R R1 va b 1M; R R2 b 0 1M; QB Q1 va b e 2N5306; R R3 e 0 4.7k; OUT e");
        compare ("QN, stage with both resistors", "V V1 va 0 9; IN in; C C1 in b 1u; R R1 va b 220k; R R2 b 0 100k; QN Q1 c b e 2N3904; R R3 va c 1k; R R4 e 0 2.2k; OUT c");
        compare ("QN, pnp", "V V1 va 0 9; IN in; C C1 in b 1u; R R1 va b 100k; R R2 b 0 220k; QN Q1 c b e 2N5087; R R3 c 0 1k; R R4 va e 2.2k; OUT c");
        compare ("QN, Darlington", "V V1 va 0 9; IN in; C C1 in b 1u; R R1 va b 1M; R R2 b 0 470k; QN Q1 c b e 2N5306; R R3 va c 1k; R R4 e 0 2.2k; OUT c");
        compare ("QC, follower on a filtered supply", "V V1 va 0 9; R R0 va vf 820; C C0 vf 0 47u; IN in; C C1 in b 1u; R R1 vf b 220k; R R2 b 0 100k; QC Q1 vf b e 2N3392; R R3 e 0 4.7k; R R4 vf m 10k; R R5 m 0 10k; R R6 m out 10k; R R7 e out 47k; OUT out");
        Rig q ("V V1 va 0 9; R R0 va vf 820; C C0 vf 0 47u; IN in; R R9 in b 1M; R R1 vf b 220k; R R2 b 0 100k; QC Q1 vf b e 2N3392; R R3 e 0 4.7k; OUT e", 384000.0);
        const double volts = q.net.voltage (q.state, "vf"), emitter = q.net.voltage (q.state, "e") / 4700.0;
        close ("QC: its collector current goes through the supply's resistor, A", (9.0 - volts) / 820.0, emitter * 200.0 / 201.0 + (volts - q.net.voltage (q.state, "b")) / 220.0e3, 1.0e-8);
    }

    section ("A follower with a lag");
    {
        Rig f ("IN in; UF U1 in out out TLC2262 8 -8; OUT out", 7680000.0);
        const Cx slow = f.gain (73000.0), corner = f.gain (730000.0);
        close ("phase at a tenth of its bandwidth, degrees", std::arg (slow) * 180.0 / kPi, -5.71, 0.4);
        close ("loss at its bandwidth, dB", db (std::abs (corner)), -3.01, 0.6);
    }

    section ("Small steps");
    {
        // A stage with 34 dB of gain that hits the supply and blocks, sixteen times too loud.
        const std::string text = "V V1 va 0 9; IN in; C C1 in b 1u; R R1 va b 470k; R R2 b 0 82k; Q Q1 c b e 2N3904; R R3 va c 10k; R R4 e 0 200; C C2 c out 100n; R R5 out 0 100k; OUT out";
        constexpr double fs = 192000.0;
        constexpr int periods = 37;                // in 2400 samples: 2960 Hz
        const auto tone = [&] (double t) { return 0.8 * std::sin (2.0 * kPi * periods * fs / 2400.0 * t); };
        Rig plain (text, fs), fine (text, fs, 0.02), twice (text, 2.0 * fs);
        const double a = foldedDb (plain.run (tone, 0.025), periods, fs, 20000.0), b = foldedDb (fine.run (tone, 0.025), periods, fs, 20000.0);
        auto half = twice.run (tone, 0.025);
        const double c = foldedDb (half, periods * 1, 2.0 * fs, 20000.0);
        std::printf ("      loudest folded line: %.1f dB, with small steps %.1f dB, at twice the rate %.1f dB\n", a, b, c);
        within ("what the small steps are good for, dB", a - b, 20.0, 100.0);
        within ("they beat twice the rate by, dB", c - b, 5.0, 100.0);

        // The wave itself, against the same circuit at 64 times the rate. The triangle and its
        // filter come 0.577 steps late, so the comparison looks between the samples.
        Rig exact (text, 64.0 * fs);
        const auto slow = fine.run (tone, 0.02), fast = exact.run (tone, 0.02);
        std::vector<double> late (slow.size());
        for (size_t i = 1; i < late.size(); ++i) late[i] = fast[(size_t) std::lround (64.0 * ((double) i - (3.0 - std::sqrt (3.0)) / std::sqrt (3.0) * 0.0 - 0.5774))];
        std::vector<double> smooth (late.size()); // what a step's length blurs, on both sides
        within ("the wave against 64 times the rate, dB", apartDb (slow, late, 1200), -300.0, -24.0);

        for (double hz : { 1000.0, 10000.0, 16000.0 }) close ("quiet signals keep their level at " + std::to_string ((int) hz) + " Hz, dB", db (std::abs (fine.gain (hz) / plain.gain (hz))), 0.0, 0.05);
        const auto still = fine.run ([] (double) { return 0.0; }, 0.01);
        double creep = 0.0; for (double v : still) creep = std::max (creep, std::abs (v - still[0]));
        within ("no thump after settle(), V", creep, 0.0, 1.0e-6);
        yes ("no failures", fine.state.stats.failures == 0 && plain.state.stats.failures == 0);

        Net refused; refused.fineSteps (0.02);
        yes ("a cut in the text is refused", ! refused.compile ("V V1 va 0 9; IN in; R> R1 in out 1k; R R2 out 0 1k; OUT out", {}) && ! refused.error().empty());
    }

    section ("Jumps far beyond any pedal");
    {
        Rig r ("V V1 va 0 9; IN in; R R0 in b 100; Q Q1 c b e 2N3904; R R1 va c 1k; R R2 e 0 10; J Q2 va c s J201; R R3 s 0 1k; D D1 s d 1N4148; D D2 d 0 LEDRED; OUT s", 48000.0, 0.0);
        dsp::Noise random (7);
        for (int i = 0; i < 20000; ++i) r.net.process (r.state, 60.0 * random.next());
        yes ("steps of up to 120 V are all solved", r.state.stats.failures == 0 && r.state.stats.nonFinite == 0);
    }
    return finish();
}
