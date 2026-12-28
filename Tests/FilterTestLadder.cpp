// The ladder filter with its envelope follower. Curves against the ladder's transfer
// function written down here, saturation against the closed solution of one stage.
#include "FilterTestTools.h"
#include "../Source/dsp/effects/filter/LadderCircuit.h"

using namespace filtertest;
using namespace mr;

namespace
{
constexpr double kVt = 0.02585, kOutput = 1.0 / 6.0;

double pole (double volts) { return (5.0 - 0.624) / 120.0e3 * std::exp (volts / kVt) / (8.0 * kPi * kVt * 0.1e-6); }
double cutoffVolts (double knob) { return -0.098 + 0.178 * knob / 10.0; }

// Input network, drive stage and the coupling into the ladder.
Complex front (double hz, double drive)
{
    const Complex s (0.0, 2.0 * kPi * hz);
    const double t = drive / 10.0, pot = 50.0e3 * (t < 0.5 ? 0.3 * t : 0.15 + 1.7 * (t - 0.5));
    const Complex in = s * 1.01e6 * 10.0e-9 / (1.0 + s * 1.01e6 * 10.0e-9) / (1.0 + s * 10.0e3 * 470.0e-12);
    return in * (1.0 + pot / 1.5e3);
}
Complex coupling (double hz) { const Complex s (0.0, 2.0 * kPi * hz * 48.0e3 * 0.22e-6); return s / (1.0 + s); }
Complex ladder (double hz, double pole, double k, bool fourPoles)
{
    const Complex s (0.0, std::tan (kPi * hz / 192000.0) / std::tan (kPi * pole / 192000.0)), one = 1.0 + s, all = one * one * one * one + k;
    return fourPoles ? 1.0 / all : one * one / all;
}
// Frequency where the gain has fallen by 3 dB from the pass band.
double corner (const Response& r, double from, double reference)
{
    double lo = from, hi = from;
    while (r.gainDb (hi) > reference - 3.0103) hi *= 1.05;
    lo = hi / 1.05;
    for (int i = 0; i < 40; ++i) { const double mid = std::sqrt (lo * hi); (r.gainDb (mid) > reference - 3.0103 ? lo : hi) = mid; }
    return lo;
}
} // namespace

int main()
{
    Subject u ("filter.env-ladder");
    u.set ("level", 0.0).set ("amount", 0.0).set ("mix", 10.0).set ("drive", 0.0).set ("resonance", 0.0);

    std::puts ("--- small signals: the whole curve");
    // The resonance pot's own law, from its drawing, scaled to a loop gain of 4 at 7.
    const auto amps = [] (double t) { const double low = 3.3e3 + 50.0e3 * t, high = 50.0e3 * (1.0 - t), open = 5.0 * low / (low + high); return (open - 0.6) / (12.0e3 + low * high / (low + high)); };
    for (double cut : { 3.0, 5.5, 8.0 }) for (double res : { 0.0, 4.0, 6.0 }) for (int poles : { 0, 1 })
    {
        const Response r (u.set ("cutoff", cut).set ("resonance", res).set ("poles", poles).set ("drive", 0.0), false, 1.0, 2.0e-3);
        const double p = pole (cutoffVolts (cut)), k = res > 0.0 ? 4.0 * amps (res / 10.0) / amps (0.7) : 0.0;
        double worst = 0.0;
        for (double hz : { 40.0, 100.0, 300.0, 700.0, 1500.0, 4000.0 })
        {
            const Complex want = kOutput * front (hz, 0.0) * coupling (hz) * ladder (hz, p, k, poles == 1);
            if (std::abs (want) > 3.0e-4) worst = std::max (worst, std::abs (r.gainDb (hz) - db (std::abs (want))));
        }
        char name[120]; std::snprintf (name, sizeof name, "cutoff %.1f (pole %.0f Hz), resonance %.0f, %s, dB", cut, p, res, poles == 1 ? "4-pole" : "2-pole");
        between (name, worst, 0.0, 0.1);
    }

    std::puts ("--- numbers of the specification");
    share ("pole at -98 mV, Hz", filter::TransistorLadder::poleHertz (filter::ladderTailAmps (-0.098)), 12.7, 4.0);
    share ("pole at +80 mV, Hz", filter::TransistorLadder::poleHertz (filter::ladderTailAmps (0.080)), 12395.0, 4.0);
    share ("pole at 0 V, Hz", filter::TransistorLadder::poleHertz (filter::ladderTailAmps (0.0)), 561.0, 4.0);
    u.set ("cutoff", 6.5).set ("resonance", 0.0);
    {
        const double p = pole (cutoffVolts (6.5)), pass = db (kOutput);
        share ("four poles: -3 dB point over the pole", corner (Response (u.set ("poles", 1)), 100.0, pass) / p, 0.435, 3.0);
        share ("two-pole tap: -3 dB point over the pole", corner (Response (u.set ("poles", 0)), 100.0, pass) / p, 0.644, 3.0);
        // Loop gain of 3: find the knob, then look at the pass band and the peak.
        double knob = 6.0;
        for (int i = 0; i < 50; ++i) knob += (3.0 - 4.0 * amps (knob / 10.0) / amps (0.7)) * 0.5;
        const Response r (u.set ("poles", 1).set ("resonance", knob));
        const double low = r.gainDb (100.0) - db (std::abs (front (100.0, 0.0) * coupling (100.0)));
        near ("loop gain 3: pass band against none, dB", low - pass, -12.0, 0.5);
        const auto top = r.peak (0.5 * p, 1.6 * p);
        // The specification read its peak against 20 Hz, where the coupling capacitor has
        // already taken 1.9 dB. Against the pass band the formula gives less.
        near ("  peak above the level at 20 Hz, dB", top.db - (r.gainDb (20.0) - db (std::abs (front (20.0, 0.0)))), 17.2, 1.0);
        double formula = 0.0;
        for (double x = 0.7; x < 1.1; x += 0.0005) { const Complex one (1.0, x), square = one * one; formula = std::max (formula, 4.0 / std::abs (square * square + 3.0)); }
        near ("  peak above the pass band, dB", top.db - low, db (formula), 0.1);
    }
    {
        // Oscillation: start a ring, listen a second later.
        const auto rings = [&] (double knob)
        {
            u.set ("cutoff", 6.5).set ("resonance", knob).set ("poles", 1).settle();
            Signal s ((size_t) 96000, 0.0f); s[0] = 0.01f;
            const Signal out = u.run (s).l;
            return rms (out, 90000, 6000);
        };
        between ("resonance at 6.8: silent after two seconds, dB", db (rings (6.8)), -400.0, -95.0);
        between ("resonance at 7.4: singing, dB", db (rings (7.4)), -45.0, 0.0);
        const Signal out = u.settle().run (Signal ((size_t) 96000, 0.0f)).l;
        between ("  even out of silence, dB", db (rms (out, 90000, 6000)), -45.0, 0.0);
        double best = 0.0, where = 0.0;
        for (double hz = 200.0; hz < 5000.0; hz *= 1.003) { const double a = amplitude (out, 72000, 24000, 48000.0, hz); if (a > best) { best = a; where = hz; } }
        share ("  pitch near the pole, Hz", where, pole (cutoffVolts (6.5)), 6.0);
    }
    {
        u.set ("mix", 0.0).set ("resonance", 0.0);
        near ("drive at 10, dry path, dB", Response (u.set ("drive", 10.0), false, 1.0, 2.0e-4).gainDb (1000.0) - db (kOutput), 30.7, 0.3);
        near ("drive at 5 leaves the dry signal as loud as it came, dB", Response (u.set ("drive", 5.0), false, 1.0, 2.0e-4).gainDb (1000.0), 0.0, 0.1);
    }

    std::puts ("--- saturation of one stage");
    {
        // With the input held at zero the first stage discharges alone:
        //   sinh (x) = sinh (x0) exp (-w t),  x = V / 2 Vt,  w = 2 pi pole
        filter::TransistorLadder a;
        const double fs = 192000.0, hz = 500.0, g = std::tan (kPi * hz / fs);
        // Charge it with a long hard drive, then let go.
        for (int i = 0; i < 400000; ++i) a.process (0.15, 0.0, g);
        std::vector<double> second;
        for (int i = 0; i < 4000; ++i) second.push_back (a.process (0.0, 0.0, g).second);
        // Independent: the four equations by small explicit steps.
        double v[4]; for (double& x : v) x = 0.15 / (2.0 * kVt);
        double worst = 0.0;
        const double w = 2.0 * kPi * hz;
        constexpr int fine = 64;
        for (int i = 0; i < 4000; ++i)
        {
            for (int k = 0; k < fine; ++k)
            {
                // The change of input falls half a sample late under the trapezoidal rule.
                const double in = i == 0 && k < fine / 2 ? 0.15 / (2.0 * kVt) : 0.0, h = 1.0 / (fs * fine);
                double before = std::tanh (in), d[4];
                for (int q = 0; q < 4; ++q) { const double t = std::tanh (v[q]); d[q] = w * (before - t); before = t; }
                for (int q = 0; q < 4; ++q) v[q] += h * d[q];
            }
            worst = std::max (worst, std::abs (second[(size_t) i] - v[1] * 2.0 * kVt));
        }
        between ("discharge of the driven ladder against small explicit steps, V of 0.15", worst, 0.0, 5.0e-4);
        // Overdriven, a stage slews: harmonics of the output are those of tanh, odd only.
        u.set ("mix", 10.0).set ("cutoff", 8.0).set ("resonance", 0.0).set ("drive", 8.0).settle();
        const Signal out = u.run (sine (48000, 48000.0, 220.0, 0.2)).l;
        const double one = amplitude (out, 24000, 24000, 48000.0, 220.0), two = amplitude (out, 24000, 24000, 48000.0, 440.0), three = amplitude (out, 24000, 24000, 48000.0, 660.0);
        between ("driven hard: third harmonic, dB", db (three / one), -30.0, -8.0);
        between ("  second harmonic, dB", db (two / one), -400.0, -60.0);
    }

    std::puts ("--- envelope follower");
    for (bool smooth : { false, true })
    {
        filter::HoldFollower f;
        f.prepare (192000.0); f.setSmooth (smooth);
        const auto time = [&] (double from, double to) { f.setHeld (from); int n = 0; while (f.held() > to && n < 2000000) { f.process (0.0); ++n; } return 1000.0 * n / 192000.0; };
        // While the diode conducts the hold capacitor heads for half a volt through 470 k,
        // below that for ground through 2.67 M. Time constants from two readings each.
        const std::string who = smooth ? "Smooth" : "Fast";
        share (who + ": first part, ms", time (8.0, 2.0) / std::log (7.5 / 1.5), smooth ? 125.5 : 22.1, 10.0);
        share (who + ": last part, ms", time (0.5, 0.05) / std::log (10.0), smooth ? 712.9 : 125.5, 10.0);
        // 4.7 k into 1 uF, or into 11: the voltage behind the buffer follows a step.
        f.reset(); f.setSmooth (smooth);
        int n = 0; while (f.value() < (1.0 - std::exp (-1.0)) * 5.0 && n < 100000) { f.setHeld (5.0); f.process (0.0); ++n; }
        share (who + ": glide behind the hold capacitor, ms", 1000.0 * n / 192000.0, smooth ? 51.7 : 4.7, 2.0);
    }
    {
        // Full Amount and a full envelope: five octaves above the knob.
        u.set ("amount", 10.0).set ("mix", 10.0).set ("cutoff", 3.0).set ("resonance", 7.4).set ("drive", 10.0).set ("poles", 1).set ("speed", 1).settle();
        // A loud tone fills the envelope; then listen to the filter singing right after it.
        Signal s = sine (48000, 48000.0, 60.0, 0.5);
        s.resize (48000 + 2400, 0.0f);
        const Signal out = u.run (s).l;
        double best = 0.0, where = 0.0;
        for (double hz = 300.0; hz < 9000.0; hz *= 1.004) { const double a = amplitude (out, 48050, 1024, 48000.0, hz); if (a > best) { best = a; where = hz; } }
        const double rest = pole (cutoffVolts (3.0));
        between ("filter sings above its resting pitch right after a loud tone, octaves", std::log2 (where / rest), 4.3, 5.1);
        u.set ("amount", 0.0).settle();
        const Signal still = u.run (s).l;
        best = 0.0;
        for (double hz = 40.0; hz < 9000.0; hz *= 1.004) { const double a = amplitude (still, 48050, 2300, 48000.0, hz); if (a > best) { best = a; where = hz; } }
        near ("  with Amount at 0 it stays, octaves", std::log2 (where / rest), 0.0, 0.4);
    }
    {
        Subject d ("filter.env-ladder");
        between ("folded harmonics of 1 kHz at -20 dBFS, dB", aliasDb (d, 1000.0, -20.0), -400.0, -80.0);
        between ("share of one core, %", cost (d), 0.0, 6.0);
    }
    {
        // As it comes out of the box the filter has to move with the playing.
        Subject d ("filter.env-ladder");
        between ("defaults, strings at -18 dBFS: fall of the filter within a note, octaves", noteSweep (d, -18.0), 0.5, 4.0);
        between ("defaults, strings at -30 dBFS: fall of the filter within a note, octaves", noteSweep (d, -30.0), 0.5, 4.0);
    }
    contract ("filter.env-ladder");
    return finish();
}
