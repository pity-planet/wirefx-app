// The equalisers without a circuit and the cut filters. Expected curves are the analogue
// ones, written down here: a bell whose width is taken between the points at half its
// gain, shelves with half their change at the corner, and Butterworth slopes.
#include "FilterTestMotion.h"

using namespace filtertest;
using namespace mr;

namespace
{
double bell (double f, double centre, double q, double gain) { const double a = std::pow (10.0, gain / 40.0); return db (std::abs (section (f, centre, q, 1.0, a, 1.0) / section (f, centre, q, 1.0, 1.0 / a, 1.0))); }
// (s^2 + sqrt (a) / q s + a) a / (a s^2 + sqrt (a) / q s + 1) with s = j f / corner
double lowShelf (double f, double corner, double q, double gain)
{
    const double a = std::pow (10.0, gain / 40.0), r = std::sqrt (a) / q;
    const Complex s (0.0, f / corner);
    return db (std::abs (a * (s * s + r * s + a) / (a * s * s + r * s + 1.0)));
}
double highShelf (double f, double corner, double q, double gain) { return lowShelf (corner * corner / f, corner, q, gain); }
double butterworth (double f, double corner, int order, bool highpass) { const double u = highpass ? corner / f : f / corner; return -10.0 * std::log10 (1.0 + std::pow (u, 2 * order)); }

// Largest distance to a curve between two frequencies.
double away (const Response& r, double lo, double hi, const std::function<double (double)>& want)
{
    double worst = 0.0;
    for (double f = lo; f <= hi; f *= 1.07) worst = std::max (worst, std::abs (r.gainDb (f) - want (f)));
    return worst;
}
double flatness (const std::string& id) { Subject u (id); return away (Response (u), 20.0, 20000.0, [] (double) { return 0.0; }); }

struct Graphic { const char* id; std::vector<double> hz, q; double range; };
void graphics()
{
    const std::vector<Graphic> list {
        { "filter.eq-octave7", { 100, 200, 400, 800, 1600, 3200, 6400 }, std::vector<double> (7, 1.41), 20.0 },
        { "filter.eq-bass7", { 40, 100, 250, 500, 1000, 2500, 8000 }, { 1.1, 1.1, 1.3, 1.4, 1.2, 0.9, 0.8 }, 20.0 },
        { "filter.eq-graphic10", { 31.5, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 }, std::vector<double> (10, 1.41), 20.0 },
        { "filter.eq-bass6", { 250, 500, 1500, 3000 }, std::vector<double> (4, 1.2), 12.0 },
    };
    for (const auto& g : list)
    {
        std::printf ("--- %s\n", g.id);
        Subject u (g.id);
        double up = 0.0, down = 0.0, shape = 0.0, top = 0.0, half = 0.0;
        for (size_t k = 0; k < g.hz.size(); ++k)
        {
            const std::string id = "b" + std::to_string (k + 1);
            const Response boost (u.set (id, g.range), false, 1.0);
            up = std::max (up, std::abs (boost.gainDb (g.hz[k]) - g.range));
            const double off = away (boost, 20.0, 20000.0, [&] (double f) { return bell (f, g.hz[k], g.q[k], g.range); });
            (g.hz[k] > 5000.0 ? top : shape) = std::max (g.hz[k] > 5000.0 ? top : shape, off);
            down = std::max (down, std::abs (Response (u.set (id, -g.range), false, 1.0).gainDb (g.hz[k]) + g.range));
            half = std::max (half, std::abs (Response (u.set (id, 0.5 * g.range), false, 1.0).gainDb (g.hz[k]) - 0.5 * g.range));
            u.set (id, 0.0);
        }
        between ("every band at full boost: off its value at the centre by, dB", up, 0.0, 0.05);
        between ("  at full cut", down, 0.0, 0.05);
        between ("  at half of its value", half, 0.0, 0.05);
        between ("  whole curve against the analogue one, bands up to 5 kHz, dB", shape, 0.0, 0.25);
        if (top > 0.0) between ("  bands above 5 kHz", top, 0.0, 1.3);
        between ("all bands at zero: off 0 dB by", flatness (g.id), 0.0, 1.0e-4);
        near ("Level", Response (u.set ("level", -7.0)).gainDb (1000.0), -7.0, 0.01);
        between ("share of one core with every band in use, %", [&] { for (size_t k = 0; k < g.hz.size(); ++k) u.set ("b" + std::to_string (k + 1), 3.0); return cost (u); }(), 0.0, 2.0);
    }
    Subject octave ("filter.eq-octave7"), bass ("filter.eq-bass7"), wide ("filter.eq-graphic10"), six ("filter.eq-bass6");
    near ("eq-octave7: one octave beside a band of +12 dB, dB", Response (octave.set ("b4", 12.0)).gainDb (1600.0), 2.5, 0.2);
    near ("  and below it, dB", Response (octave).gainDb (400.0), 2.5, 0.2);
    near ("eq-bass7: 63 Hz with 40 and 100 Hz at +12 dB, dB", Response (bass.set ("b1", 12.0).set ("b2", 12.0)).gainDb (63.0), 11.6, 0.4);
    near ("eq-graphic10: halfway between two neighbours at +12 dB, dB", Response (wide.set ("b6", 12.0).set ("b7", 12.0)).gainDb (1000.0 * std::sqrt (2.0)), 12.0, 0.3);
    near ("eq-bass6: 860 Hz with 500 Hz and 1.5 kHz at +12 dB, dB", Response (six.set ("b2", 12.0).set ("b3", 12.0)).gainDb (860.0), 8.7, 0.4);
    six.set ("b2", 0.0).set ("b3", 0.0);
    for (double gain : { 12.0, -12.0 })
    {
        between ("eq-bass6: low shelf against the analogue curve, dB", away (Response (six.set ("low", gain), false, 1.0), 20.0, 20000.0, [&] (double f) { return lowShelf (f, 100.0, 0.6, gain); }), 0.0, 0.05); six.set ("low", 0.0);
        between ("  high shelf", away (Response (six.set ("high", gain), false, 1.0), 20.0, 20000.0, [&] (double f) { return highShelf (f, 5000.0, 0.6, gain); }), 0.0, 0.25); six.set ("high", 0.0);
    }
}

void bassTone()
{
    std::puts ("--- filter.eq-bass4");
    Subject u ("filter.eq-bass4");
    static constexpr double low[] { 250.0, 500.0, 1000.0 }, high[] { 750.0, 1500.0, 3000.0 };
    for (int k = 0; k < 3; ++k)
    {
        near ("Low Mid at " + std::to_string ((int) low[k]) + " Hz, +12 dB", Response (u.set ("lowMid", 12.0).set ("lowMidFreq", k)).gainDb (low[k]), 12.0, 0.2); u.set ("lowMid", 0.0);
        near ("High Mid at " + std::to_string ((int) high[k]) + " Hz, -12 dB", Response (u.set ("highMid", -12.0).set ("highMidFreq", k)).gainDb (high[k]), -12.0, 0.2); u.set ("highMid", 0.0);
    }
    near ("one octave above the 500 Hz centre, dB", Response (u.set ("lowMid", 12.0).set ("lowMidFreq", 1)).gainDb (1000.0), 4.5, 0.3);
    between ("  whole curve against the analogue one, dB", away (Response (u), 20.0, 20000.0, [] (double f) { return bell (f, 500.0, 0.9, 12.0); }), 0.0, 0.1);
    u.set ("lowMid", 0.0).set ("low", 12.0);
    near ("low shelf at 100 Hz, dB", Response (u).gainDb (100.0), 6.0, 0.3); near ("  at 20 Hz, dB", Response (u).gainDb (20.0), 11.8, 0.3);
    u.set ("low", 0.0).set ("high", 12.0);
    near ("high shelf at 5 kHz, dB", Response (u).gainDb (5000.0), 6.0, 0.1);
    between ("  whole curve, dB", away (Response (u), 20.0, 20000.0, [] (double f) { return highShelf (f, 5000.0, 0.6, 12.0); }), 0.0, 0.25);
    between ("all controls at zero: off 0 dB by", flatness ("filter.eq-bass4"), 0.0, 1.0e-4);

    // A new centre crosses over in 10 ms. A step would throw energy far away from the tone.
    Subject v ("filter.eq-bass4", 48000.0, 480);
    v.set ("lowMid", 12.0).settle();
    Signal s = sine (48000, 48000.0, 300.0, 0.2), t = s;
    for (int at = 0, k = 0; at < 48000; at += 480) { if (at % 4800 == 0) v.set ("lowMidFreq", k++ % 3); v.run (s.data() + at, t.data() + at, 480); }
    double far = 0.0; for (double f = 5000.0; f < 20000.0; f += 173.0) far = std::max (far, amplitude (s, 4800, 38400, 48000.0, f));
    between ("centre switched ten times a second under a tone: anything above 5 kHz, dB", db (far / 0.2), -400.0, -80.0);
    near ("  level of the tone with the centre at 1 kHz against 250 Hz, dB", db (peakOf (s, 9600 + 2400, 2000) / peakOf (s, 14400 + 2400, 2000)), bell (300.0, 1000.0, 0.9, 12.0) - bell (300.0, 250.0, 0.9, 12.0), 0.1);
}

void sixStage()
{
    std::puts ("--- filter.eq-param6");
    Subject u ("filter.eq-param6");
    static constexpr double centre[4][3] { { 20.0, 160.0, 320.0 }, { 80.0, 397.0, 1250.0 }, { 320.0, 1250.0, 5000.0 }, { 1250.0, 2500.0, 20000.0 } };
    for (int b = 0; b < 4; ++b)
    {
        const std::string id = "band" + std::to_string (b + 1);
        double worst = 0.0, off = 0.0;
        for (double f : centre[b])
        {
            const Response r (u.set (id + "Gain", 18.0).set (id + "Freq", f), false, 2.0);
            worst = std::max (worst, std::abs (r.gainDb (f) - 18.0));
        }
        between ("band " + std::to_string (b + 1) + " at +18 dB over its range: off by, dB", worst, 0.0, 0.2);
        // Widths in octaves between the points at half the gain in dB.
        for (const auto& [width, octaves] : { std::pair (0.0, 0.125), std::pair (0.5, 0.7), std::pair (1.0, 4.0) })
        {
            const double f = centre[b][1];
            const Response r (u.set (id + "Freq", f).set (id + "Width", width), false, 2.0);
            const auto half = [&] (double dir) { double lo = 0.0, hi = 4.0; for (int i = 0; i < 40; ++i) { const double m = 0.5 * (lo + hi); (r.gainDb (f * std::exp2 (dir * m)) > 9.0 ? lo : hi) = m; } return lo; };
            off = std::max (off, std::abs ((half (1.0) + half (-1.0)) / octaves - 1.0));
        }
        between ("  widths of 1/8, 0.7 and 4 octaves: off by, share", off, 0.0, 0.02);
        near ("  switched off, dB", Response (u.set (id + "On", 0.0)).gainDb (centre[b][1]), 0.0, 1.0e-3);
        u.set (id + "On", 1.0).set (id + "Gain", 0.0).set (id + "Width", 0.5);
    }
    {
        u.set ("hpOn", 1.0).set ("hpFreq", 100.0).set ("hpQ", 0.7);
        near ("high-pass at 100 Hz, Q 0.7: 50 Hz, dB", Response (u, false, 2.0).gainDb (50.0), -12.3, 0.2);
        between ("  whole curve, dB", away (Response (u, false, 2.0), 25.0, 20000.0, [] (double f) { return db (std::abs (section (f, 100.0, 0.7, 0.0, 0.0, 1.0))); }), 0.0, 0.05);
        near ("  Q 1.4: gain at the corner, dB", Response (u.set ("hpQ", 1.4), false, 2.0).gainDb (100.0), db (1.4), 0.05);
        u.set ("hpOn", 0.0).set ("lpOn", 1.0).set ("lpFreq", 6000.0).set ("lpQ", 1.0);
        between ("low-pass at 6 kHz, Q 1: curve to 16 kHz, dB", away (Response (u), 20.0, 16000.0, [] (double f) { return db (std::abs (section (f, 6000.0, 1.0, 1.0, 0.0, 0.0))); }), 0.0, 1.0);
        u.set ("lpOn", 0.0);
        for (double w : { 0.0, 1.0 })
        {
            const double q = w == 0.0 ? 1.2 : 0.4;
            between ("low shelf at 80 Hz, width " + std::to_string ((int) w) + ": curve, dB", away (Response (u.set ("lsGain", 18.0).set ("lsWidth", w), false, 2.0), 20.0, 20000.0, [q] (double f) { return lowShelf (f, 80.0, q, 18.0); }), 0.0, 0.1);
            u.set ("lsGain", 0.0);
            between ("high shelf at 8 kHz, width " + std::to_string ((int) w) + ": curve, dB", away (Response (u.set ("hsGain", -18.0).set ("hsWidth", w)), 20.0, 20000.0, [q] (double f) { return highShelf (f, 8000.0, q, -18.0); }), 0.0, 1.0);
            u.set ("hsGain", 0.0);
        }
        u.set ("lsGain", 9.0).set ("hsGain", 9.0).set ("lsOn", 0.0).set ("hsOn", 0.0);
        between ("shelves switched off: off 0 dB by", away (Response (u), 20.0, 20000.0, [] (double) { return 0.0; }), 0.0, 1.0e-4);
        near ("Gain", Response (u.set ("gain", 11.0)).gainDb (1000.0), 11.0, 0.01);
    }
    {
        // Band 2 runs over its whole range in 100 ms and back while a tone plays. The tone
        // itself becomes louder and softer; nothing may turn up far away from it.
        Subject v ("filter.eq-param6", 48000.0, 48);
        v.set ("band2Gain", 18.0).settle();
        Signal s = sine (48000, 48000.0, 440.0, 0.1), t = s;
        for (int at = 0; at < 48000; at += 48) { const double p = 0.5 - 0.5 * std::cos (kPi * at / 4800.0); v.set ("band2Freq", 80.0 * std::pow (1250.0 / 80.0, p)); v.run (s.data() + at, t.data() + at, 48); }
        double far = 0.0; for (double f = 2000.0; f < 20000.0; f += 97.0) far = std::max (far, amplitude (s, 4800, 38400, 48000.0, f));
        between ("Band 2 swept over its range in 100 ms: artefacts against the tone, dB", db (far / 0.1), -400.0, -60.0);
        between ("  the tone's peak follows the band, dB", db (peakOf (s) / 0.1), 15.0, 19.0);
        // Everything moves at once: stays finite and in bounds.
        const Signal in = noise (48000, 0.3, 3); Signal a = in, b = in;
        double highest = 0.0;
        for (int at = 0; at < 48000; at += 48)
        {
            const double w = std::sin (at * 0.004), z = std::sin (at * 0.0071);
            v.set ("band1Freq", 170.0 + 150.0 * w).set ("band1Gain", 18.0 * z).set ("band1Width", 0.5 + 0.5 * z).set ("band4Freq", 10000.0 + 8700.0 * z).set ("band4Gain", -18.0 * w).set ("band4Width", 0.5 - 0.5 * w).set ("hpOn", w > 0.0 ? 1.0 : 0.0).set ("hpFreq", 600.0 + 590.0 * z);
            v.run (a.data() + at, b.data() + at, 48);
        }
        for (float x : a) highest = std::max (highest, std::isfinite (x) ? (double) std::abs (x) : 1.0e9);
        between ("everything moving at once: highest sample", highest, 0.1, 8.0);
    }
    between ("share of one core, everything on, %", [&] { for (const char* k : { "hpOn", "lpOn", "lsOn", "hsOn" }) u.set (k, 1.0); for (int b = 1; b < 5; ++b) u.set ("band" + std::to_string (b) + "Gain", 5.0); return cost (u); }(), 0.0, 2.0);
}

void slopeCut()
{
    std::puts ("--- filter.slope-cut");
    Subject u ("filter.slope-cut");
    static constexpr double below[] { -6.99, -12.3, -18.13, -24.1 };
    for (int order = 1; order <= 4; ++order)
    {
        const std::string who = std::to_string (6 * order) + " dB per octave: ";
        u.set ("lpSlope", 0).set ("hpSlope", order).set ("hpFreq", 400.0);
        near (who + "high-pass at its corner, dB", Response (u).gainDb (400.0), -3.01, 0.1);
        near ("  one octave below, dB", Response (u).gainDb (200.0), below[order - 1], 0.15);
        between ("  corner at 80 Hz: curve, dB", away (Response (u.set ("hpFreq", 80.0), false, 2.0), 30.0, 20000.0, [&] (double f) { return butterworth (f, 80.0, order, true); }), 0.0, 0.05);
        between ("  corner at 8 kHz: curve from 1 kHz, dB", away (Response (u.set ("hpFreq", 8000.0)), 1000.0, 20000.0, [&] (double f) { return butterworth (f, 8000.0, order, true); }), 0.0, 0.5);
        u.set ("hpSlope", 0).set ("lpSlope", order).set ("lpFreq", 1000.0);
        near ("  low-pass at its corner, dB", Response (u).gainDb (1000.0), -3.01, 0.1);
        between ("  corner at 1 kHz: curve to 8 kHz, dB", away (Response (u), 20.0, 8000.0, [&] (double f) { return butterworth (f, 1000.0, order, false); }), 0.0, 0.5);
        between ("  corner at 8 kHz: curve to 16 kHz, dB", away (Response (u.set ("lpFreq", 8000.0)), 20.0, 16000.0, [&] (double f) { return butterworth (f, 8000.0, order, false); }), 0.0, 1.0);
    }
    between ("both sides off: off 0 dB by", away (Response (u.set ("lpSlope", 0)), 20.0, 20000.0, [] (double) { return 0.0; }), 0.0, 1.0e-4);
    Subject v ("filter.slope-cut", 48000.0, 480);
    Signal s = sine (48000, 48000.0, 200.0, 0.2), t = s;
    for (int at = 0, k = 0; at < 48000; at += 480) { if (at % 4800 == 0) v.set ("hpSlope", ++k % 5); v.run (s.data() + at, t.data() + at, 480); }
    double far = 0.0; for (double f = 5000.0; f < 20000.0; f += 173.0) far = std::max (far, amplitude (s, 4800, 38400, 48000.0, f));
    between ("slope switched ten times a second under a tone: anything above 5 kHz, dB", db (far / 0.2), -400.0, -80.0);
    between ("share of one core, %", cost (v.set ("hpSlope", 4).set ("lpSlope", 4)), 0.0, 2.0);
}

void twinMid()
{
    std::puts ("--- filter.eq-param2");
    Subject u ("filter.eq-param2");
    for (const char* band : { "lowMid", "highMid" })
    {
        const std::string id = band;
        for (double f : { 31.5, 1000.0, 12500.0, 16000.0 })
            near (id + " at " + std::to_string ((int) f) + " Hz, Q 16, +20 dB", Response (u.set (id, 20.0).set (id + "Freq", f).set (id + "Q", 16.0), false, 3.0).gainDb (f), 20.0, 0.3);
        near ("  -20 dB at 1 kHz: takes one tone out", Response (u.set (id, -20.0).set (id + "Freq", 1000.0), false, 2.0).gainDb (1000.0), -20.0, 0.3);
        near ("  a quarter tone beside it, dB", Response (u, false, 2.0).gainDb (1000.0 * std::exp2 (1.0 / 24.0)), bell (1000.0 * std::exp2 (1.0 / 24.0), 1000.0, 16.0, -20.0), 0.2);
        for (const auto& [q, want] : { std::pair (0.5, 7.5), std::pair (1.0, 4.0), std::pair (16.0, 0.0) })
            near ("  one octave beside +12 dB at Q " + std::to_string (q).substr (0, 4) + ", dB", Response (u.set (id, 12.0).set (id + "Q", q), false, 2.0).gainDb (2000.0), want, 0.2);
        u.set (id, 0.0).set (id + "Q", 1.0);
    }
    between ("both cuts at their flat ends: off 0 dB by", flatness ("filter.eq-param2"), 0.0, 0.05);
    between ("low shelf of 20 dB against the analogue curve, dB", away (Response (u.set ("low", 20.0), false, 2.0), 20.0, 20000.0, [] (double f) { return lowShelf (f, 125.0, 0.6, 20.0); }), 0.0, 0.05); u.set ("low", 0.0);
    between ("high shelf of -20 dB against the analogue curve, dB", away (Response (u.set ("high", -20.0)), 20.0, 20000.0, [] (double f) { return highShelf (f, 4000.0, 0.6, -20.0); }), 0.0, 0.25); u.set ("high", 0.0);
    between ("Low Cut at 100 Hz: curve, dB", away (Response (u.set ("lowCut", 100.0), false, 2.0), 25.0, 20000.0, [] (double f) { return butterworth (f, 100.0, 2, true); }), 0.0, 0.05); u.set ("lowCut", 20.0);
    between ("High Cut at 5 kHz: curve to 12 kHz, dB", away (Response (u.set ("highCut", 5000.0)), 20.0, 12000.0, [] (double f) { return butterworth (f, 5000.0, 2, false); }), 0.0, 0.3); u.set ("highCut", 20000.0);
    near ("Level", Response (u.set ("level", -13.0)).gainDb (1000.0), -13.0, 0.01);
    between ("share of one core, %", cost (u.set ("lowCut", 50.0).set ("highCut", 9000.0).set ("low", 3.0).set ("high", 3.0).set ("lowMid", 3.0).set ("highMid", 3.0)), 0.0, 2.0);
}
} // namespace

int main()
{
    graphics(); bassTone(); sixStage(); slopeCut(); twinMid();
    for (const char* id : { "filter.eq-bass4", "filter.eq-bass6", "filter.slope-cut" }) contract (id);
    for (const char* id : { "filter.eq-octave7", "filter.eq-bass7", "filter.eq-param6", "filter.eq-param2", "filter.eq-graphic10" }) contract (id, false, 300.0);
    return finish();
}
