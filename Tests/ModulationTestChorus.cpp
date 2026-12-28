// The five delay-line choruses and vibratos as whole blocks: oscillator speeds,
// delay times and responses against the specification and a nodal solver.
#include "ModulationTestTools.h"

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0, kStep = 0.001; // seconds between two readings of a moving delay

std::string lowpass (const char* c1, const char* c2, const char* c3)
{
    return std::string ("R a fa 10k\nC fa 0 ") + c1 + "\nR fa fb 10k\nC fb e " + c2 + "\nR fb fc 10k\nC fc 0 " + c3 + "\nF fc e\n";
}
double hold (double hz, double clock) { const double x = kPi * hz / clock; return std::sin (x) / x; } // loss of the staircase

// Runs a tone through the wet path and returns the delay over time.
std::vector<double> sweepOf (Unit& u, double hz, double seconds, double circuitPhase, double about, double amp = 0.01, bool right = false, int cycles = 2, double skip = 0.0)
{
    const int n = (int) ((seconds + skip) * kRate);
    u.settle();
    const Stereo out = u.run (sine (n, kRate, hz, amp));
    const Track t = follow (right ? out.r : out.l, kRate, hz, cycles, 48, (int) ((0.05 + skip) * kRate));
    return delays (t, hz, circuitPhase, about);
}

void compact()
{
    std::printf ("--- compact chorus\n");
    const Nodal emphasis ("V in\nC in a 47n\nR a b 1k\nR b 0 470k\nF b e\nC e c 1u\nR c m 47k\nC c d 6.8n\nR d m 10k\nR m p 47k\nC m p 100p\nO 0 m p");
    const Nodal before ("V p\nC p a 33n\nR a 0 100k\n" + lowpass ("3.3n", "8.2n", "470p")), after ("V p\nC p a 33n\nR a 0 330k\n" + lowpass ("3.3n", "8.2n", "470p"));
    const std::string mixer = "V dry\nV wet\nR dry m 47k\nC wet w 33n\nR w m 47k\nR m p 47k\nC m d 6.8n\nR d p 10k\nC m p 100p\nO 0 m p\nR p q 470\nC q o 1u\nR o 0 100k";
    const auto wetCircuit = [&] (double f) { return resampled (f, { 2 }) * emphasis.at (f, "p") * before.at (f, "e") * after.at (f, "e") * Nodal (mixer).drive ("dry", 0.0).at (f, "o"); };
    const auto dryCircuit = [&] (double f) { return resampled (f, { 2 }) * emphasis.at (f, "p") * Nodal (mixer).drive ("wet", 0.0).at (f, "o"); };
    const auto theory = [&] (double f, double dry, double wet, double seconds, double clock) { return dry * dryCircuit (f) + wet * wetCircuit (f) * hold (f, clock) * std::polar (1.0, -2.0 * kPi * f * (seconds + 0.5 / clock)); };

    Unit u ("compact-chorus");
    u.set ("depth", 0).set ("blend", 100);
    double worst = 0.0;
    for (double f : { 60.0, 200.0, 800.0, 2500.0, 5000.0, 7000.0, 8000.0 }) worst = std::max (worst, std::abs (db (std::abs (response (u, f))) - db (std::abs (theory (f, 0.0, 1.0, 1024.0 / 220.0e3, 110.0e3)))));
    between ("wet path with its couplings, 60 Hz to 8 kHz, worst error in dB", worst, 0.0, 0.5);
    u.set ("blend", 0);
    for (double f : { 100.0, 1000.0, 10000.0 }) between (text ("direct path at %.0f Hz, dB (specification: 0 to -0.5)", f), db (std::abs (response (u, f))), -0.75, 0.25);

    u.set ("blend", 100);
    const double group = -std::arg (response (u, 1010.0) / response (u, 1000.0) * wetCircuit (1000.0) / wetCircuit (1010.0)) / (2.0 * kPi * 10.0);
    within ("delay with Depth 0, ms (specification)", 1000.0 * group, 4.655, 1.0);

    // Both signals together. The comb follows the couplings at its first notch and 1 / delay between the later ones.
    u.set ("blend", 50);
    const auto notch = [&] (double from, double to, auto&& level) { double best = 1.0e9, at = 0.0; for (double f = from; f <= to; f += 2.0) { const double g = level (f); if (g < best) { best = g; at = f; } } return at; };
    const auto block = [&u] (double f) { return db (std::abs (response (u, f, 1.0e-3, 0.15))); };
    const auto paper = [&] (double f) { return db (std::abs (theory (f, 1.0, 1.0, 1024.0 / 220.0e3, 110.0e3))); };
    near ("first notch with Depth 0, Hz, against the solved circuit", notch (90.0, 190.0, block), notch (90.0, 190.0, paper), 4.0);
    near ("a notch near 550 Hz, Hz, against the solved circuit", notch (480.0, 620.0, block), notch (480.0, 620.0, paper), 4.0);
    near ("a notch near 1600 Hz, Hz, against the solved circuit", notch (1550.0, 1690.0, block), notch (1550.0, 1690.0, paper), 6.0);
    // The figure of the specification, 107.4 Hz for the first notch, is that of the delay alone.
    within ("1 / (2 x delay), Hz (specification)", 0.5 / group, 107.4, 1.0);

    u.set ("blend", 100);
    for (auto [knob, want] : { std::pair (0.0, 0.3237), std::pair (10.0, 3.561) })
    {
        u.set ("rate", knob).set ("depth", 5);
        within (text ("oscillator at Rate %.0f, Hz (specification)", knob), swing (sweepOf (u, 300.0, knob < 5.0 ? 13.0 : 3.0, std::arg (wetCircuit (300.0)), 4.6e-3), kStep).hz, want, 2.0);
    }
    u.set ("rate", 0);
    const Swing s = swing (sweepOf (u, 300.0, 7.0, std::arg (wetCircuit (300.0)), 4.6e-3), kStep);
    within ("shortest delay with Depth 5, ms (specification: 128 kHz)", 1000.0 * s.low, 4.0, 2.0);
    within ("longest delay with Depth 5, ms (specification: 100 kHz)", 1000.0 * s.high, 5.12, 2.0);
}

void ensemble()
{
    std::printf ("--- ensemble chorus\n");
    const Nodal before ("V p\nR p a 22k\nC p a 6.8n\nR a 0 10k\nR a b 10k\nC b e 4.7n\nR b c 10k\nC c 0 1n\nF c e\nC e i 100n\nR i 0 100k"), after ("V p\nR p a 22k\nC a 0 4.7n\nR a b 6.8k\nC b e 1n\nR b c 15k\nC c e 1n\nR c d 15k\nC d 0 470p\nF d e");
    const Nodal preamp ("V in\nR in p 10k\nC p 0 100p\nO p m o\nR m o 470k\nR m g 10k\nC g 0 0.47u");
    const std::string jacks = "V p\nV e\nR p a 12k\nC a b 0.47u\nR b 0 1.5k\nR b direct 3.3k\nR direct 0 4.7k\nC e c 0.47u\nR c d 2.2k\nR d 0 100k\nR d wet 2.2k\nR wet 0 4.7k\nR direct wet 1";
    const auto wetPhase = [&] (double f) { return std::arg (resampled (f, { 4, 2 }) * preamp.at (f, "o") * before.at (f, "i") * after.at (f, "e") * Nodal (jacks).drive ("p", 0.0).at (f, "direct")); };

    Unit u ("ensemble-chorus");
    u.set ("direct", 0);
    for (auto [knob, want] : { std::pair (0.0, 2.4), std::pair (10.0, 0.325) })
    {
        u.set ("intensity", knob);
        const Swing s = swing (sweepOf (u, 300.0, knob < 5.0 ? 10.0 : 3.0, wetPhase (300.0), 3.0e-3, 0.05), kStep);
        within (text ("chorus period at Intensity %.0f, s (service notes)", knob), 1.0 / s.hz, want, 15.0);
        if (knob > 0.0) continue;
        within ("shortest delay, ms (waveform chart: 5 us)", 1000.0 * s.low, 1.28, 5.0);
        within ("longest delay, ms (waveform chart: 16 us)", 1000.0 * s.high, 4.10, 5.0);
        within ("mean delay with Intensity 0, ms (waveform chart)", 1000.0 * s.mean, 3.0, 10.0);
    }
    u.set ("mode", 1).set ("depth", 10);
    for (auto [knob, want] : { std::pair (0.0, 0.325), std::pair (10.0, 0.090) })
    {
        u.set ("rate", knob);
        const std::vector<double> d = sweepOf (u, 400.0, 3.0, wetPhase (400.0), 3.0e-3, 0.05);
        within (text ("vibrato period at Rate %.0f, s (service notes)", knob), 1.0 / swing (d, kStep).hz, want, 15.0);
    }

    // Preamp. The gain of everything behind it is the same at all levels.
    u.set ("mode", 0).set ("direct", 100);
    u.set ("output", 1);                                   // left is the direct jack alone
    const auto direct = [&u] (double f, double volts) { return db (std::abs (response (u, f, volts / kFull))); };
    u.set ("level", 10);
    const Nodal stereo (jacks.substr (0, jacks.size() - 1) + "1000M");
    const auto path = [&] (double f) { return preamp.gain (f, "o") + Nodal (stereo).drive ("e", 0.0).gain (f, "direct"); };
    const double middle = direct (1000.0, 0.005) - path (1000.0);
    for (double f : { 33.91, 100.0, 5000.0 }) near (text ("preamp and direct jack at %.0f Hz against 1 kHz, dB", f), direct (f, 0.005) - path (f) - middle, 0.0, 0.25);
    const double small = direct (440.0, 0.02);
    near ("preamp: 0.2 V peak still passes unchanged, dB", direct (440.0, 0.20) - small, 0.0, 0.1);
    between ("preamp: 0.30 V peak is beyond the rails, dB (specification: 0.25 V)", direct (440.0, 0.30) - small, -3.0, -0.4);
    // 27k6 / 500R at the pot of 50k: audio taper, 0.12 at 4.
    u.set ("level", 4);
    near ("level pot from 10 to 4, dB", direct (440.0, 0.02) - small, db (0.12), 0.1);
    const double low = direct (440.0, 0.002);
    u.set ("input", 1);
    within ("HIGH input: voltage gain of the first transistor (chart: 8 to 80 mV)", fromDb (direct (440.0, 0.002) - low), 10.0, 10.0);

    // The wet signal is shorted until the detector sees something.
    u.set ("input", 0).set ("output", 0).set ("direct", 0).set ("level", 4);
    const auto wet = [&u] (double volts) { const int n = 96000; u.settle(); return db (rms (u.run (sine (n, kRate, 440.0, volts / kFull)).l, 24000, 72000) / volts); };
    between ("mute: wet signal at 2 mV against 100 mV at the jack, dB", wet (0.002) - wet (0.1), -40.0, -15.0);
}

void tone()
{
    std::printf ("--- tone chorus\n");
    const Nodal emphasis ("V in\nR in a 1k\nC a b 1u\nR b 0 470k\nF b e\nC e c 1u\nR c m 47k\nC c d 6.8n\nR d m 10k\nR m p 47k\nC m p 100p\nO 0 m p");
    const Nodal tilt ("V in\nR in a 1k\nC a t 2.2n\nR a c 33k\nC c 0 15n\nR t w 50k\nR w c 50k\nC w p 10n\nR p 0 1M\nO p m o\nR m o 51k\nR m g 33k\nC g 0 10n");
    const Nodal before ("V p\nC p a 33n\nR a 0 100k\n" + lowpass ("3.3n", "8.2n", "470p")), after ("V p\nC p a 22n\nR fa 0 1M\n" + lowpass ("4.7n", "8.2n", "470p"));
    const Nodal mixer = Nodal ("V dry\nV wet\nR dry m 47k\nC wet w 22n\nR w m 49k\nR m p 47k\nC m d 6.8n\nR d p 10k\nC m p 100p\nO 0 m p\nC p q 0.47u\nR q o 1k\nR o 0 100k").drive ("dry", 0.0);
    const auto wet = [&] (double f) { return -0.99 * resampled (f, { 2 }) * emphasis.at (f, "p") * tilt.at (f, "o") * before.at (f, "e") * after.at (f, "e") * mixer.at (f, "o"); };

    Unit u ("tone-chorus");
    u.set ("mix", 100).set ("tone", 5).set ("depth", 0);
    double worst = 0.0;
    for (double f : { 80.0, 300.0, 1000.0, 3000.0, 6000.0, 8000.0 }) worst = std::max (worst, std::abs (db (std::abs (response (u, f))) - db (std::abs (wet (f) * hold (f, 133.3e3)))));
    between ("wet path with Tone 5, 80 Hz to 8 kHz, worst error in dB", worst, 0.0, 0.5);
    u.set ("depth", 10);
    for (auto [knob, want] : { std::pair (0.0, 0.600), std::pair (10.0, 11.32) })
    {
        u.set ("rate", knob);
        const Swing s = swing (sweepOf (u, 400.0, knob < 5.0 ? 8.0 : 2.0, std::arg (wet (400.0)), 3.84e-3), kStep);
        within (text ("oscillator at Rate %.0f, Hz (specification)", knob), s.hz, want, 2.0);
        if (knob > 0.0) between ("sweep at full speed against slow speed: smaller by 390k and 22n", (s.high - s.low) / 2.56e-3, 0.45, 0.75);
        else { within ("shortest delay, ms (our choice: 200 kHz)", 1000.0 * s.low, 2.56, 3.0); within ("longest delay, ms (our choice: 100 kHz)", 1000.0 * s.high, 5.12, 3.0); }
    }
    // Direct / Wet: no direct sound on the left. An impulse shows it at once.
    u.set ("mix", 50).set ("output", 2).set ("depth", 0).set ("rate", 3);
    u.settle();
    Signal click (4800); click[100] = 0.1f;
    const Stereo out = u.run (click);
    between ("Direct / Wet: left in the first 2 ms against right, dB", db (peak (out.l, 100, 96) / peak (out.r, 100, 96)), -200.0, -60.0);
}

void vibrato()
{
    std::printf ("--- pitch vibrato\n");
    const Nodal emphasis ("V in\nR in a 10k\nC a b 22n\nR b 0 1M\nF b e\nC e c 1u\nR c m 47k\nC c d 6.8n\nR d m 7.5k\nR m p 47k\nC m p 33p\nO 0 m p");
    const Nodal after ("V p\nC p a 47n\nR a 0 330k\n" + lowpass ("2.7n", "4.7n", "220p") + "R e g 10k\nC g o 3.9n\nR g h 10k\nC h 0 197p\nF h o");
    const Nodal output ("V wet\nC wet a 100n\nR a m 47k\nR m p 47k\nC m d 6.8n\nR d p 10k\nC m p 33p\nO 0 m p\nR p q 1k\nC q o 1u\nR o 0 100k");
    const auto wet = [&] (double f) { return resampled (f, { 2 }) * emphasis.at (f, "p") * after.at (f, "o") * output.at (f, "o"); };

    Unit u ("pitch-vibrato");
    u.set ("depth", 0);
    double worst = 0.0;
    for (double f : { 80.0, 300.0, 1000.0, 3000.0, 6000.0, 9000.0 }) worst = std::max (worst, std::abs (db (std::abs (response (u, f))) - db (std::abs (wet (f) * hold (f, 128.0e3)))));
    between ("whole path, 80 Hz to 9 kHz, worst error in dB", worst, 0.0, 0.5);
    const double group = -std::arg (response (u, 1010.0) / response (u, 1000.0) * wet (1000.0) / wet (1010.0)) / (2.0 * kPi * 10.0);
    within ("delay at rest, ms (specification)", 1000.0 * group, 4.0, 1.0);

    u.set ("depth", 10).set ("rise", 0);
    for (auto [knob, want] : { std::pair (0.0, 2.0), std::pair (10.0, 15.0) })
    {
        u.set ("rate", knob);
        const std::vector<double> d = sweepOf (u, 1000.0, 4.0, std::arg (wet (1000.0)), 4.0e-3, 0.01, false, 3, 0.5);
        const Swing s = swing (d, kStep);
        within (text ("oscillator at Rate %.0f, Hz (service instruction)", knob), s.hz, want, 5.0);
        // Its delay is a sine: harmonics by Fourier analysis over whole turns.
        const int turns = (int) std::floor ((double) d.size() * kStep * s.hz) - 1; const int n = (int) std::lround (turns / s.hz / kStep);
        const auto part = [&] (int h) { Complex sum = 0.0; for (int i = 0; i < n; ++i) sum += (d[(size_t) i] - s.mean) * std::polar (1.0, -2.0 * kPi * h * turns * i / n); return std::abs (sum); };
        between ("oscillator: second and third harmonic, dB", db (std::hypot (part (2), part (3)) / part (1)), -200.0, -30.0);
        if (knob == 0.0) within ("reach at 2 Hz, ms either way (our choice, 7.2 Hz smoothing)", 500.0 * (s.high - s.low), 1.4 / std::sqrt (1.0 + std::pow (2.0 / 7.2, 2.0)), 4.0);
    }
    // Rise time: until the sweep has its final size.
    u.set ("rate", 6);
    for (auto [knob, want] : { std::pair (0.0, 0.15), std::pair (10.0, 5.0) })
    {
        u.set ("rise", knob);
        const std::vector<double> d = sweepOf (u, 1000.0, knob < 5.0 ? 1.5 : 7.5, std::arg (wet (1000.0)), 4.0e-3, 0.01, false, 3);
        double last = 0.0;
        const size_t late = d.size() * 3 / 4;
        for (size_t i = late; i < d.size(); ++i) last = std::max (last, std::abs (d[i] - 4.0039e-3));
        double reached = 0.0;
        for (size_t i = 0; i < d.size() && reached == 0.0; ++i) if (std::abs (d[i] - 4.0039e-3) > 0.985 * last) reached = 0.05 + 0.0015 + (double) i * kStep;
        // A peak only comes along every half turn.
        between (text ("time to full depth at Rise %.0f, s (specification)", knob), reached, want * 0.75 - 0.0, want * 1.25 + 0.09);
    }
    u.set ("depth", 4);
    u.settle();
    Signal click (4800); click[100] = 0.1f;
    const Stereo out = u.run (click);
    between ("no direct sound: first 2 ms after an impulse against the peak, dB", db (peak (out.l, 100, 96) / peak (out.l)), -200.0, -60.0);
}

void paired()
{
    std::printf ("--- paired chorus\n");
    Unit u ("paired-chorus");
    u.set ("mix", 100);
    const double turns[4][3] { { 1, 0.3161, 1.50 }, { 2, 0.3161, 2.50 }, { 3, 0.6561, 1.53 }, { 4, 0.8955, 1.56 } }; // mode, Hz, ms from end to end
    for (const auto& t : turns)
    {
        u.set ("mode", t[0] - 1);
        const std::vector<double> l = sweepOf (u, 250.0, 7.0, 0.0, 7.0e-3, 0.05, false), r = sweepOf (u, 250.0, 7.0, 0.0, 7.0e-3, 0.05, true);
        const Swing s = swing (l, kStep);
        within (text ("oscillator in mode %.0f, Hz (specification)", t[0]), s.hz, t[1], 2.0);
        within (text ("sweep in mode %.0f, ms from end to end (rack unit's table)", t[0]), 1000.0 * (s.high - s.low), t[2], 12.0);
        if (t[0] != 2) continue;
        double low = 1.0, high = 0.0;
        for (size_t i = 0; i < l.size(); ++i) { low = std::min (low, l[i] + r[i]); high = std::max (high, l[i] + r[i]); }
        // The cross-feed mixes a little of the other line into each output, which the
        // specification's 1 % for the lines themselves does not include.
        between ("both delays added up over the sweep, change in percent", 100.0 * (high - low) / high, 0.0, 2.5);
    }
    // 2:1 and back: the block is linear in level although each half is not. Above that
    // the 6.8 V delay lines begin to saturate, and the expander doubles the loss.
    u.set ("mode", 1);
    double worst = 0.0, reference = 0.0;
    for (double d : { -30.0, -60.0, -50.0, -40.0, -20.0 })
    {
        u.settle();
        const double g = db (rms (u.run (sine (48000 * 4, kRate, 1000.0, fromDb (d))).l, 24000, 48000 * 3)) - d;
        if (d == -30.0) reference = g; else worst = std::max (worst, std::abs (g - reference));
    }
    between ("compander round trip in the block, -60 to -20 dBFS, error in dB", worst, 0.0, 0.5);
    // Cross-feed: what both outputs share comes out quieter than their difference.
    u.set ("mix", 50);
    u.settle();
    const Stereo out = u.run (noise (48000 * 4, 0.1));
    double mid = 0.0, side = 0.0;
    for (size_t i = 24000; i < out.l.size(); ++i) { mid += std::pow (out.l[i] + out.r[i], 2.0); side += std::pow (out.l[i] - out.r[i], 2.0); }
    between ("side against mid of a mono signal, dB", 10.0 * std::log10 (side / mid), -9.0, 0.0);
    u.set ("output", 0).settle();
    const Stereo one = u.run (noise (24000, 0.1));
    yes ("Mono gives both sides the same", one.l == one.r);
}
} // namespace

int main()
{
    compact(); ensemble(); tone(); vibrato(); paired();
    return finish();
}
