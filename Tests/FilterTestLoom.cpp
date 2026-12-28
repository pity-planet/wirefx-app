// The eight resonators and their sequencer. Bells: numbers of the specification and the
// core solver with a second copy of the parts. Envelopes: measured on the sound of a tone
// that sits on one band.
#include "FilterTestMotion.h"
#include "../Source/dsp/effects/filter/LoomCircuit.h"

using namespace filtertest;
using namespace mr;

namespace
{
const char* const kId = "filter.resonator-bank";
std::string band (int k) { return "band" + std::to_string (k); }
Subject& only (Subject& u, int k) { for (int i = 1; i <= 8; ++i) u.set (band (i), i == k ? 100.0 : 0.0); return u; }

// One resonator from the parts list in farads and ohms, op-amp ideal.
Response reference (double farads, double input, double shunt, double feedback, double mids, const double* second, double shift, double shiftSwitch)
{
    circuit::Circuit c;
    c.input ("in"); c.R ("in", "n", input); c.R ("n", "0", shunt); c.C ("n", "m", farads); c.C ("n", "o", farads); c.R ("m", "o", feedback); c.opampIdeal ("0", "m", "o");
    if (mids > 0.0) { c.R ("in", "n", second[0] + 500.0); c.R ("n", "0", second[1] + 500.0); c.R ("m", "o", second[2] + 500.0); }
    if (shift > 0.0) { c.R ("n", "0", (1820.0 + shiftSwitch) / shift); c.R ("m", "o", 267.5e3 / shift); }
    c.output ("o");
    constexpr double fs = 384000.0;
    if (! c.prepare (fs)) { yes ("reference circuit", false); std::exit (1); }
    Signal h (384000);
    for (size_t i = 0; i < h.size(); ++i) h[i] = (float) (c.process (i == 0 ? 0.01 : 0.0) / 0.01);
    return Response (std::move (h), fs);
}

void bells()
{
    std::puts ("--- filter.resonator-bank: the bells, one slider up at a time");
    static constexpr double mids[] { 200, 300, 450, 675, 1000, 1500, 2200, 3400 }, bass[] { 110, 160, 240, 350, 525, 775, 1200, 1800 };
    static constexpr double hz[] { 200.6, 304.6, 457.5, 692.5, 1038.7, 1560.1, 2347.3, 3474.0 }, full[] { 271, 399, 594, 888, 1332, 1990, 2991, 4420 }, gain[] { 7.1, 7.1, 6.9, 7.1, 7.1, 7.0, 6.9, 6.8 };
    static constexpr double bassHz[] { 0, 161.2, 239.0, 354.2, 531.5, 791.0, 1194.2, 1756.2 }, bassQ[] { 0, 6.71, 6.66, 6.75, 6.75, 6.75, 6.71, 6.71 }, bassGain[] { 5.7, 5.4, 5.3, 5.5, 5.7, 5.6, 5.5, 5.5 };
    // Input, shunt, feedback and capacitor of each band, then the three resistors of the Mids switches.
    static constexpr double parts[8][4] { { 21.5e3, 665, 97.6e3, 1.0e-7 }, { 52.3e3, 1580, 360e3, 6.8e-8 }, { 51.1e3, 1540, 340e3, 4.7e-8 }, { 48.7e3, 1430, 324e3, 3.3e-8 }, { 47.5e3, 1430, 324e3, 2.2e-8 }, { 47.5e3, 1400, 316e3, 1.5e-8 }, { 47.5e3, 1400, 309e3, 1.0e-8 }, { 47.5e3, 1400, 309e3, 6.8e-9 } };
    static constexpr double second[8][3] { { 0, 0, 0 }, { 34.8e3, 562, 130e3 }, { 34e3, 536, 124e3 }, { 30.9e3, 464, 118e3 }, { 31.6e3, 464, 118e3 }, { 30.9e3, 442, 115e3 }, { 30.9e3, 442, 115e3 }, { 30.9e3, 442, 113e3 } };

    Subject u (kId);
    u.set ("pattern", 1).set ("level", 0.0);
    // The resonators' output gain is ours; band 5 sets it, all others have to agree.
    const double makeup = Response (only (u, 5)).peak (800.0, 1300.0).db - gain[4];
    near ("output gain of the resonators, dB", makeup, 7.96, 0.1);
    for (int k = 0; k < 8; ++k)
    {
        const bool right = k % 2 == 1;
        const std::string who = "band " + std::to_string (k + 1);
        u.set ("voicing", 0);
        const Response block (only (u, k + 1), right);
        const auto p = block.peak (hz[k] / 1.6, hz[k] * 1.6);
        share (who + ", Mids: centre against the label, Hz", p.hz, mids[k], 7.0);
        share ("  against the calculated centre", p.hz, hz[k], 2.0);
        between ("  Q", p.q, 6.15 * 0.95, 6.8 * 1.05);
        near ("  gain, dB", p.db - makeup, gain[k], 0.25);
        const Response core = reference (parts[k][3], parts[k][0], parts[k][1], parts[k][2], k == 0 ? 0.0 : 1.0, second[k], 0.0, 500.0);
        double worst = 0.0;
        for (double f = 60.0; f < 9000.0; f *= 1.21) worst = std::max (worst, std::abs (block.gainDb (f) - makeup - core.gainDb (f)));
        between ("  whole curve against the core solver, 60 Hz to 9 kHz, dB", worst, 0.0, 0.25);
        // Shift fully on, from the same formula the block uses.
        const auto up = reference (parts[k][3], parts[k][0], parts[k][1], parts[k][2], k == 0 ? 0.0 : 1.0, second[k], 1.0, k == 0 ? 85.0 : 500.0).peak (full[k] / 1.5, full[k] * 1.5);
        share ("  shift fully on: core solver, Hz", up.hz, full[k], 1.5);
        share ("  shift fully on: formula of the block, Hz", filter::bellShape (k, 1.0, 1.0).hz, up.hz, 0.5);

        u.set ("voicing", 1);
        if (k == 0) continue;
        const auto b = Response (u, right).peak (bassHz[k] / 1.6, bassHz[k] * 1.6);
        share ("  Bass: centre against the label, Hz", b.hz, bass[k], 4.0);
        share ("  Bass: against the calculated centre", b.hz, bassHz[k], 1.0);
        share ("  Bass: Q", b.q, bassQ[k], 5.0); near ("  Bass: gain, dB", b.db - makeup, bassGain[k], 0.25);
    }
    {
        const Response low (only (u, 1));
        near ("band 1 in Bass is a low-pass: gain at 10 Hz, dB", low.gainDb (10.0) - makeup, bassGain[0], 0.2);
        near ("  at its corner of 82.7 Hz", low.gainDb (82.7) - low.gainDb (5.0), -3.01, 0.15);
        near ("  a decade above", low.gainDb (827.0) - low.gainDb (5.0), -10.0 * std::log10 (101.0), 0.2);
    }
    u.set ("voicing", 0);
    {
        // All sliders up: eight separate bells, one after the other in frequency, on their own sides.
        for (int k = 1; k <= 8; ++k) u.set (band (k), 100.0);
        const Response l (u), r (u, true);
        int peaks = 0; double before = -200.0, now = -200.0;
        for (double f = 120.0; f < 6000.0; f *= 1.004)
        {
            const double v = 10.0 * std::log10 (std::norm (l.at (f)) + std::norm (r.at (f)));
            if (now > before && now > v) ++peaks;
            before = now; now = v;
        }
        near ("bells in the spectrum with all sliders up", peaks, 8, 0.0);
        for (int k = 1; k <= 8; ++k) u.set (band (k), k % 2 == 0 ? 100.0 : 0.0);
        const Pair even = u.settle().run (noise (24000, 0.3, 4));
        between ("only even bands up: left against right, dB", db (rms (even.l, 0, 24000) / rms (even.r, 0, 24000)), -400.0, -80.0);
        // Spread closed: both sides carry all bands, as loud as each was on its own side.
        const Pair closed = u.set ("spread", 0.0).settle().run (noise (24000, 0.3, 4));
        between ("Spread 0, only even bands up: left against right, dB", std::abs (db (rms (closed.l, 0, 24000) / rms (closed.r, 0, 24000))), 0.0, 0.001);
        near ("  against the right side with Spread open, dB", db (rms (closed.r, 0, 24000) / rms (even.r, 0, 24000)), 0.0, 0.001);
        const Pair partly = u.set ("spread", 5.0).settle().run (noise (24000, 0.3, 4));
        near ("Spread 5: the far side at half, dB", db (rms (partly.l, 0, 24000) / rms (partly.r, 0, 24000)), -6.02, 0.01);
        u.set ("spread", 10.0);
        // One channel goes in: a sound on the right only reaches the bands on the left at half its size.
        for (int k = 1; k <= 8; ++k) u.set (band (k), 100.0);
        const Signal s = noise (24000, 0.05, 6), none (24000, 0.0f);
        const Pair both = u.settle().run (s, s), one = u.settle().run (none, s);
        near ("input on the right side only: odd bands on the left, dB", db (rms (one.l, 0, 24000) / rms (both.l, 0, 24000)), -6.02, 0.05);
        near ("Mix 0 and Drive 3: the input as it was, dB", Response (u.set ("mix", 0.0)).gainDb (1000.0), 0.0, 0.05);
        u.set ("mix", 100.0);
    }
    {
        // The pair of transistors: tanh of the voltage over 101 times twice the thermal voltage.
        only (u, 5);
        const double amp = 0.55, volts = amp * kVolts * fromDb (gain[4]), limit = 2.0 * 0.02585 * 101.0;
        const Signal out = u.settle().run (sine (24000, 48000.0, 1038.7, amp)).l;
        double want = 0.0; for (int i = 0; i < 4096; ++i) { const double a = 2.0 * kPi * i / 4096.0; want += 2.0 / 4096.0 * std::sin (a) * limit * std::tanh (volts * std::sin (a) / limit); }
        near ("loud tone on a band: fundamental, dB against the tanh worked out by hand", db (amplitude (out, 12000, 12000, 48000.0, 1038.7) * kVolts / fromDb (makeup) / want), 0.0, 0.15);
        near ("  a volt goes through unbent, dB", db (std::tanh (1.0 / limit) * limit), 0.0, 0.15);
    }
}

// Size of a tone on band 5 over time, in portions of one period of the tone.
struct Envelope { std::vector<double> level; double seconds; };
Envelope envelopeOf (Subject& u, double seconds)
{
    constexpr int period = 48;                  // 1 kHz
    const Signal out = u.settle().run (sine ((int) (seconds * 48000.0), 48000.0, 1000.0, 0.02)).l;
    Envelope e { {}, (double) period / 48000.0 };
    for (int at = 0; at + period <= (int) out.size(); at += period) e.level.push_back (std::sqrt (2.0) * rms (out, at, period));
    return e;
}

void sequencer()
{
    std::puts ("--- filter.resonator-bank: the sequencer");
    Subject u (kId);
    u.set ("level", 0.0);
    only (u, 5);
    {
        const Envelope still = envelopeOf (u.set ("pattern", 1).set ("rate", 5.0), 3.0);
        double lo = 1.0e9, hi = 0.0; for (size_t i = 100; i < still.level.size(); ++i) { lo = std::min (lo, still.level[i]); hi = std::max (hi, still.level[i]); }
        between ("Pattern 1: level of a tone moves by, dB", db (hi / lo), 0.0, 0.01);
    }
    for (int p = 2; p <= 12; ++p)
    {
        // Every pattern plays every band, repeats after 16 steps, and leaves gaps.
        double least = 1.0e9, contrast = 1.0e9;
        for (int k = 0; k < 8; ++k)
        {
            static constexpr double hz[] { 200.6, 304.6, 457.5, 692.5, 1038.7, 1560.1, 2347.3, 3474.0 };
            only (u, k + 1).set ("pattern", p).set ("rate", 20.0).set ("envelope", 0.0);
            const Pair out = u.settle().run (sine (38400 + 9600, 48000.0, hz[k], 0.02));
            const Signal& s = k % 2 ? out.r : out.l;
            double loudest = 0.0, softest = 1.0e9;
            for (int at = 0; at + 480 <= 38400; at += 480) { const double v = rms (s, at, 480); loudest = std::max (loudest, v); softest = std::min (softest, v); }
            least = std::min (least, loudest / 0.02); contrast = std::min (contrast, loudest / std::max (softest, 1.0e-12));
        }
        between ("Pattern " + std::to_string (p) + ": the quietest band still reaches, gain", least, 0.6, 10.0);
        between ("  every band falls silent in between by at least, dB", db (contrast), 40.0, 400.0);
    }
    only (u, 5).set ("pattern", 2);              // band 5 has steps 5 and 11 of 16
    {
        // Choppy envelope: distance between its starts.
        const Envelope e = envelopeOf (u.set ("rate", 4.0).set ("envelope", 0.0), 9.0);
        std::vector<double> starts;
        const double top = *std::max_element (e.level.begin(), e.level.end());
        for (size_t i = 1; i < e.level.size(); ++i) if (e.level[i - 1] < 0.5 * top && e.level[i] >= 0.5 * top) starts.push_back ((double) i * e.seconds);
        between ("starts in 9 s at 4 steps per second", (double) starts.size(), 4, 5);
        share ("step 5 to step 11, s", starts[1] - starts[0], 1.5, 0.5);
        share ("  the same step a round later, s", starts[2] - starts[0], 4.0, 0.3);
    }
    {
        // Backwards the first of the two comes after 6 steps instead of 4, counted from the first step.
        const auto first = [&] (int way)
        {
            const Envelope e = envelopeOf (u.set ("direction", way).set ("rate", 4.0).set ("envelope", 0.0), 3.0);
            const double top = *std::max_element (e.level.begin(), e.level.end());
            size_t i = 1; while (i < e.level.size() && e.level[i] < 0.5 * top) ++i;
            return (double) i * e.seconds;
        };
        near ("Direction Forward: band 5 first heard after, s", first (0), 1.0, 0.03);
        near ("Direction Backward, s", first (1), 1.5, 0.03);
        u.set ("direction", 0);
    }
    // Rise from a tenth to nine tenths and fall back, on the first note.
    const auto times = [&] (double envelope, double rate)
    {
        const Envelope e = envelopeOf (u.set ("rate", rate).set ("envelope", envelope), 8.0 / rate);
        const size_t top = (size_t) (std::max_element (e.level.begin(), e.level.end()) - e.level.begin());
        const auto when = [&] (double part, int dir) { size_t i = top; while (i > 0 && i + 1 < e.level.size() && e.level[i] > part * e.level[top]) i += (size_t) dir; return (double) i * e.seconds; };
        return std::pair { (when (0.9, -1) - when (0.1, -1)) * rate, (when (0.1, 1) - when (0.9, 1)) * rate };    // in steps
    };
    const auto chop = times (0.0, 4.0), sharp = times (2.0, 4.0), even = times (5.0, 4.0), blend = times (6.0, 4.0), reverse = times (8.0, 4.0);
    std::printf ("      rise and fall in steps: 0 %.2f %.2f, 2 %.2f %.2f, 5 %.2f %.2f, 6 %.2f %.2f, 8 %.2f %.2f\n", chop.first, chop.second, sharp.first, sharp.second, even.first, even.second, blend.first, blend.second, reverse.first, reverse.second);
    between ("Envelope 0 is choppier than 2: fall against fall", sharp.second / chop.second, 3.0, 8.0);
    between ("Envelope 2: fall against rise", sharp.second / std::max (sharp.first, 0.004), 10.0, 1000.0);
    share ("Envelope 5: rise and fall take the same time, ratio", even.first / even.second, 1.0, 6.0);
    between ("Envelope 6: longer than 5, so that steps run into each other", blend.first / even.first, 1.6, 2.4);
    between ("Envelope 8: rise against fall", reverse.first / std::max (reverse.second, 0.004), 5.0, 1000.0);
    {
        const auto fast = times (5.0, 8.0);
        share ("twice the rate: the same envelope in steps", fast.first, even.first, 10.0);
    }
}

void shift()
{
    std::puts ("--- filter.resonator-bank: the shift");
    Subject u (kId);
    only (u, 8).set ("pattern", 1).set ("level", 0.0).set ("lfo", 1.0);
    const Path p { 2800.0, 5200.0, 480, 1.0e-3, true };
    for (const auto& [rate, seconds] : { std::pair (0.08, 26.0), std::pair (0.5, 20.0), std::pair (20.0, 2.0) })
    {
        // The centre of the top band, read every ten milliseconds, or every one at 20 Hz.
        const Path q { p.lo, p.hi, rate > 10.0 ? 240 : 480, p.amp, true };
        const auto path = trace (u.set ("lfoRate", rate), Signal ((size_t) (seconds * 48000.0), 0.0f), q);
        const auto [lo, hi] = std::minmax_element (path.begin(), path.end());
        const double middle = 0.5 * (*lo + *hi);
        double first = -1.0, last = -1.0; int cycles = -1;
        for (size_t i = 1; i < path.size(); ++i) if (path[i - 1] < middle && path[i] >= middle) { last = (double) (i - 1) + (middle - path[i - 1]) / (path[i] - path[i - 1]); if (first < 0.0) first = last; ++cycles; }
        share ("Shift Rate " + std::to_string (rate).substr (0, 5) + ": cycles per second", cycles / ((last - first) * q.apart / 48000.0), rate, rate < 0.1 ? 2.0 : 1.0);
        if (rate < 1.0) { share ("  lowest centre, Hz", std::exp2 (*lo), 3474.0, 1.0); share ("  highest centre, Hz", std::exp2 (*hi), 4420.0, 1.0); }
    }
    Subject d (kId);
    between ("folded harmonics of 1 kHz at -20 dBFS, dB", aliasDb (d.set ("pattern", 1), 1000.0, -20.0), -400.0, -80.0);
    Subject loud (kId);
    between ("  with Drive at 8", aliasDb (loud.set ("pattern", 1).set ("drive", 8.0), 1000.0, -20.0), -400.0, -60.0);
    Subject c (kId);
    between ("share of one core, both sides, %", cost (c.set ("lfo", 1.0)), 0.0, 6.0);
}
} // namespace

int main()
{
    bells(); sequencer(); shift();
    contract (kId, true);
    return finish();
}
