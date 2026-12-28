// Reverbs whose loudness over time is the effect, against the numbers of their
// specification.
#include "ReverbTestTools.h"
#include "../Source/dsp/effects/reverb/HallSets.h"

using namespace reverbtest;

namespace
{
void build (const std::string& id, const std::string& what, const Pair& h, double tenth, double half, double energyHalf)
{
    const Build b = buildUp (h, 0.05);
    share (id + ": " + what + ", within 10 dB of the loudest after, ms", b.tenth, tenth, 0.20);
    share (id + ": " + what + ", within 3 dB, ms", b.half, half, 0.20);
    share (id + ": " + what + ", half of all energy, ms", b.energyHalf, energyHalf, 0.20);
}
void held (const std::string& id)
{
    Unit u (id); u.wet(); if (u.find ("ducking") >= 0) u.set ("ducking", 0);
    u.reset(); u.run (noise (3.0, 48000.0, 0.1)); u.set ("hold", 1); u.run (Signal (24000, 0.0));
    const Pair a = u.run (Signal (48000, 0.0));
    for (int i = 0; i < 58; ++i) u.run (Signal (48000, 0.0));
    const Pair b = u.run (Signal (48000, 0.0));
    close (id + ": Infinite, level after a minute, dB", powerDb (energy (b, 0, 1) / energy (a, 0, 1)), 0.0, 0.5);
}

void slowBloom()
{
    const std::string id = "reverb.slow-bloom";
    checkTank ({ id, { 4.46, 4.25, 3.99, 3.63, 2.94, 2.16, 1.75 }, 480.0, 0.0, 0.2, true, [] (Unit& u) { u.set ("ducking", 0); } });
    const double want[3][3] { { 90, 150, 292 }, { 190, 320, 580 }, { 270, 540, 1004 } };
    const char* const names[3] { "Short", "Medium", "Long" };
    for (int k = 0; k < 3; ++k)
    {
        Unit u (id); u.wet().set ("ducking", 0).set ("rise", k).set ("highcut", 20000);
        const Pair h = u.impulse (8.0);
        build (id, names[k], h, want[k][0], want[k][1], want[k][2]);
        share (id + ": " + names[k] + ", decay at 1 kHz against the display", bandDecay (h, 1000.0, -20.0, -50.0) / u.fx().readout (3), 1.0, 0.10);
    }
    Unit open (id), ducked (id);
    open.wet().set ("ducking", 0); ducked.wet().set ("ducking", 100); open.reset(); ducked.reset();
    const Signal in = sine (3.0, 48000.0, 440.0, fromDb (-20.0));
    const Pair a = open.run (in), b = ducked.run (in);
    close (id + ": Ducking 100 with a steady -20 dBFS, dB", powerDb (energy (b, 1.5, 3.0) / energy (a, 1.5, 3.0)), -24.0, 2.0);
    {
        // It swells up in the pause: 63 % of the way back in 250 ms.
        open.reset(); ducked.reset();
        const Signal note = sine (4.0, 48000.0, 440.0, fromDb (-20.0), 2.0);
        const Pair c = open.run (note), d = ducked.run (note);
        double t = 2.0;
        while (t < 3.9 && powerDb (energy (d, t, t + 0.01) / energy (c, t, t + 0.01)) < -24.0 * std::exp (-1.0)) t += 0.005;
        share (id + ": Ducking, 63 % of the way back after, ms", 1000.0 * (t - 2.0), 250.0, 0.25);
    }
    held (id);
}

void glintBloom()
{
    using namespace mr::reverb;
    const std::string id = "reverb.glint-bloom";
    checkTank ({ id, { 4.31, 4.17, 4.00, 3.76, 3.23, 2.48, 1.99 }, 400.0, 0.0, 0.2, true, [] (Unit& u) { u.set ("feedback", 0); } });
    Unit u (id); u.wet().set ("feedback", 0).set ("highcut", 20000);
    build (id, "Feedback 0", u.impulse (8.0), 60, 130, 329);
    Diffuser<5> row; row.prepare (48000.0, kGlintBloomRow, 1.0, true); Primes primes;
    row.design (kGlintBloomRow, Plan ({ 4.0, 1.1, 250.0, 0.45, 4000.0 }, 48000.0, 1.0), primes, true);
    close (id + ": once round the build-up stage, ms", 1000.0 * row.seconds(), 359.0, 2.0);
    {
        // How far a tone spreads, in cents, below and above the crossover.
        double width[2];
        for (int k = 0; k < 2; ++k)
        {
            const double hz = k == 0 ? 200.0 : 2000.0;
            Unit v (id); v.wet().set ("modmix", 100).set ("depth", 100).set ("feedback", 0).set ("xover", 700).set ("decay", 8).set ("rate", 1.5); v.reset();
            width[k] = 1200.0 * std::log2 (1.0 + lineWidth (v.run (sine (4.0, 48000.0, hz, 0.2, 2.0)), 2.1, 65536, hz, 0.06 * hz) / hz);
        }
        std::printf ("      spread %.1f cents at 200 Hz, %.1f cents at 2 kHz\n", width[0], width[1]);
        between (id + ": spread of 2 kHz against 200 Hz with the later modulation", width[1] / width[0], 3.0, 50.0);
    }
    {
        // With Mod Mix at 0 it does not matter where the crossover is.
        Pair h[2];
        for (int k = 0; k < 2; ++k) { Unit v (id); v.wet().set ("modmix", 0).set ("depth", 0).set ("feedback", 0).set ("xover", k == 0 ? 100 : 700); h[k] = v.impulse (3.0); }
        double worst = 0.0;
        for (double hz : { 125.0, 250.0, 500.0, 700.0, 1000.0, 2000.0, 4000.0 }) worst = std::max (worst, std::abs (powerDb (energy (third (h[0].l, 48000.0, hz), 48000.0, 0.0, 3.0) / energy (third (h[1].l, 48000.0, hz), 48000.0, 0.0, 3.0))));
        between (id + ": Mod Mix 0, crossover at 100 against 700 Hz, worst band, dB", worst, 0.0, 0.5);
    }
    {
        Unit v (id); v.wet().set ("feedback", 100).set ("decay", 0.5);
        const Pair h = v.impulse (12.5);
        double top = 0.0; for (double t = 0.0; t < 2.0; t += 0.1) top = std::max (top, energy (h, t, t + 0.1));
        between (id + ": Feedback 100, Decay 0.5 s, after 12 s, dB", powerDb (energy (h, 12.0, 12.1) / top), -400.0, -60.0);
        // The swell comes round every 359 ms with 0.8 of its height, less what the row itself
        // loses at the 8 s it is made for then.
        share (id + ": and yet longer than 0.5 s: decay, s", bandDecay (h, 500.0, -10.0, -40.0), 60.0 / (60.0 / 8.0 - db (0.8) / 0.359), 0.25);
    }
}

void shapedTail()
{
    const std::string id = "reverb.shaped-tail";
    // Centre of the energy of each drawn shape, by integration.
    const auto shape = [] (int k, double u)
    {
        const double bell = std::exp (-0.5 * std::pow ((u - 0.5) / 0.18, 2.0)), roof = 1.0 - std::abs (2.0 * u - 1.0);
        const double all[8] { u, (std::pow (10.0, 2.0 * u) - 1.0) / 99.0, std::log10 (1.0 + 99.0 * u) / 2.0, bell, 1.0 - bell, roof, 1.0 - roof, 1.0 };
        return all[k];
    };
    const double listed[8] { 0.75, 0.895, 0.608, 0.5, 0.5, 0.5, 0.5, 0.5 };
    const double quarter[8][4] { { 0.016, 0.109, 0.297, 0.578 }, { 0, 0.007, 0.085, 0.908 }, { 0.11, 0.233, 0.303, 0.354 }, { 0.025, 0.475, 0.475, 0.025 }, { 0.441, 0.059, 0.059, 0.441 }, { 0.062, 0.438, 0.438, 0.062 }, { 0.438, 0.062, 0.062, 0.438 }, { 0.25, 0.25, 0.25, 0.25 } };
    double loud[8];
    for (int k = 0; k < 8; ++k)
    {
        Unit u (id); u.wet().set ("shape", k).set ("decay", 1.0).set ("diffusion", 0).set ("mod", 0);
        const std::string name = u.info().params[(size_t) u.index ("shape")].choices[(size_t) k];
        const Pair h = u.impulse (1.3);
        double e = 0.0, m = 0.0, q[4] {}, a = 0.0, b = 0.0;
        for (size_t i = 0; i < h.size(); ++i) { const double x = h.l[i] * h.l[i] + h.r[i] * h.r[i]; e += x; m += x * (double) i / 48000.0; if (i < 48000) q[i / 12000] += x; }
        for (int i = 0; i < 20000; ++i) { const double v = (i + 0.5) / 20000, s = shape (k, v); a += s * s; b += v * s * s; }
        close (id + ": " + name + ", centre of the energy", m / e, b / a, 0.03);
        close (id + ": and the specification says", b / a, listed[k], 0.002);
        double worst = 0.0; for (int i = 0; i < 4; ++i) worst = std::max (worst, std::abs (q[i] / e - quarter[k][i]));
        between (id + ": " + name + ", energy per quarter, worst difference", worst, 0.0, 0.01);
        Unit v (id); v.wet().set ("shape", k); v.reset();
        loud[k] = powerDb (energy (v.run (noise (4.0, 48000.0, 0.1)), 1.0, 4.0));
    }
    between (id + ": loudness over the eight shapes, dB", *std::max_element (loud, loud + 8) - *std::min_element (loud, loud + 8), 0.0, 1.0);
    {
        Unit u (id); u.wet().set ("shape", 7).set ("decay", 0.5).set ("diffusion", 60);
        const Pair h = u.impulse (0.8);
        between (id + ": Full, 60 ms after the end, dB", powerDb (energy (h, 0.56, 0.58) / energy (h, 0.24, 0.26)), -400.0, -40.0);
        between (id + ": Full, silent after 150 ms, dB", powerDb (energy (h, 0.65, 0.8) / energy (h, 0.1, 0.25)), -400.0, -90.0);
        u.set ("latedry", 100).set ("highcut", 20000);
        const Pair d = u.impulse (0.8);
        const Peak p = largest (d.l, 48000.0, 400.0, 600.0);
        close (id + ": Late Dry comes after, samples", 48.0 * p.ms, 24000.0, 1.0);
        close (id + ": and is the dry sound, height", p.height, 1.0, 0.25);
    }
    {
        Unit u (id); u.wet().set ("spread", 0); const Pair h = u.impulse (0.8);
        between (id + ": Spread 0 is mono, correlation", correlation (h, 0.0, 0.8), 0.9999, 1.0);
        u.set ("spread", 10); const Pair g = u.impulse (0.8);
        between (id + ": Spread 10, correlation of the sides", std::abs (correlation (g, 0.0, 0.8)), 0.0, 0.2);
    }
}

// A tank by itself, built from the family's parts and the numbers of the specification.
template <int K>
Pair tankAlone (const mr::reverb::LineSet<8, 1>& lines, const mr::reverb::DiffuserSet<K>* front, const mr::reverb::Curve& curve, double seconds, mr::reverb::Balance& balance)
{
    using namespace mr::reverb;
    LineNetwork<8, 1, TurnedMix<8>> net; net.prepare (48000.0, lines.longest(), 1.0);
    Diffuser<K> row; Primes primes; const Plan plan (curve, 48000.0, 1.0);
    if (front != nullptr) { row.prepare (48000.0, *front); row.design (*front, plan, primes, true); row.density (*front, 1.0, true); }
    net.design (lines, plan, primes, true); net.allpassGain (0, lines.gain[0], true);
    balance = net.balance();
    Pair p { Signal ((size_t) (48000 * seconds)), Signal ((size_t) (48000 * seconds)), 48000.0 };
    for (size_t i = 0; i < p.size(); ++i)
    {
        alignas (32) float in[8], v[8]; float l = i == 0 ? 1.0f : 0.0f, r = l;
        if (front != nullptr) row.process (l, r);
        spreadIn<8> (in, l, r); net.process (in, v); spreadOut<8> (v, l, r);
        p.l[i] = l; p.r[i] = r;
    }
    return p;
}
void checkAlone (const std::string& id, const Pair& h, const mr::reverb::Balance& balance, const std::array<double, 7>& decay, double denseBefore)
{
    double shown = 0.0, heard = 0.0;
    for (size_t b = 0; b < 7; ++b) { shown = std::max (shown, std::abs (balance.decay ((int) b) / decay[b] - 1.0)); heard = std::max (heard, std::abs (bandDecay (h, kBand[b]) / decay[b] - 1.0)); }
    between (id + ": tank alone, decay by its filters, worst band", shown, 0.0, 0.10);
    between (id + ": tank alone, decay of the sound, worst band", heard, 0.0, 0.10);
    between (id + ": tank alone, dense after, ms", dense (h.l, 48000.0), 0.0, denseBefore);
    const Flat f = flatness (h.l, 48000.0, 0.5, 0.68);
    between (id + ": tank alone, spread of the late spectrum, dB", f.spread, 0.0, 7.5); between (id + ": tank alone, highest peak, dB", f.peak, 0.0, 15.0);
    between (id + ": tank alone, correlation of the sides", std::abs (correlation (h, 0.1, 0.6)), 0.0, 0.2);
}

void repeatHaze()
{
    const std::string id = "reverb.repeat-haze";
    const std::array<double, 7> table { 2.60, 2.58, 2.54, 2.39, 2.01, 1.53, 1.27 };
    mr::reverb::Balance balance;
    const Pair alone = tankAlone<1> (mr::reverb::kRepeatHazeLines, nullptr, mr::reverb::kRepeatHazeCurve, 4.0, balance);
    checkAlone (id, alone, balance, table, 250.0);
    Unit u (id); u.wet();
    const Pair h = u.impulse (4.5);
    for (int b = 0; b < 7; ++b)
    {
        share (id + ": display at " + std::to_string ((int) kBand[b]) + " Hz, s", u.fx().readout (b), table[(size_t) b], 0.10);
        share (id + ": echoes and tank together there, s", bandDecay (h, kBand[b]), u.fx().readout (b), 0.10);
    }
    // Distance of the repeats: autocorrelation of the loudness.
    std::vector<double> e; double s = 0.0;
    for (size_t i = 0; i < (size_t) (48000 * 1.5); ++i) { s += 0.004 * (h.l[i] * h.l[i] + h.r[i] * h.r[i] - s); if (i % 24 == 0) e.push_back (s); }
    double mean = 0.0; for (double v : e) mean += v / (double) e.size();
    double best = -1.0, at = 0.0;
    for (int lag = 60; lag < 400; ++lag) { double c = 0.0; for (size_t i = 0; i + (size_t) lag < e.size(); ++i) c += (e[i] - mean) * (e[i + (size_t) lag] - mean); if (c > best) { best = c; at = 0.5 * lag; } }
    close (id + ": distance of the repeats, ms", at, 110.0, 1.0);
    // From repeat to repeat at 1 kHz: a line through twelve of them. With a pulse on the
    // left only, the echoes stay there; the tank, which fades faster, is on both sides.
    u.reset();
    Signal pulse ((size_t) (48000 * 2)); pulse[0] = 0.5;
    const Signal b = octave (u.run (pulse, Signal (pulse.size(), 0.0)).l, 48000.0, 1000.0);
    double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (int k = 3; k < 15; ++k) { const double y = powerDb (energy (b, 48000.0, 0.11 * k - 0.015, 0.11 * k + 0.040)); ++n; sx += k; sy += y; sxx += k * k; sxy += k * y; }
    close (id + ": from repeat to repeat at 1 kHz, dB", (n * sxy - sx * sy) / (n * sxx - sx * sx), -60.0 * 0.110 / table[3], 0.3); // 2.39 s there; the 2.6 s of the knob belong to the middle of the band
    for (double ms : { 40.0, 190.0 })
    {
        Unit v (id); v.wet().set ("predelay", ms);
        const Pair g = v.impulse (1.0);
        size_t i = 0; while (std::abs (g.l[i]) < 0.05) ++i;
        close (id + ": first repeat, ms", (double) i / 48.0, ms - 8.4, 0.3); // the two all-passes, 8.5 ms, come behind the first one
    }
}

void grainPad()
{
    const std::string id = "reverb.grain-pad";
    mr::reverb::Balance balance;
    const Pair alone = tankAlone<3> (mr::reverb::kGrainPadLines, &mr::reverb::kGrainPadDiffuser, mr::reverb::kGrainPadCurve, 5.0, balance);
    checkAlone (id, alone, balance, { 3.21, 3.30, 3.38, 3.29, 2.93, 2.33, 1.92 }, 220.0);
    {
        Unit u (id); u.wet().reset();
        const Pair p = u.run (sine (8.0, 48000.0, 440.0, 0.2));
        close (id + ": Stable, centre of a 440 Hz tone, cents", cents (centre (p.l, 48000.0, 2.0, 262144, 440.0, 0.03), 440.0), 0.0, 5.0);
    }
    {
        Unit u (id); u.wet().set ("condition", 1).set ("dwell", 100); u.reset();
        const Pair p = u.run (sine (6.0, 48000.0, 440.0, 0.2, 1.0));
        const double one = centre (p.l, 48000.0, 1.0 + 0.66, 32768, 440.0, 0.08), three = centre (p.l, 48000.0, 1.0 + 2.66, 32768, 440.0, 0.08);
        between (id + ": Critical, 3 s after a tone against 1 s after it, cents", cents (three, one), 10.0, 40.0);
        // Two looks at one tone are a matter of luck. A line through ten looks at three tones
        // gives the climb: twelve cents for every second since the sound was played, a little
        // less because the tank gives back what is older.
        double slope = 0.0;
        for (double hz : { 440.0, 880.0, 1320.0 })
        {
            Unit v (id); v.wet().set ("condition", 1).set ("dwell", 100); v.reset();
            const Pair q = v.run (sine (8.6, 48000.0, hz, 0.2, 0.3));
            double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
            for (double t = 0.5; t < 8.0; t += 0.75) { const double y = cents (0.5 * (centre (q.l, 48000.0, t, 16384, hz, 0.06) + centre (q.r, 48000.0, t, 16384, hz, 0.06)), hz); ++n; sx += t; sy += y; sxx += t * t; sxy += t * y; }
            slope += (n * sxy - sx * sy) / (n * sxx - sx * sx) / 3.0;
        }
        between (id + ": Critical, climb in cents per second", slope, 6.5, 13.0);
    }
    {
        // Hazard: an octave down, the tone, a fifth, an octave and a twelfth up, and nothing in between.
        Unit u (id); u.wet().set ("condition", 2).set ("dwell", 0); u.reset();
        const Pair p = u.run (sine (12.0, 48000.0, 440.0, 0.1));
        std::vector<double> s (65536);
        for (int k = 0; k < 7; ++k) for (const Signal* x : { &p.l, &p.r }) { const auto q = spectrum (*x, 48000.0, 1.0 + 1.3 * k, 131072); for (size_t i = 0; i < s.size(); ++i) s[i] += q[i]; }
        const auto at = [&s] (double steps) { double e = 0.0; const int c = (int) (440.0 * std::exp2 (steps / 12.0) * 131072 / 48000); for (int i = -8; i <= 8; ++i) e += s[(size_t) (c + i)]; return powerDb (e); };
        for (double steps : { -12.0, 7.0, 12.0, 19.0 })
        {
            char text[80]; std::snprintf (text, sizeof text, "%s: Hazard, %+.0f semitones against 1.5 beside it, dB", id.c_str(), steps);
            between (text, at (steps) - std::max (at (steps - 1.5), at (steps + 1.5)), 10.0, 100.0);
        }
    }
    {
        Unit u (id); for (const auto& p : u.info().params) u.set (p.id, p.max);
        u.set ("level", 0).reset();
        u.run (noise (4.0, 48000.0, 0.3));
        double top = 0.0;
        for (int k = 0; k < 30; ++k) { const Pair p = u.run (Signal (48000, 0.0)); for (size_t i = 0; i < p.size(); ++i) top = std::max ({ top, std::abs (p.l[i]), std::abs (p.r[i]) }); }
        between (id + ": Hazard, everything at its most, 30 s after the input, largest sample", top, 0.0, 1.0);
    }
    {
        // A strummed chord: attacks vanish.
        Signal x (48000 * 4);
        for (double hz : { 110.0, 164.81, 220.0, 277.18, 329.63 }) for (int n = 1; n < 20; ++n) for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / 48000.0; x[i] += 0.03 / n * std::sin (2.0 * kPi * hz * n * t + n) * std::exp (-t * (1.5 + 0.004 * hz * n)); }
        Unit u (id); u.wet().reset();
        const Pair p = u.run (x);
        const auto crest = [] (const Signal& s) { double top = 0.0, e = 0.0; for (double v : s) { top = std::max (top, std::abs (v)); e += v * v / (double) s.size(); } return powerDb (top * top / e); };
        between (id + ": crest of a chord, dry against pad, dB", crest (x) - crest (p.l), 6.0, 40.0);
    }
}
} // namespace

int main()
{
    slowBloom(); glintBloom(); shapedTail(); repeatHaze(); grainPad();
    return finish();
}
