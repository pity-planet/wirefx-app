#pragma once
// What the bench measures about one effect, and what it calls a fault.
//
// Every number is taken at the effect's default settings unless it says
// otherwise, on a fresh instance, with flush-to-zero on as on an audio thread.

#include "Signals.h"
#include "../../Source/dsp/core/Effect.h"

#include <atomic>
#include <bit>
#include <chrono>
#include <cstdio>
#include <functional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>

#if defined (_M_X64) || defined (__x86_64__)
 #include <xmmintrin.h>
#endif

namespace mr::bench
{
namespace limits
{
constexpr double kLoud = 100.0;             // +40 dBFS: a mistake, or two gain controls at full
constexpr double kRunaway = 1.0e4;          // +80 dBFS: no gain structure needs this
constexpr double kLevelDb = 3.0;            // default setting against bypass
constexpr double kDcFail = 0.01, kDcWarn = 0.001;
constexpr double kNoiseDb = -70.0;
constexpr double kAliasDb = -80.0;          // against the fundamental, 1 kHz at -20 dBFS
constexpr double kAudibleDb = 1.0;          // change in the most affected 5 % of the picture
constexpr double kLatencySeconds = 0.0005;
constexpr double kCpuPercent = 2.0, kCircuitCpuPercent = 6.0;
constexpr double kSameMeanDb = 0.5, kSameTopDb = 2.0;
}

struct Problem
{
    bool fail = true;                       // false: worth a look
    std::string check, text;
};

template <typename... Args>
std::string text (const char* format, Args... args)
{
    char buffer[512];
    std::snprintf (buffer, sizeof buffer, format, args...);
    return buffer;
}

// What each thread is busy with, for the message when an effect crashes.
struct Now { static inline thread_local const char* effect = nullptr; static inline thread_local const char* step = ""; };

// Works together with AllocationHooks.h; counts nothing without it.
class AllocationWatch
{
public:
    AllocationWatch() noexcept : start_ (count_), startWaits_ (waits_) { ++depth_; }
    ~AllocationWatch() { --depth_; }
    AllocationWatch (const AllocationWatch&) = delete;
    AllocationWatch& operator= (const AllocationWatch&) = delete;
    long long count() const noexcept { return count_ - start_; }
    long long waits() const noexcept { return waits_ - startWaits_; }     // locks, files, sleeping: only seen on Windows
    static const char* lastWait() noexcept { return lastWait_; }          // on this thread
    static void note() noexcept { if (depth_ > 0) ++count_; }
    static void noteWait (const char* what) noexcept { if (depth_ > 0) { ++waits_; lastWait_ = what; if (whoWaits != nullptr) whoWaits(); } }
    static inline void (*whoWaits) () = nullptr;                          // for looking closer: called where the thread may wait
private:
    static inline thread_local int depth_ = 0;
    static inline thread_local long long count_ = 0, waits_ = 0;
    static inline thread_local const char* lastWait_ = "";
    long long start_, startWaits_;
};

// Around one call on the audio thread, in tests that run many of them. The faults of
// all threads add up: allocations, frees, and calls that can make the thread wait.
class AudioCall
{
public:
    ~AudioCall()
    {
        if (watch_.waits() > 0) lastWait = AllocationWatch::lastWait();
        if (watch_.count() + watch_.waits() > 0) faults += watch_.count() + watch_.waits();
    }
    static inline std::atomic<long long> faults { 0 };
    static inline std::atomic<const char*> lastWait { nullptr };          // null: nothing but memory
private:
    AllocationWatch watch_;
};

class FlushToZero
{
public:
#if defined (_M_X64) || defined (__x86_64__)
    explicit FlushToZero (bool on) noexcept : old_ (_mm_getcsr()) { _mm_setcsr (on ? (old_ | 0x8040u) : (old_ & ~0x8040u)); }
    ~FlushToZero() { _mm_setcsr (old_); }
private:
    unsigned old_;
#elif defined (__aarch64__)
    explicit FlushToZero (bool on) noexcept
    {
        __asm__ __volatile__ ("mrs %0, fpcr" : "=r" (old_));
        const uint64_t bit = 1ull << 24, next = on ? (old_ | bit) : (old_ & ~bit);
        __asm__ __volatile__ ("msr fpcr, %0" : : "r" (next));
    }
    ~FlushToZero() { __asm__ __volatile__ ("msr fpcr, %0" : : "r" (old_)); }
private:
    uint64_t old_ = 0;
#else
    explicit FlushToZero (bool) noexcept {}
#endif
};

// --- running an effect ------------------------------------------------------------
struct Setup
{
    const EffectDef* def = nullptr;
    std::string resource;                   // a file for blocks that play one, else empty
};

// Parameter value at a position 0..1 of the knob's travel.
inline float atPosition (const ParamSpec& p, double position)
{
    const double x = std::clamp (position, 0.0, 1.0), range = (double) p.max - p.min;
    if (p.unit == Unit::choice || p.unit == Unit::onOff) return (float) std::round (p.min + x * range);
    return (float) (p.min + range * std::pow (x, 1.0 / (p.skew > 0.0f ? p.skew : 1.0f)));
}

inline std::vector<float> allAt (const EffectInfo& info, double position)
{
    std::vector<float> v;
    for (const auto& p : info.params) v.push_back (atPosition (p, position));
    return v;
}

inline std::vector<float> defaults (const EffectInfo& info)
{
    std::vector<float> v;
    for (const auto& p : info.params) v.push_back (p.def);
    return v;
}

class Random
{
public:
    explicit Random (uint32_t seed) : noise_ (seed) {}
    double unit() noexcept                        { return 0.5 * (noise_.next() + 1.0); }
    int below (int n) noexcept                    { return std::min (n - 1, (int) (unit() * n)); }
    // The ends of the travel are where things break, so they come up often.
    double position() noexcept                    { const double x = unit(); return x < 0.15 ? 0.0 : (x > 0.85 ? 1.0 : unit()); }
    std::vector<float> settings (const EffectInfo& info) { std::vector<float> v; for (const auto& p : info.params) v.push_back (atPosition (p, position())); return v; }
private:
    dsp::Noise noise_;
};

// Turns knobs while the effect runs, in blocks of changing length.
class Jumps
{
public:
    Jumps (const EffectInfo& info, double fs, uint32_t seed) : info_ (info), fs_ (fs), random_ (seed) {}
    int step (Effect& fx, int maxBlock) noexcept
    {
        const int n = 1 + random_.below (maxBlock), count = (int) info_.params.size();
        due_ -= n;
        if (due_ <= 0 && count > 0)
        {
            due_ = 1 + (int) (-std::log (random_.unit() + 1.0e-6) * 0.004 * fs_);
            if (random_.unit() < 0.1) for (int i = 0; i < count; ++i) set (fx, i);
            else set (fx, random_.below (count));
        }
        return n;
    }
private:
    void set (Effect& fx, int i) noexcept { fx.setParameter (i, atPosition (info_.params[(size_t) i], random_.position())); }
    const EffectInfo& info_;
    double fs_;
    Random random_;
    int due_ = 0;
};

struct Health
{
    long long nonFinite = 0, subnormal = 0, allocations = 0, waits = 0;
    const char* lastWait = "";
    int firstNonFinite = -1;
    double peak = 0.0;
    double peakEarly = 0.0, peakLate = 0.0; // second and last quarter: under a steady signal the late one is no higher
    bool runaway() const noexcept { return peak > limits::kRunaway || (peak > limits::kLoud && peakLate > 1.2 * peakEarly); }
};

class Subject
{
public:
    Subject (const Setup& setup, const std::vector<float>& values, double fs = 48000.0, int maxBlock = 64) : fs_ (fs)
    {
        const FlushToZero audioThread (true);
        fx_ = setup.def->create();
        if (fx_ == nullptr) throw std::runtime_error ("create() returned nothing");
        fx_->prepare (fs, maxBlock);
        std::string error;
        if (! setup.resource.empty() && ! fx_->loadResource (setup.resource, error)) throw std::runtime_error ("the test file was refused: " + error);
        set (values);
        fx_->reset();
        if (! setup.resource.empty())
        {
            // The file is taken over, and possibly faded in, by process().
            Stereo quiet ((int) (0.1 * fs));
            run (quiet, maxBlock);
            fx_->collectGarbage();
            fx_->reset();
        }
    }

    Effect& effect() noexcept { return *fx_; }
    void set (const std::vector<float>& values) { for (size_t i = 0; i < values.size(); ++i) fx_->setParameter ((int) i, values[i]); }

    Health run (Stereo& s, int block, const float* sidechain = nullptr, Jumps* jumps = nullptr, bool flush = true)
    {
        Health h;
        const FlushToZero audioThread (flush);
        for (int i = 0; i < s.size();)
        {
            const AllocationWatch watch;
            Block b;
            b.numSamples = std::min (jumps != nullptr ? jumps->step (*fx_, block) : block, s.size() - i);
            b.left = s.l.data() + i; b.right = s.r.data() + i;
            b.sidechain = sidechain != nullptr ? sidechain + i : nullptr;
            b.transport = { 120.0, (double) position_ / fs_ * 2.0, true };
            const int n = b.numSamples;
            fx_->process (b);
            h.allocations += watch.count();
            if (watch.waits() > 0) { h.waits += watch.waits(); h.lastWait = AllocationWatch::lastWait(); }
            i += n; position_ += n;
        }
        for (const auto* side : { &s.l, &s.r }) for (size_t i = 0; i < side->size(); ++i)
        {
            // Looking at the bits works whatever the compiler assumes about NaN.
            const uint32_t bits = std::bit_cast<uint32_t> ((*side)[i]), exponent = bits & 0x7F800000u, mantissa = bits & 0x007FFFFFu;
            if (exponent == 0x7F800000u) { ++h.nonFinite; if (h.firstNonFinite < 0 || (int) i < h.firstNonFinite) h.firstNonFinite = (int) i; }
            else if (exponent == 0 && mantissa != 0) ++h.subnormal;
            else
            {
                const double x = std::abs ((*side)[i]);
                h.peak = std::max (h.peak, x);
                const size_t quarter = i * 4 / side->size();
                if (quarter == 1) h.peakEarly = std::max (h.peakEarly, x); else if (quarter == 3) h.peakLate = std::max (h.peakLate, x);
            }
        }
        return h;
    }

private:
    std::unique_ptr<Effect> fx_;
    double fs_;
    long long position_ = 0;
};

inline Stereo render (const Setup& setup, const std::vector<float>& values, Stereo signal, const float* sidechain = nullptr, double fs = 48000.0)
{
    Subject x (setup, values, fs);
    x.run (signal, 64, sidechain);
    return signal;
}

// A switch played like a pedal while the phrase runs: two short presses, then one
// held for a quarter of a second. Records and starts a loop, freezes and lets go.
constexpr std::pair<double, float> kPresses[] { { 0.30, 1.0f }, { 0.36, 0.0f }, { 0.80, 1.0f }, { 0.86, 0.0f }, { 1.30, 1.0f }, { 1.55, 0.0f } };

inline Stereo renderPlayed (const Setup& setup, std::vector<float> values, int played, const Stereo& signal, const float* sidechain = nullptr)
{
    if (played < 0) return render (setup, values, signal, sidechain);
    values[(size_t) played] = 0.0f;
    Subject x (setup, values);
    Stereo out;
    size_t at = 0;
    const auto until = [&] (size_t end)
    {
        Stereo part;
        part.l.assign (signal.l.begin() + (std::ptrdiff_t) at, signal.l.begin() + (std::ptrdiff_t) end);
        part.r.assign (signal.r.begin() + (std::ptrdiff_t) at, signal.r.begin() + (std::ptrdiff_t) end);
        x.run (part, 64, sidechain != nullptr ? sidechain + at : nullptr);
        out.l.insert (out.l.end(), part.l.begin(), part.l.end()); out.r.insert (out.r.end(), part.r.begin(), part.r.end());
        at = end;
    };
    for (const auto& [seconds, value] : kPresses) { until ((size_t) (seconds * 48000.0)); x.effect().setParameter (played, value); }
    until (signal.l.size());
    return out;
}

// Energy of the difference against the energy of the reference.
inline double residualDb (const Stereo& a, const Stereo& reference)
{
    double diff = 0.0, ref = 0.0;
    for (size_t i = 0; i < std::min (a.l.size(), reference.l.size()); ++i)
    {
        const double dl = (double) a.l[i] - reference.l[i], dr = (double) a.r[i] - reference.r[i];
        diff += dl * dl + dr * dr;
        ref += (double) reference.l[i] * reference.l[i] + (double) reference.r[i] * reference.r[i];
    }
    if (diff <= 0.0) return -200.0;
    return ref > 0.0 ? std::max (-200.0, 10.0 * std::log10 (diff / ref)) : 200.0;
}

// --- picture: band levels over time -------------------------------------------------
// Close to what a listener can tell apart. Two layers: third octaves in 85 ms
// frames, and octaves in 21 ms frames for attacks. Left, right, mid and side.
struct Picture
{
    std::vector<float> fine, fast;          // dB
    double level = -200.0;                  // mean power, dB
};

inline std::vector<float> pictureLayer (const Stereo& s, double fs, int size, double lowest, int perOctave, int bands)
{
    std::vector<double> window ((size_t) size);
    double sum = 0.0;
    for (int i = 0; i < size; ++i) { const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / size); window[(size_t) i] = w; sum += w * w; }
    const double scale = 2.0 / (sum * size);

    std::vector<int> band ((size_t) size / 2 + 1, -1);
    for (size_t k = 1; k < band.size(); ++k)
    {
        const int b = (int) std::floor (std::log2 ((double) k * fs / size / lowest) * perOctave + 0.5);
        if (b >= 0 && b < bands) band[k] = b;
    }
    std::vector<float> out;
    std::vector<double> e ((size_t) bands * 4);
    for (int at = 0; at + size <= s.size(); at += size / 2)
    {
        const Spectra f = spectra (s, at, size, &window);
        std::fill (e.begin(), e.end(), 0.0);
        for (size_t k = 1; k < band.size(); ++k)
        {
            if (band[k] < 0) continue;
            double* x = e.data() + band[k] * 4;
            x[0] += std::norm (f.l[k]); x[1] += std::norm (f.r[k]);
            x[2] += 0.25 * std::norm (f.l[k] + f.r[k]); x[3] += 0.25 * std::norm (f.l[k] - f.r[k]);
        }
        for (double v : e) out.push_back ((float) powerDb (v * scale));
    }
    return out;
}

inline Picture picture (const Stereo& s, double fs = 48000.0)
{
    Picture p;
    p.fine = pictureLayer (s, fs, 4096, 50.0, 3, 26);
    p.fast = pictureLayer (s, fs, 1024, 100.0, 1, 8);
    p.level = powerDb (0.5 * (power (s.l) + power (s.r)));
    return p;
}

// dB, over everything either side can be heard in, and over the most different 5 % of that.
struct Distance { double mean = 0.0, top = 0.0; };

inline Distance compare (const Picture& a, const Picture& b, bool matchLevel = false)
{
    const double shift = matchLevel && a.level > -190.0 && b.level > -190.0 ? a.level - b.level : 0.0;
    const double floor = std::max (std::max (a.level, b.level + shift) - 50.0, -100.0);
    Distance d;
    std::vector<float> diff;
    for (const auto layer : { &Picture::fine, &Picture::fast })
    {
        const auto& x = a.*layer; const auto& y = b.*layer;
        diff.clear();
        double sum = 0.0;
        for (size_t i = 0; i < std::min (x.size(), y.size()); ++i)
        {
            const double u = std::max ((double) x[i], floor), v = std::max (y[i] + shift, floor);
            if (u > floor || v > floor) { diff.push_back ((float) std::abs (u - v)); sum += diff.back(); }
        }
        if (diff.empty()) continue;
        if (layer == &Picture::fine) d.mean = sum / (double) diff.size();
        const size_t count = std::max<size_t> (1, diff.size() / 20);
        std::nth_element (diff.begin(), diff.begin() + (std::ptrdiff_t) count, diff.end(), std::greater<float>());
        d.top = std::max (d.top, std::accumulate (diff.begin(), diff.begin() + (std::ptrdiff_t) count, 0.0) / (double) count);
    }
    return d;
}

// --- 1. stability ------------------------------------------------------------------
struct Stability
{
    struct Case { std::string signal; double fs = 0.0; int block = 0; Health health; };
    int cases = 0;
    std::vector<Case> faults;
    Case loudest;
    long long allocations = 0, waits = 0;
    std::string lastWait;
    bool subnormalTail = false;             // with flush-to-zero off the output never leaves the subnormal range
    double blockSizeDb = -200.0;            // difference between block sizes 1, 32 and 512
    double repeatDb = -200.0;               // difference between two fresh instances
    double afterResetDb = -200.0, idleDb = -200.0; // silence after loud sound and reset(), against a fresh instance
};

inline Stability measureStability (const Setup& setup)
{
    Now::step = "stability";
    const EffectInfo& info = setup.def->info;
    const auto def = defaults (info);
    Stability out;
    const auto judge = [&out] (const char* name, double fs, int block, const Health& h, bool steady = false)
    {
        ++out.cases;
        const Stability::Case c { name, fs, block, h };
        if (h.nonFinite > 0 || h.subnormal > 0 || h.peak > limits::kRunaway || (steady && h.runaway())) out.faults.push_back (c);
        if (h.peak > out.loudest.health.peak) out.loudest = c;
        out.allocations += h.allocations;
        if (h.waits > 0) { out.waits += h.waits; out.lastWait = h.lastWait; }
    };

    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        // Shorter at high rates: a sample there costs as much as any other. Noise,
        // squares and jumps differ between the sides, sweep and impulses do not.
        const double scale = std::min (1.0, std::sqrt (48000.0 / fs));
        const std::pair<const char*, Stereo> signals[] {
            { "silence",      Stereo ((int) (0.03 * scale * fs)) },
            { "noise",        noiseSignal (fs, 0.1 * scale, 0.5) },
            { "sine sweep",   sweepSignal (fs, 0.25 * scale, 0.5) },
            { "impulses",     impulseSignal (fs, 0.08 * scale) },
            { "square waves", squareSignal (fs, 0.12 * scale) },
        };
        const Stereo busy = noiseSignal (fs, 0.25 * scale, 0.7, 0xBEEFu);
        Stereo first;
        for (int block : { 1, 32, 512 })
        {
            Subject x (setup, def, fs, block);
            for (const auto& [name, signal] : signals)
            {
                Stereo s = signal;
                x.effect().reset();
                judge (name, fs, block, x.run (s, block));
                if (fs == 48000.0 && name == std::string ("noise"))
                {
                    if (block == 1) first = s; else out.blockSizeDb = std::max (out.blockSizeDb, residualDb (s, first));
                }
            }
            Jumps jumps (info, fs, (uint32_t) fs * 31u + (uint32_t) block);
            Stereo s = busy;
            x.effect().reset();
            judge ("random parameter jumps", fs, block, x.run (s, block, busy.r.data(), &jumps));
        }
    }

    // Runaway feedback needs time at one setting, which the jumps never give it.
    {
        Random random (0xA11u);
        const std::pair<std::vector<float>, double> held[] {
            { allAt (info, 1.0), 3.0 }, { allAt (info, 0.0), 1.0 },
            { random.settings (info), 1.0 }, { random.settings (info), 1.0 }, { random.settings (info), 1.0 }, { random.settings (info), 1.0 },
        };
        int index = 0;
        for (const auto& [values, seconds] : held)
        {
            static constexpr const char* names[] { "squares, every control at maximum", "squares, every control at minimum", "squares, random setting 1",
                                                   "squares, random setting 2", "squares, random setting 3", "squares, random setting 4" };
            Subject x (setup, values, 48000.0, 512);
            // One pitch throughout, so that a rising output can only be the effect's doing.
            Stereo s = squareSignal (48000.0, 2.0 * seconds);
            s.l.resize (s.l.size() / 2); s.r = s.l;
            judge (names[index++], 48000.0, 512, x.run (s, 512), true);
        }
    }

    {
        // Any decaying filter passes through the subnormal range once. A fault is
        // to stay there: rounding then holds the state up and the processor crawls.
        Subject x (setup, def);
        Stereo s = noiseSignal (48000.0, 0.1, 0.5);
        x.run (s, 64, nullptr, nullptr, false);
        for (int round = 0; round < 2; ++round)
        {
            Stereo quiet (57600), end (12000);
            x.run (quiet, 64, nullptr, nullptr, false);
            out.subnormalTail = x.run (end, 64, nullptr, nullptr, false).subnormal > 0;
            if (! out.subnormalTail) break;
        }
    }
    {
        const Stereo noise = noiseSignal (48000.0, 0.3, 0.5);
        Subject x (setup, def), fresh (setup, def);
        Stereo a = noise, quietAfter (4800), quietFresh (4800);
        x.run (a, 64);
        x.effect().collectGarbage(); // the control thread's timer: some blocks prepare a fresh state there
        x.effect().reset();
        x.run (quietAfter, 64);
        fresh.run (quietFresh, 64);
        out.afterResetDb = loudestSideDb (quietAfter);
        out.idleDb = loudestSideDb (quietFresh);
        out.repeatDb = residualDb (render (setup, def, noise), render (setup, def, noise));
    }
    return out;
}

// --- 2. frequency response at low level -----------------------------------------------
// Sixty sines at once, each exactly on a bin, -60 dBFS together. `gain` is the part
// of the output that follows the sine; `band` is all the power near it, which is
// what counts when a chorus or a phaser keeps moving the phase.
struct Response { std::vector<double> hz, gainLeft, gainRight, band; };

inline Response measureResponse (const Setup& setup)
{
    Now::step = "frequency response";
    constexpr int n = 32768; constexpr double fs = 48000.0;
    std::vector<int> bins;
    for (int i = 0; i < 61; ++i)
    {
        const int bin = (int) std::lround (20.0 * std::pow (1000.0, i / 60.0) * n / fs);
        if (bins.empty() || bin > bins.back()) bins.push_back (bin);
    }
    const double amp = dsp::dbToGain (-60.0) * std::sqrt (2.0 / (double) bins.size());
    std::vector<Complex> d ((size_t) n);
    Random random (0x70AEu);
    for (int bin : bins) d[(size_t) bin] = std::polar (amp * n, 2.0 * kPi * random.unit());
    Fft::of (n).inverse (d);

    Subject x (setup, defaults (setup.def->info));
    const double wait = std::clamp (x.effect().tailSeconds(), 0.5, 3.0);
    const int periods = 1 + (int) std::ceil (wait * fs / n);
    Stereo in (n * (periods + 1));
    for (size_t i = 0; i < in.l.size(); ++i) in.l[i] = in.r[i] = (float) d[i % (size_t) n].real();
    Stereo out = in;
    x.run (out, 64);

    const int at = n * periods;
    const Spectra a = spectra (in, at, n), b = spectra (out, at, n);
    Response r;
    for (size_t i = 0; i < bins.size(); ++i)
    {
        const auto bin = (size_t) bins[i];
        const size_t lo = i == 0 ? bin * 9 / 10 : (size_t) std::sqrt ((double) bin * bins[i - 1]) + 1;
        const size_t hi = i + 1 == bins.size() ? bin * 21 / 20 : (size_t) std::sqrt ((double) bin * bins[i + 1]);
        double sum = 0.0;
        for (size_t k = std::max<size_t> (lo, 1); k <= hi && k < b.l.size(); ++k) sum += 0.5 * (std::norm (b.l[k]) + std::norm (b.r[k]));
        r.hz.push_back ((double) bin * fs / n);
        r.gainLeft.push_back (powerDb (std::norm (b.l[bin]) / std::norm (a.l[bin])));
        r.gainRight.push_back (powerDb (std::norm (b.r[bin]) / std::norm (a.r[bin])));
        r.band.push_back (powerDb (sum / std::norm (a.l[bin])));
    }
    return r;
}

// --- 3. distortion, noise and DC ---------------------------------------------------------
struct Harmonics
{
    double inputDb = 0.0;                   // peak, dBFS
    std::array<double, 10> levelDb {};      // [0] the fundamental in dBFS, [1..9] harmonics 2..10 against it
    double thdPercent = 0.0;
    double aliasDb = -200.0;                // strongest folded harmonic, against the fundamental
    double restDb = -200.0;                 // everything that is not a harmonic: noise, modulation, aliases
    double dc = 0.0;
    bool hasFundamental = true;             // false for an octaver, a ring modulator, a closed gate
};

inline Harmonics measureHarmonics (const Setup& setup, double inputDb)
{
    Now::step = "harmonics";
    // The bin number is prime, so folded harmonics never land on a true one.
    constexpr int n = 32768, bin = 683;
    Stereo s (n + 28800);
    const int at = s.size() - n;
    for (int i = 0; i < s.size(); ++i) s.l[(size_t) i] = s.r[(size_t) i] = (float) (dsp::dbToGain (inputDb) * std::sin (2.0 * kPi * (double) ((long long) bin * i % n) / n));
    Subject x (setup, defaults (setup.def->info));
    x.run (s, 64);
    if (power (s.r) > power (s.l)) std::swap (s.l, s.r);

    const auto y = spectra (s, at, n).l;
    const auto level = [&y] (int k) { return std::norm (y[(size_t) k]) * 4.0 / ((double) n * n); }; // squared amplitude
    Harmonics h;
    h.inputDb = inputDb;
    h.dc = y[0].real() / n;
    const double fundamental = level (bin);
    h.levelDb[0] = powerDb (fundamental);
    h.hasFundamental = h.levelDb[0] > -100.0;
    double harmonics = 0.0, all = 0.0, onHarmonics = 0.0;
    for (int k = 1; k < n / 2; ++k) all += level (k);
    for (int k = 1; k * bin < n / 2; ++k) onHarmonics += level (k * bin);
    for (int k = 2; k <= 10; ++k) { const double p = level (k * bin); harmonics += p; h.levelDb[(size_t) k - 1] = h.hasFundamental ? powerDb (p / fundamental) : -200.0; }
    if (! h.hasFundamental) return h;
    h.thdPercent = 100.0 * std::sqrt (harmonics / fundamental);
    h.restDb = powerDb (std::max (0.0, all - onHarmonics) / fundamental);
    for (int k = n / 2 / bin + 1; k < 400; ++k)
    {
        int folded = (int) ((long long) k * bin % n);
        if (folded > n / 2) folded = n - folded;
        if (folded < 12 || folded > n / 2 - 12 || folded % bin < 12 || folded % bin > bin - 12) continue;
        // Noise and sidebands raise the neighbours too; an alias stands alone.
        double around = 0.0;
        for (int j = 2; j <= 9; ++j) around = std::max (around, std::max (level (folded - j), level (folded + j)));
        const double line = level (folded);
        if (line > 10.0 * around) h.aliasDb = std::max (h.aliasDb, powerDb (line / fundamental));
    }
    return h;
}

struct Idle { double rmsDb = -200.0, peakDb = -200.0, dc = 0.0; };

inline Idle measureIdle (const Setup& setup)
{
    Now::step = "noise floor";
    Subject x (setup, defaults (setup.def->info));
    Stereo settle (24000), s (48000);
    x.run (settle, 64);
    const Health h = x.run (s, 64);
    double left = 0.0, right = 0.0;
    for (size_t i = 0; i < s.l.size(); ++i) { left += s.l[i]; right += s.r[i]; }
    left /= s.size(); right /= s.size();
    Idle idle;
    idle.dc = std::abs (left) > std::abs (right) ? left : right;
    idle.rmsDb = powerDb (std::max (power (s.l) - left * left, power (s.r) - right * right));
    idle.peakDb = powerDb (h.peak * h.peak);
    return idle;
}

// --- 4. latency and tail ---------------------------------------------------------------------
struct Latency
{
    double fs = 0.0;
    int reported = 0;
    double measured = -1.0;                 // samples; -1: nothing came out
    bool correlated = true;                 // false: judged by when sound starts, a few ms uncertain
    bool otherSettings = false;             // the shortest path only shows at another setting
};

inline std::pair<double, bool> firstArrival (const Setup& setup, const std::vector<float>& values, double fs, int* reported = nullptr)
{
    const int n = fs > 50000.0 ? 131072 : 65536, burst = (int) (0.35 * fs);
    Stereo in (n);
    Random random (0x1A7Eu);
    const double amp = dsp::dbToGain (kPlayingLevelDb) * std::sqrt (3.0); // four uniform values from -0.5 to 0.5 have an rms of 1 / sqrt (3)
    for (int i = 0; i < burst; ++i)
        in.l[(size_t) i] = in.r[(size_t) i] = (float) (amp * (random.unit() + random.unit() + random.unit() + random.unit() - 2.0));
    Subject subject (setup, values, fs);
    if (reported != nullptr) *reported = subject.effect().latencySamples();
    Stereo out = in;
    subject.run (out, 64);
    if (power (out.r) > power (out.l)) std::swap (out.l, out.r);
    if (powerDb (power (out.l)) < -110.0) return { -1.0, true };

    // Impulse response from input to output. Holds for a distorted signal as well.
    const Spectra a = spectra (in, 0, n), b = spectra (out, 0, n);
    double mean = 0.0;
    for (const auto& v : a.l) mean += std::norm (v) / (double) a.l.size();
    std::vector<Complex> h ((size_t) n);
    for (size_t k = 0; k <= (size_t) n / 2; ++k)
    {
        h[k] = b.l[k] * std::conj (a.l[k]) / (std::norm (a.l[k]) + 0.001 * mean);
        if (k > 0 && k < (size_t) n / 2) h[(size_t) n - k] = std::conj (h[k]);
    }
    Fft::of (n).inverse (h);
    std::vector<double> size ((size_t) n);
    for (size_t i = 0; i < size.size(); ++i) size[i] = std::abs (h[i].real());
    const double peak = *std::max_element (size.begin(), size.end());
    std::vector<double> sorted = size;
    std::nth_element (sorted.begin(), sorted.begin() + n / 2, sorted.end());
    const double sigma = sorted[(size_t) n / 2] / 0.6745;
    if (peak > 12.0 * sigma)
    {
        const double threshold = std::max (0.03 * peak, 6.0 * sigma);
        for (int i = 0; i < n * 3 / 4; ++i) if (size[(size_t) i] >= threshold) return { i, true };
    }
    // Pitch shifters and ring modulators: the moment sound starts.
    const double threshold = 0.1 * std::sqrt (power (out.l, 0, (size_t) burst * 2));
    for (int i = 0; i < n; ++i) if (std::abs (out.l[(size_t) i]) >= threshold) return { i, false };
    return { -1.0, false };
}

inline Latency measureLatency (const Setup& setup, double fs)
{
    Now::step = "latency";
    const EffectInfo& info = setup.def->info;
    const double tolerance = limits::kLatencySeconds * fs;
    Latency out;
    out.fs = fs;
    std::tie (out.measured, out.correlated) = firstArrival (setup, defaults (info), fs, &out.reported);

    // Late sound may be the effect itself, an echo without the dry signal. A true
    // latency is there at every setting, so look for one where sound comes sooner.
    std::vector<std::vector<float>> tries { allAt (info, 0.0), allAt (info, 0.5), allAt (info, 1.0) };
    for (size_t i = 0; i < info.params.size(); ++i)
        for (double position : { 0.0, 1.0 }) { auto v = defaults (info); v[i] = atPosition (info.params[i], position); tries.push_back (v); }
    for (const auto& values : tries)
    {
        if (out.measured >= 0.0 && out.measured <= out.reported + tolerance) break;
        const auto [samples, correlated] = firstArrival (setup, values, fs);
        if (samples >= 0.0 && (out.measured < 0.0 || samples < out.measured)) { out.measured = samples; out.correlated = correlated; out.otherSettings = true; }
    }
    return out;
}

struct Tail { double reported = 0.0, measured = 0.0; bool stillRinging = false; };

// Time until the output has fallen by 60 dB for good, or into the effect's own noise.
inline Tail measureTail (const Setup& setup, double idleRmsDb)
{
    Now::step = "tail";
    Subject x (setup, defaults (setup.def->info));
    Tail t;
    t.reported = x.effect().tailSeconds();
    Stereo s = noiseSignal (48000.0, 0.3, 0.25);
    const size_t start = s.l.size();
    s.l.resize (start + (size_t) (48000.0 * std::clamp (t.reported * 1.3 + 0.5, 1.0, 10.0)), 0.0f); s.r.resize (s.l.size(), 0.0f);
    x.run (s, 64);
    double loudest = 0.0;
    for (size_t i = 0; i < start; i += 480) loudest = std::max (loudest, std::max (power (s.l, i, i + 480), power (s.r, i, i + 480)));
    const double threshold = std::max ({ loudest * 1.0e-6, 10.0 * std::pow (10.0, idleRmsDb / 10.0), 1.0e-12 });
    for (size_t i = start; i < s.l.size(); i += 480)
        if (std::max (power (s.l, i, i + 480), power (s.r, i, i + 480)) > threshold) t.measured = (double) (i + 480 - start) / 48000.0;
    t.stillRinging = std::max (power (s.l, s.l.size() - 480), power (s.r, s.r.size() - 480)) > threshold;
    return t;
}

// --- 5. parameters --------------------------------------------------------------------------
struct ParamResult
{
    std::string id;
    double changeDb = 0.0;                  // largest change against the default setting
    float at = 0.0f;                        // the value that made it
    bool audible = false;
    bool waveOnly = false;                  // the waveform changes, the picture does not: a phase, a few milliseconds
    bool needsOthers = false;               // only audible together with other settings
    std::vector<std::pair<std::string, std::string>> sameChoices;
};

inline std::vector<ParamResult> measureParams (const Setup& setup, const Stereo& phrase, const Stereo& stereoPhrase, double repeatDb)
{
    Now::step = "parameters";
    const EffectInfo& info = setup.def->info;
    const auto def = defaults (info);
    const Stereo base = render (setup, def, phrase);
    const Picture basePicture = picture (base);
    // An effect with a random part never sounds the same twice: that much is no change.
    const double needed = std::max (limits::kAudibleDb, 1.5 * compare (basePicture, picture (render (setup, def, phrase))).top);
    std::vector<float> key = noiseSignal (48000.0, kPhraseSeconds, 0.5).l;
    for (size_t i = 0; i < key.size(); ++i) if ((i / 12000) % 2 == 1) key[i] = 0.0f; // a pulsing side-chain

    std::vector<ParamResult> out;
    for (size_t p = 0; p < info.params.size(); ++p)
    {
        const ParamSpec& spec = info.params[p];
        ParamResult r;
        r.id = spec.id;
        const auto consider = [&] (const Stereo& s, float value)
        {
            const double d = compare (basePicture, picture (s)).top;
            if (d > r.changeDb) { r.changeDb = d; r.at = value; }
            // A level change of d dB leaves this much; a turned phase leaves far more.
            const double fromLevel = dsp::gainToDb (dsp::dbToGain (d) - 1.0);
            if (repeatDb < -80.0 && residualDb (s, base) > std::max (-40.0, fromLevel + 12.0)) r.waveOnly = true;
        };
        // Renders every choice with the other settings as in `v` and names the ones that are the same.
        const auto tryChoices = [&] (std::vector<float> v, int played, const Stereo& input, const float* side, bool againstDefault)
        {
            std::vector<Stereo> all;
            for (size_t c = 0; c < spec.choices.size(); ++c)
            {
                v[p] = (float) c;
                all.push_back (renderPlayed (setup, v, played, input, side));
                if (againstDefault) consider (all.back(), v[p]);
                for (size_t e = 0; e < c && repeatDb < -80.0; ++e)
                    if (residualDb (all[c], all[e]) < -80.0) { r.sameChoices.push_back ({ spec.choices[e], spec.choices[c] }); break; }
            }
        };
        const bool list = spec.unit == Unit::choice && spec.choices.size() > 2;

        if (list) tryChoices (def, -1, phrase, nullptr, true);
        else for (double position : { 0.0, 1.0, 0.5 })
        {
            if (r.changeDb >= needed) break;
            auto v = def; v[p] = atPosition (spec, position);
            if (v[p] != def[p]) consider (render (setup, v, phrase), v[p]);
        }
        r.audible = r.changeDb >= needed;
        if (! r.audible) r.sameChoices.clear();

        // A note value does nothing while sync is off, a width nothing to a mono input,
        // a fade-out nothing until the switch is let go. Look for a situation that
        // brings the parameter out: first other settings, then every switch in play.
        Random random (0x5E77u + (uint32_t) p);
        const auto tryContext = [&] (std::vector<float> v, int played, const Stereo& input, const float* side)
        {
            std::vector<Picture> seen;
            for (double position : { 0.0, 1.0, 0.5 })
            {
                v[p] = atPosition (spec, position);
                // The switch itself: played against left alone.
                seen.push_back (picture (renderPlayed (setup, v, played == (int) p && position == 0.0 ? -1 : played, input, side)));
                for (size_t e = 0; e + 1 < seen.size(); ++e)
                {
                    const double d = compare (seen[e], seen.back()).top;
                    if (d > r.changeDb) { r.changeDb = d; r.at = v[p]; }
                }
                if (r.changeDb >= needed) { r.audible = r.needsOthers = true; break; }
            }
            if (r.audible && list) tryChoices (v, played, input, side, false);
        };
        for (int i = 0; i < 6 && ! r.audible; ++i)
            tryContext (i == 0 ? allAt (info, 0.75) : (i == 1 ? allAt (info, 0.5) : random.settings (info)), -1, i % 2 == 0 ? phrase : stereoPhrase, i % 3 == 2 ? key.data() : nullptr);
        for (size_t q = 0; q < info.params.size() && ! r.audible; ++q)
        {
            if (info.params[q].unit != Unit::onOff) continue;
            if (q == p && r.waveOnly) continue; // turning the phase over in mid-note clicks, which proves nothing
            for (int i = 0; i < 6 && ! r.audible; ++i)
                tryContext (i == 0 ? def : random.settings (info), (int) q, phrase, nullptr);
        }
        for (int i = 0; i < 6 && ! r.audible; ++i)
            tryContext (random.settings (info), -1, i % 2 == 0 ? phrase : stereoPhrase, i % 3 == 2 ? key.data() : nullptr);
        if (r.audible) r.waveOnly = false;
        out.push_back (std::move (r));
    }
    return out;
}

// --- 6. level against bypass --------------------------------------------------------------------
// Loudness with the ear's weighting: a shelf for the head, a high-pass for the lows.
inline double loudnessDb (const Stereo& s, double fs = 48000.0)
{
    double sum = 0.0;
    for (const auto* side : { &s.l, &s.r })
    {
        dsp::Biquad shelf, high;
        shelf.highShelf (fs, 1682.0, 0.707, 4.0); high.highpass (fs, 38.0, 0.5);
        for (float x : *side) { const double y = high.process (shelf.process (x)); sum += y * y; }
    }
    return powerDb (sum / (double) s.l.size());
}

// --- 7. processor time -----------------------------------------------------------------------------
struct Cpu { double monoPercent = 0.0, stereoPercent = 0.0, worstBlockPercent = 0.0; };

// Share of one core at 48 kHz in blocks of 64. The same blocks run several times
// and the fastest pass of each counts, so other programs hardly disturb it.
inline Cpu measureCpu (const Setup& setup, const Stereo& phrase, const Stereo& stereoPhrase, int passes = 4)
{
    using Clock = std::chrono::steady_clock;
    Now::step = "processor time";
    constexpr int block = 64, blocks = 188; // a quarter of a second
    constexpr double budget = block / 48000.0;
    Cpu cpu;
    Subject x (setup, defaults (setup.def->info));
    const FlushToZero audioThread (true);
    for (const Stereo* input : { &phrase, &stereoPhrase })
    {
        std::vector<double> best ((size_t) blocks, 1.0e9);
        for (int pass = 0; pass < passes; ++pass)
        {
            x.effect().reset();
            Stereo s = *input;
            for (int i = 0; i < blocks; ++i)
            {
                Block b;
                b.left = s.l.data() + i * block; b.right = s.r.data() + i * block; b.numSamples = block;
                b.transport = { 120.0, i * budget * 2.0, true };
                const auto t0 = Clock::now();
                x.effect().process (b);
                best[(size_t) i] = std::min (best[(size_t) i], std::chrono::duration<double> (Clock::now() - t0).count());
            }
        }
        const double percent = 100.0 * std::accumulate (best.begin(), best.end(), 0.0) / (blocks * budget);
        (input == &phrase ? cpu.monoPercent : cpu.stereoPercent) = percent;
        cpu.worstBlockPercent = std::max (cpu.worstBlockPercent, 100.0 * *std::max_element (best.begin(), best.end()) / budget);
    }
    return cpu;
}

// --- 8. similarity ------------------------------------------------------------------------------------
// The same phrase through the default setting and through every knob at 25, 50 and
// 75 %: a copy with other defaults still gives itself away at the last three.
struct Signature { std::array<Picture, 4> at; std::array<bool, 4> plain {}; }; // plain: silent, or no different from bypass
constexpr const char* kSignatureNames[4] { "default", "knobs at 25 %", "knobs at 50 %", "knobs at 75 %" };

inline std::vector<float> signatureSettings (const EffectInfo& info, size_t which) { return which == 0 ? defaults (info) : allAt (info, 0.25 * (double) which); }

inline Signature measureSignature (const Setup& setup, const Stereo& phrase, const Picture& dry)
{
    Now::step = "signature";
    Signature s;
    for (size_t i = 0; i < s.at.size(); ++i)
    {
        s.at[i] = picture (render (setup, signatureSettings (setup.def->info, i), phrase));
        const Distance d = compare (s.at[i], dry, true);
        s.plain[i] = s.at[i].level < -80.0 || (d.mean < 0.2 && d.top < limits::kAudibleDb);
    }
    return s;
}

struct Likeness
{
    double closest = 1000.0;                // mean dB, level matched; 1000: nothing to compare
    int at = -1;                            // which signature
    int same = 0, compared = 0;             // settings that sound alike, of those that say anything
    bool copy = false;                      // alike wherever the knobs stand the same, whatever the defaults are
    std::array<double, 4> mean { -1.0, -1.0, -1.0, -1.0 };
};

inline Likeness likeness (const Signature& a, const Signature& b)
{
    Likeness l;
    int turned = 0, turnedSame = 0;
    for (size_t i = 0; i < a.at.size(); ++i)
    {
        if (a.plain[i] || b.plain[i]) continue;
        const Distance d = compare (a.at[i], b.at[i], true);
        ++l.compared;
        l.mean[i] = d.mean;
        const bool same = d.mean < limits::kSameMeanDb && d.top < limits::kSameTopDb;
        l.same += same;
        if (i > 0) { ++turned; turnedSame += same; }
        if (d.mean < l.closest) { l.closest = d.mean; l.at = (int) i; }
    }
    l.copy = turned > 0 ? turnedSame == turned : l.same > 0;
    return l;
}

// 1 when one waveform is a scaled, possibly delayed or inverted copy of the other.
inline double bestCorrelation (const Stereo& a, const Stereo& b)
{
    int n = 1;
    while (n < 2 * std::max (a.size(), b.size())) n <<= 1;
    const auto x = spectra (a, 0, n).l, y = spectra (b, 0, n).l;
    std::vector<Complex> d ((size_t) n);
    for (size_t k = 0; k <= (size_t) n / 2; ++k) { d[k] = x[k] * std::conj (y[k]); if (k > 0 && k < (size_t) n / 2) d[(size_t) n - k] = std::conj (d[k]); }
    Fft::of (n).inverse (d);
    double peak = 0.0;
    for (const auto& v : d) peak = std::max (peak, std::abs (v.real()));
    const double energy = std::sqrt (power (a.l) * a.size() * power (b.l) * b.size());
    return energy > 0.0 ? peak / energy : 0.0;
}

// --- everything about one effect -----------------------------------------------------------------------
struct Report
{
    const EffectDef* def = nullptr;
    std::string resourceKind;               // "wav" or "nam" when a test file was loaded
    Stability stability;
    Response response;
    std::vector<Harmonics> harmonics;
    Idle idle;
    std::vector<Latency> latency;
    Tail tail;
    std::vector<ParamResult> params;
    double levelDb = 0.0;
    Cpu cpu;
    Signature signature;
    std::vector<Problem> problems;
    double seconds = 0.0;                   // the bench's own time for it

    bool failed() const noexcept { return std::any_of (problems.begin(), problems.end(), [] (const Problem& p) { return p.fail; }); }
};

inline void checkInfo (const EffectInfo& info, std::vector<Problem>& out)
{
    const auto add = [&out] (bool fail, std::string t) { out.push_back ({ fail, "description", std::move (t) }); };
    const auto dot = info.id.find ('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 == info.id.size()) add (true, "the id '" + info.id + "' is not <family>.<short-name>");
    if (info.name.empty() || info.category.empty()) add (true, "name or category is empty");
    if (info.method != Method::utility && info.note.empty()) add (false, "the note does not say what is modelled and what is approximated");
    if (info.method == Method::circuit && info.reference.empty()) add (false, "a circuit block without a reference");
    for (size_t i = 0; i < info.params.size(); ++i)
    {
        const ParamSpec& p = info.params[i];
        const std::string who = "parameter '" + p.id + "' ";
        if (p.id.empty() || p.name.empty()) add (true, "parameter " + std::to_string (i) + " has no id or no name");
        for (size_t j = 0; j < i; ++j) if (info.params[j].id == p.id) add (true, who + "exists twice");
        if (! (p.min < p.max)) add (true, who + "has no range");
        if (! (p.def >= p.min && p.def <= p.max)) add (true, who + "has a default outside its range");
        if (! (p.skew > 0.0f)) add (true, who + "has a skew that is not positive");
        if (p.unit == Unit::choice && (p.choices.size() < 2 || p.min != 0.0f || p.max != (float) p.choices.size() - 1.0f)) add (true, who + "has a range that does not match its list of choices");
        if (p.unit != Unit::choice && ! p.choices.empty()) add (true, who + "has choices but another unit");
        if (p.unit == Unit::onOff && (p.min != 0.0f || p.max != 1.0f)) add (true, who + "is a switch without the range 0 to 1");
    }
}

inline void judge (Report& r)
{
    auto& out = r.problems;
    const auto add = [&out] (bool fail, const char* check, std::string t) { out.push_back ({ fail, check, std::move (t) }); };
    const EffectInfo& info = r.def->info;
    checkInfo (info, out);

    const auto& st = r.stability;
    const bool finite = std::none_of (st.faults.begin(), st.faults.end(), [] (const auto& c) { return c.health.nonFinite > 0; });
    std::vector<std::string> told;
    for (const auto& c : st.faults)
    {
        // One line per kind of signal; the JSON has them all.
        if (std::find (told.begin(), told.end(), c.signal) != told.end()) continue;
        told.push_back (c.signal);
        if (told.size() > 4) { add (true, "stability", "and more with other signals"); break; }
        const std::string where = text ("%s at %.1f kHz, block %d", c.signal.c_str(), c.fs / 1000.0, c.block);
        if (c.health.nonFinite > 0)          add (true, "stability", where + text (": %lld samples are not finite, the first after %.1f ms", c.health.nonFinite, 1000.0 * c.health.firstNonFinite / c.fs));
        if (c.health.peak > limits::kLoud)   add (true, "stability", where + text (": the output runs away, %+.0f dBFS and rising", dsp::gainToDb (c.health.peak)));
        if (c.health.subnormal > 0)          add (true, "stability", where + text (": %lld subnormal samples", c.health.subnormal));
    }
    if (st.allocations > 0)                  add (true, "real time", text ("%lld allocations or frees inside process() or setParameter()", st.allocations));
    if (st.waits > 0)                        add (true, "real time", text ("%lld calls inside process() or setParameter() that can make the thread wait, the last one %s()", st.waits, st.lastWait.c_str()));
    if (! finite) return; // every other number would be about the same fault
    if (st.faults.empty() && st.loudest.health.peak > limits::kLoud)
        add (false, "stability", text ("very loud, %+.0f dBFS, with %s", dsp::gainToDb (st.loudest.health.peak), st.loudest.signal.c_str()));
    if (st.subnormalTail)                    add (true, "stability", "without flush-to-zero the output stays in the subnormal range after the sound");
    if (st.afterResetDb > -100.0 && st.afterResetDb > st.idleDb + 20.0) add (true, "reset", text ("sound from before reset() comes out after it, at %.0f dBFS", st.afterResetDb));
    if (st.repeatDb > -80.0)                 add (false, "reset", text ("two fresh instances differ by %.0f dB: random numbers without a fixed seed, or memory that was never set", st.repeatDb));
    else if (st.blockSizeDb > -40.0)         add (false, "block size", text ("block sizes 1, 32 and 512 differ by %.0f dB", st.blockSizeDb));

    if (r.idle.rmsDb > limits::kNoiseDb)     add (false, "noise", text ("%.0f dBFS of noise without input", r.idle.rmsDb));
    double dc = r.idle.dc;
    for (const auto& h : r.harmonics) if (std::abs (h.dc) > std::abs (dc)) dc = h.dc;
    if (std::abs (dc) > limits::kDcWarn)     add (std::abs (dc) > limits::kDcFail, "dc", text ("offset of %.4f of full scale", dc));
    for (const auto& h : r.harmonics)
        if (std::abs (h.inputDb + 20.0) < 0.1 && h.aliasDb > limits::kAliasDb) add (false, "aliasing", text ("a folded harmonic of a 1 kHz tone at -20 dBFS is only %.0f dB below it", -h.aliasDb));

    for (const auto& l : r.latency)
    {
        const double off = l.measured - l.reported, tolerance = limits::kLatencySeconds * l.fs * (l.correlated ? 1.0 : 8.0);
        if (l.measured < 0.0) { if (l.reported != 0) add (false, "latency", text ("reports %d samples, but nothing came out to compare", l.reported)); }
        else if (off < -tolerance) add (true, "latency", text ("reports %d samples at %.0f kHz, but sound arrives after %.0f", l.reported, l.fs / 1000.0, l.measured));
        else if (off > tolerance)  add (false, "latency", text ("sound never arrives before %.0f samples at %.0f kHz, reported are %d. Latency has to be reported; a delay that is the effect is fine", l.measured, l.fs / 1000.0, l.reported));
    }
    if (r.tail.measured > r.tail.reported * 1.3 + 0.3) // coupling capacitors alone take a quarter of a second
        add (false, "tail", text ("rings for %s%.2f s, tailSeconds() says %.2f", r.tail.stillRinging ? "more than " : "", r.tail.measured, r.tail.reported));

    for (const auto& p : r.params)
    {
        if (! p.audible && ! p.waveOnly)     add (true, "parameters", "'" + p.id + text ("' changes nothing audible (at most %.2f dB)", p.changeDb));
        else if (! p.audible)                add (false, "parameters", "'" + p.id + "' changes the waveform but hardly what is heard, such as a phase or a few milliseconds");
        for (const auto& [a, b] : p.sameChoices) add (false, "parameters", "'" + p.id + "': the choices '" + a + "' and '" + b + "' give the same output");
    }

    // The bench's own test file sets the level of a file player, not the effect.
    if (std::abs (r.levelDb) > limits::kLevelDb) add (r.resourceKind.empty(), "level", text ("the default setting is %+.1f dB against bypass%s", r.levelDb, r.resourceKind.empty() ? "" : " with the bench's own file"));
    const double budget = info.method == Method::circuit ? limits::kCircuitCpuPercent : limits::kCpuPercent;
    if (r.cpu.monoPercent > budget)          add (false, "cpu", text ("%.1f %% of a core, the aim is %.0f %%", r.cpu.monoPercent, budget));
}
} // namespace mr::bench
