// Position between left and right, held by hand or moved by a pedal.
#include "UtilityDsp.h"

namespace mr::utility
{
namespace
{
class Placement : public ParamBlock
{
public:
    enum Param { pan, level, mode, law };
    enum Mode { balance, stereo, mono };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        for (auto& g : g_) g.prepare (fs, 10.0);
        updateAll(); reset();
    }
    void reset() noexcept override { for (auto& g : g_) g.snap(); }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double l = b.left[i], r = b.right[i];
            const double ll = g_[0].next(), lr = g_[1].next(), rl = g_[2].next(), rr = g_[3].next();
            b.left[i] = (float) (ll * l + lr * r);
            b.right[i] = (float) (rl * l + rr * r);
        }
    }

protected:
    void update (int) noexcept override
    {
        const double x = 0.01 * value (pan), a = std::abs (x), k = dsp::dbToGain (value (level));
        double ll = 1.0, lr = 0.0, rl = 0.0, rr = 1.0;  // left out from left in, left out from right in, ...
        switch (choice (mode))
        {
            case balance:
                (x > 0.0 ? ll : rr) = 1.0 - a;
                break;
            case stereo: // the far side is folded into the near one
                (x > 0.0 ? ll : rr) = std::cos (0.5 * kPi * a);
                (x > 0.0 ? rl : lr) = std::sin (0.5 * kPi * a);
                break;
            default:
            {
                // Constant power, constant sum, and the geometric mean of both. Unity in the centre.
                const double t = 0.25 * kPi * (x + 1.0), root2 = std::sqrt (2.0);
                double left = root2 * std::cos (t), right = root2 * std::sin (t);
                if (choice (law) == 2)      { left = 1.0 - x; right = 1.0 + x; }
                else if (choice (law) == 1) { left = std::sqrt (std::max (0.0, left * (1.0 - x))); right = std::sqrt (std::max (0.0, right * (1.0 + x))); }
                ll = lr = 0.5 * left;
                rl = rr = 0.5 * right;
            }
        }
        g_[0].set (k * ll); g_[1].set (k * lr); g_[2].set (k * rl); g_[3].set (k * rr);
    }

private:
    std::array<Glide, 4> g_;
};
} // namespace

void addPlacement (Registry& r)
{
    EffectInfo i;
    i.id = "utility.pan";
    i.name = "Placement";
    i.method = Method::utility;
    i.note = "Balance only turns the far side down, Stereo folds it into the near side, Mono sums both sides first. Law works with Mono.";
    i.params = {
        dial ("pan", "Pan", Unit::percent, -100.0f, 100.0f, 0.0f),
        dial ("level", "Level", Unit::decibel, -60.0f, 12.0f, 0.0f),
        choiceParam ("mode", "Stereo In", { "Balance", "Stereo", "Mono" }, 0),
        choiceParam ("law", "Law", { "-3 dB", "-4.5 dB", "-6 dB" }, 0),
    };
    addBlock<Placement> (r, i);
}
} // namespace mr::utility
