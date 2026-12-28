// Measures the drum machine: where hits land to the sample, how the voices decay
// and what they contain, the balance between kits, retriggering, the sequencer's
// logic, and that the audio thread neither allocates nor depends on block sizes.
//
//   DrumTest                 all checks
//   DrumTest --trims         prints the table of kit levels for DrumKits.cpp
//   DrumTest --wav <folder>  writes every kit and every pattern as WAV files
#include "../Source/engine/DrumBus.h"
#include "../Source/engine/DrumKits.h"
#include "../Source/engine/DrumMachine.h"
#include "bench/AllocationHooks.h"

#include <atomic>
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <new>
#include <set>
#include <thread>

using namespace mr;
using namespace mr::drums;

namespace
{
constexpr double kPi = dsp::kPi;
int failed = 0, total = 0;

void between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total;
    if (! ok) ++failed;
    std::printf ("%s  %-62s %-11.6g range %.6g .. %.6g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
}
void check (const std::string& name, bool ok)
{
    ++total;
    if (! ok) ++failed;
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", name.c_str());
}
void title (const char* text) { std::printf ("\n%s\n", text); }

// ==================================================================================
// Rendering
struct Audio
{
    std::vector<float> l, r;
};

Audio render (DrumMachine& m, double seconds, double fs, int block, Transport t = {}, const std::function<void (int64_t)>& before = {})
{
    Audio a;
    const size_t n = (size_t)std::llround (seconds * fs);
    a.l.assign (n, 0.0f);
    a.r.assign (n, 0.0f);
    for (size_t i = 0; i < n;)
    {
        if (before) before ((int64_t)i);
        const int count = (int)std::min ((size_t)block, n - i);
        {
            const bench::AudioCall watched;
            m.process (a.l.data() + i, a.r.data() + i, count, t);
        }
        t.ppq += count * t.bpm / (60.0 * fs);
        i += (size_t)count;
    }
    return a;
}

// Everything that would blur a measurement of time or level is switched off.
void plain (DrumMachine& m)
{
    m.set (DrumParam::room, 0.0f);
    m.set (DrumParam::compRatio, 1.0f);
    m.set (DrumParam::compMakeup, 0.0f);
    m.set (DrumParam::humanize, 0.0f);
    m.setCrashAfterFill (false);
}

DrumPattern blank (DrumMeter meter = {}, int grid = 4, int bars = 1)
{
    auto p = DrumPattern::blank (meter, grid);
    p.id = "test";
    auto& s = p.sections[kVariationA];
    s.bars = bars;
    for (auto& t : s.tracks) t.length *= bars;
    return p;
}

// A voice that is over plays exact zeros, so the first sample that is not zero
// is the sample the stroke fell on.
std::vector<int64_t> onsets (const Audio& a, int64_t quiet = 48)
{
    std::vector<int64_t> out;
    int64_t zeros = quiet;
    for (size_t i = 0; i < a.l.size(); ++i)
    {
        const bool sound = a.l[i] != 0.0f || a.r[i] != 0.0f;
        if (sound && zeros >= quiet) out.push_back ((int64_t)i);
        zeros = sound ? 0 : zeros + 1;
    }
    return out;
}

// The shortest sound there is, so that hits stay apart: the rim of the small dry kit.
constexpr int kTick = kRim;
void shortest (DrumMachine& m)
{
    plain (m);
    m.selectKit (DrumMachine::findKit ("pocket"));
    m.set (kTick, DrumVoiceParam::decay, 20.0f);
}

double worstTiming (const std::vector<int64_t>& got, const std::vector<double>& wanted, double& count)
{
    count = (double)got.size() - (double)wanted.size();
    double worst = 0.0;
    for (size_t i = 0; i < std::min (got.size(), wanted.size()); ++i)
        worst = std::max (worst, std::abs ((double)got[i] - std::ceil (wanted[i] - 1.0e-6)));
    return worst;
}

// ==================================================================================
// Measuring
void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t b = n >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j ^= b;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        std::vector<std::complex<double>> w (len / 2);
        for (size_t k = 0; k < len / 2; ++k) w[k] = std::polar (1.0, -2.0 * kPi * (double)k / (double)len);
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w[k];
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
    }
}

struct Spectrum
{
    std::vector<double> power;
    double fs = 48000.0;
    size_t size = 0;
    Spectrum (const Audio& a, double rate, double from = 0.0, double seconds = 1.3, bool window = false) : fs (rate)
    {
        size = 65536;
        std::vector<std::complex<double>> f (size);
        const size_t start = (size_t)(from * fs), n = std::min ({ size, (size_t)(seconds * fs), a.l.size() - start });
        for (size_t i = 0; i < n; ++i)
            f[i] = 0.5 * (a.l[start + i] + a.r[start + i]) * (window ? 0.5 - 0.5 * std::cos (2.0 * kPi * (double)i / (double)n) : 1.0);
        fft (f);
        for (size_t i = 0; i < size / 2; ++i) power.push_back (std::norm (f[i]));
    }
    double hz (size_t i) const { return (double)i * fs / (double)size; }
    double band (double lo, double hi) const
    {
        double p = 1.0e-30;
        for (size_t i = 1; i < power.size(); ++i)
            if (hz (i) >= lo && hz (i) < hi) p += power[i];
        return p;
    }
    double share (double lo, double hi) const { return 10.0 * std::log10 (band (lo, hi) / band (20.0, 0.5 * fs)); }
    double centroid() const
    {
        double n = 0.0, d = 1.0e-30;
        for (size_t i = 10; i < power.size(); ++i)
        {
            n += hz (i) * power[i];
            d += power[i];
        }
        return n / d;
    }
    double peak (double lo, double hi) const // frequency of the strongest line, interpolated
    {
        size_t best = 0;
        for (size_t i = 1; i + 1 < power.size(); ++i)
            if (hz (i) >= lo && hz (i) <= hi && (best == 0 || power[i] > power[best])) best = i;
        if (best == 0) return 0.0;
        const double a = std::log (power[best - 1] + 1e-30), b = std::log (power[best] + 1e-30), c = std::log (power[best + 1] + 1e-30);
        return ((double)best + 0.5 * (a - c) / (a - 2.0 * b + c)) * fs / (double)size;
    }
    // Share of all energy in the strongest partial (40 Hz wide). Near 1: a beep.
    double beep() const
    {
        const double f = peak (30.0, 18000.0);
        return band (f - 20.0, f + 20.0) / band (20.0, 0.5 * fs);
    }
};

// Loudest 100 ms after the usual K weighting, in dB. Good enough to compare drums.
double loudness (const Audio& a, double fs, double window = 0.1)
{
    dsp::Biquad shelf[2], cut[2];
    for (auto& f : shelf) f.highShelf (fs, 1500.0, 0.707, 4.0);
    for (auto& f : cut) f.highpass (fs, 38.0, 0.5);
    const size_t w = (size_t)(window * fs);
    std::vector<double> p (a.l.size());
    double sum = 0.0, best = 1.0e-12;
    for (size_t i = 0; i < p.size(); ++i)
    {
        const double l = cut[0].process (shelf[0].process (a.l[i])), r = cut[1].process (shelf[1].process (a.r[i]));
        p[i] = l * l + r * r;
        sum += p[i];
        if (i >= w) sum -= p[i - w];
        best = std::max (best, sum / (double)w);
    }
    return 10.0 * std::log10 (best);
}

double peakOf (const Audio& a)
{
    double p = 0.0;
    for (size_t i = 0; i < a.l.size(); ++i) p = std::max ({ p, (double)std::abs (a.l[i]), (double)std::abs (a.r[i]) });
    return p;
}

// t60 from the slope of the backward-integrated energy between two levels.
double decayTime (const std::vector<double>& x, double fs, double from = -5.0, double to = -35.0)
{
    std::vector<double> e (x.size() + 1, 0.0);
    for (size_t i = x.size(); i-- > 0;) e[i] = e[i + 1] + x[i] * x[i];
    double n = 0, st = 0, sy = 0, stt = 0, sty = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double db = 10.0 * std::log10 (e[i] / e[0] + 1.0e-30);
        if (db > from) continue;
        if (db < to) break;
        const double t = (double)i / fs;
        ++n;
        st += t;
        sy += db;
        stt += t * t;
        sty += t * db;
    }
    return -60.0 * (n * stt - st * st) / (n * sty - st * sy);
}

Audio strike (const VoiceSpec& spec, double velocity, double seconds, double fs = 48000.0, uint32_t seed = 5, double tune = 1.0, double decay = 1.0)
{
    static const auto voice = std::make_unique<DrumVoice>();
    voice->prepare (fs, seed);
    voice->load (spec);
    voice->set (1.0, 0.0, tune, decay, 0.0);
    Audio a;
    const size_t n = (size_t)(seconds * fs);
    a.l.assign (n, 0.0f);
    a.r.assign (n, 0.0f);
    std::vector<float> x (n), y (n);
    voice->trigger (velocity);
    for (size_t i = 0; i < n; i += 256) voice->render (&a.l[i], &a.r[i], &x[i], &y[i], (int)std::min<size_t> (256, n - i));
    return a;
}

// What each sound should reach at full velocity when it is struck alone.
constexpr double kTargets[kNumDrumSounds] { -19.0, -20.0, -25.0, -22.0, -31.0, -26.5, -33.0, -21.0, -21.0, -21.0, -23.0, -29.0, -28.0, -32.0, -24.0,
    -24.0 };

double averageLoudness (const VoiceSpec& spec, double fs = 48000.0)
{
    double sum = 0.0;
    for (uint32_t seed = 1; seed <= 8; ++seed) sum += loudness (strike (spec, 1.0, 0.4, fs, seed * 4801), fs);
    return sum / 8.0;
}

void printTrims()
{
    std::printf ("constexpr float kTrims[kNumKits][kNumDrumSounds]\n{\n");
    for (int k = 0; k < kNumKits; ++k)
    {
        const Kit kit = buildKit (k);
        std::printf ("    {");
        for (size_t s = 0; s < kit.voices.size(); ++s)
            std::printf ("%s %.1ff", s ? "," : "", kTargets[s] - averageLoudness (kit.voices[s]) + kit.voices[s].trimDb);
        std::printf (" },\n");
    }
    std::printf ("};\n");
}

void writeWav (const std::string& path, const Audio& a, int fs)
{
    std::ofstream out (path, std::ios::binary);
    const auto word = [&out] (uint32_t v, int bytes)
    {
        for (int i = 0; i < bytes; ++i) out.put ((char)(v >> (8 * i) & 255u));
    };
    const uint32_t bytes = (uint32_t)a.l.size() * 4;
    out << "RIFF";
    word (36 + bytes, 4);
    out << "WAVEfmt ";
    word (16, 4);
    word (1, 2);
    word (2, 2);
    word ((uint32_t)fs, 4);
    word ((uint32_t)fs * 4, 4);
    word (4, 2);
    word (16, 2);
    out << "data";
    word (bytes, 4);
    for (size_t i = 0; i < a.l.size(); ++i)
        for (float v : { a.l[i], a.r[i] }) word ((uint32_t)(int32_t)std::lround (std::clamp (v, -1.0f, 1.0f) * 32767.0f) & 0xFFFFu, 2);
}

// ==================================================================================
void testTiming()
{
    title ("Timing, to the sample");
    double worst = 0.0, missing = 0.0;
    int runs = 0;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (double bpm : { 61.7, 120.0, 173.3 })
            for (int block : { 1, 64, 441, 1024 })
            {
                DrumMachine m;
                shortest (m);
                m.prepare (fs, block);
                auto p = blank();
                for (int s : { 0, 3, 4, 7, 10, 14 }) p.sections[kVariationA].tracks[kTick].steps[(size_t)s] = { 100 };
                m.selectPattern (m.addPattern (p));
                m.start();
                Transport t;
                t.bpm = bpm;
                const auto got = onsets (render (m, 6.0, fs, block, t));
                std::vector<double> want;
                for (int bar = 0;; ++bar)
                {
                    bool over = false;
                    for (int s : { 0, 3, 4, 7, 10, 14 })
                    {
                        const double at = (bar * 4.0 + s * 0.25) * 60.0 / bpm * fs;
                        if (std::ceil (at - 1e-6) >= 6.0 * fs)
                        {
                            over = true;
                            break;
                        }
                        want.push_back (at);
                    }
                    if (over) break;
                }
                double count = 0.0;
                worst = std::max (worst, worstTiming (got, want, count));
                missing = std::max (missing, std::abs (count));
                ++runs;
            }
    between ("largest error over " + std::to_string (runs) + " rates, tempos and block sizes, samples", worst, 0.0, 0.0);
    between ("missing or extra hits", missing, 0.0, 0.0);

    const double fs = 48000.0, bpm = 100.0, quarter = 60.0 / bpm * fs;
    const auto play = [&] (const DrumPattern& p, double quarters, int block = 128)
    {
        DrumMachine m;
        shortest (m);
        m.prepare (fs, block);
        m.selectPattern (m.addPattern (p));
        m.start();
        Transport t;
        t.bpm = bpm;
        return onsets (render (m, quarters * 60.0 / bpm, fs, block, t));
    };
    double count = 0.0;
    {
        auto p = blank();
        auto& s = p.sections[kVariationA].tracks[kTick].steps;
        s[0] = { 100, 100, 1, 25 };
        s[4] = { 100, 100, 1, -30 };
        s[8] = { 100, 100, 1, 50 };
        s[13] = { 100, 100, 1, -50 };
        const auto got = play (p, 8.0);
        std::vector<double> want;
        for (int b = 0; b < 2; ++b)
            for (double q : { 0.25 * 0.25, 1.0 - 0.3 * 0.25, 2.0 + 0.125, 3.25 - 0.125 }) want.push_back ((b * 4 + q) * quarter);
        between ("micro-timing, error in samples", worstTiming (got, want, count), 0.0, 0.0);
        between ("  hits too many", count, 0.0, 0.0);
    }
    {
        auto p = blank();
        p.swing = 62.0f;
        auto& s = p.sections[kVariationA].tracks[kTick].steps;
        for (size_t i = 0; i < 16; ++i) s[i] = { 100 };
        std::vector<double> want;
        for (int i = 0; i < 16; ++i) want.push_back ((i / 2 * 0.5 + (i % 2 ? 0.5 * 0.62 : 0.0)) * quarter);
        between ("62 % swing of sixteenths, error in samples", worstTiming (play (p, 4.0), want, count), 0.0, 0.0);
        between ("  hits too many", count, 0.0, 0.0);
        p.swing = 66.0f;
        p.swingUnit = 8;
        want.clear();
        for (int i = 0; i < 16; ++i)
        {
            const double beat = i / 4;
            const int k = i % 4;
            want.push_back ((beat + (k < 2 ? k * 0.33 : 0.66 + (k - 2) * 0.17)) * quarter);
        }
        between ("66 % swing of eighths, error in samples", worstTiming (play (p, 4.0), want, count), 0.0, 0.0);
        between ("  hits too many", count, 0.0, 0.0);
        p.sections[kVariationA].tracks[kTick].swing = 0;
        want.clear();
        for (int i = 0; i < 16; ++i) want.push_back (i * 0.25 * quarter);
        between ("a track that does not swing, error in samples", worstTiming (play (p, 4.0), want, count), 0.0, 0.0);
    }
    {
        auto p = blank ({}, 1);
        auto& s = p.sections[kVariationA].tracks[kTick];
        s.length = 4;
        std::vector<double> want;
        for (int i = 0; i < 4; ++i)
        {
            const int r = i + 2;
            s.steps[(size_t)i] = { 100, 100, (uint8_t)r };
            for (int j = 0; j < r; ++j) want.push_back ((i + (double)j / r) * quarter);
        }
        between ("ratchets of 2, 3, 4 and 5, error in samples", worstTiming (play (p, 4.0), want, count), 0.0, 0.0);
        between ("  hits too many", count, 0.0, 0.0);
    }
    {
        auto p = blank ({}, 3);
        auto& s = p.sections[kVariationA].tracks[kTick];
        for (size_t i = 0; i < 12; ++i) s.steps[i] = { 100 };
        std::vector<double> want;
        for (int i = 0; i < 24; ++i) want.push_back (i / 3.0 * quarter);
        between ("triplet grid over two bars, error in samples", worstTiming (play (p, 8.0), want, count), 0.0, 0.0);
        between ("  hits too many", count, 0.0, 0.0);
        p.swing = 70.0f;
        between ("  swing leaves triplets alone, error in samples", worstTiming (play (p, 8.0), want, count), 0.0, 0.0);
    }
    {
        // Tracks of 5 and 7 steps over a 16-step bar meet again after 35 steps.
        auto p = blank();
        auto& a = p.sections[kVariationA].tracks[kTick];
        auto& b = p.sections[kVariationA].tracks[kClap];
        a.length = 5;
        a.steps[0] = { 100 };
        b.sound = kTick;
        b.length = 7;
        b.steps[0] = { 100 };
        const auto got = play (p, 17.5);
        std::set<int> want;
        for (int i = 0; i < 70; ++i)
            if (i % 5 == 0 || i % 7 == 0) want.insert (i);
        std::vector<double> times;
        for (int i : want) times.push_back (i * 0.25 * quarter);
        between ("5 against 7 steps, error in samples", worstTiming (got, times, count), 0.0, 0.0);
        between ("  hits too many", count, 0.0, 0.0);
    }
    for (const char* text : { "7/8", "5/4", "11/8:3+3+3+2", "13/16" })
    {
        DrumMeter meter;
        drumMeterFromText (text, meter);
        auto p = blank (meter, meter.unit == 16 ? 4 : 2);
        p.sections[kVariationA].tracks[kTick].steps[0] = { 100 };
        std::vector<double> want;
        for (double q = 0.0; q < 5 * meter.quarters() - 1e-9; q += meter.quarters()) want.push_back (q * quarter);
        between (std::string ("bar lines in ") + text + ", error in samples", worstTiming (play (p, 5 * meter.quarters()), want, count), 0.0, 0.0);
        between ("  hits too many", count, 0.0, 0.0);
    }
    {
        // 64 steps, the longest track there is.
        auto p = blank ({}, 4, 4);
        auto& s = p.sections[kVariationA].tracks[kTick].steps;
        s[0] = s[63] = { 100 };
        between ("64-step track, error in samples", worstTiming (play (p, 32.0), { 0.0, 15.75 * quarter, 16.0 * quarter, 31.75 * quarter }, count),
            0.0, 0.0);
        between ("  hits too many", count, 0.0, 0.0);
    }
    {
        DrumMachine m;
        shortest (m);
        m.prepare (fs, 256);
        auto p = blank();
        for (size_t i = 0; i < 16; i += 2) p.sections[kVariationA].tracks[kTick].steps[i] = { 100 };
        m.selectPattern (m.addPattern (p));
        m.set (DrumParam::humanize, 100.0f);
        m.start();
        Transport t;
        t.bpm = bpm;
        const auto got = onsets (render (m, 60.0, fs, 256, t));
        double largest = 0.0, sum = 0.0;
        for (size_t i = 0; i < got.size(); ++i)
        {
            const double off = ((double)got[i] - (double)i * 0.5 * quarter) / fs * 1000.0;
            largest = std::max (largest, std::abs (off));
            sum += off;
        }
        between ("loose playing, largest deviation in ms", largest, 9.0, 12.05);
        between ("loose playing, average deviation in ms", sum / (double)got.size(), -1.5, 1.5);
        between ("loose playing, hits in 60 s", (double)got.size(), 200, 201); // the 201st may be early
    }
}

void testHost()
{
    title ("Following a host, to the sample");
    const double fs = 48000.0;
    const auto sixteenths = []
    {
        auto p = blank();
        for (size_t i = 0; i < 16; ++i) p.sections[kVariationA].tracks[kTick].steps[i] = { 100 };
        return p;
    };
    for (int block : { 32, 441, 1000 })
    {
        // A host that knows its position only to nine digits, starting in the middle of a bar.
        DrumMachine m;
        shortest (m);
        m.prepare (fs, block);
        m.setClock (DrumMachine::Clock::host);
        m.selectPattern (m.addPattern (sixteenths()));
        m.start();
        const double bpm = 133.7, from = 3.2, quarter = 60.0 / bpm * fs;
        std::vector<float> l ((size_t)fs * 6), r (l.size());
        Transport t;
        t.bpm = bpm;
        t.playing = true;
        for (size_t i = 0; i < l.size();)
        {
            const int n = (int)std::min ((size_t)block, l.size() - i);
            t.ppq = std::round ((from + (double)i / quarter) * 1.0e9) / 1.0e9;
            m.process (&l[i], &r[i], n, t);
            i += (size_t)n;
        }
        std::vector<double> want;
        for (int k = 13; (k * 0.25 - from) * quarter < (double)l.size(); ++k) want.push_back ((k * 0.25 - from) * quarter);
        double count = 0.0;
        const double worst = worstTiming (onsets ({ l, r }), want, count);
        between ("steady tempo, blocks of " + std::to_string (block) + ", error in samples", worst, 0.0, 0.0);
        between ("  hits too many", count, 0.0, 0.0);
    }
    {
        // The tempo rises from 90 to 180 bpm; inside each block it stands still, as hosts report it.
        DrumMachine m;
        shortest (m);
        m.prepare (fs, 256);
        m.setClock (DrumMachine::Clock::host);
        m.selectPattern (m.addPattern (sixteenths()));
        m.start();
        std::vector<float> l (256 * 1500), r (l.size());
        std::vector<double> want;
        Transport t;
        t.playing = true;
        double ppq = 0.0;
        int next = 0;
        for (size_t i = 0; i < l.size(); i += 256)
        {
            t.bpm = 90.0 + 90.0 * (double)i / (double)l.size();
            t.ppq = ppq;
            const double step = t.bpm / (60.0 * fs);
            for (; next * 0.25 < ppq + 256 * step - 1.0e-9; ++next)
                want.push_back ((double)i + std::max (0.0, std::ceil ((next * 0.25 - ppq) / step - 1.0e-6)));
            m.process (&l[i], &r[i], 256, t);
            ppq += 256 * step;
        }
        double count = 0.0;
        between ("tempo ramp, error in samples", worstTiming (onsets ({ l, r }), want, count), 0.0, 1.0);
        between ("  hits too many", count, 0.0, 0.0);
    }
    {
        // Two bars in a loop, ten times: the first beat must sound after every jump, once.
        auto p = blank ({}, 4, 1);
        for (int i : { 0, 4, 8, 12 }) p.sections[kVariationA].tracks[kTick].steps[(size_t)i] = { 100 };
        DrumMachine m;
        shortest (m);
        m.prepare (fs, 480);
        m.setClock (DrumMachine::Clock::host);
        m.selectPattern (m.addPattern (p));
        m.start();
        std::vector<float> l (192000 * 10), r (l.size());
        Transport t;
        t.playing = true;
        t.bpm = 120.0;
        for (size_t i = 0; i < l.size(); i += 480)
        {
            t.ppq = 8.0 + (double)(i % 192000) / 24000.0;
            m.process (&l[i], &r[i], 480, t);
        }
        std::vector<double> want;
        for (int i = 0; i < 80; ++i) want.push_back (i * 24000.0);
        double count = 0.0;
        between ("a looping host, error in samples", worstTiming (onsets ({ l, r }), want, count), 0.0, 0.0);
        between ("  hits too many", count, 0.0, 0.0);
    }
    {
        // Hours into a session rounding must not show yet.
        DrumMachine m;
        shortest (m);
        m.prepare (fs, 480);
        m.setClock (DrumMachine::Clock::host);
        m.selectPattern (m.addPattern (sixteenths()));
        m.start();
        std::vector<float> l (96000), r (l.size());
        Transport t;
        t.playing = true;
        t.bpm = 120.0;
        for (size_t i = 0; i < l.size(); i += 480)
        {
            t.ppq = 400000.0 + (double)i / 24000.0;
            m.process (&l[i], &r[i], 480, t);
        }
        std::vector<double> want;
        for (int i = 0; i < 16; ++i) want.push_back (i * 6000.0);
        double count = 0.0;
        between ("55 hours into the session, error in samples", worstTiming (onsets ({ l, r }), want, count), 0.0, 0.0);
        between ("  hits too many", count, 0.0, 0.0);
    }
}

void testBlockSizes()
{
    title ("The result does not depend on the block size");
    const double fs = 48000.0;
    for (int kit = 0; kit < kNumKits; ++kit)
    {
        Audio reference;
        double worst = 0.0;
        for (int block : { 480, 1, 37, 256, 4096 })
        {
            if (block == 1 && kit % 4 != 0) continue;
            DrumMachine m;
            m.set (DrumParam::room, 0.0f);
            m.prepare (fs, block);
            m.selectKit (kit);
            m.selectPattern (m.findPattern ("funk-sticky"));
            m.reset();
            m.start();
            Transport t;
            t.bpm = 131.7;
            const auto a = render (m, 4.0, fs, block, t);
            if (reference.l.empty())
            {
                reference = a;
                continue;
            }
            for (size_t i = 0; i < a.l.size(); ++i)
                worst = std::max ({ worst, (double)std::abs (a.l[i] - reference.l[i]), (double)std::abs (a.r[i] - reference.r[i]) });
        }
        between (std::string ("largest difference, ") + kitText (kit).name, worst, 0.0, 0.0);
    }
}

void testVoices()
{
    title ("Physics of the voices");
    const double fs = 48000.0;
    {
        double worst = 0.0;
        for (int i = 0; i < kNumHeadModes; ++i) worst = std::max (worst, std::abs (besselJ (headMode (i).m, headMode (i).zero)));
        between ("membrane modes are zeros of the Bessel functions", worst, 0.0, 1.0e-6);
        between ("J0 (1)", besselJ (0, 1.0), 0.7651976, 0.7651977);
        between ("J3 (4.2)", besselJ (3, 4.2), 0.4343942, 0.4343943);
    }
    {
        // One partial alone: frequency, decay and level against the closed form.
        VoiceSpec v;
        v.partials = { { 220.0f, 0.8f, 1.0f, 0.0f, 1.0f, 1.0f } };
        v.contactMs = 0.5f;
        v.contactCurve = 0.0f;
        v.scatter = 0.0f;
        v.curve = 1.0f;
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            const auto a = strike (v, 1.0, 2.0, rate);
            std::vector<double> x (a.l.begin(), a.l.end());
            const std::string at = " at " + std::to_string ((int)rate) + " Hz";
            between ("t60 of a 0.8 s partial" + at, decayTime (x, rate), 0.792, 0.808);
            between ("frequency of a 220 Hz partial" + at, Spectrum (a, rate).peak (100, 500), 219.7, 220.3);
            double sum2 = 0.0;
            for (double y : x) sum2 += y * y;
            const double level = std::sqrt (sum2 * 2.0 / rate * 2.0 * 6.907755 / 0.8), w = 2.0 * kPi * 220.0 * 0.0005;
            between ("level after a 0.5 ms contact, relative to 1 / (1 + w^2)" + at, level * (1.0 + w * w), 0.98, 1.02);
        }
    }
    {
        // The low tom of the studio kit rings on the frequencies of a round membrane.
        const Kit kit = buildKit (0);
        auto v = kit.voices[kTomLow];
        v.tension = 0.0f;
        v.scatter = 0.0f;
        for (auto& l : v.layers) l.source = LayerSpec::Source::none;
        const Spectrum s (strike (v, 0.6, 1.4), fs, 0.02, 1.3, true);
        const double base = s.peak (60, 95);
        between ("low tom, lowest mode in Hz", base, 78.0, 80.0);
        {
            // Struck on the circle where the second round mode stands still, it cannot sound.
            const auto level = [] (double strike)
            {
                double lowest = 0.0, second = 0.0;
                for (const auto& p : head ({ .hz = 100.0, .strike = strike }))
                {
                    if (std::abs (p.hz - 100.0) < 0.01) lowest = std::abs (p.pulse);
                    if (std::abs (p.hz - 100.0 * headMode (3).zero / headMode (0).zero) < 0.01) second = std::abs (p.pulse);
                }
                return second / lowest;
            };
            between ("mode (0,2) struck on its node, relative to the lowest", level (headMode (0).zero / headMode (3).zero), 0.0, 1.0e-6);
            between ("  struck in the centre", level (0.0), 0.1, 10.0);
        }
        for (int i : { 1, 2, 4 })
        {
            const double ratio = std::pow (headMode (i).zero / headMode (0).zero, 0.97);
            between ("low tom, mode " + std::to_string (i + 1) + " over the lowest, relative to theory",
                s.peak (base * ratio * 0.97, base * ratio * 1.03) / base / ratio, 0.985, 1.015);
        }
    }
    {
        // A stretched head starts sharp and settles; harder strokes start sharper.
        const Kit kit = buildKit (2);
        const auto pitch = [&] (double velocity)
        {
            const auto a = strike (kit.voices[kKick], velocity, 1.2);
            return std::pair (Spectrum (a, fs, 0.005, 0.06, true).peak (30, 120), Spectrum (a, fs, 0.35, 0.5, true).peak (30, 120));
        };
        const auto hard = pitch (1.0), soft = pitch (0.25);
        between ("rock kick, start over end when hit hard", hard.first / hard.second, 1.08, 1.6);
        between ("rock kick, start over end when hit softly", soft.first / soft.second, 0.95, 1.06);
        between ("rock kick, settled pitch in Hz", hard.second, 47.0, 51.5);
    }
    title ("Decay of the partials in every kit, measured against the tables");
    {
        double worst = 1.0;
        int count = 0;
        for (int k = 0; k < kNumKits; ++k)
        {
            const Kit kit = buildKit (k);
            for (const auto& voice : kit.voices)
            {
                if (voice.partials.empty()) continue;
                VoiceSpec v = voice;
                v.partials = { voice.partials.front() };
                v.partials[0].pulse = 1.0f;
                v.partials[0].burst = 0.0f;
                v.partials[0].left = v.partials[0].right = 1.0f;
                for (auto& l : v.layers) l.source = LayerSpec::Source::none;
                v.drive = v.crushHz = v.cutoffHz = 0.0f;
                v.tension = v.sweep = 0.0f;
                v.trimDb = 0.0f;
                v.pan = 0.0f;
                const double t60 = v.partials[0].t60;
                const auto a = strike (v, 1.0, std::min (t60 * 0.8, 4.0) + 0.02);
                std::vector<double> x (a.l.begin(), a.l.end());
                const double ratio = decayTime (x, fs, -3.0, -22.0) / t60;
                if (std::abs (std::log (ratio)) > std::abs (std::log (worst))) worst = ratio;
                ++count;
            }
        }
        between ("slowest partial of " + std::to_string (count) + " voices, worst ratio to the table", worst, 0.95, 1.05);
    }
    {
        const Kit kit = buildKit (0);
        const auto t60 = [&] (int sound, double decay)
        {
            const auto a = strike (kit.voices[(size_t)sound], 1.0, 6.0, fs, 5, 1.0, decay);
            std::vector<double> x (a.l.begin(), a.l.end());
            return decayTime (x, fs, -10, -40);
        };
        between ("studio kick, t60 in s", t60 (kKick, 1.0), 0.30, 0.50);
        between ("studio snare, t60 in s", t60 (kSnare, 1.0), 0.20, 0.42);
        between ("closed hat, t60 in s", t60 (kClosedHat, 1.0), 0.04, 0.12);
        between ("open hat, t60 in s", t60 (kOpenHat, 1.0), 0.6, 1.4);
        between ("low tom, t60 in s", t60 (kTomLow, 1.0), 0.8, 1.5);
        between ("crash, t60 in s", t60 (kCrash, 1.0), 1.8, 4.0);
        between ("ride, t60 in s", t60 (kRide, 1.0), 2.0, 4.5);
        between ("decay control at 50 %, low tom, ratio", t60 (kTomLow, 0.5) / t60 (kTomLow, 1.0), 0.47, 0.53);
        between ("decay control at 200 %, closed hat, ratio", t60 (kClosedHat, 2.0) / t60 (kClosedHat, 1.0), 1.75, 2.2);
        const double base = Spectrum (strike (kit.voices[kTomLow], 0.4, 1.3), fs, 0.1, 1.2, true).peak (60, 200),
                     up = Spectrum (strike (kit.voices[kTomLow], 0.4, 1.3, fs, 5, std::pow (2.0, 7.0 / 12.0)), fs, 0.1, 1.2, true).peak (60, 200);
        between ("tune control at +7 semitones, low tom, ratio", up / base, 1.488, 1.508);
    }
}

void testSpectra()
{
    title ("What the kits contain (energy per band relative to the whole, dB)");
    const double fs = 48000.0;
    double beepiest = 0.0, brightest = 1.0e9;
    std::string beepName, dullName;
    for (int k = 0; k < kNumKits; ++k)
    {
        const Kit kit = buildKit (k);
        const std::string name = kitText (k).name;
        const bool acoustic = k <= 5 || k == 8;
        const auto of = [&] (int s, double velocity = 1.0) { return Spectrum (strike (kit.voices[(size_t)s], velocity, 1.35), fs); };
        const auto kick = of (kKick), snare = of (kSnare), hat = of (kClosedHat), open = of (kOpenHat), crash = of (kCrash), low = of (kTomLow),
                   high = of (kTomHigh);
        between (name + ": kick below 160 Hz", kick.share (20, 160), -3.0, 0.0);
        between (name + ": snare above 1 kHz", snare.share (1000, 20000), -11.0, -0.5);
        between (name + ": closed hat above 3 kHz", hat.share (3000, 24000), -3.0, 0.0);
        between (name + ": closed hat below 300 Hz", hat.share (20, 300), -99.0, -15.0);
        between (name + ": crash centre of gravity in Hz", crash.centroid(), 2000, 16000);
        check (
            name + ": toms go down in pitch", high.peak (50, 600) > of (kTomMid).peak (50, 600) && of (kTomMid).peak (50, 600) > low.peak (50, 600));
        check (name + ": the open hat rings longer than the closed one",
            [&]
            {
                const auto a = strike (kit.voices[kOpenHat], 1, 1.0), b = strike (kit.voices[kClosedHat], 1, 1.0);
                const auto t = [&] (const Audio& x)
                {
                    std::vector<double> y (x.l.begin(), x.l.end());
                    return decayTime (y, fs, -5, -25);
                };
                return t (a) > 2.5 * t (b);
            }());
        if (! acoustic) continue;
        for (int s : { kSnare, kRim, kClosedHat, kOpenHat, kPedalHat, kTomHigh, kTomMid, kTomLow, kCrash, kRide, kCowbell, kHandHigh, kHandLow })
        {
            const double b = of (s).beep();
            if (b > beepiest)
            {
                beepiest = b;
                beepName = name + ' ' + drumSoundName (s);
            }
            if (s == kCowbell) continue;
            const double gain = of (s, 1.0).centroid() / of (s, 0.25).centroid();
            if (gain < brightest)
            {
                brightest = gain;
                dullName = name + ' ' + drumSoundName (s);
            }
        }
    }
    between ("acoustic voices: largest share of one partial (" + beepName + ")", beepiest, 0.0, 0.70);
    between ("acoustic voices: brightness hard over soft, smallest (" + dullName + ")", brightest, 1.0, 9.0);
}

void testBalance()
{
    title ("Balance");
    const double fs = 48000.0;
    double worst = 0.0;
    std::string who;
    std::vector<double> grooves, peaks;
    for (int k = 0; k < kNumKits; ++k)
    {
        const Kit kit = buildKit (k);
        for (size_t s = 0; s < kit.voices.size(); ++s)
        {
            const double off = averageLoudness (kit.voices[s]) - kTargets[s];
            if (std::abs (off) > std::abs (worst))
            {
                worst = off;
                who = std::string (kitText (k).name) + ' ' + drumSoundName ((int)s);
            }
        }
        DrumMachine m;
        m.prepare (fs, 256);
        m.selectKit (k);
        m.selectPattern (m.findPattern ("rock-eighth"));
        m.reset();
        m.start();
        const auto a = render (m, 8.0, fs, 256);
        grooves.push_back (loudness (a, fs, 4.0));
        peaks.push_back (peakOf (a));
        std::printf ("      %-16s groove %6.1f dB, peak %.2f\n", kitText (k).name, grooves.back(), peaks.back());
    }
    between ("single sounds, largest deviation from their target in dB (" + who + ")", worst, -1.0, 1.0);
    const auto [lo, hi] = std::minmax_element (grooves.begin(), grooves.end());
    between ("the same groove on all kits, loudest minus softest in dB", *hi - *lo, 0.0, 3.0);
    between ("highest peak of all grooves", *std::max_element (peaks.begin(), peaks.end()), 0.2, 0.95);
    {
        // The level of a stroke must not depend on the sample rate. What only the
        // higher rate can carry is not audible and does not count.
        const auto audible = [] (const VoiceSpec& v, double rate)
        {
            double sum = 0.0;
            for (uint32_t seed = 1; seed <= 12; ++seed)
            {
                auto a = strike (v, 1.0, 0.4, rate, seed * 977);
                dsp::Biquad f[4];
                for (auto& x : f) x.lowpass (rate, 14000.0, 0.707);
                for (size_t i = 0; i < a.l.size(); ++i)
                {
                    a.l[i] = (float)f[1].process (f[0].process (a.l[i]));
                    a.r[i] = (float)f[3].process (f[2].process (a.r[i]));
                }
                sum += loudness (a, rate);
            }
            return sum / 12.0;
        };
        double spread = 0.0;
        const Kit kit = buildKit (0);
        for (const auto& v : kit.voices) spread = std::max (spread, std::abs (audible (v, 96000.0) - audible (v, 44100.0)));
        between ("96 kHz against 44.1 kHz, largest difference in dB", spread, 0.0, 1.0);
    }
}

// ==================================================================================
// A click is a jump larger than what the old sound and a new stroke do by themselves.
void testRetrigger()
{
    title ("Retriggering and choking");
    const double fs = 48000.0;
    double worst = 0.0, worstTreble = -400.0, worstFeather = 0.0;
    std::string who, whose, feather;
    // The loudest thing above 8 kHz: where a click would hide under a deep drum.
    const auto treble = [] (const std::vector<float>& x, size_t from, size_t to)
    {
        dsp::Biquad a, b;
        a.highpass (48000.0, 8000.0, 0.54);
        b.highpass (48000.0, 8000.0, 1.31);
        double p = 0.0;
        for (size_t i = from >= 240 ? from - 240 : 0; i < to; ++i)
        {
            const double y = std::abs (b.process (a.process (x[i])));
            if (i >= from) p = std::max (p, y);
        }
        return p;
    };
    const auto voice = std::make_unique<DrumVoice>();
    for (int k = 0; k < kNumKits; ++k)
    {
        const Kit kit = buildKit (k);
        for (size_t s = 0; s < kit.voices.size(); ++s)
        {
            const auto& spec = kit.voices[s];
            // The steepest slope a fresh stroke has in its first 25 ms, over a few strokes.
            double natural = 0.0, naturalTreble = 0.0, level = 0.0;
            for (uint32_t seed = 1; seed <= 16; ++seed)
            {
                const auto a = strike (spec, 1.0, 0.025, fs, seed * 911);
                naturalTreble = std::max (naturalTreble, treble (a.l, 0, 240));
                level = std::max (level, peakOf (a));
                for (size_t i = 0; i < a.l.size(); ++i) natural = std::max (natural, (double)std::abs (a.l[i] - (i ? a.l[i - 1] : 0.0f)));
            }
            {
                // A stroke of almost no force on a ringing voice has to change almost nothing.
                Audio a[2];
                for (int i = 0; i < 2; ++i)
                {
                    voice->prepare (fs, 9);
                    voice->load (spec);
                    voice->set (1.0, 0.0, 1.0, 1.0, 0.0);
                    a[i].l.assign (2400, 0.0f);
                    a[i].r.assign (2400, 0.0f);
                    std::vector<float> x (2400), y (2400);
                    voice->trigger (1.0);
                    voice->render (a[i].l.data(), a[i].r.data(), x.data(), y.data(), 700);
                    if (i == 1) voice->trigger (0.004);
                    voice->render (&a[i].l[700], &a[i].r[700], &x[700], &y[700], 1700);
                }
                for (size_t i = 700; i < 2400; ++i)
                {
                    const double d = std::abs (a[0].l[i] - a[1].l[i]) / peakOf (a[0]);
                    if (d > worstFeather)
                    {
                        worstFeather = d;
                        feather = std::string (kitText (k).name) + ' ' + drumSoundName ((int)s);
                    }
                }
            }
            for (int gap : { 97, 480, 1111, 2400, 5003 })
            {
                voice->prepare (fs, 9);
                voice->load (spec);
                voice->set (1.0, 0.0, 1.0, 1.0, 0.0);
                const int n = gap * 3 + 480;
                std::vector<float> l ((size_t)n), r ((size_t)n), x ((size_t)n), y ((size_t)n);
                for (int i = 0; i < 3; ++i)
                {
                    voice->trigger (i == 1 ? 0.4 : 1.0);
                    voice->render (
                        &l[(size_t)(i * gap)], &r[(size_t)(i * gap)], &x[(size_t)(i * gap)], &y[(size_t)(i * gap)], i < 2 ? gap : gap + 480);
                }
                for (int i = 1; i < 3; ++i)
                {
                    const size_t at = (size_t)(i * gap);
                    double ringing = 0.0;
                    for (size_t j = at - 90; j < at; ++j) ringing = std::max (ringing, (double)std::abs (l[j] - l[j - 1]));
                    ringing *= 1.0 + spec.sweep; // a new stroke bends the old sound up as well, and faster is steeper
                    const double extra = dsp::gainToDb (
                        (treble (l, at, at + 240 < l.size() ? at + 240 : l.size()) - 1.25 * (naturalTreble + treble (l, at - 90, at))) / level);
                    if (extra > worstTreble)
                    {
                        worstTreble = extra;
                        whose = std::string (kitText (k).name) + ' ' + drumSoundName ((int)s);
                    }
                    for (size_t j = at; j < at + 48; ++j)
                    {
                        const double ratio = std::abs (l[j] - l[j - 1]) / (natural + ringing);
                        if (ratio > worst)
                        {
                            worst = ratio;
                            who = std::string (kitText (k).name) + ' ' + drumSoundName ((int)s);
                        }
                    }
                }
            }
        }
    }
    between ("slope after a retrigger over ringing plus first stroke (" + who + ")", worst, 0.0, 1.5);
    between ("treble above 8 kHz that neither explains, under the voice's peak in dB (" + whose + ")", worstTreble, -400.0, -60.0);
    between ("change made by a feather-light stroke on a ringing voice (" + feather + ")", worstFeather, 0.0, 0.01);

    for (int k : { 0, 2, 6, 7 })
    {
        DrumMachine m;
        plain (m);
        m.prepare (fs, 64);
        m.selectKit (k);
        m.reset();
        m.hit (kOpenHat, 1.0f);
        auto a = render (m, 0.15, fs, 64);
        const double before = peakOf ({ { a.l.end() - 960, a.l.end() }, { a.r.end() - 960, a.r.end() } });
        double slope = 0.0;
        for (size_t i = 4800; i < a.l.size(); ++i) slope = std::max (slope, (double)std::abs (a.l[i] - a.l[i - 1]));
        m.set (kPedalHat, DrumVoiceParam::level, -60.0f); // listen to the choking alone
        m.hit (kPedalHat, 1.0f);
        const auto b = render (m, 0.2, fs, 64);
        double jump = std::abs (b.l[0] - a.l.back());
        for (size_t i = 1; i < b.l.size(); ++i) jump = std::max (jump, (double)std::abs (b.l[i] - b.l[i - 1]));
        const std::string name = kitText (k).name;
        between (name + ": open hat 60 ms after the foot closes it, dB",
            dsp::gainToDb (peakOf ({ { b.l.begin() + 2880, b.l.begin() + 3840 }, { b.r.begin() + 2880, b.r.begin() + 3840 } }) / before), -400.0,
            -45.0);
        between (name + ": steepest slope while choking over ringing", jump / slope, 0.0, 1.3);
    }
    {
        // Changing the kit lets the old one ring, without a jump.
        DrumMachine m;
        plain (m);
        m.prepare (fs, 64);
        m.selectKit (0);
        m.reset();
        m.hit (kCrash, 1.0f);
        const auto a = render (m, 0.3, fs, 64);
        m.selectKit (6);
        const auto b = render (m, 0.3, fs, 64);
        double jump = std::abs (b.l[0] - a.l.back()), slope = 0.0;
        for (size_t i = 9600; i < a.l.size(); ++i) slope = std::max (slope, (double)std::abs (a.l[i] - a.l[i - 1]));
        for (size_t i = 1; i < b.l.size(); ++i) jump = std::max (jump, (double)std::abs (b.l[i] - b.l[i - 1]));
        between ("kit change under a ringing crash, slope after over before", jump / slope, 0.0, 1.3);
        between ("  the crash keeps ringing, dB",
            loudness (b, fs) - loudness ({ { a.l.begin() + 9600, a.l.end() }, { a.r.begin() + 9600, a.r.end() } }, fs), -6.0, 1.0);
        m.hit (kCrash, 1.0f);
        check ("  and the next stroke comes from the new kit", peakOf (render (m, 0.05, fs, 64)) > 0.0 && m.selectedKit() == 6);
        m.selectKit (1);
        render (m, 0.01, fs, 64);
        m.selectKit (2);
        render (m, 0.01, fs, 64);
        m.selectKit (3);
        const auto c = render (m, 0.2, fs, 64);
        check ("  three changes in a row stay finite", std::isfinite (loudness (c, fs)));
    }
}

// ==================================================================================
void testBus()
{
    title ("Compressor and room");
    const double fs = 48000.0;
    {
        BusCompressor c;
        c.prepare (fs);
        c.set (-20.0, 4.0, 5.0, 100.0, 0.0);
        for (double level : { -30.0, -20.0, -10.0, 0.0 })
        {
            c.reset();
            std::vector<float> l (48000, (float)dsp::dbToGain (level)), r (48000, 0.0f);
            for (size_t i = 0; i < l.size(); i += 2) l[i] = -l[i];
            c.process (l.data(), r.data(), (int)l.size());
            const double over = level + 20.0, want = over <= -3.0 ? 0.0 : (over >= 3.0 ? over * 0.75 : 0.75 * (over + 3.0) * (over + 3.0) / 12.0);
            between ("4:1 from -20 dB, steady " + std::to_string ((int)level) + " dB, reduction in dB", level - dsp::gainToDb (std::abs (l.back())),
                want - 0.02, want + 0.02);
        }
        c.reset();
        std::vector<float> l (4800, 1.0f), r (4800, 1.0f);
        c.process (l.data(), r.data(), 240);
        between ("reduction after one attack time, share of the final value", c.reductionDb() / 15.0, 0.62, 0.645);
        c.process (l.data() + 240, r.data() + 240, 4500);
        std::fill (l.begin(), l.end(), 0.0f);
        std::fill (r.begin(), r.end(), 0.0f);
        const double full = c.reductionDb();
        c.process (l.data(), r.data(), 4800);
        between ("reduction after one release time, share left", c.reductionDb() / full, 0.36, 0.375);
    }
    for (double rate : { 44100.0, 96000.0 })
        for (double t60 : { 0.3, 0.9, 2.0 })
        {
            DrumRoom room;
            room.prepare (rate);
            room.setDecay (t60);
            const size_t n = (size_t)(rate * t60 * 1.3);
            std::vector<float> l (n), r (n);
            l[0] = 1.0f;
            r[0] = 0.5f;
            room.process (l.data(), r.data(), (int)n);
            dsp::Biquad low;
            low.lowpass (rate, 700.0, 0.707);
            dsp::Biquad low2 = low;
            std::vector<double> x (n);
            for (size_t i = 0; i < n; ++i) x[i] = low2.process (low.process (l[i]));
            char name[96];
            std::snprintf (name, sizeof name, "room set to %.1f s at %.0f Hz, measured below 700 Hz", t60, rate);
            between (name, decayTime (x, rate, -8, -35), t60 * 0.88, t60 * 1.12);
        }
    {
        DrumMachine m;
        m.prepare (fs, 256);
        m.set (DrumParam::room, 100.0f);
        m.set (DrumParam::roomDecay, 1.5f);
        m.reset();
        m.hit (kRim, 1.0f);
        const auto wet = render (m, 1.0, fs, 256);
        m.set (DrumParam::room, 0.0f);
        m.reset();
        m.hit (kRim, 1.0f);
        const auto dry = render (m, 1.0, fs, 256);
        const auto tail = [&] (const Audio& a)
        {
            double e = 0.0;
            for (size_t i = 14400; i < 24000; ++i) e += a.l[i] * a.l[i];
            return e;
        };
        check ("the room control adds a tail and zero takes it away", tail (wet) > 1.0e-9 && tail (dry) == 0.0);
        m.set (DrumParam::room, 100.0f);
        m.reset();
        m.hit (kRim, 1.0f);
        render (m, 12.0, fs, 256);
        const auto rest = render (m, 0.5, fs, 256);
        between ("the machine falls completely silent, peak", peakOf (rest), 0.0, 0.0);
    }
}

void testControls()
{
    title ("Controls");
    const double fs = 48000.0;
    DrumMachine m;
    plain (m);
    m.prepare (fs, 256);
    const auto play = [&] (int sound)
    {
        m.reset();
        m.hit (sound, 1.0f);
        return render (m, 0.6, fs, 256);
    };
    const auto rms = [] (const std::vector<float>& x)
    {
        double e = 1.0e-30;
        for (float v : x) e += (double)v * v;
        return 10.0 * std::log10 (e);
    };
    const auto base = play (kSnare);
    {
        const auto again = play (kSnare);
        check ("after a reset everything sounds exactly the same again", again.l == base.l && again.r == base.r);
    }
    m.set (kSnare, DrumVoiceParam::level, -6.0f);
    between ("voice level at -6 dB, change in dB", rms (play (kSnare).l) - rms (base.l), -6.01, -5.99);
    m.set (kSnare, DrumVoiceParam::level, -60.0f);
    between ("voice level at the bottom, peak", peakOf (play (kSnare)), 0.0, 0.0);
    m.set (kSnare, DrumVoiceParam::level, 0.0f);
    m.set (kSnare, DrumVoiceParam::pan, -100.0f);
    {
        const auto a = play (kSnare);
        between ("panned hard left, right side over left in dB", rms (a.r) - rms (a.l), -400.0, -100.0);
        between ("  power kept, left over the centre in dB", rms (a.l) - rms (base.l), 2.9, 3.1);
    }
    m.set (kSnare, DrumVoiceParam::pan, 0.0f);
    m.set (kSnare, DrumVoiceParam::tone, 100.0f);
    const double bright = Spectrum (play (kSnare), fs).centroid();
    m.set (kSnare, DrumVoiceParam::tone, -100.0f);
    const double dark = Spectrum (play (kSnare), fs).centroid();
    m.set (kSnare, DrumVoiceParam::tone, 0.0f);
    const double middle = Spectrum (base, fs).centroid();
    check ("tone moves the centre of gravity: " + std::to_string ((int)dark) + " < " + std::to_string ((int)middle) + " < "
               + std::to_string ((int)bright) + " Hz",
        dark < 0.6 * middle && bright > 1.3 * middle);
    m.set (DrumParam::level, -12.0f);
    between ("output level at -12 dB, change in dB", rms (play (kSnare).l) - rms (base.l), -12.01, -11.99);
    m.set (DrumParam::level, 0.0f);
    // The shelves glide to their new setting first, then the stroke is measured.
    const auto settled = [&] (int sound)
    {
        m.reset();
        render (m, 0.5, fs, 256);
        m.hit (sound, 1.0f);
        return Spectrum (render (m, 1.3, fs, 256), fs);
    };
    const auto flatK = settled (kKick), flatC = settled (kCrash);
    m.set (DrumParam::low, 9.0f);
    m.set (DrumParam::high, -9.0f);
    const auto k = settled (kKick), c = settled (kCrash);
    between ("low +9 dB, change below 60 Hz in dB", 10.0 * std::log10 (k.band (20, 60) / flatK.band (20, 60)), 7.5, 9.1);
    between ("high -9 dB, change above 12 kHz in dB", 10.0 * std::log10 (c.band (12000, 20000) / flatC.band (12000, 20000)), -9.3, -7.5);
    m.set (DrumParam::low, 0.0f);
    m.set (DrumParam::high, 0.0f);
    render (m, 1.0, fs, 256);
    {
        const auto a = play (kSnare);
        double d = 0.0;
        for (size_t i = 0; i < a.l.size(); ++i) d = std::max (d, (double)std::abs (a.l[i]));
        check ("tone back at zero is out of the way", std::abs (d -
                                                                [&]
                                                                {
                                                                    double p = 0.0;
                                                                    for (float v : base.l) p = std::max (p, (double)std::abs (v));
                                                                    return p;
                                                                }())
                                                          < 1.0e-3);
    }
    for (int i = 0; i < (int)DrumParam::count; ++i)
    {
        const auto& s = DrumMachine::spec ((DrumParam)i);
        m.set ((DrumParam)i, 1.0e9f);
        const bool top = m.get ((DrumParam)i) == s.max;
        m.set ((DrumParam)i, -1.0e9f);
        const bool bottom = m.get ((DrumParam)i) == s.min;
        m.set ((DrumParam)i, std::nanf (""));
        if (! top || ! bottom || m.get ((DrumParam)i) != s.def) check (s.id + " keeps to its range", false);
        m.set ((DrumParam)i, s.def);
    }
    for (int i = 0; i < (int)DrumVoiceParam::count; ++i)
    {
        const auto& s = DrumMachine::spec ((DrumVoiceParam)i);
        m.set (0, (DrumVoiceParam)i, 1.0e9f);
        if (m.get (0, (DrumVoiceParam)i) != s.max) check (s.id + " keeps to its range", false);
        m.set (0, (DrumVoiceParam)i, s.def);
    }
    {
        // Turning knobs while a drum rings must not click either.
        plain (m);
        m.reset();
        m.hit (kTomLow, 1.0f);
        const auto a = render (m, 0.1, fs, 256);
        m.set (kTomLow, DrumVoiceParam::level, -20.0f);
        m.set (kTomLow, DrumVoiceParam::pan, 80.0f);
        m.set (kTomLow, DrumVoiceParam::tune, 5.0f);
        const auto b = render (m, 0.1, fs, 256);
        double slope = 0.0, jump = std::abs (b.l[0] - a.l.back());
        for (size_t i = 2400; i < a.l.size(); ++i) slope = std::max (slope, (double)std::abs (a.l[i] - a.l[i - 1]));
        for (size_t i = 1; i < b.l.size(); ++i) jump = std::max (jump, (double)std::abs (b.l[i] - b.l[i - 1]));
        between ("level, pan and tune turned under a ringing tom, slope after over before", jump / slope, 0.0, 1.5);
    }
}

// ==================================================================================
// One sound for each section, so that the audio tells what has been played.
DrumPattern marked()
{
    DrumPattern p = blank();
    const auto put = [&] (int section, int sound, std::initializer_list<int> steps, int bars = 1)
    {
        auto& s = p.sections[(size_t)section];
        s.bars = bars;
        s.stepsPerQuarter = 4;
        for (int t = 0; t < kDrumTracks; ++t)
        {
            s.tracks[(size_t)t].sound = t;
            s.tracks[(size_t)t].length = 16 * bars;
        }
        for (int i : steps) s.tracks[(size_t)sound].steps[(size_t)i] = { 100 };
    };
    put (kVariationA, kKick, { 0, 4, 8, 12 });
    put (kVariationB, kSnare, { 0, 4, 8, 12 });
    put (kVariationC, kClap, { 0, 4, 8, 12 });
    put (kVariationD, kRim, { 0, 4, 8, 12 });
    put (kFillA, kTomHigh, { 0, 4, 8, 12 });
    put (kFillB, kTomMid, { 0, 4, 8, 12 });
    put (kIntro, kCowbell, { 0, 4, 8, 12 });
    put (kEnding, kTomLow, { 0, 4, 8, 12, 16 }, 2);
    return p;
}

// Reads the hit counters after every beat: a letter for each sound that was struck.
class Script
{
public:
    explicit Script (double bpm = 120.0, double fs = 48000.0) : fs_ (fs), bpm_ (bpm)
    {
        plain (m);
        m.prepare (fs, 480);
        m.selectPattern (m.addPattern (marked()));
        m.reset();
        for (int s = 0; s < kNumDrumSounds; ++s) seen_[(size_t)s] = m.hitCount (s);
    }
    std::string beats (int n, int perBeat = 1) { return steps (n * perBeat, perBeat); }
    std::string steps (int n, int perBeat)
    {
        std::string out;
        for (int i = 0; i < n; ++i)
        {
            const double to = clock_ + 60.0 / bpm_ * fs_ / perBeat;
            while (at_ < std::llround (to))
            {
                const int count = (int)std::min<int64_t> (400, std::llround (to) - at_);
                std::vector<float> l ((size_t)count), r ((size_t)count);
                Transport t = host;
                t.bpm = bpm_;
                m.process (l.data(), r.data(), count, t);
                if (host.playing) host.ppq += count * bpm_ / (60.0 * fs_);
                at_ += count;
            }
            clock_ = to;
            static constexpr const char* letters = "kSrchopt12ZRbUuL";
            char c = '.';
            for (int s = 0; s < kNumDrumSounds; ++s)
                if (const uint32_t now = m.hitCount (s); now != seen_[(size_t)s])
                {
                    seen_[(size_t)s] = now;
                    if (c == '.' || s != kCrash) c = letters[s];
                    if (s == kCrash) crash = true;
                }
            out += c;
        }
        return out;
    }
    DrumMachine m;
    Transport host;
    bool crash = false;

private:
    double fs_, bpm_, clock_ = 0.0;
    int64_t at_ = 0;
    std::array<uint32_t, kNumDrumSounds> seen_ {};
};

void expect (const std::string& name, const std::string& got, const std::string& want)
{
    check (name + (got == want ? "" : " [got " + got + ", wanted " + want + "]"), got == want);
}

void testSequencer()
{
    title ("Sequencer (k S c r: variations A B C D, t 1: fills, b: intro, 2: ending)");
    {
        Script s;
        s.m.start();
        expect ("variation A", s.beats (8), "kkkkkkkk");
    }
    {
        Script s;
        s.m.start();
        const auto a = s.beats (2);
        s.m.setVariation (1);
        expect ("variation changes at the bar line", a + s.beats (6), "kkkkSSSS");
    }
    {
        Script s;
        s.m.start();
        const auto a = s.beats (1);
        s.m.fill();
        expect ("fill from the next beat to the end of the bar", a + s.beats (7), "ktttkkkk");
    }
    {
        Script s;
        s.m.start();
        auto a = s.beats (3, 2);
        s.m.fill();
        a += s.beats (5, 2);
        expect ("fill asked for between two beats", a, "k.k.k.t.k.k.k.k.");
    }
    {
        Script s;
        s.m.setCrashAfterFill (true);
        s.m.start();
        s.beats (2);
        s.m.fill();
        s.beats (2);
        const bool before = s.crash;
        s.beats (1);
        check ("crash on the first beat after a fill, not earlier", ! before && s.crash);
    }
    {
        Script s;
        s.m.start();
        const auto a = s.beats (2);
        s.m.transition();
        expect ("transition: fill, then the next variation", a + s.beats (6), "kkttSSSS");
    }
    {
        Script s;
        s.m.setIntro (true);
        s.m.start();
        expect ("intro", s.beats (6), "bbbbkk");
    }
    {
        Script s;
        s.m.start();
        const auto a = s.beats (2);
        s.m.finish();
        expect ("ending from the next bar, then silence", a + s.beats (12), "kkkk22222.....");
        check ("  stopped", ! s.m.status().armed);
    }
    {
        Script s;
        s.m.start();
        const auto a = s.beats (2);
        s.m.stop();
        expect ("stop is at once", a + s.beats (3), "kk...");
    }
    {
        Script s;
        s.m.toggle();
        auto a = s.beats (2);
        s.m.toggle();
        a += s.beats (4);
        s.m.toggle();
        expect ("one switch: start, ending, stop at once", a + s.beats (3), "kkkk22...");
    }
    {
        Script s;
        s.m.setAutoFill (4);
        s.m.start();
        expect ("a fill in the second half of every fourth bar", s.beats (20), "kkkkkkkkkkkkkkttkkkk");
    }
    {
        Script s;
        s.m.setCountIn (1);
        s.m.start();
        s.beats (2);
        s.m.finish();
        expect ("finish during the count-in stops", s.beats (5), ".....");
    }
    {
        Script s;
        s.m.setCountIn (1);
        s.m.start();
        expect ("one bar of count-in", s.beats (6), "....kk");
    }
    {
        Script s;
        s.m.setCountIn (1);
        s.m.setIntro (true);
        s.m.start();
        expect ("count-in, then intro", s.beats (10), "....bbbbkk");
    }
    {
        Script s;
        s.m.start();
        auto a = s.beats (2);
        s.m.setPaused (true);
        a += s.beats (2);
        s.m.setPaused (false);
        expect ("pause holds the position", a + s.beats (3), "kk..kkk");
    }
    {
        Script s;
        s.m.start();
        s.m.setMute (kKick, true);
        auto a = s.beats (2);
        s.m.setMute (kKick, false);
        s.m.setSolo (kSnare, true);
        a += s.beats (1);
        s.m.setSolo (kSnare, false);
        expect ("mute and solo", a + s.beats (1), "...k");
    }
    {
        Script s;
        s.m.setFeel (DrumMachine::Feel::half);
        s.m.start();
        expect ("half time", s.beats (4), "k.k.");
    }
    {
        Script s;
        s.m.setFeel (DrumMachine::Feel::twice);
        s.m.start();
        expect ("double time", s.beats (2, 2), "kkkk");
    }
    {
        Script s;
        s.m.setClock (DrumMachine::Clock::own);
        s.m.setTempo (60.0);
        s.m.start();
        expect ("own tempo, 60 instead of 120", s.beats (4), "k.k.");
    }
    {
        Script s;
        const int p = s.m.selectedPattern();
        s.m.setSectionBars (p, kVariationA, 2);
        s.m.setSwitchAt (DrumMachine::SwitchAt::sectionEnd);
        s.m.start();
        const auto a = s.beats (1);
        s.m.setVariation (1);
        expect ("change at the end of a two-bar section", a + s.beats (9), "kkkkkkkkSS");
    }
    {
        Script s;
        const int p = s.m.selectedPattern();
        s.m.start();
        const auto a = s.beats (1);
        s.m.setMeter (p, DrumMeter::of (3, 4));
        s.m.setVariation (1);
        expect ("new metre from the next bar", a + s.beats (3), "kkkk");
        s.beats (3);
        s.m.setVariation (0);
        expect ("  bars of three", s.beats (2), "kk");
    }
    {
        Script s;
        const int p = s.m.selectedPattern();
        s.m.setSong ({ { p, kVariationA, 1, false }, { p, kVariationB, 2, true }, { p, kEnding, 0, false } });
        s.m.setMode (DrumMachine::Mode::song);
        s.m.setSongLoop (false);
        s.m.start();
        expect ("song: A, two bars of B with a fill, ending, stop", s.beats (24), "kkkkSSSSSS1122222.......");
        check ("  stopped", ! s.m.status().armed);
        s.m.setSongLoop (true);
        s.m.setSong ({ { p, kVariationA, 1, false }, { p, kVariationC, 1, false } });
        s.m.start();
        expect ("song in a loop", s.beats (12), "kkkkcccckkkk");
        check (
            "  the song can be read back", s.m.song() == std::vector<DrumSongEntry> { { p, kVariationA, 1, false }, { p, kVariationC, 1, false } });
    }
    {
        // Two patterns with different metres in one song.
        Script s;
        auto q = blank (DrumMeter::of (3, 4));
        q.sections[kVariationA].tracks[kRim].steps[0] = { 100 };
        const int p = s.m.selectedPattern(), w = s.m.addPattern (q);
        s.m.setSong ({ { w, kVariationA, 2, false }, { p, kVariationA, 1, false } });
        s.m.setMode (DrumMachine::Mode::song);
        s.m.start();
        expect ("song with bars of three and four beats", s.beats (13), "r..r..kkkkr..");
    }
    {
        Script s;
        s.m.setClock (DrumMachine::Clock::host);
        s.m.start();
        auto a = s.beats (2);
        s.host.playing = true;
        s.host.ppq = 0.0;
        a += s.beats (3);
        s.host.playing = false;
        a += s.beats (2);
        s.host.playing = true;
        s.host.ppq = 16.0;
        expect ("host: waits, runs, stops, runs", a + s.beats (2), "..kkk..kk");
        s.m.setVariation (1);
        expect ("host: change at the host's bar line", s.beats (4), "kkSS");
        s.host.ppq = 2.0;
        expect ("host: jump into the middle of a bar", s.beats (2), "SS");
        s.m.fill();
        expect ("host: fill", s.beats (5), "1111S");
        s.m.stop();
        s.beats (1);
        s.host.ppq = 33.0;
        s.m.start();
        expect ("host: switched on in the middle of a bar, joins at the next", s.beats (5), "...SS");
    }
    {
        Script s;
        const int p = s.m.selectedPattern();
        s.m.setSong ({ { p, kVariationA, 2, false }, { p, kVariationB, 1, false }, { p, kVariationC, 1, false } });
        s.m.setMode (DrumMachine::Mode::song);
        s.m.setClock (DrumMachine::Clock::host);
        s.m.start();
        s.host.playing = true;
        s.host.ppq = 6.0;
        expect ("host: song from the middle", s.beats (12), "kkSSSScccckk");
        s.host.ppq = 12.0;
        expect ("host: song after a jump", s.beats (5), "cccck");
    }
    {
        // A kick pulled ahead of bar one, at the moment the variation changes.
        Script s;
        const int p = s.m.selectedPattern();
        for (int v : { kVariationA, kVariationB })
            for (int t = 0; t < kDrumTracks; ++t)
                for (int i = 0; i < 16; ++i) s.m.setStep (p, v, t, i, {});
        s.m.setStep (p, kVariationA, kKick, 0, { 100, 100, 1, -40 });
        s.m.setStep (p, kVariationB, kKick, 0, { 100, 100, 1, -40 });
        s.m.start();
        s.beats (3);
        s.m.setVariation (1);
        s.beats (6);
        const uint32_t n = s.m.hitCount (kKick);
        between ("early downbeats across a change of variation, hits in 9 beats", n, 3, 3);
        // The same, with the change asked for after the early hit has already sounded.
        Script z;
        const int q = z.m.selectedPattern();
        for (int v : { kVariationA, kVariationB })
            for (int t = 0; t < kDrumTracks; ++t)
                for (int i = 0; i < 16; ++i) z.m.setStep (q, v, t, i, {});
        z.m.setStep (q, kVariationA, kKick, 0, { 100, 100, 1, -40 });
        z.m.setStep (q, kVariationB, kKick, 0, { 100, 100, 1, -40 });
        z.m.start();
        z.beats (15);
        const uint32_t before = z.m.hitCount (kKick);
        z.steps (15, 16);
        between ("  the early hit sounds before the bar line", z.m.hitCount (kKick) - before, 1, 1);
        z.m.setVariation (1);
        z.steps (17, 16);
        between ("  asked for inside the early window, hits around the bar line", z.m.hitCount (kKick) - before, 1, 1);
    }
    {
        Script s;
        const int p = s.m.selectedPattern();
        s.m.setStep (p, kVariationA, kKick, 0, { 100, 30 });
        for (int i : { 4, 8, 12 }) s.m.setStep (p, kVariationA, kKick, i, {});
        s.m.setClock (DrumMachine::Clock::own);
        s.m.setTempo (400.0);
        s.m.start();
        const uint32_t from = s.m.hitCount (kKick);
        s.beats (2400); // 1200 s at 100 bars a minute
        const double n = 2000.0, hits = s.m.hitCount (kKick) - from;
        between ("30 % probability over 2000 bars, share", hits / n, 0.30 - 3.5 * std::sqrt (0.21 / n), 0.30 + 3.5 * std::sqrt (0.21 / n));
    }
    {
        Script s;
        s.m.setMetronome (true);
        s.m.start();
        s.beats (1);
        const auto st = s.m.status();
        check ("status names the pattern, the bar and the beat", st.running && st.pattern == s.m.selectedPattern() && st.section == kVariationA
                                                                     && st.bar == 0 && st.beat == 1 && std::abs (st.position - 1.0) < 1e-6
                                                                     && std::abs (st.bpm - 120.0) < 1e-9);
    }
    {
        for (int c = 0; c < (int)DrumCommand::count; ++c)
            if (*DrumMachine::commandName ((DrumCommand)c) == 0) check ("command without a name", false);
        Script s;
        s.m.command (DrumCommand::startStop);
        auto a = s.beats (1);
        s.m.command (DrumCommand::variationC);
        s.m.command (DrumCommand::fill);
        a += s.beats (4);
        s.m.command (DrumCommand::pause);
        a += s.beats (1);
        s.m.command (DrumCommand::pause);
        a += s.beats (1);
        s.m.command (DrumCommand::stop);
        a += s.beats (1);
        expect ("commands of a footswitch", a, "ktttc.c.");
    }
}

void testMetronome()
{
    title ("Metronome and tap tempo");
    const double fs = 48000.0;
    const auto clicks = [&] (const DrumMeter& meter, int division, double quarters)
    {
        DrumMachine m;
        plain (m);
        m.prepare (fs, 256);
        m.setMode (DrumMachine::Mode::metronome);
        m.setMetronomeMeter (meter);
        m.set (DrumParam::clickDivision, (float)(division - 1));
        m.reset();
        m.start();
        return render (m, quarters * 0.5, fs, 256);
    };
    {
        const auto a = clicks (DrumMeter::of (4, 4), 1, 8.0);
        double count = 0.0;
        std::vector<double> want;
        for (int i = 0; i < 8; ++i) want.push_back (i * 24000.0);
        const auto got = onsets (a);
        between ("clicks on the beat, error in samples", worstTiming (got, want, count), 0.0, 0.0);
        between ("  clicks too many", count, 0.0, 0.0);
        const auto level = [&] (int beat)
        {
            double p = 0.0;
            for (int i = 0; i < 4800; ++i) p = std::max (p, (double)std::abs (a.l[(size_t)(beat * 24000 + i)]));
            return p;
        };
        between ("accent of the first beat over the second, dB", dsp::gainToDb (level (0) / level (1)), 1.0, 6.0);
        between ("  the next bar has the same accent", level (4) / level (0), 0.999, 1.001);
        const auto pitch = [&] (int beat) { return Spectrum (a, fs, beat * 0.5, 0.06, true).peak (800, 3000); };
        between ("  and a higher pitch, ratio", pitch (0) / pitch (1), 1.2, 1.5);
    }
    {
        DrumMeter seven;
        drumMeterFromText ("7/8:2+2+3", seven);
        const auto a = clicks (seven, 1, 7.0);
        double count = 0.0;
        std::vector<double> want;
        for (int i = 0; i < 14; ++i) want.push_back (i * 12000.0);
        between ("7/8, error in samples", worstTiming (onsets (a), want, count), 0.0, 0.0);
        between ("  clicks too many", count, 0.0, 0.0);
        const auto level = [&] (int unit)
        {
            double p = 0.0;
            for (int i = 0; i < 4800; ++i) p = std::max (p, (double)std::abs (a.l[(size_t)(unit * 12000 + i)]));
            return p;
        };
        check ("  accents 2+2+3", level (0) > level (2) && level (2) > level (1) && level (4) > level (3) && level (4) > level (5)
                                      && std::abs (level (5) - level (6)) < 1e-3 && std::abs (level (2) - level (4)) < 1e-3);
    }
    {
        DrumMachine m;
        plain (m);
        m.prepare (fs, 256);
        m.selectPattern (m.addPattern (blank (DrumMeter::of (3, 4))));
        m.setMetronome (true);
        m.start();
        const auto got = onsets (render (m, 3.0, fs, 256));
        double count = 0.0;
        between (
            "over a pattern in 3/4, error in samples", worstTiming (got, { 0.0, 24000.0, 48000.0, 72000.0, 96000.0, 120000.0 }, count), 0.0, 0.0);
        between ("  clicks too many", count, 0.0, 0.0);
    }
    {
        const auto got = onsets (clicks (DrumMeter::of (4, 4), 3, 4.0));
        double count = 0.0;
        std::vector<double> want;
        for (int i = 0; i < 12; ++i) want.push_back (i * 8000.0);
        between ("three clicks per beat, error in samples", worstTiming (got, want, count), 0.0, 0.0);
        between ("  clicks too many", count, 0.0, 0.0);
    }
    {
        TapTempo t;
        double bpm = 0.0;
        for (int i = 0; i < 6; ++i) bpm = t.tap (10.0 + i * 60.0 / 97.0);
        between ("six even taps at 97 bpm", bpm, 96.999, 97.001);
        dsp::Noise n (7);
        t.reset();
        double worst = 0.0;
        for (int k = 0; k < 40; ++k)
        {
            t.reset();
            for (int i = 0; i < 8; ++i) bpm = t.tap (k * 100.0 + i * 0.5 + 0.012 * n.next());
            worst = std::max (worst, std::abs (bpm - 120.0));
        }
        between ("eight taps with +-12 ms jitter, largest error in bpm", worst, 0.0, 2.6);
        t.reset();
        for (int i = 0; i < 5; ++i) t.tap (i * 0.5);
        t.tap (2.0 + 0.8);
        bpm = t.tap (2.0 + 1.6);
        between ("a new tempo counts from its second tap", bpm, 74.9, 75.1);
        t.reset();
        t.tap (0.0);
        t.tap (0.5);
        between ("a tap after a long pause starts over", t.tap (9.0), 0.0, 0.0);
        between ("a bouncing switch is ignored", (t.tap (9.02), t.tap (9.6)), 99.9, 100.1);
        DrumMachine m;
        m.tapTempo (1.0);
        m.tapTempo (1.4);
        between ("the machine takes the tapped tempo", m.tempo(), 149.9, 150.1);
    }
}

// ==================================================================================
void testPatterns()
{
    title ("Factory patterns");
    std::string errors;
    const auto all = factoryDrumPatterns (&errors);
    check ("the notation has no mistakes " + errors, errors.empty());
    between ("number of patterns", (double)all.size(), 60, 512);
    std::map<std::string, int> genres;
    std::set<std::string> ids, names, bodies;
    std::set<std::string> metres;
    int broken = 0, sameVariations = 0, incomplete = 0, noKit = 0, wrongMetre = 0, extras = 0;
    for (const auto& p : all)
    {
        ++genres[p.genre];
        ids.insert (p.id);
        names.insert (p.name);
        metres.insert (drumMeterToText (p.meter));
        std::string why;
        const auto back = drumPatternFromText (toText (p), why);
        if (! back || ! (*back == p)) ++broken;
        std::string body[4];
        for (int v = 0; v < 4; ++v)
        {
            const auto& s = p.sections[(size_t)v];
            for (const auto& t : s.tracks) body[v] += drumStepsToText (t) + '\n';
        }
        for (int v = 0; v < 4; ++v)
            for (int w = 0; w < v; ++w)
                if (body[v] == body[w])
                {
                    ++sameVariations;
                    std::printf ("      %s: %c equals %c\n", p.id.c_str(), 'A' + v, 'A' + w);
                }
        bodies.insert (body[0]);
        for (const auto& s : p.sections)
        {
            int hits = 0;
            for (const auto& t : s.tracks)
                for (int i = 0; i < t.length; ++i)
                {
                    hits += t.steps[(size_t)i].velocity > 0;
                    const auto& x = t.steps[(size_t)i];
                    extras |= (x.probability < 100 ? 1 : 0) | (x.ratchet > 1 ? 2 : 0) | (x.shift != 0 ? 4 : 0);
                    if (t.length % 2 != 0 && x.velocity > 0 && p.id == "electro-polymer") extras |= 8;
                }
            if (s.bars < 1 || hits < 2)
            {
                ++incomplete;
                std::printf ("      %s has an empty section\n", p.id.c_str());
            }
        }
        if (DrumMachine::findKit (p.kit) < 0) ++noKit;
        for (int f = kFillA; f <= kFillD; ++f)
            if (p.sections[(size_t)f].bars != 1) ++wrongMetre;
        if (p.swing > 50.0f) extras |= 16;
    }
    for (const char* g : { "Rock", "Blues", "Funk", "Metal", "Jazz", "Latin", "Reggae", "Hip-hop", "Electronic", "Odd meters" })
        between (std::string ("  ") + g, genres[g], 5, 99);
    between ("different metres", (double)metres.size(), 12, 99);
    between ("ids that are not unique", (double)(all.size() - ids.size()), 0, 0);
    between ("names that are not unique", (double)(all.size() - names.size()), 0, 0);
    between ("grooves that are not unique", (double)(all.size() - bodies.size()), 0, 0);
    between ("text form that does not come back the same", broken, 0, 0);
    between ("variations that equal another", sameVariations, 0, 0);
    between ("empty sections", incomplete, 0, 0);
    between ("unknown kits", noKit, 0, 0);
    between ("fills that are not one bar", wrongMetre, 0, 0);
    between ("probability, ratchet, shift, odd lengths and swing are all in use", extras, 31, 31);

    // Everything is played once: all sections of all patterns, on the kit they ask for.
    const double fs = 44100.0;
    double loudest = 0.0, softest = 1.0e9;
    std::string loud, soft;
    bool finite = true;
    {
        DrumMachine m;
        m.prepare (fs, 512);
        m.setClock (DrumMachine::Clock::own);
        m.setMode (DrumMachine::Mode::song);
        m.setSongLoop (false);
        for (int i = 0; i < m.numPatterns(); ++i)
        {
            m.selectPattern (i, true);
            m.setSong ({ { i, kVariationA, 1, false }, { i, kVariationB, 1, true }, { i, kVariationD, 1, false } });
            m.reset();
            m.start();
            const auto a = render (m, 3 * all[(size_t)i].meter.quarters() * 60.0 / m.tempo(), fs, 512);
            const double p = peakOf (a), l = loudness (a, fs, 1.5);
            finite = finite && std::isfinite (p);
            if (p > loudest)
            {
                loudest = p;
                loud = m.patternId (i);
            }
            if (l < softest)
            {
                softest = l;
                soft = m.patternId (i);
            }
        }
    }
    check ("every pattern plays without a bad number", finite);
    between ("highest peak of all patterns (" + loud + ")", loudest, 0.3, 1.0);
    between ("softest pattern in dB (" + soft + ")", softest, -40.0, -15.0);

    std::string why;
    check ("bad text is refused with a reason",
        ! drumPatternFromText ("pattern id=a meter=4/5", why) && ! why.empty() && ! drumPatternFromText ("nothing", why)
            && ! drumPatternFromText ("pattern id=a\nsection A\nkick xq", why) && ! drumPatternFromText ("pattern id=a\nsection A\nspoon x", why)
            && ! drumPatternFromText ("", why));
    {
        DrumPattern p = blank();
        p.name = "a \"quoted\" \\ name";
        p.bpm = 97.25;
        p.swing = 57.5f;
        p.sections[0].tracks[3].sound = kKick;
        p.sections[0].tracks[3].swing = 40;
        p.sections[0].tracks[3].steps[2] = { 87, 45, 3, -17 };
        p.sections[0].tracks[3].steps[40] = { 99 };
        sanitise (p);
        const auto q = drumPatternFromText (toText (p), why);
        check ("a pattern with everything in it survives saving", q && *q == p);
    }
    {
        DrumPattern p;
        p.bpm = -5;
        p.swing = 900;
        p.meter.beats = 99;
        p.sections[0].bars = 1000;
        p.sections[0].stepsPerQuarter = 0;
        p.sections[0].tracks[0] = { -4, 9999, -3, {} };
        p.sections[0].tracks[0].steps[0] = { 255, 255, 0, 127 };
        sanitise (p);
        const auto& t = p.sections[0].tracks[0];
        check ("nonsense is put in order", p.bpm == 120 && p.swing == 50 && p.meter.beats == 16 && p.sections[0].bars == 64
                                               && p.sections[0].stepsPerQuarter == 1 && t.sound == 0 && t.length == 64 && t.steps[0].velocity == 127
                                               && t.steps[0].ratchet == 1 && t.steps[0].shift == 50);
    }
}

void testEditing()
{
    title ("Editing while the machine plays");
    const double fs = 48000.0;
    {
        DrumMachine m;
        m.prepare (fs, 64);
        const auto original = m.pattern (3);
        m.setStep (3, kVariationA, 5, 7, { 90, 50, 2, 10 });
        m.setTrackLength (3, kVariationA, 5, 11);
        m.setTrackSound (3, kVariationA, 5, kRim);
        m.setSwing (3, 60.0f, 8);
        const auto p = m.pattern (3);
        check ("edits can be read back", m.step (3, kVariationA, 5, 7) == DrumStep { 90, 50, 2, 10 } && p.sections[0].tracks[5].length == 11
                                             && p.sections[0].tracks[5].sound == kRim && p.swing == 60.0f && p.swingUnit == 8);
        check ("a factory pattern can be restored", m.restorePattern (3) && m.pattern (3) == original);
        const int n = m.numPatterns();
        const int i = m.addPattern (p);
        check ("patterns can be added and removed",
            i == n && m.pattern (i) == p && m.removeLastPattern() && m.numPatterns() == n && ! m.removeLastPattern());
        int added = 0;
        while (m.addPattern (p) >= 0) ++added;
        between ("patterns fit", added + n, DrumMachine::kMaxPatterns, DrumMachine::kMaxPatterns);
    }
    // One thread plays, another one turns everything upside down.
    DrumMachine m;
    m.prepare (fs, 128);
    m.start();
    std::atomic<bool> done { false }, finite { true };
    std::atomic<double> loudest { 0.0 };
    std::atomic<long long> samples { 0 };
    std::thread audio (
        [&]
        {
            std::vector<float> l (128), r (128);
            Transport t;
            t.bpm = 300.0;
            t.playing = true;
            while (! done)
            {
                std::fill (l.begin(), l.end(), 0.0f);
                std::fill (r.begin(), r.end(), 0.0f);
                {
                    const bench::AudioCall watched;
                    m.process (l.data(), r.data(), 128, t);
                }
                t.ppq += 128 * t.bpm / (60.0 * fs);
                if ((samples / 128) % 9001 == 9000) t.ppq = 0.0;
                for (float x : l)
                {
                    if (! std::isfinite (x)) finite = false;
                    loudest = std::max (loudest.load(), (double)std::abs (x));
                }
                samples += 128;
            }
        });
    dsp::Noise n (99);
    const auto pick = [&n] (int to) { return std::clamp ((int)(0.5 * (n.next() + 1.0) * to), 0, to - 1); };
    const auto begin = std::chrono::steady_clock::now();
    long long edits = 0;
    while (std::chrono::steady_clock::now() - begin < std::chrono::milliseconds (2500))
    {
        const int p = pick (20);
        switch (pick (22))
        {
            case 0:
            case 1:
            case 2:
            case 3:
                m.setStep (p, pick (kNumDrumSections), pick (16), pick (64),
                    { (uint8_t)pick (128), (uint8_t)pick (101), (uint8_t)(1 + pick (8)), (int8_t)(pick (101) - 50) });
                break;
            case 4: m.setTrackLength (p, pick (10), pick (16), 1 + pick (64)); break;
            case 5: m.setPattern (p, m.pattern (pick (m.numPatterns()))); break;
            case 6: m.selectPattern (p); break;
            case 7: m.setVariation (pick (4)); break;
            case 8: m.fill(); break;
            case 9: m.selectKit (pick (kNumKits)); break;
            case 10: m.set (pick (16), (DrumVoiceParam)pick (5), (float)(n.next() * 50.0)); break;
            case 11: m.set ((DrumParam)pick ((int)DrumParam::count), (float)(n.next() * 40.0)); break;
            case 12: m.setMeter (p, DrumMeter::of (1 + pick (16), 1 << (1 + pick (4)))); break;
            case 13: m.setSwing (p, (float)(50 + pick (31)), pick (2) ? 8 : 16); break;
            case 14: m.setSectionBars (p, pick (10), pick (5)); break;
            case 15:
                m.setSong ({ { pick (20), pick (10), pick (4), pick (2) == 1 }, { pick (20), pick (10), pick (4), pick (2) == 1 } });
                m.setMode ((DrumMachine::Mode)pick (3));
                break;
            case 16:
                m.setClock ((DrumMachine::Clock)pick (3));
                m.setFeel ((DrumMachine::Feel)pick (3));
                break;
            case 17: m.restorePattern (p); break;
            case 18:
                m.addPattern (m.pattern (p));
                m.selectPattern (m.numPatterns() - 1);
                m.removeLastPattern();
                break;
            case 19: m.command ((DrumCommand)pick ((int)DrumCommand::count)); break;
            case 20:
                m.setAutoFill (pick (5));
                m.setCountIn (pick (3));
                m.setIntro (pick (2) == 1);
                break;
            default: m.start(); break;
        }
        ++edits;
    }
    done = true;
    audio.join();
    std::printf ("      %lld edits against %.1f s of audio, peak %.2f\n", edits, (double)samples / fs, loudest.load());
    check ("the output stays finite", finite.load());
    between ("edits made", (double)edits, 1000, 1e12);
}

void testCost()
{
    title ("Cost");
    const double fs = 48000.0;
    {
        const auto from = std::chrono::steady_clock::now();
        DrumMachine m;
        const auto made = std::chrono::steady_clock::now();
        m.prepare (fs, 256);
        const auto ready = std::chrono::steady_clock::now();
        between ("making a machine with all patterns, ms", std::chrono::duration<double, std::milli> (made - from).count(), 0.0, 500.0);
        between ("preparing all kits, ms", std::chrono::duration<double, std::milli> (ready - made).count(), 0.0, 500.0);
    }
    for (const char* id : { "rock-field", "metal-furnace", "latin-orchard", "electro-sheet" })
    {
        DrumMachine m;
        m.prepare (fs, 64);
        m.setClock (DrumMachine::Clock::own);
        m.selectPattern (m.findPattern (id), true);
        m.setVariation (3);
        m.reset();
        m.start();
        const auto from = std::chrono::steady_clock::now();
        const auto a = render (m, 12.0, fs, 64);
        const double share = std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count() / 12.0;
        between (std::string (id) + " D, share of one core in %", 100.0 * share, 0.0, 8.0);
        if (peakOf (a) > 50.0) check ("absurd level", false);
    }
    {
        // Dying sounds must not get expensive: no denormal numbers on the way down.
        DrumMachine m;
        m.prepare (fs, 64);
        m.set (DrumParam::low, 6.0f);
        m.set (DrumParam::high, 6.0f);
        m.reset();
        for (int s = 0; s < kNumDrumSounds; ++s) m.hit (s, 1.0f);
        double slowest = 0.0, last = 0.0;
        for (int i = 0; i < 30; ++i)
        {
            const auto from = std::chrono::steady_clock::now();
            render (m, 1.0, fs, 64);
            last = 100.0 * std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count();
            if (i > 0) slowest = std::max (slowest, last);
        }
        between ("all sounds fading for 30 s, slowest second after the first in %", slowest, 0.0, 4.0);
        between ("  silence at the end, %", last, 0.0, 0.5);
    }
    {
        double worst = 0.0;
        DrumMachine m;
        m.prepare (fs, 64);
        std::vector<float> l (64), r (64);
        for (int i = 0; i < 400; ++i)
        {
            if (i % 40 == 0) m.selectKit (i / 40 % kNumKits);
            if (i % 5 == 0)
                for (int s = 0; s < kNumDrumSounds; ++s) m.hit (s, 1.0f);
            const auto from = std::chrono::steady_clock::now();
            m.process (l.data(), r.data(), 64, {});
            if (i % 40 == 0) worst = std::max (worst, std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - from).count());
        }
        between ("one block of 64 with a kit change and all sounds at once, us of 1333", worst, 0.0, 900.0);
    }
    between ("allocations, releases and locks on the audio thread in all tests", (double)bench::AudioCall::faults.load(), 0.0, 0.0);
}

void writeWavs (const std::string& folder)
{
    const double fs = 48000.0;
    DrumMachine m;
    m.prepare (fs, 256);
    m.setClock (DrumMachine::Clock::own);
    for (int k = 0; k < kNumKits; ++k)
    {
        m.selectKit (k);
        m.stop();
        m.reset();
        Audio all;
        for (int s = 0; s < kNumDrumSounds; ++s)
            for (float v : { 1.0f, 0.35f })
            {
                m.hit (s, v);
                const auto a = render (m, s == kCrash || s == kRide || s == kOpenHat ? 1.4 : 0.5, fs, 256);
                all.l.insert (all.l.end(), a.l.begin(), a.l.end());
                all.r.insert (all.r.end(), a.r.begin(), a.r.end());
            }
        writeWav (folder + "/kit-" + kitText (k).id + ".wav", all, (int)fs);
    }
    m.setMode (DrumMachine::Mode::song);
    m.setSongLoop (false);
    for (int i = 0; i < m.numPatterns(); ++i)
    {
        m.selectPattern (i, true);
        m.setSong ({ { i, kIntro, 0, false }, { i, kVariationA, 2, true }, { i, kVariationB, 2, true }, { i, kVariationC, 2, true },
            { i, kVariationD, 2, true }, { i, kEnding, 0, false } });
        m.reset();
        m.start();
        writeWav (
            folder + '/' + m.patternId (i) + ".wav", render (m, (9 + 3) * m.pattern (i).meter.quarters() * 60.0 / m.tempo() + 1.0, fs, 256), (int)fs);
    }
}
} // namespace

int main (int argc, char** argv)
{
    const auto begin = std::chrono::steady_clock::now();
    const auto timed = [&begin] (void (*test)())
    {
        test();
        std::printf ("      (%.1f s)\n", std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count());
    };
    if (argc > 1 && std::string (argv[1]) == "--trims")
    {
        printTrims();
        return 0;
    }
    if (argc > 2 && std::string (argv[1]) == "--wav")
    {
        writeWavs (argv[2]);
        return 0;
    }
    for (auto* test : { testTiming, testHost, testBlockSizes, testVoices, testSpectra, testBalance, testRetrigger, testBus, testControls,
             testSequencer, testMetronome, testPatterns, testEditing, testCost })
        timed (test);
    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
