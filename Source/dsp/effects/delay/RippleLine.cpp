// Echo with an ensemble in its loop: a still tap on a long line, two cuts, and behind them a
// short line with three moving voices. One voice goes round again, so every repeat has been
// bent once more than the last; all three are heard, spread between the speakers.
#include "Stage.h"

namespace mr::delay
{
namespace
{
class RippleLine : public EchoBlock
{
public:
    enum Param { time, feedback, mix, highcut, lowcut, modrate, moddepth, note, level, width };
    static constexpr double kDepth = 0.006;         // seconds at 100 %
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Side
    {
        Line line, pool;
        FadeTap tap;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
        dsp::Lfo wander;
    };
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& s : side_) { s.line.prepare (2.0 * fs); s.pool.prepare (2.2 * kDepth * fs + 64.0); s.tap.prepare (fs); s.low.prepare (fs); s.high.prepare (fs); s.wander.prepare (fs); s.wander.setShape (dsp::Lfo::Shape::drift); }
        for (auto* g : { &fb_, &wide_ }) g->prepare (fs, 15.0);
        balance_.prepare (fs); sweep_.prepare (fs); home_.prepare (fs, 30.0);
    }
    void clear() noexcept override
    {
        for (size_t c = 0; c < 2; ++c) { auto& s = side_[c]; s.line.clear(); s.pool.clear(); s.low.clear(); s.high.clear(); s.wander.reset (0.5 * (double) c); }
        sweep_.clear();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), all = 0.001 * timeMs (time, note) * fs, least = Line::kNearest + 1.0;
        // The voices stand around a place that is taken off the long line, so the beat stays where the dial says.
        const double depth = std::min (share (moddepth) * kDepth * fs, 0.9 * std::max (0.0, all - 2.0 * least - 1.0)), home = std::min (std::ceil (least + depth), std::max (least, all - least - 1.0));
        home_.to (home, now);
        for (auto& s : side_)
        {
            s.tap.to (std::max (all - 1.0 - home, (double) Line::kNearest), now);
            s.low.set (value (lowcut), ! atMin (lowcut), now); s.high.set (value (highcut), ! atMax (highcut), now);
            s.wander.setRate (0.9 * value (modrate));
        }
        fb_.to (share (feedback), now); wide_.to (share (width), now);
        balance_.set (share (mix), value (level), now);
        sweep_.set (value (modrate), depth, now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), wide = wide_.next(), home = home_.next();
            balance_.next(); sweep_.next();
            double main[2], more[2];
            for (size_t c = 0; c < 2; ++c)
            {
                auto& s = side_[c];
                s.pool.write (s.high.process (s.low.process (s.tap.read (s.line))));
                const double off = c == 0 ? 0.0 : 0.5, loose = 0.3 * sweep_.depth() * s.wander.next();
                main[c] = s.pool.read (home + 0.7 * sweep_.sine (off) + loose);
                more[c] = s.pool.read (home + 0.7 * sweep_.sine (off + 0.33) - loose);
                s.line.write ((c == 0 ? l[i] : r[i]) + loopLimit (fb * main[c]));
            }
            // The second voices change sides as the width grows.
            const double a = 0.90 * main[0] + 0.45 * more[0], b = 0.90 * main[1] + 0.45 * more[1], m = 0.5 * (a + b), d = (0.35 + 1.25 * wide) * 0.5 * (a - b), e = 0.45 * wide * (more[0] - main[1]);
            l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * (m + d + e));
            r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * (m - d - e));
        }
    }

    std::array<Side, 2> side_;
    Glide fb_, wide_, home_;
    Balance balance_;
    Sweep sweep_;
};
} // namespace

void addRippleLine (Registry& r)
{
    EffectInfo i;
    i.id = "delay.ripple"; i.name = "Ripple Line";
    i.reference = "Darkglass Anagram Modulation Delay";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The modulation is an ensemble of three voices inside the loop; the order of the filters (second) and the depth (6 ms at 100 %) are our choice.";
    i.params = {
        timeParam ("time", "Time", 10.0, 2000.0, 680.0), feedbackParam (45.0), mixParam (45.0),
        hertzParam ("highcut", "High Cut", 200.0, 20000.0, 3981.0, 0.3), hertzParam ("lowcut", "Low Cut", 20.0, 2000.0, 91.0, 0.3),
        hertzParam ("modrate", "Mod Rate", 0.2, 2.0, 0.794, 0.5, true), modDepthParam (50.0), noteParam(), levelParam(),
        widthParam (30.0),
    };
    addBlock<RippleLine> (r, i);
}
} // namespace mr::delay
