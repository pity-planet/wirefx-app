#pragma once
// The room around an engine made of several parts, or of a hand-written one with more than one switch: volts,
// oversampling, smooth knobs, silent switches, stereo. It has no sound of its own. The engine brings:
//
//   kOver                      times the host's rate
//   State                      everything that changes from sample to sample; copying it does not allocate
//   prepare (rate)             off the audio thread; may allocate
//   knobs (values)             all parameters as they stand now, every 32 samples while one of them moves
//   choose (values)            after a switch, in silence
//   settle (State&)            the resting state for the present controls
//   run (State&, volts)        one step of the raised rate, volts out
//   sane (const State&)        false when a number in it is no longer finite

#include "../../core/CircuitEffect.h"

#include <cstring>
#include <memory>
#include <vector>

namespace mr::drive
{
template <class Engine>
class CoreDrive : public Effect
{
public:
    explicit CoreDrive (const EffectInfo& info) : unit_ (info.params.size()), smooth_ (info.params.size()), value_ (info.params.size())
    {
        for (size_t i = 0; i < unit_.size(); ++i) { unit_[i] = info.params[i].unit; value_[i] = info.params[i].def; smooth_[i].snap (value_[i]); }
    }
    Engine& engine() noexcept { return engine_; }

    void prepare (double sampleRate, int) override
    {
        engine_.prepare (sampleRate * Engine::kOver);
        for (auto& o : over_) o.setFactor (Engine::kOver);
        for (auto& c : couple_) c.set (sampleRate, 2.0);
        for (auto& s : smooth_) s.prepare (sampleRate / kLook, 12.0);
        fadeOut_ = 1.0 / (0.003 * sampleRate); fadeIn_ = 1.0 / (0.008 * sampleRate);
        restart();
        state_[1] = state_[0];                     // equal sizes from here on
    }
    void reset() noexcept override { restart(); }
    double tailSeconds() const noexcept override { return 0.6; }

    void setParameter (int index, float value) noexcept override
    {
        const auto i = (size_t) index;
        if (steps (i)) { const double v = std::round (value); changed_ = changed_ || v != smooth_[i].target(); smooth_[i].set (v); }
        else smooth_[i].set (value);
    }

    void process (Block& b) noexcept override
    {
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        if (! same && ! stereo_) { state_[1] = state_[0]; over_[1] = over_[0]; couple_[1] = couple_[0]; }
        stereo_ = ! same;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--look_ <= 0) { look_ = kLook; glide(); }
            if (changed_ || fade_ < 1.0)
            {
                // A switch changes the circuit: fade out, start from the new resting state, fade in.
                if (changed_ && fade_ > 0.0) fade_ = std::max (0.0, fade_ - fadeOut_);
                else if (changed_) { changed_ = false; pick(); engine_.choose (value_.data()); rest(); }
                else fade_ = std::min (1.0, fade_ + fadeIn_);
            }
            const auto channel = [&] (int c, float x)
            {
                auto& s = state_[c];
                const double y = over_[c].process ((std::isfinite (x) ? x : 0.0f) * kFullScaleVolts, [&] (double v) { return engine_.run (s, v); });
                return (float) (couple_[c].high (y) * fade_ / kFullScaleVolts);
            };
            const float l = channel (0, b.left[i]), r = stereo_ ? channel (1, b.right[i]) : l;
            b.left[i] = l; b.right[i] = r;
        }
        if (! engine_.sane (state_[0]) || (stereo_ && ! engine_.sane (state_[1]))) { rest(); for (auto& o : over_) o.reset(); for (auto& c : couple_) c.reset(); fade_ = 0.0; }
    }

private:
    static constexpr int kLook = 32;               // samples between two looks at the knobs
    bool steps (size_t i) const noexcept { return unit_[i] == mr::Unit::choice || unit_[i] == mr::Unit::onOff; }
    void pick() noexcept { for (size_t i = 0; i < unit_.size(); ++i) if (steps (i)) { smooth_[i].snap (smooth_[i].target()); value_[i] = smooth_[i].value(); } }
    void rest() noexcept { engine_.settle (state_[0]); state_[1] = state_[0]; }
    void glide() noexcept
    {
        bool moved = false;
        for (size_t i = 0; i < unit_.size(); ++i) if (! steps (i) && smooth_[i].moving()) { value_[i] = smooth_[i].next(); moved = true; }
        if (moved) engine_.knobs (value_.data());
    }
    void restart() noexcept
    {
        for (size_t i = 0; i < unit_.size(); ++i) { smooth_[i].snap (smooth_[i].target()); value_[i] = smooth_[i].value(); }
        engine_.choose (value_.data()); engine_.knobs (value_.data()); rest();
        for (auto& o : over_) o.reset();
        for (auto& c : couple_) c.reset();
        fade_ = 1.0; look_ = 0; stereo_ = changed_ = false;
    }

    Engine engine_;
    typename Engine::State state_[2];
    std::vector<mr::Unit> unit_;
    std::vector<dsp::Smoother> smooth_;
    std::vector<double> value_;
    dsp::Oversampler over_[2];
    dsp::OnePole couple_[2];                       // the coupling capacitor of whatever comes next
    double fade_ = 1.0, fadeOut_ = 0.01, fadeIn_ = 0.01;
    int look_ = 0;
    bool stereo_ = false, changed_ = false;
};
} // namespace mr::drive
