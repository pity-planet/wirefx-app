// A small mastering chain for heavy guitars: the mud taken out, three compressors, an
// exciter on the top band, a tilt and a limiter that sees two milliseconds ahead. Left and
// right share every gain, so the image stands still.
#include "Desk.h"
#include "Voice.h"

#include <atomic>

namespace mr::drive
{
namespace
{
class HeavyFinish : public Effect
{
    enum { dynamics, tone, natural };
public:
    static EffectInfo describe()
    {
        return behaves ("drive.heavy-finish", "Heavy Finish", "BOSS MASTERING FX, METAL type (GT-1000)",
                        "The three controls, their ranges and the order multiband compression, limiting, enhancement and EQ with less low end are published. "
                        "The dip of 8 dB at 420 Hz, splits at 160 Hz and 3 kHz, 2.5:1 from -18 dBFS in the middle of Dynamics, the enhancer and the ceiling of -0.5 dBFS are ours. The limiter looks 2 ms ahead, which is the latency the block reports.",
                        { dial ("dynamics", "Dynamics", -20, 20, 0), dial ("tone", "Tone", -6, 6, 0), dial ("natural", "Natural", -50, 50, 0) });
    }

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        window_ = std::max (2, (int) std::lround (0.002 * fs_));
        for (int i = 0; i < 3; ++i) { smooth_[i].prepare (fs_ / kInterval, 12.0); smooth_[i].snap (smooth_[i].target()); }
        for (auto& c : side_)
        {
            c.over.setFactor (2);
            c.rumble.highpass (fs_, 30.0, 0.7071); c.trim.lowShelf (fs_, 90.0, 0.7071, -4.0); c.mud.peak (fs_, 420.0, 0.7, -8.0);
            c.low.set (fs_, 160.0); c.high.set (fs_, 3000.0); c.phase.set (fs_, 3000.0);
            c.bass.prepare (fs_); c.air.highpass (fs_, 3800.0, 0.7071);
            c.wait.prepare (window_ + 4);
        }
        excite_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.7, [] (double v) { return std::tanh (v); }); }, 20.0);
        constexpr double attack[3] { 25.0, 10.0, 3.0 }, release[3] { 160.0, 110.0, 70.0 };
        for (int b = 0; b < 3; ++b) { rise_[b] = 1.0 - std::exp (-1000.0 / (attack[b] * fs_)); fall_[b] = 1.0 - std::exp (-1000.0 / (release[b] * fs_)); }
        recover_ = 1.0 - std::exp (-1000.0 / (60.0 * fs_));
        low_.assign ((size_t) window_, 1.0); held_.assign ((size_t) window_, 1.0);
        reset();
    }
    void reset() noexcept override
    {
        for (auto& s : smooth_) s.snap (s.target());
        for (auto& c : side_)
        {
            c.over.reset(); c.rumble.reset(); c.trim.reset(); c.mud.reset(); c.low.reset(); c.high.reset(); c.phase.reset(); c.bass.reset(); c.air.reset();
            c.tiltLow.reset(); c.tiltHigh.reset(); c.wait.reset();
        }
        for (double& l : level_) l = 0.0;
        std::fill (low_.begin(), low_.end(), 1.0); std::fill (held_.begin(), held_.end(), 1.0);
        eased_ = 1.0; sum_ = window_; at_ = 0; counter_ = 0;
        tune (true);
    }
    void setParameter (int index, float value) noexcept override { smooth_[index].set (value); }
    int latencySamples() const noexcept override { return window_ - 1; }
    double tailSeconds() const noexcept override { return 0.1; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Gain reduction"; }
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0) { counter_ = kInterval; for (auto& s : smooth_) s.next(); tune (false); }
            float* const io[2] { b.left + i, b.right + i };
            double band[2][3], loud[3] {};
            for (int c = 0; c < 2; ++c)
            {
                auto& s = side_[c];
                const auto half = s.low.process (s.mud.process (s.trim.process (s.rumble.process (*io[c]) + 1.0e-20)));
                const auto top = s.high.process (half.high);
                band[c][0] = s.phase.process (half.low); band[c][1] = top.low; band[c][2] = top.high;
                loud[0] = std::max (loud[0], s.bass.process (band[c][0]));
                loud[1] = std::max (loud[1], std::abs (band[c][1])); loud[2] = std::max (loud[2], std::abs (band[c][2]));
            }
            for (int k = 0; k < 3; ++k) { level_[k] += (loud[k] > level_[k] ? rise_[k] : fall_[k]) * (loud[k] - level_[k]); gain_[k].next(); }
            const double amount = amount_.next();

            double out[2], peak = 0.0;
            for (int c = 0; c < 2; ++c)
            {
                auto& s = side_[c];
                const double top = gain_[2].value() * band[c][2];
                // Only what the curve adds to the top band is mixed in.
                const double more = s.over.process (top, [&] (double v) { return 0.04 * excite_.at (25.0 * v) - v; });
                double y = kMake * (gain_[0].value() * band[c][0] + gain_[1].value() * band[c][1] + top + amount * s.air.process (more));
                y = s.tiltHigh.process (s.tiltLow.process (y));
                s.wait.push (y);
                out[c] = y; peak = std::max (peak, std::abs (y));
            }
            const double g = limit (peak);
            for (int c = 0; c < 2; ++c) { out[c] = side_[c].wait.tap (window_ - 1); *io[c] = (float) std::clamp (g * out[c], -kCeiling, kCeiling); }
        }
    }

private:
    static constexpr int kInterval = 32;
    static constexpr double kCeiling = 0.94406; // -0.5 dBFS
    static constexpr double kMake = 1.4;        // what the dip takes from the loudness
    struct Side
    {
        dsp::Oversampler over;
        dsp::Biquad rumble, trim, mud, air, tiltLow, tiltHigh;
        Split low, high;
        SplitPhase phase;
        Quadrature bass;
        dsp::DelayLine wait;
    };

    void tune (bool now) noexcept
    {
        const double d = smooth_[dynamics].value(), t = smooth_[tone].value(), n = smooth_[natural].value() / 50.0;
        const double threshold = -18.0 - 0.6 * d, ratio = 1.0 + (2.5 * std::pow (2.0, d / 20.0) - 1.0) * (n > 0.0 ? 1.0 - 0.7 * n : 1.0 - 0.5 * n);
        constexpr double usual[3] { -20.0, -20.0, -32.0 }, offset[3] { 0.0, 0.0, -12.0 }; // levels of the bands at -18 dBFS; the top is weaker by nature
        double deepest = 0.0;
        for (int k = 0; k < 3; ++k)
        {
            const double less = compressed (dsp::gainToDb (level_[k]), threshold + offset[k], ratio, 8.0);
            deepest = std::min (deepest, less);
            gain_[k].to (dsp::dbToGain (less - compressed (usual[k], threshold + offset[k], ratio, 8.0)), kInterval, now);
        }
        amount_.to (1.8 * (1.0 - n), kInterval, now);
        if (now || t != tilted_)
        {
            tilted_ = t;
            for (auto& s : side_) { s.tiltLow.lowShelf (fs_, 350.0, 0.5, -0.5 * t); s.tiltHigh.highShelf (fs_, 1800.0, 0.5, 0.5 * t); }
        }
        shown_.store ((float) -deepest, std::memory_order_relaxed);
    }

    // The gain for the sample that left the delay: a mean over the window of the smallest
    // gain any sample in the window asks for, so it is never too high for that sample.
    double limit (double peak) noexcept
    {
        low_[(size_t) at_] = peak > kCeiling ? kCeiling / peak : 1.0;
        double least = 1.0;
        for (double v : low_) least = std::min (least, v);
        eased_ = std::min (least, eased_ + recover_ * (1.0 - eased_));
        sum_ += eased_ - held_[(size_t) at_];
        held_[(size_t) at_] = eased_;
        if (++at_ == window_) { at_ = 0; sum_ = 0.0; for (double v : held_) sum_ += v; } // no rounding errors pile up
        return sum_ / window_;
    }

    double fs_ = 48000.0, recover_ = 0.01, eased_ = 1.0, sum_ = 0.0, tilted_ = 0.0, level_[3] {}, rise_[3] {}, fall_[3] {};
    Side side_[2];
    dsp::Smoother smooth_[3];
    Ramp gain_[3], amount_;
    Curve excite_;
    std::vector<double> low_, held_;
    std::atomic<float> shown_ { 0.0f };
    int window_ = 96, at_ = 0, counter_ = 0;
};
} // namespace

void addHeavyFinish (Registry& r) { enter<HeavyFinish> (r); }
} // namespace mr::drive
