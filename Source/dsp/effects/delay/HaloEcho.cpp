// Delay with a pitch-shifted copy in what enters the line and in the feedback. Plain
// and shifted sound have a feedback control each, so the stack climbs as far as wanted.
#include "Fit.h"
#include "Space.h"

namespace mr::delay
{
namespace
{
class HaloEcho : public EchoBlock
{
public:
    enum Param { time, feedback, mix, pitch, pitchbal, pitchfb, highcut, modrate, moddepth, ducksens, duckpre, duckpost, note, level };
    static constexpr double kDepth = 0.004, kFirst = 0.0053, kSecond = 0.0082; // seconds: sweep, the two all-passes
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        const double t = 0.001 * timeMs (time, note);
        return loopTail (std::max (t, 0.12), std::min (1.0, share (feedback) + share (pitchfb)));
    }

private:
    struct Channel
    {
        Line line;
        Intake intake;
        FadeTap tap;
        Wait wait;
        NoteShifter shifter;
        Smear first, second;
        Cut high { Cut::Kind::high };
    };
    void setup() override
    {
        const double fs = sampleRate();
        ahead_ = (int) (0.003 * fs);
        for (auto& c : ch_)
        {
            c.line.prepare ((2.0 + kDepth) * fs); c.intake.prepare (fs); c.tap.prepare (fs); c.wait.prepare (ahead_);
            c.shifter.prepare (fs, 55.0, 24.0); c.high.prepare (fs);
            c.first.prepare (std::round (kFirst * fs), 0.45); c.second.prepare (std::round (kSecond * fs), 0.45);
        }
        late_ = ch_[0].shifter.latency() + ahead_;                // the diffusion may bloom behind the attack
        for (auto* g : { &plain_, &shifted_, &blend_ }) g->prepare (fs, 10.0);
        balance_.prepare (fs); sweep_.prepare (fs); duck_.prepare (fs); insert_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.line.clear(); c.intake.clear(); c.wait.clear(); c.shifter.clear(); c.first.clear(); c.second.clear(); c.high.clear(); }
        sweep_.clear(); duck_.reset();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), samples = std::max (0.001 * timeMs (time, note) * fs - 1.0, (double) Line::kNearest);
        const double depth = std::min (share (moddepth) * kDepth * fs, 0.95 * (samples - Line::kNearest));
        for (auto& c : ch_)
        {
            c.tap.to (samples, now);
            c.intake.nearest (samples - depth, now);
            c.shifter.set (value (pitch), now);
            c.high.set (value (highcut), ! atMax (highcut), now);
        }
        // The shifter is late. What leaves it goes into the line where it would have been in
        // time, as long as the time control leaves room for that.
        insert_.to ((int) std::clamp (std::min (late_, samples - depth - Line::kNearest - 2.0), 0.0, late_), now);
        const double sum = share (feedback) + share (pitchfb), scale = sum > 1.0 ? 1.0 / sum : 1.0;
        plain_.to (scale * share (feedback), now); shifted_.to (scale * share (pitchfb), now);
        blend_.to (share (pitchbal), now);
        balance_.set (share (mix), value (level), now);
        sweep_.set (value (modrate), depth, now);
        duck_.set (share (ducksens), share (duckpre), share (duckpost), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double plain = plain_.next(), shifted = shifted_.next(), blend = blend_.next();
            balance_.next(); sweep_.next(); insert_.next();
            duck_.step (l[i], r[i]);
            const double pre = duck_.pre(), wet = balance_.wet.value() * duck_.post(), swing = sweep_.sine();
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double w = q.tap.read (q.line, c == 0 ? swing : -swing);
                q.intake.write (q.line, (1.0 - blend) * x, pre, loopLimit (plain * w));
                const double up = q.shifter.process (blend * pre * q.wait.process (x, ahead_) + shifted * w);
                insert_.add (q.line, loopLimit (q.second.process (q.first.process (q.high.process (up)))));
                x = (float) (balance_.dry.value() * x + wet * w);
            }
        }
    }

    std::array<Channel, 2> ch_;
    Glide plain_, shifted_, blend_;
    Balance balance_;
    Sweep sweep_;
    SoftDucker duck_;
    Insert insert_;
    double late_ = 0.0;
    int ahead_ = 0;
};
} // namespace

void addHaloEcho (Registry& r)
{
    EffectInfo i;
    i.id = "delay.halo"; i.name = "Halo Echo";
    i.reference = "BOSS GX / GT Shimmer Delay";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "High Cut and a light diffusion act on the shifted sound only. Both feedbacks together never exceed 100 %. Below about 100 ms the shifted copy comes later than the plain one, because the shifter needs that long.";
    i.params = {
        timeParam ("time", "Time", 1.0, 2000.0, 430.0), feedbackParam (50.0), mixParam (52.0), { "pitch", "Pitch", Unit::semitones, -24.0f, 24.0f, 12.0f, 1.0f, {} },
        percentParam ("pitchbal", "Pitch Balance", 50.0), percentParam ("pitchfb", "Pitch Feedback", 30.0), highCutParam (8000.0),
        hertzParam ("modrate", "Mod Rate", 0.05, 10.0, 0.6, 0.35, true), modDepthParam (30.0), duckSensParam(), duckPreParam(), duckPostParam(), noteParam(), levelParam(),
    };
    addBlock<HaloEcho> (r, i);
}
} // namespace mr::delay
