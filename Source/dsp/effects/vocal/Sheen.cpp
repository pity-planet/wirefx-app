// Adds second and third harmonics of the upper middle of a voice. Their amount
// follows the voice and not its level, and sibilants can be left out.
#include "VocalDsp.h"

namespace mr::vocal
{
namespace
{
class Sheen : public ParamBlock
{
public:
    enum Param { amount, frequency, texture, hissGuard, listen };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        mean_ = onePole (5.0, kFactor * fs);
        for (Ease* e : { &even_, &odd_, &guard_ }) e->prepare (fs, 12.0);
        pitch_.prepare (fs / kControlStep, 15.0);
        alone_.prepare (fs, 10.0);
        hiss_.prepare (fs);
        for (auto& s : side_) s.top.lowpass (fs, 11000.0, kButterworth);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        for (Ease* e : { &even_, &odd_, &guard_, &pitch_ }) e->snap();
        alone_.snap(); hiss_.reset(); twin_.reset(); tune();
        for (auto& s : side_) { s.band.reset(); s.top.reset(); s.clean.reset(); s.over.reset(); }
        power_ = 0.0; clock_ = 0;
        shown_.show (0.0);
    }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { side_[1] = side_[0]; hiss_.part(); });
        float* const io[2] { b.left, b.right };
        double hiss = 0.0;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (clock_ == 0 && pitch_.moving()) { pitch_.next(); tune(); }
            clock_ = (clock_ + 1) % kControlStep;
            alone_.tick();
            const double e = even_.next(), o = odd_.next();
            const double x[2] { io[0][i], io[1][i] };
            hiss = hiss_.process (x, sides);
            const double keep = 1.0 - guard_.next() * hiss;

            // Both sides share one measure of the level, so the picture stays. It
            // runs at the high rate too: its ripple would fold back otherwise.
            double wide[2][kFactor] {};
            for (int s = 0; s < sides; ++s)
            {
                Side& side = side_[(size_t) s];
                side.over.up (side.top.process (side.band.process (x[s])), wide[s]);
            }
            for (int k = 0; k < kFactor; ++k)
            {
                double p = 0.0;
                for (int s = 0; s < sides; ++s) p += wide[s][k] * wide[s][k];
                power_ += mean_ * (p / sides - power_);
                const double size = std::sqrt (2.0 * power_) + 1.0e-6, part = 1.0 / size;
                for (int s = 0; s < sides; ++s)
                {
                    // For a sine these are exactly its second and third harmonic.
                    const double u = std::clamp (wide[s][k] * part, -1.25, 1.25), uu = u * u;
                    wide[s][k] = size * (e * (2.0 * uu - 1.0) + o * (4.0 * uu - 3.0) * u);
                }
            }
            for (int s = 0; s < sides; ++s)
            {
                Side& side = side_[(size_t) s];
                const double n = keep * side.clean.process (side.over.down (wide[s]));
                io[s][i] = (float) (alone_[0] * x[s] + n);
            }
            if (sides == 1) io[1][i] = io[0][i];
        }
        shown_.show (hiss);
    }

    double tailSeconds() const noexcept override             { return 0.05; }
    int numReadouts() const noexcept override                 { return 1; }
    const char* readoutName (int) const noexcept override     { return "Hiss"; }
    float readout (int) const noexcept override               { return shown_.read(); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case frequency: pitch_.set (std::log (value (frequency))); break;
            case hissGuard: guard_.set (0.01 * value (hissGuard)); break;
            case listen:    alone_.set (isOn (listen) ? 1 : 0); break;
            default:
            {
                const double most = 0.5 * 0.01 * value (amount), angle = 0.25 * kPi * (1.0 + 0.01 * value (texture));
                const bool pure = std::abs (value (texture)) >= 100.0;    // cos (pi / 2) is not quite 0
                even_.set (pure && value (texture) > 0.0 ? 0.0 : most * std::cos (angle));
                odd_.set (pure && value (texture) < 0.0 ? 0.0 : most * std::sin (angle));
            }
        }
    }

private:
    static constexpr int kFactor = 2;

    // The core's resampler hands over one sample at a time. Two sides that share a
    // detector have to be up together, so its half-band filter is used directly.
    struct Double
    {
        dsp::HalfBand<12> a { 0.02 }, b { 0.02 };
        void reset() noexcept { a.reset(); b.reset(); }
        void up (double x, double* y) noexcept { a.up (x, y[0], y[1]); }
        double down (const double* y) noexcept { return b.down (y[0], y[1]); }
    };

    void tune() noexcept
    {
        const double hz = std::exp (pitch_.value());
        for (auto& s : side_) { s.band.highpass (fs_, hz, kButterworth); s.clean.highpass (fs_, hz, kButterworth); }
    }

    struct Side { dsp::Biquad band, top, clean; Double over; };
    double fs_ = 48000.0, mean_ = 1.0, power_ = 0.0;
    std::array<Side, 2> side_;
    HissDetector hiss_;
    Twin twin_;
    Ease even_, odd_, guard_, pitch_;                         // factors, 0..1, logarithm of the frequency
    Fade<2> alone_;
    int clock_ = 0;
    Readout shown_;
};
} // namespace

void addSheen (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.exciter";
    i.name = "Sheen";
    i.method = Method::utility;
    i.note = "Chords produce sum and difference tones as well as harmonics. For a bass set Frequency to 1.5 kHz.";
    i.params = {
        dial ("amount", "Amount", Unit::percent, 0.0f, 100.0f, 90.0f),
        dial ("frequency", "Frequency", Unit::hertz, 1500.0f, 8000.0f, 1700.0f, 0.6f),
        dial ("texture", "Texture", Unit::percent, -100.0f, 100.0f, 0.0f),
        dial ("hissGuard", "Hiss Guard", Unit::percent, 0.0f, 100.0f, 60.0f),
        switchParam ("listen", "Listen", false),
    };
    addBlock<Sheen> (r, i);
}
} // namespace mr::vocal
