#include "Voice.h"

#include <cmath>
#include <cstring>

namespace mr::drive
{
namespace
{
constexpr int kCells = 4096;
}

void Curve::set (const std::function<double (double)>& curve, double reach)
{
    reach_ = reach;
    cell_ = 2.0 * reach / kCells;
    value_.resize (kCells + 1);
    sum_.resize (kCells + 1);
    for (int i = 0; i <= kCells; ++i) value_[(size_t) i] = curve (-reach + cell_ * i);
    sum_[0] = 0.0;
    for (int i = 0; i < kCells; ++i) // Simpson
        sum_[(size_t) i + 1] = sum_[(size_t) i] + cell_ / 6.0 * (value_[(size_t) i] + 4.0 * curve (-reach + cell_ * (i + 0.5)) + value_[(size_t) i + 1]);
}

double Curve::at (double x) const noexcept
{
    if (x <= -reach_) return value_.front();
    if (x >= reach_) return value_.back();
    const double p = (x + reach_) / cell_;
    const auto i = (size_t) std::min ((int) p, kCells - 1);
    // The slope of integral() at this place, so that both ways through process() agree.
    const double t = p - (double) i, a = value_[i], b = value_[i + 1], mean = (sum_[i + 1] - sum_[i]) / cell_;
    return a + t * (2.0 * (3.0 * mean - 2.0 * a - b) + 3.0 * t * (a + b - 2.0 * mean));
}

// Cubic between the grid points: the integral and its slope, the curve, are known there.
double Curve::integral (double x) const noexcept
{
    if (x <= -reach_) return (x + reach_) * value_.front();
    if (x >= reach_) return sum_.back() + (x - reach_) * value_.back();
    const double p = (x + reach_) / cell_;
    const auto i = (size_t) std::min ((int) p, kCells - 1);
    const double t = p - (double) i, a = sum_[i], b = sum_[i + 1], da = value_[i] * cell_, db = value_[i + 1] * cell_, d = b - a;
    return a + t * (da + t * ((3.0 * d - 2.0 * da - db) + t * (da + db - 2.0 * d)));
}

double Curve::process (Memory& m, double x) const noexcept
{
    const double sum = integral (x), way = x - m.x;
    const double mean = std::abs (way) > 1.0e-4 * reach_ ? (sum - m.integral) / way : at (0.5 * (x + m.x));
    m.x = x; m.integral = sum;
    return m.out = 1.5 * mean - 0.5 * m.out; // makes up for what taking means costs at the top of the band
}

std::vector<ParamSpec> Voice::commonParams (std::string driveId, std::string driveName, double driveDefault)
{
    return { { std::move (driveId), std::move (driveName), mr::Unit::none, 0.0f, 120.0f, (float) driveDefault },
             { "tone", "Tone", mr::Unit::none, -50.0f, 50.0f, 0.0f },
             { "level", "Level", mr::Unit::none, 0.0f, 100.0f, 50.0f },
             { "bottom", "Bottom", mr::Unit::none, -50.0f, 50.0f, 0.0f },
             { "direct", "Direct Mix", mr::Unit::percent, 0.0f, 100.0f, 0.0f },
             { "solo", "Solo", mr::Unit::onOff, 0.0f, 1.0f, 0.0f },
             { "solo-level", "Solo Level", mr::Unit::none, 0.0f, 100.0f, 50.0f } };
}

Voice::Voice (Frame frame) : frame_ (frame), smooth_ ((size_t) (numCommon + frame.extraParams))
{
    const auto common = commonParams ("drive", "Drive", 50.0);
    for (size_t i = 0; i < common.size(); ++i) smooth_[i].snap (common[i].def);
}

void Voice::prepare (double sampleRate, int)
{
    fs_ = sampleRate;
    for (auto& s : smooth_) s.prepare (sampleRate / kInterval, 12.0);
    for (auto& c : channels_)
    {
        c.wet.setFactor (frame_.oversampling); c.dry.setFactor (frame_.oversampling);
        c.rumble.set (sampleRate, frame_.highPassHz);
        c.high.highpass (sampleRate, frame_.highPassHz, 0.7071);
        c.top.lowpass (sampleRate, 7000.0, 0.7071);
    }
    prepareVoice();
    reset();
}

void Voice::reset() noexcept
{
    controls (true);
    for (int i = 0; i < 2; ++i)
    {
        auto& c = channels_[i];
        c.wet.reset(); c.dry.reset(); c.rumble.reset();
        for (auto* f : { &c.high, &c.bottom, &c.tone, &c.top, &c.solo }) f->reset();
        resetVoice (i);
    }
    counter_ = 0;
    same_ = 1 << 30;                                                        // both states are alike now
}

void Voice::setParameter (int index, float value) noexcept { smooth_[(size_t) index].set (value); }

void Voice::controls (bool snap) noexcept
{
    for (auto& s : smooth_) if (snap) s.snap (s.target()); else s.next();
    const auto value = [this] (int p) { return smooth_[(size_t) p].value(); };
    const double lift = value (solo);
    for (auto& c : channels_)
    {
        c.bottom.peak (fs_, 110.0, 0.7, 12.0 * value (bottom) / 50.0);
        c.tone.peak (fs_, 3200.0, 0.5, 12.0 * value (tone) / 50.0);
        c.solo.peak (fs_, 900.0, 0.5, 3.0 * lift);
    }
    // Level: silence, 0 dB in the middle, +12 dB at the top. Solo adds 0 to 12 dB.
    const double knob = value (level) / 50.0, gain = knob * knob * dsp::dbToGain (lift * 0.12 * value (soloLevel)), wet = 1.0 - 0.01 * value (direct);
    if (snap) { gain_ = gain; wet_ = wet; }
    gainStep_ = (gain - gain_) / kInterval;
    wetStep_ = (wet - wet_) / kInterval;
    tune (value (drive) / 120.0);
}

float Voice::run (int channel, float in) noexcept
{
    auto& c = channels_[channel];
    double x = frame_.steepHighPass ? c.high.process (in) : c.rumble.high (in);
    x = before (channel, c.bottom.process (x));
    x = c.wet.process (x, [this, channel] (double v) { return core (channel, v); });
    x = c.solo.process (c.top.process (c.tone.process (after (channel, x))));
    if (wet_ < 1.0 - 1.0e-6)
    {
        const double dry = c.dry.process (in, [] (double v) { return v; });
        x = dry + wet_ * (x - dry);
    }
    return (float) (gain_ * x);
}

void Voice::process (Block& b) noexcept
{
    // One channel is enough once left and right have been the same for so long that
    // nothing is left of any difference.
    const bool same = frame_.canShare && (b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0);
    const bool shared = frame_.canShare && same_ >= (int) (0.25 * fs_), one = same && shared;
    if (shared && ! same) { channels_[1] = channels_[0]; shareVoice(); }
    same_ = same ? std::min (same_ + b.numSamples, 1 << 30) : 0;

    for (int i = 0; i < b.numSamples; ++i)
    {
        if (--counter_ <= 0) { counter_ = kInterval; controls (false); }
        const float l = run (0, b.left[i]), r = one ? l : run (1, b.right[i]);
        b.left[i] = l; b.right[i] = r;
        gain_ += gainStep_; wet_ += wetStep_;
    }
}
} // namespace mr::drive
