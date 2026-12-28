// Studio tremolo, touch panner and pattern slicer. All three only turn the volume, so a
// constant input shows their gain at every sample. The laws they are compared with
// are written out here once more.
#include "ModulationTestTools.h"

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0, kLevel = 0.25;

struct Gains { std::vector<double> l, r; };
Gains gains (Unit& u, double seconds, double level = kLevel)
{
    const Stereo out = u.run (Signal ((size_t) (seconds * kRate), (float) level));
    Gains g;
    for (float v : out.l) g.l.push_back (v / level);
    for (float v : out.r) g.r.push_back (v / level);
    return g;
}
double low (const std::vector<double>& v) { return *std::min_element (v.begin(), v.end()); }
double high (const std::vector<double>& v) { return *std::max_element (v.begin(), v.end()); }
double wrapped (double p) { return p - std::floor (p); }
double triangle (double p) { p = wrapped (p); return p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0); }
// How far the power of both sides moves, in dB, and its mean over that of the input.
void constantPower (const std::string& name, const Gains& g, double tolerance)
{
    double lo = 1.0e9, hi = 0.0;
    for (size_t i = 0; i < g.l.size(); ++i) { const double p = 0.5 * (g.l[i] * g.l[i] + g.r[i] * g.r[i]); lo = std::min (lo, p); hi = std::max (hi, p); }
    between (name + ": movement of the sum of both powers, dB", 10.0 * std::log10 (hi / lo), 0.0, tolerance);
    near (name + ": that sum against the input, dB", 10.0 * std::log10 (0.5 * (hi + lo)), 0.0, 0.05);
}
// Where the sound is, -1 left to 1 right, from the two gains.
std::vector<double> places (const Gains& g) { std::vector<double> w; for (size_t i = 0; i < g.l.size(); ++i) w.push_back (std::atan2 (g.r[i], g.l[i]) / (0.25 * kPi) - 1.0); return w; }
// Level of a harmonic of a repeating curve against its first, over whole cycles.
double harmonic (const std::vector<double>& y, double hz, int n, double cycles)
{
    Complex a = 0.0, b = 0.0; const int count = (int) (cycles * kRate / hz);
    for (int i = 0; i < count; ++i) { a += y[(size_t) i] * std::polar (1.0, -2.0 * kPi * hz * i / kRate); b += y[(size_t) i] * std::polar (1.0, -2.0 * kPi * n * hz * i / kRate); }
    return db (std::abs (b) / std::abs (a));
}
// Time from 10 to 90 % of a rising edge near sample `from`.
double edge (const std::vector<double>& y, size_t from, double lo, double hi)
{
    const double a = lo + 0.1 * (hi - lo), b = lo + 0.9 * (hi - lo);
    size_t p = from; while (p < y.size() && y[p] > a) ++p; // down first
    while (p < y.size() && y[p] < a) ++p;
    size_t q = p; while (q < y.size() && y[q] < b) ++q;
    return (double) (q - p) / kRate;
}

void tremolo()
{
    std::printf ("--- studio tremolo\n");
    Unit u ("studio-tremolo");
    u.set ("level", 0).set ("wave", 0).set ("depth", 100);
    for (double hz : { 0.5, 5.0, 20.0 })
    {
        u.set ("rate", hz).settle();
        const Gains g = gains (u, 21.0 / hz);
        within (text ("Rate %.1f: 20 cycles, Hz", hz), swing (g.l, 1.0 / kRate).hz, hz, 1.0);
        double off = 0.0;
        for (size_t i = 0; i < g.l.size(); ++i) off = std::max (off, std::abs (g.l[i] - (0.5 + 0.5 * triangle (hz * (double) i / kRate))));
        between (text ("Rate %.1f: distance from a triangle between 0 and 1", hz), off, 0.0, 1.0e-4);
        between (text ("Rate %.1f: lowest level at Depth 100, dB (specification: below -60)", hz), db (low (g.l)), -400.0, -60.0);
    }
    u.set ("depth", 70).set ("rate", 5).settle();
    near ("Depth 70: lowest gain", low (gains (u, 1.0).l), 0.3, 0.001);
    u.set ("mix", 50).settle();
    near ("Depth 70, Mix 50: lowest gain", low (gains (u, 1.0).l), 0.65, 0.001);
    u.set ("mix", 100).set ("depth", 100).set ("wave", 100);
    for (double hz : { 0.5, 5.0, 20.0 })
    {
        u.set ("rate", hz).settle();
        const Gains g = gains (u, 3.0 / hz);
        between (text ("Waveform 100 at %.1f Hz: edge from 10 to 90 %%, ms (specification: 1 to 3)", hz), 1000.0 * edge (g.l, 100, 0.0, 1.0), 1.0, 3.0);
        double full = 0.0; for (double v : g.l) full += v > 0.99 ? 1.0 / (double) g.l.size() : 0.0;
        between (text ("Waveform 100 at %.1f Hz: share of the time at the top", hz), full, 0.49 - 0.003 * hz, 0.5); // the edges take 3 ms per half
    }
    // Between the two the wave turns by degrees.
    double before = 0.0;
    u.set ("rate", 5);
    for (double w : { 0.0, 30.0, 60.0, 100.0 })
    {
        u.set ("wave", w).settle();
        std::vector<double> y = gains (u, 2.0).l; double mean = 0.0, power = 0.0;
        for (double v : y) mean += v / (double) y.size();
        for (double v : y) power += (v - mean) * (v - mean) / (double) y.size();
        between (text ("Waveform %.0f: rms of the wave, more than the one before", w), 2.0 * std::sqrt (power), before + 0.02, 1.0);
        before = 2.0 * std::sqrt (power);
    }

    u.set ("mode", 1).set ("wave", 0).set ("rate", 2).settle();
    const Gains p = gains (u, 2.0);
    constantPower ("Pan", p, 0.2);
    const std::vector<double> w = places (p);
    double off = 0.0; for (size_t i = 0; i < w.size(); ++i) off = std::max (off, std::abs (w[i] - triangle (2.0 * (double) i / kRate)));
    between ("Pan at Depth 100: distance from a triangle between the sides", off, 0.0, 0.002);
    between ("Pan at Depth 100: the far side, dB", std::max (db (low (p.l)), db (low (p.r))), -400.0, -60.0);

    // Square and fast, so that the low halves show how much of the depth is there.
    u.set ("mode", 0).set ("wave", 100).set ("rate", 20);
    for (double rise : { 0.5, 2.0, 5.0 })
    {
        u.set ("trigger", 0).set ("rise", rise).settle();
        near (text ("Rise %.1f: untouched before the trigger", rise), low (gains (u, 0.5).l), 1.0, 1.0e-6);
        u.set ("trigger", 1);
        const std::vector<double> y = gains (u, 1.3 * rise).l;
        size_t i = 0; while (i < y.size() && y[i] > 0.1) ++i;
        within (text ("Rise %.1f: seconds from the trigger to 90 %% depth", rise), (double) i / kRate, rise, 10.0);
        u.set ("trigger", 0);
        gains (u, 0.3);
        near (text ("Rise %.1f: gone again 0.3 s after the trigger", rise), low (gains (u, 0.5).l), 1.0, 0.001);
    }
}

void panner()
{
    std::printf ("--- touch panner\n");
    Unit u ("follow-panner");
    u.set ("depth", 100).set ("sense", 0);
    for (double hz : { 0.5, 1.5, 15.0 })
    {
        u.set ("speed", hz).settle();
        within (text ("Sensitivity 0, Speed %.1f: rate, Hz (specification: 1 %%)", hz), swing (places (gains (u, 6.0 / hz)), 1.0 / kRate).hz, hz, 1.0);
    }
    u.set ("speed", 2);
    const char* names[] { "Triangle", "Sine", "Square" };
    for (int s = 0; s < 3; ++s)
    {
        u.set ("shape", s).settle();
        const Gains g = gains (u, 4.0);
        constantPower (names[s], g, 0.2);
        const double third = harmonic (places (g), 2.0, 3, 6.0);
        if (s == 0) near ("Triangle: third harmonic of the place, dB (a triangle has -19.08)", third, -19.08, 0.2);
        if (s == 1) between ("Sine: third harmonic of the place, dB", third, -400.0, -60.0);
        if (s == 2) near ("Square: third harmonic of the place, dB (a square has -9.54)", third, -9.54, 0.2);
    }
    // Rate at two levels of a steady tone: 2.5 octaves between -46 dBFS and full scale.
    u.set ("shape", 1).set ("speed", 1);
    const auto rateAt = [&u] (double level)
    {
        u.settle();
        const Stereo out = u.run (sine ((int) (9.0 * kRate), kRate, 1000.0, fromDb (level)));
        const Track l = follow (out.l, kRate, 1000.0, 4, 48, (int) (1.5 * kRate)), r = follow (out.r, kRate, 1000.0, 4, 48, (int) (1.5 * kRate));
        std::vector<double> w; for (size_t i = 0; i < l.v.size(); ++i) w.push_back (std::atan2 (std::abs (r.v[i]), std::abs (l.v[i])));
        return swing (w, 0.001).hz;
    };
    for (double sense : { 100.0, 50.0, -100.0 })
    {
        u.set ("sense", sense);
        const double loud = rateAt (-10.0), quiet = rateAt (-40.0), law = std::exp2 (0.025 * sense * 30.0 / 46.0);
        within (text ("Sensitivity %.0f: rate at -10 against -40 dBFS", sense), loud / quiet, law, 3.0);
        if (sense == 100.0) between ("  the specification asks for at least 2 times", loud / quiet, 2.0, 10.0);
    }
    u.set ("sense", 0);
    near ("Sensitivity 0: rate at -10 against -40 dBFS", rateAt (-10.0) / rateAt (-40.0), 1.0, 0.01);
}

void slicer()
{
    std::printf ("--- pattern slicer\n");
    Unit u ("pattern-slicer");
    u.set ("level", 0).set ("rate", 2);
    // 2 beats per second: a step is 6000 samples.
    std::vector<std::vector<double>> all;
    for (int p = 0; p < 20; ++p)
    {
        u.set ("pattern", p).settle();
        const std::vector<double> g = gains (u, 2.0).l;
        std::vector<double> heard; for (int s = 0; s < 32; ++s) heard.push_back (g[(size_t) (s * 3000 + 1500)]); // middle of every half step
        all.push_back (heard);
    }
    int alike = 0;
    for (size_t a = 0; a < 20; ++a) for (size_t b = a + 1; b < 20; ++b) { double d = 0.0; for (size_t s = 0; s < 32; ++s) d = std::max (d, std::abs (all[a][s] - all[b][s])); alike += d < 0.1; }
    near ("pairs of patterns that are alike, of 190 (specification: 20 different)", alike, 0.0, 0.0);
    bool same = true; const double first[] { 1.0, 0.0, 7.0 / 9.0, 0.0, 6.0 / 9.0, 0.0, 7.0 / 9.0, 0.0 };
    for (size_t s = 0; s < 32; ++s) same = same && std::abs (all[0][s] - first[s % 8]) < 1.0e-6;
    yes ("P1: levels 9 7 6 7 on every beat, silent halves between them", same);
    // P5 holds its first note for four steps and rests for four.
    double held = 1.0; u.set ("pattern", 4).settle();
    { const std::vector<double> g = gains (u, 1.0).l; for (int i = 200; i < 20900; ++i) held = std::min (held, g[(size_t) i]); between ("P5: held note, lowest gain over three and a half steps", held, 0.999, 1.001); between ("P5: rest after it", *std::max_element (g.begin() + 21100, g.begin() + 47900), 0.0, 1.0e-9); }

    u.set ("pattern", 0);
    for (double rate : { 0.5, 2.0, 8.0 })
    {
        const double step = kRate / (4.0 * rate);
        for (double duty : { 25.0, 50.0, 90.0 })
        {
            u.set ("rate", rate).set ("duty", duty).settle();
            const std::vector<double> g = gains (u, 1.0 / rate).l;
            size_t a = 0; while (g[a] < 0.5) ++a;
            size_t b = a; while (g[b] >= 0.5) ++b;
            within (text ("Rate %.1f, Duty %.0f: gate length in steps", rate, duty), (double) (b - a) / step, duty / 100.0, 2.0);
            size_t c = b; while (g[c] > 0.01) ++c;
            while (g[c] < 0.5 * 7.0 / 9.0) ++c;
            within (text ("Rate %.1f, Duty %.0f: from one step to the next, in steps", rate, duty), (double) (c - a) / step, 1.0, 1.0);
        }
    }
    u.set ("rate", 2).set ("duty", 50);
    double jump = 0.0; { u.settle(); const std::vector<double> g = gains (u, 1.0).l; for (size_t i = 1; i < g.size(); ++i) jump = std::max (jump, std::abs (g[i] - g[i - 1])); }
    between ("largest change of gain from one sample to the next", jump, 0.0, 0.05);
    // Attack: the start of a step against its flat level.
    for (auto [attack, want] : { std::pair (100.0, 1.0 + std::exp (-0.04 / 0.15)), std::pair (50.0, 1.0), std::pair (0.0, 1.0 - std::exp (-0.04 / 0.25)) })
    {
        u.set ("attack", attack).settle();
        within (text ("Attack %.0f: gain 5 ms into the step", attack), gains (u, 0.1).l[240 + 29], want, 2.0);
    }
    u.set ("attack", 50);
    // Trigger in the middle of a rest: P4 has one from 0.375 to 0.5 s.
    u.set ("pattern", 4).settle();
    const std::vector<double> rest = gains (u, 0.7).l;
    between ("before the trigger: silence", rest.back(), 0.0, 1.0e-9);
    u.set ("trigger", 1);
    const std::vector<double> after = gains (u, 2.0).l;
    size_t i = 0; while (i < after.size() && after[i] < 0.5) ++i;
    between ("from the trigger to the first step, ms (specification: below 1)", 1000.0 * (double) i / kRate, 0.0, 1.0);
    within ("and the pattern goes on from its beginning: length of the first note, s", (double) (std::find_if (after.begin() + 100, after.end(), [] (double v) { return v < 0.5; }) - after.begin() - (std::ptrdiff_t) i) / kRate, 3.5 * 0.125, 1.0);
    // With the song running, the first step falls on the bar.
    Unit s ("pattern-slicer");
    s.set ("pattern", 4).set ("level", 0).set ("note", 10).tempo (90.0, true).settle();
    gains (s, 3.0);
    const std::vector<double> g = gains (s, 60.0 / 90.0 * 8.0).l; // from beat 4.5 on: beat 6 begins the next held note
    size_t up = 0; while (g[up] > 0.5) ++up;
    while (g[up] < 0.5) ++up;
    near ("synchronised at 90 bpm: held note begins on a beat, beats", 4.5 + (double) up / kRate * 1.5, std::round (4.5 + (double) up / kRate * 1.5), 0.01);
    s.set ("effect", 50).set ("direct", 50).settle();
    const std::vector<double> mixed = gains (s, 2.0).l;
    near ("Effect Level 50, Direct Mix 50: lowest and highest gain", low (mixed) + high (mixed), 1.5, 0.001);
}
} // namespace

int main()
{
    tremolo();
    panner();
    slicer();
    return finish();
}
