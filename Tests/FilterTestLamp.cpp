// The filter with a lamp and two photocells. The curves are compared with the
// transfer function of the drawing, solved by hand below; detector, lamp and cell are
// checked on their own parts.
#include "FilterTestTools.h"
#include "../Source/dsp/effects/filter/OptoCircuit.h"

using namespace filtertest;
using namespace mr;

namespace
{
constexpr double kDark = 1.0 / (1.0 / 220.0e3 + 1.0 / 10.0e6); // integrator resistor with the cell in the dark

struct Curve { Complex lp, bp, hp; };
// Outputs over the input stage's output, ideal op-amps. rp: 12 k plus the peak pot.
//   A2-: hp / 22 k + lp / 22 k          A2+: a / 4.7 k + bp / rp
Curve filterCurve (double hz, double ohms, double farads, double rp)
{
    const Complex s (0.0, 2.0 * kPi * hz), w = 1.0 / (s * ohms * farads);
    const double v = 1.0 / (1.0 / 4700.0 + 1.0 / rp), fromInput = 2.0 * v / 4700.0, fromBand = 2.0 * v / rp;
    // hp = fromInput a + fromBand bp - lp,  bp = -w hp,  lp = w w hp
    const Complex hp = fromInput / (1.0 + fromBand * w + w * w);
    return { w * w * hp, -w * hp, hp };
}
// The input stage: 4.7 uF, 3.3 k and the gain pot into 120 k, 10 pF across it. A loss in the
// middle of the band is given back at the block's output.
Complex inputCurve (double hz, double pot)
{
    const Complex s (0.0, 2.0 * kPi * hz);
    return -(120.0e3 / (1.0 + s * 120.0e3 * 10.0e-12)) / (pot + 3300.0 + 1.0 / (s * 4.7e-6)) * std::max (1.0, (pot + 3300.0) / 120.0e3);
}
double audio (double t) { return t < 0.5 ? 0.3 * t : 0.15 + 1.7 * (t - 0.5); }
} // namespace

int main()
{
    Subject u ("filter.env-opto");
    u.set ("level", 0.0);

    std::puts ("--- photocells in the dark: the whole curve");
    for (int range : { 0, 1 }) for (double peak : { 0.0, 5.0, 10.0 })
    {
        const double farads = range == 0 ? 4.0e-9 : 1.8e-9, rp = 12.0e3 + 150.0e3 * audio (peak / 10.0), pot = 1.0e6 * audio (0.4);
        double worst = 0.0;
        for (int mode : { 0, 1, 2 })
        {
            // Quiet enough to leave the lamp off.
            const Response r (u.set ("range", range).set ("peak", peak).set ("mode", mode).set ("gain", 6.0), false, 1.0, 2.0e-4);
            for (double hz : { 60.0, 150.0, 185.0, 300.0, 411.0, 1000.0, 4000.0 })
            {
                const Curve c = filterCurve (hz, kDark, farads, rp);
                const Complex want = inputCurve (hz, pot) * (mode == 0 ? c.lp : (mode == 1 ? c.bp : c.hp));
                worst = std::max (worst, std::abs (r.gainDb (hz) - db (std::abs (want))));
            }
        }
        between (std::string (range == 0 ? "Low" : "High") + " range, Peak " + std::to_string ((int) peak) + ": three outputs, seven frequencies, dB", worst, 0.0, 0.1);
    }
    u.set ("mode", 1).set ("peak", 10.0).set ("gain", 6.0);
    share ("band-pass centre, High range, Hz", Response (u.set ("range", 1), false, 1.0, 2.0e-4).peak (250.0, 700.0).hz, 411.0, 3.0);
    share ("band-pass centre, Low range, Hz", Response (u.set ("range", 0), false, 1.0, 2.0e-4).peak (110.0, 300.0).hz, 185.0, 3.0);

    std::puts ("--- one milliampere through the lamp");
    {
        // The Frequency knob adds 0.2 mA per mark: at 5 the cells are at 30 k.
        u.set ("range", 1).set ("offset", 5.0);
        const double gainAt[] { 8.1, 25.3, 30.7 }, q[] { 1.8, 9.6, 16.7 };
        const double at[] { 0.0, 10.0 * (0.5 + (0.5 - 0.15) / 1.7), 10.0 }; // 0, 75 k and 150 k of the pot
        for (int k = 0; k < 3; ++k)
        {
            const Response r (u.set ("peak", at[k]), false, 1.0, 1.0e-4);
            const auto p = r.peak (2000.0, 5600.0);
            const double stage = db (std::abs (inputCurve (p.hz, 1.0e6 * audio (0.4))));
            if (k == 2) share ("band-pass centre, Hz", p.hz, 3349.0, 3.0);
            near ("peak over the input stage, pot at " + std::to_string (75 * k) + " k, dB", p.db - stage, gainAt[k], 0.4);
            share ("  Q", p.q, q[k], 6.0);
        }
        const Response low (u.set ("mode", 0), false, 1.0, 1.0e-4);
        near ("low-pass, pass band over the input stage, Peak full, dB", low.gainDb (200.0) - db (std::abs (inputCurve (200.0, 1.0e6 * audio (0.4)))), 5.8, 0.2);
        u.set ("offset", 0.0);
    }
    // What the input stage takes away, 18.4 dB at Gain 0, the block gives back behind the
    // filter; what it adds is heard.
    for (const auto& [knob, want] : { std::pair (0.0, 0.0), std::pair (2.0, 0.0), std::pair (10.0, 31.2) })
    {
        // High-pass far above the centre passes the input stage times 2 rp / (rp + 4.7 k).
        const Response r (u.set ("mode", 2).set ("range", 0).set ("peak", 0.0).set ("gain", knob), false, 1.0, 2.0e-5);
        const Curve c = filterCurve (1000.0, kDark, 4.0e-9, 12.0e3);
        near ("input stage at Gain " + std::to_string ((int) knob) + ", dB", r.gainDb (1000.0) - db (std::abs (c.hp)), want, 0.3);
    }

    {
        // The detector does hear the loss: at Gain 0 a tone lights the lamp as one 18.2 dB
        // softer does at Gain 6, where the stage takes 0.2 dB away.
        const auto lamp = [] (double knob, double amp) { Subject v ("filter.env-opto"); v.set ("gain", knob).settle(); v.run (sine (48000, 48000.0, 400.0, amp)); return (double) v.fx().readout (0); };
        const double low = lamp (0.0, 0.08), high = lamp (6.0, 0.08 * fromDb (-18.2));
        between ("lamp at Gain 0 with a tone of -22 dBFS, mA", low, 0.3, 3.0);
        share ("  the same at Gain 6 with a tone 18.2 dB softer, mA", high, low, 3.0);
    }

    std::puts ("--- detector and lamp driver");
    {
        filter::LampDetector d;
        const double fs = 48000.0;
        d.prepare (fs);
        d.setDown (false); d.setEnvelope (2.0); near ("lamp resistor, Drive Up, 2 V of envelope, V", d.lampVolts(), 2.0, 0.05);
        d.setDown (true);  d.setEnvelope (2.0); near ("lamp resistor, Drive Down, 2 V of envelope, V", d.lampVolts(), 5.2, 0.05);
        d.prepare (fs); d.setEnvelope (5.0);
        int n = 0;
        while (d.envelope() > 0.0 && n < 48000) { d.process (0.0); ++n; }
        share ("envelope from 5 V to nothing, ms", 1000.0 * n / fs, 97.6, 5.0);
        for (int i = 0; i < 48000; ++i) d.process (0.0);
        between ("  and it is held there, V", d.envelope(), -0.1, 0.0);
        // Attack: a step in the rectified direction, far into the rectifier's limit of 7.4 V.
        d.prepare (fs);
        n = 0;
        while (d.envelope() < 7.4 * 0.6321 && n < 4800) { d.process (-6.0); ++n; }
        share ("attack to 63 %, ms", 1000.0 * n / fs, 1.55, 5.0);
        // The bleed to -9 V takes a fixed bit off every envelope, so compare how much each
        // grows from 20 to 40 mV: 1 M over 22 k, and over 22 k beside 12 k.
        const auto top = [&] (bool way, double amp)
        {
            d.prepare (fs); d.setDown (way);
            double most = 0.0;
            for (int i = 0; i < 24000; ++i) { const double e = d.process (amp * std::sin (2.0 * kPi * 440.0 * i / fs)); if (i > 12000) most = std::max (most, e); }
            return most;
        };
        const double up = top (false, 0.04) - top (false, 0.02), down = top (true, 0.04) - top (true, 0.02);
        between ("rectifier gain, Drive Up, less what 330 ohm cannot deliver", up / 0.02, 0.8 * 1000.0 / 22.0, 1000.0 / 22.0);
        share ("Drive Down hears more by", down / up, (1.0 / 22.0 + 1.0 / 12.0) / (1.0 / 22.0), 5.0);
    }
    std::puts ("--- photocell");
    {
        for (const auto& [ma, ohms] : { std::pair (0.2, 400.0e3), std::pair (0.5, 90.0e3), std::pair (1.0, 30.0e3), std::pair (3.0, 10.0e3), std::pair (10.0, 4.0e3), std::pair (40.0, 1.3e3) })
            share ("steady resistance at " + std::to_string (ma).substr (0, 4) + " mA, ohm", filter::photocellOhms (ma / 1000.0), ohms, 0.1);
        filter::Photocell cell; cell.prepare (48000.0);
        int n = 0; while (cell.process (1.0e-3) < 0.632 / 30.0e3 && n < 48000) ++n;
        share ("on: 63 % of the conductance after, ms", n / 48.0, 2.5, 3.0);
        for (int i = 0; i < 48000; ++i) cell.process (10.0e-3);
        n = 0; while (cell.process (0.0) > 1.0 / 100.0e3 && n < 48000) ++n;
        between ("off: back to 100 k after, ms", n / 48.0, 25.0, 36.0);
    }

    std::puts ("--- sweep and limits");
    {
        // The same phrase, quiet and loud: the peak goes up with the level, and down with Drive Down.
        const auto brightness = [&] (double amp, int drive)
        {
            u.set ("gain", 7.0).set ("peak", 7.0).set ("mode", 1).set ("range", 0).set ("drive", drive).settle();
            const Signal out = u.run (noise (48000, amp, 12)).l;
            double low = 0.0, high = 0.0;
            for (double hz = 100.0; hz < 8000.0; hz *= 1.06) (hz < 900.0 ? low : high) += std::norm (transform (out, 48000.0, hz, 24000, 24000));
            return 10.0 * std::log10 (high / low);
        };
        const double up = brightness (0.2, 0) - brightness (0.003, 0), down = brightness (0.2, 1) - brightness (0.003, 1);
        between ("Drive Up: louder is brighter, dB", up, 6.0, 60.0);
        between ("Drive Down: louder is darker, dB", down, -60.0, -6.0);
        u.set ("gain", 10.0).set ("peak", 10.0).set ("drive", 0).set ("offset", 0.0).settle();
        const Signal loud = u.run (sine (24000, 48000.0, 185.0, 0.7)).l;
        // Squared off at 8 V the fundamental reaches at most 4 / pi times that.
        between ("fundamental of a hopelessly overdriven output, V", amplitude (loud, 12000, 12000, 48000.0, 185.0) * kVolts, 7.0, 8.5 * 4.0 / kPi);
        bool finite = true; for (float x : loud) finite = finite && std::isfinite (x);
        yes ("  finite", finite);
    }
    {
        // Attack and Release stretch the envelope: how long the brightness lasts after a burst.
        const auto lampAfter = [&] (double release)
        {
            u.set ("gain", 8.0).set ("peak", 5.0).set ("attack", 1.5).set ("release", release).settle();
            // Quiet enough not to push the rectifier into its limit, where its coupling
            // capacitor charges up and holds the lamp on, as it would in the pedal.
            Signal s = noise (9600, 0.01, 2); u.run (s);
            Signal quiet ((size_t) 4800, 0.0f); u.run (quiet);
            return (double) u.fx().readout (0);
        };
        const double usual = lampAfter (1.0), slow = lampAfter (4.0);
        between ("lamp current 100 ms after a burst, Release 1, mA", usual, 0.0, 0.1);
        between ("  Release 4", slow, 0.3, 3.0);
        u.set ("release", 1.0).set ("attack", 100.0).set ("gain", 8.0).settle();
        Signal s = noise (480, 0.3, 2); u.run (s);
        between ("lamp current 10 ms into a burst, Attack 100 ms, mA", u.fx().readout (0), 0.0, 1.0);
        u.set ("attack", 1.5).settle(); s = noise (480, 0.3, 2); u.run (s);
        between ("  Attack 1.5 ms", u.fx().readout (0), 1.5, 4.0);
    }
    {
        Subject d ("filter.env-opto");
        between ("folded harmonics of 1 kHz at -20 dBFS, dB", aliasDb (d, 1000.0, -20.0), -400.0, -80.0);
        between ("  at -40 dBFS, where the lamp only just follows", aliasDb (d, 1000.0, -40.0), -400.0, -80.0);
        d.set ("gain", 8.0).set ("peak", 8.0);
        between ("  with Gain and Peak at 8", aliasDb (d, 1000.0, -20.0), -400.0, -60.0);
        between ("share of one core with rails being hit, %", cost (d), 0.0, 6.0);
    }
    {
        // As it comes out of the box the filter has to move with the playing. With Gain at 6
        // and a line level the lamp stays at full brightness for the whole note.
        Subject d ("filter.env-opto");
        between ("defaults, strings at -18 dBFS: fall of the filter within a note, octaves", noteSweep (d, -18.0), 0.5, 4.0);
        between ("defaults, strings at -30 dBFS: fall of the filter within a note, octaves", noteSweep (d, -30.0), 0.5, 4.0);
    }
    contract ("filter.env-opto");
    return finish();
}
