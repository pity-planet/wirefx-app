#pragma once
// The frame around every reverb of this family: parameters, the grid on which
// everything glides, dry and wet level, and what happens to the tail.
//
// Trails. A block is not told that it has been switched off: the rig fades its
// input to silence and keeps it running for tailSeconds(). So the block looks for
// that silence, an input of exact zeros. With Trails on, the tail runs out. With
// Trails off it fades within 10 ms and the memory is emptied.

#include "../../core/Dsp.h"
#include "../../core/Effect.h"
#include "Strength.h"

#include <atomic>
#include <cassert>
#include <utility>

namespace mr::reverb
{
using dsp::kPi;
constexpr int kGrid = 16;                    // samples between two values of anything that glides
constexpr double kNever = 1.0e9;             // a decay without end, in seconds
constexpr int kBands = 7;
inline constexpr double kBandHz[kBands] { 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0 };
inline constexpr const char* kBandName[kBands] { "T60 125 Hz", "T60 250 Hz", "T60 500 Hz", "T60 1 kHz", "T60 2 kHz", "T60 4 kHz", "T60 8 kHz" };

// Drops what is far below hearing, so that no loop ends in the subnormal range.
inline float settled (float x) noexcept { return (x + 1.0e-15f) - 1.0e-15f; }

// to += gain * from for up to kGrid samples. A whole grid step has a length the
// compiler knows, which makes long lists of taps cheap.
inline void addScaled (float* __restrict to, const float* __restrict from, float gain, int n) noexcept
{
    if (n == kGrid) for (int i = 0; i < kGrid; ++i) to[i] += gain * from[i];
    else            for (int i = 0; i < n; ++i)     to[i] += gain * from[i];
}

// Exponential glide, worked out once per grid step and straight in between.
class Glide
{
public:
    void prepare (double fs, double ms) noexcept { k_ = (float) (1.0 - std::exp (-1000.0 * kGrid / (ms * fs))); }
    void set (double v) noexcept   { goal_ = (float) v; }
    void snap() noexcept           { now_ = end_ = goal_; step_ = 0.0f; }
    void snap (double v) noexcept  { set (v); snap(); }
    bool resting() const noexcept  { return end_ == goal_ && step_ == 0.0f; }
    float goal() const noexcept    { return goal_; }
    float end() const noexcept     { return end_; }     // the value at the next grid point
    void tick() noexcept
    {
        now_ = end_;
        const float d = goal_ - end_;
        end_ = std::abs (d) <= 1.0e-5f * (1.0e-3f + std::abs (goal_)) ? goal_ : end_ + k_ * d;
        step_ = (end_ - now_) / kGrid;
    }
    float next() noexcept          { const float v = now_; now_ += step_; return v; }
private:
    float k_ = 1.0f, goal_ = 0.0f, now_ = 0.0f, end_ = 0.0f, step_ = 0.0f;
};

class ReverbBlock : public Effect
{
public:
    explicit ReverbBlock (const EffectInfo& info)
    {
        const Strength s = strengthOf (info.id);
        strength_ = dsp::dbToGain (s.db); top_ = dsp::dbToGain (s.top) - 1.0;
        for (const auto& p : info.params) params_.push_back ({ p.min, p.max, p.def });
    }

    void prepare (double sampleRate, int) final
    {
        fs_ = sampleRate;
        dry_.prepare (fs_, 12.0); wet_.prepare (fs_, 12.0);
        build();
        reset();
    }

    void reset() noexcept final
    {
        clear();
        settings (true);
        dry_.snap(); wet_.snap();
        dirty_ = false; phase_ = 0; silent_ = 0; asleep_ = false; gate_ = entry_ = 1.0f;
    }

    void setParameter (int index, float wanted) noexcept final
    {
        if (index < 0 || index >= (int) params_.size()) return;
        Param& p = params_[(size_t) index];
        const float v = wanted > p.min ? (wanted < p.max ? wanted : p.max) : p.min; // NaN ends at the minimum
        if (v != p.value) { p.value = v; dirty_ = true; }
    }

    void process (Block& b) noexcept final
    {
        for (int i = 0; i < b.numSamples;)
        {
            if (phase_ == 0) { if (b.transport.bpm > 1.0) bpm_ = b.transport.bpm; grid(); }
            const int n = std::min (kGrid - phase_, b.numSamples - i);
            run (b.left + i, b.right + i, n);
            phase_ = (phase_ + n) % kGrid;
            i += n;
        }
    }

    double tailSeconds() const noexcept final { return trails_ ? tail_ : 0.001 * (kCloseAfterMs + kCloseMs); }

    // The decay in every band, from the losses of the filters that are running.
    int   numReadouts() const noexcept override           { return kBands; }
    const char* readoutName (int i) const noexcept override { return i >= 0 && i < kBands ? kBandName[i] : ""; }
    float readout (int i) const noexcept override         { return i >= 0 && i < kBands ? shown_[(size_t) i].load (std::memory_order_relaxed) : 0.0f; }

    double value (int i) const noexcept  { return params_[(size_t) i].value; }
    int    choice (int i) const noexcept { return (int) std::lround (params_[(size_t) i].value); }
    bool   isOn (int i) const noexcept   { return params_[(size_t) i].value >= 0.5f; }
    bool   atMin (int i) const noexcept  { const Param& p = params_[(size_t) i]; return p.value <= p.min + 1.0e-5f * (p.max - p.min); }
    bool   atMax (int i) const noexcept  { const Param& p = params_[(size_t) i]; return p.value >= p.max - 1.0e-5f * (p.max - p.min); }

protected:
    virtual void build() = 0;                             // allocate for sample rate fs_
    virtual void clear() noexcept = 0;                    // silence in every delay and filter
    virtual void settings (bool now) noexcept = 0;        // a parameter has changed; `now`: jump, nothing is sounding
    virtual void tick() noexcept = 0;                     // every kGrid samples
    virtual void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept = 0; // the wet sound, n <= kGrid

    void levels (double dry, double wet) noexcept
    {
        const double end = std::min (wet, 1.0);
        dry_.set (dry); wanted_ = wet * strength_ * (1.0 + top_ * end * end); wet_.set (wanted_ * trim_);
    }
    // What makes a network as loud as the next one. It changes with the decay, so it glides.
    void trim (double gain) noexcept { trim_ = gain; wet_.set (wanted_ * trim_); }
    // One knob for both: each is full at the centre and fades on its own side of it.
    void mix (double percent, double gain) noexcept
    {
        const double m = 0.01 * percent;
        levels (std::min (1.0, 2.0 * (1.0 - m)) * gain, std::min (1.0, 2.0 * m) * gain);
    }
    void trails (bool on, double seconds) noexcept { trails_ = on; tail_ = std::min (seconds, 3600.0); }
    // To be told when lines are emptied while the note goes on: what goes into them comes up within 12 ms from here, or its first
    // sample would come back as a click.
    void emptied() noexcept { entry_ = 0.0f; }
    void show (int band, double seconds) noexcept  { shown_[(size_t) band].store ((float) std::min (seconds, 9999.0), std::memory_order_relaxed); }
    // For a length in notes: settings() runs again when the tempo changes.
    double tempo() const noexcept                  { return bpm_; }
    void follow (bool on) noexcept                 { follows_ = on; laid_ = bpm_; }
    // Goes out as it is, beside the dry and the wet sound: neither Mix nor the door at the end of a tail touches it. render() fills it.
    float beside_[2][kGrid] {};
    bool besides_ = false;

    double fs_ = 48000.0;

private:
    static constexpr double kCloseAfterMs = 10.0, kCloseMs = 10.0;
    struct Param { float min, max, value; };

    void grid() noexcept
    {
        if (dirty_ || (follows_ && bpm_ != laid_)) { dirty_ = false; settings (asleep_); }
        dry_.tick(); wet_.tick();
        const double wait = trails_ ? 2.0 * tail_ + 0.1 : 0.001 * kCloseAfterMs; // on: twice the tail is 120 dB down
        const bool closing = (double) silent_ >= wait * fs_;
        const float step = (float) (kGrid / (0.001 * kCloseMs * fs_));
        gateFrom_ = gate_;
        if (! closing) gate_ = std::min (1.0f, gate_ + step);
        else if (! asleep_ && (gate_ = std::max (0.0f, gate_ - step)) == 0.0f && gateFrom_ == 0.0f) { clear(); asleep_ = true; }
        if (! asleep_) tick();
    }

    void run (float* l, float* r, int n) noexcept
    {
        bool zero = true;
        for (int i = 0; i < n; ++i) zero = zero && l[i] == 0.0f && r[i] == 0.0f;
        if (zero) silent_ = std::min (silent_ + n, 1 << 30);
        else
        {
            silent_ = 0;
            if (asleep_) { asleep_ = false; gate_ = gateFrom_ = 1.0f; tick(); }
        }
        float wl[kGrid] {}, wr[kGrid] {};
        if (! asleep_ && entry_ < 1.0f)
        {
            float a[kGrid], b[kGrid]; const auto rise = (float) (1.0 / (0.012 * fs_));
            for (int i = 0; i < n; ++i) { entry_ = std::min (1.0f, entry_ + rise); const float g = entry_ * entry_ * (3.0f - 2.0f * entry_); a[i] = g * l[i]; b[i] = g * r[i]; }
            render (a, b, wl, wr, n);
        }
        else if (! asleep_) render (l, r, wl, wr, n);
        const float slope = (gate_ - gateFrom_) / kGrid;
        for (int i = 0; i < n; ++i)
        {
            const float d = dry_.next(), w = wet_.next() * (gateFrom_ + slope * (float) (phase_ + i));
            l[i] = d * l[i] + w * wl[i];
            r[i] = d * r[i] + w * wr[i];
        }
        if (besides_ && ! asleep_) for (int i = 0; i < n; ++i) { l[i] += beside_[0][i]; r[i] += beside_[1][i]; }
    }

    std::vector<Param> params_;
    std::array<std::atomic<float>, kBands> shown_ {};
    Glide dry_, wet_;
    double tail_ = 1.0, wanted_ = 0.0, trim_ = 1.0, strength_ = 1.0, top_ = 0.0;
    float gate_ = 1.0f, gateFrom_ = 1.0f, entry_ = 1.0f;
    int phase_ = 0, silent_ = 0;
    bool dirty_ = false, trails_ = true, asleep_ = false, follows_ = false;
    double bpm_ = 120.0, laid_ = 120.0;
};

// --- describing a block -----------------------------------------------------------
template <typename T>
void addBlock (Registry& r, EffectInfo info)
{
    info.category = "Reverb";
    [[maybe_unused]] const bool added = r.add ({ info, [info] { return std::make_unique<T> (info); } });
    assert (added); // the id is taken
}

// A knob whose travel is logarithmic in effect: the skew puts the geometric mean of
// the range at the centre.
inline ParamSpec logParam (std::string id, std::string name, Unit unit, float min, float max, float def, bool sync = false)
{
    const double centre = (std::sqrt ((double) min * max) - min) / ((double) max - min);
    return { std::move (id), std::move (name), unit, min, max, def, (float) (std::log (0.5) / std::log (centre)), {}, sync };
}
inline ParamSpec linear (std::string id, std::string name, Unit unit, float min, float max, float def, bool sync = false)
{
    return { std::move (id), std::move (name), unit, min, max, def, 1.0f, {}, sync };
}
inline ParamSpec choices (std::string id, std::string name, std::vector<std::string> list, int def)
{
    const float last = (float) list.size() - 1.0f;
    return { std::move (id), std::move (name), Unit::choice, 0.0f, last, (float) def, 1.0f, std::move (list) };
}
} // namespace mr::reverb
