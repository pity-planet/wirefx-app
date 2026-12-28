#pragma once
// What the blocks of this family share: parameters kept inside their ranges,
// glides that come to rest exactly on their target, and cut filters that may be
// turned while they run.

#include "../../core/Dsp.h"
#include "../../core/Effect.h"

#include <atomic>
#include <cassert>
#include <utility>

namespace mr::utility
{
using dsp::kPi;
constexpr double kButterworth = 0.70710678118654752;
constexpr int kControlStep = 16;            // samples between two sets of filter coefficients

// Holds the values of all parameters. A new block has its defaults, so it works
// before anybody has called setParameter().
class ParamBlock : public Effect
{
public:
    explicit ParamBlock (const EffectInfo& info)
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
        update (index);
    }

protected:
    virtual void update (int index) noexcept = 0;   // value (index) has changed

    void updateAll() noexcept { for (int i = 0; i < (int) params_.size(); ++i) update (i); }
    double value (int index) const noexcept  { return params_[(size_t) index].value; }
    int    choice (int index) const noexcept { return (int) std::lround (params_[(size_t) index].value); }
    bool   isOn (int index) const noexcept   { return params_[(size_t) index].value >= 0.5f; }
    bool   atMin (int index) const noexcept  { const Param& p = params_[(size_t) index]; return p.value <= p.min + 1.0e-5f * (p.max - p.min); }
    bool   atMax (int index) const noexcept  { const Param& p = params_[(size_t) index]; return p.value >= p.max - 1.0e-5f * (p.max - p.min); }

private:
    struct Param { float min, max, value; };
    std::vector<Param> params_;
};

template <typename T>
void addBlock (Registry& r, EffectInfo info)
{
    info.category = "Utility";
    [[maybe_unused]] const bool added = r.add ({ info, [info] { return std::make_unique<T> (info); } });
    assert (added); // the id is taken
}

inline ParamSpec dial (std::string id, std::string name, Unit unit, float min, float max, float def, float skew = 1.0f, bool tempoSync = false)
{
    return { std::move (id), std::move (name), unit, min, max, def, skew, {}, tempoSync };
}
inline ParamSpec choiceParam (std::string id, std::string name, std::vector<std::string> choices, int def)
{
    const float last = (float) choices.size() - 1.0f;
    return { std::move (id), std::move (name), Unit::choice, 0.0f, last, (float) def, 1.0f, std::move (choices) };
}

// Exponential glide that rests exactly on its target once it is within -120 dB of it.
class Glide
{
public:
    void prepare (double sampleRate, double ms) noexcept { s_.prepare (sampleRate, ms); }
    void set (double target) noexcept  { if (target != s_.target()) { s_.set (target); moving_ = true; } }
    void snap() noexcept               { s_.snap (s_.target()); moving_ = false; }
    void snap (double v) noexcept      { s_.snap (v); moving_ = false; }
    bool moving() const noexcept       { return moving_; }
    double value() const noexcept      { return s_.value(); }
    double target() const noexcept     { return s_.target(); }
    double next() noexcept
    {
        if (! moving_) return s_.value();
        const double v = s_.next();
        if (s_.moving()) return v;
        snap();
        return s_.value();
    }

private:
    dsp::Smoother s_;
    bool moving_ = false;
};

// Straight line to the target in a fixed time, whatever the distance.
class Line
{
public:
    void prepare (double sampleRate, double ms) noexcept { length_ = std::max (1, (int) (0.001 * ms * sampleRate)); }
    void set (double target) noexcept
    {
        if (target == target_) return;
        target_ = target; left_ = length_; step_ = (target_ - value_) / length_;
    }
    void snap() noexcept               { value_ = target_; left_ = 0; }
    void snap (double v) noexcept      { target_ = v; snap(); }
    bool moving() const noexcept       { return left_ > 0; }
    double value() const noexcept      { return value_; }
    double target() const noexcept     { return target_; }
    double next() noexcept
    {
        if (left_ > 0) { value_ += step_; if (--left_ == 0) value_ = target_; }
        return value_;
    }

private:
    double value_ = 0.0, target_ = 0.0, step_ = 0.0;
    int length_ = 1, left_ = 0;
};

// Second-order stereo cut at the end of a wet path. Where the dial says "off" the
// signal passes untouched; between off and on it is blended for 10 ms.
class Cut
{
public:
    enum class Kind { low, high };          // which end is taken away
    explicit Cut (Kind kind) noexcept : kind_ (kind) {}

    void prepare (double sampleRate) noexcept
    {
        fs_ = sampleRate;
        pitch_.prepare (sampleRate / kControlStep, 15.0);
        blend_.prepare (sampleRate, 10.0);
        snap();
    }
    void set (double hz, bool on) noexcept
    {
        const double p = std::log (hz);
        if (blend_.value() == 0.0 && ! blend_.moving()) pitch_.snap (p); else pitch_.set (p); // unheard: no need to travel
        blend_.set (on ? 1.0 : 0.0);
        dirty_ = true;
    }
    void snap() noexcept
    {
        pitch_.snap(); blend_.snap();
        tune(); clock_ = 0; dirty_ = false;
        for (auto& f : f_) f.reset();
    }
    bool idle() const noexcept { return blend_.value() == 0.0 && ! blend_.moving(); }

    void process (double& l, double& r) noexcept
    {
        if (idle()) { asleep_ = true; return; }
        if (asleep_) { asleep_ = false; clock_ = 0; for (auto& f : f_) f.reset(); }
        if (clock_ == 0 && (dirty_ || pitch_.moving())) { pitch_.next(); tune(); dirty_ = false; }
        clock_ = (clock_ + 1) % kControlStep;
        const double b = blend_.next();
        const auto a = f_[0].process (l), c = f_[1].process (r);
        l += b * ((kind_ == Kind::low ? a.high : a.low) - l);
        r += b * ((kind_ == Kind::low ? c.high : c.low) - r);
    }

private:
    void tune() noexcept { const double hz = std::exp (pitch_.value()); for (auto& f : f_) f.set (fs_, hz, kButterworth); }

    Kind kind_;
    double fs_ = 48000.0;
    Glide pitch_;                           // logarithm of the frequency
    Line blend_;
    std::array<dsp::Svf, 2> f_;
    int clock_ = 0;
    bool dirty_ = true, asleep_ = true;
};
} // namespace mr::utility
