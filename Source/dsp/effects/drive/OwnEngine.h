#pragma once
// The housing of a pedal whose engine is a class of its own: volts, the raised rate, knobs
// that glide, a switch that changes over in silence, stereo only while the sides differ.
// What happens to the signal is the engine's business alone:
//
//   struct State;                              of one channel
//   void prepare (double rate);                the raised rate; the only place for slow work
//   void position (int);                       of the switch
//   void gain (double share);                  of the gain tracks, 0..1
//   void tone (double tone, double level);     shares of those tracks
//   void settle (State&) const;                the state of rest
//   double run (State&, double volts) const;   one step
//   kOutputDone                                whether the two capacitors around the output follower are in it
//
// The pedal's netlist stays behind it as the reference: solveByNet() runs that instead, for the tests.

#include "Pedal.h"
#include "Quad.h"

#include <cmath>
#include <cstring>

namespace mr::drive
{
// How the tracks of the two-gang gain pot rise: 15 % near mid travel, then evenly. The law
// between the ends of a real one is not printed, so this is an assumption, the same for the
// whole family.
inline double gainShare (double x) noexcept { const double over = std::max (0.0, x - 0.4); return 0.3 * x + 0.7 / 0.36 * over * over; }

template <class Engine>
class OwnEngine : public PedalEffect
{
public:
    // Parameters: gain, tone, level, a switch.
    OwnEngine (std::shared_ptr<const Pedal> pedal, std::array<float, 4> defaults) : PedalEffect (std::move (pedal)), value_ (defaults) { wanted_ = position(); setParameter (0, defaults[0]); }

    void solveByNet (bool yes) noexcept { byNet_ = yes; }
    const typename Engine::State& engineState() const noexcept { return state_[0]; }

    void prepare (double sampleRate, int maxBlock) override
    {
        PedalEffect::prepare (sampleRate, maxBlock);
        for (auto& o : over_) o.setFactor (oversampling());
        engine_.prepare (sampleRate * oversampling());
        for (auto& c : couple_) { c[0].set (sampleRate, 1.59); c[1].set (sampleRate, 1.59); c[2].set (sampleRate, 2.0); }
        for (auto& s : smooth_) s.prepare (sampleRate / kLook, 12.0);
        fadeOut_ = 1.0 / (0.003 * sampleRate); fadeIn_ = 1.0 / (0.008 * sampleRate);
        restart();
    }
    void reset() noexcept override { PedalEffect::reset(); restart(); }

    void setParameter (int index, float value) noexcept override
    {
        value_[(size_t) index] = value;
        PedalEffect::setParameter (index, index == 0 ? (float) (10.0 * netTrack (gainShare (value / 10.0))) : value);
        if (index < 3) smooth_[(size_t) index].set (value); else wanted_ = position();
    }

    void process (Block& b) noexcept override
    {
        if (byNet_) { PedalEffect::process (b); return; }
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        if (! same && ! stereo_) { state_[1] = state_[0]; over_[1] = over_[0]; couple_[1] = couple_[0]; }
        stereo_ = ! same;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--look_ <= 0) { look_ = kLook; controls (false); }
            if (wanted_ != now_ || fade_ < 1.0)
            {
                // The switch changes the circuit: fade out, start from the new state of rest, fade in.
                if (wanted_ != now_ && fade_ > 0.0) fade_ = std::max (0.0, fade_ - fadeOut_);
                else if (wanted_ != now_) { now_ = wanted_; engine_.position (now_); settle(); }
                else fade_ = std::min (1.0, fade_ + fadeIn_);
            }
            const float l = channel (0, b.left[i]), r = stereo_ ? channel (1, b.right[i]) : l;
            b.left[i] = l; b.right[i] = r;
        }
    }

private:
    static constexpr int kLook = 32;               // samples between two looks at the knobs
    static constexpr double kMostVolts = 20.0;     // 13 dB over full scale; far beyond what the pedals tell apart
    static double netTrack (double s) noexcept { return s < 0.15 ? s / 0.3 : 0.5 + (s - 0.15) / 1.7; } // where the netlist's pot has this share
    static double audio (double x) noexcept { return x < 0.5 ? 0.3 * x : 0.15 + 1.7 * (x - 0.5); }
    int position() const noexcept { return value_[3] >= 0.5f ? 1 : 0; }

    float channel (int c, float x) noexcept
    {
        auto& s = state_[c];
        double v = x * kFullScaleVolts;
        if (! (std::abs (v) < kMostVolts)) v = v > 0.0 ? kMostVolts : v < 0.0 ? -kMostVolts : 0.0; // not a number: nothing
        double y = over_[c].process (v, [&] (double u) { return engine_.run (s, u); });
        for (size_t k = Engine::kOutputDone ? 2 : 0; k < 3; ++k) y = couple_[c][k].high (y);
        if (! (std::abs (y) < 1.0e3)) { settle(); for (auto& o : over_) o.reset(); for (auto& e : couple_) for (auto& f : e) f.reset(); y = 0.0; }
        return (float) (y * fade_ * (0.9919 / kFullScaleVolts)); // the output follower gives a little less than it gets
    }
    void controls (bool all) noexcept
    {
        bool moved[3] {};
        for (size_t i = 0; i < 3; ++i) { auto& s = smooth_[i]; moved[i] = all || s.moving(); if (all) s.snap (value_[i]); else if (moved[i]) s.next(); }
        if (moved[0]) engine_.gain (gainShare (smooth_[0].value() / 10.0));
        if (moved[1] || moved[2]) engine_.tone (smooth_[1].value() / 10.0, audio (smooth_[2].value() / 10.0));
    }
    void settle() noexcept { engine_.settle (state_[0]); state_[1] = state_[0]; }
    void restart() noexcept
    {
        now_ = wanted_ = position();
        engine_.position (now_); controls (true); settle();
        for (auto& o : over_) o.reset();
        for (auto& c : couple_) for (auto& f : c) f.reset();
        fade_ = 1.0; look_ = 0; stereo_ = false;
    }

    std::array<float, 4> value_ {};
    Engine engine_;
    typename Engine::State state_[2];
    dsp::Oversampler over_[2];
    std::array<dsp::OnePole, 3> couple_[2];        // the two capacitors at the output, and that of whatever comes next
    dsp::Smoother smooth_[3];
    double fade_ = 1.0, fadeOut_ = 0.01, fadeIn_ = 0.01;
    int look_ = 0, now_ = 0, wanted_ = 0;
    bool stereo_ = false, byNet_ = false;
};

template <class Engine>
void addOwn (Registry& registry, const Pedal& pedal)
{
    Registry one;
    pedal.addTo (one);
    const EffectInfo info = one.all().front()->info;
    std::array<float, 4> defaults {};
    for (size_t i = 0; i < 4; ++i) defaults[i] = info.params[i].def;
    const auto shared = std::make_shared<const Pedal> (pedal);
    registry.add ({ info, [shared, defaults] { return std::make_unique<OwnEngine<Engine>> (shared, defaults); } });
}
} // namespace mr::drive
