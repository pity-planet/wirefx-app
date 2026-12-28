// Echo on a memory whose clock wanders, for each side in its own way. A sound is bent by the
// difference between the clock now and the clock when it was stored, so long echoes drift
// further than short ones. The loudness of the playing holds the echo down, before or
// behind the memory; the input waits 3 ms, so the gain is there before the note is.
#include "Stage.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
// A distance on the memory that moves without bending: two heads take turns, 40 ms each.
class Hop
{
public:
    void prepare (double fs, int first) noexcept { step_ = 1.0 / (0.040 * fs); first_ = first; }
    void to (double seconds, bool now) noexcept { want_ = seconds; if (now) { here_ = next_ = seconds; fade_ = 1.0; } }
    double read (Track& t, double less) noexcept
    {
        if (fade_ >= 1.0 && want_ != here_) { next_ = want_; fade_ = 0.0; on_ ^= 1; }
        const double y = t.play (first_ + on_, next_ - less);
        if (fade_ >= 1.0) return y;
        fade_ = std::min (1.0, fade_ + step_);
        const double w = fade_ * fade_ * (3.0 - 2.0 * fade_), old = t.play (first_ + (on_ ^ 1), here_ - less);
        if (fade_ >= 1.0) here_ = next_;
        return old + w * (y - old);
    }

private:
    double want_ = 0.4, here_ = 0.4, next_ = 0.4, fade_ = 1.0, step_ = 0.001;
    int first_ = 0, on_ = 0;
};

class DriftDuck : public EchoBlock
{
public:
    enum Param { time, feedback, mix, highcut, modrate, moddepth, ducksens, duckpre, duckpost, mode, tap, note, level, width };
    enum Mode { mono, directEffect, stereo, pan };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Side { Track memory; Hop main; Wait wait; Cut high { Cut::Kind::high }; dsp::Lfo wander; };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& s : side_) { s.memory.prepare (2.7 * fs); s.main.prepare (fs, 0); s.wait.prepare ((int) (0.003 * fs) + 2); s.high.prepare (fs); s.wander.prepare (fs); s.wander.setShape (dsp::Lfo::Shape::drift); }
        second_.prepare (fs, 2);
        for (auto* g : { &fb_, &bend_, &split_, &panned_, &sum_, &wide_ }) g->prepare (fs, 15.0);
        duck_.prepare (fs); balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (size_t c = 0; c < 2; ++c) { auto& s = side_[c]; s.memory.clear(); s.wait.clear(); s.high.clear(); s.wander.reset (0.4 * (double) c); }
        duck_.reset(); phase_ = 0.0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), seconds = 0.001 * timeMs (time, note), least = (Track::kNearest + 2.0) / fs;
        const int m = choice (mode);
        const double other = m == pan ? seconds * share (tap) : seconds;
        for (auto& s : side_) { s.main.to (std::max (seconds, least), now); s.high.set (value (highcut), ! atMax (highcut), now); s.wander.setRate (0.8 * value (modrate)); }
        second_.to (std::max (other, least), now);
        foresight_ = std::clamp ((int) ((0.8 * std::min (seconds, other) - least) * fs), 0, (int) (0.003 * fs));
        // The swing of the clock that makes 4 ms of travel at full depth, held within a whole tone.
        bend_.to (std::min (0.12, 2.0 * kPi * value (modrate) * 0.004 * share (moddepth)), now);
        fb_.to (share (feedback), now); balance_.set (share (mix), value (level), now);
        duck_.set (share (ducksens), share (duckpre), share (duckpost), now);
        sum_.to (m == stereo ? 0.0 : 1.0, now); split_.to (m == directEffect ? 1.0 : 0.0, now); panned_.to (m == pan ? 1.0 : 0.0, now);
        wide_.to (m == mono || m == stereo ? share (width) : 0.0, now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), tick = 1.0 / fs, turn = value (modrate) * tick, less = foresight_ * tick;
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), bend = bend_.next(), split = split_.next(), panned = panned_.next(), sum = sum_.next(), wide = wide_.next();
            balance_.next();
            duck_.step (l[i], r[i]);
            const double pre = duck_.pre(), middle = 0.5 * ((double) l[i] + r[i]);
            phase_ += turn; if (phase_ >= 1.0) phase_ -= std::floor (phase_);
            const double sway = std::sin (2.0 * kPi * phase_);
            double w[2];
            for (size_t c = 0; c < 2; ++c)
            {
                auto& s = side_[c];
                const double own = c == 0 ? 0.75 * sway + 0.45 * s.wander.next() : -0.75 * sway + 0.45 * s.wander.next();
                s.memory.advance (tick * (1.0 + std::clamp (bend * own, -0.13, 0.13)));
                w[c] = s.high.process (s.main.read (s.memory, less));
                const double x = c == 0 ? l[i] : r[i];
                s.memory.record (pre * s.wait.process (x + sum * (middle - x), foresight_) + loopLimit (fb * w[c]));
            }
            if (panned > 0.0) w[1] += panned * (second_.read (side_[0].memory, less) - w[1]); // panned, the right side is a second head on the left memory
            // The side signal of the two clocks is what opens the picture.
            const double m = 0.5 * (w[0] + w[1]), d = 0.5 * (w[0] - w[1]) * (0.8 + 0.4 * wide), out = balance_.wet.value() * duck_.post(), dry = balance_.dry.value();
            const double a = panned > 0.0 ? w[0] : m + d, b = panned > 0.0 ? w[1] : m - d;
            l[i] = (float) (dry * (l[i] + split * (middle - l[i])) + out * a * (1.0 - split));
            r[i] = (float) (dry * r[i] * (1.0 - split) + out * b);
        }
    }

    std::array<Side, 2> side_;
    Hop second_;
    Glide fb_, bend_, split_, panned_, sum_, wide_;
    SoftDucker duck_;
    Balance balance_;
    double phase_ = 0.0;
    int foresight_ = 0;
};
} // namespace

void addDriftDuck (Registry& r)
{
    EffectInfo i;
    i.id = "delay.driftduck"; i.name = "Drift and Duck";
    i.reference = "BOSS GX / GT master delay (Mono, Stereo, Direct / Effect, Pan)";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The clock of each side wanders by itself. Depth 100 % is 4 ms, Duck Pre and Post reach 40 dB.";
    i.params = {
        timeParam ("time", "Time", 1.0, 2000.0, 600.0), feedbackParam (50.0), mixParam (50.0), highCutParam (12500.0), modRateParam(), modDepthParam (45.0),
        duckSensParam(), duckPreParam(), percentParam ("duckpost", "Duck Post", 27.0), choiceParam ("mode", "Routing", { "Mono", "Direct / Effect", "Stereo", "Pan" }, 0),
        percentParam ("tap", "Tap Time", 50.0), noteParam(), levelParam(),
        widthParam (30.0),
    };
    addBlock<DriftDuck> (r, i);
}
} // namespace mr::delay
