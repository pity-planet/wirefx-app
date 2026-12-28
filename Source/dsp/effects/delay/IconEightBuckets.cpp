// Eight Buckets: eight chips of 4096 stages in a row, so that 900 ms still leave a clock of 18 kHz: long
// echoes that stay clear. In exchange every sound is bent and gets its noise eight times. The levels are taken from the
// power of the sound, not from its mean, and the same measure closes the way out again.
#include "Bucket.h"
#include "Lines.h"

namespace mr::delay
{
namespace
{
// Halves the decibels in front of the chain and doubles them behind it, both by the root of the mean square.
class PowerHalf
{
public:
    void prepare (double fs, double ms) noexcept { a_ = 1.0 - std::exp (-1000.0 / (ms * fs)); clear(); }
    void clear() noexcept { power_ = 0.0; }
    // y x rms (y) = x x kUnity. The measure of the last moment is good enough: it moves within ms, not samples.
    double press (double x) noexcept { const double y = x * kUnity / (std::sqrt (power_) + kLeast); const double top = 3.4, z = y / std::sqrt (1.0 + y * y / (top * top)); power_ += a_ * (z * z - power_); return z; }
    double open (double y) noexcept { power_ += a_ * (y * y - power_); return y * (std::sqrt (power_) + kLeast) / kUnity; }

private:
    static constexpr double kUnity = 0.55, kLeast = 0.004;
    double a_ = 1.0, power_ = 0.0;
};

class EightBuckets : public EchoBlock
{
public:
    enum Param { time, repeat, echo, note, noise, level, direct };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), gain()); }

private:
    static constexpr int kStages = 8 * 4096;
    double gain() const noexcept { const double x = 0.1 * value (repeat); return 1.1 * x * (0.6 + 0.4 * x); }
    void setup() override
    {
        const double fs = sampleRate();
        press_.prepare (fs, 9.0); open_.prepare (fs, 9.0); chain_.prepare (fs, kStages); chain_.setChip (kStages, 1.6, 0.0, 8);
        lift_.highShelf (fs, 2200.0, 0.6, 7.0); drop_.highShelf (fs, 2200.0, 0.6, -7.0);
        for (int k = 0; k < 2; ++k) { constexpr double q[2] { 0.541196, 1.306563 }; in_[(size_t) k].lowpass (fs, 6400.0, q[k]); out_[(size_t) k].lowpass (fs, 5200.0, q[k]); }
        for (auto& f : bass_) f.set (fs, 38.0);
        time_.prepare (fs, 80.0); for (auto* g : { &fb_, &wet_, &all_, &direct_ }) g->prepare (fs, 12.0);
        lag_ = 2.61312593 / (2.0 * kPi) * (1.0 / 6400.0 + 1.0 / 5200.0);
    }
    void clear() noexcept override { press_.clear(); open_.clear(); chain_.clear(); lift_.reset(); drop_.reset(); for (auto* f : { &in_, &out_ }) for (auto& b : *f) b.reset(); for (auto& f : bass_) f.reset(); limit_.reset(); back_ = 0.0; }
    void update (bool now) noexcept override
    {
        time_.to (0.001 * timeMs (time, note), now); fb_.to (gain(), now); wet_.to (0.1 * value (echo), now); direct_.to (share (direct), now); all_.to (dsp::dbToGain (value (level)), now);
        chain_.setChip (kStages, 1.6, 0.55 * Bucket::noise (share (noise)), 8); limit_.set (-3.0, 3.2);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double x = kFullScaleVolts * 0.5 * ((double) l[i] + r[i]), g = fb_.next(), all = all_.next(), wet = wet_.next(), dry = direct_.next();
            const double pressed = press_.press (limit_.process (lift_.process (bass_[0].high (x)) + g * back_));
            const double y = chain_.process (in_[1].process (in_[0].process (pressed)), chain_.clockFor (time_.next() - lag_));
            back_ = bass_[1].high (open_.open (out_[1].process (out_[0].process (y))));                       // the lifted treble goes round
            const double w = wet * drop_.process (back_) / kFullScaleVolts;
            l[i] = (float) (all * (dry * l[i] + w)); r[i] = (float) (all * (dry * r[i] + w));
        }
    }

    PowerHalf press_, open_;
    Bucket chain_;
    dsp::Biquad lift_, drop_;
    std::array<dsp::Biquad, 2> in_, out_;
    std::array<dsp::OnePole, 2> bass_;
    Rails limit_;
    Glide time_, fb_, wet_, all_, direct_;
    double back_ = 0.0, lag_ = 0.0;
};
} // namespace

void addEightBuckets (Registry& r)
{
    EffectInfo i;
    i.id = "delay.eight-buckets"; i.name = "Eight Buckets";
    i.reference = "Maxon AD-999";
    i.note = "900 ms from eight chips in a row, with noise reduction that listens to the power of the sound. The number of chips, the time and the kind of the noise reduction are published; 4096 stages for each chip follow from its sister models, "
             "and all filters and curves are our own. The dry sound passes untouched. Note, Noise, Level and Direct Level are added.";
    i.params = {
        timeParam ("time", "Delay Time", 40.0, 900.0, 460.0), knobParam ("repeat", "Repeat", 5.0), knobParam ("echo", "Delay Level", 5.0), noteParam(), percentParam ("noise", "Noise", 35.0), levelParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<EightBuckets> (r, i);
}
} // namespace mr::delay
