// Plays each stretch of the input backwards. With Auto Trigger the stretches begin at
// the notes: the turned note reaches its attack one Time after the attack that was played.
// While a stretch runs backwards it travels from one side to the other, and the next one returns.
#include "Backward.h"
#include "Stage.h"
#include "Swell.h"

namespace mr::delay
{
namespace
{
class Rewind : public EchoBlock
{
public:
    enum Param { time, feedback, mix, autotrig, modrate, moddepth, highcut, ducksens, duckpre, duckpost, mode, note, lowcut, spread, level, width };
    static constexpr double kLongest = 5.0, kDepth = 0.004; // seconds
    using EchoBlock::EchoBlock;

    // A sound at the start of a stretch comes back two stretches later.
    double tailSeconds() const noexcept override { return loopTail (2.0 * stretch(), share (feedback)); }

private:
    struct Channel
    {
        Line line;
        Intake intake;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
    };
    double stretch() const noexcept { return 0.001 * timeMs (time, note) * (on (autotrig) ? 0.5 : 1.0); }

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_) { c.line.prepare (Backward::reach (kLongest * fs, fs) + 2.0 * kDepth * fs + 0.004 * fs); c.intake.prepare (fs); c.low.prepare (fs); c.high.prepare (fs); }
        back_.prepare (fs); onset_.prepare (fs); onset_.set (-42.0);
        travel_.prepare (fs, 15.0); ease_ = 1.0 - std::exp (-1.0 / (0.006 * fs)); fb_.prepare (fs, 10.0); mono_.prepare (fs, 10.0); turn_.prepare (fs, 15.0);
        balance_.prepare (fs); sweep_.prepare (fs); duck_.prepare (fs);
    }
    void clear() noexcept override
    {
        gone_ = 0.0; place_ = 0.0; bound_ = 1.0;
        for (auto& c : ch_) { c.line.clear(); c.intake.clear(); c.low.clear(); c.high.clear(); }
        back_.clear(); onset_.clear(); sweep_.clear(); duck_.reset();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        back_.length (stretch() * fs); back_.loop (share (feedback));
        for (auto& c : ch_) { c.low.set (value (lowcut), ! atMin (lowcut), now); c.high.set (value (highcut), ! atMax (highcut), now); }
        fb_.to (share (feedback), now);
        mono_.to (choice (mode) == 0 ? 1.0 : 0.0, now);
        turn_.to (0.5 * share (spread), now);
        balance_.set (share (mix), value (level), now);
        travel_.to (0.9 * share (width), now); pace_ = 1.0 / std::max (64.0, stretch() * fs);
        sweep_.set (value (modrate), share (moddepth) * kDepth * fs, now);
        // For a gain in front of the line the newest 3 ms are not ready yet: the stretches leave them out.
        const int wait = share (duckpre) > 0.0 ? (int) (0.003 * fs) : 0;
        back_.hold (wait);
        for (auto& c : ch_) c.intake.nearest (wait > 0 ? wait + Line::kNearest + 2 : 0, now);
        duck_.set (share (ducksens), share (duckpre), share (duckpost), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const bool follow = on (autotrig);
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), mono = mono_.next(), turn = turn_.next();
            balance_.next(); sweep_.next();
            duck_.step (l[i], r[i]);
            const double pre = duck_.pre(), wet = balance_.wet.value() * duck_.post(), middle = 0.5 * ((double) l[i] + r[i]);
            const bool attack = onset_.step (std::max (std::abs (l[i]), std::abs (r[i])));
            if (back_.step (ch_[0].line, ch_[1].line, attack && follow)) { gone_ = 0.0; bound_ = -bound_; }
            gone_ = std::min (1.0, gone_ + pace_);
            place_ += ease_ * (bound_ * std::cos (kPi * gone_) - place_);
            double heard[2] {};
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double w = q.high.process (q.low.process (back_.read (q.line, sweep_.depth() + sweep_.sine (c == 0 ? 0.0 : turn))));
                q.intake.write (q.line, x + mono * (middle - x), pre, loopLimit (fb * w));
                heard[c] = wet * w;
            }
            const double off = 0.5 * travel_.next() * place_ * (heard[0] + heard[1]);
            heard[0] += off; heard[1] -= off;
            l[i] = (float) (balance_.dry.value() * l[i] + heard[0]); r[i] = (float) (balance_.dry.value() * r[i] + heard[1]);
        }
    }

    std::array<Channel, 2> ch_;
    Backward back_;
    Onset onset_;
    Glide fb_, mono_, turn_, travel_;
    double pace_ = 0.0, gone_ = 0.0, place_ = 0.0, bound_ = 1.0, ease_ = 0.01;
    Balance balance_;
    Sweep sweep_;
    SoftDucker duck_;
};
} // namespace

void addRewind (Registry& r)
{
    EffectInfo i;
    i.id = "delay.rewind"; i.name = "Rewind";
    i.reference = "BOSS GX / GT Reverse; Line 6 HX Reverse Delay";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Neighbouring stretches overlap by 12 % and are joined where their waves meet. With Auto Trigger a stretch is half of Time, so that the attack of the turned note falls one Time after the played one.";
    i.params = {
        timeParam ("time", "Time", 60.0, 5000.0, 600.0), feedbackParam (38.0), mixParam (42.0), switchParam ("autotrig", "Auto Trigger", false),
        hertzParam ("modrate", "Mod Speed", 0.1, 8.0, 0.7, 0.4, true), modDepthParam (0.0), highCutParam(), duckSensParam(), duckPreParam(), duckPostParam(),
        choiceParam ("mode", "Mode", { "Mono", "Stereo" }, 1), noteParam(), hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35),
        percentParam ("spread", "Modulation Spread", 0.0), levelParam(),
        widthParam (80.0),
    };
    addBlock<Rewind> (r, i);
}
} // namespace mr::delay
