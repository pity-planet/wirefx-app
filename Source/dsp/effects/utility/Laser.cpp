// A frequency shifter whose shift is thrown up and falls back again and again
// while a pedal is held.
#include "UtilityDsp.h"

namespace mr::utility
{
namespace
{
// Two chains of all-passes whose outputs stay 90 degrees apart. The coefficients
// are those of an elliptic half-band filter; turning its poles by a quarter of the
// circle makes the low-pass a filter for positive frequencies.
class Splitter
{
public:
    static constexpr int kMost = 16;

    // The band starts at about 80 Hz at any rate, which takes more sections at higher ones.
    void prepare (double fs) noexcept
    {
        count_ = fs < 50000.0 ? 12 : (fs < 100000.0 ? 14 : 16);
        const double transition = 0.0025 * 48000.0 / fs;
        const double edge = std::tan ((1.0 - 2.0 * transition) * kPi / 4.0), k = edge * edge; // selectivity
        const double root = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - root) / (1.0 + root);
        const double q = e + 2.0 * std::pow (e, 5) + 15.0 * std::pow (e, 9) + 150.0 * std::pow (e, 13); // nome
        const int order = 2 * count_ + 1;
        for (int i = 1; i <= count_; ++i)
        {
            double above = 0.0, below = 0.5; // two theta series
            for (int m = 0; m < 12; ++m)
            {
                const double sign = (m & 1) != 0 ? -1.0 : 1.0;
                above += sign * std::pow (q, m * (m + 1)) * std::sin ((2 * m + 1) * i * kPi / order);
                if (m > 0) below += sign * std::pow (q, m * m) * std::cos (2 * m * i * kPi / order);
            }
            const double w = std::pow (q, 0.25) * above / below, ww = w * w;
            const double x = std::sqrt ((1.0 - ww * k) * (1.0 - ww / k)) / (1.0 + ww);
            c_[(size_t) i - 1] = (1.0 - x) / (1.0 + x);
        }
        reset();
    }
    // Until the slowest of the sections has fallen by 80 dB: 60 dB and the lift of the bell,
    // which may pass by just then, with some room for the sections that ring together.
    double tailSamples() const noexcept { return 2.0 * 9.21 / -std::log (*std::max_element (c_.begin(), c_.begin() + count_)); }
    void reset() noexcept { for (auto& s : s_) s = {}; late_ = 0.0; }

    void process (double x, double& inPhase, double& quadrature) noexcept
    {
        double a = x, b = late_;
        late_ = x;
        for (int i = 0; i < count_; i += 2) a = section (i, a);
        for (int i = 1; i < count_; i += 2) b = section (i, b);
        inPhase = a; quadrature = b;
    }

private:
    struct State { double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0; };
    // (c - z^-2) / (1 - c z^-2)
    double section (int i, double x) noexcept
    {
        State& s = s_[(size_t) i];
        const double y = c_[(size_t) i] * (x + s.y2) - s.x2;
        s.x2 = s.x1; s.x1 = x;
        s.y2 = s.y1; s.y1 = y;
        return y;
    }
    int count_ = 12;
    std::array<double, kMost> c_ {};
    std::array<State, kMost> s_ {};
    double late_ = 0.0;
};

class RayDive : public ParamBlock
{
public:
    enum Param { trigger, rate, depth, rise, fall, level };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        for (auto& c : channels_) { c.soft.lowpass (fs, 12000.0, kButterworth); c.split.prepare (fs); }
        depth_.prepare (fs, 10.0); level_.prepare (fs, 10.0);
        round_ = 1.0 / (0.001 * fs);
        blend_ = 1.0 / std::floor (0.010 * fs);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        for (auto& c : channels_) { c.soft.reset(); c.split.reset(); c.peak.reset(); }
        depth_.snap(); level_.snap();
        energy_ = wet_ = turn_ = cycle_ = 0.0;
        sweep_ = 1.0; gap_ = 0.0; mend_ = 1.0;
        shown_.store (0.0f, std::memory_order_relaxed);
    }

    void process (Block& b) noexcept override
    {
        const bool held = isOn (trigger);
        for (int i = 0; i < b.numSamples; ++i)
        {
            // The splitter listens all the time, so a press finds it settled.
            std::array<std::array<double, 2>, 2> pair;
            float* const io[2] { b.left + i, b.right + i };
            for (size_t c = 0; c < 2; ++c) channels_[c].split.process (channels_[c].soft.process (*io[c]), pair[c][0], pair[c][1]);

            energy_ = held ? std::min (1.0, energy_ + up_) : std::max (0.0, energy_ - down_);
            wet_ = held || energy_ > 0.0 ? std::min (1.0, wet_ + blend_) : std::max (0.0, wet_ - blend_);
            const double depth = depth_.next(), gain = level_.next();
            if (wet_ <= 0.0) { sweep_ = 1.0; mend_ = 1.0; continue; }

            const double x = nextSweep(), shift = kLargest * depth * energy_ * x * x;
            turn_ += shift / fs_;
            if (turn_ >= 1.0) turn_ -= 1.0;
            const double cosine = std::cos (2.0 * kPi * turn_), sine = std::sin (2.0 * kPi * turn_);

            // A bell written as input plus band-pass, so that its gain and place may
            // change with every sample.
            const double a = std::exp (energy_ * kBoost), q = 4.0;
            const double lift = a / q - 1.0 / (a * q), loud = std::exp (energy_ * gain);
            for (size_t c = 0; c < 2; ++c)
            {
                Channel& ch = channels_[c];
                ch.peak.set (fs_, 400.0 + shift, a * q);
                const double up = pair[c][0] * cosine - pair[c][1] * sine; // the upper sideband alone
                const double y = loud * (up + lift * ch.peak.process (up).band);
                *io[c] = (float) (*io[c] + wet_ * (y - *io[c]));
            }
        }
        shown_.store ((float) (100.0 * energy_), std::memory_order_relaxed);
    }

    // Rise and Fall Time move the effect, not the sound: without input only the splitter rings on.
    double tailSeconds() const noexcept override { return wet_ > 0.0 || isOn (trigger) ? channels_[0].split.tailSamples() / fs_ : 0.0; }

    int numReadouts() const noexcept override              { return 1; }
    const char* readoutName (int) const noexcept override  { return "Intensity %"; }
    float readout (int) const noexcept override            { return shown_.load (std::memory_order_relaxed); }

protected:
    void update (int index) noexcept override
    {
        const auto step = [this] (double ms) { return ms > 0.0 ? std::min (1.0, 1000.0 / (ms * fs_)) : 1.0; };
        switch (index)
        {
            case trigger: if (isOn (trigger)) jump (0.0); break; // every press starts a new sweep
            case rate:    speed_ = value (rate) / fs_; break;
            case depth:   depth_.set (0.01 * value (depth)); break;
            case rise:    up_ = step (value (rise)); break;
            case fall:    down_ = step (value (fall)); break;
            default:      level_.set (value (level) * std::log (10.0) / 20.0); break;
        }
    }

private:
    static constexpr double kLargest = 4000.0;  // Hz
    static constexpr double kBoost = 0.69077552789821371; // 12 dB as the exponent of the square root of a gain

    struct Channel { dsp::Biquad soft; Splitter split; dsp::Svf peak; };

    // The sweep goes to another place of its cycle; the difference is made up in 1 ms.
    void jump (double cycle) noexcept
    {
        cycle_ = cycle;
        gap_ = sweep_ - (1.0 - cycle_);
        mend_ = 0.0;
    }

    double nextSweep() noexcept
    {
        sweep_ = 1.0 - cycle_;
        if (mend_ < 1.0)
        {
            sweep_ += gap_ * (0.5 + 0.5 * std::cos (kPi * mend_));
            mend_ += round_;
        }
        const double now = sweep_;
        cycle_ += speed_;
        if (cycle_ >= 1.0 - 1.0e-9) jump (std::max (0.0, cycle_ - 1.0)); // not a sample late for a rounding error
        return now;
    }

    double fs_ = 48000.0;
    std::array<Channel, 2> channels_;
    Glide depth_, level_;
    double up_ = 1.0, down_ = 1.0, speed_ = 0.0, round_ = 1.0, blend_ = 1.0;
    double energy_ = 0.0, wet_ = 0.0, turn_ = 0.0;
    double cycle_ = 0.0, sweep_ = 1.0, gap_ = 0.0, mend_ = 1.0; // mend: 1 once a jump is made up
    std::atomic<float> shown_ { 0.0f };
};
} // namespace

void addRayDive (Registry& r)
{
    EffectInfo i;
    i.id = "utility.laser";
    i.name = "Ray Dive";
    i.reference = "BOSS GT-100 ACCEL FX LASER BEAM";
    i.method = Method::behavioural;
    i.note = "Only four controls and a few words about the original are published. The sound is our interpretation and was not compared with a recording: "
             "while Trigger is held, every partial is thrown up by the same number of hertz and falls back, once per cycle of Rate.";
    i.params = {
        dial ("trigger", "Trigger", Unit::onOff, 0.0f, 1.0f, 0.0f),
        dial ("rate", "Rate", Unit::hertz, 0.5f, 20.0f, 6.0f, 0.5f, true),
        dial ("depth", "Depth", Unit::percent, 0.0f, 100.0f, 70.0f),
        dial ("rise", "Rise Time", Unit::milliseconds, 0.0f, 3000.0f, 300.0f, 0.5f, true),
        dial ("fall", "Fall Time", Unit::milliseconds, 0.0f, 3000.0f, 500.0f, 0.5f, true),
        dial ("level", "Level", Unit::decibel, -20.0f, 6.0f, 0.0f),
    };
    addBlock<RayDive> (r, i);
}
} // namespace mr::utility
