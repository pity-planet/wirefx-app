// Pitch shifter in the loop of a delay: each repeat is one interval away from the last. With
// Width the left side climbs a few cents less and the right side a few more, so the higher the
// repeats get, the further they stand apart.
#include "Fit.h"

namespace mr::delay
{
namespace
{
class Staircase : public EchoBlock
{
public:
    enum Param { time, feedback, mix, interval, cents, lowcut, highcut, note, scale, level, width };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (std::max (0.001 * timeMs (time, note), 0.025), share (feedback)); }

private:
    struct Channel
    {
        Line line;
        std::array<FadeTap, 2> tap;                    // one for each of the two shifters
        FitShifter shifter;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
    };
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_) { c.line.prepare (4.0 * fs); for (auto& t : c.tap) t.prepare (fs); c.shifter.prepare (fs, 12.5); c.low.prepare (fs); c.high.prepare (fs); }
        fb_.prepare (fs, 10.0); balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.line.clear(); c.shifter.clear(); c.low.clear(); c.high.clear(); }
    }
    void update (bool now) noexcept override
    {
        for (int c = 0; c < 2; ++c)
        {
            auto& q = ch_[(size_t) c];
            const double samples = 0.001 * timeMs (time, note) * sampleRate() * (c == 0 ? 1.0 : share (scale));
            q.shifter.fit (samples - 1.0 - Line::kNearest, now);
            for (size_t k = 0; k < 2; ++k) q.tap[k].to (std::max (samples - 1.0 - q.shifter.latency (k), (double) Line::kNearest), now);
            q.shifter.set (value (interval) + 0.01 * value (cents) + (c == 0 ? -0.08 : 0.08) * share (width), now);
            q.low.set (value (lowcut), ! atMin (lowcut), now);
            q.high.set (value (highcut), ! atMax (highcut), now);
        }
        fb_.to (share (feedback), now);
        balance_.set (share (mix), value (level), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next();
            balance_.next();
            double heard[2] {};
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double w = q.high.process (q.low.process (q.shifter.process (q.tap[0].read (q.line), q.tap[1].read (q.line))));
                q.line.write (x + loopLimit (fb * w));
                heard[c] = balance_.wet.value() * w;
            }
            l[i] = (float) (balance_.dry.value() * l[i] + heard[0]); r[i] = (float) (balance_.dry.value() * r[i] + heard[1]);
        }
    }

    std::array<Channel, 2> ch_;
    Glide fb_;
    Balance balance_;
};
} // namespace

void addStaircase (Registry& r)
{
    EffectInfo i;
    i.id = "delay.stair"; i.name = "Staircase";
    i.reference = "Line 6 HX Pitch Echo";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The first repeat is shifted too. Grains are 40 ms long, below 49 ms of Time 10 ms; closer than 23 ms the repeats do not come.";
    i.params = {
        timeParam ("time", "Time", 20.0, 4000.0, 350.0), feedbackParam (50.0), mixParam (38.0), { "interval", "Interval", Unit::semitones, -12.0f, 12.0f, 7.0f, 1.0f, {} },
        { "cents", "Cents", Unit::cents, -50.0f, 50.0f, 0.0f, 1.0f, {} }, hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 60.0, 0.35), highCutParam (9000.0), noteParam(), scaleParam(), levelParam(),
        widthParam(),
    };
    addBlock<Staircase> (r, i);
}
} // namespace mr::delay
