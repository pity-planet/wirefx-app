// Charge on an oiled disk: a wiper writes, another reads, and nothing is ever erased.
// What the oil keeps comes round once per turn, weaker and duller each time.
#include "Tape.h"

namespace mr::delay
{
namespace
{
class SlickDisk : public EchoBlock
{
public:
    enum Param { time, persist, mix, wobble, angle, note, tone, drive, level };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        const double first = 0.001 * timeMs (time, note);
        return first + loopTail (first / share (angle), share (persist));
    }

private:
    void setup() override
    {
        const double fs = sampleRate();
        disk_.prepare (3.2 * fs);                 // 750 ms at a quarter of a turn, and a little for the wobble
        motor_.prepare (fs); motor_.times (0.5, 0.5);
        wobble_.prepare (fs, 50.0); keep_.prepare (fs, 15.0); into_.prepare (fs, 15.0); angle_.prepare (fs, 100.0);
        tone_.prepare (fs); belt_.prepare (fs, 1.0, {});
        low_.set (fs, 80.0, kButterworth);
        leak_.set (fs, 3500.0);
        balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        disk_.clear(); pen_.clear(); low_.reset(); leak_.reset(); tone_.clear(); belt_.clear();
    }
    void update (bool now) noexcept override
    {
        motor_.to (share (angle) / (0.001 * timeMs (time, note)), now); // turns per second
        angle_.to (share (angle), now);
        wobble_.to (0.015 * share (wobble), now);
        belt_.set (0.0015 * share (wobble), now);
        keep_.to (share (persist), now);
        into_.to (dsp::dbToGain (4.0 + 20.0 * share (drive)), now);
        tone_.set (value (tone), true, now);
        balance_.set (share (mix), value (level), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            balance_.next();
            const double keep = keep_.next(), gain = into_.next(), angle = angle_.next();
            // One error for both wipers, locked to the turn, and the belt's own.
            const double error = wobble_.next() * std::sin (2.0 * kPi * disk_.position()) + belt_.next (1.0);
            const double step = motor_.next() * (1.0 + error) / fs;
            disk_.advance (step);
            const double read = disk_.play (0, angle - step * (Pen::kLag + 1.0));
            const double left = disk_.play (1, 1.0 - step);
            // The stored charge does not pass the write amplifier again, so nothing can run away.
            const double x = 0.5 * ((double) l[i] + r[i]);
            disk_.record (pen_.process (gain * low_.process (x).high) + keep * leak_.low (left));
            const double w = tone_.process (read) / gain;
            l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * w);
            r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * w);
        }
    }

    Track disk_;
    Motor motor_;
    Pen pen_;
    Unsteady belt_ { 0x5851F42Du };
    dsp::Svf low_;
    dsp::OnePole leak_;
    Cut tone_ { Cut::Kind::high };
    Glide wobble_, keep_, into_, angle_;
    Balance balance_;
};
} // namespace

void addSlickDisk (Registry& r)
{
    EffectInfo i;
    i.id = "delay.oilcan"; i.name = "Slick Disk";
    i.reference = "Tel-Ray / Morley electrostatic oil can echo";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Band, wobble and drive are our choice. There is no electrical feedback: repeats are charge that was not wiped off.";
    i.params = {
        timeParam ("time", "Time", 60.0, 750.0, 180.0), percentParam ("persist", "Persistence", 45.0, 0.0, 95.0), mixParam (45.0),
        percentParam ("wobble", "Wobble", 45.0), percentParam ("angle", "Wiper Distance", 60.0, 25.0, 95.0), noteParam(),
        hertzParam ("tone", "Tone", 800.0, 5000.0, 2500.0, 0.5), percentParam ("drive", "Drive", 30.0), levelParam(),
    };
    addBlock<SlickDisk> (r, i);
}
} // namespace mr::delay
