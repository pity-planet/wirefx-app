// Measures the engine with small effects whose exact output is known: routing,
// latency, fades, presets, scenes, undo, faults, tuner. Also checks that the audio
// thread never allocates, also while another thread edits the rig.
#include "../Source/engine/Engine.h"
#include "../Source/engine/DrumMachine.h"
#include "../Source/engine/Looper.h"
#include "../Source/engine/Tuner.h"
#include "../Source/dsp/core/Dsp.h"
#include "bench/AllocationHooks.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <new>
#include <stdexcept>
#include <string>
#include <thread>

using namespace mr;
using dsp::kPi;

namespace
{
int failed = 0, total = 0;
void between (const char* name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-62s %-12.6g range %.6g .. %.6g\n", ok ? "ok  " : "FAIL", name, got, lo, hi);
}
void yes (const char* name, bool ok)
{
    ++total; if (! ok) ++failed;
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", name);
}
void title (const char* t) { std::printf ("\n%s\n", t); }

constexpr double kFs = 48000.0;
std::atomic<int> alive { 0 }, created { 0 };

// --- effects with a known answer --------------------------------------------
struct Counted : Effect
{
    Counted() { ++alive; ++created; }
    ~Counted() override { --alive; }
    void prepare (double, int) override {}
    void reset() noexcept override {}
    void setParameter (int, float) noexcept override {}
};

// Gain and polarity, applied without any smoothing: every jump would be heard.
struct RawGain : Counted
{
    float gain = 1.0f, sign = 1.0f;
    void setParameter (int i, float v) noexcept override { if (i == 0) gain = v; else sign = v > 0.5f ? -1.0f : 1.0f; }
    void process (Block& b) noexcept override { for (int i = 0; i < b.numSamples; ++i) { b.left[i] *= gain * sign; b.right[i] *= gain * sign; } }
};

// An instrument whose key is always down.
struct Droning : Counted { int64_t at = 0; void process (Block& b) noexcept override { for (int i = 0; i < b.numSamples; ++i, ++at) b.left[i] = b.right[i] = 0.125f * (float) std::sin (0.013 * (double) at); } };

// Passes the signal unchanged, only later. The delay may depend on a parameter.
struct Late : Counted
{
    explicit Late (int n) : samples (n) {}
    dsp::DelayLine l, r;
    int samples;
    void prepare (double, int) override { l.prepare (8192); r.prepare (8192); }
    void reset() noexcept override { l.reset(); r.reset(); }
    void setParameter (int, float v) noexcept override { samples = (int) v; }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i) { l.push (b.left[i]); r.push (b.right[i]); b.left[i] = (float) l.tap (samples); b.right[i] = (float) r.tap (samples); }
    }
    int latencySamples() const noexcept override { return samples; }
};
struct FixedLate : Late { using Late::Late; void setParameter (int, float) noexcept override {} };

// Repeats every 4800 samples, each half as loud. The input comes through as well.
struct Echo : Counted
{
    dsp::DelayLine l, r;
    void prepare (double, int) override { l.prepare (4800); r.prepare (4800); }
    void reset() noexcept override { l.reset(); r.reset(); }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const float a = (float) l.tap (4799), c = (float) r.tap (4799);
            b.left[i] += 0.5f * a; b.right[i] += 0.5f * c;
            l.push (b.left[i]); r.push (b.right[i]);
        }
    }
    double tailSeconds() const noexcept override { return 1.5; }
};

// Fine until the input passes 0.9. Mode 0: NaN. Mode 1: grows without end.
struct Bomb : Counted
{
    float mode = 0.0f; double level = 0.0;
    void reset() noexcept override { level = 0.0; }
    void setParameter (int, float v) noexcept override { mode = v; }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (b.left[i] > 0.9f && level == 0.0) level = 1.0;
            if (level == 0.0) continue;
            level *= 1.1;
            b.left[i] = b.right[i] = mode < 0.5f ? std::numeric_limits<float>::quiet_NaN() : (float) level;
        }
    }
};

// Plays the number in a text file as its gain. Handed over as the contract asks.
struct FileGain : Counted
{
    std::atomic<float*> next { nullptr }, old { nullptr };
    float* now = nullptr;
    ~FileGain() override { delete now; delete next.load(); delete old.load(); }
    bool loadResource (const std::string& path, std::string& error) override
    {
        std::ifstream f (std::filesystem::path (std::u8string (path.begin(), path.end())));
        float g = 0.0f;
        if (! (f >> g)) { error = "No number in this file."; return false; }
        collectGarbage();
        delete next.exchange (new float (g));
        return true;
    }
    void collectGarbage() override { delete old.exchange (nullptr); }
    void process (Block& b) noexcept override
    {
        if (old.load() == nullptr) if (float* n = next.exchange (nullptr)) { old.store (now); now = n; }
        const float g = now != nullptr ? *now : 0.0f;
        for (int i = 0; i < b.numSamples; ++i) { b.left[i] *= g; b.right[i] *= g; }
    }
};

// Cannot be made while `refuses` is set, and then says why.
struct Stubborn : Counted
{
    static inline bool refuses = false;
    void prepare (double, int) override { if (refuses) throw std::runtime_error ("no memory for its tape"); }
    void process (Block&) noexcept override {}
};

// Looks at what reaches an effect.
struct Probe : Counted
{
    static inline std::atomic<int> calls { 0 }, smallest { 1 << 30 }, largest { 0 };
    static inline std::atomic<double> bpm { 0.0 }, ppq { 0.0 };
    void process (Block& b) noexcept override
    {
        ++calls;
        smallest = std::min (smallest.load(), b.numSamples); largest = std::max (largest.load(), b.numSamples);
        bpm = b.transport.bpm; ppq = b.transport.ppq;
    }
};

// Says what it hears on its side chain, and nothing without one.
struct Key : Counted
{
    void process (Block& b) noexcept override { for (int i = 0; i < b.numSamples; ++i) b.left[i] = b.right[i] = b.sidechain != nullptr ? b.sidechain[i] : 0.0f; }
};

ParamSpec knob (const char* id, float min, float max, float def, float skew = 1.0f) { ParamSpec s; s.id = s.name = id; s.min = min; s.max = max; s.def = def; s.skew = skew; return s; }
ParamSpec toggle (const char* id) { ParamSpec s; s.id = s.name = id; s.unit = Unit::onOff; s.def = 0.0f; return s; }

Registry makeRegistry()
{
    Registry reg;
    const auto add = [&] (const char* id, std::vector<ParamSpec> params, std::function<std::unique_ptr<Effect>()> create)
    {
        EffectDef d; d.info.id = d.info.name = id; d.info.params = std::move (params); d.create = std::move (create);
        reg.add (std::move (d));
    };
    add ("gain", { knob ("gain", 0.0f, 4.0f, 1.0f), toggle ("invert") }, [] { return std::make_unique<RawGain>(); });
    add ("amp.raw", { knob ("gain", 0.0f, 4.0f, 1.0f), toggle ("invert") }, [] { return std::make_unique<RawGain>(); });
    add ("late64", {}, [] { return std::make_unique<FixedLate> (64); });
    add ("late1000", {}, [] { return std::make_unique<FixedLate> (1000); });
    add ("late", { [] { auto s = knob ("samples", 0.0f, 4000.0f, 100.0f); s.unit = Unit::choice; return s; }() }, [] { return std::make_unique<Late> (100); });
    add ("echo", {}, [] { return std::make_unique<Echo>(); });
    add ("stubborn", {}, [] { return std::make_unique<Stubborn>(); });
    { auto later = knob ("later", 0.0f, 1.0f, 0.75f); later.before = 0.25f; add ("grown", { knob ("gain", 0.0f, 4.0f, 1.0f), later, knob ("latest", 0.0f, 1.0f, 1.0f) }, [] { return std::make_unique<RawGain>(); }); }     // had one value once
    add ("delay.echo", {}, [] { return std::make_unique<Echo>(); });
    add ("key", {}, [] { return std::make_unique<Key>(); });
    add ("bomb", { toggle ("mode") }, [] { return std::make_unique<Bomb>(); });
    add ("file", {}, [] { return std::make_unique<FileGain>(); });
    add ("probe", { knob ("hz", 20.0f, 20000.0f, 1000.0f, 0.3f) }, [] { return std::make_unique<Probe>(); });
    { EffectDef d; d.info.id = d.info.name = "test.tone"; d.info.instrument = true; d.create = [] { return std::make_unique<Droning>(); }; reg.add (std::move (d)); }
    return reg;
}
const Registry registry = makeRegistry();

// --- a host -----------------------------------------------------------------
using Input = std::function<float (int channel, int64_t index)>;
Input sine (double hz, double level = 0.5) { return [=] (int, int64_t i) { return (float) (level * std::sin (2.0 * kPi * hz * (double) i / kFs)); }; }
Input silence() { return [] (int, int64_t) { return 0.0f; }; }
Input impulse (int64_t when, float level = 0.5f) { return [=] (int, int64_t i) { return i == when ? level : 0.0f; }; }

struct Host
{
    explicit Host (int block = 64, double sampleRate = kFs) : engine (registry), size (block)
    {
        engine.prepare (sampleRate, block);
        for (auto& b : in) b.assign ((size_t) block, 0.0f);
        for (auto& b : buffer) b.assign ((size_t) block, 0.0f);
    }
    // One row from the guitar input to the main output.
    Host& wire (int row = 0, RowSink sink = RowSink::main) { RowState r; r.source = RowSource::guitarStereo; r.sink = sink; engine.setRow (row, r); return *this; }

    void run (int samples, bool keep = true)
    {
        while (samples > 0)
        {
            const int n = std::min (samples, sizes ? std::clamp (sizes(), 1, size) : size);
            for (int c = 0; c < kNumInputs; ++c) for (int i = 0; i < n; ++i) in[(size_t) c][(size_t) i] = input (c, now + i);
            const float* ins[kNumInputs]; float* outs[kNumOutputs];
            for (size_t c = 0; c < kNumInputs; ++c) ins[c] = in[c].data();
            for (size_t c = 0; c < kNumOutputs; ++c) outs[c] = buffer[c].data();
            AudioIO io;
            io.inputs = ins; io.numInputs = kNumInputs; io.outputs = outs; io.numOutputs = kNumOutputs; io.numSamples = n;
            {
                const bench::AudioCall watched;
                engine.process (io);
            }
            if (keep) for (size_t c = 0; c < kNumOutputs; ++c) out[c].insert (out[c].end(), buffer[c].begin(), buffer[c].begin() + n);
            now += n;
            samples -= n;
        }
    }
    void settle() { run (12000); engine.collectGarbage(); run (2000); engine.collectGarbage(); forget(); }
    void forget() { for (auto& o : out) o.clear(); start = now; }
    // Largest difference between the output and `scale` times the input `late` samples ago.
    double error (int channel, int from, double scale, int late = 0) const
    {
        double worst = 0.0;
        for (size_t i = (size_t) from; i < out[(size_t) channel].size(); ++i)
            worst = std::max (worst, std::abs ((double) out[(size_t) channel][i] - scale * input (channel & 1, start + (int64_t) i - late)));
        return worst;
    }

    Engine engine;
    int size;
    std::function<int()> sizes;
    Input input = silence();
    int64_t now = 0, start = 0;
    std::array<std::vector<float>, kNumInputs> in;
    std::array<std::vector<float>, kNumOutputs> buffer, out;
};

// Largest second difference. A 100 Hz tone at half scale has 0.00009, a hard cut
// of it up to 0.5; in between lies what is heard as a click.
double click (const std::vector<float>& x, size_t from = 2)
{
    double worst = 0.0;
    for (size_t i = std::max<size_t> (from, 2); i < x.size(); ++i) worst = std::max (worst, std::abs ((double) x[i] - 2.0 * x[i - 1] + x[i - 2]));
    return worst;
}
constexpr double kNoClick = 0.004;      // -48 dBFS

double peak (const std::vector<float>& x, size_t from = 0, size_t to = ~size_t (0))
{
    double p = 0.0;
    for (size_t i = from; i < std::min (to, x.size()); ++i) p = std::max (p, (double) std::abs (x[i]));
    return p;
}
double toneLevel (const std::vector<float>& x, double hz, size_t from)
{
    double re = 0.0, im = 0.0;
    const size_t n = x.size() - from;
    for (size_t i = from; i < x.size(); ++i) { const double p = 2.0 * kPi * hz * (double) i / kFs; re += x[i] * std::cos (p); im += x[i] * std::sin (p); }
    return 2.0 * std::hypot (re, im) / (double) n;
}
Link link (int boundary, int from, int to, float db = 0.0f, Band band = Band::full, float hz = 250.0f) { Link l; l.boundary = boundary; l.fromRow = from; l.toRow = to; l.gainDb = db; l.band = band; l.crossoverHz = hz; return l; }
RowState row (RowSource source, RowSink sink) { RowState r; r.source = source; r.sink = sink; return r; }

// Everything in the output that is not the one expected impulse.
void onlyImpulse (const char* name, const std::vector<float>& x, size_t at, double level)
{
    double rest = 0.0;
    for (size_t i = 0; i < x.size(); ++i) if (i != at) rest = std::max (rest, (double) std::abs (x[i]));
    char text[128];
    std::snprintf (text, sizeof text, "%s: level at %d", name, (int) at);
    between (text, at < x.size() ? x[at] : 0.0, level - 1.0e-6, level + 1.0e-6);
    std::snprintf (text, sizeof text, "%s: anywhere else", name);
    between (text, rest, 0.0, 1.0e-6);
}

// ===========================================================================
void straightWire()
{
    title ("signal path");
    {
        Host h (512); h.input = sine (333.0);
        h.run (4800);
        between ("an empty rig is silent", peak (h.out[0]) + peak (h.out[2]), 0.0, 0.0);
    }
    {
        Host h (512); h.wire(); h.input = [] (int c, int64_t i) { return (c == 0 ? 0.5f : 0.3f) * (float) std::sin (0.01 * (double) i * (c + 1)); };
        uint32_t seed = 1;
        h.sizes = [&seed] { seed = seed * 1664525u + 1013904223u; return (int) (seed >> 16) % 512 + 1; };
        h.settle(); h.run (48000);
        between ("one row, left out - left in", h.error (0, 0, 1.0), 0.0, 0.0);
        between ("one row, right out - right in", h.error (1, 0, 1.0), 0.0, 0.0);
        between ("the send stays silent", peak (h.out[2]), 0.0, 0.0);
        between ("latency of a wire", h.engine.latencySamples(), 0, 0);
    }
    {
        Host h; h.input = [] (int c, int64_t) { return 0.01f * (float) (c + 1); };
        const std::pair<RowSource, std::pair<double, double>> sources[] { { RowSource::guitarStereo, { 1, 2 } }, { RowSource::guitarLeft, { 1, 1 } }, { RowSource::guitarRight, { 2, 2 } },
            { RowSource::mic, { 3, 3 } }, { RowSource::aux, { 4, 4 } }, { RowSource::returnStereo, { 5, 6 } }, { RowSource::none, { 0, 0 } } };
        double worst = 0.0;
        for (const auto& [source, expected] : sources)
        {
            h.engine.setRow (0, row (source, RowSink::both)); h.settle(); h.run (64);
            worst = std::max ({ worst, std::abs (h.out[0].back() - 0.01 * expected.first), std::abs (h.out[1].back() - 0.01 * expected.second), std::abs (h.out[2].back() - 0.01 * expected.first), std::abs (h.out[3].back() - 0.01 * expected.second) });
        }
        between ("all row sources, both outputs, worst error", worst, 0.0, 1.0e-7);
        RowState r = row (RowSource::aux, RowSink::main); r.inputDb = 6.0f; r.outputDb = -12.0f; r.pan = 1.0f;
        h.engine.setRow (0, r); h.settle(); h.run (64);
        between ("row gains, dB", dsp::gainToDb (h.out[1].back() / 0.04), -6.001, -5.999);
        between ("row panned right, left side", h.out[0].back(), 0.0, 1.0e-9);
        h.engine.setRow (1, row (RowSource::mic, RowSink::main));
        r.pan = 0.0f; r.solo = true; h.engine.setRow (0, r); h.settle(); h.run (64);
        between ("solo silences the other row", h.out[0].back(), 0.02004, 0.02006);
        r.mute = true; h.engine.setRow (0, r); h.settle(); h.run (64);
        between ("mute", h.out[0].back(), 0.0, 0.0);
    }
}

void latency()
{
    title ("latency");
    {
        // Row 0 dry. Row 1 is 1000 late. Row 2 is 64 late and joins row 1 in front
        // of its delay; row 1 joins row 0 half way.
        Host h; h.wire (0).wire (1, RowSink::none).wire (2, RowSink::none);
        h.engine.addBlock ("late1000", { 1, 6 });
        h.engine.addBlock ("late64", { 2, 1 });
        h.engine.setLink (link (4, 2, 1));
        h.engine.setLink (link (8, 1, 0, -6.0206f));
        h.settle();
        between ("reported latency", h.engine.latencySamples(), 1064, 1064);
        h.input = impulse (h.now + 100, 0.25f); h.run (4000);
        onlyImpulse ("three rows that meet", h.out[0], 100 + 1064, 0.25 * (1.0 + 2.0 * 0.5));
    }
    {
        Host h; h.wire (0).wire (1).wire (2, RowSink::send).wire (3, RowSink::both);
        h.engine.addBlock ("late1000", { 1, 0 });
        h.engine.addBlock ("late64", { 3, 0 });
        h.engine.setRow (4, row (RowSource::none, RowSink::main)); h.engine.addBlock ("late1000", { 4, 0 }); h.engine.addBlock ("late1000", { 4, 1 });
        h.settle();
        between ("a row without input does not add latency", h.engine.latencySamples(), 1000, 1000);
        h.input = impulse (h.now + 100, 0.25f); h.run (4000);
        onlyImpulse ("rows that meet in the main output", h.out[0], 1100, 0.75);
        onlyImpulse ("rows that meet in the send", h.out[2], 164, 0.5);
    }
    {
        Host h; h.wire(); const BlockId id = h.engine.addBlock ("late1000", { 0, 3 });
        h.engine.setMix (id, 0.5f); h.settle();
        h.input = impulse (h.now + 10); h.run (3000);
        onlyImpulse ("half dry, half wet", h.out[0], 1010, 0.5);
        h.engine.setEnabled (id, false); h.settle();
        h.input = impulse (h.now + 10); h.run (3000);
        onlyImpulse ("bypassed, same latency", h.out[0], 1010, 0.5);
        between ("reported while bypassed", h.engine.latencySamples(), 1000, 1000);
        h.input = sine (100.0); h.engine.setEnabled (id, true); h.settle(); h.run (9600);
        between ("switched on again, error", h.error (0, 0, 1.0, 1000), 0.0, 1.0e-6);
    }
    {
        // A tone of 100 Hz and 960 samples: both ways are in phase, so the level
        // must stay where it is while the rows are lined up again.
        Host h; h.wire (0).wire (1); h.input = sine (100.0, 0.25);
        h.engine.addBlock ("late", { 1, 2 }); h.engine.setParameter (h.engine.state().blocks[0].id, 0, 0.0f); h.settle();
        h.engine.setParameter (h.engine.state().blocks[0].id, 0, 960.0f);
        h.run (2400); h.engine.collectGarbage();
        between ("an effect that changes its latency is noticed", h.engine.latencySamples(), 960, 960);
        h.run (9600); h.forget(); h.run (9600);
        between ("and the rows meet again, error", h.error (0, 0, 2.0, 960), 0.0, 1.0e-6);
    }
}

void crossover()
{
    title ("crossover");
    double worst = 0.0, worstAlone = 0.0;
    Host h (256); h.wire (0, RowSink::none); GlobalSettings plain; plain.limiter = false; h.engine.setGlobals (plain);
    h.engine.setCut (3, 0, true);
    h.engine.setRow (1, row (RowSource::none, RowSink::both)); h.engine.setRow (2, row (RowSource::none, RowSink::main));
    h.engine.setLink (link (3, 0, 1, 0.0f, Band::low, 400.0f)); h.engine.setLink (link (3, 0, 2, 0.0f, Band::high, 400.0f));
    double lowAtCut = 0.0, lowTwoOctavesUp = 0.0;
    for (double hz : { 20.0, 40.0, 80.0, 160.0, 250.0, 320.0, 400.0, 500.0, 640.0, 800.0, 1600.0, 3200.0, 6400.0, 12800.0, 20000.0 })
    {
        h.input = sine (hz); h.settle(); h.run (48000);
        const double sum = dsp::gainToDb (toneLevel (h.out[0], hz, 0) / 0.5), low = dsp::gainToDb (toneLevel (h.out[2], hz, 0) / 0.5);
        const double w = std::tan (kPi * hz / kFs) / std::tan (kPi * 400.0 / kFs), expected = -20.0 * std::log10 (1.0 + w * w * w * w);
        worst = std::max (worst, std::abs (sum));
        if (expected > -90.0) worstAlone = std::max (worstAlone, std::abs (low - expected));
        if (hz == 400.0) lowAtCut = low;
        if (hz == 1600.0) lowTwoOctavesUp = low;
    }
    between ("low + high, largest deviation from flat, dB", worst, 0.0, 0.001);
    between ("low alone against the formula, largest deviation, dB", worstAlone, 0.0, 0.01);
    between ("low alone at the crossover, dB", lowAtCut, -6.03, -6.01);
    between ("low alone two octaves above, dB", lowTwoOctavesUp, -48.5, -48.1);
    h.input = sine (100.0); h.settle();
    h.run (999); h.engine.setLink (link (3, 0, 1, 0.0f, Band::low, 2000.0f)); h.run (4801); h.engine.setLink (link (3, 0, 1, -3.0f, Band::full, 2000.0f)); h.run (4800); h.engine.setLink (link (3, 0, 1, -3.0f, Band::high, 100.0f)); h.run (4800);
    between ("moving the crossover and the band, click", click (h.out[0]), 0.0, kNoClick);
}

void smoothChanges()
{
    title ("changes without clicks (largest second difference; a hard cut gives up to 0.5)");
    const auto measure = [] (const char* name, const std::function<void (Host&)>& before, const std::function<void (Host&)>& change, double scale, int late = 0)
    {
        double worst = 0.0, wrong = 0.0;
        for (int phase = 0; phase < 6; ++phase)     // at different points of the wave
        {
            Host h (64); h.wire(); h.input = sine (100.0, 0.4);
            uint32_t seed = (uint32_t) phase + 7;
            h.sizes = [&seed] { seed = seed * 1664525u + 1013904223u; return (int) (seed >> 16) % 64 + 1; };
            before (h); h.settle();
            h.run (480 + phase * 80);
            change (h);
            h.run (9600); h.engine.collectGarbage(); h.run (9600);
            worst = std::max (worst, click (h.out[0]));
            wrong = std::max (wrong, h.error (0, 16800, scale, late));       // another rig is heard once the last of the old one is through
        }
        char text[128];
        std::snprintf (text, sizeof text, "%s: click", name); between (text, worst, 0.0, kNoClick);
        std::snprintf (text, sizeof text, "%s: error afterwards", name); between (text, wrong, 0.0, 1.0e-6);
    };
    const auto nothing = [] (Host&) {};
    const auto withGain = [] (Host& h) { h.engine.setParameter (h.engine.addBlock ("gain", { 0, 2 }), 0, 0.25f); };
    const auto first = [] (Host& h) { return h.engine.state().blocks.at (0).id; };

    measure ("block added", nothing, withGain, 0.25);
    measure ("late block added", nothing, [] (Host& h) { h.engine.addBlock ("late1000", { 0, 2 }); }, 1.0, 1000);
    measure ("block removed", withGain, [&] (Host& h) { h.engine.removeBlock (first (h)); }, 1.0);
    measure ("block replaced", withGain, [&] (Host& h) { h.engine.replaceBlock (first (h), "late64"); }, 1.0, 64);
    measure ("two blocks swapped", [&] (Host& h) { withGain (h); h.engine.setParameter (h.engine.addBlock ("gain", { 0, 7 }), 0, 2.0f); },
             [&] (Host& h) { h.engine.moveBlock (first (h), { 0, 7 }); }, 0.5);
    measure ("block moved to another row", withGain, [&] (Host& h) { h.engine.moveBlock (first (h), { 3, 7 }); }, 1.0);
    measure ("block switched off", withGain, [&] (Host& h) { h.engine.setEnabled (first (h), false); }, 1.0);
    measure ("block switched on", [&] (Host& h) { withGain (h); h.engine.setEnabled (first (h), false); }, [&] (Host& h) { h.engine.setEnabled (first (h), true); }, 0.25);
    measure ("parameter jump, effect without smoothing", withGain, [&] (Host& h) { h.engine.setParameter (first (h), 0, 1.5f); }, 1.5);
    measure ("choice switched, effect without smoothing", withGain, [&] (Host& h) { h.engine.setParameter (first (h), 1, 1.0f); }, -0.25);
    // The level is that of the effect alone: 0.5 of the dry sound and 0.5 x 0.5 x 0.25 of the effect.
    measure ("mix and level", withGain, [&] (Host& h) { h.engine.setMix (first (h), 0.5f); h.engine.setLevel (first (h), -6.0206f); }, 0.5625);
    measure ("no mix, whatever the level", withGain, [&] (Host& h) { h.engine.setMix (first (h), 0.0f); h.engine.setLevel (first (h), -6.0206f); }, 1.0);
    // A rig from before, with a mix in use, sounds as it did: there the level turned both down.
    const auto older = [&] (Host& h) { withGain (h); auto s = h.engine.state(); s.blocks[0].mix = 0.75f; s.blocks[0].levelDb = 0.0f; s.blocks[0].dryStays = false; h.engine.load (s); };
    measure ("mix and level in a rig from before", older, [&] (Host& h) { h.engine.setMix (first (h), 0.5f); h.engine.setLevel (first (h), -6.0206f); }, 0.3125);
    measure ("cut", nothing, [] (Host& h) { h.engine.setCut (5, 0, true); }, 0.0);
    measure ("cut undone", [] (Host& h) { h.engine.setCut (5, 0, true); }, [] (Host& h) { h.engine.undo(); }, 1.0);
    measure ("link added", nothing, [] (Host& h) { h.engine.setRow (1, row (RowSource::none, RowSink::main)); h.engine.setLink (link (4, 0, 1, -6.0206f)); }, 1.5);
    measure ("link from a late row added, then turned up", [] (Host& h) { h.wire (1, RowSink::none); h.engine.addBlock ("late1000", { 1, 0 }); },
             [] (Host& h) { h.engine.setLink (link (4, 1, 0, -20.0f)); h.run (200); h.engine.setLink (link (4, 1, 0, -6.0206f)); }, 1.5, 1000);
    measure ("link removed", [] (Host& h) { h.engine.setLink (link (4, 0, 0)); }, [] (Host& h) { h.engine.removeLink (4, 0, 0); }, 1.0);
    measure ("row source changed", nothing, [] (Host& h) { h.engine.setRow (0, row (RowSource::none, RowSink::main)); }, 0.0);
    measure ("row output pulled down", nothing, [] (Host& h) { RowState r = h.engine.state().rows[0]; r.outputDb = -6.0206f; h.engine.setRow (0, r); }, 0.5);
    const auto lateSecondRow = [] (Host& h) { h.wire (1); h.engine.addBlock ("late1000", { 1, 0 }); };
    measure ("delayed row muted for a while, then opened", [&] (Host& h) { lateSecondRow (h); h.settle(); h.run (777); RowState r = h.engine.state().rows[0]; r.mute = true; h.engine.setRow (0, r); },
             [] (Host& h) { RowState r = h.engine.state().rows[0]; r.mute = false; h.engine.setRow (0, r); }, 2.0, 1000);
    measure ("delayed row cut for a while, then opened", [&] (Host& h) { lateSecondRow (h); h.engine.setLink (link (6, 1, 0)); h.engine.setRow (1, row (RowSource::guitarStereo, RowSink::none)); h.settle(); h.run (777); h.engine.setCut (6, 0, true); },
             [] (Host& h) { h.engine.setCut (6, 0, false); }, 2.0, 1000);
    measure ("master volume", nothing, [] (Host& h) { GlobalSettings g; g.outputGainDb = -6.0206f; h.engine.setGlobals (g); }, 0.5);
    measure ("tuner mutes", nothing, [] (Host& h) { h.engine.setTunerActive (true); }, 0.0);
    measure ("forty edits in a row", withGain, [&] (Host& h)
    {
        const char* ids[] { "gain", "late64", "echo", "late1000" };
        for (int i = 0; i < 40; ++i)
        {
            const BlockId b = h.engine.addBlock (ids[i % 4], { i % 2, (i * 7) % 11 });
            h.run (37 + 61 * (i % 5));
            if (i % 3 == 0) h.engine.moveBlock (b, { (i + 1) % 2, (i * 5) % 11 });
            if (i % 5 == 0) h.engine.setLink (link (i % 11, 0, 1));
            h.run (90);
            if (i % 2 == 0) h.engine.undo();
            if (i % 7 == 0) h.engine.collectGarbage();
        }
        RigState wire; wire.rows[0] = row (RowSource::guitarStereo, RowSink::main);
        GlobalSettings g; g.spillover = false; h.engine.setGlobals (g);
        h.engine.load (wire);
    }, 1.0);

    {
        // A repeat must not carry the jump that a move makes at the input.
        Host h; h.wire(); h.input = sine (100.0, 0.25);
        const BlockId e = h.engine.addBlock ("echo", { 0, 1 }); h.engine.setParameter (h.engine.addBlock ("gain", { 0, 3 }), 0, 0.2f);
        h.run (48000); h.settle(); h.run (777); h.engine.moveBlock (e, { 0, 6 }); h.run (30000);
        between ("echo moved behind a gain, its repeats: click", click (h.out[0]), 0.0, kNoClick);
    }
    {
        // Rows of different latency: the other row keeps its level all the way.
        Host h; h.wire (0); h.input = sine (100.0, 0.25); h.settle(); h.run (480);
        h.engine.setRow (1, row (RowSource::guitarStereo, RowSink::main));
        h.engine.addBlock ("late", { 1, 0 }); h.engine.setParameter (h.engine.state().blocks[0].id, 0, 960.0f);
        double lowest = 1.0;
        for (int i = 0; i < 40; ++i) { const size_t from = h.out[0].size(); h.run (480); h.engine.collectGarbage(); lowest = std::min (lowest, peak (h.out[0], from)); }
        between ("a late row joins: lowest level in 10 ms", lowest, 0.249, 0.251);
        between ("a late row joins: click", click (h.out[0]), 0.0, kNoClick);
    }
}

void presets()
{
    title ("presets and tails");
    RigState withEcho; withEcho.name = "Echo"; withEcho.rows[0] = row (RowSource::guitarStereo, RowSink::main);
    { BlockState b; b.id = 1; b.effectId = "echo"; b.cell = { 0, 0 }; withEcho.blocks.push_back (b); }
    RigState quiet; quiet.name = "Quiet"; quiet.rows[0] = row (RowSource::guitarStereo, RowSink::main);
    { BlockState b; b.id = 1; b.effectId = "gain"; b.cell = { 0, 0 }; b.values = { 0.25f, 0.0f }; quiet.blocks.push_back (b); }

    for (bool spill : { true, false })
    {
        const int before = alive;
        Host h; GlobalSettings g; g.spillover = spill; h.engine.setGlobals (g); h.engine.load (withEcho); h.settle();
        h.input = impulse (h.now + 1000); h.run (1500);
        h.engine.load (quiet);
        yes ("loading clears the history", ! h.engine.canUndo() && h.engine.state().name == "Quiet");
        h.run (20000);
        between (spill ? "with tails: first repeat after the change" : "without tails: first repeat", h.out[0][1000 + 4800], spill ? 0.25 : 0.0, spill ? 0.25 : 0.0);
        between (spill ? "with tails: third repeat" : "without tails: third repeat", h.out[0][1000 + 3 * 4800], spill ? 0.055 : 0.0, spill ? 0.0625 : 0.0);        // is being led out by then
        h.input = impulse (h.now + 100); h.forget(); h.run (4000);
        between ("the new rig hears the input, the old one does not", h.out[0][100], 0.125, 0.125);
        between ("so nothing repeats", peak (h.out[0], 101, 1000), 0.0, 0.0);
        h.run (150000); h.engine.collectGarbage();
        between ("effects alive once the tail is over", alive - before, 1, 1);
    }
    {
        double worst = 0.0;
        for (bool spill : { true, false })
            for (int phase = 0; phase < 6; ++phase)
            {
                Host h; GlobalSettings g; g.spillover = spill; h.engine.setGlobals (g); h.engine.load (withEcho); h.input = sine (100.0, 0.2); h.run (48000); h.settle();
                h.run (480 + 80 * phase); h.engine.load (quiet); h.run (30000);
                worst = std::max (worst, click (h.out[0]));
            }
        between ("preset change: click", worst, 0.0, kNoClick);
    }
    {
        const int before = alive;
        Host h; h.wire(); h.input = sine (100.0, 0.1); h.settle();
        for (int i = 0; i < 30; ++i) { h.engine.load (i % 2 ? quiet : withEcho); h.run (100 + 53 * i); h.engine.collectGarbage(); }
        between ("30 presets in a second: click", click (h.out[0]), 0.0, kNoClick);
        h.run (150000); h.engine.collectGarbage();
        between ("30 presets in a second: effects left alive", alive - before, 1, 1);
        h.forget(); h.run (4800);
        between ("30 presets in a second: the last one plays, error", h.error (0, 0, 0.25), 0.0, 1.0e-7);
    }
}

void scenes()
{
    title ("scenes and parameters");
    Host h; h.wire(); h.input = sine (100.0);
    const BlockId a = h.engine.addBlock ("gain", { 0, 1 }), b = h.engine.addBlock ("gain", { 0, 2 });
    h.engine.setParameter (a, 0, 0.5f); h.engine.storeScene (0);
    h.engine.setParameter (a, 0, 0.25f); h.engine.setParameter (b, 0, 3.0f); h.engine.setMix (a, 0.5f); h.engine.setLevel (b, -6.0206f); h.engine.storeScene (1);
    h.engine.setEnabled (a, false); h.engine.setEnabled (b, false); h.engine.storeScene (2);
    h.engine.recallScene (0); h.settle();
    const Effect* const ea = h.engine.effectFor (a); const int made = created;
    double worst = 0.0;
    const double expected[] { 0.5, 0.625 * 3.0 * 0.5, 1.0 };
    for (int scene : { 1, 0, 2, 1, 2, 0 })
    {
        h.run (531); h.engine.recallScene (scene); h.run (4800);
        const size_t n = h.out[0].size();
        worst = std::max (worst, std::abs (peak (h.out[0], n - 960) - 0.5 * expected[scene]));
    }
    between ("level in every scene, largest error", worst, 0.0, 1.0e-5);
    between ("click", click (h.out[0]), 0.0, kNoClick);
    double lowest = 1.0;
    for (size_t i = 0; i + 480 < h.out[0].size(); i += 48) lowest = std::min (lowest, peak (h.out[0], i, i + 480));
    between ("lowest level in 10 ms: no gap", lowest, 0.2499, 0.5);
    yes ("nothing was rebuilt", ea == h.engine.effectFor (a) && made == created);
    h.engine.recallScene (5);
    yes ("a scene never stored keeps the sound", h.engine.state().activeScene == 5 && h.engine.state().blocks[0].values[0] == 0.5f);

    Host p (512); p.wire(); const BlockId id = p.engine.addBlock ("probe", { 0, 0 }); p.settle();
    Probe::calls = 0; p.run (5120);
    between ("a block at rest gets whole blocks: calls in 10 blocks", Probe::calls, 10, 10);
    const int madeBefore = created;
    for (int i = 0; i < 100; ++i) { p.engine.setParameter (id, 0, 100.0f + (float) i); p.run (64); }
    between ("effects created by 100 parameter moves", created - madeBefore, 0, 0);
    p.engine.setTempo (90.0); p.run (5120);
    between ("tempo reaches the effects", Probe::bpm, 90, 90);
    const double ppq = Probe::ppq; p.run (512 * 375);
    between ("quarter notes in four seconds at 90 bpm", Probe::ppq - ppq, 5.99999, 6.00001);
}

// What was turned since a scene was saved: known, kept on demand, and a scene can be emptied. Each is one step.
void turnedScenes()
{
    title ("a scene that was changed since");
    Host h; h.wire(); auto& e = h.engine; const BlockId a = e.addBlock ("gain", { 0, 1 }), b = e.addBlock ("gain", { 0, 2 }); e.setParameter (a, 0, 0.5f); yes ("nothing is saved: nothing has changed", ! e.sceneAltered()); e.storeScene (0); e.setParameter (a, 0, 0.25f); e.storeScene (1); yes ("just saved: as it was", ! e.sceneAltered());
    e.setParameter (a, 0, 0.75f); yes ("a dial was turned", e.sceneAltered()); const auto now = e.sceneNow(); e.recallScene (0); yes ("  the other scene is as it was saved", ! e.sceneAltered() && e.state().blocks[0].values[0] == 0.5f);
    e.putScene (1, now); yes ("  kept without being heard", e.state().blocks[0].values[0] == 0.5f && e.state().activeScene == 0 && e.state().scenes[1].entries[0].values[0] == 0.75f); e.undo(); yes ("  one undo", e.state().scenes[1].entries[0].values[0] == 0.25f && e.state().activeScene == 0); e.redo(); e.recallScene (1); yes ("  and it plays with it", e.state().blocks[0].values[0] == 0.75f && ! e.sceneAltered());
    e.setEnabled (b, false); yes ("switched off counts", e.sceneAltered()); e.setEnabled (b, true); yes ("  and back does not", ! e.sceneAltered()); e.setLevel (b, -3.0f); yes ("the level counts", e.sceneAltered()); e.recallScene (1); e.addBlock ("gain", { 0, 3 }); yes ("an effect that came later does not", ! e.sceneAltered());
    Binding m; m.source = Binding::Source::macro; m.sourceIndex = 0; m.block = a; m.param = 0; e.setBinding (m); e.setParameter (a, 0, 0.1f); yes ("what a macro moves is played, not changed", ! e.sceneAltered());
    e.clearScene (1); yes ("a scene can be emptied, and the sound goes on", e.state().scenes[1].entries.empty() && e.state().scenes[1].name.empty() && e.state().blocks[0].values[0] == 0.1f && ! e.sceneAltered()); e.undo(); yes ("  one undo", ! e.state().scenes[1].entries.empty());
    // Another effect in the place of one: what has a place there comes along.
    e.recallScene (0); const auto before = e.state(); e.replaceBlock (a, "gain"); yes ("replaced: at its default, without its macro", e.state().blocks[0].values[0] != 0.5f && e.state().bindings.empty()); e.carryOver (a, before, { 0 }, false); yes ("  the macro comes along alone", e.state().bindings.size() == 1 && e.state().blocks[0].values[0] != 0.5f);
    e.carryOver (a, before, { 0 }, true); yes ("  with the settings of every scene", e.state().bindings.size() == 1 && std::abs (e.state().blocks[0].values[0] - 0.5f) < 1.0e-5f && std::abs (e.state().scenes[1].entries[0].values[0] - 0.75f) < 1.0e-5f); e.joinSteps (3); e.undo(); yes ("  all one step", e.state().bindings.size() == 1 && e.state().scenes[1].entries[0].values[0] == 0.75f);
}

// Another rig beside the one that plays: what is there does not change by a sample, and the new part has rows of its own.
void besides()
{
    title ("another rig in the free rows");
    const auto part = [] (const char* id, float value) { Host h; h.wire(); const BlockId b = h.engine.addBlock (id, { 0, 1 }); h.engine.setParameter (b, 0, value); return h.engine.state(); };
    Host h; h.wire(); h.input = sine (100.0); { GlobalSettings g; g.limiter = false; h.engine.setGlobals (g); } const BlockId a = h.engine.addBlock ("gain", { 0, 3 }); h.engine.setParameter (a, 0, 0.25f); h.engine.storeScene (0); h.engine.setParameter (a, 0, 0.5f); h.engine.storeScene (1); { Binding m; m.source = Binding::Source::macro; m.block = a; h.engine.setBinding (m); } h.run (9600); h.forget(); h.run (960); const double was = peak (h.out[0]);
    RigState other = part ("gain", 1.0f); { Binding m; m.source = Binding::Source::macro; m.block = other.blocks[0].id; other.bindings.push_back (m); m.target = Binding::Target::scene; other.bindings.push_back (m); } other.rows[4] = { RowSource::none, RowSink::main, 0.0f, 0.0f, 0.0f, false, false }; { Link l; l.boundary = 2; l.fromRow = 0; l.toRow = 4; l.gainDb = -96.0f; other.links.push_back (l); }
    const auto before = h.engine.state(); const auto to = h.engine.addBeside (other, -12.0412f); h.run (9600); h.forget(); h.run (960); const auto& now = h.engine.state();
    yes ("it takes the first two free rows", to.done && to.needs == 2 && to.free == kRows - 1 && to.rows == std::vector<int> ({ 1, 2 })); between ("both are heard, the new one softer", peak (h.out[0]) - was, 0.1249, 0.1251);
    yes ("what was there is as it was", now.blocks.size() == 2 && now.blocks[0].id == a && now.blocks[0].values == before.blocks[0].values && now.rows[0] == before.rows[0] && now.name == before.name && now.bpm == before.bpm);
    yes ("its link goes along, its macro finds a free one, its scenes stay behind", now.links.size() == 1 && now.links[0].fromRow == 1 && now.links[0].toRow == 2 && now.bindings.size() == 2 && now.bindings[1].sourceIndex == 1 && now.bindings[1].block == to.first);
    h.engine.recallScene (1); h.run (9600); h.forget(); h.run (960); between ("another scene moves only what was there", peak (h.out[0]), 0.3749, 0.3751); h.engine.recallScene (0); h.run (4800);
    const auto more = h.engine.addBeside (h.engine.state()), full = h.engine.addBeside (h.engine.state()); yes ("no room: nothing happens", more.done && ! full.done && full.needs == 6 && full.free == 0); h.engine.undo(); yes ("one step of undo each", h.engine.state().blocks.size() == 2); h.engine.undo(); h.engine.undo(); h.engine.undo(); yes ("  and all is as it was", h.engine.state().blocks.size() == before.blocks.size() && toJson (h.engine.state()) != std::string());
}

// The app lifts a preset for soft strings; an instrument in a row of its own stays as it is, also where it goes through their room.
void keysApart()
{
    title ("keys do not follow the hand on the strings");
    Host h; h.wire(); h.input = sine (100.0); GlobalSettings g; g.limiter = false; h.engine.setGlobals (g); h.wire (1, RowSink::main); h.engine.setRow (1, row (RowSource::none, RowSink::main)); const BlockId tone = h.engine.addBlock ("test.tone", { 1, 0 }); std::array<float, kNumScenes> up, down; up.fill (6.0206f); down.fill (-6.0206f);
    const auto heard = [&] { h.run (9600); h.forget(); h.run (4800); return peak (h.out[0]); }; h.input = silence(); const double alone = heard(); yes ("the instrument is heard", tone != 0 && alone > 0.01);
    h.engine.setRigGains (up); const double lifted = heard(); between ("lifted with the strings", lifted / alone, 1.999, 2.001); h.engine.setKeysGains (down); between ("  and taken back for the keys", heard() / alone, 0.999, 1.001);
    h.engine.setRow (1, row (RowSource::none, RowSink::none)); h.engine.setLink (link (4, 1, 0)); between ("  the same through a row of the strings", heard() / alone, 0.999, 1.001);
    h.engine.setLink (link (0, 0, 1)); h.engine.setRow (1, row (RowSource::none, RowSink::main)); h.engine.removeLink (4, 1, 0); between ("a row that has strings in it is one of theirs", heard() / alone, 1.999, 2.001);
    h.engine.removeLink (0, 0, 1); h.engine.keepRigGains(); std::string why; const auto back = rigFromJson (toJson (h.engine.state()), why); yes ("it is kept with the preset", back && back->keysDb == down && back->levelsDb == up);
}

// A clean and a driven scene are equally loud: neither the gain nor the level may be heard with that of the other.
void farScenes()
{
    title ("a scene that moves an amplifier far");
    Host h; h.wire(); h.input = sine (100.0); { GlobalSettings g; g.limiter = false; h.engine.setGlobals (g); } const BlockId a = h.engine.addBlock ("amp.raw", { 0, 1 }); int made = created;
    h.engine.setParameter (a, 0, 4.0f); h.engine.setLevel (a, -12.0412f); h.engine.storeScene (0); h.engine.setParameter (a, 0, 0.25f); h.engine.setLevel (a, 12.0f); h.engine.storeScene (1); h.engine.setParameter (a, 0, 1.0f); h.engine.setLevel (a, 0.0f); h.engine.storeScene (2); h.engine.setParameter (a, 0, 0.9f); h.engine.setLevel (a, 0.915f); h.engine.storeScene (3);
    h.engine.recallScene (0); h.run (9600); h.engine.collectGarbage(); between ("a second effect waits for the scenes", created - made, 1, 1); made = created; h.forget(); h.run (960);
    const Effect* const first = h.engine.effectFor (a);
    for (const int scene : { 1, 0, 2, 1, 2, 0 }) { h.engine.recallScene (scene); h.run (4800); }
    yes ("it takes turns with the first one", first == h.engine.effectFor (a) && made == created);
    between ("loudest sample while they change", peak (h.out[0]), 0.4999, 0.502); double lowest = 1.0; for (size_t i = 0; i + 480 < h.out[0].size(); i += 48) lowest = std::min (lowest, peak (h.out[0], i, i + 480)); between ("lowest level in 10 ms", lowest, 0.495, 0.502); between ("click", click (h.out[0]), 0.0, kNoClick);
    h.engine.recallScene (2); h.run (4800); const Effect* const now = h.engine.effectFor (a); h.engine.recallScene (3); h.run (4800); yes ("a short way is turned as ever", now == h.engine.effectFor (a));
    h.engine.setParameter (a, 0, 3.9f); h.run (4800); const bool thrown = now != h.engine.effectFor (a); const Effect* const then = h.engine.effectFor (a); for (int i = 1; i <= 29; ++i) { h.engine.setParameter (a, 0, 3.9f - 0.1f * (float) i); h.run (512); } yes ("a dial that is thrown by hand goes over as well, one that is turned does not", thrown && then == h.engine.effectFor (a));
    for (int i = 0; i < 60; ++i) { h.engine.recallScene (i % 3); h.run (97 + 53 * (i % 7)); if (i % 5 == 0) h.engine.setParameter (a, 0, 0.5f + 0.01f * (float) i); }
    between ("sixty scenes in a hurry, faster than the fade: there the dials turn, click", click (h.out[0]), 0.0, 0.02); h.engine.recallScene (1); h.run (9600); h.forget(); h.run (960); between ("  and the last one is the one that plays", peak (h.out[0]), 0.495, 0.502); yes ("  with no more than two effects", made == created);
    h.engine.recallScene (0); h.run (300); h.engine.setEnabled (a, false); h.run (4800); h.forget(); h.run (960); between ("switched off in the middle of a change", peak (h.out[0]), 0.4999, 0.5001); h.engine.setEnabled (a, true); h.run (9600); h.engine.recallScene (1); h.run (9600); h.forget(); h.run (960); between ("  and on again", peak (h.out[0]), 0.495, 0.502);
    // Half of it dry: the level belongs to the effect alone, in the one that leaves as in the one that comes.
    h.engine.recallScene (0); h.run (9600); h.engine.setMix (a, 0.5f); h.engine.storeScene (0); h.engine.recallScene (1); h.run (9600); h.engine.setMix (a, 0.5f); h.engine.storeScene (1); h.run (9600); h.forget(); h.run (960);
    for (const int scene : { 0, 1, 0, 1 }) { h.engine.recallScene (scene); h.run (4800); }
    between ("half dry, loudest sample while they change", peak (h.out[0]), 0.495, 0.502); lowest = 1.0; for (size_t i = 0; i + 480 < h.out[0].size(); i += 48) lowest = std::min (lowest, peak (h.out[0], i, i + 480)); between ("half dry, lowest level in 10 ms", lowest, 0.495, 0.502);
}

void history()
{
    title ("undo");
    Host h; h.wire(); h.input = sine (100.0);
    std::vector<std::string> states { toJson (h.engine.state()) };
    const auto did = [&] { states.push_back (toJson (h.engine.state())); };
    Engine& e = h.engine;
    const BlockId a = e.addBlock ("gain", { 0, 1 }); did();
    for (int i = 0; i <= 50; ++i) e.setParameter (a, 0, 1.0f - 0.01f * (float) i);
    did();                                                       // a whole drag is one step
    const BlockId b = e.duplicateBlock (a, { 0, 5 }); did();
    e.moveBlock (b, { 1, 5 }); did();
    e.moveBlock (a, { 1, 5 }); did();                            // swap
    e.setLink (link (3, 0, 1)); did();
    e.setLink (link (3, 0, 1, -3.0f)); e.setLink (link (3, 0, 1, -4.0f)); did();
    e.setCut (4, 0, true); did();
    e.storeScene (2); did();
    e.replaceBlock (b, "echo"); did();
    e.setEnabled (a, false); did();
    e.removeBlock (a); did();
    { Binding x; x.block = b; e.setBinding (x); } did();
    e.removeLink (3, 0, 1); did();

    bool back = true, forth = true;
    for (size_t i = states.size() - 1; i-- > 0;) { e.undo(); h.run (100); back = back && toJson (e.state()) == states[i]; }
    yes ("every undo restores the exact state", back);
    for (size_t i = 1; i < states.size(); ++i) { e.redo(); h.run (100); forth = forth && toJson (e.state()) == states[i]; }
    yes ("every redo as well", forth && ! e.canRedo());
    for (int i = 0; i < 12; ++i) e.undo();                       // back to one gain block at 0.5
    h.settle(); h.run (4800);
    between ("the sound follows: one block at a half, error", h.error (0, 0, 0.5), 0.0, 1.0e-6);
    e.setMix (a, 0.5f);
    yes ("a new edit ends redo", ! e.canRedo() && e.canUndo());
    const uint64_t before = e.revision();
    e.setMix (a, 0.5f); e.setRow (0, e.state().rows[0]); e.setCut (1, 1, false); e.removeBlock (999); e.setParameter (a, 0, 0.5f);
    yes ("an edit that changes nothing is not one", e.revision() == before);
    yes ("impossible edits are refused", e.addBlock ("gain", { 0, 1 }) == 0 && e.addBlock ("nope", { 0, 2 }) == 0 && e.addBlock ("gain", { 6, 0 }) == 0
         && ! e.moveBlock (a, { 0, kColumns }) && ! e.moveBlock (777, { 0, 0 }) && ! e.setLink (link (kColumns + 1, 0, 1)) && ! e.setLink (link (0, -1, 1)) && e.revision() == before);
}

struct Dice
{
    uint32_t seed;
    int operator() (int n) noexcept { seed = seed * 1664525u + 1013904223u; return (int) (seed >> 16) % n; }
};

// What a row's signal meets, in order: cuts, links (named by their gain) and blocks.
std::vector<std::string> path (const RigState& s, int r, BlockId without = 0)
{
    std::vector<std::string> p;
    for (int c = 0; c <= kColumns; ++c)
    {
        if (s.cuts[(size_t) c][(size_t) r]) p.push_back ("cut");
        std::vector<std::string> here;
        for (const auto& l : s.links) if (l.boundary == c && (l.fromRow == r || l.toRow == r)) here.push_back ("link " + std::to_string (l.gainDb));
        std::sort (here.begin(), here.end()); p.insert (p.end(), here.begin(), here.end());
        for (const auto& b : s.blocks) if (b.cell == Cell { r, c } && b.id != without) p.push_back ("block " + std::to_string (b.id));
    }
    return p;
}

void inserting()
{
    title ("inserting between blocks");
    const auto columns = [] (const Engine& e, std::vector<BlockId> ids) { std::string s; for (auto id : ids) for (const auto& b : e.state().blocks) if (b.id == id) s += std::to_string (b.cell.row) + ":" + std::to_string (b.cell.column) + " "; return s; };
    {
        Host h; h.wire(); Engine& e = h.engine;
        const BlockId a = e.addBlock ("gain", { 0, 0 }), b = e.addBlock ("gain", { 0, 1 }), c = e.addBlock ("gain", { 0, 2 }), d = e.addBlock ("gain", { 0, 3 });
        yes ("the first one dropped in front of the last: B C A D", e.moveBlockBeside (a, { 0, 3 }, false) && columns (e, { b, c, a, d }) == "0:0 0:1 0:2 0:3 ");
        yes ("and back again: A B C D", e.moveBlockBeside (a, { 0, 0 }, false) && columns (e, { a, b, c, d }) == "0:0 0:1 0:2 0:3 ");
        const auto before = e.revision();
        yes ("dropped where it already is: no edit", e.moveBlockBeside (a, { 0, 1 }, false) && e.moveBlockBeside (b, { 0, 0 }, true) && e.moveBlockBeside (a, { 0, 0 }, true) && e.revision() == before);
        const BlockId n = e.insertBlock ("gain", { 0, 1 }, false);
        yes ("a new one between A and B moves the rest over", n != 0 && columns (e, { a, n, b, c, d }) == "0:0 0:1 0:2 0:3 0:4 ");
        e.undo();
        yes ("one undo takes it back", columns (e, { a, b, c, d }) == "0:0 0:1 0:2 0:3 " && e.state().blocks.size() == 4);
        const BlockId x = e.addBlock ("gain", { 2, 7 });
        yes ("from another row", e.moveBlockBeside (x, { 0, 2 }, true) && columns (e, { a, b, c, x, d }) == "0:0 0:1 0:2 0:3 0:4 ");
    }
    {
        // Row 0: A B | C, with a split behind B. B must not slip behind it.
        Host h; h.wire(); Engine& e = h.engine;
        const BlockId a = e.addBlock ("gain", { 0, 0 }), b = e.addBlock ("gain", { 0, 1 }), c = e.addBlock ("gain", { 0, 2 });
        e.setLink (link (2, 0, 1)); const BlockId low = e.addBlock ("gain", { 1, 2 });
        const BlockId n = e.insertBlock ("gain", { 0, 0 }, true);
        yes ("a full stretch takes its split along, on both rows", n != 0 && columns (e, { a, n, b, c, low }) == "0:0 0:1 0:2 0:3 1:3 " && e.state().links[0].boundary == 3);
    }
    {
        Host h; h.wire(); Engine& e = h.engine;
        for (int i = 0; i < kColumns; ++i) e.addBlock ("gain", { 0, i });
        const auto before = e.revision(); const auto was = toJson (e.state());
        yes ("a full row takes no more", e.insertBlock ("gain", { 0, 4 }, true) == 0 && e.revision() == before && toJson (e.state()) == was);
        const BlockId first = e.state().blocks[0].id;
        yes ("but can be put in another order", e.moveBlockBeside (first, { 0, kColumns - 1 }, true) && columns (e, { first }) == "0:" + std::to_string (kColumns - 1) + " ");
        yes ("impossible ones are refused", e.insertBlock ("nope", { 0, 1 }, true) == 0 && e.insertBlock ("gain", { 6, 0 }, true) == 0 && ! e.moveBlockBeside (999, { 0, 0 }, true) && ! e.moveBlockBeside (first, { 0, kColumns }, true));
    }

    // Anything at all: the order of the rest is untouched, and the block is where it was dropped.
    int kept = 0, beside = 0, done = 0, refused = 0, quiet = 0, clean = 0; Dice dice { 4711u };
    for (int round = 0; round < 3000; ++round)
    {
        Host h (64); Engine& e = h.engine;
        for (int i = 4 + dice (24); i > 0; --i) e.addBlock ("gain", { dice (3), dice (11) });
        for (int i = dice (5); i > 0; --i) e.setLink (link (dice (12), dice (3), dice (3), -1.0f - (float) i));
        for (int i = dice (3); i > 0; --i) e.setCut (dice (12), dice (3), true);
        const auto was = e.state(); const auto stamp = e.revision();
        const auto& target = was.blocks[(size_t) dice ((int) was.blocks.size())]; const bool after = dice (2) == 1;
        BlockId id = 0; bool ok;
        if (dice (2)) { id = was.blocks[(size_t) dice ((int) was.blocks.size())].id; if (id == target.id) continue; ok = e.moveBlockBeside (id, target.cell, after); }
        else { id = e.insertBlock ("gain", target.cell, after); ok = id != 0; }
        ++done;
        if (! ok) { ++refused; ++kept; ++beside; ++clean; quiet += e.revision() == stamp && toJson (e.state()) == toJson (was); continue; }
        ++quiet;
        bool same = e.state().links.size() == was.links.size(); for (int r = 0; r < kRows; ++r) same = same && path (e.state(), r, id) == path (was, r, id);
        kept += same;
        const auto now = path (e.state(), target.cell.row); const auto at = std::find (now.begin(), now.end(), "block " + std::to_string (target.id)); const std::string mine = "block " + std::to_string (id);
        beside += at != now.end() && (after ? at + 1 != now.end() && *(at + 1) == mine : at != now.begin() && *(at - 1) == mine);
        auto cells = e.state().blocks; bool single = cells.size() == was.blocks.size() + (was.blocks.end() == std::find_if (was.blocks.begin(), was.blocks.end(), [&] (const BlockState& b) { return b.id == id; }) ? 1u : 0u);
        for (size_t i = 0; i < cells.size(); ++i) for (size_t j = 0; j < i; ++j) single = single && ! (cells[i].cell == cells[j].cell);
        clean += single;
    }
    std::printf ("      %d random drops, %d of them refused for lack of room\n", done, refused);
    yes ("the order of everything else stays, on every row", kept == done);
    yes ("the block is next to where it was dropped", beside == done);
    yes ("one block per cell, none lost", clean == done);
    yes ("a refusal changes nothing", quiet == done && refused < done / 2);
}

void wholeRigs()
{
    title ("undo across presets, names and assignments");
    Host h; h.wire(); h.input = sine (100.0); Engine& e = h.engine;
    const BlockId a = e.addBlock ("gain", { 0, 1 }); e.setParameter (a, 0, 0.5f); e.setName ("Mine"); const auto mine = toJson (e.state());
    RigState other; other.name = "Other"; other.rows[0] = row (RowSource::guitarStereo, RowSink::main);
    { BlockState b; b.id = a; b.effectId = "late64"; b.cell = { 0, 3 }; other.blocks.push_back (b); }
    e.load (other, true); h.settle(); h.run (4800);
    e.undo(); h.settle(); h.run (4800);
    yes ("one undo brings the unsaved rig back", toJson (e.state()) == mine);
    between ("  and its sound, error", h.error (0, 0, 0.5), 0.0, 1.0e-6);
    e.redo(); yes ("redo loads the preset again", e.state().name == "Other" && e.state().blocks[0].effectId == "late64");
    e.setEnabled (a, false); e.setName ("Third"); e.undo();
    yes ("undo after saving under a new name keeps the new name", e.state().name == "Third" && e.state().blocks[0].enabled);
    e.undo(); yes ("  but the rig before it keeps its own", e.state().name == "Mine");
    e.load (other); yes ("a project from the host starts without history", ! e.canUndo() && ! e.canRedo());

    Binding x; x.source = Binding::Source::midiCc; x.sourceIndex = 7; x.block = a;
    for (int p = 0; p < 3; ++p) { x.param = p; e.setBinding (x); }
    x.param = 1; e.removeBinding (x); const auto two = e.state().bindings.size(); const auto stamp = e.revision(); e.removeBinding (x);
    yes ("one assignment of three is removed, once", two == 2 && e.state().bindings[0].param == 0 && e.state().bindings[1].param == 2 && e.revision() == stamp);
    e.undo(); yes ("  and one undo brings it back", e.state().bindings.size() == 3);
}

void files()
{
    title ("files");
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "mr-engine-test";
    fs::create_directories (folder);
    const fs::path half = folder / fs::path (std::u8string (u8"\uC808\uBC18 half.txt")), quarter = folder / "quarter.txt", broken = folder / "broken.txt";
    { std::ofstream (half) << 0.5; std::ofstream (quarter) << 0.25; std::ofstream (broken) << "x"; }
    const auto utf8 = [] (const fs::path& p) { const auto s = p.u8string(); return std::string (s.begin(), s.end()); };

    Host h; h.wire(); h.input = sine (100.0);
    const BlockId id = h.engine.addBlock ("file", { 0, 1 });
    std::string error;
    yes ("loads a file with a Korean name", h.engine.setResource (id, utf8 (half), error) && error.empty()); h.settle(); h.run (4800);
    between ("and plays it, error", h.error (0, 0, 0.5), 0.0, 1.0e-7);
    yes ("a file that is not there", ! h.engine.setResource (id, utf8 (folder / "gone.txt"), error));
    std::printf ("      %s\n", error.c_str());
    yes ("is named in the message", error.find ("gone.txt") != std::string::npos && error.find ("not found") != std::string::npos);
    yes ("a broken file gives the effect's own reason", ! h.engine.setResource (id, utf8 (broken), error) && error == "No number in this file.");
    yes ("the block keeps what it had", h.engine.state().blocks[0].resource == utf8 (half)); h.settle(); h.run (4800);
    between ("also to the ear, error", h.error (0, 0, 0.5), 0.0, 1.0e-7);
    h.engine.setResource (id, utf8 (quarter), error); h.settle(); h.run (4800);
    between ("another file, error", h.error (0, 0, 0.25), 0.0, 1.0e-7);
    h.engine.undo(); h.settle(); h.run (4800);
    between ("undo brings the first one back, error", h.error (0, 0, 0.5), 0.0, 1.0e-7);

    const std::string saved = toJson (h.engine.state());
    auto loaded = rigFromJson (saved, error);
    yes ("saved and read again", loaded.has_value() && toJson (*loaded) == saved);
    {
        Host other; other.input = sine (100.0); other.engine.load (*loaded); other.settle(); other.run (4800);
        between ("a preset brings its file, error", other.error (0, 0, 0.5), 0.0, 1.0e-7);
        yes ("asking for the same file is no change", other.engine.setResource (id, utf8 (half), error) && ! other.engine.canUndo());
        std::ofstream (half) << 0.75; fs::last_write_time (half, fs::last_write_time (half) + std::chrono::seconds (5));
        yes ("unless the file was written again", other.engine.setResource (id, utf8 (half), error)); other.settle(); other.run (4800);
        between ("then it is loaded again, error", other.error (0, 0, 0.75), 0.0, 1.0e-7);
        other.engine.prepare (96000.0, 128);
        yes ("a new sample rate keeps it", other.engine.setResource (id, utf8 (half), error));
    }
    fs::remove (half);
    {
        Host other; other.wire (1); other.input = sine (100.0); loaded->rows[1] = row (RowSource::guitarStereo, RowSink::main); other.engine.load (*loaded); other.settle(); other.run (4800);
        between ("file gone: the rest of the preset plays, error", other.error (0, 0, 1.0), 0.0, 1.0e-7);
        yes ("file gone: the path is kept", other.engine.state().blocks[0].resource == utf8 (half) && toJson (other.engine.state()).find ("half.txt") != std::string::npos);
        yes ("file gone: the reason can be asked for", ! other.engine.setResource (id, other.engine.state().blocks[0].resource, error) && error.find ("half.txt") != std::string::npos && ! other.engine.canUndo());
        std::ofstream (half) << 0.5; 
        yes ("file back: the same question loads it", other.engine.setResource (id, utf8 (half), error)); other.settle(); other.run (4800);
        between ("file back: error", other.error (0, 0, 1.5), 0.0, 1.0e-6);
    }
    fs::remove_all (folder);
}

// What keeps a block from sounding as it was saved stays with the block until it is solved.
void troubles()
{
    title ("blocks in trouble");
    using K = BlockTrouble::Kind;
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "mr-engine-trouble";
    fs::remove_all (folder); fs::create_directories (folder);
    const auto utf8 = [] (const fs::path& p) { const auto s = p.u8string(); return std::string (s.begin(), s.end()); };
    const auto gone = folder / "gone.txt", bad = folder / "bad.txt", good = folder / "good.txt";
    { std::ofstream (bad) << "x"; std::ofstream (good) << 0.5; }
    std::string error;

    RigState rig; rig.rows[0] = row (RowSource::guitarStereo, RowSink::main);
    const auto block = [&] (BlockId id, const char* effect, int column, const fs::path& file) { BlockState b; b.id = id; b.effectId = effect; b.cell = { 0, column }; if (! file.empty()) b.resource = utf8 (file); rig.blocks.push_back (b); };
    block (1, "file", 0, good); block (2, "gain", 1, {}); block (3, "nobody.knows", 2, {});
    Host h; h.input = sine (100.0); h.engine.load (rig); auto t = h.engine.troubles();
    yes ("an unknown effect is named, the others are well", t.size() == 1 && t[0].block == 3 && t[0].kind == K::missingEffect && t[0].reason.find ("nobody.knows") != std::string::npos);
    yes ("  trying again does not help, and says so", ! h.engine.retry (3, error) && error == t[0].reason);

    rig.blocks.clear(); block (1, "file", 0, gone); block (2, "gain", 1, {}); h.engine.load (rig); t = h.engine.troubles();
    yes ("a missing file stays with its block after loading", t.size() == 1 && t[0].block == 1 && t[0].kind == K::missingFile && t[0].reason.find ("not found") != std::string::npos && t[0].file == utf8 (gone));
    yes ("  also after another edit", (h.engine.setParameter (2, 0, 2.0f), h.engine.addBlock ("gain", { 0, 4 }), h.engine.troubles().size() == 1));
    yes ("  trying again in vain gives the reason", ! h.engine.retry (1, error) && error.find ("gone.txt") != std::string::npos);
    const auto revision = h.engine.revision(); std::ofstream (gone) << 0.25;
    yes ("  the file is back: trying again loads it, without a step of undo", h.engine.retry (1, error) && error.empty() && h.engine.troubles().empty() && h.engine.revision() == revision);
    h.settle(); h.run (4800); between ("  and it plays, error", h.error (0, 0, 0.5), 0.0, 1.0e-6);

    rig.blocks.clear(); block (1, "file", 0, bad); h.engine.load (rig); t = h.engine.troubles();
    yes ("a file that cannot be read gives the effect's reason", t.size() == 1 && t[0].kind == K::unreadableFile && t[0].reason == "No number in this file." && t[0].file == utf8 (bad));
    yes ("another file solves it", h.engine.setResource (1, utf8 (good), error) && h.engine.troubles().empty());
    yes ("a file that is refused later is no trouble of the block", ! h.engine.setResource (1, utf8 (bad), error) && h.engine.troubles().empty());
    h.engine.undo(); yes ("undo brings the old trouble back", h.engine.troubles().size() == 1 && h.engine.troubles()[0].file == utf8 (bad)); h.engine.redo(); yes ("  and redo solves it again", h.engine.troubles().empty());
    fs::remove_all (folder);

    Stubborn::refuses = true; const auto id = h.engine.addBlock ("stubborn", { 0, 3 }); t = h.engine.troubles();
    yes ("an effect that cannot be made costs its own block only", id != 0 && t.size() == 1 && t[0].kind == K::faulty && t[0].givenUp && t[0].reason.find ("no memory") != std::string::npos);
    yes ("  in vain", ! h.engine.retry (id, error) && error.find ("no memory") != std::string::npos); Stubborn::refuses = false;
    yes ("  and then not", h.engine.retry (id, error) && h.engine.troubles().empty() && h.engine.effectFor (id) != nullptr);

    Host f (256); f.wire(); const BlockId bomb = f.engine.addBlock ("bomb", { 0, 0 }); f.input = sine (100.0, 0.2); f.settle(); yes ("a good effect is well", f.engine.troubles().empty());
    const Input tone = f.input; const int64_t boom = f.now + 1000; f.input = [=] (int c, int64_t i) { return i == boom ? 0.95f : tone (c, i); };
    f.run (4800, false); t = f.engine.troubles(); yes ("one bad moment: it says that it is tried again", t.size() == 1 && t[0].block == bomb && t[0].kind == K::faulty && ! t[0].givenUp);
    f.run (48000 * 2, false); yes ("  and is well after a while", f.engine.troubles().empty());
    f.input = [] (int, int64_t) { return 0.95f; }; f.run (48000 * 20, false); t = f.engine.troubles(); yes ("one that always fails is given up and says so", t.size() == 1 && t[0].givenUp);
    f.input = tone; f.forget(); f.run (4800); between ("  silent, level", peak (f.out[0]), 0.0, 1.0e-3);
    yes ("  trying again", f.engine.retry (bomb, error)); f.run (96000, false); f.forget(); f.run (4800); yes ("  it plays and is well", f.engine.troubles().empty()); between ("  level", peak (f.out[0]), 0.199, 0.201);
}

// Files with fewer values than the effect has now.
void oldValues()
{
    title ("values that came after a file was saved");
    RigState rig; rig.rows[0] = row (RowSource::guitarStereo, RowSink::main);
    BlockState b; b.id = 1; b.effectId = "grown"; b.cell = { 0, 0 }; b.values = { 2.0f }; rig.blocks.push_back (b);
    rig.scenes[1] = { "Old", { { 1, true, { 3.0f }, 1.0f, 0.0f } } }; rig.scenes[2] = { "Says nothing", { { 1, false, {}, 1.0f, 0.0f } } };
    Host h; h.engine.load (rig); const auto values = [&] { return h.engine.state().blocks[0].values; };
    yes ("they stand where the effect stood before they came", values() == std::vector<float> { 2.0f, 0.25f, 1.0f });
    h.engine.setParameter (1, 1, 0.9f); h.engine.recallScene (1); yes ("  in the scenes as well", values() == std::vector<float> { 3.0f, 0.25f, 1.0f });
    h.engine.setParameter (1, 1, 0.9f); h.engine.recallScene (2); yes ("  a scene that says nothing about them changes nothing", values() == std::vector<float> { 3.0f, 0.9f, 1.0f } && ! h.engine.state().blocks[0].enabled);
    std::string error; auto damaged = rigFromJson (R"({ "format": 2, "blocks": [ { "id": 1, "effect": "grown", "values": [ 2.0, null, 0.5 ] } ] })", error); h.engine.load (*damaged); yes ("  and where a value was lost", values() == std::vector<float> { 2.0f, 0.25f, 0.5f });
    const BlockId fresh = h.engine.addBlock ("grown", { 0, 3 }); (void) fresh; yes ("an effect that is new in the rig starts as recommended today", h.engine.state().blocks[1].values == std::vector<float> { 1.0f, 0.75f, 1.0f });
    h.engine.replaceBlock (1, "gain"); h.engine.replaceBlock (1, "grown"); yes ("  also in the place of another", values() == std::vector<float> { 1.0f, 0.75f, 1.0f });
    RigState same = rig; fillOldValues (same, registry); h.engine.load (rig); yes ("what is compared with a file is filled the same way", same.blocks[0].values == values() && same.scenes[1].entries[0].values == h.engine.state().scenes[1].entries[0].values);
}

// Listening to another rig for a moment.
void audition()
{
    title ("listening to another rig");
    Host h; h.wire(); h.input = sine (100.0, 0.2); Engine& e = h.engine; RigState other = e.state(); other.name = "Other"; other.bpm = 90.0;
    const BlockId a = e.addBlock ("gain", { 0, 0 }); e.setParameter (a, 0, 0.5f); e.storeScene (3); { Binding b; b.block = a; e.setBinding (b); } e.setParameter (a, 0, 0.25f); e.addBlock ("late64", { 0, 2 }); e.undo(); e.undo();
    { BlockState b; b.id = a; b.effectId = "gain"; b.cell = { 0, 0 }; b.values = { 2.0f, 0.0f }; other.blocks.push_back (b); }
    const auto mine = toJson (e.state()); const auto number = e.rigNumber(); const bool edited = e.edited();
    yes ("there is something to undo and to redo", e.canUndo() && e.canRedo());
    e.audition (other); h.settle(); h.run (4800); between ("the other one sounds, error", h.error (0, 0, 2.0), 0.0, 1.0e-5);
    yes ("  the player's own is still what is saved", toJson (e.ownState()) == mine && e.state().name == "Other" && e.rigNumber() != number && ! e.canUndo() && ! e.canRedo());
    e.setParameter (a, 0, 3.0f); e.undo(); e.setParameter (a, 0, 3.0f); other.blocks[0].values[0] = 1.5f; e.audition (other); h.settle(); h.run (4800); between ("another one after it, error", h.error (0, 0, 1.5), 0.0, 1.0e-5);
    e.endAudition(); yes ("back: the same rig, number and mark of change", toJson (e.state()) == mine && e.rigNumber() == number && e.edited() == edited); h.settle(); h.run (4800); between ("  to the ear, error", h.error (0, 0, 0.5), 0.0, 1.0e-5);
    e.redo(); e.redo(); yes ("  redo still knows both steps", ! e.canRedo() && e.state().blocks.size() == 2 && e.state().blocks[0].values[0] == 0.25f); e.undo(); e.undo(); yes ("  and undo leads back", toJson (e.state()) == mine);
    e.audition (other); e.endAudition(); e.endAudition(); yes ("ended twice: nothing more", toJson (e.state()) == mine && e.canRedo());
    e.audition (other); e.setName ("Kept"); yes ("a new name is that of the player's rig", e.ownState().name == "Kept" && e.state().name == "Other"); e.endAudition(); yes ("  and stays", e.state().name == "Kept");
    const auto named = toJson (e.state()); e.audition (other); { auto next = other; next.name = "Next"; e.load (next, true); } yes ("a rig loaded meanwhile ends it", e.state().name == "Next"); e.undo(); yes ("  and one undo leads to the player's own", toJson (e.state()) == named);
}

// A hand on a row of faders or on a microphone: one step, whatever happens to the rig meanwhile.
void oneHold()
{
    title ("one hold of the hand");
    Host h; h.wire(); Engine& e = h.engine; const BlockId a = e.addBlock ("gain", { 0, 0 }), b = e.addBlock ("gain", { 0, 1 }); const auto start = toJson (e.state()); const auto pull = [&] (float x) { e.setParameter (a, 0, x); e.setParameter (b, 0, x * 0.5f); e.setParameter (a, 0, x * 0.9f); };
    e.beginStep(); pull (0.5f); pull (0.4f); e.endStep(); const auto pulled = toJson (e.state()); yes ("two blocks, back and forth", pulled != start); e.undo(); yes ("  one step of undo", toJson (e.state()) == start); e.redo(); yes ("  one step forward", toJson (e.state()) == pulled && ! e.canRedo());
    e.beginStep(); e.endStep(); e.undo(); yes ("a hold without a change is no step", toJson (e.state()) == start); e.redo();
    e.setParameter (a, 0, 0.7f); const auto before = toJson (e.state()); e.beginStep(); e.setParameter (a, 0, 0.6f); e.endStep(); e.setParameter (a, 0, 0.5f); e.undo(); e.undo(); yes ("what comes before and after it are steps of their own", toJson (e.state()) == before);
    e.beginStep(); pull (0.3f); e.undo(); yes ("undone while it is held", toJson (e.state()) == before); pull (0.2f); e.endStep(); e.undo(); yes ("  what follows is a step again", toJson (e.state()) == before);
    RigState other = e.state(); other.name = "Other"; e.beginStep(); pull (0.3f); const auto left = toJson (e.state()); e.load (other, true); const auto loaded = toJson (e.state()); pull (0.2f); e.endStep(); e.undo(); yes ("another preset while it is held: its own change is a step", toJson (e.state()) == loaded); e.undo(); yes ("  then the preset before, as it was left", toJson (e.state()) == left);
    e.beginStep(); pull (0.8f); const auto mine = toJson (e.state()); e.audition (other); const auto heard = toJson (e.state()); pull (0.1f); e.undo(); yes ("listening to another one meanwhile: a step there", toJson (e.state()) == heard); e.endAudition(); yes ("  and back to the own one", toJson (e.state()) == mine); pull (0.6f); e.endStep(); e.undo(); yes ("  where the rest of the hold is a step", toJson (e.state()) == mine);
}

// Loops, songs and drums that run keep their tempo when another rig is loaded.
void keptTempo()
{
    title ("whose tempo it is");
    using A = Looper::Action;
    const auto made = [] (const char* name, double bpm) { RigState r; r.name = name; r.bpm = bpm; r.rows[0] = row (RowSource::guitarStereo, RowSink::main); BlockState b; b.id = 1; b.effectId = "probe"; b.cell = { 0, 0 }; r.blocks.push_back (b); return r; };
    Host h; Engine& e = h.engine; h.input = sine (100.0, 0.2); e.load (made ("First", 96.0)); h.settle(); yes ("nothing runs: the rig brings its tempo", (e.load (made ("Second", 138.0), true), e.state().bpm == 138.0 && e.offeredTempo() == 0.0 && e.tempoOwner() == TempoOwner::rig)); e.undo();
    yes ("  and undo the one before", e.state().bpm == 96.0);

    auto s = e.looper().settings(); s.quantise = Looper::Quantise::bar; e.looper().setSettings (s);
    e.looper().perform (A::record); h.run (48000 * 3, false); e.looper().perform (A::play); h.run (48000 * 5, false);
    const auto loop = e.looper().status (0); yes ("a loop on the grid of 96 bpm runs", loop.state == Looper::State::playing && e.looper().master().locked && e.tempoOwner() == TempoOwner::loop);
    e.load (made ("Second", 138.0), true); h.run (48000, false); e.collectGarbage();
    yes ("another rig is loaded: 96 stays, 138 is offered", e.state().bpm == 96.0 && e.offeredTempo() == 138.0 && e.ownTempo() == 138.0); between ("  what the effects are told", Probe::bpm, 96.0, 96.0); yes ("  and the loop is still on the grid", e.looper().master().locked);
    e.undo(); yes ("undo: the first one, nothing is offered", e.state().name == "First" && e.state().bpm == 96.0 && e.offeredTempo() == 0.0); e.redo(); yes ("redo: offered again", e.state().bpm == 96.0 && e.offeredTempo() == 138.0);
    yes ("taken: it waits for the loop", ! e.takeTempo() && e.takesTempoLater() && (e.collectGarbage(), e.state().bpm == 96.0));
    e.looper().perform (A::stopAll); h.run (48000 * 5, false); e.collectGarbage(); yes ("  and comes when that has stopped", e.state().bpm == 138.0 && e.offeredTempo() == 0.0 && ! e.takesTempoLater()); h.run (512, false); between ("  heard", Probe::bpm, 138.0, 138.0);
    e.undo(); yes ("  as a step of undo", e.state().bpm == 96.0 && e.state().name == "Second");

    e.looper().perform (A::playAll); h.run (48000 * 5, false); e.load (made ("Third", 70.0), true); yes ("the loop runs again", e.offeredTempo() == 70.0 && e.state().bpm == 96.0); e.setTempo (100.0); yes ("a tempo that the player sets is the answer", e.state().bpm == 100.0 && e.offeredTempo() == 0.0 && e.ownTempo() == 100.0);
    e.load (made ("Fourth", 100.0), true); yes ("the same tempo is no offer", e.offeredTempo() == 0.0);
    e.audition (made ("Listened", 60.0)); yes ("listening to another rig does not touch it", e.state().bpm == 100.0); e.endAudition(); yes ("  nor the way back", e.state().bpm == 100.0);
    e.load (made ("Project", 77.0)); yes ("a project that is opened brings its own", e.state().bpm == 77.0 && e.offeredTempo() == 0.0); e.looper().perform (A::clearAll); h.run (4800, false);

    // Held by the app from the first recording until the loops are cleared, or by the player's lock.
    e.looper().perform (A::record); h.run (48000, false); e.looper().perform (A::stopAll); h.run (4800, false); e.holdTempo (true); e.load (made ("Held", 125.0), true);
    yes ("a loop that stands still holds the tempo as well", e.tempoOwner() == TempoOwner::held && e.state().bpm == 77.0 && e.offeredTempo() == 125.0 && ! e.takeTempo() && (e.collectGarbage(), e.state().bpm == 77.0));
    e.looper().perform (A::clearAll); h.run (4800, false); e.collectGarbage(); yes ("  cleared: the one that was taken comes", e.state().bpm == 125.0); e.load (made ("Locked", 66.0), true); yes ("the player's lock gives way when the player takes the other one", e.state().bpm == 125.0 && e.takeTempo() && e.state().bpm == 66.0); e.holdTempo (false); e.setTempo (77.0);

    bool song = true; e.keepTempoWhile ([&] { return song; }); e.load (made ("Fifth", 150.0), true); yes ("a song that plays keeps it too", e.tempoOwner() == TempoOwner::song && e.state().bpm == 77.0 && e.offeredTempo() == 150.0 && ! e.takeTempo()); song = false; e.collectGarbage(); yes ("  until it stops", e.state().bpm == 150.0);
    e.drums().start(); h.run (4800, false); e.load (made ("Sixth", 88.0), true); yes ("drums keep it, and change with it at once when it is taken", e.tempoOwner() == TempoOwner::drums && e.state().bpm == 150.0 && e.offeredTempo() == 88.0 && e.takeTempo() && e.state().bpm == 88.0); e.drums().stop(); h.run (48000, false);
}

// Effects that stay when another rig is loaded.
void pinning()
{
    title ("pinned effects");
    const auto block = [] (BlockId id, const char* effect, int r, int c, bool pin = false) { BlockState b; b.id = id; b.effectId = effect; b.cell = { r, c }; b.pinned = pin; return b; };
    const auto at = [] (const RigState& r, const char* effect) { for (const auto& b : r.blocks) if (b.effectId == effect) return b.cell; return Cell { -1, -1 }; };
    RigState from; from.rows[0] = row (RowSource::guitarStereo, RowSink::main);
    from.blocks = { block (1, "dynamics.a", 0, 0, true), block (2, "amp.a", 0, 1), block (3, "delay.a", 0, 2, true), block (4, "reverb.a", 0, 3, true) }; from.blocks[2].mix = 0.4f;
    from.bindings.push_back ({ Binding::Source::midiCc, 20, 0, Binding::Target::mix, 3 }); from.bindings.push_back ({ Binding::Source::macro, 0, 0, Binding::Target::mix, 3 });

    // The new one splits its row behind the first effect and has a reverb of the same kind.
    RigState to; to.rows[0] = row (RowSource::guitarStereo, RowSink::main); to.rows[1] = row (RowSource::none, RowSink::main); to.blocks = { block (1, "drive.b", 0, 0), block (2, "amp.b", 0, 1), block (3, "reverb.a", 0, 2), block (4, "drive.c", 1, 2) };
    to.links.push_back ({ 1, 0, 1 }); to.scenes[0].entries.push_back ({ 3, false, {}, 1.0f, 0.0f });
    RigState r = to; yes ("all three find a place", carryPinned (from, r) == 0 && r.blocks.size() == 6);
    yes ("what stood in front of the amp stands in front", at (r, "dynamics.a") == Cell { 0, 0 } && at (r, "drive.b") == Cell { 0, 1 } && at (r, "amp.b") == Cell { 0, 2 });
    yes ("  and the split and the other row have moved along", r.links[0].boundary == 2 && at (r, "drive.c") == Cell { 1, 3 });
    yes ("the delay stands behind everything, with its mix", at (r, "delay.a") == Cell { 0, 4 } && std::any_of (r.blocks.begin(), r.blocks.end(), [] (const BlockState& b) { return b.effectId == "delay.a" && b.mix == 0.4f && b.pinned; }));
    int reverbs = 0; for (const auto& b : r.blocks) reverbs += b.effectId == "reverb.a"; yes ("the same reverb is not there twice, and no scene switches it off", reverbs == 1 && at (r, "reverb.a") == Cell { 0, 3 } && r.scenes[0].entries.empty());
    BlockId id = 0; for (const auto& b : r.blocks) if (b.effectId == "delay.a") id = b.id; yes ("its MIDI knob comes along, its macro does not", r.bindings.size() == 1 && r.bindings[0].block == id && r.bindings[0].source == Binding::Source::midiCc);
    bool twice = false; for (size_t i = 0; i < r.blocks.size(); ++i) for (size_t k = 0; k < i; ++k) twice = twice || r.blocks[i].id == r.blocks[k].id || r.blocks[i].cell == r.blocks[k].cell; yes ("no number and no cell twice", ! twice);
    { RigState again = to; carryPinned (r, again); yes ("and on to the next preset", again.blocks.size() == 6 && at (again, "delay.a").column == 4); }
    { RigState voice; voice.rows[0] = row (RowSource::mic, RowSink::main); voice.blocks = { block (1, "vocal.x", 0, 0) }; yes ("a preset for the voice alone takes no effect of the guitar", carryPinned (from, voice) == 3 && voice.blocks.size() == 1); }
    { RigState full; full.rows[0] = row (RowSource::guitarStereo, RowSink::main); for (int c = 0; c < kColumns; ++c) full.blocks.push_back (block (c + 1, "gain", 0, c)); yes ("a full row stays as it is", carryPinned (from, full) == 3 && (int) full.blocks.size() == kColumns); }

    Host h; h.wire(); Engine& e = h.engine; const BlockId a = e.addBlock ("gain", { 0, 0 }); e.setParameter (a, 0, 0.5f); e.setPinned (a, true);
    RigState plain; plain.name = "Plain"; plain.rows[0] = row (RowSource::guitarStereo, RowSink::main); e.load (plain, true); yes ("loaded: the pinned one is there with its setting", e.state().name == "Plain" && e.state().blocks.size() == 1 && e.state().blocks[0].values[0] == 0.5f && e.pinnedLeftOut() == 0);
    e.undo(); yes ("undo brings the rig before, with its pin", e.state().blocks.size() == 1 && e.state().blocks[0].pinned && e.state().name != "Plain");
    std::string why; const auto read = rigFromJson (toJson (e.state()), why); yes ("a pin is kept with the project", read && read->blocks[0].pinned); e.load (plain); yes ("a project that is opened does not take the pins of the last one", e.state().blocks.empty());
    e.audition (plain); e.endAudition(); yes ("listening leaves everything as it was", e.state().blocks.empty());
}

// The level that makes presets equally loud, and the compressor of the output.
void output()
{
    title ("the output");
    Host h; h.wire(); Engine& e = h.engine; h.input = sine (1000.0, 0.5); { auto g = e.globals(); g.limiter = false; e.setGlobals (g); } h.settle();
    const auto level = [&] { h.forget(); h.run (24000); double top = 0.0; for (const float x : h.out[0]) top = std::max (top, (double) std::abs (x)); return dsp::gainToDb (top); };
    between ("as it comes, dBFS", level(), -6.1, -5.9); e.setRigGain (-8.0f); h.run (4800); between ("the rig 8 dB down", level(), -14.1, -13.9); e.setRigGain (0.0f); h.run (4800);
    {
        // Each scene brings its own level, at once and with undo; what is stored in another scene stays as it is heard.
        std::array<float, kNumScenes> levels {}; levels[0] = -3.0f; levels[1] = -9.0f; e.storeScene (0); e.storeScene (1); e.setRigGains (levels); e.recallScene (0); h.run (4800); between ("scene 1 is 3 dB down", level(), -9.1, -8.9);
        e.recallScene (1); h.run (4800); between ("scene 2 is 9 dB down", level(), -15.1, -14.9); e.undo(); h.run (4800); between ("  undo: as before", level(), -9.1, -8.9);
        e.recallScene (1); e.storeScene (4); h.run (4800); between ("  stored in scene 5: as loud as it was", level(), -15.1, -14.9); e.setRigGain (0.0f); h.run (4800);
        RigState r; r.levelsDb[2] = 4.5f; std::string why; const auto back = rigFromJson (toJson (r), why); yes ("the levels are kept with the preset", back && back->levelsDb == r.levelsDb); const auto old = rigFromJson (R"({"format":1,"levelDb":-6.5})", why); yes ("  and one level from an earlier version goes for all", old && old->levelsDb[0] == -6.5f && old->levelsDb[7] == -6.5f);
        {   // A rig from before the four overdrives had the tracks of the real ones: the wiper stays where it was.
            std::string w; const auto old = rigFromJson (R"({ "format": 2, "blocks": [ { "id": 1, "effect": "drive.maple", "column": 0, "values": [ 5.0, 5.0, 9.8 ] }, { "id": 2, "effect": "drive.moss", "column": 1, "values": [ 3.0, 7.5, 5.0 ] } ], "scenes": [ { "name": "A", "entries": [ { "block": 1, "values": [ 8.0, 5.0, 9.8 ] } ] } ] })", w), now = old ? rigFromJson (toJson (*old), w) : old;
            const auto is = [] (float a, float b) { return std::abs (a - b) < 0.02f; }; yes ("an older rig: SD-1 Drive 5 is 1.5 on the straight track, and 8 in a scene is 6.6", old && is (old->blocks[0].values[0], 1.5f) && is (old->blocks[0].values[1], 5.0f) && is (old->scenes[0].entries[0].values[0], 6.6f));
            yes ("  TS808 Level 5 is 1.5, Tone 7.5 is where the bent track has three quarters, Drive stays", old && is (old->blocks[1].values[2], 1.5f) && is (old->blocks[1].values[1], 10.0f - 5.0f * (0.5f + (0.5f - 0.15f) / 1.7f)) && is (old->blocks[1].values[0], 3.0f)); yes ("  and it is carried over once", now && now->blocks[0].values == old->blocks[0].values && now->blocks[1].values == old->blocks[1].values);
            const auto bow = rigFromJson (R"({ "format": 2, "blocks": [ { "id": 7, "effect": "pitch.candy-spiral", "values": [ -5, 45, 50, 20, 110, 7000, 1, 80, 50, -3 ], "quickParams": [ 0, 1, 2, -1 ] } ] })", w); const std::vector<float> want { 50, -5, 20, 45, 7000, 110, 1, 80, 50, -3 };
            yes ("  the Rainbow Machine: every value goes to the dial it belonged to", bow && bow->blocks[0].values == want && bow->blocks[0].quickParams[0] == 1 && bow->blocks[0].quickParams[1] == 3 && bow->blocks[0].quickParams[2] == 0);
        }
    }
    auto g = e.globals(); g.mainComp.on = true; g.mainComp.thresholdDb = -26.0f; g.mainComp.ratio = 4.0f; g.mainComp.attackMs = 1.0f; g.mainComp.releaseMs = 400.0f; e.setGlobals (g); h.run (24000);
    between ("20 dB over the threshold at 4:1, dBFS", level(), -21.3, -20.2); between ("  and it says so, dB", e.meters().comp.load(), 14.2, 15.2);
    g.mainComp.makeupDb = 6.0f; e.setGlobals (g); h.run (24000); between ("  6 dB made up", level(), -15.3, -14.2); g.mainComp.mix = 0.0f; e.setGlobals (g); h.run (24000); between ("  none of it mixed in", level(), -6.1, -5.9);
    g.mainComp.on = false; e.setGlobals (g); h.run (24000); between ("off", level(), -6.1, -5.9); between ("  and it takes nothing away", e.meters().comp.load(), 0.0, 0.0);
}

// A MIDI knob takes a value over where it meets it.
void takeover()
{
    title ("knobs that wait for their value");
    Host h; h.wire(); Engine& e = h.engine; const BlockId a = e.addBlock ("gain", { 0, 0 }), p = e.addBlock ("late", { 0, 1 });
    const auto value = [&] (size_t block, size_t i) { return e.state().blocks[block].values[i]; };
    const auto bind = [&] (int cc, Binding::Target target, BlockId block, int param, float from = 0.0f, float to = 1.0f) { Binding b; b.source = Binding::Source::midiCc; b.sourceIndex = cc; b.target = target; b.block = block; b.param = param; b.from = from; b.to = to; e.setBinding (b); };
    const auto turn = [&] (int cc, int position) { e.moveControl (Binding::Source::midiCc, cc, (float) position / 127.0f, 1); }; using T = Binding::Target;
    e.setParameter (a, 0, 2.0f); bind (20, T::parameter, a, 0); turn (20, 10); between ("as it was: the value jumps to the knob", value (0, 0), 0.31, 0.32);
    auto g = e.globals(); g.takeover = true; e.setGlobals (g); e.setParameter (a, 0, 2.0f);
    for (int i = 11; i <= 61; ++i) turn (20, i);
    yes ("below the value nothing moves, and the knob is known to wait", value (0, 0) == 2.0f && e.waiting().size() == 1 && e.waiting()[0].sourceIndex == 20);
    turn (20, 63); yes ("where it meets the value it takes over", std::abs (value (0, 0) - 4.0f * 63.0f / 127.0f) < 1.0e-5f && e.waiting().empty()); turn (20, 100); turn (20, 5); between ("  and stays in hand, however fast", value (0, 0), 4.0 * 5 / 127 - 1.0e-5, 4.0 * 5 / 127 + 1.0e-5);
    e.setParameter (a, 0, 3.0f); turn (20, 6); yes ("changed elsewhere: it waits again", value (0, 0) == 3.0f); turn (20, 120); between ("  passing it in one jump is enough", value (0, 0), 4.0 * 120 / 127 - 1.0e-5, 4.0 * 120 / 127 + 1.0e-5);
    bind (21, T::parameter, a, 0, 0.0f, 0.25f); turn (21, 60); yes ("a value beyond the reach of a knob", value (0, 0) > 3.7f); turn (21, 127); between ("  is met at its end", value (0, 0), 0.9999, 1.0001);
    bind (22, T::parameter, a, 1); turn (22, 0); turn (22, 127); const bool on = value (0, 1) == 1.0f; turn (22, 0); yes ("a pedal that sends all or nothing switches at every press", on && value (0, 1) == 0.0f);
    e.setParameter (a, 1, 1.0f); turn (22, 20); turn (22, 50); yes ("a switch under a knob waits as well", value (0, 1) == 1.0f); turn (22, 80); turn (22, 30); yes ("  until it was there", value (0, 1) == 0.0f);
    e.setMix (a, 0.5f); bind (23, T::mix, a, 0); turn (23, 0); turn (23, 30); const bool waits = e.state().blocks[0].mix == 0.5f; turn (23, 90); yes ("mix", waits && std::abs (e.state().blocks[0].mix - 90.0f / 127.0f) < 1.0e-6f);
    e.setLevel (a, 0.0f); bind (24, T::level, a, 0); turn (24, 127); turn (24, 100); const bool holds = e.state().blocks[0].levelDb == 0.0f; turn (24, 0); yes ("level", holds && e.state().blocks[0].levelDb < -50.0f);
    bind (25, T::enabled, a, 0); turn (25, 127); yes ("a switch waits for nothing", ! e.state().blocks[0].enabled); turn (25, 0); turn (25, 127); yes ("  at every press", e.state().blocks[0].enabled);
    e.setParameter (p, 0, 2000.0f); bind (26, T::parameter, p, 0); turn (26, 10); turn (26, 40); yes ("a list waits", value (1, 0) == 2000.0f); turn (26, 64); yes ("  and is met", std::abs (value (1, 0) - std::round (4000.0f * 64.0f / 127.0f)) < 0.51f);
    e.moveControl (Binding::Source::macro, 0, 0.9f); { Binding b; b.source = Binding::Source::macro; b.block = a; e.setBinding (b); } e.setParameter (a, 0, 1.0f); e.moveControl (Binding::Source::macro, 0, 0.1f); between ("a macro always moves at once", value (0, 0), 0.399, 0.401);
}

// What it costs to put another effect in the place of a block, and that undo returns it.
void replacing()
{
    title ("replacing a block");
    Host h; h.wire(); Engine& e = h.engine; const BlockId a = e.addBlock ("gain", { 0, 0 }), b = e.addBlock ("gain", { 0, 1 });
    yes ("nothing depends on it: no cost", ! e.costOfReplacing (a).any() && ! e.costOfReplacing (99).any());
    const auto bind = [&] (Binding::Source source, int index, Binding::Target target, BlockId block) { Binding x; x.source = source; x.sourceIndex = index; x.target = target; x.block = block; e.setBinding (x); };
    using S = Binding::Source; using T = Binding::Target;
    bind (S::macro, 1, T::parameter, a); bind (S::midiCc, 21, T::parameter, a); bind (S::midiCc, 64, T::enabled, a); bind (S::macro, 1, T::parameter, b);
    e.setParameter (a, 0, 0.5f); e.storeScene (0); e.setParameter (a, 0, 2.0f); e.storeScene (1);
    const auto cost = e.costOfReplacing (a); yes ("a macro and a MIDI knob, and one scene of its own", cost.any() && cost.bindings.size() == 2 && cost.bindings[0].source == S::macro && cost.bindings[1].sourceIndex == 21 && cost.scenes == 1 && cost.resource.empty());
    const auto before = toJson (e.state()); e.replaceBlock (a, "echo"); size_t left = 0; for (const auto& x : e.state().bindings) left += x.block == a; yes ("that is what goes, and the switch stays", left == 1 && e.state().bindings.size() == 2 && ! e.costOfReplacing (a).any());
    e.undo(); yes ("one undo returns all of it", toJson (e.state()) == before && e.costOfReplacing (a).bindings.size() == 2);
    yes ("an effect that does not exist replaces nothing", ! e.replaceBlock (a, "nope") && toJson (e.state()) == before && e.canRedo());
}

void json()
{
    title ("preset format");
    std::string error;
    RigState r; r.name = "\xEC\x95\x84\xEC\xB9\xA8 \"1\"\n"; r.bpm = 93.7; r.activeScene = 3;
    r.rows[2] = { RowSource::returnStereo, RowSink::both, -3.3f, 1.1f, -0.7f, true, true };
    BlockState b; b.id = 41; b.effectId = "from.the.future"; b.cell = { 2, 10 }; b.enabled = false; b.mix = 0.1f; b.levelDb = -7.7f; b.values = { 0.1f, 1.0e-20f, 12345.678f, -3.0e30f }; b.resource = "C:\\\xEC\x9D\x8C\\a.nam"; b.quickParams = { 3, -1, 0, 1, 2, -1 };
    r.blocks.push_back (b);
    b.id = 7; b.effectId = "gain"; b.cell = { 0, 0 }; b.values = { 0.3f, 1.0f, 99.0f }; b.resource.clear(); r.blocks.push_back (b);
    Link l = link (11, 5, 0, -2.2f, Band::high, 333.3f); l.pan = 0.3f; l.invert = true; r.links.push_back (l);
    r.cuts[4][5] = r.cuts[11][0] = true;
    r.scenes[1].name = "Solo"; r.scenes[1].entries.push_back ({ 41, true, { 0.7f }, 0.9f, 3.3f });
    { Binding x; x.source = Binding::Source::midiCc; x.sourceIndex = 74; x.midiChannel = 3; x.target = Binding::Target::level; x.block = 7; x.param = 2; x.from = 0.9f; x.to = 0.1f; x.latching = false; r.bindings.push_back (x); }
    const std::string text = toJson (r);
    const auto back = rigFromJson (text, error);
    yes ("everything survives", back && error.empty() && toJson (*back) == text && back->name == r.name && back->bpm == r.bpm && back->activeScene == 3 && back->rows == r.rows
         && back->links == r.links && back->cuts == r.cuts && back->blocks.size() == 2 && back->blocks[0].values == r.blocks[0].values && back->blocks[0].resource == r.blocks[0].resource
         && back->blocks[0].quickParams == r.blocks[0].quickParams && back->blocks[0].cell == r.blocks[0].cell && back->blocks[0].mix == 0.1f && ! back->blocks[0].enabled
         && back->scenes[1].entries.size() == 1 && back->scenes[1].entries[0].values == r.scenes[1].entries[0].values && back->bindings.size() == 1 && back->bindings[0].from == 0.9f
         && back->bindings[0].source == Binding::Source::midiCc && back->bindings[0].target == Binding::Target::level && ! back->bindings[0].latching);
    yes ("numbers read well", text.find ("\"mix\": 0.1,") != std::string::npos);
    {
        Host h; h.engine.load (*back); h.engine.setRow (2, row (RowSource::guitarStereo, RowSink::main)); h.input = sine (100.0); h.settle(); h.run (4800);
        yes ("unknown effect: no effect object, kept in the state", h.engine.effectFor (41) == nullptr && h.engine.state().blocks[0].values == b.values == false && h.engine.state().blocks[0].effectId == "from.the.future");
        between ("unknown effect: the signal passes, error", h.error (0, 0, 1.0), 0.0, 0.0);
        h.engine.moveBlock (41, { 2, 3 }); h.engine.undo();
        const auto again = rigFromJson (toJson (h.engine.state()), error);
        yes ("unknown effect: saved again without a loss", again && again->blocks[0].values == r.blocks[0].values && again->blocks[0].resource == r.blocks[0].resource && again->blocks[0].id == 41 && again->scenes[1].entries[0].values == r.scenes[1].entries[0].values);
        yes ("values beyond the known parameters are kept", again->blocks[1].values.size() == 3 && again->blocks[1].values[2] == 99.0f);
    }

    const std::pair<const char*, const char*> bad[] {
        { "", "damaged" }, { "{", "damaged" }, { "[1,2]", "not an object" }, { "{}", "format" }, { R"({"format":0})", "format" }, { R"({"format":"1"})", "whole number" },
        { R"({"format":1,"blocks":5})", "list" }, { R"({"format":1,"blocks":[{"id":1,"effect":"gain","row":9}]})", "Block 1" },
        { R"({"format":1,"blocks":[{"id":1,"effect":"gain"},{"id":2,"effect":"gain"}]})", "Block 2" }, { R"({"format":1,"blocks":[{"id":-4,"effect":"gain"}]})", "range" },
        { R"({"format":1,"blocks":[{"id":1,"effect":"gain","values":["a"]}]})", "values" }, { R"({"format":1,"rows":[{"source":"banjo"}]})", "banjo" },
        { R"({"format":1,"links":[{"boundary":25}]})", "Link 1" }, { R"({"format":1,"name":3})", "name" }, { R"({"format":1,"bpm":"fast"})", "bpm" } };
    bool allRefused = true;
    for (const auto& [t, word] : bad)
        if (rigFromJson (t, error) || error.find (word) == std::string::npos) { allRefused = false; std::printf ("      accepted or unclear: %s -> %s\n", t, error.c_str()); }
    yes ("fifteen broken files are refused with a reason", allRefused);
    {
        // The largest id there is has no successor. The next block must not get id 0.
        const auto big = rigFromJson (R"({"format":1,"blocks":[{"id":4294967295,"effect":"gain"},{"id":4294967294,"effect":"gain","column":1}]})", error);
        Host h; if (big) h.engine.load (*big);
        const BlockId next = h.engine.addBlock ("gain", { 1, 0 }), second = h.engine.addBlock ("gain", { 1, 1 });
        std::vector<BlockId> ids; for (const auto& x : h.engine.state().blocks) ids.push_back (x.id);
        std::sort (ids.begin(), ids.end());
        yes ("ids at the end of their range", big && next != 0 && second != 0 && ids.size() == 4 && ids[0] != 0 && std::adjacent_find (ids.begin(), ids.end()) == ids.end());
    }
    const auto newer = rigFromJson (R"({"format":7,"name":"N","holograms":true,"rows":[{"source":"theremin","sink":"main"}],"blocks":[{"id":1,"effect":"gain"},{"id":2,"effect":"x","row":17}],"bindings":[{"source":"nose"}]})", error);
    yes ("a newer format opens, with a warning", newer && newer->blocks.size() == 1 && newer->bindings.empty() && error.find ("newer") != std::string::npos);

    // Cut anywhere, a file must give an error and never a crash.
    bool safe = true;
    for (size_t n = 0; n + 1 < text.size(); n += 3) safe = safe && ! rigFromJson (text.substr (0, n), error).has_value() && ! error.empty();
    yes ("a file cut off anywhere is refused", safe);

    // Damaged in the middle it may still be a preset, but then a playable one.
    int opened = 0; bool playable = true;
    {
        Host h; uint32_t seed = 17; const auto dice = [&seed] (int n) { seed = seed * 1664525u + 1013904223u; return (int) (seed >> 16) % n; };
        for (int i = 0; i < 4000; ++i)
        {
            std::string t = text;
            for (int k = dice (3) + 1; k > 0; --k) t[(size_t) dice ((int) t.size())] = "0123456789-+.eE\"[]{},:ntf x\\\n\x80"[dice (30)];
            if (const auto rig = rigFromJson (t, error)) { if (++opened % 20 == 0) { h.engine.load (*rig); h.input = sine (100.0, 0.01); h.run (64); playable = playable && std::isfinite (h.out[0].back()); h.engine.collectGarbage(); } }
            else playable = playable && ! error.empty();
        }
    }
    std::printf ("      4000 damaged files, %d of them still opened\n", opened);
    yes ("damaged files are refused or playable", playable && opened > 0 && opened < 4000);

    // A state that no user could make still has to be safe to play.
    RigState wild; wild.bpm = std::nan (""); wild.activeScene = 99; wild.rows[0] = { RowSource::guitarStereo, RowSink::main, std::nanf (""), 1.0e9f, 77.0f, false, false };
    for (int i = 0; i < 4; ++i) { BlockState x; x.id = i < 2 ? 5u : 0u; x.effectId = "gain"; x.cell = { i == 3 ? 40 : 0, i }; x.values = { std::nanf ("") }; x.mix = std::nanf (""); wild.blocks.push_back (x); }
    wild.links.push_back (link (99, 0, 0)); wild.links.push_back (link (2, 0, 1, 1.0e20f)); wild.links.push_back (link (2, 0, 1));
    Host h; h.engine.load (wild); h.input = sine (100.0, 0.01); h.run (4800);
    const auto& s = h.engine.state();
    yes ("a nonsensical state is put in order", s.blocks.size() == 3 && s.blocks[0].id != s.blocks[1].id && s.links.size() == 1 && s.bpm == 120.0 && std::isfinite (peak (h.out[0])) && s.blocks[0].values.size() == 2);
}

void faults()
{
    title ("broken effects");
    for (int mode : { 0, 1 })
    {
        Host h; h.wire (0).wire (1); GlobalSettings g; g.limiter = false; h.engine.setGlobals (g);
        const BlockId id = h.engine.addBlock ("bomb", { 0, 2 }); h.engine.setParameter (id, 0, (float) mode);
        h.input = sine (100.0, 0.25); h.settle(); h.run (4800);
        between ("a good block plays, error", h.error (0, 0, 2.0), 0.0, 1.0e-7);
        const int counted = h.engine.meters().overloads;
        const Input tone = h.input; const int64_t boom = h.now + 1000;
        h.input = [=] (int c, int64_t i) { return i == boom ? 0.95f : tone (c, i); };
        h.forget(); h.run (6000);
        bool finite = true; for (float x : h.out[0]) finite = finite && std::isfinite (x);
        yes (mode == 0 ? "NaN never reaches the output" : "runaway: output stays finite", finite);
        between ("largest output", peak (h.out[0]), 0.4, 101.0);
        between ("counted", h.engine.meters().overloads - counted, 1, 100);
        between ("the block is muted, the other row plays on: level", peak (h.out[0], 2000), 0.2499, 0.2501);
        h.input = tone; h.run (24000); h.forget(); h.run (4800);
        between ("it comes back once the cause is gone, error", h.error (0, 0, 2.0), 0.0, 1.0e-6);
    }
    {
        Host h (4096);      // long blocks: a busy computer must not add overloads of its own
        h.wire(); h.engine.addBlock ("bomb", { 0, 0 }); h.engine.addBlock ("echo", { 0, 1 });
        h.input = [] (int, int64_t) { return 0.95f; }; h.run (48000 * 20);
        between ("a block that always fails: tries in 20 s", h.engine.meters().overloads, 6, 6);
        between ("then it stays silent", peak (h.out[0], 48000 * 18), 0.0, 1.0e-3);
        h.forget(); h.input = sine (100.0, 0.2); h.engine.setMix (h.engine.state().blocks[0].id, 0.99f); h.run (48000);
        between ("until a setting changes: level", peak (h.out[0], 24000), 0.05, 0.4);
    }
    {
        Host h; h.wire(); h.input = [] (int, int64_t i) { return i % 7 == 0 ? std::numeric_limits<float>::infinity() : 0.1f; };
        h.engine.addBlock ("echo", { 0, 0 }); h.run (4800); h.input = sine (100.0, 0.1); h.engine.removeBlock (h.engine.state().blocks[0].id); h.settle(); h.run (4800);
        between ("broken input does no lasting harm, error", h.error (0, 0, 1.0), 0.0, 1.0e-7);
    }
}

void blockSizes()
{
    title ("block sizes");
    const auto render = [] (std::function<int()> sizes)
    {
        Host h (512); h.wire (0).wire (1).wire (2, RowSink::none); h.sizes = std::move (sizes);
        h.engine.setParameter (h.engine.addBlock ("gain", { 0, 1 }), 0, 0.7f);
        h.engine.addBlock ("echo", { 0, 4 }); h.engine.addBlock ("late64", { 1, 3 });
        const BlockId m = h.engine.addBlock ("late1000", { 2, 1 }); h.engine.setMix (m, 0.3f);
        h.engine.setLink (link (6, 2, 0, -5.0f, Band::low, 700.0f)); h.engine.setLink (link (7, 0, 1, -9.0f, Band::high, 1500.0f));
        GlobalSettings g; g.mainEq[1] = { true, 800.0f, 1.0f, 5.0f }; g.outputGainDb = 9.0f; h.engine.setGlobals (g);
        h.engine.prepare (kFs, 512);
        h.input = [] (int c, int64_t i) { return 0.4f * (float) std::sin (0.013 * (double) i * (c + 1)) + 0.2f * (float) std::sin (0.31 * (double) i); };
        h.run (24000);
        return h.out;
    };
    const auto whole = render ([] { return 512; });
    uint32_t seed = 5;
    const std::pair<const char*, std::function<int()>> kinds[] { { "blocks of 1", [] { return 1; } }, { "blocks of 7", [] { return 7; } }, { "blocks of 333", [] { return 333; } },
        { "blocks of 1 to 512 at random", [&seed] { seed = seed * 1664525u + 1013904223u; return (int) (seed >> 16) % 512 + 1; } } };
    for (const auto& [name, sizes] : kinds)
    {
        const auto other = render (sizes);
        double worst = 0.0;
        for (size_t c = 0; c < 4; ++c) for (size_t i = 0; i < whole[c].size(); ++i) worst = std::max (worst, (double) std::abs (whole[c][i] - other[c][i]));
        char text[96]; std::snprintf (text, sizeof text, "%s against 512, largest difference", name);
        between (text, worst, 0.0, 0.0);
    }
    {
        // More than announced, on the same buffers for input and output.
        Host h (64); h.wire(); h.settle();
        std::vector<float> l (1000), r (1000); for (size_t i = 0; i < l.size(); ++i) { l[i] = (float) i * 1.0e-4f; r[i] = -l[i]; }
        float* io[2] { l.data(), r.data() };
        AudioIO a; a.inputs = io; a.numInputs = 2; a.outputs = io; a.numOutputs = 2; a.numSamples = 1000; h.engine.process (a);
        double worst = 0.0; for (size_t i = 0; i < l.size(); ++i) worst = std::max ({ worst, std::abs (l[i] - (double) i * 1.0e-4), std::abs (r[i] + (double) i * 1.0e-4) });
        between ("1000 samples in place with a block size of 64, error", worst, 0.0, 1.0e-7);
    }
    {
        Engine e (registry);
        std::vector<float> x (480, 0.25f), l (480, 9.0f), r (480, 9.0f);
        const float* in[1] { x.data() }; float* out[2] { l.data(), r.data() };
        AudioIO io; io.inputs = in; io.numInputs = 1; io.outputs = out; io.numOutputs = 2; io.numSamples = 480;
        e.process (io);
        between ("before prepare() there is silence", peak (l) + peak (r), 0.0, 0.0);
        RigState rig; rig.rows[0] = row (RowSource::guitarStereo, RowSink::main);
        { BlockState b; b.id = 3; b.effectId = "probe"; rig.blocks.push_back (b); }
        e.load (rig); e.prepare (kFs, 480); e.process (io);
        yes ("a rig loaded before prepare() plays at once", l.front() == 0.25f && l.back() == 0.25f);
        yes ("a mono input feeds both sides", r == l);
        std::vector<float> one (480, 9.0f); float* mono[1] { one.data() };
        io.outputs = mono; io.numOutputs = 1; e.process (io); yes ("a mono output gets both sides", one.back() == 0.25f);
        io.useHostTempo = true; io.host.bpm = 60.0; io.host.ppq = 17.0; io.host.playing = true; e.process (io);
        yes ("the host's tempo and position", Probe::bpm == 60.0 && Probe::ppq == 17.0);
        e.prepare (kFs, 48); e.process (io);
        between ("position in the last tenth of a longer block", Probe::ppq, 17.0 + 432.0 / kFs - 1.0e-9, 17.0 + 432.0 / kFs + 1.0e-9);
        io.host.playing = false; e.process (io); yes ("a stopped host stands still", Probe::ppq == 17.0);
        io.numInputs = 0; io.inputs = nullptr; e.process (io); between ("no input at all", peak (one), 0.0, 0.0);
    }
    {
        Host h (512); h.wire(); const BlockId id = h.engine.addBlock ("probe", { 0, 0 }); h.settle(); Probe::largest = 0;
        for (int i = 0; i < 50; ++i) { h.engine.setParameter (id, 0, (float) (100 * i + 20)); h.run (512); }
        between ("an effect never gets more than maxBlock", Probe::largest, 1, 512);
    }
}

void master()
{
    title ("master section");
    Host h; h.wire (0, RowSink::both); GlobalSettings g; g.outputGainDb = 24.0f; h.engine.setGlobals (g); h.input = sine (41.2, 0.9); h.settle(); h.run (48000);
    between ("limiter: peak at 24 dB too much", peak (h.out[0]), 0.90, 0.9661);
    between ("limiter: the send is not touched", peak (h.out[2]), 0.899, 0.901);
    h.engine.setGlobals ({}); h.input = sine (41.2, 0.2); h.settle(); h.run (96000); h.forget(); h.run (4800);
    between ("limiter: bit-exact again after it has worked", h.error (0, 0, 1.0), 0.0, 0.0);
    h.input = sine (41.2, 0.9); g.limiter = false; h.engine.setGlobals (g); h.settle(); h.run (48000); h.forget(); h.run (4800);
    between ("without it, dB above full scale", dsp::gainToDb (peak (h.out[0])), 23.0, 23.1);

    g = {}; g.limiter = false; g.mainEq = { { { true, 120.0f, 0.707f, 4.0f }, { true, 400.0f, 1.0f, -6.0f }, { false, 900.0f, 1.0f, 12.0f }, { true, 3000.0f, 2.0f, 5.0f }, { true, 6000.0f, 0.707f, -3.0f } } };
    h.engine.setGlobals (g);
    dsp::Biquad f[4]; f[0].lowShelf (kFs, 120, 0.707, 4); f[1].peak (kFs, 400, 1, -6); f[2].peak (kFs, 3000, 2, 5); f[3].highShelf (kFs, 6000, 0.707, -3);
    double worst = 0.0;
    for (double hz : { 40.0, 120.0, 400.0, 900.0, 3000.0, 6000.0, 15000.0 })
    {
        h.input = sine (hz, 0.2); h.settle(); h.run (24000);
        double expected = 0.0; for (auto& x : f) expected += dsp::gainToDb (x.magnitude (kFs, hz));
        worst = std::max (worst, std::abs (dsp::gainToDb (toneLevel (h.out[0], hz, 0) / 0.2) - expected));
    }
    between ("equaliser against its formula, largest deviation, dB", worst, 0.0, 0.01);
    h.input = sine (100.0, 0.2); h.settle(); h.run (1000); g.mainEq[0].on = false; h.engine.setGlobals (g); h.run (5000); g.mainEq[1].hz = 200.0f; h.engine.setGlobals (g); h.run (5000);
    between ("equaliser moved while playing: click", click (h.out[0]), 0.0, kNoClick);
    h.forget(); g.mainEq = {}; h.engine.setGlobals (g); h.run (20000);
    between ("equaliser reset while playing: click", click (h.out[0]), 0.0, kNoClick); between ("equaliser reset while playing: peak", peak (h.out[0]), 0.19, 0.5);
    h.settle(); h.run (60000); h.forget(); h.run (4800);
    between ("all bands off: bit-exact again", h.error (0, 0, 1.0), 0.0, 0.0);

    Host m; m.wire(); m.input = [] (int c, int64_t i) { return c == 0 ? sine (1000.0, 0.5) (0, i) : 0.0f; };
    m.engine.setParameter (m.engine.addBlock ("gain", { 0, 4 }), 0, 0.5f); m.settle(); m.run (24000);
    const Meters& meters = m.engine.meters();
    between ("meter: input", meters.input[0], 0.49, 0.5001);
    between ("meter: in front of the block", meters.grid[0][4], 0.49, 0.5001);
    between ("meter: behind it", meters.grid[0][5], 0.245, 0.2501);
    between ("meter: output", meters.output[0], 0.245, 0.2501);
    between ("meter: a row that is not used", meters.grid[3][5], 0.0, 0.0);
    between ("meter: cpu", meters.cpu, 1.0e-6, 0.9);
    m.input = silence(); m.run (48000); between ("meter: a second later", meters.output[0], 0.0, 0.01);
}

// A list of pedals beside the rig: only jobs for the stage, in every rig, and after what the rig itself has for them.
void playersPedals()
{
    title ("the pedals of the player");
    Host h; h.wire(); Engine& e = h.engine; const BlockId a = e.addBlock ("gain", { 0, 0 }); using S = Binding::Source; using T = Binding::Target; int came = 0; e.onPreset ([&] (int way) { came += way == 1 ? 1 : -1; });
    const auto job = [] (int cc, T target, int param = 0, BlockId block = 0, bool latching = true) { Binding b; b.source = S::midiCc; b.sourceIndex = cc; b.target = target; b.param = param; b.block = block; b.latching = latching; return b; };
    const auto send = [&] (int cc, float to) { e.moveControl (S::midiCc, cc, to, 1); }; const auto press = [&] (int cc) { send (cc, 1.0f); send (cc, 0.0f); }; const int reverse = (Looper::kTracks + 1) * (int) Looper::Action::reverseSolo;
    const auto stamp = e.revision(); e.setPedals ({ job (64, T::scene, 1), job (65, T::preset, 1), job (66, T::preset, 0), job (67, T::enabled, 0, a), job (68, T::looper, reverse, 0, false) }); yes ("only jobs for the stage, and the rig does not change", e.pedals().size() == 4 && e.revision() == stamp && e.state().bindings.empty());
    std::string why; const auto back = pedalsFromJson (pedalsToJson (e.pedals()), why); bool same = back && back->size() == 4; for (size_t i = 0; same && i < 4; ++i) same = sameJob ((*back)[i], e.pedals()[i]) && (*back)[i].latching == e.pedals()[i].latching; yes ("written and read back", same); yes ("  what is damaged is refused", ! pedalsFromJson ("{ \"format\": 1 }", why) && ! pedalsFromJson ("[", why) && ! pedalsFromJson ("", why) && ! why.empty()); const auto newer = pedalsFromJson (R"({"format":2,"pedals":[{"source":"midiCc","sourceIndex":5,"target":"tuner"},{"source":"midiCc","target":"lights"}]})", why); yes ("  what only a newer version knows is left out", newer && newer->size() == 1);
    press (64); press (65); press (65); press (66); yes ("scene, next and previous", e.state().activeScene == 1 && came == 1);
    e.load (RigState()); press (64); press (65); yes ("another rig: they still work", e.state().activeScene == 1 && came == 2 && e.pedals().size() == 4); e.recallScene (0); e.setBinding (job (64, T::scene, 5)); press (64); yes ("a job in the rig comes first, and is the only one", e.state().activeScene == 5); e.undo(); e.recallScene (0); press (64); yes ("  without it the player's again", e.state().activeScene == 1);
    send (68, 1.0f); const bool held = e.looper().settings().reverseSolo; { RigState r; r.bindings = { job (68, T::scene, 7) }; e.load (r); } send (68, 0.0f); yes ("held down while the rig changes: let go, it ends", ! e.looper().settings().reverseSolo && held && e.state().activeScene == 0); press (68); yes ("  and then the pedal does what the new rig wants", e.state().activeScene == 7);
}

void controls()
{
    title ("knobs, switches and pedals");
    Host h; h.wire(); Engine& e = h.engine;
    const BlockId a = e.addBlock ("gain", { 0, 0 }), p = e.addBlock ("probe", { 0, 1 });
    const auto value = [&] (size_t block, size_t i) { return e.state().blocks[block].values[i]; };
    const auto bind = [&] (Binding::Source source, int index, Binding::Target target, BlockId block, int param, float from = 0.0f, float to = 1.0f, bool latching = true, int channel = 0)
    { Binding b; b.source = source; b.sourceIndex = index; b.target = target; b.block = block; b.param = param; b.from = from; b.to = to; b.latching = latching; b.midiChannel = channel; e.setBinding (b); };
    using S = Binding::Source; using T = Binding::Target;

    bind (S::knob, 0, T::parameter, a, 0, 0.0f, 0.5f); bind (S::knob, 0, T::parameter, p, 0); bind (S::knob, 0, T::mix, a, 0, 1.0f, 0.0f);
    const uint64_t before = e.revision();
    for (int i = 0; i <= 20; ++i) e.moveControl (S::knob, 0, 0.05f * (float) i * 0.5f);
    between ("one knob, first target", value (0, 0), 0.99999, 1.00001);
    between ("second target, along its curve", value (1, 0), 20 + 19980 * std::pow (0.5, 1 / 0.3) - 0.1, 20 + 19980 * std::pow (0.5, 1 / 0.3) + 0.1);
    between ("third target, reversed", e.state().blocks[0].mix, 0.49999, 0.50001);
    e.undo(); yes ("the whole turn is one undo step", value (0, 0) == 1.0f && value (1, 0) == 1000.0f && e.state().blocks[0].mix == 1.0f && e.revision() > before);

    bind (S::footswitch, 1, T::enabled, a, 0);
    e.moveControl (S::footswitch, 1, 1.0f); const bool off = ! e.state().blocks[0].enabled; e.moveControl (S::footswitch, 1, 0.0f); const bool stays = ! e.state().blocks[0].enabled;
    e.moveControl (S::footswitch, 1, 1.0f); yes ("latching switch", off && stays && e.state().blocks[0].enabled); e.moveControl (S::footswitch, 1, 0.0f);
    bind (S::footswitch, 2, T::enabled, a, 0, 1.0f, 0.0f, false);
    e.moveControl (S::footswitch, 2, 1.0f); const bool held = ! e.state().blocks[0].enabled; e.moveControl (S::footswitch, 2, 0.0f);
    yes ("momentary switch", held && e.state().blocks[0].enabled);
    bind (S::footswitch, 0, T::parameter, a, 0, 0.1f, 0.75f);
    e.moveControl (S::footswitch, 0, 1.0f); const float up = value (0, 0); e.moveControl (S::footswitch, 0, 0.0f); e.moveControl (S::footswitch, 0, 1.0f); e.moveControl (S::footswitch, 0, 0.0f);
    between ("latching switch between two values, first press", up, 2.9999, 3.0001); between ("second press", value (0, 0), 0.3999, 0.4001);

    bind (S::expression, 0, T::level, a, 0);
    e.moveControl (S::expression, 0, 0.5f); between ("volume pedal in the middle, dB", e.state().blocks[0].levelDb, -0.05, 0.0);
    e.moveControl (S::expression, 0, 0.0f); h.input = sine (100.0); h.settle(); h.run (2000); between ("volume pedal at the heel is silence", peak (h.out[0]), 0.0, 0.0);
    e.moveControl (S::expression, 0, 0.501187f);
    e.undo(); yes ("a pedal is not an undo step", e.state().bindings.size() == 6);
    e.redo();

    bind (S::midiCc, 11, T::parameter, a, 0, 0.0f, 1.0f, true, 5);
    e.moveControl (S::midiCc, 11, 1.0f, 4); const float ignored = value (0, 0); e.moveControl (S::midiCc, 11, 0.25f, 5);
    yes ("MIDI listens to its channel only", ignored != 4.0f && std::abs (value (0, 0) - 1.0f) < 1.0e-6f);

    e.setParameter (a, 0, 0.5f); e.storeScene (0); e.setParameter (a, 0, 2.0f); e.storeScene (1);
    bind (S::footswitch, 0, T::scene, 0, 0, 0.0f, 1.0f, false); e.removeBindings (S::footswitch, 0); bind (S::footswitch, 0, T::scene, 0, 0, 0.0f, 1.0f, false);
    e.moveControl (S::footswitch, 0, 1.0f); const bool there = value (0, 0) == 0.5f; e.moveControl (S::footswitch, 0, 0.0f);
    yes ("momentary scene", there && value (0, 0) == 2.0f && e.state().activeScene == 1);

    bind (S::macro, 3, T::tuner, 0, 0, 0.0f, 1.0f, false); bind (S::macro, 4, T::drums, 0, (int) DrumCommand::start);
    e.moveControl (S::macro, 3, 1.0f); h.settle(); h.run (500); between ("tuner by switch mutes", peak (h.out[0]), 0.0, 0.0); e.moveControl (S::macro, 3, 0.0f);
    e.moveControl (S::macro, 4, 1.0f); h.run (512); yes ("drums by switch", e.drums().status().running); e.drums().stop();

    for (int i = 0; i < 5; ++i) e.tapTempo (10.0 + 0.4 * i);
    between ("tapped tempo", e.state().bpm, 149.99, 150.01);
    e.tapTempo (20.0); e.tapTempo (21.0); between ("a new count after a pause", e.state().bpm, 59.99, 60.01);
    e.tapTempo (30.0); e.tapTempo (30.156); between ("a double click is no tempo", e.state().bpm, 59.99, 60.01); e.tapTempo (40.0); e.tapTempo (40.25); between ("nor are two quick ones", e.state().bpm, 59.99, 60.01); e.tapTempo (40.5); between ("three that agree are", e.state().bpm, 239.9, 240.1);
}

void looperAndDrums()
{
    title ("looper and drums");
    for (const auto where : { Looper::Position::beforeGrid, Looper::Position::afterGrid })
    {
        Host h; h.wire(); h.engine.setParameter (h.engine.addBlock ("gain", { 0, 0 }), 0, 0.25f);
        auto s = h.engine.looper().settings(); s.position = where; s.follow = Looper::Follow::off; h.engine.looper().setSettings (s);
        h.input = sine (100.0, 0.4); h.settle();
        h.engine.looper().perform (Looper::Action::record); h.run (48000); h.engine.looper().perform (Looper::Action::play); h.run (4800);
        h.input = silence(); h.run (4800); h.forget(); h.run (24000);
        // Recorded in front of the grid it is played through the block once; recorded
        // behind it, it already has the block's gain and keeps it.
        between (where == Looper::Position::beforeGrid ? "loop in front of the grid, level" : "loop behind the grid, level", peak (h.out[0]), 0.0985, 0.1015);
        h.engine.setParameter (h.engine.state().blocks[0].id, 0, 0.5f); h.settle(); h.run (24000);
        const double expected = where == Looper::Position::beforeGrid ? 0.2 : 0.1;
        between ("after doubling the block's gain", peak (h.out[0]), expected * 0.985, expected * 1.015);
        s.position = where == Looper::Position::beforeGrid ? Looper::Position::afterGrid : Looper::Position::beforeGrid;
        h.run (333); h.engine.looper().setSettings (s); h.run (9600);
        between ("moved to the other place while it plays: click", click (h.out[0]), 0.0, 0.01);
    }
    Host h; h.wire(); h.settle(); h.engine.drums().start(); h.run (48000);
    between ("drums reach the main output", peak (h.out[0]), 0.01, 1.0);
    between ("but not the send", peak (h.out[2]), 0.0, 0.0);
}

void trails()
{
    title ("trails");
    std::string error;
    Host h; h.wire(); const BlockId id = h.engine.addBlock ("delay.echo", { 0, 3 });
    const auto trailsOf = [&] { return h.engine.state().blocks[0].trails; };
    yes ("delays start out with trails", trailsOf());
    h.settle(); h.input = impulse (h.now, 0.5f); h.run (1024);
    h.engine.setEnabled (id, false); h.run (2976); h.input = impulse (h.now + 2000, 0.4f); h.run (12000);
    const auto& x = h.out[0];
    between ("first repeat after switching off", peak (x, 4700, 4900), 0.249, 0.251);
    between ("second repeat", peak (x, 9500, 9700), 0.1245, 0.1255);
    between ("a new note passes dry", peak (x, 5900, 6100), (double) 0.4f, (double) 0.4f);
    between ("and is not repeated", peak (x, 10700, 10900), 0.0, 1.0e-6);
    h.input = sine (100.0, 0.2); h.run (48000 * 9);     // quiet enough to stay below the limiter
    h.forget(); h.run (4800);
    between ("rung out: exactly the dry signal, error", h.error (0, 0, 1.0), 0.0, 0.0);

    // 100 Hz fits the echo 10 times, so the repeats add up to a full steady tone.
    double worst = 0.0;
    h.engine.setEnabled (id, true); h.run (48000); h.forget();
    for (const int pause : { 9600, 300, 200, 4800, 100, 9600 }) { h.engine.setEnabled (id, ! h.engine.state().blocks[0].enabled); h.run (pause); worst = std::max (worst, click (h.out[0])); }
    between ("switching on and off in quick turns: click", worst, 0.0, kNoClick);
    h.engine.setEnabled (id, true); h.run (24000); h.engine.setEnabled (id, false); h.run (1200); h.forget();
    h.engine.setTrails (id, false); h.run (4800);
    between ("trails taken away while they sound: click", click (h.out[0]), 0.0, kNoClick);
    h.forget(); h.run (4800);
    between ("and only the dry signal is left, error", h.error (0, 0, 1.0), 0.0, 0.0);
    yes ("not trailing any more", ! trailsOf());
    h.engine.undo(); yes ("undo brings them back", trailsOf()); h.engine.redo();
    const auto back = rigFromJson (toJson (h.engine.state()), error);
    yes ("saved: off stays off", back && ! back->blocks[0].trails);
    const auto old = rigFromJson (R"({"format":1,"blocks":[{"id":1,"effect":"reverb.x"},{"id":2,"effect":"gain","column":1}]})", error);
    yes ("a preset from before: on for a reverb, off for others", old && old->blocks[0].trails && ! old->blocks[1].trails);

    // A new latency in front of the tail must not double or drop the dry signal.
    Host late; late.wire(); const BlockId slow = late.engine.addBlock ("late1000", { 0, 0 }); late.engine.setTrails (slow, true);
    late.input = sine (100.0); late.settle(); late.engine.setEnabled (slow, false); late.run (9600);
    between ("a late effect hands over without a gap, error", late.error (0, 0, 1.0, 1000), 0.0, 0.002);
}

void sidechain()
{
    title ("side chain");
    std::string error;
    Host h; h.wire();
    RowState mic = row (RowSource::mic, RowSink::none); h.engine.setRow (1, mic);
    h.input = [] (int c, int64_t i) { return (float) ((c == 2 ? 0.4 : 0.5) * std::sin (2.0 * kPi * (c == 2 ? 300.0 : 100.0) * (double) i / kFs)); };
    h.engine.addBlock ("late64", { 0, 0 });
    h.engine.setParameter (h.engine.addBlock ("gain", { 1, 1 }), 0, 0.5f);
    h.engine.setParameter (h.engine.addBlock ("gain", { 1, 2 }), 0, 0.0f);
    const BlockId id = h.engine.addBlock ("key", { 0, 2 });
    h.settle(); h.run (4800);
    between ("nothing routed: the effect sees no side chain", peak (h.out[0]), 0.0, 0.0);
    h.engine.setSidechain (id, 1); h.settle(); h.run (4800);
    double wrong = 0.0;
    for (size_t i = 0; i < h.out[0].size(); ++i) wrong = std::max (wrong, std::abs ((double) h.out[0][i] - 0.5 * h.input (2, h.start + (int64_t) i - 64)));
    between ("the other row in front of the column, in time, error", wrong, 0.0, 1.0e-6);
    h.forget(); h.engine.setSidechain (id, 0); h.run (4800);
    between ("to another row: click", click (h.out[0]), 0.0, 0.01);
    h.settle(); h.run (4800);
    between ("its own row, error", h.error (0, 0, 1.0, 64), 0.0, 1.0e-6);
    yes ("a row that does not exist means none", (h.engine.setSidechain (id, 17), h.engine.state().blocks.back().sidechainRow == -1));
    h.engine.undo();
    const auto back = rigFromJson (toJson (h.engine.state()), error);
    yes ("saved, also after undo", back && back->blocks.back().sidechainRow == 0 && back->blocks.front().sidechainRow == -1);
    h.engine.load (*back); h.settle(); h.run (4800);
    between ("loaded and playing, error", h.error (0, 0, 1.0, 64), 0.0, 1.0e-6);
}

void looperMemory()
{
    title ("looper memory");
    Host h; h.wire(); h.input = sine (100.0, 0.4); h.settle();
    Looper& looper = h.engine.looper();
    yes ("none is taken by a new engine", ! looper.hasMemory());
    between ("but the room is known, seconds", looper.freeSeconds(), 1440, 1440);
    looper.perform (Looper::Action::stopAll); looper.perform (Looper::Action::play); looper.perform (Looper::Action::mute); looper.perform (Looper::Action::mute);
    h.run (480); h.engine.prepare (kFs, 64); h.run (480);
    yes ("nor by commands that need none, nor by a second prepare()", ! looper.hasMemory());
    looper.perform (Looper::Action::record); h.run (24000); looper.perform (Looper::Action::play); h.run (4800);
    yes ("the first recording takes it and works", looper.hasMemory() && looper.status (0).state == Looper::State::playing && looper.status (0).length > 20000);
}

void savedDrums()
{
    title ("drums as JSON");
    std::string error;
    Host a, b;
    DrumMachine& d = a.engine.drums(); DrumMachine& e = b.engine.drums();
    const int own = d.addPattern (DrumPattern::blank());
    d.setStep (own, 0, 1, 4, { 99, 50, 2, -10 }); d.setStep (3, 0, 0, 5, { 77, 100, 1, 0 }); d.selectPattern (own); d.setVariation (2); d.selectKit (1);
    d.set (DrumParam::level, -9.5f); d.set (DrumParam::room, 0.3f * DrumMachine::spec (DrumParam::room).max); d.set (kSnare, DrumVoiceParam::level, -4.0f); d.setMute (2, true); d.setCountIn (1); d.setSong ({ { 3, 1, 8, true }, { own, 0, 2, false } });
    e.addPattern (DrumPattern::blank()); e.addPattern (DrumPattern::blank()); e.setStep (5, 0, 0, 5, { 11, 100, 1, 0 }); const DrumPattern factory5 = d.pattern (5);
    const std::string text = a.engine.drumsToJson();
    yes ("is read", b.engine.drumsFromJson (text, error) && error.empty());
    yes ("kit, pattern and variation", e.selectedKit() == 1 && e.selectedPattern() == own && e.variation() == 2);
    yes ("an edited factory pattern, and one that was not edited", e.pattern (3) == d.pattern (3) && e.pattern (5) == factory5);
    yes ("own patterns replace the ones before", e.numPatterns() == d.numPatterns() && e.pattern (own) == d.pattern (own));
    yes ("levels, mutes, count-in, song", e.get (DrumParam::level) == -9.5f && e.get (DrumParam::room) == d.get (DrumParam::room) && e.get (kSnare, DrumVoiceParam::level) == -4.0f && e.muted (2) && ! e.muted (3) && e.countIn() == 1 && e.song() == d.song());
    yes ("the same text again", b.engine.drumsToJson() == text);
    std::printf ("      %d characters\n", (int) text.size());
    int refused = 0;
    for (const char* bad : { "", "{", "[]", "{}", R"({"drums":1,"patterns":[7]})", R"({"drums":1,"patterns":["section A grid=4 bars=1\nkick Q"]})" }) { if (! b.engine.drumsFromJson (bad, error) && ! error.empty()) ++refused; else std::printf ("      accepted: %s\n", bad); }
    between ("broken texts refused with a reason", refused, 6, 6);
    yes ("and nothing changed by them", b.engine.drumsToJson() == text);
}

void tuning()
{
    title ("tuner");
    const auto cents = [] (double got, double wanted) { return 1200.0 * std::log2 (got / wanted); };
    // Partials as a pickup hears them: the fundamental is not always the strongest.
    struct Wave { const char* name; std::array<double, 6> partials; };
    const Wave waves[] { { "pure tone", { 1, 0, 0, 0, 0, 0 } }, { "plucked", { 1, 0.7, 0.5, 0.35, 0.2, 0.1 } }, { "weak fundamental", { 0.12, 1, 0.6, 0.4, 0.3, 0.2 } } };
    const auto tone = [] (const Wave& w, double hz, double fs, int64_t i) { double v = 0; for (size_t k = 0; k < 6; ++k) if (hz * (double) (k + 1) < 0.45 * fs) v += w.partials[k] * std::sin (2 * kPi * hz * (double) (k + 1) * (double) i / fs + (double) k * 1.3); return 0.1 * v; };
    double slowest = 0.0;
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const Wave& w : waves)
        {
            Tuner t; t.prepare (fs);
            double worst = 0.0; int missed = 0;
            dsp::Noise noise (3);
            const int n = (int) (t.windowSeconds() * fs) + 64;
            std::vector<float> l ((size_t) n), r ((size_t) n);
            for (double hz = 27.5; hz <= 1300.0; hz *= 1.0397)      // no whole semitones, and none in tune
            {
                for (int i = 0; i < n; ++i) { l[(size_t) i] = (float) (tone (w, hz, fs, i) + 1.0e-4 * noise.next()); r[(size_t) i] = 0.0f; }
                t.restart(); t.push (l.data(), r.data(), n);
                const auto began = std::chrono::steady_clock::now();
                const TunerReading got = t.analyse (440.0);
                slowest = std::max (slowest, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - began).count());
                if (! got.valid) { ++missed; continue; }
                worst = std::max (worst, std::abs (cents (got.hz, hz)));
                const double note = 69 + 12 * std::log2 (hz / 440.0);
                worst = std::max (worst, std::abs (got.midiNote + got.cents / 100.0 - note) * 100.0);
            }
            char text[96]; std::snprintf (text, sizeof text, "%s at %.0f Hz: worst error, 27.5 Hz to 1.3 kHz, cents", w.name, fs);
            between (text, missed == 0 ? worst : 999.0, 0.0, 0.5);
        }
    between ("longest analysis, ms (not on the audio thread)", slowest, 0.0, 50.0);
    {
        Tuner t; t.prepare (kFs); double worst = 0.0; dsp::Noise noise (9);
        std::vector<float> l (16000), r (16000, 0.0f);
        for (double hz : { 30.87, 41.2, 82.41, 110.0, 196.0, 329.63, 987.77 })
        {
            // 30 dB of hiss, mains hum, and a note that fades.
            for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (std::exp (-(double) i / 24000.0) * tone (waves[1], hz, kFs, (int64_t) i) + 0.003 * noise.next() + 0.001 * std::sin (2 * kPi * 60.0 * (double) i / kFs));
            t.restart(); t.push (l.data(), r.data(), (int) l.size());
            const auto got = t.analyse (440.0);
            worst = std::max (worst, got.valid ? std::abs (cents (got.hz, hz)) : 999.0);
        }
        between ("fading note with hiss and hum: worst error, cents", worst, 0.0, 2.0);
        worst = 0.0;
        for (double hz : { 41.2, 82.41, 110.0, 196.0 })
        {
            // Stiff strings: every partial is a little sharp. The first one counts.
            for (size_t i = 0; i < l.size(); ++i) { double v = 0; for (int k = 1; k <= 6; ++k) v += waves[1].partials[(size_t) k - 1] * std::sin (2 * kPi * hz * k * std::sqrt ((1 + 6.0e-5 * k * k) / (1 + 6.0e-5)) * (double) i / kFs + k); l[i] = (float) (0.1 * v); }
            t.restart(); t.push (l.data(), r.data(), (int) l.size());
            const auto got = t.analyse (440.0);
            worst = std::max (worst, got.valid ? std::abs (cents (got.hz, hz)) : 999.0);
        }
        between ("stiff strings: distance from the first partial, cents", worst, 0.0, 1.5);
        for (auto& x : l) x = (float) (0.1 * noise.next());
        t.restart(); t.push (l.data(), r.data(), (int) l.size()); yes ("noise is not a note", ! t.analyse (440.0).valid);
        for (auto& x : l) x = 0.0f;
        t.restart(); t.push (l.data(), r.data(), (int) l.size()); yes ("silence is not a note", ! t.analyse (440.0).valid);
    }
    {
        Host h; h.wire(); GlobalSettings g; g.tunerReferenceHz = 442.0f; h.engine.setGlobals (g); h.input = sine (442.0 * std::pow (2.0, -5.0 / 12.0) * std::pow (2.0, 7.0 / 1200.0), 0.2);
        h.run (20000); h.engine.collectGarbage(); yes ("no reading while it is off", ! h.engine.tuner().valid);
        h.engine.setTunerActive (true); h.run (20000); h.engine.collectGarbage();
        const auto t = h.engine.tuner();
        yes ("through the engine: E4", t.valid && t.midiNote == 64);
        between ("7 cents sharp at a reference of 442 Hz", t.cents, 6.9, 7.1);
    }
}

// Random rigs against the plain rule of Engine.h: whatever the routing, an
// impulse must come out as one impulse, after the reported latency, with the
// level that follows from adding up all ways through the grid.
void randomRigs()
{
    title ("random rigs");
    double worstLevel = 0.0, worstRest = 0.0; int heard = 0, ways = 0;
    for (uint32_t seed = 1; seed <= 300; ++seed)
    {
        Dice dice { seed * 7919u };
        RigState rig;
        for (auto& r : rig.rows)
        {
            r = row (dice (2) ? RowSource::guitarStereo : RowSource::none, (RowSink) dice (4));
            r.inputDb = (float) -dice (12); r.outputDb = (float) -dice (12); r.pan = 0.1f * (float) (dice (21) - 10); r.mute = dice (8) == 0;
        }
        const char* ids[] { "gain", "late64", "late1000" };
        for (int i = dice (25); i > 0; --i)
        {
            BlockState b; b.id = (BlockId) i; b.effectId = ids[dice (3)]; b.cell = { dice (6), dice (11) }; b.enabled = dice (4) != 0; b.mix = 0.25f * (float) dice (5); b.levelDb = (float) -dice (6);
            if (b.effectId == "gain") b.values = { 0.1f * (float) dice (15), (float) dice (2) };
            if (std::none_of (rig.blocks.begin(), rig.blocks.end(), [&] (const BlockState& o) { return o.cell == b.cell; })) rig.blocks.push_back (b);
        }
        for (int i = dice (14); i > 0; --i)
        {
            Link l = link (dice (12), dice (6), dice (6), (float) -dice (12)); l.pan = 0.1f * (float) (dice (21) - 10); l.invert = dice (2) == 0;
            if (std::none_of (rig.links.begin(), rig.links.end(), [&] (const Link& o) { return o.boundary == l.boundary && o.fromRow == l.fromRow && o.toRow == l.toRow; })) rig.links.push_back (l);
        }
        for (int i = dice (10); i > 0; --i) rig.cuts[(size_t) dice (12)][(size_t) dice (6)] = true;

        const auto gain = [] (double db) { return std::pow (10.0, db / 20.0); };
        const auto left = [] (double pan) { return pan > 0.0 ? std::cos (0.5 * kPi * pan) : 1.0; };
        std::array<double, 6> v {};
        for (size_t r = 0; r < 6; ++r) v[r] = rig.rows[r].source == RowSource::none ? 0.0 : gain (rig.rows[r].inputDb);
        for (int c = 0; c < 12; ++c)
        {
            const auto before = v;
            for (size_t r = 0; r < 6; ++r) if (rig.cuts[(size_t) c][r]) v[r] = 0.0;
            for (const auto& l : rig.links) if (l.boundary == c) v[(size_t) l.toRow] += before[(size_t) l.fromRow] * gain (l.gainDb) * left (l.pan) * (l.invert ? -1.0 : 1.0);
            for (const auto& b : rig.blocks) if (b.cell.column == c && b.enabled)
                v[(size_t) b.cell.row] *= gain (b.levelDb) * (1.0 + b.mix * ((b.effectId == "gain" ? b.values[0] * (b.values[1] > 0.5f ? -1.0 : 1.0) : 1.0) - 1.0));
        }
        double expected = 0.0; bool main = false;
        for (size_t r = 0; r < 6; ++r) if (rig.rows[r].sink == RowSink::main || rig.rows[r].sink == RowSink::both) { main = true; if (! rig.rows[r].mute) expected += v[r] * gain (rig.rows[r].outputDb) * left (rig.rows[r].pan); }

        Host h (256); GlobalSettings g; g.limiter = false; h.engine.setGlobals (g); h.engine.load (rig); h.run (9000); h.forget();       // it listens for a moment before it is heard
        h.input = impulse (h.now + 50, 1.0f); h.run (12000);
        const size_t at = 50 + (size_t) h.engine.latencySamples();
        if (main) worstLevel = std::max (worstLevel, std::abs (h.out[0][at] - expected));
        for (size_t i = 0; i < h.out[0].size(); ++i) if (i != at) worstRest = std::max (worstRest, (double) std::abs (h.out[0][i]));
        heard += std::abs (expected) > 1.0e-6; ways += (int) rig.links.size();
    }
    std::printf ("      300 rigs, %d audible, %d links\n", heard, ways);
    between ("level of the impulse, worst error", worstLevel, 0.0, 1.0e-5);
    between ("sound at any other time", worstRest, 0.0, 1.0e-5);
}

// After any number of edits, the engine must sound exactly like one that was
// started with the final state. No fade, delay or filter may be left behind.
void randomEdits()
{
    title ("random edits against a fresh start");
    double worst = 0.0, worstClick = 0.0; int compared = 0;
    const char* ids[] { "gain", "late64", "late1000", "late", "gain" };
    for (uint32_t seed = 1; seed <= 12; ++seed)
    {
        Dice dice { seed * 104729u };
        Host h (128); Engine& e = h.engine; GlobalSettings g; g.limiter = false; g.spillover = seed % 2 == 0; e.setGlobals (g);
        h.wire(); h.input = sine (100.0, 0.05); h.settle();
        for (int round = 0; round < 8; ++round)
        {
            h.forget();
            for (int i = 0; i < 25; ++i)
            {
                const auto any = [&] { return e.state().blocks.empty() ? 0u : e.state().blocks[(size_t) dice ((int) e.state().blocks.size())].id; };
                switch (dice (19))
                {
                    case 0: case 1: case 2: { const BlockId b = e.addBlock (ids[dice (5)], { dice (6), dice (11) }); e.setParameter (b, 0, 0.25f * (float) dice (5)); } break;
                    case 3: e.removeBlock (any()); break;
                    case 4: case 5: e.moveBlock (any(), { dice (6), dice (11) }); break;
                    case 6: e.replaceBlock (any(), ids[dice (5)]); break;
                    case 7: case 8: e.setLink (link (dice (12), dice (6), dice (6), (float) -dice (12) - 6.0f, (Band) dice (3), (float) (100 + dice (3000)))); break;
                    case 9: if (! e.state().links.empty()) { const Link l = e.state().links[(size_t) dice ((int) e.state().links.size())]; e.removeLink (l.boundary, l.fromRow, l.toRow); } break;
                    case 10: e.setCut (dice (12), dice (6), dice (2) == 0); break;
                    case 11: { RowState r = row ((RowSource) dice (7), (RowSink) dice (4)); r.outputDb = (float) -dice (12); e.setRow (dice (6), r); } break;
                    case 12: { const BlockId b = any(); for (const auto& s : e.state().blocks) if (s.id == b && s.effectId == "late") { e.setParameter (b, 0, (float) (dice (5) * 60)); break; } } break;
                    case 13: e.setEnabled (any(), dice (2) == 0); e.setMix (any(), 0.25f * (float) dice (5)); break;
                    case 14: if (dice (2)) e.storeScene (dice (3)); else e.recallScene (dice (3)); break;
                    case 15: if (dice (3)) e.undo(); else e.redo(); break;
                    case 16: if (dice (4) == 0) { auto copy = e.state(); const bool undoable = dice (2) == 0; e.load (std::move (copy), undoable); } break;
                    case 17: e.moveBlockBeside (any(), { dice (6), dice (11) }, dice (2) == 0); break;
                    case 18: e.insertBlock (ids[dice (5)], { dice (6), dice (11) }, dice (2) == 0); break;
                }
                h.run (1 + dice (2500));
                if (dice (4) == 0) e.collectGarbage();
            }
            const double loudest = std::max (0.05, peak (h.out[0]));
            worstClick = std::max (worstClick, click (h.out[0]) / loudest * 0.5);

            for (int i = 0; i < 4; ++i) { h.run (20000); e.collectGarbage(); }
            h.forget(); h.run (2048);
            Host fresh (128); fresh.engine.setGlobals (g); fresh.input = h.input; fresh.engine.load (e.state()); fresh.now = h.start - 60000; fresh.run (60000); fresh.forget(); fresh.run (2048);
            const bool sameLatency = fresh.engine.latencySamples() == e.latencySamples();
            for (size_t c = 0; c < 4; ++c) for (size_t i = 0; i < 2048; ++i) worst = std::max (worst, sameLatency ? (double) std::abs (h.out[c][i] - fresh.out[c][i]) : 9.0);
            compared += peak (h.out[0]) > 1.0e-3;
        }
    }
    std::printf ("      2400 edits, 96 comparisons, %d of them audible\n", compared);
    between ("largest difference", worst, 0.0, 1.0e-6);
    between ("click at any time, for a tone at half scale", worstClick, 0.0, 2.0 * kNoClick);
}

void threads()
{
    title ("two threads");
    Host h (128); h.wire(); h.input = sine (100.0, 0.05);
    std::atomic<bool> stop { false }, bad { false };
    std::atomic<long> blocks { 0 };
    std::thread audio ([&]
    {
        std::vector<float> in (128), outs[4]; for (auto& o : outs) o.resize (128);
        int64_t i = 0;
        while (! stop)
        {
            for (auto& x : in) x = 0.05f * (float) std::sin (0.01 * (double) i++);
            const float* ip[6] { in.data(), in.data(), in.data(), in.data(), in.data(), in.data() }; float* op[4] { outs[0].data(), outs[1].data(), outs[2].data(), outs[3].data() };
            AudioIO io; io.inputs = ip; io.numInputs = 6; io.outputs = op; io.numOutputs = 4; io.numSamples = 128;
            { const bench::AudioCall watched; h.engine.process (io); }
            for (auto& o : outs) for (float x : o) if (! std::isfinite (x) || std::abs (x) > 1.0f) bad = true;
            ++blocks;
        }
    });
    uint32_t seed = 99; const auto dice = [&seed] (int n) { seed = seed * 1664525u + 1013904223u; return (int) (seed >> 16) % n; };
    const char* ids[] { "gain", "late64", "late1000", "echo", "late", "probe", "bomb", "file" };
    Engine& e = h.engine; int edits = 0;
    const auto began = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - began < std::chrono::seconds (4))
    {
        const auto any = [&] { return e.state().blocks.empty() ? 0u : e.state().blocks[(size_t) dice ((int) e.state().blocks.size())].id; };
        std::string error;
        switch (dice (20))
        {
            case 0: case 1: e.addBlock (ids[dice (8)], { dice (6), dice (11) }); break;
            case 2: e.removeBlock (any()); break;
            case 3: case 4: e.moveBlock (any(), { dice (6), dice (11) }); break;
            case 5: e.replaceBlock (any(), ids[dice (8)]); break;
            case 6: e.duplicateBlock (any(), { dice (6), dice (11) }); break;
            case 7: e.setLink (link (dice (12), dice (6), dice (6), (float) -dice (40) - 12.0f, (Band) dice (3), (float) (50 + dice (5000)))); break;
            case 8: if (! e.state().links.empty()) { const Link l = e.state().links[(size_t) dice ((int) e.state().links.size())]; e.removeLink (l.boundary, l.fromRow, l.toRow); } break;
            case 9: e.setCut (dice (12), dice (6), dice (2) == 0); break;
            case 10: { RowState r = row ((RowSource) dice (7), (RowSink) dice (4)); r.outputDb = (float) -dice (30); e.setRow (dice (6), r); } break;
            case 11: case 12: e.setParameter (any(), dice (2), (float) dice (100) * 0.04f); break;
            case 13: e.setEnabled (any(), dice (2) == 0); e.setMix (any(), (float) dice (100) * 0.01f); break;
            case 14: e.storeScene (dice (8)); break;
            case 15: e.recallScene (dice (8)); break;
            case 16: e.undo(); break;
            case 17: e.redo(); break;
            case 18: if (dice (8) == 0) { auto copy = e.state(); copy.name = "again"; e.load (std::move (copy)); } break;
            case 19: e.collectGarbage(); break;
        }
        if (++edits % 7 == 0) std::this_thread::sleep_for (std::chrono::microseconds (300));
    }
    stop = true; audio.join();
    std::printf ("      %d edits against %ld blocks\n", edits, blocks.load());
    yes ("the output stays finite and below full scale", ! bad);
    yes ("many edits, many blocks", edits > 1000 && blocks > 1000);
    RigState wire; wire.rows[0] = row (RowSource::guitarStereo, RowSink::main);
    GlobalSettings g; g.spillover = false; e.setGlobals (g); e.load (wire); h.settle(); h.run (4800);
    between ("and the engine is as good as new, error", h.error (0, 0, 1.0), 0.0, 0.0);
}

void cost()
{
    title ("cost of the engine itself, in blocks of 64 at 48 kHz (budget 1333 us)");
    const auto time = [] (Host& h) { h.settle(); const auto t = std::chrono::steady_clock::now(); h.run (64 * 4000, false); const double all = std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t).count() / 4000; return all; };
    Host empty; empty.wire(); const double a = time (empty);
    Host full; for (int r = 0; r < kRows; ++r) { full.wire (r); for (int c = 0; c < kColumns; ++c) full.engine.addBlock ("gain", { r, c }); }
    for (int c = 0; c < 12; ++c) full.engine.setLink (link (c, c % 6, (c + 1) % 6, -30.0f, (Band) (c % 3))); const double b = time (full);
    between ("one empty row, us", a, 0.0, 1333.0);
    between ("66 blocks and 12 links, us", b, 0.0, 1333.0);
}
} // namespace

void rowsThatGo()
{
    title ("rows that are cleared and deleted");
    Host h; h.wire(); h.input = sine (100.0); Engine& e = h.engine; const auto a = e.addBlock ("gain", { 0, 1 }), b = e.addBlock ("gain", { 1, 2 }), c = e.addBlock ("gain", { 2, 3 }); e.setLink (link (1, 0, 1)); e.setLink (link (3, 0, 2)); e.storeScene (1); { Binding x; x.block = b; e.setBinding (x); }
    { RowState r; r.sink = RowSink::main; e.setRow (1, r); e.setRow (2, r); } const auto before = toJson (e.state());
    const auto row = [&] (BlockId id) { for (const auto& x : e.state().blocks) if (x.id == id) return x.cell.row; return -1; };
    e.clearRow (1); h.run (4800); yes ("cleared: its effect, its route, its scene entry and its controller are gone, the others stay where they are", row (b) == -1 && row (a) == 0 && row (c) == 2 && e.state().links.size() == 1 && e.state().bindings.empty() && e.state().scenes[1].entries.size() == 2);
    e.undo(); h.run (100); yes ("  undo brings back the exact state", toJson (e.state()) == before);
    e.deleteRow (1); h.run (4800); yes ("deleted: the row below moves up with its route", row (b) == -1 && row (c) == 1 && e.state().links.size() == 1 && e.state().links[0].toRow == 1 && e.state().rows[1].sink == RowSink::main && e.state().rows[2] == RowState());
    e.undo(); yes ("  undo brings back the exact state", toJson (e.state()) == before);
    e.deleteRow (0); h.run (4800); yes ("the row with the input deleted: the next takes over what was plugged in", e.state().rows[0].source != RowSource::none && row (b) == 0); h.out[0].clear(); h.run (4800); yes ("  and it sounds", peak (h.out[0]) > 0.01);
    for (int i = 0; i < 4; ++i) e.deleteRow (0); h.run (4800); yes ("with nothing left the rig is a wire", e.state().blocks.empty() && e.state().rows[0].source != RowSource::none && e.state().rows[0].sink == RowSink::main);
}

int main()
{
    rowsThatGo(); pinning(); output(); straightWire(); latency(); crossover(); smoothChanges(); presets(); scenes(); turnedScenes(); farScenes(); besides(); keysApart(); history(); inserting(); wholeRigs(); files(); troubles(); oldValues(); audition(); oneHold(); keptTempo(); takeover(); replacing(); json(); faults(); blockSizes(); randomRigs(); randomEdits(); master(); controls(); playersPedals(); looperAndDrums(); trails(); sidechain(); looperMemory(); savedDrums(); tuning(); threads(); cost();
    title ("audio thread");
    between ("allocations, frees and locks in everything above", (double) bench::AudioCall::faults, 0, 0);
    between ("effects never freed", alive, 0, 0);
    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
