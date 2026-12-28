// Walnut Bucket: an echo built like a part of a modular synthesizer. A drive with 35 dB of range stands in front of
// everything, the dry sound included. Two chips make the short range and two more the long one, so both have the
// same bandwidth. An oscillator with six waves turns the clock by up to an octave, and the feedback goes past one: the
// loop then grows until the filters and the chips themselves hold it.
//   in > drive -+--------------------------------------------- mix > output
//               +> + feedback > ladder of four poles > compander, chips > two poles -+
#include "BoutiqueBits.h"
#include "Bucket.h"

namespace mr::delay
{
namespace
{
using namespace boutique;

// Four poles in a row with a little feedback around them; every pole gives way like a pair of transistors.
class SoftLadder
{
public:
    void clear() noexcept { s_.fill (0.0); }
    void set (double fs, double hz, double k) noexcept { g_ = 1.0 - std::exp (-2.0 * kPi * std::min (hz, 0.3 * fs) / fs); k_ = k; make_ = 1.0 + k; }
    double process (double x) noexcept
    {
        double u = make_ * x - k_ * s_[3];
        for (auto& s : s_) { s += g_ * 2.4 * (bent (u / 2.4) - bent (s / 2.4)); u = s; }
        return s_[3];
    }

private:
    std::array<double, 4> s_ {};
    double g_ = 0.1, k_ = 0.0, make_ = 1.0;
};

class WalnutBucket : public EchoBlock
{
public:
    enum Param { drive, output, mix, time, feedback, range, rate, amount, wave, note, noise };
    enum Wave { sine, triangle, square, ramp, saw, random };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return loopTail (seconds(), loopGain()); }

private:
    bool shorter() const noexcept { return choice (range) == 0; }
    double seconds() const noexcept
    {
        const double most = shorter() ? 400.0 : 800.0, least = 0.1 * most;
        return 0.001 * (choice (note) > 0 ? noteMs (choice (note), bpm(), least, most) : std::clamp (value (time) * (shorter() ? 0.5 : 1.0), least, most));
    }
    double loopGain() const noexcept { const double x = 0.1 * value (feedback); return 1.22 * x * (0.55 + 0.45 * x); }

    void setup() override
    {
        const double fs = sampleRate();
        chain_.prepare (fs, 8192); press_.prepare (fs, 0.82e-6); open_.prepare (fs, 0.82e-6);
        for (auto& o : front_) o.setFactor (2);
        for (int k = 0; k < 2; ++k) after_[(size_t) k].set (fs, 3000.0, k == 0 ? 0.62 : 0.95);
        ladder_.set (fs, 3900.0, 0.35); low_.set (fs, 45.0); block_[0].set (fs, 8.0); block_[1].set (fs, 8.0);
        time_.prepare (fs, 55.0); swing_.prepare (fs, 25.0); smooth_.prepare (fs, 2.5); dip_.prepare (fs);
        for (auto* g : { &gain_, &out_, &dry_, &wet_, &fb_ }) g->prepare (fs, 14.0);
        lag_ = 4.0 / (2.0 * kPi * 3900.0) + (1.0 / 0.62 + 1.0 / 0.95) / (2.0 * kPi * 3000.0) + 4.0 / fs;
    }
    void clear() noexcept override
    {
        chain_.clear(); press_.clear(); open_.clear(); for (auto& o : front_) o.reset(); for (auto& f : after_) f.reset(); ladder_.clear(); low_.reset(); for (auto& b : block_) b.reset();
        phase_ = 0.0; held_ = 0.0; next_ = 0.0; back_ = 0.0; smooth_.snap (0.0); noise_ = dsp::Noise (0x3C6EF372u);
    }
    void fit() noexcept { const bool two = dip_.value() == 0; chain_.setChip (two ? 4096 : 8192, 1.9, 0.6 * Bucket::noise (share (noise)), two ? 2 : 4); }
    void update (bool now) noexcept override
    {
        dip_.to (choice (range), now); fit();
        time_.to (seconds(), now); swing_.to (0.5 * std::pow (0.1 * value (amount), 2.0), now); step_ = value (rate) / sampleRate();
        const double g = dsp::dbToGain (value (drive)); gain_.to (g, now); fb_.to (loopGain(), now);
        // More drive is louder in the original too; what a player would turn back is turned back here, by half.
        out_.to (dsp::dbToGain (value (output) - 0.5 * value (drive)), now);
        const double m = 0.1 * value (mix); dry_.to (std::cos (0.5 * kPi * m), now); wet_.to (1.3 * std::sin (0.5 * kPi * m), now);
    }
    double turn() noexcept // one sample of the oscillator, -1 to 1
    {
        phase_ += step_; if (phase_ >= 1.0) { phase_ -= std::floor (phase_); held_ = next_; next_ = noise_.next(); }
        double v = 0.0;
        switch (choice (wave))
        {
            case sine:     v = std::sin (2.0 * kPi * phase_); break;
            case triangle: v = phase_ < 0.5 ? 4.0 * phase_ - 1.0 : 3.0 - 4.0 * phase_; break;
            case square:   v = phase_ < 0.5 ? 1.0 : -1.0; break;
            case ramp:     v = 2.0 * phase_ - 1.0; break;
            case saw:      v = 1.0 - 2.0 * phase_; break;
            default:       v = held_; break;
        }
        smooth_.set (v); return smooth_.next();
    }
    // Two halves of an amplifier that give way at different heights.
    static double stage (double v) noexcept { const double u = v + 0.18; return (u / std::sqrt (1.0 + u * u) - 0.177153) * 1.04901; }

    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const int had = dip_.value(); const double heard = dip_.next(); if (dip_.value() != had) { fit(); chain_.clear(); }
            const double g = gain_.next(), out = out_.next(), dry = dry_.next(), wet = wet_.next(), fb = fb_.next(), swing = swing_.next();
            const double a = block_[0].high (front_[0].process (1.6 * g * l[i], [] (double v) { return stage (v); }) / 1.6), b = l[i] == r[i] ? a : block_[1].high (front_[1].process (1.6 * g * r[i], [] (double v) { return stage (v); }) / 1.6);
            const double seconds = time_.next() * std::exp2 (swing * 2.0 * turn());
            const double x = ladder_.process (kFullScaleVolts * (0.5 * (a + b)) + fb * back_);
            const double y = chain_.process (press_.compress (x / 20.0e3), chain_.clockFor (seconds - lag_));
            const double e = open_.expand (after_[1].process (after_[0].process (y).low).low, 20.0e3);
            back_ = low_.high (e);
            const double w = heard * wet * back_ / kFullScaleVolts;
            l[i] = (float) (out * (dry * a + w)); r[i] = (float) (out * (dry * b + w));
        }
    }

    Bucket chain_;
    Compander press_, open_;
    std::array<dsp::Oversampler, 2> front_;
    std::array<dsp::Svf, 2> after_;
    std::array<dsp::OnePole, 2> block_;
    SoftLadder ladder_;
    dsp::OnePole low_;
    dsp::Smoother smooth_;
    dsp::Noise noise_;
    Dip dip_;
    Glide time_, swing_, gain_, out_, dry_, wet_, fb_;
    double phase_ = 0.0, held_ = 0.0, next_ = 0.0, step_ = 0.0, back_ = 0.0, lag_ = 0.0;
};
} // namespace

void addWalnutBucket (Registry& r)
{
    EffectInfo i;
    i.id = "delay.walnut-bucket"; i.name = "Walnut Bucket";
    i.reference = "Moog MF-104M Analog Delay";
    i.note = "The ranges are published: drive from -7 to +28 dB, 40 to 400 ms with Short and 80 to 800 ms with Long, four chips of 2048 stages, six waves. That Short uses two of the chips, the filters, the curves and the depth of the oscillator are our own. "
             "The dial of Time shows the long range; Short halves it. The drive colours the dry sound as well, half of its loudness is taken back. Note and Noise are added.";
    i.params = {
        decibelParam ("drive", "Drive", -7.0, 28.0, 2.0), decibelParam ("output", "Output", -24.0, 12.0, 0.0), knobParam ("mix", "Mix", 2.0), timeParam ("time", "Time", 80.0, 800.0, 520.0), knobParam ("feedback", "Feedback", 5.0),
        choiceParam ("range", "Range", { "Short", "Long" }, 1), hertzParam ("rate", "LFO Rate", 0.05, 50.0, 0.6, 0.25, true), knobParam ("amount", "LFO Amount", 1.0), choiceParam ("wave", "Waveform", { "Sine", "Triangle", "Square", "Ramp Up", "Ramp Down", "Random" }, WalnutBucket::sine),
        noteParam(), percentParam ("noise", "Noise", 35.0),
    };
    addBlock<WalnutBucket> (r, i);
}
} // namespace mr::delay
