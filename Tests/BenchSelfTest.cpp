// Is the bench right? Measures effects whose answers are known on paper, and
// effects with one deliberate fault each that the bench has to find.
#include "bench/AllocationHooks.h"
#include "bench/Measure.h"
#include "bench/TestFiles.h"

#include <atomic>

using namespace mr;
using namespace mr::bench;

namespace
{
int failed = 0, total = 0;
void between (const char* name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-58s %-12.6g range %.6g .. %.6g\n", ok ? "ok  " : "FAIL", name, got, lo, hi);
}
void yes (const char* name, bool ok) { between (name, ok ? 1 : 0, 1, 1); }

// An effect from two functions: one that sees its parameters, one per sample.
struct State { std::vector<float> values; double fs = 48000.0; long long n = 0; double a = 0.0, b = 0.0; std::vector<float> line; dsp::Noise noise { 77u }; dsp::Biquad filter; };
using PerSample = std::function<void (State&, float&, float&)>;

class Made : public Effect
{
public:
    Made (size_t params, PerSample fn, int latency, double tail) : fn_ (std::move (fn)), latency_ (latency), tail_ (tail) { s_.values.resize (params); }
    void prepare (double fs, int) override { s_.fs = fs; s_.line.assign (1 << 18, 0.0f); reset(); }
    void reset() noexcept override { std::fill (s_.line.begin(), s_.line.end(), 0.0f); s_.n = 0; s_.a = s_.b = 0.0; s_.noise = dsp::Noise (77u); s_.filter.reset(); }
    void setParameter (int i, float v) noexcept override { s_.values[(size_t) i] = v; }
    void process (Block& b) noexcept override { for (int i = 0; i < b.numSamples; ++i) { fn_ (s_, b.left[i], b.right[i]); ++s_.n; } }
    int latencySamples() const noexcept override { return latency_; }
    double tailSeconds() const noexcept override { return tail_; }
protected:
    State s_;
    PerSample fn_;
    int latency_;
    double tail_;
};

EffectDef make (const char* id, std::vector<ParamSpec> params, PerSample fn, int latency = 0, double tail = 0.0)
{
    EffectDef d;
    d.info.id = id; d.info.name = id; d.info.category = "Test"; d.info.note = "known answer"; d.info.params = std::move (params);
    const size_t n = d.info.params.size();
    d.create = [=] { return std::make_unique<Made> (n, fn, latency, tail); };
    return d;
}
PerSample both (std::function<double (State&, double)> fn) { return [fn] (State& s, float& l, float& r) { l = r = (float) fn (s, l); }; }
double delayed (State& s, double x, int samples) { s.line[(size_t) (s.n & 0x3FFFF)] = (float) x; return s.line[(size_t) ((s.n - samples) & 0x3FFFF)]; }

// Everything the bench program does to one effect, with fewer latency rates.
Report full (const EffectDef& def)
{
    static const Stereo phrase = [] { Stereo s; s.l = s.r = guitarPhrase (48000.0); return s; }();
    static const Stereo wide = [] { Stereo s; s.l = guitarPhrase (48000.0); s.r = guitarPhrase (48000.0, 1); return s; }();
    Report r; r.def = &def;
    const Setup setup { &def, {} };
    r.stability = measureStability (setup);
    r.harmonics = { measureHarmonics (setup, -20.0) };
    r.idle = measureIdle (setup);
    r.latency = { measureLatency (setup, 48000.0) };
    r.tail = measureTail (setup, r.idle.rmsDb);
    r.params = measureParams (setup, phrase, wide, r.stability.repeatDb);
    r.levelDb = loudnessDb (render (setup, defaults (def.info), phrase)) - loudnessDb (phrase);
    judge (r);
    return r;
}
int found (const Report& r, const char* check, bool fail)
{
    return (int) std::count_if (r.problems.begin(), r.problems.end(), [&] (const Problem& p) { return p.check == check && p.fail == fail; });
}
void show (const Report& r) { for (const auto& p : r.problems) std::printf ("        %s %s: %s\n", p.fail ? "FAIL" : "look", p.check.c_str(), p.text.c_str()); }

const ParamSpec kGain { "gain", "Gain", Unit::decibel, -20.0f, 20.0f, 0.0f };
} // namespace

int main()
{
    std::printf ("Tools\n");
    {
        std::vector<Complex> d (256), want (256);
        for (size_t i = 0; i < d.size(); ++i) d[i] = { std::sin (0.3 * (double) (i * i % 97)), (double) (i % 7) - 3.0 };
        for (size_t k = 0; k < d.size(); ++k) for (size_t i = 0; i < d.size(); ++i) want[k] += d[i] * std::polar (1.0, -2.0 * kPi * (double) (i * k % 256) / 256.0);
        auto f = d; Fft::of (256).forward (f);
        double worst = 0.0; for (size_t k = 0; k < d.size(); ++k) worst = std::max (worst, std::abs (f[k] - want[k]));
        between ("transform against the sum it stands for", worst, 0, 1.0e-10);
        Fft::of (256).inverse (f);
        worst = 0.0; for (size_t k = 0; k < d.size(); ++k) worst = std::max (worst, std::abs (f[k] - d[k]));
        between ("transform there and back", worst, 0, 1.0e-12);
    }
    {
        const auto g = guitarPhrase (48000.0);
        between ("guitar phrase, rms while it sounds, dBFS", powerDb (power (g, 0, (size_t) (kPhraseSounding * 48000))), -18.01, -17.99);
        double peak = 0; for (float x : g) peak = std::max (peak, (double) std::abs (x));
        between ("guitar phrase, peak", peak, 0.3, 0.999);
        // A 100 Hz tone and a 5 kHz tone of equal power: the ear's weighting lifts the second by the shelf.
        Stereo lo (48000), hi (48000);
        for (int i = 0; i < 48000; ++i) { lo.l[(size_t) i] = lo.r[(size_t) i] = (float) std::sin (2 * kPi * 100.0 * i / 48000); hi.l[(size_t) i] = hi.r[(size_t) i] = (float) std::sin (2 * kPi * 8000.0 * i / 48000); }
        between ("loudness weighting, 8 kHz against 100 Hz, dB", loudnessDb (hi) - loudnessDb (lo), 4.5, 5.6);
    }
    {
        ParamSpec p { "t", "T", Unit::milliseconds, 10.0f, 1010.0f, 100.0f, 0.5f };
        between ("knob position to value, skew 0.5 at half travel", atPosition (p, 0.5), 259.99, 260.01);
        p = { "c", "C", Unit::choice, 0.0f, 3.0f, 0.0f, 1.0f, { "a", "b", "c", "d" } };
        between ("knob position to choice", atPosition (p, 0.7), 2, 2);
    }

    std::printf ("\nA correct effect: gain with a low-pass at 1 kHz\n");
    {
        const auto def = make ("test.lowpass", { kGain }, both ([] (State& s, double x)
        {
            if (s.n == 0) s.filter.lowpass (s.fs, 1000.0, 0.70710678);
            return s.filter.process (x) * dsp::dbToGain (s.values[0]);
        }));
        const Response r = measureResponse ({ &def, {} });
        dsp::Biquad ideal; ideal.lowpass (48000.0, 1000.0, 0.70710678);
        double worst = 0.0, worstBand = 0.0;
        for (size_t i = 0; i < r.hz.size(); ++i)
        {
            const double want = dsp::gainToDb (ideal.magnitude (48000.0, r.hz[i]));
            worst = std::max (worst, std::abs (r.gainLeft[i] - want)); worstBand = std::max (worstBand, std::abs (r.band[i] - want));
        }
        between ("response against the formula, largest error in dB", worst, 0, 0.01);
        between ("band response against the formula, largest error in dB", worstBand, 0, 0.05);
        between ("points in the response", (double) r.hz.size(), 55, 61);
        const Report rep = full (def);
        show (rep);
        between ("faults found", found (rep, "level", true) + (double) std::count_if (rep.problems.begin(), rep.problems.end(), [] (auto& p) { return p.check != "level"; }), 0, 1);
        between ("runs in the stability test", rep.stability.cases, 78, 78);
        between ("THD of a linear effect, %", rep.harmonics[0].thdPercent, 0, 1.0e-3);
        between ("arrival of a minimum-phase filter, samples", rep.latency[0].measured, 0, 12);
        yes ("the gain knob is audible", rep.params[0].audible && ! rep.params[0].needsOthers);
        between ("default level of a 1 kHz low-pass, dB", rep.levelDb, -6, 0);
    }

    std::printf ("\nDistortion with harmonics known on paper\n");
    {
        // (A sin)^3 = A^3 (3 sin - sin 3x) / 4 and (A sin)^2 = A^2 (1 - cos 2x) / 2.
        const auto def = make ("test.cubic", {}, both ([] (State&, double x) { return x + 0.2 * x * x - x * x * x / 3.0; }));
        for (double db : { -40.0, -20.0, -6.0 })
        {
            const double A = dsp::dbToGain (db), h1 = A - A * A * A / 4.0, h2 = 0.1 * A * A, h3 = A * A * A / 12.0;
            const Harmonics h = measureHarmonics ({ &def, {} }, db);
            std::printf ("  input %.0f dBFS\n", db);
            between ("  fundamental against theory, dB", h.levelDb[0] - 20 * std::log10 (h1), -0.001, 0.001);
            between ("  second harmonic against theory, dB", h.levelDb[1] - 20 * std::log10 (h2 / h1), -0.01, 0.01);
            between ("  third harmonic against theory, dB", h.levelDb[2] - 20 * std::log10 (h3 / h1), -0.1, 0.1);
            between ("  THD against theory, ratio", h.thdPercent / (100 * std::hypot (h2, h3) / h1), 0.999, 1.001);
            between ("  DC against theory, ratio", h.dc / (0.1 * A * A), 0.999, 1.001);
            between ("  alias of a curve that makes none, dB", h.aliasDb, -200, -110);
        }
        // A hard clipper without oversampling folds: the 25th harmonic of 1000.5 Hz lands on 22.99 kHz.
        const auto clip = make ("test.clip", {}, both ([] (State&, double x) { return std::clamp (x * 20.0, -0.5, 0.5); }));
        const Harmonics h = measureHarmonics ({ &clip, {} }, -20.0);
        const double angle = std::asin (0.25), pi = kPi; // clips when sin exceeds 0.5 / 2
        const auto fourier = [&] (int k) { return 4.0 / pi * 2.0 * ((k == 1 ? 0.5 * (angle - 0.5 * std::sin (2 * angle)) : 0.5 * (std::sin ((k - 1) * angle) / (k - 1) - std::sin ((k + 1) * angle) / (k + 1))) + 0.25 * std::cos (k * angle) / k); };
        double strongest = 0.0; for (int k = 25; k < 60; k += 2) strongest = std::max (strongest, std::abs (fourier (k)));
        between ("strongest alias of a hard clipper against theory, dB", h.aliasDb - 20 * std::log10 (strongest / std::abs (fourier (1))), -0.5, 0.5);
        Report r; r.def = &clip; r.harmonics = { h }; judge (r);
        yes ("aliasing is reported", found (r, "aliasing", false) == 1);
    }

    std::printf ("\nNoise, DC, latency, tail\n");
    {
        // Uniform noise of peak p has an rms of p / sqrt (3).
        const auto def = make ("test.hiss", {}, both ([] (State& s, double x) { return x + 0.001 * std::sqrt (3.0) * s.noise.next() + 0.02; }));
        const Idle idle = measureIdle ({ &def, {} });
        between ("noise floor of -60 dBFS", idle.rmsDb, -60.1, -59.9);
        between ("DC offset of 0.02", idle.dc, 0.0199, 0.0201);
        const Report r = full (def);
        yes ("noise is mentioned", found (r, "noise", false) == 1);
        yes ("the offset is a failure", found (r, "dc", true) == 1);
    }
    for (const int reported : { 100, 0, 400 })
    {
        const auto def = make ("test.late", {}, both ([] (State& s, double x) { return delayed (s, std::tanh (4.0 * x) / 4.0, 100); }), reported);
        const Latency l = measureLatency ({ &def, {} }, 48000.0);
        std::printf ("  100 samples late with distortion, reports %d\n", reported);
        between ("  measured latency", l.measured, 100, 100);
        Report r; r.def = &def; r.latency = { l }; judge (r);
        yes ("  verdict", found (r, "latency", false) == (reported == 0 ? 1 : 0) && found (r, "latency", true) == (reported == 400 ? 1 : 0));
    }
    {
        const ParamSpec time { "time", "Time", Unit::milliseconds, 0.0f, 1000.0f, 300.0f }, mix { "mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f };
        const auto echo = make ("test.echo", { time, mix }, both ([] (State& s, double x) { const double w = s.values[1] / 100.0; return (1.0 - w) * x + w * delayed (s, x, (int) (s.values[0] * 0.001 * s.fs)); }), 0, 0.3);
        const Latency l = measureLatency ({ &echo, {} }, 48000.0);
        between ("an echo without dry signal is not latency, samples", l.measured, 0, 0);
        yes ("  found at another setting", l.otherSettings);

        const auto ring = make ("test.ring", {}, both ([] (State& s, double x) { const double y = delayed (s, x, 960); return y * std::sin (0.9 * (double) s.n + 1.3 * std::sin (0.01 * (double) s.n)); }), 960);
        const Latency m = measureLatency ({ &ring, {} }, 48000.0);
        yes ("a ring modulator has no correlation with its input", ! m.correlated);
        between ("  so the onset is used, samples", m.measured, 955, 1010);

        // Feedback 0.5 every 100 ms: -60 dB is reached after 10 repeats.
        const auto repeats = make ("test.repeats", {}, both ([] (State& s, double x) { const double y = x + 0.5 * s.line[(size_t) ((s.n - 4800) & 0x3FFFF)]; s.line[(size_t) (s.n & 0x3FFFF)] = (float) y; return y; }), 0, 0.2);
        const Tail t = measureTail ({ &repeats, {} }, -200.0);
        between ("tail of an echo with half feedback, seconds", t.measured, 0.9, 1.01);
        Report r; r.def = &repeats; r.tail = t; judge (r);
        yes ("  a tail reported too short is mentioned", found (r, "tail", false) == 1);
    }

    std::printf ("\nParameters\n");
    {
        const std::vector<ParamSpec> specs {
            { "tone",   "Tone",   Unit::hertz, 200.0f, 8000.0f, 8000.0f },
            { "dead",   "Dead",   Unit::none, 0.0f, 10.0f, 5.0f },
            { "sync",   "Sync",   Unit::onOff, 0.0f, 1.0f, 0.0f },
            { "note",   "Note",   Unit::choice, 0.0f, 2.0f, 0.0f, 1.0f, { "quarter", "eighth", "eighth again" } },
            { "flip",   "Flip",   Unit::onOff, 0.0f, 1.0f, 0.0f },
            { "width",  "Width",  Unit::percent, 0.0f, 100.0f, 100.0f },
            { "duck",   "Duck",   Unit::percent, 0.0f, 100.0f, 0.0f },
            { "hair",   "Hair",   Unit::decibel, 0.0f, 0.2f, 0.0f },
        };
        // The note only matters with sync on, the width only for a stereo input.
        const auto def = make ("test.knobs", specs, [] (State& s, float& l, float& r)
        {
            const double k = 1.0 - std::exp (-2.0 * kPi * s.values[0] / s.fs);
            double x = l, y = r;
            const double w = s.values[5] / 100.0, mid = 0.5 * (x + y), side = 0.5 * (x - y) * w;
            s.a += k * (mid + side - s.a); s.b += k * (mid - side - s.b);
            x = s.a; y = s.b;
            if (s.values[2] > 0.5f) { const int gap = s.values[3] < 0.5f ? 24000 : 12000; const double g = (s.n / (gap / 2)) % 2 == 0 ? 1.0 : 0.2; x *= g; y *= g; }
            const double sign = (s.values[4] > 0.5f ? -1.0 : 1.0) * dsp::dbToGain (s.values[7]);
            l = (float) (sign * x); r = (float) (sign * y);
        });
        const Report r = full (def);
        show (r);
        yes ("tone: audible", r.params[0].audible && ! r.params[0].needsOthers);
        yes ("dead: a failure", ! r.params[1].audible && ! r.params[1].waveOnly);
        yes ("sync: audible", r.params[2].audible);
        yes ("note: audible once sync is on", r.params[3].audible && r.params[3].needsOthers);
        yes ("flip: only the waveform", ! r.params[4].audible && r.params[4].waveOnly);
        yes ("width: audible with a stereo input", r.params[5].audible && r.params[5].needsOthers);
        yes ("duck: not connected, a failure", ! r.params[6].audible);
        yes ("hair: 0.2 dB is not audible", ! r.params[7].audible);
        between ("parameter failures", found (r, "parameters", true), 3, 3);

        // Presses toggle a mute; the fade back in only happens after the second press.
        const auto pedal = make ("test.pedal", { { "press", "Press", Unit::onOff, 0.0f, 1.0f, 0.0f }, { "fade", "Fade", Unit::milliseconds, 1.0f, 800.0f, 100.0f }, { "dead", "Dead", Unit::onOff, 0.0f, 1.0f, 0.0f } },
            both ([] (State& s, double x)
            {
                const double now = s.values[0], before = s.b; s.b = now;            // b: the switch one sample ago
                if (now > 0.5 && before < 0.5) s.line[1] = s.line[1] > 0.5f ? 0.0f : 1.0f; // line[1]: muted
                if (s.line[1] > 0.5f) s.a = 1.0; else s.a = std::max (0.0, s.a - 1000.0 / (s.values[1] * s.fs));
                return x * (1.0 - s.a);
            }));
        const Report d = full (pedal); show (d);
        yes ("a switch that acts on being pressed is found", d.params[0].audible);
        yes ("a fade that needs two presses is found", d.params[1].audible && d.params[1].needsOthers);
        yes ("a switch without a function is still a failure", ! d.params[2].audible && found (d, "parameters", true) == 1);

        const auto modes = make ("test.modes", { { "mode", "Mode", Unit::choice, 0.0f, 2.0f, 0.0f, 1.0f, { "soft", "hard", "hard again" } } },
                                 both ([] (State& s, double x) { return s.values[0] < 0.5f ? x : std::clamp (3.0 * x, -0.3, 0.3); }));
        const Report m = full (modes);
        yes ("two choices with the same output are named", m.params[0].sameChoices.size() == 1 && m.params[0].sameChoices[0].first == "hard");
        const auto duck = make ("test.key", { { "duck", "Duck", Unit::percent, 0.0f, 100.0f, 50.0f } }, both ([] (State&, double x) { return x; }));
        EffectDef keyed = duck;
        keyed.create = []
        {
            struct Keyed : Effect
            {
                void prepare (double, int) override {}
                void reset() noexcept override {}
                void setParameter (int, float v) noexcept override { amount = v / 100.0f; }
                void process (Block& b) noexcept override { for (int i = 0; i < b.numSamples; ++i) { const float g = b.sidechain != nullptr && b.sidechain[i] != 0.0f ? 1.0f - amount : 1.0f; b.left[i] *= g; b.right[i] *= g; } }
                float amount = 0.0f;
            };
            return std::make_unique<Keyed>();
        };
        const Report k = full (keyed);
        yes ("a parameter that needs the side-chain is found", k.params[0].audible && k.params[0].needsOthers);
    }

    std::printf ("\nFaults the stability test has to find\n");
    {
        const auto check = [] (const char* what, const EffectDef& def, const char* kind, bool fail) { const Report r = full (def); show (r); yes (what, found (r, kind, fail) > 0); };
        const auto id = make ("test.nothing", {}, both ([] (State&, double x) { return x; }));
        between ("no fault in an effect that does nothing", (double) full (id).problems.size(), 0, 0);
        check ("log of zero in silence", make ("test.log", {}, both ([] (State&, double x) { return x + 1.0e-9 * std::log (std::abs (x)); })), "stability", true);
        check ("square root of a negative number at one block size", make ("test.root", {}, both ([] (State&, double x) { return x > 0.999 ? std::sqrt (0.9 - x) : x; })), "stability", true);
        check ("feedback above one at the end of the travel", make ("test.howl", { { "feedback", "Feedback", Unit::percent, 0.0f, 105.0f, 30.0f } },
            both ([] (State& s, double x) { const double y = x + s.values[0] / 100.0 * s.line[(size_t) ((s.n - 480) & 0x3FFFF)]; s.line[(size_t) (s.n & 0x3FFFF)] = (float) y; return y; }), 0, 2.0), "stability", true);
        {
            const auto boost = make ("test.boosts", { { "one", "One", Unit::decibel, 0.0f, 24.0f, 0.0f }, { "two", "Two", Unit::decibel, 0.0f, 24.0f, 0.0f } },
                                     both ([] (State& s, double x) { return x * dsp::dbToGain (s.values[0] + s.values[1]); }));
            const Report r = full (boost); show (r);
            yes ("two gains at full are loud, not a runaway", found (r, "stability", false) == 1 && ! r.failed());
        }
        check ("a float state stuck in the subnormal range", make ("test.stuck", {}, both ([] (State& s, double x)
            { float y = (float) s.a; y += 0.002f * ((float) x - y); s.a = y; return x + y; }), 0, 0.2), "stability", true);
        check ("an allocation while processing", make ("test.alloc", {}, both ([] (State&, double x) { const std::vector<double> v (100, x); return v[50]; })), "real time", true);
       #if defined (_WIN32)
        check ("  the same with malloc()", make ("test.malloc", {}, both ([] (State&, double x) { auto* v = static_cast<volatile double*> (std::malloc (800)); v[50] = x; const double y = v[50]; std::free (const_cast<double*> (v)); return y; })), "real time", true);
        static std::mutex lock;
        check ("a mutex while processing", make ("test.lock", {}, both ([] (State&, double x) { const std::lock_guard hold (lock); return x; })), "real time", true);
       #endif
        check ("+20 dB at the default setting", make ("test.loud", {}, both ([] (State&, double x) { return 10.0 * x; })), "level", true);

        EffectDef memory = id;
        memory.create = []
        {
            struct Memory : Made { Memory() : Made (0, both ([] (State& s, double x) { return x + 0.5 * delayed (s, x, 2000); }), 0, 0.1) {} void reset() noexcept override {} };
            return std::make_unique<Memory>();
        };
        check ("reset() that keeps the delay line", memory, "reset", true);

        EffectDef blocks = id;
        blocks.create = []
        {
            struct Blocks : Made
            {
                Blocks() : Made (0, both ([] (State&, double x) { return x; }), 0, 0.0) {}
                void process (Block& b) noexcept override { gain = gain > 0.75 ? 0.5 : 1.0; for (int i = 0; i < b.numSamples; ++i) { b.left[i] *= (float) gain; b.right[i] *= (float) gain; } }
                double gain = 1.0;
            };
            return std::make_unique<Blocks>();
        };
        check ("a gain that changes once per block", blocks, "block size", false);

        EffectDef unseeded = id;
        unseeded.create = [] { static std::atomic<uint32_t> seed { 1 }; auto e = make ("x.x", {}, both ([k = seed += 2] (State& s, double x) { return x + 0.1 * std::sin (0.001 * k * (double) s.n); })); return e.create(); };
        check ("two instances that differ", unseeded, "reset", false);

        EffectDef broken = id;
        broken.info.id = "nodot"; broken.info.params = { { "a", "A", Unit::none, 0.0f, 1.0f, 2.0f }, { "a", "B", Unit::choice, 0.0f, 1.0f, 0.0f, 1.0f, { "x", "y", "z" } } };
        std::vector<Problem> p; checkInfo (broken.info, p);
        between ("faults in a wrong description", (double) p.size(), 4, 4);
    }

    std::printf ("\nNear-duplicates\n");
    {
        Stereo phrase; phrase.l = phrase.r = guitarPhrase (48000.0);
        const Picture dry = picture (phrase);
        const ParamSpec drive { "drive", "Drive", Unit::none, 0.0f, 10.0f, 5.0f }, tone { "tone", "Tone", Unit::hertz, 500.0f, 8000.0f, 3000.0f };
        const auto fuzz = [] (double hardness, double level) { return both ([=] (State& s, double x)
        {
            const double y = std::tanh (hardness * std::pow (10.0, s.values[0] / 5.0) * x);
            s.a += (1.0 - std::exp (-2.0 * kPi * s.values[1] / s.fs)) * (y - s.a);
            return level * s.a;
        }); };
        ParamSpec otherDrive = drive; otherDrive.def = 8.0f;
        const EffectDef defs[] {
            make ("a.first", { drive, tone }, fuzz (3.0, 0.3)),
            make ("a.copy", { drive, tone }, fuzz (3.0, -0.1)),              // the same, quieter and inverted
            make ("a.defaults", { otherDrive, tone }, fuzz (3.0, 0.3)),      // the same with another default
            make ("a.sibling", { drive, tone }, both ([] (State& s, double x) // hard clipping, no tone control worth the name
                { const double y = std::clamp (3.0 * std::pow (10.0, s.values[0] / 5.0) * x, -0.6, 0.6); s.b += 0.02 * (y - s.b); return 0.5 * (y - s.b); })),
            make ("a.through", { drive, tone }, both ([] (State&, double x) { return x; })),
            make ("a.through2", { drive, tone }, both ([] (State&, double x) { return 0.5 * x; })),
        };
        std::vector<Signature> s; for (const auto& d : defs) s.push_back (measureSignature ({ &d, {} }, phrase, dry));
        const Likeness copy = likeness (s[0], s[1]), other = likeness (s[0], s[2]), sibling = likeness (s[0], s[3]), idle = likeness (s[4], s[5]);
        yes ("a quieter, inverted copy is alike at every setting", copy.same == 4 && copy.compared == 4 && copy.copy);
        between ("  distance, dB", copy.closest, 0, 0.01);
        yes ("a copy with another default is found with the knobs moved", other.same == 3 && other.mean[0] > limits::kSameMeanDb && other.copy);
        between ("a really different clipper, distance in dB", sibling.closest, 1.0, 50);
        yes ("  and it is no copy", ! sibling.copy && sibling.compared > 0);
        yes ("two effects that do nothing are not compared", idle.compared == 0);
        const auto render0 = [&] (size_t i) { return render ({ &defs[i], {} }, defaults (defs[i].info), phrase); };
        between ("waveform correlation with the copy", bestCorrelation (render0 (0), render0 (1)), 0.99999, 1.00001);
        between ("waveform correlation with the sibling", bestCorrelation (render0 (0), render0 (3)), 0.2, 0.98);
    }

    std::printf ("\nProcessor time\n");
    {
        // Spins for a fifth of each block's time.
        EffectDef busy = make ("test.busy", {}, both ([] (State&, double x) { return x; }));
        busy.create = []
        {
            struct Busy : Effect
            {
                void prepare (double, int) override {}
                void reset() noexcept override {}
                void setParameter (int, float) noexcept override {}
                void process (Block& b) noexcept override
                {
                    const auto end = std::chrono::steady_clock::now() + std::chrono::nanoseconds ((long long) (0.2e9 * b.numSamples / 48000.0));
                    while (std::chrono::steady_clock::now() < end) {}
                }
            };
            return std::make_unique<Busy>();
        };
        Stereo s (96000);
        const Cpu cpu = measureCpu ({ &busy, {} }, s, s);
        between ("an effect that takes 20 % of the time, %", cpu.monoPercent, 19.9, 23);
    }

    std::printf ("\nTest files\n");
    {
        const TestFiles files;
        between ("impulse response file, bytes", (double) std::filesystem::file_size (files.wav()), 44 + 4096, 44 + 4096);
        EffectDef player = make ("test.player", {}, both ([] (State&, double x) { return x; }));
        player.create = []
        {
            struct Player : Made
            {
                Player() : Made (0, both ([] (State&, double x) { return x; }), 0, 0.0) {}
                bool loadResource (const std::string& path, std::string& error) override { if (path.ends_with (".nam")) return true; error = "no"; return false; }
            };
            return std::make_unique<Player>();
        };
        Setup setup { &player, {} };
        yes ("a block that plays models gets the model", files.choose (player, setup) == "nam" && setup.resource == files.nam());
        const auto rests = guitarPhrase (48000.0);
        between ("rest after the first chord, dB below the phrase", powerDb (power (rests, 20400, 21600)) - kPlayingLevelDb, -120, -50);
        const auto plain = make ("test.plain", {}, both ([] (State&, double x) { return x; }));
        Setup none { &plain, {} };
        yes ("any other block gets nothing", files.choose (plain, none).empty() && none.resource.empty());
    }

    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
