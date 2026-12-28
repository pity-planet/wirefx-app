// De-esser. It looks at the share of the highs in the whole sound and not at a
// level, so a whisper and a shout are treated alike.
#include "VocalDsp.h"

namespace mr::vocal
{
namespace
{
class SibilanceTamer : public ParamBlock
{
public:
    enum Param { amount, threshold, frequency, mode, listen, release };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        mean_ = onePole (2.0, fs); rise_ = onePole (sibilance::rise, fs);
        pitch_.prepare (fs / kControlStep, 15.0);
        wide_.prepare (fs, 10.0); heard_.prepare (fs, 10.0);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        pitch_.snap(); wide_.snap(); heard_.snap(); twin_.reset();
        tune();
        for (auto& s : side_) { s.high.reset(); s.shelf = {}; }
        highs_ = all_ = reduction_ = 0.0; clock_ = 0;
        shownReduction_.show (0.0); shownShare_.show (-60.0);
    }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { side_[1] = side_[0]; });
        float* const io[2] { b.left, b.right };
        const double most = value (amount), start = value (threshold);
        double share = 0.0;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (clock_ == 0 && pitch_.moving()) { pitch_.next(); tune(); }
            clock_ = (clock_ + 1) % kControlStep;
            wide_.tick(); heard_.tick();

            double h[2] {}, p = 0.0, q = 0.0;
            for (int s = 0; s < sides; ++s)
            {
                const double x = io[s][i];
                h[s] = side_[(size_t) s].high.process (x);
                p += h[s] * h[s]; q += x * x;
            }
            highs_ += mean_ * (p / sides - highs_);
            all_ += mean_ * (q / sides - all_);
            share = 10.0 * std::log10 ((highs_ + 1.0e-12) / (all_ + 1.0e-12));

            const double wanted = all_ > sibilance::quiet ? std::clamp (share - start, 0.0, most) : 0.0;
            reduction_ += (wanted > reduction_ ? rise_ : fall_) * (wanted - reduction_);
            if (wanted == 0.0 && reduction_ < 1.0e-6) reduction_ = 0.0;
            const double a = reduction_ > 0.0 ? gainOf (-0.5 * reduction_) : 1.0, g = corner_ * std::sqrt (a); // a = 10^(-dB / 40)

            for (int s = 0; s < sides; ++s)
            {
                const double x = io[s][i], split = side_[(size_t) s].shelf.process (x, a, g);
                const double y = wide_[0] * split + wide_[1] * a * a * x;
                io[s][i] = (float) (heard_[0] * y + heard_[1] * h[s] + heard_[2] * (x - y));
            }
            if (sides == 1) io[1][i] = io[0][i];
        }
        shownReduction_.show (reduction_); shownShare_.show (share);
    }

    int numReadouts() const noexcept override                 { return 2; }
    const char* readoutName (int i) const noexcept override   { return i == 0 ? "Reduction, dB" : "Share of the highs, dB"; }
    float readout (int i) const noexcept override             { return i == 0 ? shownReduction_.read() : shownShare_.read(); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case frequency: pitch_.set (std::log (value (frequency))); break;
            case mode:      wide_.set (choice (mode)); break;
            case listen:    heard_.set (choice (listen)); break;
            case release:   fall_ = onePole (value (release), fs_); break;
            default:        break;                            // read in process(), smoothed by the reduction
        }
    }

private:
    void tune() noexcept
    {
        const double hz = std::exp (pitch_.value());
        for (auto& s : side_) s.high.highpass (fs_, hz, kButterworth);
        corner_ = std::tan (kPi * sibilance::cornerRatio * hz / fs_);
    }

    struct Side { dsp::Biquad high; SoftShelf shelf; };
    double fs_ = 48000.0;
    std::array<Side, 2> side_;
    Twin twin_;
    Ease pitch_;                                              // logarithm of the frequency
    Fade<2> wide_;
    Fade<3> heard_;
    double corner_ = 0.3, mean_ = 1.0, rise_ = 1.0, fall_ = 1.0;
    double highs_ = 0.0, all_ = 0.0, reduction_ = 0.0;
    int clock_ = 0;
    Readout shownReduction_, shownShare_;
};
} // namespace

void addSibilanceTamer (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.de-esser";
    i.name = "Sibilance Tamer";
    i.method = Method::utility;
    i.note = "Nothing is delayed, so the first 2 to 3 ms of a sibilant pass. A cymbal in the microphone counts as a sibilant. "
             "Threshold is the share of the highs in the whole signal, not a level.";
    i.params = {
        dial ("amount", "Amount", Unit::decibel, 0.0f, 24.0f, 8.0f),
        dial ("threshold", "Threshold", Unit::decibel, -40.0f, 0.0f, -12.0f),
        dial ("frequency", "Frequency", Unit::hertz, 2000.0f, 12000.0f, 5500.0f, 0.5f),
        choiceParam ("mode", "Mode", { "Split", "Wide" }, 0),
        choiceParam ("listen", "Listen", { "Off", "Detector", "Removed" }, 0),
        dial ("release", "Release", Unit::milliseconds, 5.0f, 200.0f, 25.0f, 0.5f),
    };
    addBlock<SibilanceTamer> (r, i);
}
} // namespace mr::vocal
