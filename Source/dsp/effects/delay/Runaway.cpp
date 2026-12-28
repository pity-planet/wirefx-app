// An echo on one treadle: the first half of its travel drives the feedback past one,
// the second half shortens the time, and the howl climbs with it.
#include "Grit.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
class Runaway : public EchoBlock
{
public:
    enum Param { treadle, note, time, bend, howl, mix, highcut };
    static constexpr double kMost = 1.05;           // loop gain at half travel and beyond
    static constexpr double kLimit = 0.5011872336;  // -6 dBFS, where the loop's curve ends
    static constexpr double kRing = 1.23;           // the filters behind the limit raise its peaks by 1.8 dB
    static constexpr double kOpen = 0.05;           // share of the travel that opens the echo
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return share (treadle) > 0.0 ? loopTail (seconds(), feedback()) : 0.0; }

private:
    double feedback() const noexcept { return kMost * std::min (1.0, 2.0 * share (treadle)); }
    double seconds() const noexcept
    {
        const double past = std::max (0.0, 2.0 * share (treadle) - 1.0);
        return 0.001 * timeMs (time, note) * std::exp2 (-value (bend) / 12.0 * past);
    }
    struct Channel
    {
        Track memory;
        Ceiling limit;                              // slope one, then a rounded end
        dsp::Svf low;
        Cut high { Cut::Kind::high };
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            c.memory.prepare (1.0 * fs); c.limit.set (0.891 * kLimit, 0.109 * kLimit); c.low.set (fs, 80.0, kButterworth); c.high.prepare (fs);
        }
        time_.prepare (fs, 80.0); fb_.prepare (fs, 20.0); open_.prepare (fs, 10.0); balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.memory.clear(); c.limit.clear(); c.low.reset(); c.high.clear(); }
    }
    void update (bool now) noexcept override
    {
        time_.to (seconds(), now);
        fb_.to (feedback(), now);
        const double t = std::min (1.0, share (treadle) / kOpen);
        open_.to (t * t * (3.0 - 2.0 * t), now);    // lifted, the echo is shut as well
        for (auto& c : ch_) c.high.set (value (highcut), ! atMax (highcut), now);
        balance_.set (share (mix), 0.0, now);
        // Howl Level is the peak of the howl at the output. The loop itself ends at -6 dBFS.
        howl_ = dsp::dbToGain (value (howl)) / (kRing * kLimit);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            balance_.next();
            const double fb = fb_.next(), step = 1.0 / (time_.next() * fs), wet = balance_.wet.value() * open_.next() * howl_;
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                q.memory.advance (step);
                const double w = q.high.process (q.low.process (q.memory.play (0, 1.0)).high);
                q.memory.record (q.limit.process (x + fb * w));
                x = (float) (balance_.dry.value() * x + wet * w);
            }
        }
    }

    std::array<Channel, 2> ch_;
    Glide time_, fb_, open_;
    Balance balance_;
    double howl_ = 1.0;
};
} // namespace

void addRunaway (Registry& r)
{
    EffectInfo i;
    i.id = "delay.runaway"; i.name = "Runaway";
    i.reference = "BOSS ME-90 Osc Delay pedal";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The map of the travel is our choice: 105 % feedback at half way, a quarter of the time at the end. The loop needs a sound to start from.";
    i.params = {
        percentParam ("treadle", "Treadle", 42.0), noteParam(), timeParam ("time", "Time", 40.0, 800.0, 340.0),
        { "bend", "Bend", Unit::semitones, 0.0f, 24.0f, 24.0f }, decibelParam ("howl", "Howl Level", -24.0, 0.0, -9.0), mixParam (44.0), highCutParam (8000.0),
    };
    addBlock<Runaway> (r, i);
}
} // namespace mr::delay
