// Narrows a stereo signal, swaps its sides and keeps the low end in the middle.
#include "UtilityDsp.h"

namespace mr::utility
{
namespace
{
class StereoDesk : public ParamBlock
{
public:
    enum Param { width, balance, level, swap, rightPolarity, lowMono, leftPolarity };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        side_.prepare (fs, 10.0); left_.prepare (fs, 10.0); right_.prepare (fs, 10.0);
        cross_.prepare (fs, 10.0); signL_.prepare (fs, 10.0); signR_.prepare (fs, 10.0); split_.prepare (fs, 10.0);
        pitch_.prepare (fs / kControlStep, 15.0);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        side_.snap(); left_.snap(); right_.snap(); pitch_.snap();
        cross_.snap(); signL_.snap(); signR_.snap(); split_.snap();
        high1_.reset(); high2_.reset(); turn_.reset();
        clock_ = 0;
        tune();
    }

    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (clock_ == 0 && pitch_.moving()) { pitch_.next(); tune(); }
            clock_ = (clock_ + 1) % kControlStep;

            const double x = cross_.next(), inL = b.left[i], inR = b.right[i];
            const double l = signL_.next() * (inL + x * (inR - inL));
            const double r = signR_.next() * (inR + x * (inL - inR));
            double m = 0.5 * (l + r), s = 0.5 * (l - r);

            // The filters run all the time, so they are settled when they are asked for.
            // The all-pass turns the centre by the same angle as the high-pass the sides.
            const double sHigh = high2_.process (high1_.process (s).high).high;
            const auto t = turn_.process (m);
            const double mTurned = t.low - t.band / kButterworth + t.high, on = split_.next();
            s += on * (sHigh - s);
            m += on * (mTurned - m);

            s *= side_.next();
            b.left[i] = (float) (left_.next() * (m + s));
            b.right[i] = (float) (right_.next() * (m - s));
        }
    }

    // The high-pass of the sides, until it has fallen by 60 dB.
    double tailSeconds() const noexcept override { return value (lowMono) >= kLowest ? 3.0 / value (lowMono) : 0.0; }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case width:         side_.set (0.01 * value (width)); break;
            case swap:          cross_.set (isOn (swap) ? 1.0 : 0.0); break;
            case leftPolarity:  signL_.set (isOn (leftPolarity) ? -1.0 : 1.0); break;
            case rightPolarity: signR_.set (isOn (rightPolarity) ? -1.0 : 1.0); break;
            case lowMono:
            {
                const double hz = value (lowMono);
                pitch_.set (std::log (std::max (hz, kLowest)));
                split_.set (hz >= kLowest ? 1.0 : 0.0);
                break;
            }
            default:
            {
                const double x = 0.01 * value (balance), k = dsp::dbToGain (value (level));
                left_.set (k * (x > 0.0 ? 1.0 - x : 1.0));
                right_.set (k * (x < 0.0 ? 1.0 + x : 1.0));
            }
        }
    }

private:
    static constexpr double kLowest = 40.0; // Hz; the dial's travel below that means "off"

    void tune() noexcept { const double hz = std::exp (pitch_.value()); for (auto* f : { &high1_, &high2_, &turn_ }) f->set (fs_, hz, kButterworth); }

    double fs_ = 48000.0;
    Glide side_, left_, right_, pitch_;
    Line cross_, signL_, signR_, split_;
    dsp::Svf high1_, high2_, turn_;
    int clock_ = 0;
};
} // namespace

void addStereoDesk (Registry& r)
{
    EffectInfo i;
    i.id = "utility.width";
    i.name = "Stereo Desk";
    i.reference = "Line 6 HX Stereo Width";
    i.method = Method::utility;
    i.note = "Low Mono takes the difference between the sides away below its frequency; it is off below 40 Hz. "
             "Low Mono and the left polarity switch are additions to the original's controls.";
    i.params = {
        dial ("width", "Width", Unit::percent, 0.0f, 100.0f, 100.0f),
        dial ("balance", "Balance", Unit::percent, -100.0f, 100.0f, 0.0f),
        dial ("level", "Level", Unit::decibel, -60.0f, 12.0f, 0.0f),
        choiceParam ("swap", "Swap L/R", { "Off", "On" }, 0),
        choiceParam ("rightPolarity", "Right Polarity", { "Normal", "Inverted" }, 0),
        dial ("lowMono", "Low Mono", Unit::hertz, 30.0f, 400.0f, 30.0f, 0.5f),
        choiceParam ("leftPolarity", "Left Polarity", { "Normal", "Inverted" }, 0),
    };
    addBlock<StereoDesk> (r, i);
}
} // namespace mr::utility
