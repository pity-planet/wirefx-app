// Every note fades in and is written on two reels at once, one for each side. They share a
// motor and nothing else: each has its own flutter, its own wear and its own way back, so a
// chord that swells up slowly comes back as a small ensemble.
#include "Swell.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
class SlowReel : public EchoBlock
{
public:
    enum Param { time, feedback, mix, swell, moddepth, note, sens, highcut, level, width };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Reel
    {
        Track tape;
        Unsteady flutter;
        dsp::Oversampler pen;
        dsp::Svf warm;
        dsp::OnePole worn, rumble;
        Cut high { Cut::Kind::high };
        explicit Reel (uint32_t seed) noexcept : flutter (seed) {}
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (size_t c = 0; c < 2; ++c)
        {
            auto& q = reel_[c];
            q.tape.prepare (2.7 * fs); q.high.prepare (fs); q.pen.setFactor (2);
            q.warm.set (fs, c == 0 ? 140.0 : 165.0, 0.7); q.worn.set (fs, std::min (0.4 * fs, c == 0 ? 12500.0 : 11000.0)); q.rumble.set (fs, 38.0);
        }
        reel_[0].flutter.prepare (fs, 0.6, { { 0.83, 0.5 }, { 4.7, 0.5 }, { 11.0, 0.3 } });
        reel_[1].flutter.prepare (fs, 0.6, { { 0.71, 0.5 }, { 5.3, 0.5 }, { 9.7, 0.3 } });
        motor_.prepare (fs); motor_.times (0.8, 0.8); swell_.prepare (fs);
        fb_.prepare (fs, 15.0); wide_.prepare (fs, 15.0); balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& q : reel_) { q.tape.clear(); q.flutter.clear(); q.pen.reset(); q.warm.reset(); q.worn.reset(); q.rumble.reset(); q.high.clear(); }
        swell_.clear();
    }
    void update (bool now) noexcept override
    {
        motor_.to (1000.0 / timeMs (time, note), now); // the head is one unit away
        for (auto& q : reel_) { q.high.set (value (highcut), ! atMax (highcut), now); q.flutter.set (Unsteady::dial (share (moddepth)) / std::sqrt (2.0), now); }
        swell_.set (value (swell), value (sens));
        fb_.to (share (feedback), now); wide_.to (share (width), now); balance_.set (share (mix), value (level), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double tick = 1.0 / sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const double speed = motor_.next() * tick, fb = fb_.next(), wide = wide_.next();
            const double open = swell_.next (std::max (std::abs ((double) l[i]), std::abs ((double) r[i])));
            balance_.next();
            double w[2];
            for (size_t c = 0; c < 2; ++c)
            {
                auto& q = reel_[c];
                float& x = c == 0 ? l[i] : r[i];
                x = (float) (open * x);
                const double step = speed * (1.0 + q.flutter.next (1.0));
                q.tape.advance (step);
                double v = q.worn.low (q.tape.play (0, 1.0 - step * (Pen::kLag + 2.0)));
                v = q.rumble.high (v + 0.16 * q.warm.process (v).band);  // a little body with every pass
                w[c] = q.high.process (v);
                // Slope one, and round from -12 dBFS on: a swell has no attack that could hide it.
                q.tape.record (q.pen.process (x + fb * w[c], [] (double s) { return s / std::sqrt (1.0 + 1.2 * s * s); }));
            }
            const double m = 0.5 * (w[0] + w[1]), d = (0.35 + 1.1 * wide) * 0.5 * (w[0] - w[1]);
            l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * (m + d));
            r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * (m - d));
        }
    }

    std::array<Reel, 2> reel_ { Reel (0x7F4A7C15u), Reel (0x3779B97Fu) };
    Motor motor_;
    Swell swell_;
    Glide fb_, wide_;
    Balance balance_;
};
} // namespace

void addSlowReel (Registry& r)
{
    EffectInfo i;
    i.id = "delay.swelltape"; i.name = "Slow Reel";
    i.reference = "Line 6 Auto-Volume Echo";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Two reels run side by side, one for each channel. Mod Depth 100 % bends the pitch of a repeat by 1 % rms.";
    i.params = {
        timeParam ("time", "Time", 20.0, 2500.0, 390.0), feedbackParam (48.0), mixParam (50.0), timeParam ("swell", "Swell Time", 20.0, 2000.0, 350.0, 0.4),
        modDepthParam (35.0), noteParam(), decibelParam ("sens", "Threshold", -60.0, -10.0, -38.0), highCutParam (6000.0), decibelParam ("level", "Level", -24.0, 12.0, 7.0),
        widthParam(),
    };
    addBlock<SlowReel> (r, i);
}
} // namespace mr::delay
