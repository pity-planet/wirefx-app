// A number of repeats spread as evenly as possible over a cycle of steps.
#include "TapWork.h"

namespace mr::delay
{
namespace
{
class EvenSpread : public EchoBlock
{
public:
    enum Param { time, feedback, mix, steps, fill, rotate, lowcut, highcut, note, spread, level };
    static constexpr int kMost = 16;
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note) * choice (steps), share (feedback)); }

private:
    struct Channel
    {
        Line line;
        FadeTap loop;
        std::array<FadeTap, kMost> tap;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
    };
    // Step `i` of the cycle sounds when the count, moved on by `fill` per step, has just wrapped.
    static bool sounds (int i, int steps, int fill, int rotate) noexcept
    {
        const int k = ((i - rotate) % steps + steps) % steps;
        return (k * fill) % steps < fill;
    }

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            c.line.prepare ((double) kMost * fs); c.loop.prepare (fs); c.low.prepare (fs); c.high.prepare (fs);
            for (auto& t : c.tap) t.prepare (fs);
        }
        for (auto& s : seat_) s.prepare (fs);
        fb_.prepare (fs, 10.0); balance_.prepare (fs);
    }
    void clear() noexcept override { for (auto& c : ch_) { c.line.clear(); c.low.clear(); c.high.clear(); } }
    void update (bool now) noexcept override
    {
        const double samples = 0.001 * timeMs (time, note) * sampleRate();
        const int all = choice (steps), filled = choice (fill), turn = choice (rotate), sounding = std::min (all, filled);
        int side = 0;
        for (int i = 0; i < kMost; ++i)
        {
            const auto n = (size_t) i;
            const bool heard = i < all && sounds (i, all, filled, turn);
            for (auto& c : ch_) c.tap[n].to ((i + 1) * samples - 1.0, now);
            seat_[n].set (heard ? evenPower (sounding) : 0.0, heard ? (side++ % 2 == 0 ? -1.0 : 1.0) * share (spread) : 0.0, now);
        }
        for (auto& c : ch_)
        {
            c.loop.to (all * samples - 1.0, now);
            c.low.set (value (lowcut), ! atMin (lowcut), now); c.high.set (value (highcut), ! atMax (highcut), now);
        }
        fb_.to (share (feedback), now); balance_.set (share (mix), value (level), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next();
            balance_.next();
            double w[2] {};
            for (size_t k = 0; k < kMost; ++k)
            {
                seat_[k].next();
                if (! seat_[k].silent()) seat_[k].add (ch_[0].tap[k].read (ch_[0].line), ch_[1].tap[k].read (ch_[1].line), w[0], w[1]);
            }
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                q.line.write (x + loopLimit (fb * q.loop.read (q.line)));  // the cycle comes back as it was; the cuts shape what is heard
                x = (float) (balance_.dry.value() * x + balance_.wet.value() * q.high.process (q.low.process (w[c])));
            }
        }
    }

    std::array<Channel, 2> ch_;
    std::array<Seat, kMost> seat_;
    Glide fb_;
    Balance balance_;
};
} // namespace

void addEvenSpread (Registry& r)
{
    EffectInfo i;
    i.id = "delay.euclid"; i.name = "Even Spread";
    i.reference = "Line 6 HX Euclidean Delay";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Time is one step. All fills are equally loud, and together as loud as one.";
    i.params = {
        timeParam ("time", "Time", 20.0, 1000.0, 125.0), feedbackParam (35.0), mixParam (42.0),
        { "steps", "Steps", Unit::none, 1.0f, 16.0f, 8.0f }, { "fill", "Fill", Unit::none, 1.0f, 16.0f, 3.0f }, { "rotate", "Rotate", Unit::none, 0.0f, 15.0f, 0.0f },
        hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35), highCutParam(), noteParam(), percentParam ("spread", "Spread", 75.0), levelParam(),
    };
    addBlock<EvenSpread> (r, i);
}
} // namespace mr::delay
