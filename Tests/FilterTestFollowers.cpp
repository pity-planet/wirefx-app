// The four filters without a circuit that listen to the playing. A pilot tone keeps the
// detector busy while small impulses show where the filter is.
#include "FilterTestMotion.h"
#include "../Source/dsp/effects/filter/MotionDsp.h"

using namespace filtertest;
using namespace mr;

namespace
{
// A tone that stops, starts or changes its size.
Signal tone (double seconds, double hz, const std::function<double (double)>& size)
{
    Signal s ((size_t) (seconds * 48000.0));
    for (size_t i = 0; i < s.size(); ++i) { const double t = (double) i / 48000.0; s[i] = (float) (size (t) * std::sin (2.0 * kPi * hz * t)); }
    return s;
}
double middle (const std::vector<double>& path, size_t from, size_t to) { double sum = 0.0; for (size_t i = from; i < to; ++i) sum += path[i]; return sum / (double) (to - from); }

void touch()
{
    std::puts ("--- filter.env-touch");
    Subject u ("filter.env-touch");
    u.set ("sens", 0.0).set ("effect", 100.0);
    const auto peak = [&] (double frequency, double lo, double hi) { return Response (u.set ("frequency", frequency), false, 1.0).peak (lo, hi); };
    share ("centre at Frequency 0, Hz", peak (0.0, 80.0, 300.0).hz, 150.0, 3.0);
    share ("centre at Frequency 100, Hz", peak (100.0, 1500.0, 6000.0).hz, 3000.0, 3.0);
    const auto p = peak (50.0, 300.0, 1400.0);
    share ("Q at Resonance 50", p.exactQ, 4.0, 5.0);
    share ("  at 0", Response (u.set ("resonance", 0.0)).peak (100.0, 4000.0).exactQ, 0.7, 5.0);
    const auto narrow = Response (u.set ("resonance", 100.0), false, 2.0).peak (400.0, 1100.0);
    share ("  at 100", narrow.exactQ, 14.0, 5.0);
    near ("  the peak of the band-pass stays as high, dB", narrow.db, p.db, 0.1);
    u.set ("resonance", 50.0);
    {
        const Response lp (u.set ("filter", 0)), hp (u.set ("filter", 2)), low (u.set ("filter", 0).set ("frequency", 0.0));
        near ("LPF falls by 12 dB per octave", low.gainDb (2400.0) - low.gainDb (1200.0), -12.0, 0.6);
        u.set ("frequency", 50.0);
        near ("HPF falls by 12 dB per octave", hp.gainDb (80.0) - hp.gainDb (160.0), -12.0, 0.6);
        near ("LPF and HPF have the same pass band, dB", lp.gainDb (30.0), hp.gainDb (15000.0), 0.3);
        u.set ("filter", 1);
    }
    // The sweep. Impulses every 10 ms on top of a 60 Hz tone whose size is known.
    const Path path { 150.0, 9000.0, 480, 1.0e-4, false };
    const auto still = [&] (double level) { const auto t = trace (u, tone (0.6, 60.0, [level] (double) { return level; }), path); return middle (t, 30, 55); };
    u.set ("frequency", 40.0).set ("decay", 40.0);
    near ("Sens 0: -6 dBFS against -40 dBFS, octaves", still (0.5) - still (0.01), 0.0, 0.01);
    const double rest = std::log2 (150.0 * std::pow (20.0, 0.4));
    u.set ("sens", 100.0);
    near ("Sens 100, loud, Up: octaves above the set frequency", still (0.7) - rest, 3.0, 0.06);
    u.set ("polarity", 0).set ("frequency", 85.0);
    near ("  Down: octaves below it", still (0.7) - std::log2 (150.0 * std::pow (20.0, 0.85)), -3.0, 0.06);
    u.set ("polarity", 1).set ("frequency", 40.0).set ("sens", 50.0);
    near ("Sens 50, half of a full peak: octaves", still (0.177) - rest, 0.75, 0.06);
    {
        // The tone stops: the octaves fall to 37 % in the decay time.
        u.set ("sens", 100.0).set ("decay", 100.0);
        const auto t = trace (u, tone (4.0, 200.0, [] (double s) { return s < 0.5 ? 0.25 : 0.0; }), path);
        const double high = middle (t, 35, 49) - rest;
        near ("sweep before the tone stops, octaves", high, 3.0 * 0.25 / 0.354, 0.06);
        share ("decay to 37 % at Decay 100, ms", 10.0 * (crossing (t, rest + high / std::exp (1.0), 50) - 50.0), 1200.0, 10.0);
        u.set ("decay", 0.0);
        const Path fine { 150.0, 9000.0, 240, 1.0e-4, false };
        const auto f = trace (u, tone (1.0, 200.0, [] (double s) { return s < 0.5 ? 0.25 : 0.0; }), fine);
        share ("  at Decay 0, ms", 5.0 * (crossing (f, rest + (middle (f, 70, 98) - rest) / std::exp (1.0), 100) - 100.0), 43.0, 15.0);
        // Up on the pick: nearly there after 10 ms.
        const auto a = trace (u.set ("decay", 40.0), tone (0.6, 400.0, [] (double s) { return s < 0.3 ? 0.0 : 0.25; }), fine);
        between ("10 ms after the pick: share of the sweep", (a[62] - rest) / (middle (a, 80, 115) - rest), 0.9, 1.05);
    }
    {
        // Range Bass: lower, no high-pass, the band below 100 Hz stays as it is.
        u.set ("sens", 0.0).set ("range", 1);
        share ("Bass: centre at Frequency 0, Hz", peak (0.0, 45.0, 140.0).hz, 70.0, 12.0);   // the dry lows lean on it
        share ("Bass: centre at Frequency 100, Hz", peak (100.0, 700.0, 3000.0).hz, 1500.0, 3.0);
        near ("  gain at 30 Hz, dB", Response (u, false, 2.0).gainDb (30.0), 0.0, 0.5);
        const Response bp (u, false, 1.0), third (u.set ("filter", 2), false, 1.0);
        double apart = 0.0; for (double f = 40.0; f < 12000.0; f *= 1.3) apart = std::max (apart, std::abs (bp.gainDb (f) - third.gainDb (f)));
        between ("  HPF is BPF there: curves apart by, dB", apart, 0.0, 1.0e-6);
        u.set ("range", 0).set ("filter", 1);
    }
    {
        // A tone just beside an eighth of the sampling rate: the samples slide slowly over its
        // peaks and miss them by up to 8 %. The detector has to find them in between.
        filter::PickDetector d; d.prepare (48000.0); d.set (3.0, 40.0);
        double lo = 1.0e9, hi = 0.0;
        for (int i = 0; i < 96000; ++i) { const double v = d.process (0.5 * std::sin (2.0 * kPi * 6004.0 * i / 48000.0)); if (i > 9600) { lo = std::min (lo, v); hi = std::max (hi, v); } }
        between ("detector on a steady 6 kHz tone flutters by, percent", 100.0 * (hi / lo - 1.0), 0.0, 1.0);
        share ("  and shows its peak", hi, 0.5, 1.0);
    }
    near ("Direct Mix alone is the input, dB", Response (u.set ("effect", 0.0).set ("direct", 100.0)).gainDb (1000.0), 0.0, 1.0e-3);
    Subject d ("filter.env-touch");
    between ("folded harmonics of 1 kHz at -20 dBFS, dB", aliasDb (d, 1000.0, -20.0), -400.0, -80.0);
    between ("  of 5 kHz at -6 dBFS, Sens 100, Decay 0", aliasDb (d.set ("sens", 100.0).set ("decay", 0.0), 5000.0, -6.0), -400.0, -70.0);
    between ("share of one core, %", cost (d), 0.0, 2.0);
}

void followFilter()
{
    std::puts ("--- filter.env-follow");
    Subject u ("filter.env-follow");
    u.set ("sensitivity", 0.0);
    for (double hz : { 50.0, 250.0, 5000.0 })
    {
        u.set ("frequency", hz).set ("q", 10.0).set ("mode", 1);
        share ("band-pass at " + std::to_string ((int) hz) + " Hz: centre", Response (u, false, 2.0).peak (hz / 1.5, hz * 1.5).hz, hz, 2.0);
        near ("  gain at the centre, dB", Response (u, false, 2.0).gainDb (hz), 0.0, 0.05);
        // The low-pass at its corner: 0.707 from the flat pair times the Q of the other one.
        near ("  low-pass at its corner, Q 10, dB", Response (u.set ("mode", 0), false, 2.0).gainDb (hz), db (std::sqrt (0.5) * 10.0), 0.1);
        near ("  high-pass, the same", Response (u.set ("mode", 2), false, 2.0).gainDb (hz), db (std::sqrt (0.5) * 10.0), 0.1);
    }
    u.set ("frequency", 500.0).set ("q", 0.7);
    near ("LP two octaves above the corner, Q 0.7, dB", Response (u.set ("mode", 0)).gainDb (2000.0), -48.2, 1.0);
    near ("  pass band, dB", Response (u).gainDb (20.0), 0.0, 0.05);
    near ("HP two octaves below the corner, dB", Response (u.set ("mode", 2)).gainDb (125.0), -48.2, 1.0);
    near ("BP falls by 6 dB per octave", Response (u.set ("mode", 1)).gainDb (100.0) - Response (u).gainDb (50.0), 6.0, 0.4);
    double worst = 0.0;
    u.set ("q", 6.0).set ("mode", 0);
    { const Response r (u, false, 2.0); for (double f = 30.0; f < 3000.0; f *= 1.1) worst = std::max (worst, std::abs (r.gainDb (f) - db (std::abs (section (f, 500.0, std::sqrt (0.5), 1, 0, 0) * section (f, 500.0, 6.0, 1, 0, 0))))); }
    between ("LP at 500 Hz, Q 6: whole curve to 3 kHz, dB", worst, 0.0, 0.6);

    u.set ("mode", 1).set ("q", 8.0).set ("frequency", 300.0).set ("sensitivity", 10.0).set ("attack", 5.0);
    const Path path { 200.0, 8000.0, 480, 1.0e-4, false };
    const double rest = std::log2 (300.0);
    const auto t = trace (u, tone (1.0, 100.0, [] (double) { return 0.25; }), path);
    near ("sweep at Sensitivity 10 for a sine of -12 dBFS, octaves", middle (t, 70, 98) - rest, 4.0, 0.08);
    near ("  at Sensitivity 5", [&] { const auto v = trace (u.set ("sensitivity", 5.0), tone (1.0, 100.0, [] (double) { return 0.25; }), path); return middle (v, 70, 98) - rest; }(), 2.0, 0.05);
    // Times: the window of 10 ms adds half of its length.
    const Path fine { 200.0, 8000.0, 480, 1.0e-4, false };
    u.set ("q", 4.0);
    for (double ms : { 60.0, 200.0 })
    {
        const auto v = trace (u.set ("attack", ms), tone (0.3 + 0.008 * ms, 100.0, [] (double s) { return s < 0.1 ? 0.0 : 0.25; }), fine);
        const double high = middle (v, v.size() - 10, v.size() - 2);
        share ("attack of " + std::to_string ((int) ms) + " ms: to 63 %, ms", 10.0 * (crossing (v, rest + 0.6321 * (high - rest), 10) - 10.0), ms + 5.0, 10.0);
    }
    u.set ("attack", 5.0);
    for (double ms : { 80.0, 600.0 })
    {
        const auto v = trace (u.set ("decay", ms), tone (0.4 + 0.004 * ms, 100.0, [] (double s) { return s < 0.3 ? 0.25 : 0.0; }), fine);
        const double high = middle (v, 22, 29);
        share ("decay of " + std::to_string ((int) ms) + " ms: to 37 %, ms", 10.0 * (crossing (v, rest + (high - rest) / std::exp (1.0), 30) - 30.0), ms + 5.0, 10.0);
    }
    {
        // Loudness, not peaks: a pulse train and a sine of the same power sweep alike.
        filter::PowerWindow w; w.prepare (48000.0, 10.0);
        double sine = 0.0, pulses = 0.0;
        for (int i = 0; i < 4800; i += 16) { double x[16]; for (int j = 0; j < 16; ++j) x[j] = 0.25 * std::sin (2.0 * kPi * 500.0 * (i + j) / 48000.0); w.add (x, x, 16); sine = w.portion(); }
        w.reset();
        for (int i = 0; i < 4800; i += 16) { double x[16]; for (int j = 0; j < 16; ++j) x[j] = (i + j) % 48 == 0 ? 0.25 * std::sqrt (24.0) : 0.0; w.add (x, x, 16); pulses = w.portion(); }
        share ("detector: a sine of 0.25, root mean square", sine, 0.25 * std::sqrt (0.5), 1.0);
        share ("  pulses of the same power and five times the peak", pulses, sine, 1.5);
    }
    Subject d ("filter.env-follow");
    between ("folded harmonics of 1 kHz at -20 dBFS, dB", aliasDb (d, 1000.0, -20.0), -400.0, -80.0);
    between ("share of one core, %", cost (d), 0.0, 2.0);
}

// Controls the originals have besides those of the specification.
void moreControls()
{
    std::puts ("--- filter.env-follow: depth, direction, gain; filter.env-rack: attack, release");
    Subject u ("filter.env-follow");
    u.set ("mode", 1).set ("q", 8.0).set ("frequency", 1500.0).set ("sensitivity", 10.0);
    const Path path { 250.0, 16000.0, 480, 1.0e-4, false };
    const auto moved = [&] (double depth, int way) { const auto t = trace (u.set ("depth", depth).set ("direction", way), tone (1.0, 100.0, [] (double) { return 0.25; }), path); return middle (t, 70, 98) - std::log2 (1500.0); };
    near ("Freq Depth 5, a sine of -12 dBFS: octaves", moved (5.0, 0), 2.0, 0.08);
    near ("  Direction Down", moved (5.0, 1), -2.0, 0.08);
    near ("Freq Depth 0", moved (0.0, 0), 0.0, 0.02);
    u.set ("sensitivity", 0.0).set ("direction", 0);
    const double flat = Response (u).gainDb (1500.0);
    near ("Filter Gain at +6: dB more", Response (u.set ("gain", 6.0)).gainDb (1500.0) - flat, 6.0, 0.01);
    near ("  the dry signal does not hear it, dB", Response (u.set ("mix", 0.0)).gainDb (1500.0), 0.0, 0.01);

    Subject r ("filter.env-rack");
    r.set ("sens", 5.0).set ("frequency", 1.0).set ("resonance", 10.0).set ("mix", 100.0);
    const Path fine { 230.0, 3200.0, 480, 1.0e-4, false };
    const double rest = std::log2 (250.0 * std::pow (11.2, 0.1));
    const auto closes = [&] (double release)
    {
        const auto v = trace (r.set ("release", release), tone (1.6, 100.0, [] (double s) { return s < 0.05 ? 0.3 : 0.0; }), fine);
        return 10.0 * (crossing (v, rest + (v[4] - rest) / std::exp (1.0), 5) - 5.0);
    };
    const double usual = closes (60.0);
    between ("Release 240 against 60: the filter closes later by the factor", closes (240.0) / usual, 3.0, 5.0);
    const auto opens = [&] (double attack)
    {
        const auto v = trace (r.set ("release", 60.0).set ("attack", attack), tone (1.5, 400.0, [] (double) { return 0.2; }), fine);
        return 10.0 * crossing (v, rest + 0.63 * (middle (v, 130, 148) - rest));
    };
    between ("Attack 4: nearly there after, ms", opens (4.0), 0.0, 25.0);
    between ("Attack 100 takes longer, ms", opens (100.0), 60.0, 400.0);
}

void rack()
{
    std::puts ("--- filter.env-rack");
    Subject u ("filter.env-rack");
    u.set ("mix", 0.0);
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Subject v ("filter.env-rack", fs); v.set ("mix", 0.0);
        const Response r (v, false, 0.5);
        double lo = 1000.0, hi = 21000.0; for (int i = 0; i < 40; ++i) { const double m = std::sqrt (lo * hi); (r.gainDb (m) > r.gainDb (20.0) - 3.0103 ? lo : hi) = m; }
        share ("bandwidth of the dry path at " + std::to_string ((int) fs) + " Hz, Hz", lo, 18000.0, 4.0);
        double ripple = 0.0; for (double f = 20.0; f < 15000.0; f *= 1.05) ripple = std::max (ripple, std::abs (r.gainDb (f)));
        between ("  ripple up to 15 kHz, dB", ripple, 0.0, 0.4);
    }
    u.set ("mix", 100.0).set ("sens", 0.0).set ("resonance", 10.0);
    {
        // Frequency turned slowly: 64 centres and nothing between them.
        double lowest = 1.0e9, highest = 0.0; std::vector<double> found;
        for (int k = 0; k <= 252; ++k)
        {
            const double hz = Response (u.set ("frequency", 10.0 * k / 252.0), false, 0.2).peak (200.0, 3600.0).hz;
            if (found.empty() || std::abs (std::log (hz / found.back())) > 0.01) found.push_back (hz);
            lowest = std::min (lowest, hz); highest = std::max (highest, hz);
        }
        near ("number of centre frequencies", (double) found.size(), 64, 0.0);
        share ("  lowest, Hz", lowest, 250.0, 2.0); share ("  highest, Hz", highest, 2800.0, 2.0);
        share ("  distance of two neighbours, cents", 1200.0 * std::log2 (found[31] / found[30]), 1200.0 * std::log2 (11.2) / 63.0, 5.0);
    }
    share ("Q at Resonance 10", Response (u.set ("frequency", 5.0), false, 0.5).peak (400.0, 1600.0).exactQ, 9.0, 8.0);     // the dry share widens it a little
    between ("some dry signal stays at Mix 100: gain at 60 Hz, dB", Response (u, false, 0.5).gainDb (60.0), -16.0, -12.0);
    {
        // The coefficients jump 600 times a second and stand still in between. Frequency is
        // thrown from end to end every 50 ms while a tone plays; its corners all sit on
        // the same places of a grid of 80 samples.
        Subject v ("filter.env-rack", 48000.0, 240);
        v.set ("sens", 0.0).set ("mix", 100.0).set ("frequency", 0.0).settle();
        Signal s = sine (48000, 48000.0, 700.0, 0.1), t = s;
        for (int at = 0; at < 48000; at += 240) { v.set ("frequency", (at / 2400) % 2 ? 10.0 : 0.0); v.run (s.data() + at, t.data() + at, 240); }
        std::vector<double> bend (80, 0.0);
        for (size_t i = 4803; i < 48000; ++i) bend[i % 80] += std::pow (s[i] - 3.0 * s[i - 1] + 3.0 * s[i - 2] - s[i - 3], 2.0);
        std::vector<double> sorted = bend; std::sort (sorted.begin(), sorted.end());
        int places = 0; for (double x : bend) if (x > 10.0 * sorted[40]) ++places;
        between ("corners of a tone in a thrown filter: places inside 80 samples where they sit", places, 1, 3);
        between ("  strongest place against the usual bend, dB", 10.0 * std::log10 (sorted.back() / sorted[40]), 15.0, 100.0);
    }
    {
        u.set ("sens", 5.0).set ("frequency", 1.0).set ("resonance", 10.0);
        const Path path { 230.0, 3200.0, 480, 1.0e-4, false };
        const auto after = [&] (double length)
        {
            const auto v = trace (u, tone (length + 1.5, 100.0, [length] (double s) { return s < length ? 0.3 : 0.0; }), path);
            const size_t end = (size_t) (length * 100.0); const double rest = std::log2 (250.0 * std::pow (11.2, 0.1)), high = v[end - 1];
            return 10.0 * (crossing (v, rest + (high - rest) / std::exp (1.0), end) - (double) end);
        };
        const double brief = after (0.05), held = after (1.5);
        between ("filter closes after a short note, ms", brief, 45.0, 120.0);
        between ("  after a long one, ms", held, 350.0, 650.0);
        const auto up = trace (u, tone (0.4, 100.0, [] (double) { return 0.3; }), path), down = trace (u.set ("direction", 1).set ("frequency", 9.0), tone (0.4, 100.0, [] (double) { return 0.3; }), path);
        between ("Direction Up: octaves", middle (up, 20, 38) - std::log2 (250.0 * std::pow (11.2, 0.1)), 1.3, 1.9);
        between ("Direction Down: octaves", middle (down, 20, 38) - std::log2 (250.0 * std::pow (11.2, 0.9)), -1.9, -1.3);
    }
    {
        // Noise under a tone, 60 to 90 dB down, and none without it.
        Subject v ("filter.env-rack"); v.set ("mix", 0.0).settle();
        const Signal out = v.run (sine (48000, 48000.0, 1000.0, 0.25)).l;
        double power = 0.0; int count = 0; for (int k = 60; k < 600; ++k) { if (std::abs (k * 25 - 1000) < 60) continue; power += std::pow (amplitude (out, 9600, 38400, 48000.0, k * 25.0), 2.0); ++count; }
        const double floor = 10.0 * std::log10 (power / count * 38400.0 / 2.0 / 1.5) - db (0.25);
        between ("noise that comes with a tone, against it, dB", floor, -90.0, -75.0);
        const Signal quiet = v.settle().run (Signal ((size_t) 9600, 0.0f)).l;
        between ("  without a signal, dBFS", db (peakOf (quiet)), -400.0, -180.0);
    }
    Subject d ("filter.env-rack");
    between ("share of one core, %", cost (d), 0.0, 2.0);
}

void bloom()
{
    std::puts ("--- filter.env-bloom");
    Subject u ("filter.env-bloom");
    // Notes are bursts of a tone: silence, then full size at once.
    const Path path { 120.0, 9000.0, 480, 1.0e-5, false };     // too small to be a note
    u.set ("q", 7.0);
    const double low = std::log2 (180.0), high = std::log2 (5000.0);
    const auto played = [&] (double speed, double size, double seconds) { return trace (u.set ("speed", speed), tone (seconds, 100.0, [size] (double s) { return s < 2.5 ? 0.0 : size; }), path); };
    {
        const auto t = played (400.0, 0.2, 3.6);
        near ("open again before the note, octaves off 5 kHz", t[245] - high, 0.0, 0.06);
        share ("Speed 400: nine tenths of the way, ms", 10.0 * (crossing (t, low + 0.9 * (high - low), 252) - 250.0), 400.0, 5.0);
        const auto soft = played (400.0, 0.02, 3.6);
        double apart = 0.0; for (size_t i = 254; i < 340; ++i) apart = std::max (apart, std::abs (t[i] - soft[i]));
        between ("a note 20 dB softer: sweeps apart by, share of the way", apart / (high - low), 0.0, 0.03);
        const auto slow = played (1500.0, 0.2, 4.6);
        near ("  right after its start: octaves off 180 Hz", *std::min_element (slow.begin() + 250, slow.begin() + 256) - low, 0.08, 0.1);
        share ("Speed 1500: nine tenths of the way, ms", 10.0 * (crossing (slow, low + 0.9 * (high - low), 252) - 250.0), 1500.0, 5.0);
        u.set ("mode", 1);
        const auto down = played (400.0, 0.2, 3.6);
        const auto slowly = played (1500.0, 0.2, 4.6);
        near ("Mode Down: starts at the open end, octaves off 5 kHz", *std::max_element (slowly.begin() + 250, slowly.begin() + 256) - high, -0.1, 0.12);
        const auto again = played (400.0, 0.2, 3.6);
        near ("  the same sweep every time, octaves", again[270] - down[270], 0.0, 1.0e-6);
        near ("  ends at the closed one, octaves off 180 Hz", down[350] - low, 0.0, 0.1);
        share ("  nine tenths of the way, ms", 10.0 * (crossing (down, high - 0.9 * (high - low), 252) - 250.0), 400.0, 5.0);
        u.set ("mode", 0);
    }
    {
        // Frequency moves both ends by two octaves.
        const auto end = [&] (double f) { const auto v = trace (u.set ("frequency", f).set ("speed", 20.0), Signal ((size_t) 24000, 0.0f), Path { 120.0, 19000.0, 480, 1.0e-5, false }); return v[45]; };
        near ("Frequency 0: open end, octaves below", end (0.0) - high, -2.0, 0.05);
        near ("Frequency 8: open end, octaves above", std::min (end (8.0), std::log2 (11486.0) + 0.1) - high, 1.2, 0.12);
        u.set ("frequency", 5.0);
    }
    std::puts ("      the detector alone");
    const auto count = [] (const Signal& s)
    {
        filter::OnsetDetector d; d.prepare (48000.0);
        int n = 0;
        for (size_t i = 0; i + 16 <= s.size(); i += 16) { double x[16]; for (size_t j = 0; j < 16; ++j) x[j] = s[i + j]; d.add (x, x, 16); if (d.portion()) ++n; }
        return n;
    };
    near ("20 staccato notes 40 ms apart are 20 notes", count (tone (0.8, 1000.0, [] (double t) { return std::fmod (t, 0.040) < 0.006 ? 0.3 : 0.0; })), 20, 0.0);
    near ("20 notes 35 ms apart", count (tone (0.7, 1000.0, [] (double t) { return std::fmod (t, 0.035) < 0.003 ? 0.3 : 0.0; })), 20, 0.0);
    near ("a held 41 Hz sine is one note", count (tone (2.0, 41.2, [] (double) { return 0.3; })), 1, 0.0);
    {
        Signal saw ((size_t) 96000); for (size_t i = 0; i < saw.size(); ++i) saw[i] = (float) (0.3 * std::exp (-std::fmod ((double) i, 48000.0 / 41.2) / 300.0));
        near ("a held 41 Hz pulse wave is one note", count (saw), 1, 0.0);
    }
    near ("a note that dies away over two seconds", count (tone (2.0, 110.0, [] (double t) { return 0.5 * std::exp (-3.0 * t); })), 1, 0.0);
    near ("the same melody 20 dB softer", count (tone (3.0, 220.0, [] (double t) { return 0.5 * std::exp (-6.0 * std::fmod (t, 0.5)); })) - count (tone (3.0, 220.0, [] (double t) { return 0.05 * std::exp (-6.0 * std::fmod (t, 0.5)); })), 0, 0.0);
    near ("noise at -70 dBFS is no note", count (noise (48000, 3.0e-4, 5)), 0, 0.0);
    {
        // The filter falls back in 3 ms. That must not click.
        Subject v ("filter.env-bloom");
        const Signal s = tone (2.0, 150.0, [] (double t) { return 0.2 * (1.0 - std::exp (-std::fmod (t, 0.25) / 0.004)) * std::exp (-10.0 * std::fmod (t, 0.25)); });
        const Signal out = v.settle().run (s).l;
        double dry = 0.0, wet = 0.0;
        for (double f = 9000.0; f < 20000.0; f += 211.0) { dry = std::max (dry, amplitude (s, 0, 96000, 48000.0, f)); wet = std::max (wet, amplitude (out, 0, 96000, 48000.0, f)); }
        between ("eight notes, energy above 9 kHz against the input, dB", db (wet / dry), -400.0, 12.0);
        between ("  against full scale, dB", db (wet), -400.0, -85.0);
    }
    Subject d ("filter.env-bloom");
    between ("share of one core, %", cost (d), 0.0, 2.0);
}
} // namespace

int main()
{
    touch(); followFilter(); moreControls(); rack(); bloom();
    for (const char* id : { "filter.env-touch", "filter.env-follow", "filter.env-rack" })
    {
        Subject d (id);
        between (std::string (id) + ", defaults, strings at -18 dBFS: fall of the filter within a note, octaves", noteSweep (d, -18.0), 0.3, 4.0);
    }
    for (const char* id : { "filter.env-touch", "filter.env-follow", "filter.env-rack", "filter.env-bloom" }) contract (id, true);
    return finish();
}
