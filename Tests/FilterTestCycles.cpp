// The filters with a cycle of their own, and the one without: rates, paths, slopes and
// the behaviour at the edge of oscillation.
#include "FilterTestMotion.h"
#include "../Source/dsp/effects/filter/MotionDsp.h"

using namespace filtertest;
using namespace mr;

namespace
{
// Cycles per second of a path, from its first to its last way up through the middle.
double cyclesPerSecond (const std::vector<double>& path, double middle, double secondsPerStep)
{
    double first = -1.0, last = -1.0; int cycles = -1;
    for (size_t i = 1; i < path.size(); ++i)
        if (path[i - 1] < middle && path[i] >= middle) { last = (double) (i - 1) + (middle - path[i - 1]) / (path[i] - path[i - 1]); if (first < 0.0) first = last; ++cycles; }
    return cycles / ((last - first) * secondsPerStep);
}
Signal silence (double seconds) { return Signal ((size_t) (seconds * 48000.0), 0.0f); }

void cycleSweep()
{
    std::puts ("--- filter.lfo-sweep");
    Subject u ("filter.lfo-sweep");
    u.set ("effect", 100.0).set ("depth", 0.0);
    share ("centre at Depth 0, Frequency 50, Hz", Response (u).peak (400.0, 1200.0).hz, 671.0, 3.0);
    share ("  Frequency 0", Response (u.set ("frequency", 0.0)).peak (90.0, 260.0).hz, 150.0, 3.0);
    share ("  Frequency 100", Response (u.set ("frequency", 100.0)).peak (1800.0, 5000.0).hz, 3000.0, 3.0);
    u.set ("frequency", 50.0).set ("depth", 100.0).set ("resonance", 60.0);
    const Path path { 150.0, 4000.0, 480, 1.0e-3, false };
    for (const auto& [rate, seconds] : { std::pair (0.1, 32.0), std::pair (1.6, 10.0), std::pair (10.0, 4.0) })
    {
        const Path q { path.lo, path.hi, rate > 5.0 ? 240 : 480, path.amp, false };
        share ("Rate " + std::to_string (rate).substr (0, 4) + ": cycles per second", cyclesPerSecond (trace (u.set ("rate", rate), silence (seconds), q), std::log2 (671.0), q.apart / 48000.0), rate, 0.5);
    }
    const auto sweep = [&] (int wave) { return trace (u.set ("rate", 0.5).set ("wave", wave), silence (4.0), path); };
    const auto straight = sweep (0), round = sweep (1);
    const auto [lo, hi] = std::minmax_element (straight.begin(), straight.end());
    share ("highest over lowest centre at Depth 100", std::exp2 (*hi - *lo), 9.8, 5.0);
    // Triangle: equal steps in octaves. A quarter cycle takes half a second, 50 readings.
    near ("Triangle, a quarter up: share of the way to the top", (straight[12] - straight[0]) / (straight[49] - straight[0]), 0.25, 0.03);
    near ("Sine: the same place", (round[12] - round[0]) / (round[49] - round[0]), std::sin (kPi / 2.0 * 12.0 / 49.0), 0.03);
    near ("Depth 50: octaves from end to end", [&] { const auto v = trace (u.set ("depth", 50.0), silence (4.0), path); const auto [a, b] = std::minmax_element (v.begin(), v.end()); return *b - *a; }(), 1.65, 0.06);
    between ("level alone does nothing: a loud tone against none, octaves", [&]
    {
        const auto a = trace (u, silence (2.0), path), b = trace (u, sine (96000, 48000.0, 60.0, 0.5), path);
        double worst = 0.0; for (size_t i = 0; i < a.size(); ++i) worst = std::max (worst, std::abs (a[i] - b[i]));
        return worst;
    }(), 0.0, 0.01);
    Subject d ("filter.lfo-sweep");
    between ("share of one core, %", cost (d), 0.0, 2.0);
}

void pulse()
{
    std::puts ("--- filter.lfo-pulse");
    // With the square at 0.1 per second the filter stands still for five seconds, two
    // octaves above the set frequency: 20 Hz times 1000 to the share of the knob times 4.
    Subject u ("filter.lfo-pulse");
    u.set ("speed", 0.1).set ("shape", 3).set ("frequency", 3.0);
    const double corner = 20.0 * std::pow (1000.0, 0.3) * 4.0;
    const auto still = [&] { return Response (u, false, 1.0, 1.0e-3); };
    share ("Q 8: centre, Hz", [&] { u.set ("q", 8.0); return still().peak (corner / 1.6, corner * 1.6).hz; }(), corner, 1.0);
    u.set ("q", 2.0);
    for (int poles : { 0, 1 })
    {
        const double want = poles ? -24.0 : -12.0;
        const std::string who = poles ? "4 poles: " : "2 poles: ";
        u.set ("poles", poles);
        near (who + "LP from 8 to 16 times the corner, dB", [&] { u.set ("type", 0); const auto r = still(); return r.gainDb (corner * 10.0) - r.gainDb (corner * 5.0); }(), want, 0.8);
        near ("  pass band, dB", still().gainDb (30.0), 0.0, 0.1);
        near ("  HP one octave far below, dB", [&] { u.set ("type", 1); const auto r = still(); return r.gainDb (corner / 16.0) - r.gainDb (corner / 8.0); }(), want, 0.5);
        near ("  BP one octave far below, dB", [&] { u.set ("type", 2); const auto r = still(); return r.gainDb (corner / 16.0) - r.gainDb (corner / 8.0); }(), want / 2.0, 0.5);
        const auto notch = [&] { u.set ("type", 3); return still(); }();
        between ("  Notch: depth at the corner, dB", [&] { double least = 0.0; for (double f = corner * 0.99; f < corner * 1.01; f *= 1.0002) least = std::min (least, notch.gainDb (f)); return least; }(), -400.0, -40.0);
        near ("  Notch: far away, dB", 0.5 * (notch.gainDb (20.0) + notch.gainDb (12000.0)), 0.0, 0.2);
    }
    u.set ("poles", 0).set ("type", 0);
    near ("resonance just before it sings, small signal, dB", [&] { u.set ("q", 9.5); return Response (u, false, 4.0, 1.0e-4).peak (corner / 1.2, corner * 1.2).db; }(), 30.0, 0.5);
    {
        // An impulse, then nothing: the filter goes on by itself.
        u.set ("q", 10.0).settle();
        Signal in = silence (4.5); in[100] = 0.01f;
        const Signal out = u.run (in).l;
        const double early = std::sqrt (2.0) * rms (out, 96000, 4800), late = std::sqrt (2.0) * rms (out, 206400, 4800);
        near ("Q 10 after an impulse: level two seconds later, dB", db (late / early), 0.0, 0.01);
        // Damping -0.04 against a tanh that gives back 2.04: solve 2.04 N (a) = 2 for the size a.
        double a = 0.5; for (int turn = 0; turn < 200; ++turn) { double n = 0.0; for (int i = 0; i < 2000; ++i) { const double s = std::sin (2.0 * kPi * i / 2000.0); n += 2.0 / 2000.0 * std::tanh (a * s) * s; } a *= 1.0 + 4.0 * (2.04 * n / a - 2.0); }
        near ("  against the balance of gain and loss, dB", db (late / (0.9 * a)), 0.0, 0.3);
        double cycles = 0.0, first = -1.0, last = 0.0; for (size_t i = 150000; i + 1 < 210000; ++i) if (out[i] < 0.0f && out[i + 1] >= 0.0f) { last = (double) i + out[i] / (out[i] - out[i + 1]); if (first < 0.0) first = last; else ++cycles; }
        share ("  its pitch, Hz", cycles * 48000.0 / (last - first), corner, 0.5);
        const Signal none = u.settle().run (silence (2.0)).l;
        between ("  it starts by itself: silent at first", peakOf (none, 0, 9600), 0.0, 1.0e-6);
        near ("  and as loud after two seconds, dB", db (std::sqrt (2.0) * rms (none, 86400, 9600) / late), 0.0, 0.05);
        u.set ("q", 5.0);
    }
    {
        // Rates, from the way the filter answers impulses. Square: count the jumps.
        for (const auto& [rate, seconds, apart] : { std::tuple (0.1, 32.0, 480), std::tuple (4.0, 5.0, 240), std::tuple (100.0, 1.0, 60) })
        {
            u.set ("speed", rate).set ("shape", 3).set ("frequency", 7.0).set ("q", 5.0);
            // 20 Hz 1000^0.7 = 2518 Hz, a quarter and four times that.
            const auto v = trace (u, silence (seconds), Path { 500.0, 14000.0, apart, 1.0e-3, false });
            share ("Speed " + std::to_string (rate).substr (0, 5) + ": cycles per second", cyclesPerSecond (v, std::log2 (2518.0), apart / 48000.0), rate, 1.0);
        }
        const auto v = trace (u.set ("speed", 0.5).set ("frequency", 5.0).set ("shape", 2), silence (4.0), Path { 100.0, 6000.0, 480, 1.0e-3, false });
        const auto [lo, hi] = std::minmax_element (v.begin(), v.end());
        near ("Triangle: octaves from end to end", *hi - *lo, 4.0, 0.1);
        const auto up = trace (u.set ("shape", 0), silence (4.0), Path { 100.0, 6000.0, 480, 1.0e-3, false }), down = trace (u.set ("shape", 1), silence (4.0), Path { 100.0, 6000.0, 480, 1.0e-3, false });
        near ("Ramp Up: octaves gained in half a cycle", up[120] - up[20], 2.0, 0.06);
        near ("Ramp Down: the same downwards", down[120] - down[20], -2.0, 0.06);
    }
    {
        // Edge of the square. Far above the corner a low-pass passes a tone in proportion to
        // the square of its corner, at every moment: a tone at a quarter of the sampling rate
        // shows the control itself, four samples at a time.
        u.set ("speed", 20.0).set ("shape", 3).set ("frequency", 4.0).set ("q", 0.0).set ("mix", 100.0);
        Signal in (9600); for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (0.5 * std::sin (kPi / 2.0 * (double) i + 0.3));
        const Signal out = u.settle().run (in).l;
        std::vector<double> octave;
        for (size_t i = 0; i + 3 < out.size(); ++i) octave.push_back (0.5 * std::log2 (std::hypot (out[i] - out[i + 2], out[i + 1] - out[i + 3])));
        // The first edge downwards lies at 1200 samples, the next one upwards at 2400.
        const double high = octave[2380 + 1200], low = octave[2380];
        near ("square: octaves between its two places", high - low, 4.0, 0.1);
        const double time = (crossing (octave, high - 0.9 * (high - low), 1190) - crossing (octave, high - 0.1 * (high - low), 1190)) / 48.0;
        near ("  edge from 10 to 90 %, ms", time, 1.1, 0.3);
    }
    {
        // At 100 Hz the sweep makes sidebands that can be heard as tones of their own.
        u.set ("speed", 100.0).set ("shape", 2).set ("frequency", 5.0).set ("q", 4.0);
        const Signal out = u.settle().run (sine (48000, 48000.0, 1000.0, 0.1)).l;
        between ("Speed 100: sideband at 1100 Hz against the tone, dB", db (amplitude (out, 9600, 38400, 48000.0, 1100.0) / amplitude (out, 9600, 38400, 48000.0, 1000.0)), -20.0, 6.0);
    }
    {
        // The unknown inside the loop is found every time, at hard signals too.
        filter::SingingFilter f; double worst = 0.0; uint32_t x = 5;
        for (int i = 0; i < 200000; ++i)
        {
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            const double in = 4.0 * ((double) x / 2147483648.0 - 1.0), g = 0.01 * std::pow (1000.0, 0.5 + 0.5 * std::sin (i * 0.001)), damping = i % 2000 < 1000 ? -0.04 : 0.5;
            const auto o = f.process (in, g, damping, 0.9);
            // high = x - low - 2 band + (2 - damping) limit tanh (band / limit) has to hold.
            worst = std::max (worst, std::abs (o.high - (in - o.low - 2.0 * o.band + (2.0 - damping) * 0.9 * std::tanh (o.band / 0.9))) / (1.0 + std::abs (o.high)));
        }
        between ("equation of the loop holds at hard signals to", worst, 0.0, 1.0e-7);
    }
    Subject d ("filter.lfo-pulse");
    between ("folded harmonics of 1 kHz at -20 dBFS, dB", aliasDb (d.set ("speed", 0.1).set ("shape", 3).set ("frequency", 4.0), 1000.0, -20.0), -400.0, -80.0);
    Subject c ("filter.lfo-pulse");
    between ("share of one core, %", cost (c.set ("poles", 1).set ("q", 8.0)), 0.0, 2.0);
}

void orbits()
{
    std::puts ("--- filter.seven-orbits");
    Subject u ("filter.seven-orbits");
    u.set ("mix", 100.0).set ("gain", 0.0).set ("speed", 0.02);
    const double knob = 10.0 * std::log (8.0 / 1.5) / std::log (25.0 / 1.5);      // Q 8
    u.set ("q", knob);
    {
        const Response l (u, false, 0.25), r (u, true, 0.25);
        std::vector<double> hz; double before = -200.0, now = -200.0, last = 0.0;
        for (double f = 120.0; f < 9000.0; f *= 1.004)
        {
            const double v = 10.0 * std::log10 (std::norm (l.at (f)) + std::norm (r.at (f)));
            if (now > before && now > v) hz.push_back (last);
            before = now; now = v; last = f;
        }
        near ("peaks in a frozen spectrum, Q 8", (double) hz.size(), 7, 0.0);
        if (hz.size() == 7) { share ("  third to fourth peak, ratio", hz[3] / hz[2], std::pow (25.0, 1.0 / 7.0), 4.0); share ("  middle one, Hz", hz[3], 200.0 * std::pow (25.0, 0.5), 4.0); }
    }
    for (double speed : { 0.3, 2.0 })
    {
        // One filter after the other passes a tone in the middle of the range, seven in one
        // cycle. Time from the first to the last pass, by the middle of each bump.
        u.set ("speed", speed).set ("q", 10.0);
        const double seconds = 6.0 / speed;
        const Pair out = u.settle().run (sine ((int) (seconds * 48000.0), 48000.0, 1000.0, 0.05));
        std::vector<double> power; for (int at = 0; at + 48 <= (int) out.l.size(); at += 48) power.push_back (std::pow (rms (out.l, at, 48), 2.0) + std::pow (rms (out.r, at, 48), 2.0));
        const double limit = 0.4 * *std::max_element (power.begin(), power.end());
        std::vector<double> passes; double start = -1.0;
        for (size_t i = 1; i < power.size(); ++i)
        {
            const double x = (double) (i - 1) + (limit - power[i - 1]) / (power[i] - power[i - 1]);
            if (power[i - 1] < limit && power[i] >= limit) start = x;
            if (power[i - 1] >= limit && power[i] < limit && start >= 0.0) passes.push_back (0.5 * (start + x));
        }
        // Where each pass stands in the stereo field: the place goes round 0.618 times as fast
        // as the filter, and neighbours are a seventh of a round apart.
        double worst = 0.0; int compared = 0;
        for (double at : passes)
        {
            const double cycles = at * 0.001 * speed, middle = std::log (1000.0 / 200.0) / std::log (25.0);    // place of 1 kHz on the way
            // The filter that is at the middle now has the number k with p = 1 / 14 + cycles + k / 7.
            const double k = 7.0 * (middle - 1.0 / 14.0 - cycles), whole = std::round (k);
            if (std::abs (k - whole) > 0.08) continue;
            const double angle = 0.25 * kPi * (1.0 + std::sin (2.0 * kPi * (0.618 * cycles + whole / 7.0)));
            const int from = (int) (at * 48.0) - 96;
            const double l = rms (out.l, from, 192), r = rms (out.r, from, 192);
            worst = std::max (worst, std::abs (l / std::hypot (l, r) - std::cos (angle))); ++compared;
        }
        between ("Speed " + std::to_string (speed).substr (0, 3) + ": places in the stereo field, off by", worst, 0.0, 0.08);
        between ("  passes compared", compared, 20, 60);
        share ("Speed " + std::to_string (speed).substr (0, 3) + ": one filter crosses the range in, s", 7.0 * (passes.back() - passes.front()) / ((double) passes.size() - 1.0) * 0.001, 1.0 / speed, 1.0);
    }
    {
        u.set ("speed", 2.0).set ("q", 5.0);
        const Pair out = u.settle().run (noise (240000, 0.1, 3));     // ten cycles
        near ("left against right over ten cycles, dB", db (rms (out.l, 0, 240000) / rms (out.r, 0, 240000)), 0.0, 0.5);
        double apart = 0.0; for (int at = 0; at + 2400 <= 240000; at += 2400) apart = std::max (apart, std::abs (db (rms (out.l, at, 2400) / rms (out.r, at, 2400))));
        between ("  but for a moment the sides differ by, dB", apart, 1.0, 30.0);
        // No filter jumps back audibly: a tone at the bottom of the range has no corners.
        const Signal low = u.settle().run (sine (96000, 48000.0, 200.0, 0.1)).l;
        double high = 0.0; for (double f = 4000.0; f < 20000.0; f += 173.0) high = std::max (high, amplitude (low, 4800, 86400, 48000.0, f));
        between ("  a 200 Hz tone, anything above 4 kHz, dB", db (high / 0.1), -400.0, -75.0);
    }
    {
        u.set ("gain", 24.0);
        const Pair out = u.settle().run (noise (48000, 0.9, 8));
        const double without = peakOf (u.set ("gain", 0.0).settle().run (noise (48000, 0.9, 8)).l) * fromDb (24.0);
        between ("Gain 24 with a loud signal: highest sample", std::max (peakOf (out.l), peakOf (out.r)), 0.95, 1.45);    // the limit is 1; the band limit behind it rings
        between ("  which would be without the limiter", without, 3.0, 40.0);
        const double plain = rms (u.settle().run (noise (24000, 0.001, 8)).l, 0, 24000), pushed = rms (u.set ("gain", 24.0).settle().run (noise (24000, 0.001, 8)).l, 0, 24000);
        near ("Gain 24 against 0, small signal, dB", db (pushed / plain), 24.0, 0.05);
    }
    Subject d ("filter.seven-orbits");
    between ("folded harmonics of 1 kHz at -20 dBFS, dB", aliasDb (d, 1000.0, -20.0), -400.0, -80.0);
    between ("share of one core, both sides, %", cost (d), 0.0, 2.0);
}

void parked()
{
    std::puts ("--- filter.parked");
    Subject u ("filter.parked");
    u.set ("mix", 100.0).set ("level", 0.0).set ("gain", 10.0);
    const double five = 10.0 * std::log (5.0 / 0.7) / std::log (20.0 / 0.7);       // Q 5
    u.set ("q", five);
    share ("centre at 0, Hz", Response (u.set ("frequency", 0.0), false, 2.0).peak (50.0, 130.0).hz, 80.0, 3.0);
    share ("centre at 10, Hz", Response (u.set ("frequency", 10.0)).peak (4000.0, 9000.0).hz, 6000.0, 3.0);
    const Response bp (u.set ("frequency", 5.0));
    const double centre = std::sqrt (80.0 * 6000.0);
    const auto p = bp.peak (centre / 1.5, centre * 1.5);
    near ("peak at Gain 10, dB", p.db, 24.0, 0.5); share ("Q", p.exactQ, 5.0, 3.0);
    near ("two octaves below, dB from the peak", bp.gainDb (centre / 4.0) - p.db, -25.5, 0.5);
    near ("two octaves above", bp.gainDb (centre * 4.0) - p.db, -25.5, 0.5);
    near ("Gain 0", Response (u.set ("gain", 0.0)).peak (centre / 1.5, centre * 1.5).db, 0.0, 0.05);
    for (double q : { 0.0, 10.0 }) share ("Q at " + std::to_string ((int) q), Response (u.set ("q", q), false, 2.0).peak (centre / 3.0, centre * 3.0).exactQ, q == 0.0 ? 0.7 : 20.0, 4.0);
    u.set ("q", five);
    for (int type : { 0, 2 })
    {
        const Response r (u.set ("filter", type));
        near (type == 0 ? "LP: gain at the centre, dB" : "HP: gain at the centre, dB", r.gainDb (centre), 0.0, 0.1);
        near ("  pass band lies lower by the Q, dB", r.gainDb (type == 0 ? 20.0 : 15000.0), -db (5.0), 0.15);
    }
    {
        // Mix: filter and dry signal are out of step on the flanks and cancel each other.
        // On paper: m G B + (1 - m), with B the band-pass and G its gain.
        u.set ("filter", 0).set ("gain", 10.0).set ("mix", 70.0);
        const Response r (u);
        double worst = 0.0, least = 100.0;
        for (double f = 60.0; f < 8000.0; f *= 1.02)
        {
            const double want = db (std::abs (0.7 * fromDb (24.0) / 5.0 * section (f, centre, 5.0, 1.0, 0.0, 0.0) + 0.3));
            if (want > -15.0) worst = std::max (worst, std::abs (r.gainDb (f) - want));      // inside the notch a hair's breadth of frequency counts
            least = std::min (least, r.gainDb (f));
        }
        between ("LP with Mix 70 against the sum on paper, dB", worst, 0.0, 0.5);
        between ("  its notch beside the peak, dB", least, -80.0, -25.0);
    }
    {
        const Signal in = sine (48000, 48000.0, 300.0, 0.2), out = u.set ("frequency", 4.0).settle().run (in).l;
        double lo = 1.0e9, hi = 0.0; for (int at = 9600; at + 4800 <= 48000; at += 4800) { const double v = rms (out, at, 4800); lo = std::min (lo, v); hi = std::max (hi, v); }
        between ("nothing moves: level of a tone changes by, dB", db (hi / lo), 0.0, 1.0e-4);
    }
    Subject d ("filter.parked");
    between ("share of one core, %", cost (d), 0.0, 2.0);
}
} // namespace

int main()
{
    cycleSweep(); pulse(); orbits(); parked();
    for (const char* id : { "filter.lfo-sweep", "filter.lfo-pulse", "filter.seven-orbits", "filter.parked" }) contract (id);
    return finish();
}
