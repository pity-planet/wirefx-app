// The parts of the engine together, with the real effects of the catalogue:
// drums, loops and tempo on one set of bar lines, rows of different latency,
// tails, all sample rates, and two threads at once. Nothing here is a stand-in.
#include "bench/AllocationHooks.h"
#include "bench/TestFiles.h"

#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/blocks/FileBlocks.h"
#include "../Source/engine/DrumMachine.h"
#include "../Source/engine/Engine.h"
#include "../Source/engine/InputSetup.h"
#include "../Source/engine/Looper.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <set>
#include <thread>

using namespace mr;
using dsp::kPi;
using Action = Looper::Action;

namespace
{
int failed = 0, total = 0;
void between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-72s %-12.6g range %.6g .. %.6g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
}
void yes (const std::string& name, bool ok)
{
    ++total; if (! ok) ++failed;
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", name.c_str());
}
void title (const char* text)
{
    static const auto start = std::chrono::steady_clock::now();
    std::printf ("\n%s (at %.1f s)\n", text, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
}

const Registry& catalogue() { static const Registry r = [] { Registry all; registerAll (all); return all; }(); return r; }
const bench::TestFiles& files() { static const bench::TestFiles f; return f; }


// Runs the engine the way a sound card does and watches the thread while it is inside.
struct Host
{
    explicit Host (double rate = 48000.0, int block = 64) : engine (catalogue()), fs (rate), size (block)
    {
        engine.prepare (fs, size);
        for (auto& b : in) b.assign ((size_t) size, 0.0f);
        for (auto& b : buffer) b.assign ((size_t) size, 0.0f);
    }

    void run (int64_t samples)
    {
        while (samples > 0)
        {
            const int n = (int) std::min<int64_t> (samples, size);
            for (int c = 0; c < kNumInputs; ++c) for (int i = 0; i < n; ++i) in[(size_t) c][(size_t) i] = input ? input (c, now + i) : 0.0f;
            const float* ins[kNumInputs]; float* outs[kNumOutputs];
            for (size_t c = 0; c < kNumInputs; ++c) ins[c] = in[c].data();
            for (size_t c = 0; c < kNumOutputs; ++c) outs[c] = buffer[c].data();
            AudioIO io;
            io.inputs = ins; io.numInputs = kNumInputs; io.outputs = outs; io.numOutputs = kNumOutputs; io.numSamples = n;
            io.useHostTempo = hosted; io.host = transport;
            {
                const bench::AudioCall watched;
                engine.process (io);
            }
            if (hosted && transport.playing) transport.ppq += n * transport.bpm / (60.0 * fs);
            if (keep) for (size_t c = 0; c < kNumOutputs; ++c) out[c].insert (out[c].end(), buffer[c].begin(), buffer[c].begin() + n);
            now += n; samples -= n;
            if (now >= nextTimer) { nextTimer = now + (int64_t) (0.1 * fs); engine.collectGarbage(); }
        }
    }
    void forget() { for (auto& o : out) o.clear(); start = now; }

    Engine engine;
    double fs;
    int size;
    std::function<float (int channel, int64_t index)> input;
    bool hosted = false, keep = true;
    Transport transport;
    int64_t now = 0, start = 0, nextTimer = 0;
    std::array<std::vector<float>, kNumInputs> in;
    std::array<std::vector<float>, kNumOutputs> buffer, out;
};

RowState row (RowSource source, RowSink sink) { RowState r; r.source = source; r.sink = sink; return r; }
double peak (const std::vector<float>& x, size_t from = 0, size_t to = ~size_t (0))
{
    double p = 0.0;
    for (size_t i = from; i < std::min (to, x.size()); ++i) p = std::max (p, (double) std::abs (x[i]));
    return p;
}

// --- one set of bar lines ---------------------------------------------------------
// A pattern with one short stroke on the first beat of every bar.
constexpr int kTick = kRim;
int barClicks (DrumMachine& d, const DrumMeter& meter)
{
    d.set (DrumParam::room, 0.0f); d.set (DrumParam::compRatio, 1.0f); d.set (DrumParam::compMakeup, 0.0f); d.set (DrumParam::humanize, 0.0f);
    d.setCrashAfterFill (false);
    d.selectKit (DrumMachine::findKit ("pocket"));
    d.set (kTick, DrumVoiceParam::decay, 20.0f);
    auto p = DrumPattern::blank (meter, 4);
    p.id = "bar-click";
    p.sections[kVariationA].tracks[kTick].steps[0] = { 100 };
    return d.addPattern (p);
}

// Where silence ends. A voice that is over plays exact zeros.
std::vector<int64_t> onsets (const std::vector<float>& x, int64_t start, int64_t quiet = 400)
{
    std::vector<int64_t> found;
    int64_t zeros = quiet;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const bool sound = x[i] != 0.0f;
        if (sound && zeros >= quiet) found.push_back (start + (int64_t) i);
        zeros = sound ? 0 : zeros + 1;
    }
    return found;
}

// Distance of every time in `a` from the nearest one in `b`, the largest of them.
double apart (const std::vector<int64_t>& a, const std::vector<int64_t>& b)
{
    double worst = a.empty() || b.empty() ? 1.0e9 : 0.0;
    for (int64_t x : a)
    {
        double nearest = 1.0e9;
        for (int64_t y : b) nearest = std::min (nearest, (double) std::abs (x - y));
        worst = std::max (worst, nearest);
    }
    return worst;
}

// The loop goes through row 0 into the send, the drums into the main output, so the
// two can be heard apart. What is recorded is one sample on every bar line.
struct Band : Host
{
    Band (double rate, int block, const DrumMeter& m, double tempo) : Host (rate, block), meter (m), bpm (tempo)
    {
        engine.setRow (0, row (RowSource::guitarStereo, RowSink::send));
        engine.setTempo (bpm);
        auto s = engine.looper().settings();
        s.position = Looper::Position::beforeGrid; s.quantise = Looper::Quantise::bar;
        engine.looper().setSettings (s);
        engine.drums().selectPattern (barClicks (engine.drums(), meter));
        input = [this] (int c, int64_t i) { return c < 2 && marks.count (i) != 0 ? 0.5f : 0.0f; };
    }
    double bar() const { return meter.quarters() * 60.0 * fs / bpm; }
    // Marks on every bar line from a known one on.
    void mark (int64_t line, int bars) { marks.clear(); for (int k = -2; k < bars; ++k) marks.insert (line + (int64_t) std::ceil (k * bar() - 1.0e-6)); }

    DrumMeter meter;
    double bpm;
    std::set<int64_t> marks;
};

void together()
{
    title ("drums and loops share their bar lines");
    struct Case { double rate; int block; const char* meter; double bpm; };
    for (const Case c : { Case { 48000.0, 64, "4/4", 120.0 }, Case { 44100.0, 441, "4/4", 117.3 }, Case { 96000.0, 128, "3/4", 90.0 }, Case { 48000.0, 256, "7/8", 133.7 }, Case { 192000.0, 512, "6/8", 101.1 } })
    {
        DrumMeter meter; drumMeterFromText (c.meter, meter);
        char what[80]; std::snprintf (what, sizeof what, "%s at %.1f bpm, %.0f Hz", c.meter, c.bpm, c.rate);
        std::printf ("  %s\n", what);
        {
            Band b (c.rate, c.block, meter, c.bpm);
            b.run ((int64_t) (0.7731 * c.rate));                     // at no particular moment
            const int64_t pressed = b.now;
            b.forget(); b.engine.drums().start(); b.run ((int64_t) (0.1 * c.rate));
            const auto first = onsets (b.out[0], b.start);
            between ("nothing else plays: the drums start at once, samples later", first.empty() ? 1.0e9 : (double) (first[0] - pressed), 0, c.block);
            if (first.empty()) continue;

            // Recorded from one bar line of the drums to another one.
            b.mark (first[0], 8);
            const int64_t end = first[0];
            const auto until = [&] (double bars) { b.run (std::max<int64_t> (0, end + (int64_t) (bars * b.bar()) - b.now)); };
            until (0.6); b.engine.looper().perform (Action::record);
            until (2.6); b.engine.looper().perform (Action::play);
            until (3.5);
            const auto loop = b.engine.looper().master();
            between ("a loop played to them: bars", loop.length / b.bar(), 1.9999, 2.0001);
            yes ("  it is locked to the grid", loop.locked);
            const auto last = onsets (b.out[0], b.start).back();
            const double at = b.engine.looper().status (0).position - (double) (b.now - last);
            between ("  it begins on their bar line, samples beside it", std::abs (at - b.bar() * std::round (at / b.bar())), 0, 1.5);
            b.marks.clear(); b.forget(); b.run ((int64_t) (24.0 * b.bar()));
            between ("  24 bars later, loop against drums, samples", apart (onsets (b.out[2], b.start), onsets (b.out[0], b.start)), 0, 1);
            between ("  strokes in that time", (double) onsets (b.out[0], b.start).size(), 23, 25);
        }
        {
            // The other way round: first the loop, then the drums.
            Band b (c.rate, c.block, meter, c.bpm);
            auto s = b.engine.looper().settings(); s.beatQuarters = meter.unit == 8 && meter.beats % 3 == 0 ? 1.5 : 4.0 / meter.unit; s.beatsPerBar = (int) std::lround (meter.quarters() / s.beatQuarters);
            b.engine.looper().setSettings (s);
            b.mark (0, 8);
            b.run ((int64_t) (0.3 * b.bar())); b.engine.looper().perform (Action::record);
            b.run ((int64_t) (2.0 * b.bar())); b.engine.looper().perform (Action::play);
            b.run ((int64_t) (2.0 * b.bar())); b.marks.clear();
            b.forget(); b.run ((int64_t) (0.37 * b.bar())); b.engine.drums().start(); b.run ((int64_t) (12.0 * b.bar()));
            const auto drums = onsets (b.out[0], b.start), loop = onsets (b.out[2], b.start);
            between ("drums started while a loop plays: against the loop, samples", apart (drums, loop), 0, 1);
            between ("  they come in with the next bar, strokes in 12 bars", (double) drums.size(), 11, 13);

            // A pause and a change of feel must not pull them apart either.
            b.run ((int64_t) (0.4 * b.bar())); b.engine.drums().setPaused (true); b.run ((int64_t) (0.85 * b.bar())); b.engine.drums().setPaused (false);
            b.run ((int64_t) (0.3 * b.bar())); b.forget(); b.run ((int64_t) (6.0 * b.bar()));
            between ("  after a pause", apart (onsets (b.out[0], b.start), onsets (b.out[2], b.start)), 0, 1);
            b.run ((int64_t) (0.3 * b.bar())); b.engine.drums().setFeel (DrumMachine::Feel::half); b.run ((int64_t) (0.1 * b.bar()));
            b.forget(); b.run ((int64_t) (8.0 * b.bar()));
            const auto half = onsets (b.out[0], b.start);
            between ("  in half time", apart (half, onsets (b.out[2], b.start)), 0, 1);
            between ("  strokes in 8 bars", (double) half.size(), 3, 5);
        }
    }
    {
        // The meter of the pattern is the meter of the looper's grid.
        Band b (48000.0, 64, DrumMeter::of (7, 8), 120.0);
        b.engine.drums().start(); b.run (9600);
        const auto s = b.engine.looper().settings();
        yes ("the looper counts in the meter of the drums, 7/8", s.beatQuarters == 0.5 && s.beatsPerBar == 7 && s.quantise == Looper::Quantise::bar);
        DrumMeter six; drumMeterFromText ("6/8", six);
        b.engine.drums().selectPattern (barClicks (b.engine.drums(), six)); b.run (96000);
        const auto t = b.engine.looper().settings();
        yes ("  and in two dotted beats for 6/8", t.beatQuarters == 1.5 && t.beatsPerBar == 2);
        DrumMeter halves; drumMeterFromText ("4/4:2+2", halves);
        b.engine.drums().selectPattern (barClicks (b.engine.drums(), halves)); b.run (192000);
        const auto u = b.engine.looper().settings();
        yes ("  and in four quarters for 4/4, also when it is felt in two", u.beatQuarters == 1.0 && u.beatsPerBar == 4);
    }
    {
        // In a DAW its timeline is the grid, also on the default clock of the drums.
        Band b (48000.0, 128, {}, 120.0);
        b.hosted = true; b.transport = { 100.0, 5.3, true };
        b.run (128); b.forget(); const double from = b.transport.ppq; b.engine.drums().start();
        b.run (48000 * 20);
        double worst = 0.0; const auto got = onsets (b.out[0], b.start);
        for (int64_t x : got) { const double ppq = from + (double) (x - b.start) * 100.0 / (60.0 * 48000.0); worst = std::max (worst, std::abs (ppq - 4.0 * std::round (ppq / 4.0)) * 28800.0); }
        between ("in a DAW, strokes against its bar lines, samples", worst, 0, 1);
        between ("  the first one on the next bar line, samples", got.empty() ? 1.0e9 : std::abs ((double) (got[0] - b.start) - (8.0 - from) * 28800.0), 0, 1);
        b.transport.playing = false; b.run (4800); b.transport.ppq = 33.7; b.transport.playing = true; b.run (12800); b.forget(); const double again = b.transport.ppq; b.run (48000 * 10);
        worst = 0.0;
        for (int64_t x : onsets (b.out[0], b.start)) { const double ppq = again + (double) (x - b.start) * 100.0 / (60.0 * 48000.0); worst = std::max (worst, std::abs (ppq - 4.0 * std::round (ppq / 4.0)) * 28800.0); }
        between ("  stopped, moved and started again", worst, 0, 1);
    }
}

// Count-in and intro belong to the start, also when that waits for a loop.
void startsInTime()
{
    title ("starting next to a loop");
    Band b (48000.0, 64, {}, 120.0);
    auto& d = b.engine.drums();
    b.mark (0, 8);
    b.run (30000); b.engine.looper().perform (Action::record); b.run (192000); b.engine.looper().perform (Action::play); b.run (192000); b.marks.clear();
    d.set (DrumParam::clickLevel, -60.0f);          // the count is silent here, only its length matters
    d.setCountIn (1); d.start(); b.forget(); b.run (96000 * 6);
    const auto drums = onsets (b.out[0], b.start), loop = onsets (b.out[2], b.start);
    between ("with a bar of count-in: strokes against the loop", apart (drums, loop), 0, 1);
    between ("  bar lines of the loop before the first stroke", (double) std::count_if (loop.begin(), loop.end(), [&] (int64_t x) { return drums.empty() || x < drums[0] - 10; }), 1, 1);

    // Tempo changes: the engine's clock and the drums add up the same quarters.
    for (const double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Band t (fs, 128, {}, 100.0);
        auto p = t.engine.drums().pattern (t.engine.drums().selectedPattern());
        for (size_t i = 0; i < 16; i += 2) p.sections[kVariationA].tracks[kTick].steps[i] = { 100 };
        t.engine.drums().setPattern (t.engine.drums().selectedPattern(), p);
        t.engine.drums().start();
        double quarters = 0.0, next = 0.0; std::vector<double> wanted;
        for (int k = 0; t.now < (int64_t) (20.0 * fs); ++k)
        {
            const double bpm = 100.0 + 60.0 * std::sin (0.0007 * 48000.0 / fs * k);
            t.engine.setTempo (bpm);
            const double step = bpm / (60.0 * fs);
            for (; next < quarters + 128 * step - 1.0e-9; next += 0.5) wanted.push_back ((double) t.now + std::max (0.0, std::ceil ((next - quarters) / step - 1.0e-6)));
            quarters += 128 * step;
            t.run (128);
        }
        const auto got = onsets (t.out[0], 0);
        double worst = got.size() == wanted.size() ? 0.0 : 1.0e9;
        for (size_t i = 0; i < std::min (got.size(), wanted.size()); ++i) worst = std::max (worst, std::abs ((double) got[i] - wanted[i]));
        char name[96]; std::snprintf (name, sizeof name, "tempo between 40 and 160 bpm at %.0f Hz, %d strokes, worst, samples", fs, (int) got.size());
        between (name, worst, 0, 0);
    }
}

// --- latency with real blocks -------------------------------------------------------
std::string writeText (const char* name, const std::string& text)
{
    const auto folder = std::filesystem::temp_directory_path() / "modular-rig-system-test";
    std::filesystem::create_directories (folder);
    const auto path = folder / name;
    std::ofstream (path, std::ios::binary) << text;
    const auto s = path.u8string(); return { s.begin(), s.end() };
}

// A capture that changes nothing: a network whose bent part is never reached. It is not
// a plain filter, so at another sample rate it has to be converted, which takes time.
std::string clearCapture()
{
    return writeText ("clear.nam", R"({"version":"0.5.4","architecture":"ConvNet","sample_rate":48000,"config":{"channels":1,"dilations":[1],"batchnorm":false,"activation":"ReLU"},"weights":[0,1,8,1,-8]})");
}

// Two strokes, half a second apart, as an impulse response.
std::string twoStrokes (double rate, double seconds)
{
    const int n = (int) (seconds * rate) + 1;
    std::string t; const auto number = [&t] (uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) t += (char) (v >> (8 * i) & 0xFFu); };
    t += "RIFF"; number (36u + 4u * (uint32_t) n, 4); t += "WAVEfmt "; number (16, 4); number (3, 2); number (1, 2); number ((uint32_t) rate, 4); number ((uint32_t) rate * 4u, 4); number (4, 2); number (32, 2);
    t += "data"; number (4u * (uint32_t) n, 4);
    for (int i = 0; i < n; ++i) { const float v = i == 0 ? 1.0f : (i == n - 1 ? 0.5f : 0.0f); number (std::bit_cast<uint32_t> (v), 4); }
    return writeText ("strokes.wav", t);
}

double toneLevel (const std::vector<float>& x, double hz, double fs, size_t from)
{
    double re = 0.0, im = 0.0;
    for (size_t i = from; i < x.size(); ++i) { const double p = 2.0 * kPi * hz * (double) i / fs; re += x[i] * std::cos (p); im += x[i] * std::sin (p); }
    return 2.0 * std::hypot (re, im) / (double) (x.size() - from);
}

void latency()
{
    title ("latency of real blocks");
    const std::string clear = clearCapture();
    for (const double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        // Row 1 goes through the capture, row 0 does not. Links bring them together in the
        // middle of the grid; both ways have to arrive in the same phase.
        Host h (fs, 128); std::string error;
        h.engine.setRow (0, row (RowSource::guitarStereo, RowSink::main));
        h.engine.setRow (1, row (RowSource::guitarStereo, RowSink::none));
        const BlockId id = h.engine.addBlock ("file.capture", { 1, 3 });
        const auto& info = catalogue().find ("file.capture")->info;
        for (size_t i = 0; i < info.params.size(); ++i) if (info.params[i].id == "calibrate" || info.params[i].id == "match") h.engine.setParameter (id, (int) i, 0.0f);
        const bool loaded = h.engine.setResource (id, clear, error);
        if (! loaded) std::printf ("      %s\n", error.c_str());
        Link l; l.boundary = 7; l.fromRow = 1; l.toRow = 0; h.engine.setLink (l);
        GlobalSettings g; g.limiter = false; h.engine.setGlobals (g);
        char name[96];
        double worst = 0.0;
        for (const double hz : { 100.0, 1000.0, 5000.0, 10000.0 })
        {
            h.input = [=] (int c, int64_t i) { return c < 2 ? (float) (0.2 * std::sin (2.0 * kPi * hz * (double) i / fs)) : 0.0f; };
            h.run ((int64_t) (0.5 * fs)); h.forget(); h.run ((int64_t) (0.5 * fs));
            worst = std::max (worst, std::abs (dsp::gainToDb (toneLevel (h.out[0], hz, fs, 0) / 0.4)));
        }
        std::snprintf (name, sizeof name, "%.0f Hz: a row through a 48 kHz capture (%d samples late) and a dry one, dB", fs, h.engine.latencySamples());
        between (name, loaded ? worst : 99.0, 0, 0.02);
        yes ("  a latency is reported exactly when the rates differ", (h.engine.latencySamples() > 0) == (fs != 48000.0));
        h.engine.setEnabled (id, false); h.run ((int64_t) (0.3 * fs)); h.forget(); h.run ((int64_t) (0.2 * fs));
        double off = 0.0; const int late = h.engine.latencySamples();
        for (size_t i = 0; i < h.out[0].size(); ++i) off = std::max (off, std::abs ((double) h.out[0][i] - 2.0 * h.input (0, h.start + (int64_t) i - late)));
        between ("  switched off: still in step, error", off, 0, 1.0e-6);
    }
    {
        // Whatever an effect says about its latency has to hold for the dry way around it.
        Host h (48000.0, 64); double worst = 0.0; int count = 0, withLatency = 0; std::string which;
        h.engine.setRow (0, row (RowSource::guitarStereo, RowSink::main)); h.engine.setRow (1, row (RowSource::guitarStereo, RowSink::main));
        GlobalSettings g; g.limiter = false; h.engine.setGlobals (g);
        h.input = [] (int c, int64_t i) { return c < 2 ? (float) (((i * 7919) % 1009) / 5000.0 - 0.1) : 0.0f; };
        for (const auto& def : catalogue().all())
        {
            const BlockId id = h.engine.addBlock (def->info.id, { 1, 5 });
            h.engine.setMix (id, 0.0f); h.run (24000); h.forget(); h.run (512);
            const int late = h.engine.latencySamples();
            for (size_t i = 0; i < 512; ++i) if (const double e = std::abs ((double) h.out[0][i] - 2.0 * h.input (0, h.start + (int64_t) i - late)); e > worst) { worst = e; which = def->info.id; }
            ++count; withLatency += late > 0;
            h.engine.removeBlock (id); h.run (4800);
        }
        std::printf ("      %d effects, %d of them with latency%s%s\n", count, withLatency, worst > 1.0e-6 ? ", worst: " : "", worst > 1.0e-6 ? which.c_str() : "");
        between ("every effect at 0 % mix next to a dry row, error", worst, 0, 1.0e-6);
    }
}

// --- a block with two files --------------------------------------------------------------
void twoFiles()
{
    title ("a block that plays two files");
    Host h (48000.0, 64); std::string error;
    h.engine.setRow (0, row (RowSource::guitarStereo, RowSink::main));
    const BlockId id = h.engine.addBlock ("file.impulse", { 0, 0 });
    const std::string first = twoStrokes (48000.0, 0.01), broken = writeText ("broken.wav", "RIFF"), gone = first + ".gone";
    yes ("both are there", h.engine.setResource (id, joinImpulsePaths (files().wav(), first), error) && error.empty());
    yes ("the second one is missing: the message names it, not both", ! h.engine.setResource (id, joinImpulsePaths (first, gone), error) && error.find (gone) != std::string::npos && error.find ('\n') == std::string::npos);
    yes ("the second one is damaged: the reason comes from the block", ! h.engine.setResource (id, joinImpulsePaths (first, broken), error) && error.find ("broken.wav") != std::string::npos && error.find ("not found") == std::string::npos);
    yes ("the block keeps what it had", h.engine.state().blocks[0].resource == joinImpulsePaths (files().wav(), first));

    // Written again under the same name, also when it is only the second of the two.
    const auto* impulse = dynamic_cast<const FileEffect*> (h.engine.effectFor (id));
    const std::string before = impulse != nullptr ? impulse->describeResource() : "";
    twoStrokes (48000.0, 0.25);
    const auto path = std::filesystem::path (std::u8string (first.begin(), first.end()));
    std::filesystem::last_write_time (path, std::filesystem::last_write_time (path) + std::chrono::seconds (5));
    const bool again = h.engine.setResource (id, joinImpulsePaths (files().wav(), first), error);
    yes ("a second file that was written again is loaded again", again && impulse != nullptr && impulse->describeResource() != before && impulse->describeResource().find ("0.25 s") != std::string::npos);
}

// --- tails -----------------------------------------------------------------------------
void tails()
{
    title ("tails and loop points at every sample rate");
    for (const double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        char name[96];
        const std::string strokes = twoStrokes (fs, 0.5);
        const auto rig = [&] (bool echo)
        {
            RigState r; r.rows[0] = row (RowSource::guitarStereo, RowSink::main);
            if (echo)
            {
                BlockState b; b.id = 1; b.effectId = "file.impulse"; b.cell = { 0, 4 }; b.resource = strokes;
                for (const auto& p : catalogue().find ("file.impulse")->info.params) b.values.push_back (p.id == "match" ? 0.0f : p.def);
                r.blocks.push_back (b);
            }
            return r;
        };
        for (const bool spill : { true, false })
        {
            Host h (fs, 96); GlobalSettings g; g.spillover = spill; h.engine.setGlobals (g);
            h.engine.load (rig (true)); h.run ((int64_t) (0.2 * fs)); h.forget();
            const int64_t hit = h.now + 100;
            h.input = [=] (int c, int64_t i) { return c < 2 && i == hit ? 0.8f : 0.0f; };
            h.run ((int64_t) (0.25 * fs)); h.engine.load (rig (false)); h.run ((int64_t) (0.5 * fs));
            const double echo = peak (h.out[0], (size_t) (hit - h.start + (int64_t) (0.4 * fs)));
            std::snprintf (name, sizeof name, "%.0f Hz: echo of the rig before, %s", fs, spill ? "with spillover" : "without");
            between (name, echo, spill ? 0.395 : 0.0, spill ? 0.4001 : 0.0);
        }
        {
            // The input goes on past the end, as it does when somebody plays.
            Host h (fs, 128);

            const auto place = [&h] (Looper::Position p) { auto s = h.engine.looper().settings(); s.position = p; h.engine.looper().setSettings (s); };
            h.engine.setRow (0, row (RowSource::guitarStereo, RowSink::main));
            // Half as loud behind the grid (a block without a file) as in front of it: a move in the middle of the
            // recording would be a jump in the loop.
            const BlockId half = h.engine.addBlock ("file.impulse", { 0, 2 }); h.engine.setLevel (half, -6.0206f);
            bool playing = true;
            h.input = [&, fs] (int c, int64_t i) { return playing && c < 2 ? (float) (0.4 * std::sin (2.0 * kPi * 110.0 * (double) i / fs)) : 0.0f; };
            place (Looper::Position::beforeGrid); h.run ((int64_t) (0.1 * fs)); h.engine.looper().perform (Action::record);
            h.run ((int64_t) (0.5 * fs)); place (Looper::Position::afterGrid); h.run ((int64_t) (0.7345 * fs)); h.engine.looper().perform (Action::play); h.run ((int64_t) (0.1 * fs));
            playing = false; h.run ((int64_t) (0.1 * fs)); h.forget(); h.run ((int64_t) (6.0 * fs));
            double bend = 0.0, lowest = 1.0;
            const auto& x = h.out[0];
            for (size_t i = 2; i < x.size(); ++i) bend = std::max (bend, std::abs ((double) x[i] - 2.0 * x[i - 1] + x[i - 2]));
            const size_t window = (size_t) (fs / 110.0) + 1;
            for (size_t i = 0; i + window < x.size(); i += window / 4) lowest = std::min (lowest, peak (x, i, i + window));
            const double own = 0.4 * std::pow (2.0 * std::sin (kPi * 110.0 / fs), 2.0);
            std::snprintf (name, sizeof name, "%.0f Hz: loop point, sharpest bend against the tone's own", fs);
            between (name, bend / own, 0.9, 3.0);
            between ("  lowest level of any cycle, of 0.4", lowest, 0.1, 0.4001);
        }
    }
}

// --- every effect on an audio thread of its own --------------------------------------------
// A static object inside a function takes a lock the first time each thread comes by. That
// only shows when the effect was made on one thread and plays on another, as in life.
void freshThreads()
{
    title ("every effect, made here and played on a new thread");
    std::string guilty; int count = 0;
    for (const auto& def : catalogue().all())
    {
        const auto fx = def->create(); std::string error;
        fx->prepare (48000.0, 64);
        for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def);
        fx->reset();
        for (const std::string& file : { files().nam(), files().twoWavs() }) if (fx->loadResource (file, error)) break;
        long long memory = 0, waiting = 0; const char* what = "";
        std::thread ([&]
        {
            const bench::FlushToZero on (true);
            dsp::Noise noise (7); uint32_t seed = 5;
            std::array<float, 64> l {}, r {};
            for (int k = 0; k < 120; ++k)
            {
                for (size_t i = 0; i < 64; ++i) { l[i] = 0.2f * (float) noise.next(); r[i] = k % 20 < 10 ? l[i] : 0.2f * (float) noise.next(); }
                Block b; b.left = l.data(); b.right = r.data(); b.numSamples = 64; b.transport = { 120.0, k * 0.0027, true };
                const bench::AllocationWatch watch;
                if (k > 30 && ! def->info.params.empty())
                {
                    seed = seed * 1664525u + 1013904223u;
                    const size_t i = (seed >> 16) % def->info.params.size(); const auto& s = def->info.params[i];
                    float v = s.min + (s.max - s.min) * (float) (0.5 * (noise.next() + 1.0));
                    if (s.unit == Unit::choice || s.unit == Unit::onOff) v = std::round (v);
                    fx->setParameter ((int) i, v);
                }
                fx->process (b);
                if (k == 100) fx->reset();
                memory += watch.count(); waiting += watch.waits();
                if (watch.waits() > 0) what = bench::AllocationWatch::lastWait();
            }
        }).join();
        ++count;
        if (memory + waiting > 0) { guilty += (guilty.empty() ? "" : ", ") + def->info.id; std::printf ("      %-28s %lld allocations or frees, %lld calls that can wait %s\n", def->info.id.c_str(), memory, waiting, what); }
    }
    yes (std::to_string (count) + " effects neither allocate nor wait" + (guilty.empty() ? "" : ", except: " + guilty), guilty.empty());
}

// --- two threads and a third for files ---------------------------------------------------
void threads (double seconds, size_t mostBlocks = 14)
{
    title ("everything at once");
    Host h (48000.0, 256);
    Engine& e = h.engine;
    const std::string strokes = twoStrokes (48000.0, 0.02), clear = clearCapture(), loopFile = writeText ("loop.wav", "");
    std::atomic<bool> stop { false }, finite { true };
    std::atomic<long> blocks { 0 }; std::atomic<float> loudest { 0.0f };
    std::atomic<long long> samples { 0 };
    e.setRow (0, row (RowSource::guitarStereo, RowSink::main));

    std::thread audio ([&]
    {
        std::array<std::vector<float>, kNumInputs> in; for (auto& b : in) b.resize (700);
        std::array<std::vector<float>, kNumOutputs> out; for (auto& b : out) b.resize (700);
        const float* ins[kNumInputs]; float* outs[kNumOutputs];
        for (size_t c = 0; c < kNumInputs; ++c) ins[c] = in[c].data();
        for (size_t c = 0; c < kNumOutputs; ++c) outs[c] = out[c].data();
        dsp::Noise noise (4); AudioIO io; io.inputs = ins; io.numInputs = kNumInputs; io.outputs = outs; io.numOutputs = kNumOutputs;
        io.host = { 97.0, 0.0, true };
        while (! stop)
        {
            const long k = blocks.load();
            io.numSamples = k % 50 == 0 ? 700 : 1 + (int) (255.9 * 0.5 * (noise.next() + 1.0));   // also more than was announced
            for (auto& b : in) for (int i = 0; i < io.numSamples; ++i) b[(size_t) i] = 0.1f * (float) noise.next();
            if (k % 997 == 500) in[0][0] = std::numeric_limits<float>::quiet_NaN();
            if (k % 3001 == 3000) io.useHostTempo = ! io.useHostTempo;
            if (k % 4003 == 4002) io.host.ppq = 7.3;
            {
                const bench::AudioCall watched;
                e.process (io);
            }
            io.host.ppq += io.numSamples * io.host.bpm / (60.0 * 48000.0);
            for (size_t c = 0; c < kNumOutputs; ++c) for (int i = 0; i < io.numSamples; ++i)
            {
                const float x = std::abs (out[c][(size_t) i]);
                if (! std::isfinite (x)) finite = false; else if (c < 2 && x > loudest) loudest = x;
            }
            samples += io.numSamples; ++blocks;
        }
    });
    std::atomic<int> saved { 0 }, loaded { 0 };
    std::thread fileThread ([&]
    {
        std::string error;
        for (int i = 0; ! stop; ++i)
        {
            if (e.looper().saveTrack (i % 4, loopFile, error)) { ++saved; if (e.looper().loadTrack ((i + 1) % 4, loopFile, error)) ++loaded; }
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        }
    });

    uint32_t seed = 2026; const auto dice = [&seed] (int n) { seed = seed * 1664525u + 1013904223u; return (int) ((seed >> 16) % (uint32_t) n); };
    const auto& all = catalogue().all();
    const auto unit = [&] { return (float) dice (1001) * 0.001f; };
    // Among hundreds of effects the two that play files have to come up often enough.
    const auto anyEffect = [&]() -> const std::string& { return dice (5) == 0 ? catalogue().find (dice (2) ? "file.capture" : "file.impulse")->info.id : all[(size_t) dice ((int) all.size())]->info.id; };
    const auto begin = std::chrono::steady_clock::now();
    int edits = 0, files_ = 0, refused = 0; std::set<std::string> used; float sum = 0.0f;
    std::string preset = toJson (e.state());
    while (std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count() < seconds)
    {
        const auto any = [&] { return e.state().blocks.empty() ? 0u : e.state().blocks[(size_t) dice ((int) e.state().blocks.size())].id; };
        std::string error; DrumMachine& d = e.drums(); Looper& looper = e.looper(); const int p = dice (20);
        switch (dice (40))
        {
            case 0: case 1: if (e.state().blocks.size() < mostBlocks) { const auto& id = anyEffect(); if (e.addBlock (id, { dice (6), dice (11) }) != 0) used.insert (id); } break;
            case 2: case 3: e.removeBlock (any()); break;
            case 4: e.moveBlock (any(), { dice (6), dice (11) }); break;
            case 5: { const auto& id = anyEffect(); if (e.replaceBlock (any(), id)) used.insert (id); } break;
            case 6: if (e.state().blocks.size() < mostBlocks) e.duplicateBlock (any(), { dice (6), dice (11) }); break;
            case 7: { Link l; l.boundary = dice (12); l.fromRow = dice (6); l.toRow = dice (6); l.gainDb = -12.0f - (float) dice (30); l.band = (mr::Band) dice (3); l.crossoverHz = 50.0f + (float) dice (5000); e.setLink (l); } break;
            case 8: if (! e.state().links.empty()) { const Link l = e.state().links[(size_t) dice ((int) e.state().links.size())]; e.removeLink (l.boundary, l.fromRow, l.toRow); } break;
            case 9: e.setCut (dice (12), dice (6), dice (3) == 0); break;
            case 10: { RowState r = row ((RowSource) dice (7), (RowSink) dice (4)); r.outputDb = -(float) dice (30); e.setRow (dice (6), r); } break;
            case 11: case 12: case 13: case 14: if (const BlockId id = any(); id != 0) for (const auto& b : e.state().blocks) if (b.id == id)
                {
                    const auto* def = catalogue().find (b.effectId);
                    if (def != nullptr && ! def->info.params.empty()) { const int i = dice ((int) def->info.params.size()); const auto& s = def->info.params[(size_t) i]; e.setParameter (id, i, s.min + (s.max - s.min) * unit()); }
                    break;
                } break;
            case 15: e.setEnabled (any(), dice (3) != 0); e.setMix (any(), unit()); e.setLevel (any(), -20.0f * unit()); break;
            case 16: case 17: case 18:
                for (const auto& b : e.state().blocks)
                    if (b.effectId == "file.capture" || b.effectId == "file.impulse")
                    {
                        const std::string choices[] { files().nam(), files().wav(), files().twoWavs(), strokes, clear, "nowhere.wav", "" };
                        const BlockId id = b.id; if (e.setResource (id, choices[dice (7)], error)) ++files_; else ++refused;
                        break;
                    }
                break;
            case 19: e.storeScene (dice (8)); break;
            case 20: case 21: e.recallScene (dice (8)); break;
            case 22: e.undo(); break;
            case 23: e.redo(); break;
            case 24: if (dice (4) == 0) preset = toJson (e.state()); break;
            case 25: if (dice (6) == 0) if (auto rig = rigFromJson (preset, error)) e.load (std::move (*rig)); break;
            case 26: { GlobalSettings g; g.inputGainDb = -6.0f * unit(); g.spillover = dice (2) == 0; g.mainEq[(size_t) dice (5)] = { true, 100.0f + 5000.0f * unit(), 0.3f + unit(), 12.0f * unit() - 6.0f }; e.setGlobals (g); } break;
            case 27: e.setTempo (40.0 + dice (200)); e.setTunerActive (dice (4) == 0); break;
            case 28: case 29: looper.performCommand (dice (Looper::kNumCommands)); break;
            case 30: { auto s = looper.settings(); s.quantise = (Looper::Quantise) dice (3); s.position = (Looper::Position) dice (2); s.countInBeats = dice (3); s.follow = (Looper::Follow) dice (3); s.levelDb = -10.0f; looper.setSettings (s); } break;
            case 31: d.command ((DrumCommand) dice ((int) DrumCommand::count)); break;
            case 32: d.setStep (p, dice (kNumDrumSections), dice (16), dice (64), { (uint8_t) dice (128), (uint8_t) dice (101), (uint8_t) (1 + dice (8)), (int8_t) (dice (101) - 50) }); break;
            case 33: d.setPattern (p, d.pattern (dice (d.numPatterns()))); break;
            case 34: d.setMeter (p, DrumMeter::of (1 + dice (16), 1 << (1 + dice (4)))); d.setSectionBars (p, dice (10), dice (5)); break;
            case 35: d.setMode ((DrumMachine::Mode) dice (3)); d.setClock ((DrumMachine::Clock) dice (3)); d.setSong ({ { p, dice (10), dice (4), dice (2) == 1 }, { dice (20), dice (10), 1, false } }); break;
            case 36: d.addPattern (d.pattern (p)); d.selectPattern (d.numPatterns() - 1); d.removeLastPattern(); break;
            case 37: d.start(); break;
            case 38: { Binding b; b.source = Binding::Source::midiCc; b.sourceIndex = dice (8); b.block = any(); b.target = (Binding::Target) dice (9); b.param = dice (3); e.setBinding (b); e.moveControl (Binding::Source::midiCc, dice (8), unit(), 1); } break;
            case 39:
            {
                // What the display does.
                float wave[64]; looper.overview (dice (4), wave, 64); sum += wave[3] + looper.status (dice (4)).peak + (float) d.status().position + e.meters().grid[1][2] + e.tuner().hz;
                if (const Effect* fx = e.effectFor (any())) for (int i = 0; i < fx->numReadouts(); ++i) sum += fx->readout (i);
                break;
            }
        }
        if (++edits % 10 == 0) e.collectGarbage();
        if (edits % 25 == 0) std::this_thread::sleep_for (std::chrono::microseconds (500));
    }
    stop = true; audio.join(); fileThread.join();
    std::printf ("      %d edits against %ld blocks (%.0f s of audio), %d of %d effects used, %d files loaded, %d refused, %d loops saved, %d loaded (%.0f)\n",
                 edits, blocks.load(), (double) samples / 48000.0, (int) used.size(), (int) all.size(), files_, refused, saved.load(), loaded.load(), std::isfinite (sum) ? 1.0 : 0.0);
    yes ("the output stays finite", finite);
    between ("main output, loudest sample: the limiter holds", loudest, 0.01, 0.9661);
    yes ("many edits, blocks and files", edits > 500 && blocks > 500 && files_ > 5 && saved > 0);

    // And after all that it still is a wire.
    e.looper().reset(); e.looper().perform (Action::clearAll); { auto s = e.looper().settings(); s.reverseSolo = false; e.looper().setSettings (s); }      // the dice may have turned Reverse Solo on, which is meant to outlast the loops
    e.drums().stop(); e.setTunerActive (false);
    RigState wire; wire.rows[0] = row (RowSource::guitarStereo, RowSink::main);
    GlobalSettings g; g.spillover = false; e.setGlobals (g); e.load (wire);
    h.input = [] (int c, int64_t i) { return c < 2 ? (float) (0.3 * std::sin (0.01 * (double) i)) : 0.0f; };
    h.keep = false; h.run (48000 * 12); h.keep = true; h.forget(); h.run (4800);
    double off = 0.0; for (size_t i = 0; i < h.out[0].size(); ++i) off = std::max (off, std::abs ((double) h.out[0][i] - h.input (0, h.start + (int64_t) i)));
    between ("afterwards an empty rig is a wire again, error", off, 0, 0);
}
} // namespace

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IOLBF, 1024);
    std::printf ("%d effects in the catalogue\n", (int) catalogue().all().size());
    // SystemTest <seconds> [blocks]: a longer run of the last part only
    if (argc > 1) threads (std::atof (argv[1]), argc > 2 ? (size_t) std::max (1, std::atoi (argv[2])) : 14);
    else { together(); startsInTime(); latency(); twoFiles(); tails(); freshThreads(); threads (10.0); }
    std::error_code ignored; std::filesystem::remove_all (std::filesystem::temp_directory_path() / "modular-rig-system-test", ignored);
    title ("the audio thread");
    between ("allocations, frees and calls that can make it wait, in everything above", (double) bench::AudioCall::faults, 0, 0);
    if (const char* what = bench::AudioCall::lastWait) std::printf ("      the last one that waits: %s()\n", what);
    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
