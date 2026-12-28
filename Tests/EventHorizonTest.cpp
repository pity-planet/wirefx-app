// Checks of the block "Event Horizon" (reverb.event-horizon), from the outside only.
#include "../Source/dsp/core/Dsp.h"
#include "../Source/dsp/core/Effect.h"
#include "../Source/dsp/effects/reverb/register.h"

#include <chrono>
#include <cstdio>
#include <cstring>

namespace mr::reverb { void addEventHorizon (Registry&); }

namespace
{
using namespace mr;
int failures = 0;
void check (bool ok, const char* what, double got, const char* wanted)
{
    if (! ok) ++failures;
    std::printf ("%s  %-58s %10.4g   (%s)\n", ok ? "ok  " : "FAIL", what, got, wanted);
}

struct Rig
{
    const EffectDef* def; std::unique_ptr<Effect> fx; double fs; int block; std::vector<float> l, r;
    Rig (const Registry& reg, double rate = 48000.0, int size = 512) : def (reg.find ("reverb.event-horizon")), fx (def->create()), fs (rate), block (size)
    {
        fx->prepare (fs, 512);
        set ("mix", 100);
    }
    Rig& set (const char* id, float v)
    {
        for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) { fx->setParameter ((int) i, v); return *this; }
        std::printf ("FAIL  no parameter %s\n", id); ++failures; return *this;
    }
    // Runs `seconds` with input from `source (sample)` and appends to l and r.
    template <typename F> Rig& run (double seconds, F&& source)
    {
        const size_t start = l.size(), n = (size_t) (seconds * fs);
        l.resize (start + n); r.resize (start + n);
        for (size_t i = 0; i < n; ++i) l[start + i] = r[start + i] = (float) source ((int) i);
        for (size_t i = 0; i < n; i += (size_t) block)
        {
            Block b; b.left = &l[start + i]; b.right = &r[start + i]; b.numSamples = (int) std::min ((size_t) block, n - i);
            fx->process (b);
        }
        return *this;
    }
    Rig& quiet (double seconds) { return run (seconds, [] (int) { return 0.0; }); }
    Rig& start() { fx->reset(); l.clear(); r.clear(); return *this; }
    double level (double from, double to) const // dB, both sides
    {
        double e = 0.0; const size_t a = (size_t) (from * fs), b = std::min (l.size(), (size_t) (to * fs));
        for (size_t i = a; i < b; ++i) e += (double) l[i] * l[i] + (double) r[i] * r[i];
        return 10.0 * std::log10 (e / (2.0 * std::max<size_t> (1, b - a)) + 1.0e-30);
    }
    double peak() const { double p = 0.0; for (size_t i = 0; i < l.size(); ++i) { const double v = std::max (std::abs (l[i]), std::abs (r[i])); if (! (v < 1.0e30)) return 1.0e30; p = std::max (p, v); } return p; }
};
double impulse (int i) { return i == 0 ? 1.0 : 0.0; }

// T60 in a band from the slope of the energy that is still to come (Schroeder).
double decayTime (const Rig& rig, double hz, double hi, double lo)
{
    dsp::Biquad f[2]; for (auto& x : f) x.bandpass (rig.fs, hz, 1.4);
    std::vector<double> e (rig.l.size());
    for (size_t i = 0; i < e.size(); ++i) { const double v = f[1].process (f[0].process (rig.l[i])); e[i] = v * v; }
    for (size_t i = e.size() - 1; i-- > 0;) e[i] += e[i + 1];
    size_t a = 0, b = 0;
    while (a < e.size() && e[a] > e[0] * std::pow (10.0, hi / 10.0)) ++a;
    b = a; while (b < e.size() && e[b] > e[0] * std::pow (10.0, lo / 10.0)) ++b;
    return 60.0 / (hi - lo) * (double) (b - a) / rig.fs;
}
double sinePower (const std::vector<float>& x, size_t a, size_t n, double hz, double fs)
{
    double s = 0.0, c = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * dsp::kPi * (double) i / (double) n), p = 2.0 * dsp::kPi * hz * (double) i / fs;
        s += w * x[a + i] * std::sin (p); c += w * x[a + i] * std::cos (p);
    }
    return s * s + c * c;
}
// Where the energy round a note lies, in cents: its centre and its spread.
struct Pitch { double centre, spread; };
Pitch pitch (const Rig& rig, double from, double seconds, double hz)
{
    double sum = 0.0, first = 0.0, second = 0.0;
    for (double c = -150.0; c <= 150.0; c += 1.0)
    {
        const double p = sinePower (rig.l, (size_t) (from * rig.fs), (size_t) (seconds * rig.fs), hz * std::pow (2.0, c / 1200.0), rig.fs);
        sum += p; first += p * c; second += p * c * c;
    }
    const double m = first / sum;
    return { m, std::sqrt (std::max (0.0, second / sum - m * m)) };
}
} // namespace

int main()
{
    Registry reg; reverb::addEventHorizon (reg);
    const auto* def = reg.find ("reverb.event-horizon");
    if (def == nullptr) { std::puts ("FAIL  not registered"); return 1; }
    char text[160];

    for (double fs : { 44100.0, 96000.0 }) for (float swell : { 1.0f, 2.0f, 6.0f })
    {
        Rig rig (reg, fs); rig.set ("gravity", -100).set ("feedback", 0).set ("swell", swell).set ("predelay", 0).start().run (swell + 4.0, impulse);
        const double step = swell / 8.0; double before = -300.0, smallest = 100.0, best = -300.0, at = 0.0;
        for (int k = 0; k < 7; ++k) { const double v = rig.level (k * step, (k + 1) * step); if (k > 0) smallest = std::min (smallest, v - before); before = v; }
        for (double t = 0.0; t < swell + 3.5; t += 0.02) { const double v = rig.level (t, t + 0.2); if (v > best) { best = v; at = t + 0.1; } }
        std::snprintf (text, sizeof text, "swell %.0f s, %.0f kHz: smallest rise per eighth, dB", swell, fs / 1000);
        check (smallest > 1.0, text, smallest, "every step louder than the last");
        std::snprintf (text, sizeof text, "swell %.0f s: loudest at, s", swell);
        check (std::abs (at - swell) < 0.12 * swell + 0.2, text, at, "the swell time");
        check (rig.level (swell + 2.0, swell + 2.2) < best - 40.0, "  2 s after the end, dB below the loudest", best - rig.level (swell + 2.0, swell + 2.2), "over 40");
    }
    {
        Rig rig (reg); rig.set ("gravity", 40).set ("feedback", 0).start().run (4.0, impulse);
        check (rig.level (0.1, 0.8) > rig.level (2.0, 2.7) + 8.0, "gravity +40 falls: 0.1-0.8 s over 2-2.7 s, dB", rig.level (0.1, 0.8) - rig.level (2.0, 2.7), "over 8");
    }
    for (double fs : { 44100.0, 96000.0 }) for (float g : { 0.0f, 40.0f, 60.0f })
    {
        Rig rig (reg, fs); rig.set ("gravity", g).set ("feedback", 0).set ("moddepth", 0).start().run (1.3 * std::pow (60.0, 0.01 * g) + 3.0, impulse);
        const double shown = rig.fx->readout (3), got = decayTime (rig, 1000.0, -10.0, -40.0);
        std::snprintf (text, sizeof text, "gravity %+.0f, %.0f kHz: T60 at 1 kHz over display %.2f s", g, fs / 1000, shown);
        check (std::abs (got / shown - 1.0) < 0.15, text, got / shown, "1 +- 0.15");
    }
    {
        const auto onset = [&] (float ms) { Rig rig (reg); rig.set ("gravity", 0).set ("moddepth", 0).set ("predelay", ms).start().run (2.0, impulse); size_t i = 0; while (i < rig.l.size() && std::abs (rig.l[i]) < 1.0e-4) ++i; return 1000.0 * (double) i / rig.fs; };
        const double d = onset (500.0f) - onset (0.0f);
        check (std::abs (d - 500.0) < 0.05, "predelay 500 ms moves the onset by, ms", d, "500");
    }
    for (int depth : { 0, 100 })
    {
        Rig rig (reg); rig.set ("moddepth", (float) depth).set ("modrate", 1).start().run (7.0, [] (int i) { return 0.1 * std::sin (2.0 * dsp::kPi * 440.0 * i / 48000.0); });
        const Pitch c = pitch (rig, 3.0, 4.0, 440.0);
        std::snprintf (text, sizeof text, "440 Hz comes back, mod depth %d: off by cents", depth);
        check (std::abs (c.centre) < (depth ? 6.0 : 0.5), text, c.centre, depth ? "centre within 6" : "within 0.5");
        if (depth) check (c.spread > 3.0 && c.spread < 30.0, "  and spreads by cents", c.spread, "3 to 30: a chorus, not a wrong note");
    }
    for (int way = 0; way < 3; ++way) for (float g : { -100.0f, 40.0f })
    {
        dsp::Noise noise (7);
        Rig rig (reg); rig.set ("gravity", g).set ("swell", 2).start().run (2.0, [&] (int) { return 0.05 * noise.next(); });
        if (way == 0) rig.set ("feedback", 100); else rig.set ("hold", (float) way);
        rig.quiet (27.0);
        const double first = rig.level (7.0, 9.0), last = rig.level (27.0, 29.0);
        std::snprintf (text, sizeof text, "%s, gravity %+.0f: change over 20 s, dB", way == 0 ? "feedback 100" : way == 1 ? "infinite" : "freeze", g);
        check (std::abs (last - first) < 0.1 && first > -80.0, text, last - first, "within 0.1");
        std::printf ("      held level %.1f dB\n", last);
    }
    {
        Rig rig (reg); dsp::Noise noise (9), more (5);
        rig.set ("gravity", 40).start().run (1.0, [&] (int) { return 0.1 * noise.next(); }).set ("hold", 2).quiet (4.0);
        const double a = rig.level (3.0, 5.0); rig.run (3.0, [&] (int) { return 0.5 * more.next(); }).quiet (3.0);
        check (std::abs (rig.level (9.0, 11.0) - a) < 0.5, "freeze lets nothing in: change, dB", rig.level (9.0, 11.0) - a, "within 0.5");
    }
    for (float g : { -100.0f, 0.0f, 100.0f }) for (float size : { 0.0f, 100.0f }) for (float fb : { 99.0f, 100.0f })
    {
        dsp::Noise noise (3); Rig rig (reg);
        rig.set ("gravity", g).set ("size", size).set ("feedback", fb).set ("moddepth", 100).set ("modrate", 5).set ("swell", 0.25f).start().run (15.0, [&] (int) { return noise.next(); });
        const double p = rig.peak(), grow = rig.level (13, 15) - rig.level (9, 11);
        std::snprintf (text, sizeof text, "loud noise 15 s, gravity %+.0f size %.0f fb %.0f: peak", g, size, fb);
        check (p < 30.0 && grow < 1.5, text, p, "below 30, no growth at the end");
    }
    {
        dsp::Noise noise (3), knob (11); Rig rig (reg); rig.start();
        for (int k = 0; k < 600; ++k)
        {
            const auto& p = def->info.params[(size_t) (k % (int) def->info.params.size())];
            rig.fx->setParameter (k % (int) def->info.params.size(), (float) dsp::lerp (p.min, p.max, 0.5 + 0.5 * knob.next()));
            rig.run (0.02, [&] (int) { return 0.3 * noise.next(); });
        }
        check (rig.peak() < 60.0, "all knobs thrown about for 12 s: peak", rig.peak(), "finite, below 60");
        rig.fx->setParameter (0, std::nanf ("")); rig.quiet (0.1);
        check (rig.peak() < 60.0, "NaN on a knob does no harm", rig.peak(), "finite");
    }
    {
        const auto take = [&] (int block) { dsp::Noise noise (21); Rig rig (reg, 48000.0, block); rig.set ("gravity", -50).set ("moddepth", 60).start().run (1.5, [&] (int i) { return i < 9000 ? 0.2 * noise.next() : 0.0; }); return rig.l; };
        const auto a = take (1), b = take (512), c = take (37); double d = 0.0;
        for (size_t i = 0; i < a.size(); ++i) d = std::max ({ d, (double) std::abs (a[i] - b[i]), (double) std::abs (a[i] - c[i]) });
        check (d < 1.0e-6, "blocks of 1, 37 and 512 differ by", d, "nothing");
    }
    {
        Rig rig (reg); rig.set ("gravity", 0).set ("feedback", 40).set ("swell", 1).start(); const double tail = rig.fx->tailSeconds();
        rig.run (tail + 1.0, impulse); double top = -300.0; for (double t = 0.0; t < 2.0; t += 0.1) top = std::max (top, rig.level (t, t + 0.1));
        check (rig.level (tail, tail + 0.5) < top - 50.0, "after tailSeconds, dB below the loudest", top - rig.level (tail, tail + 0.5), "over 50");
        std::printf ("      tail %.2f s\n", tail);
    }
    for (const char* id : { "hold", "size", "gravity", "predelay", "feedback", "swell" })
    {
        Rig rig (reg); rig.set ("moddepth", 0).set ("gravity", -40);
        int at = 0; const auto low = [&] (int) { return 0.1 * std::sin (2.0 * dsp::kPi * 110.0 * at++ / 48000.0); };
        rig.start().run (6.0, low).set (id, id[0] == 'h' ? 1.0f : id[0] == 'g' ? 70.0f : id[0] == 'p' ? 300.0f : id[1] == 'w' ? 0.5f : 90.0f).run (1.5, low);
        dsp::Biquad f[2]; for (auto& x : f) x.highpass (48000.0, 4000.0, 0.7);
        double p = 0.0; for (size_t i = 0; i < rig.l.size(); ++i) { const double v = f[1].process (f[0].process (rig.l[i])); if (i > (size_t) (5.9 * 48000)) p = std::max (p, std::abs (v)); }
        std::snprintf (text, sizeof text, "turning %s under a low note: click above 4 kHz, dBFS", id); check (dsp::gainToDb (p) < -70.0, text, dsp::gainToDb (p), "below -70");
    }
    for (int k = 0; k < 2; ++k)
    {
        const double hz = k ? 9000.0 : 50.0; double got[2];
        for (int on = 0; on < 2; ++on)
        {
            Rig rig (reg); rig.set ("moddepth", 0).set ("gravity", 0).set (k ? "high" : "low", on ? 12.0f : 0.0f).start().run (4.0, [&] (int i) { return 0.05 * std::sin (2.0 * dsp::kPi * hz * i / 48000.0); });
            got[on] = rig.level (3.0, 4.0);
        }
        check (std::abs (got[1] - got[0] - 12.0) < 1.0, k ? "High +12 at 9 kHz lifts by, dB" : "Low +12 at 50 Hz lifts by, dB", got[1] - got[0], "12 +- 1");
    }
    for (float g : { -100.0f, 40.0f })
    {
        dsp::Noise noise (4); Rig rig (reg); rig.set ("gravity", g).start().run (8.0, [&] (int) { return 0.1 * noise.next(); });
        double e[2] {}; for (size_t i = rig.l.size() / 2; i < rig.l.size(); ++i) { e[0] += (double) rig.l[i] * rig.l[i]; e[1] += (double) rig.r[i] * rig.r[i]; }
        check (std::abs (10.0 * std::log10 (e[0] / e[1])) < 1.0, "mono in: left over right, dB", 10.0 * std::log10 (e[0] / e[1]), "within 1");
    }
    for (float g : { -60.0f, 0.0f, 40.0f, 80.0f })
    {
        dsp::Noise noise (4); Rig rig (reg); rig.set ("gravity", g).start().run (12.0, [&] (int) { return 0.126 * noise.next(); });
        const double d = rig.level (8, 12) - dsp::gainToDb (0.126 / std::sqrt (3.0));
        std::snprintf (text, sizeof text, "wet noise against dry, gravity %+.0f, dB", g); check (std::abs (d) < 4.0, text, d, "within 4");
    }
    for (double fs : { 48000.0, 96000.0 })
    {
        dsp::Noise noise (4); Rig rig (reg, fs, 128); rig.set ("moddepth", 100).set ("gravity", -50).start();
        double best = 1.0;
        for (int k = 0; k < 6; ++k)
        {
            const auto t = std::chrono::steady_clock::now(); rig.run (1.0, [&] (int) { return 0.1 * noise.next(); });
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count());
        }
        std::snprintf (text, sizeof text, "share of one core at %.0f kHz, percent", fs / 1000); check (100.0 * best < 3.0, text, 100.0 * best, "below 3");
    }
    std::printf ("%s, %d failed\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
