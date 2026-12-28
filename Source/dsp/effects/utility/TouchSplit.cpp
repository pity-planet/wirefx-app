// One half of a split by picking strength. A second block with the same settings
// and the other choice of Pass, at the start of the other branch, is the rest.
#include "UtilityDsp.h"

namespace mr::utility
{
namespace
{
class TouchLane : public ParamBlock
{
public:
    enum Param { threshold, attack, decay, pass };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        hold_ = (int) std::lround (0.020 * fs);
        fall_ = std::exp (-1.0 / (0.030 * fs));
        half_.prepare (fs, 10.0);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        peak_ = place_ = 0.0; held_ = 0; loud_ = false;
        half_.snap();
        shown_.store (0.0f, std::memory_order_relaxed);
    }

    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double l = b.left[i], r = b.right[i], v = std::max (std::abs (l), std::abs (r));
            if (v >= peak_)     { peak_ = v; held_ = hold_; }
            else if (held_ > 0) --held_;
            else                peak_ = peak_ > 1.0e-9 ? peak_ * fall_ : 0.0;

            loud_ = loud_ ? peak_ > open_ : peak_ > close_;
            place_ = loud_ ? std::min (1.0, place_ + up_) : std::max (0.0, place_ - down_);

            // `h` is 1 for the loud half, 0 for the soft one.
            const double h = half_.next(), g = h * place_ + (1.0 - h) * (1.0 - place_);
            b.left[i] = (float) (g * l);
            b.right[i] = (float) (g * r);
        }
        shown_.store ((float) (100.0 * place_), std::memory_order_relaxed);
    }

    int numReadouts() const noexcept override              { return 1; }
    const char* readoutName (int) const noexcept override  { return "Loud side %"; }
    float readout (int) const noexcept override            { return shown_.load (std::memory_order_relaxed); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case threshold: close_ = dsp::dbToGain (value (threshold)); open_ = dsp::dbToGain (value (threshold) - 3.0); break;
            case attack:    up_ = 1000.0 / (value (attack) * fs_); break;
            case decay:     down_ = 1000.0 / (value (decay) * fs_); break;
            default:        half_.set (isOn (pass) ? 0.0 : 1.0);
        }
    }

private:
    double fs_ = 48000.0, fall_ = 0.999, close_ = 1.0, open_ = 1.0, up_ = 1.0, down_ = 1.0;
    int hold_ = 960, held_ = 0;
    double peak_ = 0.0, place_ = 0.0;       // place: 0 all soft, 1 all loud
    bool loud_ = false;
    Line half_;
    std::atomic<float> shown_ { 0.0f };
};
} // namespace

void addTouchLane (Registry& r)
{
    EffectInfo i;
    i.id = "utility.touch-split";
    i.name = "Touch Lane";
    i.reference = "Line 6 HX Split Dynamic; BOSS GX-100 / GT-1000 DIVIDER dynamic";
    i.method = Method::behavioural;
    i.note = "Lets only loud or only soft playing through. Put one into each branch with equal settings and opposite Pass: together they give the input. "
             "Follows the published controls of a level-dependent split; the ranges, the 3 dB of hysteresis and the detector's times are our own.";
    i.params = {
        dial ("threshold", "Threshold", Unit::decibel, -60.0f, 0.0f, -30.0f),
        dial ("attack", "Attack", Unit::milliseconds, 1.0f, 1000.0f, 50.0f, 0.4f),
        dial ("decay", "Decay", Unit::milliseconds, 1.0f, 2000.0f, 200.0f, 0.4f),
        choiceParam ("pass", "Pass", { "Loud", "Soft" }, 0),
    };
    addBlock<TouchLane> (r, i);
}
} // namespace mr::utility
