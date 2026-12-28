#pragma once
// What the blocks of this family share: parameters kept inside their ranges, the
// "Voice delay" readout, short ways to write a parameter list, small helpers.

#include "../../core/Dsp.h"
#include "../../core/Effect.h"

#include <atomic>
#include <cassert>
#include <utility>

namespace mr::pitch
{
using dsp::kPi;

inline double ratioOf (double semitones) noexcept { return std::exp2 (semitones / 12.0); }
inline double smoothStep (double x) noexcept      { x = std::clamp (x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }

// Holds the values of all parameters. A new block has its defaults, so it works
// before anybody has called setParameter().
class PitchBlock : public Effect
{
public:
    explicit PitchBlock (const EffectInfo& info)
    {
        for (const auto& p : info.params) params_.push_back ({ p.min, p.max, p.def });
    }

    void setParameter (int index, float wanted) noexcept final
    {
        if (index < 0 || index >= (int) params_.size()) return;
        Param& p = params_[(size_t) index];
        const float v = wanted > p.min ? (wanted < p.max ? wanted : p.max) : p.min; // NaN ends at the minimum
        if (v == p.value) return;
        p.value = v;
        if (ready_) changed (index);
    }

    void prepare (double sampleRate, int maxBlock) final
    {
        fs_ = sampleRate;
        ready_ = false;
        setUp (std::max (1, maxBlock));
        ready_ = true;
        for (int i = 0; i < (int) params_.size(); ++i) changed (i);
        reset();
    }

    int numReadouts() const noexcept override                   { return 1; }
    const char* readoutName (int) const noexcept override       { return "Voice delay"; }  // milliseconds
    float readout (int) const noexcept override                 { return voiceDelay_.load (std::memory_order_relaxed); }

protected:
    virtual void setUp (int maxBlock) = 0;              // may allocate
    virtual void changed (int index) noexcept = 0;      // value (index) is new

    double fs() const noexcept               { return fs_; }
    double value (int index) const noexcept  { return params_[(size_t) index].value; }
    int    whole (int index) const noexcept  { return (int) std::lround (params_[(size_t) index].value); }
    bool   isOn (int index) const noexcept   { return params_[(size_t) index].value >= 0.5f; }
    double share (int index) const noexcept  { return 0.01 * params_[(size_t) index].value; }        // percent
    double gain (int index) const noexcept   { return dsp::dbToGain (params_[(size_t) index].value); } // decibel
    void   showVoiceDelay (double samples) noexcept { voiceDelay_.store ((float) (1000.0 * samples / fs_), std::memory_order_relaxed); }

private:
    struct Param { float min, max, value; };
    std::vector<Param> params_;
    std::atomic<float> voiceDelay_ { 0.0f };
    double fs_ = 48000.0;
    bool ready_ = false;
};

template <typename T>
void addBlock (Registry& r, EffectInfo info)
{
    [[maybe_unused]] const bool added = r.add ({ info, [info] { return std::make_unique<T> (info); } });
    assert (added); // the id is taken
}

// --- parameter lists -------------------------------------------------------------
inline ParamSpec knob (std::string id, std::string name, Unit unit, float min, float max, float def, float skew = 1.0f, bool sync = false)
{
    return { std::move (id), std::move (name), unit, min, max, def, skew, {}, sync };
}
inline ParamSpec pick (std::string id, std::string name, std::vector<std::string> choices, int def)
{
    const float last = (float) choices.size() - 1.0f;
    return { std::move (id), std::move (name), Unit::choice, 0.0f, last, (float) def, 1.0f, std::move (choices) };
}
inline ParamSpec toggle (std::string id, std::string name, bool def)
{
    return { std::move (id), std::move (name), Unit::onOff, 0.0f, 1.0f, def ? 1.0f : 0.0f, 1.0f, {}, false };
}

// Glide of a level or another control that comes to rest exactly on its target.
class Glide
{
public:
    void prepare (double sampleRate, double ms) noexcept { step_ = 1.0 - std::exp (-1000.0 / (std::max (ms, 0.01) * sampleRate)); }
    void set (double target) noexcept  { target_ = target; }
    void snap() noexcept               { value_ = target_; }
    void snap (double v) noexcept      { target_ = value_ = v; }
    double value() const noexcept      { return value_; }
    double target() const noexcept     { return target_; }
    double next() noexcept
    {
        const double gap = target_ - value_;
        if (std::abs (gap) <= 1.0e-6 * (1.0e-2 + std::abs (target_))) return value_ = target_;
        return value_ += step_ * gap;
    }
private:
    double step_ = 1.0, value_ = 0.0, target_ = 0.0;
};

// Equal-power position between left and right, 0 dB in the middle of a mono sum
// being the convention of the rig: both sides carry the full level at the centre.
struct Pan
{
    double left = 1.0, right = 1.0;
    static Pan at (double position) noexcept // -1 .. 1
    {
        const double p = std::clamp (position, -1.0, 1.0);
        return { p <= 0.0 ? 1.0 : std::cos (0.5 * kPi * p), p >= 0.0 ? 1.0 : std::cos (0.5 * kPi * p) };
    }
};

inline double mono (const Block& b, int i) noexcept { return 0.5 * ((double) b.left[i] + b.right[i]); }
} // namespace mr::pitch
