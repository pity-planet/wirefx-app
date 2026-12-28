// Delay, phase and polarity for one branch of a parallel path.
#include "UtilityDsp.h"

namespace mr::utility
{
namespace
{
class PathAlign : public ParamBlock
{
public:
    enum Param { delay, phase, polarity, side };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        for (auto& c : channels_) { c.line.prepare ((int) (0.030 * fs) + 4); c.on.prepare (fs, 10.0); }
        turn_.prepare (fs, 10.0); sign_.prepare (fs, 10.0); change_.prepare (fs, 20.0);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        for (auto& c : channels_) { c.line.reset(); c.in = c.out = 0.0; c.on.snap(); }
        turn_.snap(); sign_.snap();
        from_ = to_ = wanted_;
        change_.snap (1.0);
    }

    void process (Block& b) noexcept override
    {
        float* const out[2] { b.left, b.right };
        for (int i = 0; i < b.numSamples; ++i)
        {
            // From the old tap to the new one. A change that comes in between waits.
            if (! change_.moving() && to_ != wanted_) { from_ = to_; to_ = wanted_; change_.snap (0.0); change_.set (1.0); }
            const double x = change_.next(), a = turn_.next(), sign = sign_.next();
            const bool plain = ! turn_.moving() && std::abs (a) == 1.0;
            for (size_t c = 0; c < 2; ++c)
            {
                Channel& ch = channels_[c];
                const double in = out[c][i];
                ch.line.push (in);
                double y = ch.line.tap (to_);
                if (x < 1.0) y += (1.0 - x) * (ch.line.tap (from_) - y);

                // First-order all-pass. At both ends of the dial its pole reaches the unit
                // circle, where a rounding error would ring for ever: there it is just a sign.
                const double turned = plain ? a * y : a * (y - ch.out) + ch.in;
                ch.in = y;
                ch.out = turned;
                out[c][i] = (float) (in + ch.on.next() * (sign * turned - in));
            }
        }
    }

    // Not reported as latency: the engine would take the delay out again. Close to 180
    // degrees the all-pass rings on for up to a second.
    double tailSeconds() const noexcept override
    {
        const double pole = std::abs (turn_.target());
        return 0.001 * value (delay) + (pole > 0.0 && pole < 1.0 ? 6.91 / (-std::log (pole) * fs_) : 0.0);
    }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case delay: wanted_ = (int) std::lround (0.001 * value (delay) * fs_); break;
            case phase:
            {
                // The coefficient that gives exactly this lag at 500 Hz. It runs from 1
                // (0 degrees, the input itself) to -1 (180 degrees, the input inverted).
                const double p = 0.5 * kPi * value (phase) / 180.0, ref = std::tan (kPi * 500.0 / fs_);
                turn_.set (atMin (phase) ? 1.0 : (atMax (phase) ? -1.0 : (ref * std::cos (p) - std::sin (p)) / (ref * std::cos (p) + std::sin (p))));
                break;
            }
            case polarity: sign_.set (isOn (polarity) ? -1.0 : 1.0); break;
            default:
                channels_[0].on.set (choice (side) != 2 ? 1.0 : 0.0);
                channels_[1].on.set (choice (side) != 1 ? 1.0 : 0.0);
        }
    }

private:
    struct Channel { dsp::DelayLine line; double in = 0.0, out = 0.0; Line on; };

    double fs_ = 48000.0;
    std::array<Channel, 2> channels_;
    Glide turn_;
    Line sign_, change_;
    int from_ = 0, to_ = 0, wanted_ = 0;
};
} // namespace

void addPathAlign (Registry& r)
{
    EffectInfo i;
    i.id = "utility.align";
    i.name = "Path Align";
    i.method = Method::utility;
    i.note = "Phase reads the lag at 500 Hz. The delay is deliberate and not reported as latency, so the engine does not take it out again.";
    i.params = {
        dial ("delay", "Delay", Unit::milliseconds, 0.0f, 30.0f, 0.0f, 0.6f),
        dial ("phase", "Phase", Unit::degrees, 0.0f, 180.0f, 0.0f),
        choiceParam ("polarity", "Polarity", { "Normal", "Inverted" }, 0),
        choiceParam ("side", "Side", { "Both", "Left", "Right" }, 0),
    };
    addBlock<PathAlign> (r, i);
}
} // namespace mr::utility
