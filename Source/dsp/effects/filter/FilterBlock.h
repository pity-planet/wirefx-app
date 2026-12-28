#pragma once
// The frame around every block of this family: parameters with glides, control
// ticks, a second channel only while left and right differ, and a wet/dry blend
// whose dry part takes the same way through the resampler as the wet part.

#include "FilterDsp.h"

#include <cstring>

namespace mr::filter
{
class FilterBlock : public Effect
{
public:
    // `oversampling` tells the frame how render() resamples, so that the dry signal
    // can be given the same delay. The block still resamples by itself.
    explicit FilterBlock (const EffectInfo& info, int oversampling = 1) : factor_ (oversampling)
    {
        for (const auto& p : info.params)
        {
            Param q;
            q.min = p.min; q.max = p.max; q.target = q.half = q.value = q.last = p.def;
            q.glides = p.unit != Unit::choice && p.unit != Unit::onOff;
            params_.push_back (q);
        }
    }

    void prepare (double sampleRate, int) final
    {
        fs_ = sampleRate;
        for (auto& p : params_) p.coef = coefficient (0.5 * p.glideMs);
        for (auto& o : dry_) o.setFactor (factor_);
        start();
        reset();
    }

    void reset() noexcept final
    {
        for (auto& p : params_) { p.half = p.value = p.last = p.target; p.moved = true; }
        for (auto& o : dry_) o.reset();
        clear();
        at_ = 0; alike_ = 0; split_ = false; fresh_ = true;
    }

    void setParameter (int index, float wanted) noexcept final
    {
        if (index < 0 || index >= (int) params_.size()) return;
        Param& p = params_[(size_t) index];
        p.target = wanted > p.min ? (wanted < p.max ? wanted : p.max) : p.min; // NaN ends at the minimum
    }

    void process (Block& b) noexcept final
    {
        const int n = b.numSamples;
        const bool alike = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) n) == 0;
        // One channel is enough again when equal inputs have given equal outputs for a whole
        // second. Equal inputs alone do not say so: a filter that sings, or a detector with a
        // long memory, stays different, and the right side would jump to the left one.
        if (! paired())    split_ = true;
        else if (! alike)  { if (! split_) { follow(); dry_[1] = dry_[0]; split_ = true; } alike_ = 0; }
        else if (split_ && alike_ > fs_) split_ = false;
        const int sides = split_ ? 2 : 1;
        double apart = 0.0;

        double x[2][kTick], y[2][kTick];
        for (int i = 0; i < n;)
        {
            if (at_ == 0) tick();
            const int m = std::min (kTick - at_, n - i);
            for (int j = 0; j < m; ++j) { x[0][j] = clean (b.left[i + j]); x[1][j] = clean (b.right[i + j]); }
            listen (x[0], x[1], m);
            for (int side = 0; side < sides; ++side)
            {
                render (side, x[side], y[side], m);
                const double wetStep = (wet_[1] - wet_[0]) / kTick, dryStep = (blend_[1] - blend_[0]) / kTick;
                if (blend_[0] != 0.0 || blend_[1] != 0.0)
                    for (int j = 0; j < m; ++j)
                    {
                        const double d = factor_ > 1 ? dry_[(size_t) side].process (x[side][j], [] (double v) { return v; }) : x[side][j];
                        y[side][j] = y[side][j] * (wet_[0] + wetStep * (at_ + j + 1)) + d * (blend_[0] + dryStep * (at_ + j + 1));
                    }
                else
                    for (int j = 0; j < m; ++j) y[side][j] *= wet_[0] + wetStep * (at_ + j + 1);
            }
            for (int j = 0; j < m; ++j)
            {
                if (split_) apart = std::max (apart, std::abs (y[0][j] - y[1][j]));
                b.left[i + j] = settled (y[0][j]);
                b.right[i + j] = split_ ? settled (y[1][j]) : b.left[i + j];
            }
            i += m;
            at_ = (at_ + m) % kTick;
        }
        if (split_ && alike && paired()) alike_ = apart < kSame ? alike_ + n : 0;
    }

protected:
    // --- what a block has to provide --------------------------------------------------
    virtual void start() = 0;                       // may allocate; rate() is known
    virtual void clear() noexcept = 0;              // forget all sound, back to rest
    virtual void control() noexcept = 0;            // before every kTick samples: controls to coefficients
    // One side, at most kTick samples, never across a control tick.
    virtual void render (int side, const double* in, double* out, int n) noexcept = 0;
    virtual void follow() noexcept = 0;             // the right side takes over the left side's memory
    virtual bool paired() const noexcept { return true; } // false: the two sides are different on purpose
    virtual void listen (const double* /*left*/, const double* /*right*/, int /*n*/) noexcept {}
    struct Blend { double wet = 1.0, dry = 0.0; };
    virtual Blend blend() const noexcept { return {}; }

    // --- what a block may use ------------------------------------------------------------
    void   glide (int index, double ms) noexcept { params_[(size_t) index].glideMs = ms; } // call in the constructor
    double value (int index) const noexcept      { return params_[(size_t) index].value; }  // at the end of this tick
    double between (int index, double t) const noexcept { const Param& p = params_[(size_t) index]; return p.last + (p.value - p.last) * t; } // t: 0 its start, 1 its end
    int    place() const noexcept                { return at_; }                             // samples since the last tick, inside render()
    double target (int index) const noexcept     { return params_[(size_t) index].target; }
    int    selected (int index) const noexcept   { return (int) std::lround (params_[(size_t) index].target); }
    bool   isOn (int index) const noexcept       { return params_[(size_t) index].target >= 0.5; }
    bool   moved (int index) const noexcept      { return params_[(size_t) index].moved; }  // since the last tick
    bool   turning() const noexcept              { return turning_; }                        // any control moved since the last tick
    bool   fresh() const noexcept                { return fresh_; }                          // first tick after reset()
    double rate() const noexcept                 { return fs_; }
    double tickRate() const noexcept             { return fs_ / kTick; }
    int    oversampling() const noexcept         { return factor_; }
    // The usual pair of extras: a mix in percent and a level in decibels.
    Blend  mixAndLevel (int mix, int level) const noexcept
    {
        const double g = dsp::dbToGain (value (level)), m = value (mix) / 100.0;
        return { g * m, g * (1.0 - m) };
    }

private:
    static constexpr double kSame = 1.0e-6;     // -120 dBFS: too little to hear when one side takes over from the other

    // Two equal glides in a row: a turned knob neither jumps nor starts with a jerk.
    struct Param { double min = 0, max = 1, target = 0, half = 0, value = 0, last = 0, coef = 1, glideMs = 12.0; bool glides = true, moved = true; };

    double coefficient (double ms) const noexcept { return ms <= 0.0 ? 1.0 : 1.0 - std::exp (-1000.0 * kTick / (ms * fs_)); }
    // Limits a broken input to +36 dBFS and turns NaN into silence.
    static double clean (float v) noexcept { return v > -64.0f ? (v < 64.0f ? (double) v : 64.0) : (v <= -64.0f ? -64.0 : 0.0); }
    static float settled (double v) noexcept { return v > 1.0e-18 || v < -1.0e-18 ? (float) v : 0.0f; }

    void tick() noexcept
    {
        turning_ = false;
        for (auto& p : params_)
        {
            p.last = p.value;
            if (p.value == p.target && p.half == p.target) { p.moved = fresh_; turning_ = turning_ || fresh_; continue; }
            p.half += p.coef * (p.target - p.half);
            p.value += p.coef * (p.half - p.value);
            if (! p.glides || std::abs (p.target - p.half) + std::abs (p.half - p.value) < 1.0e-6 * (p.max - p.min)) p.half = p.value = p.target;
            if (! p.glides) p.last = p.value;
            p.moved = turning_ = true;
        }
        control();
        const Blend b = blend();
        if (dry_[0].factor() > 1 && blend_[1] == 0.0 && b.dry != 0.0) for (auto& o : dry_) o.reset();
        wet_[0] = fresh_ ? b.wet : wet_[1]; wet_[1] = b.wet;
        blend_[0] = fresh_ ? b.dry : blend_[1]; blend_[1] = b.dry;
        fresh_ = false;
    }

    std::vector<Param> params_;
    std::array<dsp::Oversampler, 2> dry_;
    double fs_ = 48000.0;
    double wet_[2] { 1.0, 1.0 }, blend_[2] { 0.0, 0.0 };
    int factor_ = 1, at_ = 0;
    int alike_ = 0;
    bool split_ = false, fresh_ = true, turning_ = true;
};
} // namespace mr::filter
