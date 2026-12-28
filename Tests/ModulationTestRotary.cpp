// The five rotary cabinets as blocks: speeds, inertia, directions, what turns and what
// stands still. The parts have a test of their own, ModulationTestRotor.
#include "ModulationTestTools.h"

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;

// Rate at which the level or phase of a tone repeats, between 0.6 and 1.6 times a guess.
double turning (Unit& u, double hz, double guess, bool right = false, double seconds = 0.0)
{
    u.settle();
    if (seconds == 0.0) seconds = 0.5 + 6.0 / guess;
    const Stereo y = u.run (sine ((int) (seconds * kRate), kRate, hz, 0.02));
    const int hop = guess > 2.0 ? 24 : 96;
    const Track t = follow (right ? y.r : y.l, kRate, hz, std::max (1, (int) (hz / 500.0)), hop, 12000);
    std::vector<double> g; for (const auto& v : t.v) g.push_back (std::abs (v));
    double mean = 0.0; for (double v : g) mean += v / (double) g.size();
    for (double& v : g) v -= mean;
    // Over about five turns, so that a turn is found to a fraction of a percent.
    const double step = hop / kRate; const int n = (int) (3.0 / guess / step);
    double best = 1.0e30, at = 0.0;
    const auto miss = [&] (double lag) { double e = 0.0; for (int i = 0; i < n; ++i) { const double p = i + lag; const size_t k = (size_t) p; if (k + 1 >= g.size()) return 1.0e29; const double v = g[k] + (p - (double) k) * (g[k + 1] - g[k]); e += (g[(size_t) i] - v) * (g[(size_t) i] - v); } return e; };
    for (double f = 0.6 * guess; f < 1.6 * guess; f *= 1.002) if (const double e = miss (1.0 / f / step); e < best) { best = e; at = f; }
    for (double f = at * 0.997; f < at * 1.003; f *= 1.0001) if (const double e = miss (2.0 / f / step); e < 1.0e28) { static double b2; if (f == at * 0.997 || e < b2) { b2 = e; best = f; } }
    return best;
}
std::vector<double> levels (const Signal& s, double hz, int cycles, int hop, int from)
{
    std::vector<double> g; for (const auto& v : follow (s, kRate, hz, cycles, hop, from).v) g.push_back (std::abs (v)); return g;
}
double range (const std::vector<double>& g) { return db (*std::max_element (g.begin(), g.end()) / *std::min_element (g.begin(), g.end())); }

// Loudest against quietest twelfth of a turn, for noise averaged over all turns in 9 s.
double overTurn (Unit& u, double hz)
{
    u.settle();
    const Signal y = u.run (noise ((int) (9.2 * kRate), 0.1, 21)).l;
    double power[12] {}; int count[12] {};
    for (int i = 9600; i < (int) y.size(); ++i) { const double p = hz * i / kRate; const int k = std::min (11, (int) (12.0 * (p - std::floor (p)))); power[k] += (double) y[(size_t) i] * y[(size_t) i]; ++count[k]; }
    double most = 0.0, least = 1.0e9; for (int k = 0; k < 12; ++k) { most = std::max (most, power[k] / count[k]); least = std::min (least, power[k] / count[k]); }
    return 10.0 * std::log10 (most / least);
}

// Seconds until a readout has covered 90 % of the way after a dial has moved.
double ninety (Unit& u, int readout, const std::string& dial, double from, double to, double seconds)
{
    u.set (dial, from).settle();
    u.run (Signal (256));
    const double a = u.fx().readout (readout);
    u.set (dial, to);
    std::vector<double> rpm;
    for (int i = 0; i < (int) (seconds * kRate / 48.0); ++i) { u.run (Signal (48)); rpm.push_back (u.fx().readout (readout)); }
    const double b = rpm.back();
    for (size_t i = 0; i < rpm.size(); ++i) if (std::abs (rpm[i] - a) >= 0.9 * std::abs (b - a)) return (double) i * 0.001;
    return -1.0;
}

void cabinets()
{
    for (const char* name : { "rotary-tall", "rotary-short" })
    {
        std::printf ("--- %s\n", name);
        const std::string n = name;
        for (int fast : { 0, 1 })
        {
            Unit u (name, kRate, 48);
            u.set ("speed", fast).set ("drumlevel", -24).set ("hornlevel", 6);
            within (n + (fast ? ": horn at Fast, Hz (published 6.67)" : ": horn at Slow, Hz (published 0.80)"), turning (u, 3000.0, fast ? 6.67 : 0.80), fast ? 6.67 : 0.80, 1.0);
            within (n + ": the same on the display, rpm", u.fx().readout (0), fast ? 400.0 : 48.0, 0.5);
            u.set ("drumlevel", 6).set ("hornlevel", -24);
            within (n + (fast ? ": drum at Fast, Hz (published 5.70)" : ": drum at Slow, Hz (published 0.667)"), turning (u, 400.0, fast ? 5.70 : 0.667), fast ? 5.70 : 0.667, 1.0);
            within (n + ": the same on the display, rpm", u.fx().readout (1), fast ? 342.0 : 40.0, 0.5);
        }
        Unit u (name, kRate, 48);
        between (n + ": horn up to 90 %, s (published 1 to 3)", ninety (u, 0, "speed", 0, 1, 12.0), 1.0, 3.0);
        between (n + ": horn down, s", ninety (u, 0, "speed", 1, 0, 15.0), 1.0, 3.0);
        between (n + ": drum up to 90 %, s (published 5 to 9)", ninety (u, 1, "speed", 0, 1, 40.0), 5.0, 9.0);
        between (n + ": drum down, s", ninety (u, 1, "speed", 1, 0, 40.0), 5.0, 9.0);
        const double plain = ninety (u, 0, "speed", 0, 1, 12.0);
        u.set ("ramp", 2);
        within (n + ": Ramp 2 takes twice as long, ratio", ninety (u, 0, "speed", 0, 1, 20.0) / plain, 2.0, 1.0);
        u.set ("ramp", 1).set ("speed", 1).settle();
        u.set ("speed", 2);
        u.run (Signal (48000 * 25));
        between (n + ": Brake stops both, rpm", std::max (u.fx().readout (0), u.fx().readout (1)), 0.0, 0.5);

        // The ramp is heard, too: how fast the pitch of a horn note moves half a second after the switch.
        const auto wobble = [&] (double ramp)
        {
            Unit v (name, kRate, 48);
            v.set ("ramp", ramp).set ("drumlevel", -24).settle();
            v.run (sine (24000, kRate, 3000.0, 0.02));
            v.set ("speed", 1);
            const Signal s = v.run (sine (48000, kRate, 3000.0, 0.02)).l;
            const Track t = follow (s, kRate, 3000.0, 3, 24, 21600);
            double sum = 0.0; for (size_t i = 1; i < 200; ++i) sum += std::pow (std::arg (t.v[i] / t.v[i - 1]), 2.0);
            return std::sqrt (sum);
        };
        between (n + ": movement 0.5 s after the switch, Ramp 0.25 against 4", wobble (0.25) / wobble (4.0), 3.0, 40.0);

        // The horn passes the left microphone first, the drum the right one: both turn on in opposite ways.
        const auto lead = [&] (bool horn)
        {
            Unit v (name);
            v.set ("speed", 1).set ("drumlevel", horn ? -24 : 6).set ("hornlevel", horn ? 6 : -24).set ("spread", 60).set ("distance", 0).settle();
            const double hz = horn ? 3000.0 : 400.0;
            const Stereo y = v.run (sine (96000, kRate, hz, 0.02));
            const auto l = levels (y.l, hz, horn ? 6 : 1, 48, 24000), r = levels (y.r, hz, horn ? 6 : 1, 48, 24000);
            const double f = horn ? 400.0 / 60.0 : 342.0 / 60.0;
            Complex a = 0.0, b = 0.0; const int k = (int) (std::floor (f * (double) l.size() * 0.001) / f * 1000.0);
            for (int i = 0; i < k; ++i) { const Complex w = std::polar (1.0, -2.0 * kPi * f * i * 0.001); a += l[(size_t) i] * w; b += r[(size_t) i] * w; }
            return std::arg (a / b) * 180.0 / kPi; // positive: the left one is ahead
        };
        const double hornLead = lead (true), drumLead = lead (false);
        std::printf ("      the left side is ahead by %.0f degrees in the horn and %.0f in the drum\n", hornLead, drumLead);
        between (n + ": horn and drum turn against each other", hornLead * drumLead, -10000.0, -900.0);

        // Below 200 Hz the drum does nothing, above it is mostly a change of level.
        Unit s (name);
        s.set ("speed", 1).set ("hornlevel", -24);
        const auto tremolo = [&s] (double hz, int cycles) { s.settle(); return range (levels (s.run (sine (72000, kRate, hz, 0.02)).l, hz, cycles, 48, 24000)); };
        between (n + ": tremolo of 60 Hz, dB", tremolo (60.0, 1), 0.0, 0.3);
        between (n + ": tremolo of 450 Hz, dB", tremolo (450.0, 2), 3.0, 30.0);
        s.set ("depth", 0);
        between (n + ": Depth 0 stands still, dB", tremolo (450.0, 2), 0.0, 0.02);
        // The horn alone with noise, which has no single wavelength to cancel: level over the turn, from 60 turns.
        s.set ("depth", 100).set ("hornlevel", 6).set ("drumlevel", -24);
        const double close = overTurn (s.set ("distance", 0), 400.0 / 60.0), usual = overTurn (s.set ("distance", 40), 400.0 / 60.0), away = overTurn (s.set ("distance", 100), 400.0 / 60.0);
        std::printf ("      horn, noise: level changes by %.1f dB close by, %.1f at the default, %.1f far away\n", close, usual, away);
        between (n + ": horn, change of level at the default distance, dB", usual, 4.0, 12.0);
        between (n + ": microphones close by against far away, more of it, dB", close - away, 2.0, 15.0);

        // Both sides alike on average, equal with the microphones in one place.
        Unit c (name); c.set ("speed", 1).settle();
        const Signal hiss = noise (144000, 0.2, 5);
        const Stereo y = c.run (hiss);
        near (n + ": left against right over three seconds, dB", db (rms (y.l, 24000, 115200) / rms (y.r, 24000, 115200)), 0.0, 0.4);
        c.set ("spread", 0).settle();
        const Stereo z = c.run (hiss);
        double apart = 0.0; for (size_t i = 0; i < z.l.size(); ++i) apart = std::max (apart, (double) std::abs (z.l[i] - z.r[i]));
        between (n + ": Mic Angle 0: left minus right, dB", db (apart), -400.0, -120.0);
        // Drive: a quiet signal gets 0.65 dB louder per step, a loud one is held.
        const auto level = [&c] (double drive, double amp) { c.set ("drive", drive).set ("speed", 0).set ("depth", 0).settle(); return db (rms (c.run (sine (24000, kRate, 300.0, amp)).l, 12000, 12000) / amp); };
        near (n + ": Drive 10 against 2 for a quiet tone, dB", level (10.0, 0.001) - level (2.0, 0.001), 5.2, 0.3);
        between (n + ": Drive 10 against 2 for a full-scale tone, dB", level (10.0, 1.0) - level (2.0, 1.0), -16.0, -6.0);
    }
    // The two amplifiers and boxes differ.
    Unit a ("rotary-tall"), b ("rotary-short");
    // Third harmonic at the amplifier's output: what box and crossover do to 300 and 900 Hz is taken off.
    const auto third = [] (Unit& u)
    {
        u.set ("drive", 8).set ("depth", 0);
        const double box = db (std::abs (response (u, 900.0)) / std::abs (response (u, 300.0)));
        u.settle();
        const Signal v = u.run (sine (48000, kRate, 300.0, 0.15)).l;
        return db (std::abs (tone (v, 24000, 24000, kRate, 900.0)) / std::abs (tone (v, 24000, 24000, kRate, 300.0))) - box;
    };
    between ("third harmonic at Drive 8, short against tall, dB", third (b) - third (a), -30.0, -2.0);
}

void drum()
{
    std::printf ("--- rotary-drum\n");
    for (int fast : { 0, 1 })
    {
        Unit u ("rotary-drum", kRate, 48);
        u.set ("speed", fast);
        within (fast ? "drum at Fast, Hz (published 5.67)" : "drum at Slow, Hz (published 0.667)", turning (u, 1000.0, fast ? 5.67 : 0.667), fast ? 5.67 : 0.667, 1.0);
    }
    Unit u ("rotary-drum", kRate, 48);
    between ("up to 90 %, s", ninety (u, 0, "speed", 0, 1, 15.0), 2.0, 4.0);
    between ("down, s", ninety (u, 0, "speed", 1, 0, 15.0), 2.0, 4.0);
    u.set ("ramp", 0.5);
    within ("Ramp 0.5: up to 90 %, s", ninety (u, 0, "speed", 0, 1, 15.0), 1.3, 1.0);
    u.set ("ramp", 1);
    // Average over a turn, both sides.
    const auto average = [] (Unit& v, double hz) { v.settle(); const Stereo y = v.run (sine (66000, kRate, hz, 0.02)); return db (std::hypot (rms (y.l, 15000, 50800), rms (y.r, 15000, 50800)) / 0.02); };
    u.set ("speed", 1);
    const double middle = average (u, 1000.0);
    between ("6 kHz against 1 kHz, dB", average (u, 6000.0) - middle, -40.0, -12.0);
    between ("10 kHz against 1 kHz, dB", average (u, 10000.0) - middle, -60.0, -12.0);
    const auto tremolo = [&u] (double hz, int cycles) { u.settle(); return range (levels (u.run (sine (72000, kRate, hz, 0.02)).l, hz, cycles, 48, 24000)); };
    const double low = tremolo (60.0, 1), mid = tremolo (1000.0, 2);
    std::printf ("      tremolo: %.2f dB at 60 Hz, %.2f dB at 1 kHz\n", low, mid);
    between ("the middle turns, the lowest notes hardly do: difference of the tremolo, dB", mid - low, 4.0, 40.0);
    const double dark = [&] { u.set ("tone", 0); return average (u, 3000.0); }(), bright = [&] { u.set ("tone", 10); return average (u, 3000.0); }();
    between ("Tone 10 against 0 at 3 kHz, dB", bright - dark, 3.0, 15.0);
}

void tower()
{
    std::printf ("--- rotary-three\n");
    Unit u ("rotary-three");
    u.set ("speed", 1);
    u.settle();
    between ("modulation of 100 Hz, dB (fixed bass speakers)", range (levels (u.run (sine (96000, kRate, 100.0, 0.02)).l, 100.0, 1, 48, 24000)), 0.0, 0.5);
    between ("modulation of 2 kHz, dB", [&u] { u.settle(); return range (levels (u.run (sine (96000, kRate, 2000.0, 0.02)).l, 2000.0, 4, 48, 24000)); }(), 5.0, 60.0);
    u.set ("drift", 0).settle(); u.run (Signal (4800));
    double most = 0.0, least = 1.0e9; for (int i = 0; i < 3; ++i) { most = std::max (most, (double) u.fx().readout (i)); least = std::min (least, (double) u.fx().readout (i)); }
    between ("Drift 0: speeds apart, percent", 100.0 * (most - least) / most, 0.0, 0.1);
    within ("Drift 0: speed, rpm", most, 390.0, 0.1);
    within ("Drift 0: heard at 2 kHz, Hz", turning (u, 2000.0, 6.5), 6.5, 0.5);

    // First sidebands of a 2 kHz tone in 50 s: one line per horn. The slow random part widens them.
    u.set ("drift", 30).set ("wobble", 0).settle();
    const int n = 48000 * 50;
    const Signal y = u.run (sine (n + 24000, kRate, 2000.0, 0.02)).l;
    std::vector<double> spectrum;
    {
        // Down to a complex signal at 100 Hz first, then bins of 0.01 Hz.
        std::vector<Complex> z; const int hop = 480;
        for (int i = 24000; i + hop <= (int) y.size(); i += hop) { Complex c = 0.0; for (int k = 0; k < hop; ++k) c += (double) y[(size_t) (i + k)] * std::polar (1.0, -2.0 * kPi * 2000.0 * (i + k) / kRate); z.push_back (c); }
        for (int b = 0; b < 200; ++b)
        {
            const double f = 5.5 + 0.01 * b; Complex c = 0.0;
            for (size_t i = 0; i < z.size(); ++i) c += z[i] * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) z.size())) * std::polar (1.0, -2.0 * kPi * f * (double) i / 100.0);
            spectrum.push_back (std::abs (c));
        }
    }
    const auto strongest = [&spectrum] (double from, double to) { double p = 0.0, f = 0.0; for (int b = 0; b < 200; ++b) { const double x = 5.5 + 0.01 * b; if (x >= from && x < to && spectrum[(size_t) b] > p) { p = spectrum[(size_t) b]; f = x; } } return std::pair (f, p); };
    const auto one = strongest (6.2, 6.46), two = strongest (6.46, 6.625), three = strongest (6.625, 6.85);
    double floor = 0.0; for (int b = 0; b < 40; ++b) floor = std::max (floor, spectrum[(size_t) b]);
    std::printf ("      sidebands %.2f, %.2f and %.2f Hz away\n", one.first, two.first, three.first);
    yes ("Drift 30: three different sideband spacings", two.first - one.first > 0.08 && three.first - two.first > 0.03 && std::min ({ one.second, two.second, three.second }) > 5.0 * floor);

    within ("Ramp Time 1.5: up to 90 %, s", ninety (u.set ("drift", 0), 1, "speed", 0, 1, 10.0), 1.5, 3.0);
    // Transistor amplifiers: nothing bends below the limit, then everything stops there.
    Unit v ("rotary-three");
    v.set ("speed", 0).set ("drift", 0);
    const auto third = [&v] (double drive, double amp) { v.set ("drive", drive).settle(); const Signal o = v.run (sine (48000, kRate, 200.0, amp)).l; return db (std::abs (tone (o, 24000, 24000, kRate, 600.0)) / std::abs (tone (o, 24000, 24000, kRate, 200.0))); };
    between ("third harmonic below the limit, dB", third (1.0, 0.7), -300.0, -90.0);
    between ("third harmonic 18 dB beyond it, dB", third (10.0, 0.4), -20.0, -5.0);
    // The other two horns can be taken away, and the picture closes with Separation 0.
    v.set ("drive", 1).set ("rotor2", -60).set ("rotor3", -60).set ("separation", 100).set ("speed", 1).settle();
    const Stereo alone = v.run (sine (96000, kRate, 3000.0, 0.02));
    between ("horn 1 alone at Separation 100: left over right, dB", db (rms (alone.l, 24000, 72000) / rms (alone.r, 24000, 72000)), 6.0, 40.0);
    v.set ("rotor2", 0).set ("rotor3", 0).set ("separation", 0).settle();
    const Stereo closed = v.run (noise (24000, 0.2, 3));
    double apart = 0.0; for (size_t i = 0; i < closed.l.size(); ++i) apart = std::max (apart, (double) std::abs (closed.l[i] - closed.r[i]));
    between ("Separation 0: left minus right, dB", db (apart), -400.0, -120.0);
}

void unbound()
{
    std::printf ("--- rotary-free\n");
    for (auto [dial, hz, speed] : { std::tuple ("slow", 0.35, 0), std::tuple ("slow", 2.9, 0), std::tuple ("fast", 2.4, 1), std::tuple ("fast", 11.3, 1) })
    {
        Unit u ("rotary-free", kRate, 48);
        u.set ("speed", speed).set (dial, hz).set ("balance", 100);
        within (std::string (dial) + text (" %.2f Hz: horn, Hz", hz), turning (u, 3000.0, hz), hz, 0.5);
        u.set ("balance", 0);
        within (std::string (dial) + text (" %.2f Hz: drum, Hz", hz), turning (u, 450.0, hz), hz, 0.5);
    }
    for (double seconds : { 0.3, 2.0, 7.0 })
    {
        Unit u ("rotary-free", kRate, 48);
        u.set ("rise", seconds).set ("fall", 9.0);
        within (text ("Rise %.1f: up to 90 %%, s", seconds), ninety (u, 0, "speed", 0, 1, 6.0 * seconds), seconds, 2.0);
        u.set ("fall", seconds).set ("rise", 9.0);
        within (text ("Fall %.1f: down to 90 %%, s", seconds), ninety (u, 0, "speed", 1, 0, 6.0 * seconds), seconds, 2.0);
    }
    const auto level = [] (double balance, double hz)
    {
        Unit u ("rotary-free"); u.set ("balance", balance).set ("drive", 0).set ("speed", 1).settle();
        const Stereo y = u.run (sine (60000, kRate, hz, 0.02));
        return db (std::hypot (rms (y.l, 12000, 48000), rms (y.r, 12000, 48000)) / 0.02);
    };
    between ("Rotor / Horn 0: 7 kHz of the horn, dB", level (0, 7000.0) - level (50, 7000.0), -200.0, -60.0);
    between ("Rotor / Horn 100: 100 Hz of the drum, dB", level (100, 100.0) - level (50, 100.0), -200.0, -60.0);
    near ("Rotor / Horn 0: the drum itself keeps its level, dB", level (0, 200.0) - level (50, 200.0), 0.0, 0.2);
    Unit u ("rotary-free");
    u.set ("level", -60).set ("direct", 100).settle();
    const Signal in = noise (24000, 0.2, 8);
    const Stereo y = u.run (in, Signal (24000));
    double worst = 0.0; for (size_t i = 0; i < in.size(); ++i) worst = std::max ({ worst, (double) std::abs (y.l[i] - in[i]), (double) std::abs (y.r[i]) });
    between ("Effect Level -60, Direct 100: the stereo input alone, dB", db (worst), -400.0, -120.0);
}
} // namespace

int main()
{
    cabinets();
    drum();
    tower();
    unbound();
    return finish();
}
