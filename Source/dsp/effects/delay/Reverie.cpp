// While held, an echo opens into a soft cloud that hardly ends and keeps the harmony.
// Released, it ebbs away. The loop: line, two diffusers, an octave above from a shifter.
#include "Pitch.h"
#include "Space.h"
#include "Stage.h"

namespace mr::delay
{
namespace
{
class Reverie : public EchoBlock
{
public:
    enum Param { time, effect, trigger, highcut, direct, note, octave, drift, modrate, moddepth, ducksens, duckpre, duckpost };
    static constexpr double kHeld = 0.98, kEbb = 0.4;              // loop gain
    static constexpr double kFirst = 0.0067, kSecond = 0.0113;     // seconds, the diffusers
    static constexpr double kDepth = 0.004, kDrift = 0.006;
    static constexpr double kTop = 0.38;                           // peaks of the cloud, -8.4 dBFS
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return on (trigger) ? kLongestTail : loopTail (0.001 * timeMs (time, note), kEbb); }

private:
    struct Channel
    {
        Line line;
        Intake intake;
        FadeTap tap;
        Smear first, second;
        Shifter shifter;
        Cut high { Cut::Kind::high };
    };
    // Behind the slow hand, for what is too fast for it: nothing below -8 dBFS is touched, nothing passes -6 dBFS.
    static double ceiling (double x) noexcept
    {
        constexpr double top = 0.5011872, knee = 0.4;
        const double a = std::abs (x);
        return a <= knee ? x : std::copysign (knee + (top - knee) * std::tanh ((a - knee) / (top - knee)), x);
    }
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            c.line.prepare ((2.0 + kDepth + 2.0 * kDrift) * fs); c.intake.prepare (fs); c.tap.prepare (fs);
            c.first.prepare (std::round (kFirst * fs), 0.6); c.second.prepare (std::round (kSecond * fs), 0.6);
            c.shifter.prepare (fs, 55.0); c.shifter.set (12.0); c.high.prepare (fs);
        }
        passes_ = std::round (kFirst * fs) + std::round (kSecond * fs);
        loop_.prepare (fs, 65.0);                                  // within 5 % after 200 ms
        open_.prepare (fs, 20.0); glow_.prepare (fs, 65.0);
        for (auto* g : { &wet_, &dry_ }) g->prepare (fs, 10.0);
        sweep_.prepare (fs); sway_.prepare (fs); duck_.prepare (fs); hand_.prepare (fs); insert_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.line.clear(); c.intake.clear(); c.first.clear(); c.second.clear(); c.shifter.clear(); c.high.clear(); }
        sweep_.clear(); sway_.clear(); duck_.reset(); hand_.clear();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), least = Line::kNearest;
        const double samples = std::max (0.001 * timeMs (time, note) * fs - 1.0 - passes_, least), room = 0.95 * (samples - least);
        const double depth = std::min (share (moddepth) * kDepth * fs, 0.5 * room), slow = std::min (share (drift) * kDrift * fs, 0.5 * room);
        const bool held = on (trigger);
        for (auto& c : ch_)
        {
            c.tap.to (samples, now);
            c.intake.nearest (samples - depth - slow, now);
            c.high.set (value (highcut), ! atMax (highcut), now);
        }
        insert_.to ((int) std::clamp (std::min (ch_[0].shifter.latency(), samples - depth - slow - least - 2.0), 0.0, ch_[0].shifter.latency()), now);
        loop_.to (held ? kHeld : kEbb, now);
        open_.to (held ? 0.5 : 0.0, now);                          // half level while held, closed otherwise
        glow_.to (held ? 0.718 * share (octave) : 0.0, now);       // -12 dB at 35 %
        wet_.to (loudTop (share (effect), 0.6, 8.0), now); dry_.to (share (direct), now);
        sweep_.set (value (modrate), depth, now); sway_.set (0.11, slow, now);
        duck_.set (share (ducksens), share (duckpre), share (duckpost), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double loop = loop_.next(), open = open_.next(), glow = glow_.next(), wet = wet_.next(), dry = dry_.next();
            sweep_.next(); sway_.next(); insert_.next();
            duck_.step (l[i], r[i]);
            const double pre = duck_.pre(), out = wet * duck_.post(), swing = sweep_.sine();
            double y[2];
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                // The drift goes opposite ways left and right.
                y[c] = q.high.process (q.second.process (q.first.process (q.tap.read (q.line, swing + sway_.sine (c == 0 ? 0.0 : 0.5)))));
            }
            const double held = hand_.next (std::max (std::abs (y[0]), std::abs (y[1])), kTop);
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double w = ceiling (held * y[c]);
                q.intake.write (q.line, open * x, pre, loop * w);
                if (glow > 0.0) insert_.add (q.line, glow * q.shifter.process (w));
                x = (float) (dry * x + out * w);
            }
        }
    }

    std::array<Channel, 2> ch_;
    Glide loop_, open_, glow_, wet_, dry_;
    Sweep sweep_, sway_;
    SoftDucker duck_;
    SlowHand hand_;
    Insert insert_;
    double passes_ = 0.0;
};
} // namespace

void addReverie (Registry& r)
{
    EffectInfo i;
    i.id = "delay.reverie"; i.name = "Reverie";
    i.reference = "BOSS GX / GT Warp";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "\"Dream-like\" is all that is published about the sound. Held, the loop keeps 98 % and stays below -6 dBFS; released it keeps 40 %.";
    i.params = {
        timeParam ("time", "Time", 20.0, 2000.0, 400.0), percentParam ("effect", "Level", 70.0), switchParam ("trigger", "Trigger", true), highCutParam (6500.0), percentParam ("direct", "Direct Level", 100.0),
        noteParam(), percentParam ("octave", "Octave Glow", 35.0), percentParam ("drift", "Drift", 40.0), modRateParam(), modDepthParam (0.0), duckSensParam(), duckPreParam(), duckPostParam(),
    };
    addBlock<Reverie> (r, i);
}
} // namespace mr::delay
