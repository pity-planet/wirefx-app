// Checks the capture and impulse response blocks against answers worked out separately:
// direct convolution, a WaveNet and an LSTM written out by hand, and the NAM library
// called without the block. All files it needs are generated here.
#include "../Source/dsp/blocks/FileBlocks.h"
#include "../Source/dsp/core/CircuitEffect.h"
#include "bench/AllocationHooks.h"

#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"

#include <atomic>
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <new>
#include <thread>

using namespace mr;
using dsp::gainToDb;
using dsp::kPi;
using json = nlohmann::json;
using Signal = std::vector<float>;
namespace fs = std::filesystem;

namespace
{
int failed = 0, total = 0;
void between (const char* name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-62s %-12.6g range %.6g .. %.6g\n", ok ? "ok  " : "FAIL", name, got, lo, hi);
}
void yes (const char* name, bool ok) { between (name, ok ? 1 : 0, 1, 1); }
void says (const char* name, const std::string& error, const char* part)
{
    const bool ok = error.find (part) != std::string::npos;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-40s \"%s\"\n", ok ? "ok  " : "FAIL", name, error.c_str());
}

// --- signals ---------------------------------------------------------------------------
Signal noise (size_t n, double peak, uint32_t seed, double fadeSamples = 0.0)
{
    dsp::Noise r (seed); Signal x (n);
    for (size_t i = 0; i < n; ++i) x[i] = (float) (peak * r.next() * (fadeSamples > 0 ? std::exp (-(double) i / fadeSamples) : 1.0));
    return x;
}
Signal sine (size_t n, double rate, double hz, double peak) { Signal x (n); for (size_t i = 0; i < n; ++i) x[i] = (float) (peak * std::sin (2 * kPi * hz * (double) i / rate)); return x; }
Signal impulse (size_t n) { Signal x (n, 0.0f); x[0] = 1.0f; return x; }

double convolveAt (const Signal& h, const Signal& x, size_t i)
{
    double y = 0.0;
    for (size_t t = 0; t < h.size() && t <= i; ++t) y += (double) h[t] * x[i - t];
    return y;
}
// Largest difference in dB below the largest expected value.
double errorDb (const std::function<double (size_t)>& want, const Signal& got, size_t from, size_t to, size_t step = 1)
{
    double worst = 0.0, peak = 0.0;
    for (size_t i = from; i < to; i += step) { const double w = want (i); worst = std::max (worst, std::abs (w - got[i])); peak = std::max (peak, std::abs (w)); }
    return gainToDb (worst / std::max (peak, 1.0e-30));
}
double errorDb (const Signal& want, const Signal& got, size_t from = 0) { return errorDb ([&] (size_t i) { return (double) want[i]; }, got, from, std::min (want.size(), got.size())); }
double toneDb (const Signal& x, double rate, double hz, size_t from)
{
    // Whole periods only.
    const auto n = (size_t) (std::floor ((double) (x.size() - from) / rate * hz) * rate / hz);
    double re = 0, im = 0;
    for (size_t i = 0; i < n; ++i) { const double p = 2 * kPi * hz * (double) i / rate; re += x[from + i] * std::cos (p); im += x[from + i] * std::sin (p); }
    return gainToDb (2.0 * std::hypot (re, im) / (double) n);
}
double largestStep (const Signal& x, size_t from, size_t to) { double s = 0; for (size_t i = from + 1; i < to; ++i) s = std::max (s, (double) std::abs (x[i] - x[i - 1])); return s; }

// --- running a block ----------------------------------------------------------------------
// `block` samples at a time, or 1 .. 300 at random when it is 0. In place.
void run (Effect& fx, Signal& l, Signal& r, int block, size_t from = 0, size_t to = SIZE_MAX)
{
    dsp::Noise pick (77);
    to = std::min (to, l.size());
    for (size_t i = from; i < to;)
    {
        const int want = block > 0 ? block : 1 + (int) (149.5 * (pick.next() + 1.0));
        Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min ((size_t) want, to - i);
        { const bench::AudioCall watched; fx.process (b); }
        i += (size_t) b.numSamples;
    }
}
struct Bench
{
    std::unique_ptr<Effect> fx; const EffectInfo* info;
    Bench (const Registry& r, const char* id, double rate, int block = 512) : fx (r.find (id)->create()), info (&r.find (id)->info) { fx->prepare (rate, block); }
    void set (const char* id, double v) { for (size_t i = 0; i < info->params.size(); ++i) if (info->params[i].id == id) { fx->setParameter ((int) i, (float) v); return; } std::printf ("no parameter %s\n", id); ++failed; }
    bool load (const std::string& path) { error.clear(); return fx->loadResource (path, error); }
    std::string error;
};
// Seconds of computing per second of sound, the best of several runs.
double cpuPercent (Effect& fx, double rate, int block, bool stereo, double* worstBlock = nullptr)
{
    const size_t n = (size_t) rate; double best = 1.0e9, worst = 1.0e9;
    for (int turn = 0; turn < 4; ++turn)
    {
        Signal l = noise (n, 0.3, 5), r = stereo ? noise (n, 0.3, 6) : l; double sum = 0.0, longest = 0.0;
        for (size_t i = 0; i + (size_t) block <= n; i += (size_t) block)
        {
            Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = block;
            const auto t = std::chrono::steady_clock::now(); fx.process (b);
            const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count(); sum += s; longest = std::max (longest, s);
        }
        best = std::min (best, sum); worst = std::min (worst, longest);
    }
    if (worstBlock != nullptr) *worstBlock = 100.0 * worst * rate / block;
    return 100.0 * best;
}

// --- files ----------------------------------------------------------------------------------
fs::path folder;
std::string utf8 (const fs::path& p) { const auto s = p.u8string(); return { s.begin(), s.end() }; }
std::string write (const std::u8string& name, const std::string& bytes)
{
    const auto p = folder / fs::path (name);
    std::ofstream (p, std::ios::binary).write (bytes.data(), (std::streamsize) bytes.size());
    return utf8 (p);
}
std::string write (const char* name, const std::string& bytes) { const std::string s (name); return write (std::u8string (s.begin(), s.end()), bytes); }

void put (std::string& s, uint64_t v, int bytes) { for (int i = 0; i < bytes; ++i) s += (char) (v >> (8 * i) & 255); }
std::string wavBytes (const std::vector<Signal>& ch, int rate, int bits, bool isFloat, bool extensible = false, bool extraChunk = false)
{
    std::string fmt, data;
    put (fmt, extensible ? 0xFFFE : (isFloat ? 3 : 1), 2); put (fmt, ch.size(), 2); put (fmt, (uint64_t) rate, 4);
    put (fmt, (uint64_t) rate * ch.size() * (uint64_t) bits / 8, 4); put (fmt, ch.size() * (size_t) bits / 8, 2); put (fmt, (uint64_t) bits, 2);
    if (extensible) { put (fmt, 22, 2); put (fmt, (uint64_t) bits, 2); put (fmt, 3, 4); put (fmt, isFloat ? 3 : 1, 2); fmt += std::string ("\x00\x00\x00\x00\x10\x00\x80\x00\x00\xAA\x00\x38\x9B\x71", 14); }
    for (size_t i = 0; i < ch[0].size(); ++i)
        for (const auto& c : ch)
        {
            if (isFloat && bits == 32) { uint32_t v; std::memcpy (&v, &c[i], 4); put (data, v, 4); }
            else if (isFloat) { const double d = c[i]; uint64_t v; std::memcpy (&v, &d, 8); put (data, v, 8); }
            else if (bits == 8) put (data, (uint64_t) std::lround (c[i] * 127.0 + 128.0), 1);
            else put (data, (uint64_t) (int64_t) std::llround ((double) c[i] * (std::pow (2.0, bits - 1) - 1.0)), bits / 8);
        }
    std::string body = "WAVEfmt "; put (body, fmt.size(), 4); body += fmt;
    if (extraChunk) { body += "junk"; put (body, 5, 4); body += "hello"; body += '\0'; } // odd length plus padding
    body += "data"; put (body, data.size(), 4); body += data;
    std::string out = "RIFF"; put (out, body.size(), 4); return out + body;
}
std::string writeWav (const char* name, const std::vector<Signal>& ch, int rate) { return write (name, wavBytes (ch, rate, 32, true)); }

// --- captures ----------------------------------------------------------------------------------
json model (const char* architecture, json config, std::vector<float> weights, double rate = 48000.0)
{
    json m; m["version"] = "0.5.4"; m["architecture"] = architecture; m["config"] = std::move (config); m["weights"] = std::move (weights); m["sample_rate"] = rate;
    return m;
}
json linear (const std::vector<float>& taps) { return model ("Linear", { { "receptive_field", taps.size() }, { "bias", false } }, taps); }
// Without layers the library's LSTM hands its input on: a wire with a sample rate of its own.
json wire (double rate) { return model ("LSTM", { { "num_layers", 0 }, { "input_size", 1 }, { "hidden_size", 1 } }, { 0.0f, 0.0f }, rate); }

struct Lstm
{
    int layers, size; std::vector<float> w;
    Lstm (int l, int h) : layers (l), size (h) { size_t n = 0; for (int i = 0; i < l; ++i) n += (size_t) (4 * h * ((i ? h : 1) + h) + 6 * h); w = noise (n + (size_t) h + 1, 0.8, 21); }
    json file() const { return model ("LSTM", { { "num_layers", layers }, { "input_size", 1 }, { "hidden_size", size } }, w); }
    // The equations, starting from the stored state and run on silence until they have settled.
    std::vector<double> compute (const Signal& x, int silence) const
    {
        struct Layer { const float* m; const float* b; std::vector<double> h, c; int in; };
        std::vector<Layer> all; const float* p = w.data(); const int n = size;
        for (int i = 0; i < layers; ++i) { Layer a; a.in = i ? n : 1; a.m = p; p += 4 * n * (a.in + n); a.b = p; p += 4 * n; a.h.assign (p, p + n); p += n; a.c.assign (p, p + n); p += n; all.push_back (a); }
        const auto s = [] (double v) { return 1.0 / (1.0 + std::exp (-v)); };
        std::vector<double> out;
        for (int t = -silence; t < (int) x.size(); ++t)
        {
            std::vector<double> in { t < 0 ? 0.0 : (double) x[(size_t) t] };
            for (auto& a : all)
            {
                std::vector<double> z ((size_t) (4 * n)), xh = in; xh.insert (xh.end(), a.h.begin(), a.h.end());
                for (size_t r = 0; r < z.size(); ++r) { z[r] = a.b[r]; for (size_t k = 0; k < xh.size(); ++k) z[r] += a.m[r * xh.size() + k] * xh[k]; }
                for (size_t k = 0; k < (size_t) n; ++k)
                {
                    a.c[k] = s (z[k + (size_t) n]) * a.c[k] + s (z[k]) * std::tanh (z[k + 2 * (size_t) n]);
                    a.h[k] = s (z[k + 3 * (size_t) n]) * std::tanh (a.c[k]);
                }
                in = a.h;
            }
            double y = p[n]; for (int k = 0; k < n; ++k) y += p[k] * in[(size_t) k];
            if (t >= 0) out.push_back (y);
        }
        return out;
    }
};

struct WaveNet
{
    struct Array { int width, head; bool headBias; std::vector<int> dilations; };
    std::vector<Array> arrays; int kernel = 3; std::vector<float> w;
    WaveNet (std::vector<Array> a, double weight, uint32_t seed) : arrays (std::move (a))
    {
        size_t n = 1; int in = 1;
        for (const auto& s : arrays) { const int c = s.width; n += (size_t) (in * c) + s.dilations.size() * (size_t) (kernel * c * c + c + c + c * c + c) + (size_t) (c * s.head + (s.headBias ? s.head : 0)); in = c; }
        w = noise (n, weight, seed); w.back() = 0.1f; // the last one is the output scale
    }
    json file() const
    {
        json layers = json::array(); int in = 1;
        for (const auto& s : arrays) { layers.push_back ({ { "input_size", in }, { "condition_size", 1 }, { "channels", s.width }, { "head_size", s.head }, { "head_bias", s.headBias }, { "kernel_size", kernel }, { "dilations", s.dilations }, { "activation", "Tanh" }, { "gated", false } }); in = s.width; }
        return model ("WaveNet", { { "layers", layers }, { "head", nullptr }, { "head_scale", 0.1 } }, w);
    }
    int reach() const { int r = 0; for (const auto& a : arrays) for (int d : a.dilations) r += (kernel - 1) * d; return r; }
    std::vector<double> compute (const Signal& x) const // after enough silence
    {
        const size_t lead = (size_t) reach(), n = x.size() + lead; const float* p = w.data();
        using Rows = std::vector<std::vector<double>>;
        Rows in (1, std::vector<double> (n, 0.0)); std::copy (x.begin(), x.end(), in[0].begin() + (std::ptrdiff_t) lead);
        const auto cond = in[0]; Rows skip;
        for (const auto& a : arrays)
        {
            const size_t c = (size_t) a.width; Rows h (c, std::vector<double> (n, 0.0));
            for (size_t o = 0; o < c; ++o) for (size_t i = 0; i < in.size(); ++i) { const double g = *p++; for (size_t t = 0; t < n; ++t) h[o][t] += g * in[i][t]; }
            if (skip.empty()) skip.assign (c, std::vector<double> (n, 0.0));
            for (int d : a.dilations)
            {
                Rows z (c, std::vector<double> (n, 0.0));
                for (size_t o = 0; o < c; ++o) for (size_t i = 0; i < c; ++i) for (int k = 0; k < kernel; ++k)
                { const double g = *p++; const size_t back = (size_t) (d * (kernel - 1 - k)); for (size_t t = back; t < n; ++t) z[o][t] += g * h[i][t - back]; }
                for (size_t o = 0; o < c; ++o) { const double b = *p++; for (auto& v : z[o]) v += b; }
                for (size_t o = 0; o < c; ++o) { const double g = *p++; for (size_t t = 0; t < n; ++t) z[o][t] = std::tanh (z[o][t] + g * cond[t]); }
                for (size_t o = 0; o < c; ++o) for (size_t t = 0; t < n; ++t) skip[o][t] += z[o][t];
                for (size_t o = 0; o < c; ++o) for (size_t i = 0; i < c; ++i) { const double g = *p++; for (size_t t = 0; t < n; ++t) h[o][t] += g * z[i][t]; }
                for (size_t o = 0; o < c; ++o) { const double b = *p++; for (auto& v : h[o]) v += b; }
            }
            Rows out ((size_t) a.head, std::vector<double> (n, 0.0));
            for (auto& o : out) for (size_t i = 0; i < c; ++i) { const double g = *p++; for (size_t t = 0; t < n; ++t) o[t] += g * skip[i][t]; }
            if (a.headBias) for (auto& o : out) { const double b = *p++; for (auto& v : o) v += b; }
            skip = out; in = h;
        }
        std::vector<double> y (skip[0].begin() + (std::ptrdiff_t) lead, skip[0].end());
        for (auto& v : y) v *= *p;
        return y;
    }
};
const std::vector<int> kDoubling { 1, 2, 4, 8, 16, 32, 64, 128, 256, 512 };
// The size most captures have.
WaveNet standardWaveNet() { return WaveNet ({ { 16, 8, false, kDoubling }, { 8, 1, true, kDoubling } }, 0.3, 31); }

// The second generation: one array of 23 layers, 3 or 8 wide, a 16-tap head.
json secondGeneration (int width)
{
    const int kernels[] = { 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 15, 15, 6, 6, 6, 6, 6, 6, 6 }, dilations[] = { 1, 3, 7, 17, 41, 101, 239, 1, 3, 7, 17, 41, 101, 239, 1, 13, 1, 3, 7, 17, 41, 101, 239 };
    json activation = json::array(); size_t n = (size_t) (width + 16 * width + 1 + 1);
    for (int k : kernels) { activation.push_back ({ { "type", "LeakyReLU" }, { "negative_slope", 0.01 } }); n += (size_t) (k * width * width + width + width + width * width + width); }
    json layer { { "input_size", 1 }, { "condition_size", 1 }, { "channels", width }, { "bottleneck", width }, { "kernel_sizes", kernels }, { "dilations", dilations }, { "activation", activation },
                 { "head", { { "out_channels", 1 }, { "kernel_size", 16 }, { "bias", true } } }, { "layer1x1", { { "active", true }, { "groups", 1 } } } };
    auto w = noise (n, 0.2, (uint32_t) (40 + width)); w.back() = 0.02f;
    auto m = model ("WaveNet", { { "layers", json::array ({ layer }) }, { "head", nullptr }, { "head_scale", 0.02 } }, w);
    m["version"] = "0.7.0"; return m;
}
json sizes (const json& small, const json& large)
{
    auto m = model ("SlimmableContainer", { { "submodels", json::array ({ { { "max_value", 0.5 }, { "model", small } }, { { "max_value", 1.0 }, { "model", large } } }) } }, {});
    m["version"] = "0.7.0"; return m;
}

// The library on its own, the way its documentation asks for it.
Signal direct (const json& m, const Signal& x, double size = 1.0)
{
    auto d = nam::get_dsp (m);
    d->Reset (48000.0, 64);
    if (auto* s = dynamic_cast<nam::SlimmableModel*> (d.get())) { s->SetSlimmableSize (size); d->Reset (48000.0, 64); }
    Signal y (x.size()); std::vector<NAM_SAMPLE> in (64), out (64);
    for (size_t i = 0; i < x.size(); i += 64)
    {
        const size_t n = std::min<size_t> (64, x.size() - i); NAM_SAMPLE* a = in.data(); NAM_SAMPLE* b = out.data();
        for (size_t k = 0; k < n; ++k) in[k] = x[i + k];
        d->process (&a, &b, (int) n);
        for (size_t k = 0; k < n; ++k) y[i + k] = (float) out[k];
    }
    return y;
}

const char* const kNam = "file.capture";
const char* const kIr = "file.impulse";

// ======================================================================================
void testImpulse (const Registry& reg)
{
    std::printf ("\nImpulse responses\n");
    const double rate = 48000.0;
    const auto plain = [&] (double hz = 48000.0) { Bench b (reg, kIr, hz); b.set ("match", 0); b.set ("align", 0); b.set ("blend", 0); return b; };

    { // every sample format holds the same response
        const Signal h = noise (700, 0.9, 1, 200), h2 = noise (700, 0.9, 2, 150);
        struct F { const char* name; int bits; bool isFloat, ext, junk; double limit; } formats[] {
            { "8 bit", 8, false, false, false, 0.012 }, { "16 bit", 16, false, false, true, 6.2e-5 }, { "24 bit", 24, false, false, false, 4.0e-7 }, { "24 bit, extensible", 24, false, true, true, 4.0e-7 },
            { "32 bit", 32, false, false, false, 2.0e-7 }, { "float", 32, true, true, false, 2.0e-7 }, { "double", 64, true, false, false, 2.0e-7 } };
        for (const auto& f : formats)
        {
            Bench b = plain(); const bool ok = b.load (write ("format.wav", wavBytes ({ h, h2 }, 48000, f.bits, f.isFloat, f.ext, f.junk)));
            Signal l = impulse (900), r = l; run (*b.fx, l, r, 100);
            double worst = ok ? 0 : 1; for (size_t i = 0; i < 700; ++i) worst = std::max ({ worst, (double) std::abs (l[i] - h[i]), (double) std::abs (r[i] - h2[i]) });
            between ((std::string ("largest error of the response, ") + f.name).c_str(), worst, 0, f.limit);
        }
    }
    { // against direct convolution
        const Signal h = noise (60000, 0.1, 3, 20000), h2 = noise (60000, 0.1, 4, 15000), x = noise (150000, 0.5, 5), x2 = noise (150000, 0.5, 6);
        Bench b = plain(); b.load (writeWav ("long.wav", { h, h2 }, 48000));
        Signal l = x, r = x2; run (*b.fx, l, r, 0);
        between ("stereo response of 1.25 s against direct convolution, dB", std::max (errorDb ([&] (size_t i) { return convolveAt (h, x, i); }, l, 0, 150000, 577), errorDb ([&] (size_t i) { return convolveAt (h2, x2, i); }, r, 0, 150000, 577)), -200, -115);
        between ("first sample out over first sample in, over h[0]", l[0] / ((double) x[0] * h[0]), 0.999999, 1.000001);
        between ("reported latency", b.fx->latencySamples(), 0, 0); between ("reported tail, s", b.fx->tailSeconds(), 1.25, 1.25);
        b.fx->reset(); Signal l2 = x, r2 = x2; run (*b.fx, l2, r2, 64);
        between ("again after reset and with other block sizes, dB", errorDb (l, l2), -200, -115);
        Bench m = plain(); m.load (writeWav ("longmono.wav", { h }, 48000)); Signal a = x, c = x; run (*m.fx, a, c, 0);
        between ("mono response, same signal on both sides, dB", errorDb ([&] (size_t i) { return convolveAt (h, x, i); }, a, 0, 150000, 577), -200, -115);
        yes ("both sides come out identical", a == c);
    }
    { // ten seconds, and what is longer than that
        const Signal h = noise (480000, 0.02, 7, 150000), x = noise (700000, 0.5, 8);
        Bench b = plain(); b.load (writeWav ("ten.wav", { h }, 48000)); Signal l = x, r = x; run (*b.fx, l, r, 256);
        between ("10 s response against direct convolution, dB", errorDb ([&] (size_t i) { return convolveAt (h, x, i); }, l, 1000, 700000, 23011), -200, -110);
        Bench c = plain(); yes ("a 12 s file loads", c.load (writeWav ("twelve.wav", { noise (576000, 0.02, 9) }, 48000))); between ("  and is cut to, s", c.fx->tailSeconds(), 10, 10);
    }
    // Other sample rates, with responses that are known at every point in time: a tone burst,
    // which fits into the band of all of them, and a tone that starts at once and dies away.
    for (int from : { 22050, 44100, 88200, 96000, 192000, 44056 })
        for (int kind = 0; kind < 2; ++kind)
        {
            if (kind == 1 && from < 44000) continue; // its start reaches beyond 11 kHz
            const auto sampled = [kind] (double hz, double seconds)
            {
                Signal h ((size_t) (hz * seconds));
                for (size_t i = 0; i < h.size(); ++i)
                {
                    const double t = (double) i / hz, shape = kind == 0 ? std::exp (-std::pow ((t - 0.01) / 0.0015, 2.0)) : t * 700.0 * std::exp (-t * 250.0);
                    h[i] = (float) (4000.0 / hz * shape * std::sin (2 * kPi * 1000.0 * t));
                }
                return h;
            };
            Bench b = plain(); b.load (writeWav ("rate.wav", { sampled (from, 0.08) }, from)); Signal l = impulse (3800), r = l; run (*b.fx, l, r, 128);
            between ((std::to_string (from) + (kind == 0 ? " Hz file at 48 kHz, tone burst, error in dB" : " Hz file at 48 kHz, sudden start, error in dB")).c_str(), errorDb (sampled (rate, 0.079), l), -200, kind == 0 ? -95 : -85);
        }
    // A response that starts with its loudest sample has nothing in front for the filter to ring into.
    for (const auto& [from, host] : { std::pair { 44100, 48000 }, std::pair { 48000, 96000 }, std::pair { 48000, 44100 } })
    {
        Bench b = plain (host); b.load (writeWav ("click.wav", { { 1.0f, 0.0f, 0.0f, 0.0f } }, from)); Signal l = impulse (2000), r = l; run (*b.fx, l, r, 0); double worst = 0;
        for (double f = 50; f < 16000; f *= 1.2) { double re = 0, im = 0; for (size_t i = 0; i < l.size(); ++i) { re += l[i] * std::cos (2 * kPi * f * (double) i / host); im += l[i] * std::sin (2 * kPi * f * (double) i / host); } worst = std::max (worst, std::abs (gainToDb (std::hypot (re, im)))); }
        between (("single click, " + std::to_string (from) + " to " + std::to_string (host) + " Hz: level error to 16 kHz, dB").c_str(), worst, 0, 0.1);
    }
    { // two responses
        const Signal a = noise (3000, 0.5, 10, 500); Signal late (37, 0.0f); late.insert (late.end(), a.begin(), a.end());
        const auto fa = writeWav ("a.wav", { a }, 48000), fl = writeWav ("late.wav", { late }, 48000);
        const Signal x = noise (20000, 0.5, 11);
        for (int order = 0; order < 2; ++order)
        {
            Bench b = plain(); b.set ("align", 1); b.set ("blend", 50); b.load (order ? joinImpulsePaths (fl, fa) : joinImpulsePaths (fa, fl));
            Signal l = x, r = x; run (*b.fx, l, r, 0); const Signal& want = order ? late : a;
            between (order ? "second file 37 samples early: distance found, ms" : "second file 37 samples late: distance found, ms", b.fx->readout (1), (order ? -37.5 : 36.5) / 48.0, (order ? -36.5 : 37.5) / 48.0);
            between ("  aligned mix against the first one alone, dB", errorDb ([&] (size_t i) { return convolveAt (want, x, i); }, l, 0, 20000, 13), -200, -115);
            b.set ("flip", 1); Signal l2 = x, r2 = x; run (*b.fx, l2, r2, 0);
            between ("  one of them flipped: what is left, dB", gainToDb (largestStep (l2, 8000, 20000)), -200, -110);
        }
        Bench b = plain(); b.set ("blend", 25); b.set ("offset", 1.0); b.load (joinImpulsePaths (fa, fl)); Signal l = x, r = x; run (*b.fx, l, r, 0);
        const auto shifted = [&] (int by, double blend) { return errorDb ([&] (size_t i) { return (1 - blend) * convolveAt (a, x, i) + (i >= (size_t) by ? blend * convolveAt (late, x, i - (size_t) by) : 0.0); }, l, 0, 20000, 13); };
        between ("no alignment, second one 1 ms later, blend 25 %, dB", shifted (48, 0.25), -200, -115);
        yes ("one path removes the second response", b.load (fa) && splitImpulsePaths (joinImpulsePaths ("x", "y")).second == "y");
        yes ("a second path without a first one is refused", ! b.load ("\n" + fa));
    }
    { // level match
        const Signal h = noise (4000, 0.5, 12, 700); Signal quiet = h; for (auto& v : quiet) v *= 0.03f;
        double level[2]; int k = 0;
        for (const auto& f : { h, quiet }) { Bench b = plain(); b.set ("match", 1); b.load (writeWav ("m.wav", { f }, 48000)); Signal l = noise (48000, 0.5, 13), r = l; run (*b.fx, l, r, 256); double e = 0; for (float v : l) e += v * v; level[k++] = 10 * std::log10 (e); }
        between ("30 dB quieter file with level match: difference, dB", level[0] - level[1], -0.01, 0.01);
        // Equal energy per octave in, the same energy out: weigh the response's own spectrum.
        Bench b = plain(); b.set ("match", 1); b.load (writeWav ("m.wav", { h }, 48000)); Signal l = impulse (4800), r = l; run (*b.fx, l, r, 256); double sum = 0, w = 0;
        for (double f = 50; f <= 10000; f += 10) { double re = 0, im = 0; for (size_t i = 0; i < l.size(); ++i) { re += l[i] * std::cos (2 * kPi * f * (double) i / rate); im += l[i] * std::sin (2 * kPi * f * (double) i / rate); } sum += (re * re + im * im) / f; w += 1 / f; }
        between ("gain for a signal with equal energy per octave, dB", 10 * std::log10 (sum / w), -0.1, 0.1);
    }
    { // filters, pan, level
        Bench b = plain(); const Signal x = noise (9000, 0.5, 14), x2 = noise (9000, 0.5, 15); Signal l = x, r = x2; run (*b.fx, l, r, 0);
        between ("without a file and at its defaults: change, dB", std::max (errorDb (x, l), errorDb (x2, r)), -200, -140);
        b.set ("lowcut", 100); b.set ("highcut", 5000); Signal t = sine (48000, rate, 100, 0.5), u = t; run (*b.fx, t, u, 64); between ("low cut at its frequency, dB", toneDb (t, rate, 100, 24000) - gainToDb (0.5), -3.05, -2.97);
        t = sine (48000, rate, 5000, 0.5); u = t; run (*b.fx, t, u, 64); between ("high cut at its frequency, dB", toneDb (t, rate, 5000, 24000) - gainToDb (0.5), -3.05, -2.97);
        t = sine (48000, rate, 25, 0.5); u = t; run (*b.fx, t, u, 64); between ("low cut two octaves below, dB", toneDb (t, rate, 25, 24000) - gainToDb (0.5), -24.3, -23.9);
        b.set ("lowcut", 20); b.set ("highcut", 20000); b.set ("pan", -100); b.set ("level", -6); t = sine (48000, rate, 1000, 0.5); u = t; run (*b.fx, t, u, 64);
        between ("panned left, level -6 dB: left, dB", toneDb (t, rate, 1000, 24000) - gainToDb (0.5), -3.0, -2.98); between ("  right, dB", toneDb (u, rate, 1000, 24000), -200, -120);
    }
    { // changing files while playing
        Bench b = plain(); const auto up = writeWav ("up.wav", { { 1.0f } }, 48000), down = writeWav ("down.wav", { { -1.0f } }, 48000); b.load (up);
        Signal l = sine (96000, rate, 110, 1.0), r = l; run (*b.fx, l, r, 64, 0, 24000); b.load (down); run (*b.fx, l, r, 64, 24000, 48000); b.fx->collectGarbage(); b.load (up); run (*b.fx, l, r, 64, 48000, 96000);
        const double steady = largestStep (l, 5000, 23000);
        between ("largest step while swapping a response for its opposite", largestStep (l, 23000, 96000), 0, steady + 0.0025); std::printf ("      (a steady tone has %.5f, a hard switch up to 2)\n", steady);
        between ("  the new one is really there", errorDb (sine (48000, rate, 110, -1.0), Signal (l.begin(), l.begin() + 48000), 30000), -200, -90);
    }
    { // files that cannot be used
        Bench b = plain(); const Signal h = noise (500, 0.5, 16), x = noise (3000, 0.5, 17); b.load (writeWav ("good.wav", { h }, 48000));
        auto good = wavBytes ({ h }, 48000, 16, false); auto alaw = good; alaw[20] = 6; auto block = good; block[32] = 7;
        yes ("missing file is refused", ! b.load (utf8 (folder / "nothing.wav"))); says ("  message", b.error, "does not exist");
        yes ("text file is refused", ! b.load (write ("text.wav", "this is not audio at all"))); says ("  message", b.error, "not a WAV");
        yes ("empty file is refused", ! b.load (write ("empty.wav", ""))); says ("  message", b.error, "not a WAV");
        yes ("header only is refused", ! b.load (write ("short.wav", good.substr (0, 30)))); says ("  message", b.error, "damaged");
        yes ("no audio is refused", ! b.load (write ("nodata.wav", good.substr (0, 44)))); says ("  message", b.error, "no audio");
        yes ("compressed file is refused", ! b.load (write ("alaw.wav", alaw))); says ("  message", b.error, "compressed");
        yes ("contradicting header is refused", ! b.load (write ("block.wav", block))); says ("  message", b.error, "damaged");
        yes ("four channels are refused", ! b.load (writeWav ("four.wav", { h, h, h, h }, 48000))); says ("  message", b.error, "4 channels");
        yes ("silence is refused", ! b.load (writeWav ("silent.wav", { Signal (100, 0.0f) }, 48000))); says ("  message", b.error, "silence");
        yes ("a bad second file is refused", ! b.load (joinImpulsePaths (utf8 (folder / "good.wav"), utf8 (folder / "text.wav"))));
        Signal l = x, r = x; run (*b.fx, l, r, 0); between ("after all that the first file still plays, dB", errorDb ([&] (size_t i) { return convolveAt (h, x, i); }, l, 0, 3000), -200, -115);
        yes ("a file that was cut off while recording still loads", b.load (write ("cut.wav", good.substr (0, 700))));
        yes ("Korean file name", b.load (write (std::u8string (u8"\uC575\uD504 \uCE90\uBE44\uB2DB.wav"), good)));
        yes ("no path: the block passes the signal on", b.load ("")); b.fx->collectGarbage(); l = x; r = x; b.fx->reset(); run (*b.fx, l, r, 0); between ("  change, dB", errorDb (x, l), -200, -140);
    }
    { // the end of a long decay must not become slow
        Bench b (reg, kIr, rate); b.set ("lowcut", 30); b.set ("highcut", 9000); b.set ("blend", 0); Signal l = noise (4800, 0.5, 24), r = l; run (*b.fx, l, r, 64); for (int i = 0; i < 40; ++i) { l.assign (48000, 0.0f); r = l; run (*b.fx, l, r, 64); }
        double busy = 1e9, quiet = 1e9; const auto time = [&] (float level) { Signal u (96000, level), v = u; const auto t = std::chrono::steady_clock::now(); run (*b.fx, u, v, 64); return std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count(); };
        for (int i = 0; i < 5; ++i) quiet = std::min (quiet, time (0.0f)); for (int i = 0; i < 5; ++i) busy = std::min (busy, time (0.1f));
        between ("40 s after the last sound: time needed, relative to playing", quiet / busy, 0, 1.3);
    }
    for (double seconds : { 0.2, 10.0 })
    {
        const auto n = (size_t) (seconds * rate); Bench b (reg, kIr, rate);
        const auto files = joinImpulsePaths (writeWav ("c1.wav", { noise (n, 0.02, 18), noise (n, 0.02, 19) }, 48000), writeWav ("c2.wav", { noise (n, 0.02, 20), noise (n, 0.02, 22) }, 48000));
        const auto t = std::chrono::steady_clock::now(); b.load (files); std::printf ("      loading both files: %.0f ms\n", 1000 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count());
        double worst = 0; { Signal l = noise (700000, 0.1, 23), r = l; run (*b.fx, l, r, 256); }
        const double p = cpuPercent (*b.fx, rate, 64, true, &worst);
        between ((std::string ("CPU, two stereo responses of ") + (seconds < 1 ? "0.2 s" : "10 s") + ", 64 samples, %").c_str(), p, 0, 6); between ("  the most expensive block, % of its time", worst, 0, 30);
    }
}

// ======================================================================================
void testCapture (const Registry& reg)
{
    std::printf ("\nNeural captures\n");
    const double rate = 48000.0;
    // Levels off, so that what comes out is what the model made.
    const auto plain = [&] (double hz = 48000.0) { Bench b (reg, kNam, hz); b.set ("match", 0); b.set ("calibrate", 0); return b; };
    const auto file = [] (const char* name, const json& m) { return write (name, m.dump()); };
    const Signal x = noise (12000, 0.7, 50);

    { // known answers
        const Signal taps = noise (300, 0.3, 51); Bench b = plain(); yes ("Linear loads", b.load (file ("linear.nam", linear (taps)))); Signal l = x, r = x; run (*b.fx, l, r, 0);
        between ("Linear against direct convolution, dB", errorDb ([&] (size_t i) { return convolveAt (taps, x, i); }, l, 0, x.size(), 7), -200, -110);
        const Signal many = noise (5000, 0.05, 52); b.load (file ("linear2.nam", linear (many))); b.fx->reset(); l = x; r = x; run (*b.fx, l, r, 0);
        between ("Linear with 5000 taps (the library's FFT), dB", errorDb ([&] (size_t i) { return convolveAt (many, x, i); }, l, 0, x.size(), 7), -200, -100);

        const WaveNet small ({ { 4, 3, false, { 1, 2, 4, 8 } }, { 3, 1, true, { 1, 3, 9 } } }, 0.6, 53); const auto want = small.compute (x);
        Bench w = plain(); yes ("small WaveNet loads", w.load (file ("small.nam", small.file()))); l = x; r = x; run (*w.fx, l, r, 0);
        between ("small WaveNet against its equations, dB", errorDb ([&] (size_t i) { return want[i]; }, l, 0, x.size()), -200, -105);
        const Lstm net (2, 5); const auto want2 = net.compute (x, 30000);
        Bench t = plain(); yes ("LSTM loads", t.load (file ("lstm.nam", net.file()))); l = x; r = x; run (*t.fx, l, r, 0);
        between ("LSTM against its equations, dB", errorDb ([&] (size_t i) { return want2[i]; }, l, 0, x.size()), -200, -105);
    }
    json convnet = model ("ConvNet", { { "channels", 4 }, { "dilations", { 1, 2, 4, 8 } }, { "batchnorm", true }, { "activation", "ReLU" } }, noise (0, 0, 1));
    { size_t n = 0; for (int i = 0; i < 4; ++i) n += (size_t) (2 * (i ? 4 : 1) * 4 + 4 * 4 + 1); auto w = noise (n + 5, 0.5, 54); size_t at = 0; for (int i = 0; i < 4; ++i) { at += (size_t) (2 * (i ? 4 : 1) * 4); for (size_t k = 0; k < 4; ++k) w[at + 4 + k] = 1.0f + 0.1f * (float) k; at += 17; w[at - 1] = 1.0e-5f; } convnet["weights"] = w; }
    json chain = model ("Sequential", { { "models", json::array ({ linear (noise (20, 0.4, 55)), convnet, Lstm (1, 4).file() }) } }, {}); chain["version"] = "0.7.0";
    json gated = WaveNet ({ { 4, 1, true, { 1, 2, 4 } } }, 0.5, 56).file(); { auto& a = gated["config"]["layers"][0]; a["gated"] = true; gated["weights"] = noise ((size_t) (4 + 3 * (3 * 4 * 8 + 8 + 8 + 16 + 4) + 5 + 1), 0.5, 57); }
    json slim = WaveNet ({ { 6, 1, true, { 1, 2, 4, 8, 16 } } }, 0.4, 58).file(); slim["config"]["layers"][0]["slimmable"] = { { "method", "slice_channels_uniform" }, { "kwargs", { { "allowed_channels", { 2, 4, 6 } } } } }; slim["version"] = "0.7.0";
    json wideHead = slim; { auto& a = wideHead["config"]["layers"][0]; a.erase ("head_size"); a.erase ("head_bias"); a["head"] = { { "out_channels", 1 }, { "kernel_size", 3 }, { "bias", true } }; for (int i = 0; i < 12; ++i) wideHead["weights"].insert (wideHead["weights"].end() - 2, 0.1); }
    json second = sizes (secondGeneration (3), secondGeneration (8));

    { // against the library called directly
        struct Case { const char* name; const json* m; double size; } cases[] { { "gated WaveNet", &gated, 1 }, { "ConvNet", &convnet, 1 }, { "Sequential of three kinds", &chain, 1 }, { "slimmable WaveNet, full", &slim, 1 }, { "slimmable WaveNet, middle", &slim, 0.5 }, { "slimmable WaveNet, smallest", &slim, 0 }, { "slimmable WaveNet with a 3-tap head", &wideHead, 1 }, { "second generation, 8 wide", &second, 1 }, { "second generation, 3 wide", &second, 0.2 } };
        for (const auto& c : cases)
        {
            Bench b = plain(); b.set ("size", 100 * c.size); const bool ok = b.load (file ("case.nam", *c.m)); if (! ok) std::printf ("      %s\n", b.error.c_str());
            Signal l = x, r = x; run (*b.fx, l, r, 0); between ((std::string (c.name) + " against the library alone, dB").c_str(), ok ? errorDb (direct (*c.m, x, c.size), l) : 0, -200, -110);
        }
        Bench h = plain(); h.set ("size", 10); h.load (file ("widehead.nam", wideHead)); Signal u = x, v = x; run (*h.fx, u, v, 0); h.fx->collectGarbage(); between ("a layout that cannot be made smaller plays at full size, dB", errorDb (direct (wideHead, x), u), -200, -110);
        const auto big = standardWaveNet(); between ("weights of the common WaveNet size", (double) big.w.size(), 13802, 13802);
        Bench b = plain(); b.load (file ("standard.nam", big.file())); Signal l = x, r = x; run (*b.fx, l, r, 0); between ("standard WaveNet against the library alone, dB", errorDb (direct (big.file(), x), l), -200, -100);
        const auto want = big.compute (Signal (x.begin(), x.begin() + 4000)); between ("standard WaveNet against its equations, dB", errorDb ([&] (size_t i) { return want[i]; }, l, 0, 4000), -200, -100);
        std::printf ("      \"%s\"\n", dynamic_cast<FileEffect&> (*b.fx).describeResource().c_str());

        Signal l2 = x, r2 = x; b.fx->reset(); run (*b.fx, l2, r2, 128); between ("the same after reset, without waiting, dB", errorDb (l, l2), -200, -100);
        // The size is changed by the control thread's timer.
        Bench s = plain(); s.load (file ("sizes.nam", second)); s.set ("size", 0); Signal a (24000, 0.0f), c = a; std::copy (x.begin(), x.end(), a.begin() + 12000); c = a; const Signal in = a;
        run (*s.fx, a, c, 64, 0, 2000); s.fx->collectGarbage(); run (*s.fx, a, c, 64, 2000, 24000); between ("size changed while playing, dB against the library", errorDb (direct (second, in, 0.0), a, 12000), -200, -90);
        between ("  size shown", s.fx->readout (3), 1, 1);
    }
    { // levels
        auto m = linear ({ 0.5f }); m["metadata"] = { { "input_level_dbu", 18.0 }, { "output_level_dbu", 9.0 }, { "loudness", -25.0 } };
        const double ours = 20 * std::log10 (kFullScaleVolts / std::sqrt (2.0) / 0.7745967); std::printf ("      full scale here is %.3f dBu\n", ours);
        const auto gain = [&] (double calibrate, double match, double in, double out) { Bench b (reg, kNam, rate); b.set ("calibrate", calibrate); b.set ("match", match); b.set ("input", in); b.set ("output", out); b.load (file ("levels.nam", m)); Signal l = sine (24000, rate, 1000, 0.1), r = l; run (*b.fx, l, r, 64); return toneDb (l, rate, 1000, 12000) + 20 - gainToDb (0.5); };
        between ("uncorrected gain, dB", gain (0, 0, 0, 0), -0.001, 0.001);
        between ("calibration to a capture made at 18 dBu, dB", gain (1, 0, 0, 0) - (ours - 18), -0.001, 0.001);
        between ("loudness -25 brought to -18, dB", gain (0, 1, 0, 0), 6.999, 7.001);
        between ("true voltage of a capture with 9 dBu out, dB", gain (0, 2, 0, 0) - (9 - ours), -0.001, 0.001);
        between ("input +5 dB, output -7 dB", gain (0, 0, 5, -7), -2.001, -1.999);
        m["metadata"] = { { "input_level_dbu", nullptr }, { "loudness", "loud" } }; between ("unusable level data is ignored, dB", gain (1, 1, 0, 0), -0.001, 0.001);
    }
    { // tone and gate, on a wire
        const auto tone = [&] (const char* p, double db, double hz) { Bench b = plain(); b.set (p, db); Signal l = sine (48000, rate, hz, 0.1), r = l; run (*b.fx, l, r, 64); return toneDb (l, rate, hz, 24000) + 20; };
        between ("bass +9 dB at 20 Hz", tone ("bass", 9, 20), 8.5, 9.1); between ("  at 2 kHz", tone ("bass", 9, 2000), -0.1, 0.1);
        between ("middle -8 dB at 620 Hz", tone ("middle", -8, 620), -8.01, -7.99); between ("treble +6 dB at 15 kHz", tone ("treble", 6, 15000), 5.8, 6.1); between ("  at 200 Hz", tone ("treble", 6, 200), -0.1, 0.1);
        Bench flat = plain(); Signal l = x, r = x; run (*flat.fx, l, r, 0); between ("everything in the middle, no file: change, dB", errorDb (x, l), -200, -140);

        Bench b = plain(); b.set ("gate", -50); b.set ("release", 50); // hum at -60 dB, a note at -20 dB from 1 s to 2 s, hum again
        l = sine (144000, rate, 200, 0.001); const Signal note = sine (144000, rate, 200, 0.1); std::copy (note.begin() + 48000, note.begin() + 96000, l.begin() + 48000); r = l; const Signal in = l; run (*b.fx, l, r, 64);
        const auto part = [&] (size_t from, size_t to) { return toneDb (Signal (l.begin() + (std::ptrdiff_t) from, l.begin() + (std::ptrdiff_t) to), rate, 200, 0) - toneDb (Signal (in.begin() + (std::ptrdiff_t) from, in.begin() + (std::ptrdiff_t) to), rate, 200, 0); };
        between ("gate on hum 10 dB below the threshold, dB", part (24000, 48000), -200, -100); between ("  on the note, dB", part (50000, 95000), -0.001, 0.001);
        between ("  first 5 ms of the note, dB", part (48000, 48240), -4, 0); between ("  0.5 s after the note, dB", part (120000, 144000), -200, -60); between ("  largest step, no more than the note's own", largestStep (l, 0, 144000), 0, 1.05 * largestStep (note, 0, 144000));
        between ("  shown in the display, dB", b.fx->readout (0), -100, -60);
    }
    // Other sample rates. The wire shows what the conversion alone does.
    for (int host : { 44100, 88200, 96000, 192000, 32000, 47999 })
    {
        Bench b = plain (host); b.load (file ("wire.nam", wire (48000))); const int late = b.fx->latencySamples();
        const double top = 0.4 * std::min (host, 48000); Signal in ((size_t) host, 0.0f); for (double hz : { 100.0, 997.0, 5003.0, top }) { const auto s = sine (in.size(), host, hz, 0.2); for (size_t i = 0; i < in.size(); ++i) in[i] += s[i]; }
        Signal l = in, r = in; run (*b.fx, l, r, 0);
        between ((std::to_string (host) + " Hz host: reported delay, ms").c_str(), 1000.0 * late / host, 0.2, 2.5);
        between ("  input moved by exactly that delay, dB", errorDb ([&] (size_t i) { return (double) in[i - (size_t) late]; }, l, (size_t) host / 2, (size_t) host), -200, -80);
    }
    { // a capture at twice its rate, against the library at its own rate
        const WaveNet small ({ { 4, 3, false, { 1, 2, 4, 8 } }, { 3, 1, true, { 1, 3, 9 } } }, 0.35, 53); Signal in (96000, 0.0f), half (48000);
        for (double hz : { 110.0, 440.0, 1310.0 }) { const auto s = sine (in.size(), 96000, hz, 0.2); for (size_t i = 0; i < in.size(); ++i) in[i] += s[i]; }
        for (size_t i = 0; i < half.size(); ++i) half[i] = in[2 * i];
        const Signal want = direct (small.file(), half); Bench b = plain (96000); b.load (file ("small.nam", small.file())); const auto late = (size_t) b.fx->latencySamples(); Signal l = in, r = in; run (*b.fx, l, r, 0);
        double worst = 0, peak = 0; for (size_t i = 5000; i < 40000; ++i) { worst = std::max (worst, (double) std::abs (l[2 * i + late] - want[i])); peak = std::max (peak, (double) std::abs (want[i])); }
        between ("48 kHz capture in a 96 kHz host against the library, dB", gainToDb (worst / peak), -200, -75);
        Bench c = plain (96000); Signal taps = noise (50, 0.3, 60); c.load (file ("linear.nam", linear (taps))); between ("Linear adapts by itself: delay", c.fx->latencySamples(), 0, 0);
        b.fx->prepare (48000, 256); between ("the same block after a change of the host's rate: delay", b.fx->latencySamples(), 0, 0); l = half; r = half; run (*b.fx, l, r, 0); between ("  against the library, dB", errorDb (want, l), -200, -100);
    }
    { // two sides
        const auto net = WaveNet ({ { 4, 1, true, { 1, 2, 4, 8 } } }, 0.6, 61).file(); const auto f = file ("two.nam", net); const Signal y = noise (x.size(), 0.7, 62);
        Bench b = plain(); b.load (f); Signal l = x, r = y; run (*b.fx, l, r, 0); between ("different sides: left, dB", errorDb (direct (net, x), l), -200, -105); between ("  right, dB", errorDb (direct (net, y), r), -200, -105);
        Signal silent (500, 0.0f), l0 = silent, r0 = silent; l0.insert (l0.end(), x.begin(), x.end()); r0.insert (r0.end(), y.begin(), y.end()); Signal want = r0; b.fx->reset(); run (*b.fx, l0, r0, 0); between ("  right after silence, dB", errorDb (direct (net, want), r0), -200, -105);
        Bench m = plain(); m.set ("channels", 1); m.fx->reset(); m.load (f); Signal mid (x.size()); for (size_t i = 0; i < mid.size(); ++i) mid[i] = 0.5f * (x[i] + y[i]); l = x; r = y; run (*m.fx, l, r, 0); between ("mono: both sides get the middle, dB", errorDb (direct (net, mid), l), -200, -105); yes ("  and are identical", l == r);
        // A tone that turns stereo in the middle and back again.
        Bench c = plain(); c.load (f); l = sine (144000, rate, 150, 0.5); r = l; for (size_t i = 40000; i < 60000; ++i) r[i] = (float) (r[i] * (1.0 - 0.3 * std::sin (kPi * (double) (i - 40000) / 20000.0))); const Signal rin = r; run (*c.fx, l, r, 0);
        between ("turning stereo and back: largest step over a steady one", largestStep (r, 30000, 144000) / largestStep (r, 5000, 30000), 0, 1.02); between ("  right side once settled, dB", errorDb ([w = direct (net, rin)] (size_t i) { return (double) w[i]; }, r, 45000, 144000), -200, -90);
    }
    { // changing files while playing
        const auto up = file ("up.nam", linear ({ 1.0f })), down = file ("down.nam", linear ({ -1.0f })); Bench b = plain(); b.load (up); Signal l = sine (96000, rate, 110, 1.0), r = l;
        run (*b.fx, l, r, 64, 0, 24000); const double steady = largestStep (l, 5000, 23000); b.load (down); run (*b.fx, l, r, 64, 24000, 96000);
        between ("the first capture is there from the first sample, dB", errorDb (sine (24000, rate, 110, 1.0), l), -200, -120);
        between ("largest step while swapping a capture for its opposite", largestStep (l, 23000, 96000), 0, steady + 0.0045); std::printf ("      (a steady tone has %.5f, a hard switch up to 2)\n", steady);
        size_t back = 24000; for (size_t i = 24000; i < 30000; ++i) if (std::abs (l[i] + std::sin (2 * kPi * 110 * (double) i / rate)) > 1.0e-3) back = i; between ("  the new one is fully there after, ms", (double) (back - 24000) / 48.0, 5, 25);
    }
    { // files that cannot be used
        const WaveNet small ({ { 4, 3, false, { 1, 2 } }, { 3, 1, true, { 1, 3 } } }, 0.6, 63); const json good = small.file(); const auto f = file ("good.nam", good); Bench b = plain(); b.load (f); Signal l0 = x, r0 = x; run (*b.fx, l0, r0, 0);
        const auto refuse = [&] (const char* name, const std::string& bytes, const char* part) { const bool no = ! b.load (write ("bad.nam", bytes)); yes (name, no); says ("  message", b.error, part); };
        refuse ("half a file is refused", good.dump().substr (0, 400), "incomplete"); refuse ("a list is refused", "[1,2]", "not describe");
        auto m = good; m["weights"].erase (0); refuse ("one weight too few is refused", m.dump(), "needs"); m = good; m["weights"].push_back (0.1); refuse ("one weight too many is refused", m.dump(), "needs");
        m = good; m["architecture"] = "Transformer"; refuse ("an unknown architecture is refused", m.dump(), "Transformer"); m = good; m["version"] = "2.0.0"; refuse ("a future version is refused", m.dump(), "2.0.0");
        m = good; m["config"].erase ("head_scale"); refuse ("a missing entry is refused", m.dump(), "head_scale"); m = good; m["config"]["layers"][1]["input_size"] = 2; refuse ("sizes that do not fit are refused", m.dump(), "do not fit");
        m = model ("Linear", { { "receptive_field", 4 }, { "bias", false }, { "out_channels", 2 } }, noise (8, 0.1, 1)); refuse ("two outputs are refused", m.dump(), "one output"); yes ("a missing file is refused", ! b.load (utf8 (folder / "nothing.nam"))); says ("  message", b.error, "does not exist");
        // A recursive capture that explodes, inside a chain.
        auto wild = linear (std::vector<float> (3, 3.0e38f)); refuse ("a capture that explodes is refused", wild.dump(), "invalid numbers");
        b.fx->reset(); Signal l = x, r = x; run (*b.fx, l, r, 0); between ("after all that the first capture still plays, dB", errorDb (l0, l), -200, -100);
        yes ("Korean file name", b.load (write (std::u8string (u8"\uB0B4 \uC568\uD504.nam"), good.dump())));

        // Every entry of the description missing or replaced. Nothing may crash; what loads must play.
        int tried = 0, loaded = 0, bad = 0; json withFilm = good; auto& a = withFilm["config"]["layers"][0]; a["bottleneck"] = 4; a["layer1x1"] = { { "active", true }, { "groups", 1 } }; a["head1x1"] = { { "active", false }, { "out_channels", 3 }, { "groups", 1 } };
        a["gating_mode"] = "none"; a.erase ("gated"); a["slimmable"] = nullptr; a["conv_pre_film"] = { { "active", false }, { "shift", true }, { "groups", 1 } };
        for (const json& base : { withFilm, slim, Lstm (1, 3).file(), convnet, chain, sizes (linear ({ 1.0f }), linear ({ 0.5f, 0.1f })) })
        {
            json bare = base; std::function<void (json&)> thin = [&] (json& j) { if (j.is_object()) for (auto& [k, v] : j.items()) { if (k == "weights") v = 0; else thin (v); } else if (j.is_array()) for (auto& v : j) thin (v); }; thin (bare);
            std::vector<json::json_pointer> places; std::function<void (const json&, json::json_pointer)> walk = [&] (const json& j, json::json_pointer p) { if (! p.empty()) places.push_back (p); if (j.is_object()) for (auto& [k, v] : j.items()) walk (v, p / k); else if (j.is_array()) for (size_t i = 0; i < j.size(); ++i) walk (j[i], p / i); }; walk (bare, json::json_pointer());
            for (const auto& p : places)
                for (int kind = 0; kind < 9; ++kind)
                {
                    json m2 = base; static const json values[] { nullptr, -1, 0, 2, 1.0e9, "x", json::array(), json::object() };
                    if (kind < 8) m2[p] = values[kind]; else { auto& parent = m2[p.parent_pointer()]; if (parent.is_object()) parent.erase (p.back()); else parent.erase (parent.begin()); }
                    ++tried; if (! b.load (write ("fuzz.nam", m2.dump()))) { if (b.error.empty()) ++bad; continue; }
                    ++loaded; b.fx->reset(); Signal u (x.begin(), x.begin() + 600), v = u; run (*b.fx, u, v, 0); for (float s : u) if (! std::isfinite (s)) { ++bad; break; }
                    b.fx->collectGarbage();
                }
        }
        std::printf ("      %d damaged descriptions, %d of them still usable\n", tried, loaded); between ("without a message, or with invalid sound", bad, 0, 0);
    }
    { // cost
        Bench b (reg, kNam, rate); b.load (file ("standard.nam", standardWaveNet().file()));
        for (int block : { 32, 64, 128, 256 }) { double worst = 0; const double p = cpuPercent (*b.fx, rate, block, false, &worst); std::printf ("      standard WaveNet, 48 kHz, blocks of %3d: %.2f %% of one core, slowest block %.2f %%\n", block, p, worst); if (block == 128) between ("CPU, standard WaveNet, % of one core", p, 0, 12); }
        std::printf ("      the same with two different sides: %.2f %%\n", cpuPercent (*b.fx, rate, 128, true));
        { auto d = nam::get_dsp (standardWaveNet().file()); d->Reset (rate, 128); std::vector<NAM_SAMPLE> in (128), out (128); NAM_SAMPLE* i = in.data(); NAM_SAMPLE* o = out.data(); double best = 1e9; for (int t = 0; t < 4; ++t) { const auto s = std::chrono::steady_clock::now(); for (int k = 0; k < 375; ++k) { for (size_t q = 0; q < 128; ++q) in[q] = x[(size_t) k + q]; d->process (&i, &o, 128); } best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - s).count()); } std::printf ("      the library alone: %.2f %%\n", 100 * best); }
        b.load (file ("sizes.nam", second)); b.fx->collectGarbage(); std::printf ("      second generation, 8 wide: %.2f %%\n", cpuPercent (*b.fx, rate, 128, false)); b.set ("size", 0); b.fx->collectGarbage(); std::printf ("      second generation, 3 wide: %.2f %%\n", cpuPercent (*b.fx, rate, 128, false));
        Bench c (reg, kNam, 44100); c.load (file ("standard.nam", standardWaveNet().file())); std::printf ("      standard WaveNet in a 44.1 kHz host: %.2f %%\n", cpuPercent (*c.fx, 44100, 128, false));
        const auto t = std::chrono::steady_clock::now(); c.load (file ("standard.nam", standardWaveNet().file())); std::printf ("      loading it: %.0f ms\n", 1000 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count());
    }
}

// One thread plays without a pause while another loads files as fast as it can.
void testThreads (const Registry& reg)
{
    std::printf ("\nLoading while another thread plays\n");
    const std::vector<std::string> files[2] {
        { write ("t1.nam", linear ({ 1.0f }).dump()), write ("t2.nam", linear ({ -1.0f }).dump()), write ("t3.nam", sizes (linear ({ 1.0f }), linear ({ 0.5f })).dump()) },
        { writeWav ("t1.wav", { { 1.0f } }, 48000), writeWav ("t2.wav", { { -1.0f } }, 48000), joinImpulsePaths (utf8 (folder / "t1.wav"), utf8 (folder / "t2.wav")) } };
    for (int k = 0; k < 2; ++k)
    {
        Bench b (reg, k ? kIr : kNam, 48000); b.set ("match", 0);
        std::atomic<bool> stop { false }; std::atomic<int> loads { 0 }; double step = 0.0; int64_t played = 0; const long long before = bench::AudioCall::faults;
        std::thread audio ([&]
        {
            float last = 0; double phase = 0;
            while (! stop) { float l[64], r[64]; for (int i = 0; i < 64; ++i) { l[i] = r[i] = (float) std::sin (phase); phase += 2 * kPi * 110 / 48000; } Block a; a.left = l; a.right = r; a.numSamples = 64; { const bench::AudioCall watched; b.fx->process (a); } for (float v : l) { step = std::max (step, (double) std::abs (v - last)); last = v; } played += 64; }
        });
        const auto t = std::chrono::steady_clock::now(); dsp::Noise pick (9);
        while (std::chrono::steady_clock::now() - t < std::chrono::milliseconds (1500)) { b.load (files[k][(size_t) (1.499 * (pick.next() + 1.0))]); if (k == 0) b.set ("size", pick.next() > 0 ? 100 : 0); b.fx->collectGarbage(); ++loads; if (loads % 5 == 0) std::this_thread::sleep_for (std::chrono::milliseconds (1)); }
        stop = true; audio.join();
        std::printf ("      %d loads during %.0f s of sound\n", loads.load(), (double) played / 48000);
        between (k ? "impulse block: largest step (steady 0.0144)" : "capture block: largest step (steady 0.0144)", step, 0.0143, 0.0195); between ("  allocations, frees and locks on the audio thread", (double) (bench::AudioCall::faults - before), 0, 0);
    }
}
} // namespace

int main()
{
    const auto start = std::chrono::steady_clock::now();
    folder = fs::temp_directory_path() / ("mr-file-blocks-" + std::to_string (start.time_since_epoch().count()));
    fs::create_directories (folder);
    Registry reg; registerFileBlocks (reg);
    between ("blocks registered", (double) reg.all().size(), 2, 2);
    for (const auto& d : reg.all()) for (const auto& p : d->info.params) if (! (p.min <= p.def && p.def <= p.max && p.min < p.max)) yes (p.id.c_str(), false);
    testImpulse (reg);
    testCapture (reg);
    testThreads (reg);
    between ("allocations, frees and locks during any process() call", (double) bench::AudioCall::faults, 0, 0);
    std::error_code ec; fs::remove_all (folder, ec);
    std::printf ("\n%d checks, %d failed, %.1f s\n", total, failed, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
    return failed ? 1 : 0;
}
