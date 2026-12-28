// The trem-pan, the crossover tremolo and the step tremolo. The first and the last are
// plain gains, so a constant at the input shows their control voltage sample by sample.
#include "ModulationTestTools.h"

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;

// Gain of both sides, one value per sample.
struct Gains { std::vector<double> l, r; };
Gains gains (Unit& u, double seconds)
{
    u.settle();
    const Stereo y = u.run (Signal ((size_t) (seconds * kRate), 0.1f));
    Gains g;
    for (float v : y.l) g.l.push_back (v / 0.1);
    for (float v : y.r) g.r.push_back (v / 0.1);
    return g;
}
// Samples at which a curve passes `level`, upwards or downwards, with fractions.
std::vector<double> crossings (const std::vector<double>& y, double level, bool up)
{
    std::vector<double> t;
    for (size_t i = 1; i < y.size(); ++i)
        if (up ? (y[i - 1] < level && y[i] >= level) : (y[i - 1] > level && y[i] <= level)) t.push_back ((double) i - 1.0 + (level - y[i - 1]) / (y[i] - y[i - 1]));
    return t;
}
double low (const std::vector<double>& y)  { return *std::min_element (y.begin(), y.end()); }
double high (const std::vector<double>& y) { return *std::max_element (y.begin(), y.end()); }
double shareAbove (const std::vector<double>& y, double level, int from, int n) { int k = 0; for (int i = from; i < from + n; ++i) k += y[(size_t) i] > level; return (double) k / n; }

void tremPan()
{
    std::printf ("--- trem-pan\n");
    {
        Unit u ("trem-pan");
        u.set ("rate", 0.07).set ("level", 0).set ("depth", 100);
        auto up = crossings (gains (u, 33.0).l, 0.5, true);
        within ("slowest period, s (published 14)", (up.at (1) - up.at (0)) / kRate, 14.0, 5.0);
        u.set ("rate", 7.7);
        up = crossings (gains (u, 2.0).l, 0.6, true);
        within ("fastest period, s (published 0.130)", (up.back() - up.front()) / (double) (up.size() - 1) / kRate, 0.130, 5.0);
    }
    for (int mode = 0; mode < 4; ++mode)
    {
        Unit u ("trem-pan");
        u.set ("rate", 1.0).set ("level", 0).set ("depth", 80).set ("mode", mode).set ("edge", 30);
        const Gains g = gains (u, 3.0);
        double most = -1.0e9, least = 1.0e9, apart = 0.0;
        for (size_t i = 0; i < g.l.size(); ++i) { most = std::max (most, g.l[i] + g.r[i]); least = std::min (least, g.l[i] + g.r[i]); apart = std::max (apart, std::abs (g.l[i] - g.r[i])); }
        const std::string name = "mode " + std::to_string (mode);
        if (mode < 2) between (name + ": left minus right, dB", db (apart), -400.0, -100.0);
        else
        {
            between (name + ": sum of both gains, change in percent", 100.0 * (most - least) / most, 0.0, 2.0);
            near (name + ": widest difference of the sides", apart, 0.8, 0.02);
        }
        near (name + ": quietest gain at Depth 80", low (g.l), 0.2, 0.02);
        near (name + ": loudest gain", high (g.l), 1.0, 0.02);
        // A triangle spends equal times at every level, a square none in the middle.
        near (name + ": time between a quarter and three quarters of the way, share", shareAbove (g.l, 0.4, 48000, 48000) - shareAbove (g.l, 0.8, 48000, 48000), (mode & 1) ? 0.0 : 0.5, 0.02);
    }
    for (auto [dial, ms] : { std::pair (0.0, 1.0), std::pair (50.0, 6.32), std::pair (100.0, 40.0) })
    {
        Unit u ("trem-pan");
        u.set ("rate", 0.5).set ("level", 0).set ("depth", 100).set ("mode", 1).set ("edge", dial);
        const auto g = gains (u, 4.5).l;
        const double a = crossings (g, 0.1, true).front(), b = crossings (g, 0.9, true).front();
        within (text ("Edge %.0f: 10 to 90 %% of a square, ms", dial), (b - a) / kRate * 1000.0, ms, 8.0);
    }
    for (int mode : { 0, 1 })
    {
        Unit u ("trem-pan");
        u.set ("rate", 1.0).set ("level", 0).set ("depth", 100).set ("mode", mode).set ("edge", 0).set ("duty", 25);
        const auto g = gains (u, 3.0).l;
        if (mode == 1) near ("Duty 25: square open for, share of the period", shareAbove (g, 0.5, 48000, 48000), 0.25, 0.005);
        else
        {
            // Rising for a quarter of the time: from 10 to 90 % in 0.2 periods, down in 0.6.
            const auto a = crossings (g, 0.1, true), b = crossings (g, 0.9, true), c = crossings (g, 0.9, false), d = crossings (g, 0.1, false);
            near ("Duty 25: triangle rises within, s", (b.at (1) - a.at (0)) / kRate - (b.at (1) > a.at (0) + 48000.0 ? 1.0 : 0.0), 0.2, 0.005);
            double fall = d.at (1) - c.at (0); while (fall > 48000.0) fall -= 48000.0;
            near ("Duty 25: and falls within, s", fall / kRate, 0.6, 0.005);
        }
    }
    {
        Unit u ("trem-pan");
        u.set ("rate", 1.0).set ("level", 0).set ("depth", 100).set ("spread", 180);
        const Gains g = gains (u, 3.0);
        double worst = 0.0; for (size_t i = 0; i < g.l.size(); ++i) worst = std::max (worst, std::abs (g.l[i] + g.r[i] - 1.0));
        between ("Spread 180 of the tremolo: sides opposite, error", worst, 0.0, 0.01);
    }
    {
        // On quarter notes the square opens with every beat of the song.
        Unit u ("trem-pan");
        u.set ("level", 0).set ("depth", 100).set ("mode", 1).set ("edge", 0).set ("note", 10).tempo (100.0, true);
        const auto up = crossings (gains (u, 6.5).l, 0.5, true);
        const double beat = 0.6 * kRate;
        near ("Note 1/4 at 100 bpm: opens after a beat, ms", 1000.0 / kRate * (up.back() - std::round (up.back() / beat) * beat), 0.6, 0.6);
    }
}

void crossover()
{
    std::printf ("--- crossover tremolo\n");
    {
        Unit u ("crossover-tremolo");
        u.set ("depth", 0);
        double worst = 0.0;
        for (double hz : { 50.0, 200.0, 700.0, 2000.0, 9000.0 }) worst = std::max (worst, std::abs (db (std::abs (response (u, hz)))));
        between ("Depth 0: both bands together, worst dB from flat", worst, 0.0, 0.1);
        // Apart: a first-order low-pass at 300 Hz and a high-pass at 2500 Hz, on paper.
        u.set ("bass", 300).set ("treble", 2500);
        worst = 0.0;
        for (double hz : { 60.0, 300.0, 870.0, 2500.0, 8000.0 })
        {
            const auto warped = [] (double f) { return std::tan (kPi * f / kRate); };
            const Complex s (0.0, warped (hz)), want = 1.0 / (1.0 + s / warped (300.0)) + s / (s + warped (2500.0));
            worst = std::max (worst, std::abs (db (std::abs (response (u, hz)) / std::abs (want))));
        }
        between ("Bass 300, Treble 2500: against the two filters on paper, worst dB", worst, 0.0, 0.05);
    }
    for (double depth : { 80.0, 100.0 })
    {
        Unit u ("crossover-tremolo");
        u.set ("depth", depth).set ("speed", 4);
        const auto wave = [&u] (double hz, int cycles)
        {
            u.settle();
            const Track t = follow (u.run (sine (96000, kRate, hz, 0.1)).l, kRate, hz, cycles, 48, 36000);
            std::vector<double> g; for (const auto& v : t.v) g.push_back (std::abs (v) / 0.1);
            return g;
        };
        const auto bass = wave (100.0, 1), middle = wave (700.0, 4), treble = wave (5000.0, 20);
        const auto phase = [] (const std::vector<double>& g, double hopSeconds, double first)
        {
            Complex c = 0.0; for (size_t i = 0; i < 1000; ++i) c += g[i] * std::polar (1.0, -2.0 * kPi * 4.0 * (first + (double) i * hopSeconds));
            return std::arg (c) * 180.0 / kPi;
        };
        double apart = phase (bass, 0.001, 0.75 + 0.005) - phase (treble, 0.001, 0.75 + 0.002);
        apart -= 360.0 * std::floor (apart / 360.0);
        near (text ("Depth %.0f: 100 Hz against 5 kHz, degrees", depth), apart, 180.0, 5.0);
        between (text ("Depth %.0f: level at the crossover over the cycle, dB", depth), db (high (middle) / low (middle)), 0.0, 3.0);
        between (text ("Depth %.0f: tremolo of 100 Hz, dB", depth), db (high (bass) / low (bass)), depth > 90.0 ? 14.0 : 10.0, 40.0);
        // Gains of 1.41 times the cosine of 45 degrees (1 - depth wave): the loudest is known.
        near (text ("Depth %.0f: loudest 5 kHz, dB", depth), db (high (treble)), db (std::sqrt (2.0) * std::cos (0.25 * kPi * (1.0 - depth / 100.0)) * 0.9903), 0.15);
    }
    {
        Unit u ("crossover-tremolo");
        u.set ("speed", 1).set ("wave", 100).set ("duty", 30).set ("depth", 100);
        u.settle();
        const Track t = follow (u.run (sine (144000, kRate, 100.0, 0.1)).l, kRate, 100.0, 1, 48, 48000);
        std::vector<double> g; for (const auto& v : t.v) g.push_back (std::abs (v) / 0.1);
        int open = 0; for (int i = 0; i < 1000; ++i) open += g[(size_t) i] > 0.7;
        near ("Wave 100, Duty 30: lows up for, share of the period", open / 1000.0, 0.30, 0.02);
        near ("Wave 100: lows at their loudest, dB", db (high (g)), 3.01 - 0.09, 0.15);
        u.set ("mix", 0);
        near ("Mix 0: nothing done, dB", db (std::abs (response (u, 100.0))), 0.0, 0.001);
        Unit v ("crossover-tremolo");
        v.set ("phase", 180).set ("depth", 100).set ("speed", 2).settle();
        const Stereo y = v.run (sine (96000, kRate, 100.0, 0.1));
        const Track l = follow (y.l, kRate, 100.0, 1, 48, 48000), r = follow (y.r, kRate, 100.0, 1, 48, 48000);
        double worst = 0.0; for (size_t i = 0; i < 900; ++i) worst = std::max (worst, std::abs (std::norm (l.v[i]) + std::norm (r.v[i]) - 0.02));
        between ("Stereo Phase 180: power of both sides constant, error of one", worst / 0.02, 0.0, 0.05);
    }
}

void steps()
{
    std::printf ("--- step tremolo\n");
    // One step of n pulses, the other three muted, two beats per second.
    for (int n : { 1, 2, 3, 6, 11, 16 })
    {
        Unit u ("step-tremolo");
        u.set ("level", 0).set ("pattern", 1).set ("speed", 1).set ("edge", 1);
        for (int i = 1; i <= 4; ++i) u.set ("step" + std::to_string (i), i == 2 ? n + 2 : 0);
        const auto g = gains (u, 4.0).l;
        yes (text ("a step set to %.0f: pulses in its beat", n), (int) crossings (g, 0.5, true).size() == n && low (std::vector<double> (g.begin(), g.begin() + 47990)) < 1.0e-6);
    }
    {
        // Full and Mute in turns: every edge sits on a beat.
        Unit u ("step-tremolo");
        const double hz = 3.7;
        u.set ("level", 0).set ("pattern", 1).set ("speed", hz).set ("edge", 0.5).set ("step1", 2).set ("step2", 0).set ("step3", 2).set ("step4", 0);
        const auto g = gains (u, 6.0).l;
        auto edges = crossings (g, 0.5, true); for (double t : crossings (g, 0.5, false)) edges.push_back (t);
        std::sort (edges.begin(), edges.end());
        double worst = 0.0; for (size_t i = 1; i < edges.size(); ++i) worst = std::max (worst, std::abs (edges[i] - edges[i - 1] - kRate / (float) hz));
        between ("step lengths against the beat, worst error in samples", worst, 0.0, 1.0);
        yes ("steps counted in 6 s", edges.size() == 22);
    }
    {
        Unit u ("step-tremolo");
        u.set ("level", 0).set ("pattern", 1).set ("speed", 4).set ("step1", 2).set ("step2", 1).set ("step3", 0).set ("step4", 0);
        const auto up = crossings (gains (u, 6.0).l, 0.5, true);
        near ("Skip on one step: the bar lasts, beats", (up.back() - up.front()) / (double) (up.size() - 1) / (kRate / 4.0), 3.0, 0.001);
        u.set ("step1", 1).set ("step3", 1).set ("step4", 1);
        near ("Skip on every step: sound passes", low (gains (u, 1.0).l), 1.0, 1.0e-6);
        u.set ("pattern", 0);
        const auto plain = crossings (gains (u, 6.0).l, 0.5, true);
        near ("Pattern off: one pulse per beat, Hz", (double) (plain.size() - 1) * kRate / (plain.back() - plain.front()), 4.0, 0.001);
    }
    for (double ms : { 0.2, 2.0, 20.0 })
    {
        Unit u ("step-tremolo");
        u.set ("level", 0).set ("speed", 1).set ("edge", ms);
        const auto g = gains (u, 1.4).l;
        within (text ("edge of %.1f ms, 10 to 90 %%", ms), (crossings (g, 0.1, false).front() - crossings (g, 0.9, false).front()) / kRate * 1000.0, ms, 10.0);
        between (text ("edge of %.1f ms: largest step between two samples", ms), [&g] { double d = 0.0; for (size_t i = 1; i < g.size(); ++i) d = std::max (d, std::abs (g[i] - g[i - 1])); return d; }(), 0.0, 1.3 / (ms * 48.0));
    }
    for (int wave = 0; wave < 5; ++wave)
        for (double duty : { 20.0, 50.0, 80.0 })
        {
            Unit u ("step-tremolo");
            u.set ("level", 0).set ("speed", 0.5).set ("edge", 0.2).set ("wave", wave).set ("duty", duty);
            near ("wave " + std::to_string (wave) + text (", Duty %.0f: above half its height, share", duty), shareAbove (gains (u, 4.0).l, 0.5, 96000, 96000), duty / 100.0, 0.003);
        }
    {
        // The plain shapes at Duty 50 against their formulas.
        const std::function<double (double)> shape[5] {
            [] (double p) { return p < 0.5 ? 1.0 : 0.0; }, [] (double p) { return 0.5 + 0.5 * std::sin (2.0 * kPi * p); },
            [] (double p) { return p < 0.25 ? 0.5 + 2.0 * p : (p < 0.75 ? 1.5 - 2.0 * p : 2.0 * p - 1.5); }, [] (double p) { return p; }, [] (double p) { return 1.0 - p; } };
        for (int wave = 0; wave < 5; ++wave)
        {
            Unit u ("step-tremolo");
            u.set ("level", 0).set ("speed", 0.5).set ("edge", 0.2).set ("wave", wave);
            const auto g = gains (u, 4.0).l;
            double worst = 0.0;
            for (int i = 200; i < 95800; ++i) if (std::abs (i - 48000) > 200) worst = std::max (worst, std::abs (g[(size_t) (96000 + i)] - shape[wave] (i / 96000.0)));
            between ("wave " + std::to_string (wave) + ": distance from its formula", worst, 0.0, 0.002);
        }
        Unit u ("step-tremolo");
        u.set ("level", 0).set ("speed", 0.5).set ("edge", 0.2).set ("wave", 5);
        const auto g = gains (u, 2.0).l;
        double worst = 0.0;
        for (int k = 0; k < 4; ++k) worst = std::max (worst, std::abs (g[(size_t) (6000 + 24000 * k)] - std::pow (0.5, k)) + g[(size_t) (18000 + 24000 * k)]);
        between ("Echo: four repeats, each half of the last", worst, 0.0, 1.0e-6);
    }
    {
        Unit u ("step-tremolo");
        u.set ("level", 0).set ("depth", 60).set ("speed", 1);
        near ("Depth 60: quietest gain", low (gains (u, 1.0).l), 0.4, 1.0e-6);
        u.set ("depth", 100).set ("spread", 180);
        const Gains s = gains (u, 2.0);
        double worst = 0.0; for (size_t i = 0; i < s.l.size(); ++i) worst = std::max (worst, std::abs (s.l[i] + s.r[i] - 1.0));
        between ("Spread 180: the sides take turns, error", worst, 0.0, 1.0e-6);
        // The pattern starts with the song: at bar five the first step sounds.
        Unit v ("step-tremolo");
        v.set ("level", 0).set ("pattern", 1).set ("note", 10).set ("step1", 2).set ("step2", 0).set ("step3", 0).set ("step4", 0).tempo (90.0, true);
        const auto up = crossings (gains (v, 14.0).l, 0.5, true);
        const double bar = 4.0 * 60.0 / 90.0 * kRate;
        near ("Note 1/4: the pattern begins on the bar, ms", 1000.0 / kRate * (up.back() - std::round (up.back() / bar) * bar), 1.0, 1.0);
    }
}
} // namespace

int main()
{
    tremPan();
    crossover();
    steps();
    return finish();
}
