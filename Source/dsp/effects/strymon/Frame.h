#pragma once
// What the blocks of this folder stand in: the dials, a grid of samples that the block counts itself, glides, a memory, a door
// for everything that is switched, the curve of a valve. No engine is in here.

#include "../../core/Dsp.h"
#include "../../core/Effect.h"

#include <atomic>
#include <cassert>
#include <utility>

#if defined (_M_X64) || defined (__SSE2__)
 #include <immintrin.h>
#endif

namespace mr::strymon
{
using dsp::kPi;
constexpr int kGrid = 16;                    // samples between two looks at the dials and two values of anything that glides
using Pair = std::array<float, 2>;

// --- the dials ---------------------------------------------------------------------
inline ParamSpec dial (const char* id, const char* name, float def, float min = 0.0f, float max = 10.0f) { return { id, name, Unit::none, min, max, def }; }
inline ParamSpec percent (const char* id, const char* name, float def) { return { id, name, Unit::percent, 0.0f, 100.0f, def }; }
inline ParamSpec decibels (const char* id, const char* name, float min, float max, float def) { return { id, name, Unit::decibel, min, max, def }; }
inline ParamSpec pick (const char* id, const char* name, std::vector<std::string> list, int def)
{
    const float last = (float) list.size() - 1.0f; return { id, name, Unit::choice, 0.0f, last, (float) def, 1.0f, std::move (list) };
}
// The middle of the travel is the geometric mean of both ends.
inline ParamSpec evenly (const char* id, const char* name, Unit unit, float min, float max, float def, bool sync = false)
{
    const double centre = (std::sqrt ((double) min * max) - min) / ((double) max - min);
    return { id, name, unit, min, max, def, (float) (std::log (0.5) / std::log (centre)), {}, sync };
}

// --- what glides ---------------------------------------------------------------------
class Glide
{
public:
    void prepare (double fs, double ms) noexcept { k_ = (float) (1.0 - std::exp (-1000.0 * kGrid / (ms * fs))); }
    void set (double v) noexcept   { goal_ = (float) v; }
    void snap() noexcept           { now_ = end_ = goal_; step_ = 0.0f; }
    void aim (double v, bool now) noexcept { set (v); if (now) snap(); }
    void tick() noexcept
    {
        now_ = end_; const float d = goal_ - end_;
        end_ = std::abs (d) <= 1.0e-5f * (1.0e-3f + std::abs (goal_)) ? goal_ : end_ + k_ * d; step_ = (end_ - now_) / kGrid;
    }
    float next() noexcept          { const float v = now_; now_ += step_; return v; }
    float end() const noexcept     { return end_; }
    float goal() const noexcept    { return goal_; }
    bool  still (float at) const noexcept { return goal_ == at && end_ == at && step_ == 0.0f; }
private:
    float k_ = 1.0f, goal_ = 0.0f, now_ = 0.0f, end_ = 0.0f, step_ = 0.0f;
};

// Something is switched: the sound goes to nothing within 5 ms, the new thing is put in, and it comes back.
class Door
{
public:
    void prepare (double fs) noexcept { step_ = (float) (kGrid / (0.005 * fs)); }
    void ask (int program, bool now) noexcept { wanted_ = program; if (now) { program_ = program; from_ = to_ = 1.0f; } }
    // Every kGrid samples. True: the program has just been changed, and nothing sounds.
    bool tick() noexcept
    {
        from_ = to_;
        if (program_ != wanted_) { if (from_ <= 0.0f) { program_ = wanted_; return true; } to_ = std::max (0.0f, to_ - step_); }
        else to_ = std::min (1.0f, to_ + step_);
        return false;
    }
    int  program() const noexcept { return program_; }
    bool open() const noexcept    { return from_ >= 1.0f && to_ >= 1.0f; }
    float at (int i) const noexcept { const float x = from_ + (to_ - from_) * (float) i / kGrid; return x * x * (3.0f - 2.0f * x); }
private:
    float step_ = 0.1f, from_ = 1.0f, to_ = 1.0f; int program_ = 0, wanted_ = 0;
};

// --- memory --------------------------------------------------------------------------
class Line
{
public:
    void prepare (double samples) { size_t n = 64; while ((double) n < samples + 40.0) n <<= 1; data_.assign (n, 0.0f); mask_ = n - 1; w_ = 0; }
    void clear() noexcept { std::fill (data_.begin(), data_.end(), 0.0f); w_ = 0; }
    void push (float x) noexcept { w_ = (w_ + 1) & mask_; data_[w_] = x; }
    float at (int back) const noexcept { return data_[(w_ - (size_t) back) & mask_]; }           // 0: the sample pushed last
    float line (double back) const noexcept { const int i = (int) back; const float f = (float) (back - i); return at (i) + f * (at (i + 1) - at (i)); }
    float curve (double back) const noexcept
    {
        const double d = std::max (back, 1.0); const int i = (int) d; const float f = (float) (d - i);
        const float a = at (i - 1), b = at (i), c = at (i + 1), e = at (i + 2), c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
private:
    std::vector<float> data_ = std::vector<float> (64, 0.0f); size_t mask_ = 63, w_ = 0;
};

// One turn, counted in samples.
class Turn
{
public:
    void reset (double at = 0.0) noexcept { p_ = at; }
    void rate (double fs, double hz) noexcept { step_ = hz / fs; }
    double at (double off = 0.0) const noexcept { const double p = p_ + off; return p - std::floor (p); }
    bool advance (double n = 1.0) noexcept { p_ += step_ * n; if (p_ >= 1.0) { p_ -= std::floor (p_); return true; } return false; }
private:
    double p_ = 0.0, step_ = 0.0;
};
inline double wave (double p) noexcept { return std::sin (2.0 * kPi * p); }
inline double tent (double p) noexcept { return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p; }                   // starts at the bottom

// --- a valve ---------------------------------------------------------------------------
// The plate voltage of one half of a 12AX7 over its grid voltage, for a supply, a plate resistor and a cathode that a large
// capacitor holds. Koren's equation, solved once per point; the grid takes current from half a volt below the cathode on.
class Valve
{
public:
    static constexpr double kFrom = -9.0, kTo = 3.0; static constexpr int kPoints = 960;
    Valve (double supply, double plate, double cathode, double source)
    {
        // The cathode voltage at rest first.
        double lo = 0.0, hi = 8.0; for (int i = 0; i < 60; ++i) { const double k = 0.5 * (lo + hi); (current (-k, supply, plate, k) * cathode > k ? lo : hi) = k; }
        bias_ = 0.5 * (lo + hi);
        for (int i = 0; i <= kPoints + 2; ++i)
        {
            const double open = kFrom + (kTo - kFrom) * (i - 1) / kPoints; double v = open; // behind `source` ohms, and the grid conducts
            if (open > -0.6) { double a = -0.7, b = open + 1.0e-9; for (int j = 0; j < 50; ++j) { const double m = 0.5 * (a + b), i0 = 4.0e-4 * std::pow (std::max (0.0, m + 0.5), 1.5); ((open - m) / source > i0 ? a : b) = m; } v = 0.5 * (a + b); }
            table_[(size_t) i] = supply - plate * current (v, supply, plate, bias_);
        }
        rest_ = at (-bias_); gain_ = (at (-bias_ + 0.01) - at (-bias_ - 0.01)) / 0.02;
    }
    double bias() const noexcept { return bias_; }
    double gain() const noexcept { return gain_; }              // at rest; negative
    double rest() const noexcept { return rest_; }
    double at (double grid) const noexcept                      // volts at the plate for volts from grid to cathode
    {
        const double x = std::clamp ((grid - kFrom) * kPoints / (kTo - kFrom) + 1.0, 1.0, (double) kPoints + 0.999); const int i = (int) x; const double f = x - i, * const t = table_.data() + i;
        const double c1 = 0.5 * (t[1] - t[-1]), c2 = t[-1] - 2.5 * t[0] + 2.0 * t[1] - 0.5 * t[2], c3 = 0.5 * (t[2] - t[-1]) + 1.5 * (t[0] - t[1]);
        return ((c3 * f + c2) * f + c1) * f + t[0];
    }
    // What a signal of `x` volts makes of itself at rest, as large as it came and turned upright again.
    double run (double x) const noexcept { return (at (x - bias_) - rest_) / gain_; }
private:
    static double current (double grid, double supply, double plate, double cathode) noexcept
    {
        double lo = 0.0, hi = supply / plate;
        for (int i = 0; i < 48; ++i)
        {
            const double m = 0.5 * (lo + hi), e = std::max (1.0, supply - plate * m - cathode), s = e / 600.0 * std::log1p (std::exp (std::min (60.0, 600.0 * (0.01 + grid / std::sqrt (300.0 + e * e)))));
            (std::pow (std::max (s, 0.0), 1.4) * 2.0 / 1060.0 > m ? lo : hi) = m;
        }
        return 0.5 * (lo + hi);
    }
    std::array<double, (size_t) kPoints + 3> table_ {}; double bias_ = 0.0, gain_ = 1.0, rest_ = 0.0;
};

// --- the block ----------------------------------------------------------------------------
class Frame : public Effect
{
public:
    explicit Frame (const EffectInfo& info) { for (const auto& p : info.params) params_.push_back ({ p.min, p.max, p.def }); }
    void prepare (double sampleRate, int) final { fs_ = sampleRate; build(); reset(); }
    void reset() noexcept final { quiet_ = 0; asleep_ = false; clear(); aim (true); tick(); phase_ = 0; fresh_ = true; dirty_ = false; }
    void setParameter (int index, float wanted) noexcept final
    {
        if (index < 0 || index >= (int) params_.size()) return;
        auto& p = params_[(size_t) index]; const float v = wanted > p.min ? (wanted < p.max ? wanted : p.max) : p.min;       // NaN ends at the minimum
        if (v != p.value) { p.value = v; dirty_ = true; }
    }
    void process (Block& b) noexcept final
    {
       #if defined (_M_X64) || defined (__SSE2__)
        const unsigned kept = _mm_getcsr(); _mm_setcsr (kept | 0x8040u);
       #endif
        for (int i = 0; i < b.numSamples;)
        {
            if (phase_ == 0) { if (dirty_) { dirty_ = false; aim (false); } if (! fresh_) tick(); fresh_ = false; }
            const int n = std::min (kGrid - phase_, b.numSamples - i); float* const l = b.left + i; float* const r = b.right + i;
            bool zero = true; for (int k = 0; k < n; ++k) zero = zero && l[k] == 0.0f && r[k] == 0.0f;
            if (! zero) { quiet_ = 0; asleep_ = false; } else if (! asleep_) { quiet_ += n; if ((double) quiet_ > (2.0 * tailSeconds() + 0.2) * fs_) { asleep_ = true; } }
            if (asleep_) { std::fill_n (l, n, 0.0f); std::fill_n (r, n, 0.0f); if (! empty_) { empty_ = true; clear(); aim (true); } } else { empty_ = false; run (l, r, n); }
            phase_ = (phase_ + n) % kGrid; i += n;
        }
       #if defined (_M_X64) || defined (__SSE2__)
        _mm_setcsr (kept);
       #endif
    }

protected:
    virtual void build() = 0;                                   // may allocate
    virtual void clear() noexcept = 0;                          // silence in every memory
    virtual void aim (bool now) noexcept = 0;                   // the dials have moved; now: nothing sounds, jump
    virtual void tick() noexcept = 0;                           // every kGrid samples
    virtual void run (float* l, float* r, int n) noexcept = 0;  // in place, n <= kGrid; place() is where in the grid
    int    place() const noexcept        { return phase_; }
    double value (int i) const noexcept  { return params_[(size_t) i].value; }
    double part (int i) const noexcept   { const auto& p = params_[(size_t) i]; return (p.value - p.min) / (p.max - p.min); }
    int    choice (int i) const noexcept { return (int) std::lround (params_[(size_t) i].value); }
    bool   on (int i) const noexcept     { return params_[(size_t) i].value >= 0.5f; }
    double fs_ = 48000.0;

private:
    struct Param { float min, max, value; };
    std::vector<Param> params_; int phase_ = 0; int64_t quiet_ = 0; bool dirty_ = false, fresh_ = true, asleep_ = false, empty_ = false;
};

template <typename T> void add (Registry& r, EffectInfo i) { [[maybe_unused]] const bool good = r.add ({ i, [i] { return std::make_unique<T> (i); } }); assert (good); }
} // namespace mr::strymon
