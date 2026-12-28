// The seven treadle wahs without a public circuit. Published numbers where there are
// any, else the targets of research/specs/filter.json; curves against second-order
// formulas written down here from those targets.
#include "FilterTestTools.h"

using namespace filtertest;

namespace
{
// (low w^2 + band w/q s + dry (s^2 + w/q s + w^2)) / (s^2 + w/q s + w^2) at s = j 2 pi hz
Complex section (double hz, double centre, double q, double low, double band, double dry = 0.0)
{
    const Complex s (0.0, hz / centre);
    return (low + band * s / q) / (s * s + s / q + 1.0) + dry;
}
double worstDb (const Response& r, const std::function<Complex (double)>& want, std::initializer_list<double> at, double makeup = 1.0)
{
    double worst = 0.0;
    for (double hz : at) worst = std::max (worst, std::abs (r.gainDb (hz) - db (std::abs (want (hz)) * makeup)));
    return worst;
}

void dark()
{
    std::puts ("--- filter.wah-dark");
    Subject u ("filter.wah-dark");
    u.set ("level", 0.0);
    const double centre[] { 320.0, std::sqrt (320.0 * 1500.0), 1500.0 }, q[] { 9.0, std::sqrt (9.0 * 2.5), 2.5 };
    for (int k = 0; k < 3; ++k)
    {
        const Response r (u.set ("position", 5.0 * k));
        const auto p = r.peak (centre[k] * 0.6, centre[k] * 1.6);
        const std::string at = "position " + std::to_string (5 * k) + ": ";
        share (at + "peak, Hz", p.hz, centre[k], 3.0);
        near (at + "peak, dB", p.db, 20.0, 1.0);
        share (at + "Q", p.q, q[k], 8.0);
        near (at + "100 Hz, dB", r.gainDb (100.0), -6.0, 0.5);
        // Above the peak only the band-pass is left: 10 / q octaves of 6 dB away.
        const double f = 8.0 * centre[k], skirt = std::abs (section (f, centre[k], q[k], 0.0, 10.0));
        if (f < 8000.0) near (at + "three octaves above, dB", r.gainDb (f), db (skirt), 0.6);
    }
    u.set ("position", 0.0);
    const double forward = Response (u.set ("contour", 0)).gainDb (100.0), back = Response (u.set ("contour", 1)).gainDb (100.0);
    near ("contour: 100 Hz, forward minus back, dB", forward - back, 4.5, 1.0);
    // The limiter takes the peak, not the lows: a 60 Hz tone keeps its size under a loud peak.
    u.set ("contour", 0).set ("position", 5.0).settle();
    const double hz = centre[1];
    const Signal quiet = u.run (sine (24000, 48000.0, hz, 0.01)).l, loud = u.settle().run (sine (24000, 48000.0, hz, 0.5)).l;
    near ("quiet tone at the peak, dB", db (amplitude (quiet, 12000, 12000, 48000.0, hz) / 0.01), 20.0, 1.0);
    // 4 V of limited peak and the plain lows: at most 4 / pi * 4 V + 0.385 * 2.18 V.
    between ("loud tone at the peak levels off, fundamental in volts", amplitude (loud, 12000, 12000, 48000.0, hz) * kVolts, 4.0, 5.95);
    Signal both = sine (24000, 48000.0, hz, 0.5); const Signal low = sine (24000, 48000.0, 62.5, 0.2);
    for (size_t i = 0; i < both.size(); ++i) both[i] += low[i];
    const double alone = amplitude (u.settle().run (low).l, 12000, 12000, 48000.0, 62.5), under = amplitude (u.settle().run (both).l, 12000, 12000, 48000.0, 62.5);
    near ("lows under a loud peak, dB against alone", db (under / alone), 0.0, 1.0);
}

void straight()
{
    std::puts ("--- filter.wah-straight");
    Subject u ("filter.wah-straight");
    u.set ("level", 0.0);
    const double want[] { 380.0, 935.0, 2300.0 };
    double lowest = 100.0, highest = -100.0;
    for (int k = 0; k < 3; ++k)
    {
        const Response r (u.set ("position", 5.0 * k));
        const auto p = r.peak (want[k] * 0.6, want[k] * 1.6);
        share ("position " + std::to_string (5 * k) + ": peak, Hz", p.hz, want[k], 2.0);
        // 15 dB at the centre: a floor of -10 dB, a broad lift of 0.8 and the narrow rest.
        const double c = 380.0 * std::pow (2300.0 / 380.0, 0.5 * k), top = fromDb (15.0), floor = fromDb (-10.0);
        between ("  curve against the formula, dB", worstDb (r, [&] (double hz) { return section (hz, c, 4.0, 0.0, top - floor - 0.8, floor) + section (hz, c, 0.6, 0.0, 0.8); }, { 40.0, 200.0, 500.0, 900.0, 1400.0, 3000.0 }), 0.0, 0.25);
        near ("  floor at 10 Hz, dB", r.gainDb (10.0), -10.0, 0.6);
    }
    for (int k = 0; k <= 10; ++k) { const double c = 380.0 * std::pow (2300.0 / 380.0, 0.1 * k); const auto p = Response (u.set ("position", k)).peak (c * 0.7, c * 1.4); lowest = std::min (lowest, p.db); highest = std::max (highest, p.db); }
    between ("peak height over the whole travel, spread in dB", highest - lowest, 0.0, 0.5);
    near ("peak height, dB", highest, 15.0, 0.3);
}

void bassFocus()
{
    std::puts ("--- filter.wah-bassq");
    Subject u ("filter.wah-bassq");
    u.set ("level", 0.0);
    const double hz[] { 180.0, 569.2, 1800.0 }, gain[] { 25.0, 28.5, 32.0 };
    for (int k = 0; k < 3; ++k)
    {
        const auto p = Response (u.set ("position", 5.0 * k)).peak (hz[k] * 0.6, hz[k] * 1.6);
        share ("position " + std::to_string (5 * k) + ": centre, Hz", p.hz, hz[k], 3.0);
        near ("  gain there, dB", p.db, gain[k], 1.0);
    }
    u.set ("position", 5.0);
    const Response wide (u.set ("q", 0.0)), narrow (u.set ("q", 10.0));
    share ("Q Trim at 0: Q", wide.peak (250.0, 1300.0).q, 1.5, 10.0);
    share ("Q Trim at 10: Q", narrow.peak (400.0, 800.0).q, 9.0, 8.0);
    between ("lows kept by the wide setting at 40 Hz, dB more", wide.gainDb (40.0) - narrow.gainDb (40.0), 12.0, 40.0);
    u.set ("q", 3.0).set ("boost", 0.0);
    const double before = Response (u, false, 1.0, 2.0e-4).gainDb (569.0), after = Response (u.set ("boost", 20.0), false, 1.0, 2.0e-4).gainDb (569.0);
    near ("boost, dB", after - before, 20.0, 0.5);
    u.settle();
    // Squared off by the op-amps at 4 V: a fundamental of 4 / pi * 4 V.
    share ("fundamental of a tone far beyond the supply, V", amplitude (u.run (sine (24000, 48000.0, 569.0, 0.5)).l, 12000, 12000, 48000.0, 569.0) * kVolts, 4.0 * 4.0 / kPi, 2.0);
}

void studio()
{
    std::puts ("--- filter.wah-studio");
    Subject u ("filter.wah-studio");
    u.set ("effect", 100.0);
    const char* names[] { "Bold", "Neutral", "Extended" };
    const double ends[3][2] { { 280.0, 1500.0 }, { 420.0, 2200.0 }, { 220.0, 2600.0 } }, q[] { 2.8, 2.2, 3.5 }, top[] { 16.0, 12.0, 16.0 };
    double lows[3] {};
    for (int v = 0; v < 3; ++v)
    {
        u.set ("voicing", v);
        for (int e = 0; e < 2; ++e)
        {
            const auto p = Response (u.set ("position", 100.0 * e)).peak (ends[v][e] * 0.6, ends[v][e] * 1.6);
            share (std::string (names[v]) + (e == 0 ? ", heel: peak, Hz" : ", toe: peak, Hz"), p.hz, ends[v][e], 3.0);
        }
        const double c = std::sqrt (ends[v][0] * ends[v][1]);
        const Response r (u.set ("position", 50.0));
        const auto p = r.peak (c * 0.6, c * 1.6);
        share (std::string (names[v]) + ", middle: Q", p.q, q[v], 8.0);
        near (std::string (names[v]) + ", middle: peak, dB", p.db, top[v], 0.6);
        lows[v] = r.gainDb (60.0);
    }
    between ("Bold has more lows than Neutral at 60 Hz, dB", lows[0] - lows[1], 2.0, 6.0);
    near ("Pedal Min and Max at 25 and 75 % narrow the travel, Hz", Response (u.set ("voicing", 1).set ("min", 25.0).set ("max", 75.0).set ("position", 0.0)).peak (400.0, 1200.0).hz, 420.0 * std::pow (2200.0 / 420.0, 0.25), 12.0);
    near ("Min above Max turns the pedal round, Hz", Response (u.set ("min", 100.0).set ("max", 0.0)).peak (1400.0, 3000.0).hz, 2200.0, 66.0);
    u.set ("min", 0.0).set ("max", 100.0).set ("effect", 0.0).set ("direct", 100.0);
    double worst = 0.0;
    for (double position : { 0.0, 37.0, 100.0 }) { const Response r (u.set ("position", position)); for (double hz : { 30.0, 420.0, 2200.0, 15000.0 }) worst = std::max (worst, std::abs (r.gainDb (hz))); }
    between ("Direct Mix 100, Effect Level 0: off bypass by, dB", worst, 0.0, 0.1);
}

void reso()
{
    std::puts ("--- filter.wah-reso");
    Subject u ("filter.wah-reso");
    u.set ("effect", 100.0);
    // H = 1 / ((s^2 + s + 1)^2 - r s^2), r = 1 - 1 / gain
    // The frequency axis is bent the way the trapezoidal rule bends it at twice the rate.
    const auto curve = [] (double hz, double centre) { const Complex s (0.0, std::tan (kPi * hz / 96000.0) / std::tan (kPi * centre / 96000.0)), d = s * s + s + 1.0; return 1.0 / (d * d - (1.0 - 1.0 / fromDb (18.0)) * s * s); };
    const double middle = std::sqrt (180.0 * 5000.0);
    for (const auto& [position, centre] : { std::pair (0.0, 180.0), std::pair (50.0, middle), std::pair (100.0, 5000.0) })
    {
        const Response r (u.set ("position", position), false, 1.0, 2.0e-4);
        const auto p = r.peak (centre * 0.7, centre * 1.4);
        share ("position " + std::to_string ((int) position) + ": peak, Hz", p.hz, centre, 3.0);
        near ("  resonance over the pass band, dB", p.db, 18.0, 0.5);
        const double c = centre;
        between ("  curve against the formula, dB", worstDb (r, [&] (double hz) { return curve (hz, c); }, { 0.2 * c, 0.6 * c, c, 1.5 * c, 2.0 * c }), 0.0, 0.1);
    }
    const Response r (u.set ("position", 50.0), false, 1.0, 2.0e-4);
    near ("two octaves above the peak, dB", r.gainDb (4.0 * middle), -48.0, 3.0);
    near ("40 Hz, dB", r.gainDb (40.0), 0.0, 0.5);
    // The loop's tanh takes resonance from loud signals and never lets it run away.
    const double quiet = amplitude (u.settle().run (sine (24000, 48000.0, middle, 0.002)).l, 12000, 12000, 48000.0, middle) / 0.002;
    const double loud = amplitude (u.settle().run (sine (24000, 48000.0, middle, 0.3)).l, 12000, 12000, 48000.0, middle) / 0.3;
    between ("resonance lost by a loud tone, dB", db (quiet / loud), 6.0, 18.0);
    double worst = 0.0;
    u.set ("effect", 0.0).set ("direct", 100.0);
    const Response d (u);
    for (double hz : { 30.0, 950.0, 15000.0 }) worst = std::max (worst, std::abs (d.gainDb (hz)));
    between ("Direct Mix alone: off bypass by, dB", worst, 0.0, 0.1);
}

void lowKeep()
{
    std::puts ("--- filter.wah-lowkeep");
    Subject u ("filter.wah-lowkeep");
    {
        // With both controls down only the lows are left: two maximally flat pairs at 140 Hz.
        const Response lows (Subject ("filter.wah-lowkeep").set ("effect", 0.0).set ("direct", 0.0));
        near ("the lows alone at 140 Hz, dB", lows.gainDb (140.0), -6.02, 0.05);
        near ("  at 280 Hz, dB", lows.gainDb (280.0), -24.61, 0.1);
    }
    double worst = 0.0;
    for (int k = 0; k <= 10; ++k) worst = std::max (worst, std::abs (Response (u.set ("position", 10.0 * k)).gainDb (50.0)));
    between ("50 Hz over the whole travel: off unity by, dB", worst, 0.0, 0.5);
    for (int k = 0; k <= 4; ++k)
    {
        const double want = 160.0 * std::pow (1300.0 / 160.0, 0.25 * k);
        share ("position " + std::to_string (25 * k) + ": peak, Hz", Response (u.set ("position", 25.0 * k)).peak (want * 0.7, want * 1.6).hz, want, 4.0);
    }
    u.set ("effect", 0.0).set ("direct", 100.0).set ("position", 30.0);
    const Response r (u);
    worst = 0.0;
    for (double hz : { 30.0, 100.0, 140.0, 200.0, 1000.0, 12000.0 }) worst = std::max (worst, std::abs (r.gainDb (hz)));
    between ("Direct Mix alone: the crossover adds up to unity within, dB", worst, 0.0, 0.05);
}

void expression()
{
    std::puts ("--- filter.wah-expression");
    Subject u ("filter.wah-expression");
    for (const auto& [position, want] : { std::pair (0.0, 200.0), std::pair (5.0, 632.5), std::pair (10.0, 2000.0) })
        share ("position " + std::to_string ((int) position) + ": peak, Hz", Response (u.set ("position", position)).peak (want * 0.6, want * 1.6).hz, want, 3.0);
    u.set ("position", 5.0);
    const auto wide = Response (u.set ("intensity", 0.0)).peak (250.0, 1500.0), narrow = Response (u.set ("intensity", 10.0)).peak (500.0, 800.0);
    share ("Intensity 0: Q", wide.q, 1.0, 10.0);
    share ("Intensity 10: Q", narrow.q, 10.0, 10.0);
    between ("the peak grows with Intensity, dB", narrow.db - wide.db, 6.0, 20.0);
    between ("fundamental of a low string kept at 41 Hz, dB", Response (u.set ("intensity", 5.0)).gainDb (41.0), -8.0, 0.0);
    near ("Out Level at 12 dB", Response (u.set ("outLevel", 12.0)).gainDb (632.0) - Response (u.set ("outLevel", 0.0)).gainDb (632.0), 12.0, 0.05);

    // Bypass at the heel: the input comes out bit for bit, and the way there is smooth.
    u.set ("autoBypass", 1.0).set ("position", 5.0).settle();
    const Signal in = noise (48000, 0.2, 33);
    Signal l = in, r = in;
    u.run (l.data(), r.data(), 9600);
    u.set ("position", 0.0);
    u.run (l.data() + 9600, r.data() + 9600, 24000);
    double apart = 0.0;
    for (int i = 9600 + 7200; i < 33600; ++i) apart = std::max (apart, (double) std::abs (l[(size_t) i] - in[(size_t) i]));
    between ("resting at the heel for 150 ms: output minus input", apart, 0.0, 0.0);
    u.set ("position", 3.0);
    u.run (l.data() + 33600, r.data() + 33600, 14400);
    apart = 0.0;
    for (int i = 33600 + 2400; i < 48000; ++i) apart = std::max (apart, (double) std::abs (l[(size_t) i] - in[(size_t) i]));
    between ("pedal lifted: the wah is back", apart, 0.05, 10.0);
    u.set ("bypassEnd", 1.0).set ("position", 10.0).settle();
    l = r = in; u.run (l.data(), r.data(), 9600);
    apart = 0.0;
    for (int i = 2400; i < 9600; ++i) apart = std::max (apart, (double) std::abs (l[(size_t) i] - in[(size_t) i]));
    between ("resting at the toe with that end chosen", apart, 0.0, 0.0);
    // The crossfade itself: no jump in a steady tone.
    u.set ("bypassEnd", 0.0).set ("position", 0.2).settle();
    Signal tone = sine (19200, 48000.0, 200.0, 0.2), other = tone;
    u.run (tone.data(), other.data(), 9600); u.set ("position", 0.0); u.run (tone.data() + 9600, other.data() + 9600, 9600);
    double jump = 0.0;
    for (size_t i = 4801; i < tone.size(); ++i) jump = std::max (jump, (double) std::abs (tone[i] - tone[i - 1]));
    between ("largest step between samples while crossing over", jump, 0.0, 2.0 * kPi * 200.0 / 48000.0 * 0.2 * 3.6 * 1.2);
}
} // namespace

int main()
{
    dark(); straight(); bassFocus(); studio(); reso(); lowKeep(); expression();
    std::puts ("--- every block");
    for (const char* id : { "filter.wah-dark", "filter.wah-straight", "filter.wah-bassq", "filter.wah-studio", "filter.wah-reso", "filter.wah-lowkeep", "filter.wah-expression" })
    {
        Subject u (id);
        const double end = u.info().params[0].max;
        double folded = -400.0;
        for (double at : { 0.0, 0.5, 1.0 }) folded = std::max (folded, aliasDb (u.set ("position", at * end), 1000.0, -20.0));
        between (std::string (id) + ", folded harmonics of 1 kHz at -20 dBFS, dB", folded, -400.0, -80.0);
        between (std::string (id) + ", share of one core, %", cost (u.set ("position", 0.5 * end).settle()), 0.0, 2.0);
        contract (id);
    }
    return finish();
}
