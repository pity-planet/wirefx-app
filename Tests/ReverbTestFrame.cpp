// What every reverb of the family has to get right, whatever it sounds like: the
// measurements themselves, other sample rates, the end of the tail, turning knobs,
// block sizes.
#include "ReverbTestTools.h"
#include "../Source/dsp/effects/reverb/Networks.h"

using namespace reverbtest;

namespace
{
void measurements()
{
    // Noise that dies away with 60 dB in 2 s has a known answer for everything.
    Pair h { noise (5.0, 48000.0, 0.1, 1), noise (5.0, 48000.0, 0.1, 2), 48000.0 };
    for (Signal* s : { &h.l, &h.r }) for (size_t i = 0; i < s->size(); ++i) (*s)[i] *= std::pow (10.0, -1.5 * (double) i / 48000.0);
    double worst = 0.0;
    for (double hz : kBand) worst = std::max (worst, std::abs (bandDecay (h, hz) / 2.0 - 1.0));
    between ("measurement: decay of noise with 2 s, worst band", worst, 0.0, 0.05);
    const Flat f = flatness (h.l, 48000.0, 0.4, 0.68);
    close ("measurement: spread of its spectrum, dB", f.spread, 5.57, 0.3);
    double mean = 0.0; int n = 0; for (const auto& [ms, d] : density (h.l, 48000.0)) if (ms < 1000.0) { mean += d; ++n; }
    close ("measurement: density of its echoes", mean / n, 1.0, 0.03);

    // And a network whose filters are made for twice its delays must be found out.
    using namespace mr::reverb;
    static constexpr LineSet<8, 0> lines { { 1427, 1657, 1867, 2309, 2677, 3023, 3727, 4357 }, {}, {} };
    double heard[2];
    for (int wrong = 0; wrong < 2; ++wrong)
    {
        LineNetwork<8, 0, HadamardMix<8>> net; net.prepare (48000.0, 4357, 1.0);
        Primes primes; net.design (lines, Plan ({ wrong == 1 ? 1.0 : 2.0, 1.0, 250.0, 1.0, 4000.0 }, 48000.0, 1.0), primes, true);
        Pair p { Signal (48000 * 3), Signal (48000 * 3), 48000.0 };
        for (size_t i = 0; i < p.size(); ++i) { alignas (32) float in[8] {}, v[8]; if (i == 0) for (int k = 0; k < 8; ++k) in[k] = k % 2 ? -0.35f : 0.35f; net.process (in, v); float l, r; spreadOut<8> (v, l, r); p.l[i] = l; p.r[i] = r; }
        heard[wrong] = bandDecay (p, 1000.0);
    }
    share ("measurement: a network made for 2 s, s", heard[0], 2.0, 0.05);
    yes ("measurement: one with losses for twice its delays fails the 10 percent", std::abs (heard[1] / 2.0 - 1.0) > 0.3);
}

void rates()
{
    for (double fs : { 44100.0, 96000.0 })
        for (const char* id : { "reverb.open-hall", "reverb.warm-room", "reverb.bright-sheet", "reverb.twin-loop", "reverb.studio-plate", "reverb.combo-spring", "reverb.halo", "reverb.swirl-hall" })
        {
            Unit u (id, fs), v (id); plain (u); plain (v);
            const Pair h = u.impulse (3.5), g = v.impulse (3.5);
            const std::string at = std::string (id) + " at " + std::to_string ((int) (fs / 100.0) / 10.0).substr (0, 4) + " kHz";
            double worst = 0.0;
            for (int b = 2; b < 6; ++b) worst = std::max (worst, std::abs (bandDecay (h, kBand[b]) / v.fx().readout (b) - 1.0));
            between (at + ": decay against the display at 48 kHz, worst band", worst, 0.0, 0.10);
            const auto level = [] (const Pair& p) { Signal l = p.l, r = p.r; for (double q : { 0.541196, 1.306563 }) for (Signal* s : { &l, &r }) { Biquad::make (Biquad::low, p.fs, 6000.0, q).run (*s); Biquad::make (Biquad::high, p.fs, 200.0, q).run (*s); } return powerDb ((energy (l, p.fs, 0, 9) + energy (r, p.fs, 0, 9)) * p.fs); }; // of one sample of height 1, per hertz
            close (at + ": level against 48 kHz, dB", level (h) - level (g), 0.0, 1.0);
        }
}

void tails()
{
    for (const auto& id : all())
    {
        const Signal in = noise (0.5, 48000.0, 0.1, 9);
        Unit u (id);
        const std::string knob = u.find ("carryover") >= 0 ? "carryover" : (u.find ("trails") >= 0 ? "trails" : "");
        u.reset(); u.run (in);
        const double told = u.fx().tailSeconds();
        const Pair on = u.run (Signal ((size_t) (48000 * std::min (told * 1.4 + 1.0, 14.0)), 0.0));
        // Down by 60 dB for good, against the loudest hundredth of a second.
        double top = 1.0e-20, heard = 0.0;
        for (double t = 0.0; t + 0.01 < (double) on.size() / 48000.0; t += 0.01) { const double e = energy (on, t, t + 0.01); top = std::max (top, e); if (e > 1.0e-6 * top) heard = t; }
        between (id + ": tail in seconds, told " + std::to_string (told).substr (0, 4), heard, 0.0, told * 1.3 + 0.3);
        if (knob.empty()) continue;
        Unit v (id); v.set (knob, 0); v.reset(); v.run (in);
        const Pair off = v.run (Signal (9600, 0.0));
        between (id + ": " + knob + " off, 30 ms after the input, dB", powerDb (energy (off, 0.030, 0.2) + 1.0e-30), -400.0, -150.0);
        const Pair again = v.run (in), first = [&] { Unit w (id); w.set (knob, 0); w.reset(); return w.run (in); }();
        double d = 0.0, e = 0.0; for (size_t i = 0; i < again.size(); ++i) { d += (again.l[i] - first.l[i]) * (again.l[i] - first.l[i]); e += first.l[i] * first.l[i]; }
        between (id + ": and the next note, level against the first, dB", powerDb (energy (again, 0.0, 0.5) / energy (first, 0.0, 0.5)), -1.5, 1.5);
        (void) d; (void) e;
    }
}

void knobs()
{
    for (const auto& id : all())
    {
        // The same with blocks of 1, 37 and 512 samples.
        const Signal l = noise (0.4, 48000.0, 0.1, 3), r = noise (0.4, 48000.0, 0.1, 4);
        Pair p[3]; const int size[3] { 1, 37, 512 };
        for (int k = 0; k < 3; ++k) { Unit u (id, 48000.0, size[k]); u.reset(); p[k] = u.run (l, r); }
        double d = 0.0, e = 0.0;
        for (int k = 1; k < 3; ++k) for (size_t i = 0; i < p[0].size(); ++i) { d = std::max ({ d, std::abs (p[k].l[i] - p[0].l[i]), std::abs (p[k].r[i] - p[0].r[i]) }); e = std::max (e, std::abs (p[0].l[i])); }
        between (id + ": block sizes 1, 37, 512, largest difference, dB", db (d / e), -500.0, -80.0);

        // The decay is swept up and down in two seconds while a tone sounds. Steps in the
        // output may not grow much beyond those of the resting reverb.
        Unit u (id);
        const std::string knob = timeOf (u);
        if (knob.empty()) continue;
        const auto& spec = u.info().params[(size_t) u.index (knob)];
        u.wet().reset();
        const Signal tone = sine (4.0, 48000.0, 330.0, 0.1);
        std::vector<Signal> parts;
        double rest = 0.0, moving = 0.0, last = 0.0; bool finite = true;
        for (int k = 0; k < 400; ++k)
        {
            if (k >= 200) { const double x = std::abs (std::fmod (k / 50.0, 2.0) - 1.0); u.set (knob, spec.min * std::pow (std::min (8.0, (double) spec.max) / spec.min, x)); }
            const Pair q = u.run (Signal (tone.begin() + 480 * k, tone.begin() + 480 * (k + 1)));
            for (double v : q.l) { const double s = std::abs (v - last); last = v; finite = finite && std::isfinite (v); (k < 200 ? rest : moving) = std::max (k < 200 ? rest : moving, s); }
        }
        yes (id + ": the decay knob turned fast, output finite", finite);
        between (id + ": and no clicks: largest step against the resting reverb", moving / std::max (rest, 0.002), 0.0, 6.0);
    }
}
} // namespace

int main (int argc, char** argv)
{
    // Without an argument everything runs; with one, only that part.
    const std::string part = argc > 1 ? argv[1] : "";
    const auto wanted = [&part] (const char* name) { return part.empty() || part == name; };
    if (wanted ("measurements")) measurements();
    if (wanted ("rates")) rates();
    if (wanted ("tails")) tails();
    if (wanted ("knobs")) knobs();
    return finish();
}
