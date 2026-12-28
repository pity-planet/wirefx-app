// Rack delay of the early eighties: pre-emphasis, 2:1 companding and twelve bits at the
// unit's own sample rate, a clock that a triangle can swing, half the rate for twice the time.
// Width sets the clock of the right unit up to half a turn behind that of the left one.
#include "Stage.h"
#include "Words.h"

namespace mr::delay
{
namespace
{
constexpr double kRate = 43690.0;      // 65536 words in 1.5 s
constexpr double kEdge = 17000.0, kEdgeSlow = 8000.0; // bandwidth at x1 and at x2

// Pre-emphasis, compressor, rounding, expander, de-emphasis. The compressor follows the
// peaks, at once upwards and within 50 ms down, and takes the square root of the
// level. The expander undoes exactly what the compressor did, as in a unit in good
// adjustment, so the only thing left behind is the rounding, louder under loud sound.
class Codec
{
public:
    void prepare() noexcept
    {
        // (1 + s 50 us) / (1 + s 15 us), the curve of the compact disc, and its exact inverse.
        const double a = 2.0 * kRate * 50.0e-6, b = 2.0 * kRate * 15.0e-6;
        b0_ = (1.0 + a) / (1.0 + b); b1_ = (1.0 - a) / (1.0 + b); a1_ = (1.0 - b) / (1.0 + b);
        fall_ = std::exp (-1.0 / (0.050 * kRate));
        clear();
    }
    void clear() noexcept { x1_ = y1_ = u1_ = z1_ = level_ = 0.0; }
    double process (double x) noexcept
    {
        const double y = b0_ * x + b1_ * x1_ - a1_ * y1_;
        x1_ = x; y1_ = y;
        level_ = std::max (std::abs (y), level_ * fall_);
        const bool faint = level_ < kFloor;
        const double root = std::sqrt (faint ? kFloor : level_);
        // 4096 steps; the last one is reached 12 dB above full scale. In the faintest
        // sounds the rest is cut off instead of rounded, or a loop would hum for ever.
        double steps = y / root * (0.5 * kSteps);
        steps = std::clamp (faint ? std::trunc (steps) : std::nearbyint (steps), -kSteps, kSteps - 1.0);
        const double u = steps * root / (0.5 * kSteps);
        const double z = (u - b1_ * z1_ + a1_ * u1_) / b0_;
        u1_ = u; z1_ = z;
        return z;
    }

private:
    static constexpr double kSteps = 2048.0, kFloor = 1.0e-5; // the compressor stops at 50 dB of gain
    double b0_ = 1.0, b1_ = 0.0, a1_ = 0.0, fall_ = 0.0;
    double x1_ = 0.0, y1_ = 0.0, u1_ = 0.0, z1_ = 0.0, level_ = 0.0;
};

class RackLine : public EchoBlock
{
public:
    enum Param { time, feedback, mix, modrate, moddepth, x2, filter, phase, fbphase, highcut, ducksens, duckpre, duckpost, note, level, width };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (seconds(), share (feedback)); }

private:
    struct Channel
    {
        Words words;
        Codec codec;
        Steep in, out;
        Cut high { Cut::Kind::high }, loop { Cut::Kind::high };
        Wait dry, back;
        void clear() noexcept { words.clear(); codec.clear(); in.clear(); out.clear(); high.clear(); loop.clear(); dry.clear(); back.clear(); }
    };
    double seconds() const noexcept { return 0.001 * timeMs (time, note) * (on (x2) ? 2.0 : 1.0); }

    void setup() override
    {
        const double fs = sampleRate();
        most_ = (int) (0.003 * fs);
        for (auto& c : ch_)
        {
            c.words.prepare (2.0 * kRate * 1.1);
            c.codec.prepare(); c.high.prepare (fs); c.loop.prepare (fs); c.dry.prepare (most_); c.back.prepare (most_);
        }
        turn_.prepare (fs, 25.0); seconds_.prepare (fs, 40.0, 1.0); slow_.prepare (fs, 40.0); fb_.prepare (fs, 10.0); sign_.prepare (fs, 10.0);
        balance_.prepare (fs); sweep_.prepare (fs); duck_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) c.clear();
        sweep_.clear(); duck_.reset(); count_ = 0;
    }
    void tune() noexcept
    {
        edge_ = kEdge + (slow_.value() - 1.0) * (kEdgeSlow - kEdge);
        // Each of the two filters is at -1.5 dB there, together they give the -3 dB of the data sheet.
        for (auto& c : ch_) { c.in.set (sampleRate(), edge_); c.out.set (sampleRate(), edge_); }
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        seconds_.to (seconds(), now);
        slow_.to (on (x2) ? 2.0 : 1.0, now);
        tune();
        // Depth 100 % swings the clock by a quarter. The square law leaves room for the small values.
        depth_ = 0.25 * share (moddepth) * share (moddepth);
        sweep_.set (value (modrate), depth_, now);
        fb_.to (share (feedback) * (choice (fbphase) == 1 ? -1.0 : 1.0), now);
        sign_.to (choice (phase) == 1 ? -1.0 : 1.0, now);
        for (auto& c : ch_)
        {
            c.high.set (value (highcut), ! atMax (highcut), now);
            c.loop.set (5000.0, on (filter), now);
        }
        balance_.set (share (mix), value (level), now);
        turn_.to (0.5 * share (width), now);
        duck_.set (share (ducksens), share (duckpre), share (duckpost), now);
        // The gain in front of the memory knows what comes for as long as the time allows.
        const double rate = kRate / (on (x2) ? 2.0 : 1.0), room = seconds() * fs / (1.0 + depth_) - Words::kIn - 3.0 - lag() - (Words::kNearest + 1) * fs / rate;
        want_ = std::clamp ((int) room, 0, most_);
        if (now) wait_ = want_;
    }
    // Both filters together, from sample to centre of energy, in samples.
    double lag() const noexcept { return 1.8445 / edge_ * sampleRate(); }

    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const double passes = 1.0 / (seconds_.next() * fs);
            if (slow_.moving()) { slow_.next(); if (--count_ <= 0 || ! slow_.moving()) { count_ = kFilterStep; tune(); } }
            if (wait_ != want_ && --slip_ <= 0) { slip_ = 8; wait_ += want_ > wait_ ? 1 : -1; }
            const double fb = fb_.next(), sign = sign_.next();
            balance_.next(); sweep_.next();
            duck_.step (l[i], r[i]);
            const double pre = duck_.pre(), wet = sign * balance_.wet.value() * duck_.post();
            const double clocks[2] { 1.0 + sweep_.triangle(), 1.0 + sweep_.triangle (turn_.next()) };
            double heard[2] {};
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double step = clocks[c] * passes, words = clocks[c] * kRate / (slow_.value() * fs), distance = 1.0 - (Words::kIn + 1.0 + wait_ + lag()) * step;
                const double w = q.high.process (q.out.process (q.words.smooth (distance)));
                const double in = pre * q.dry.process (x, wait_) + q.back.process (loopLimit (fb * q.loop.process (w)), wait_);
                q.words.write (q.in.process (in), words, step, [&q] (double v) { return q.codec.process (v); });
                heard[c] = wet * w;
            }
            l[i] = (float) (balance_.dry.value() * l[i] + heard[0]); r[i] = (float) (balance_.dry.value() * r[i] + heard[1]);
        }
    }

    std::array<Channel, 2> ch_;
    TimeGlide seconds_;
    Glide slow_, fb_, sign_, turn_;
    Balance balance_;
    Sweep sweep_;
    SoftDucker duck_;
    double depth_ = 0.0, edge_ = kEdge;
    int most_ = 0, wait_ = 0, want_ = 0, slip_ = 0, count_ = 0;
};
} // namespace

void addRackLine (Registry& r)
{
    EffectInfo i;
    i.id = "delay.rack83"; i.name = "Rack Line 83";
    i.reference = "Roland SDE-3000";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Bandwidth, twelve bits and the triangle are published. The sample rate of 43.7 kHz, the 2:1 law, the emphasis, the 5 kHz of the filter switch and a quarter of clock swing at full depth are our assumptions.";
    i.params = {
        timeParam ("time", "Time", 1.0, 2000.0, 250.0), feedbackParam (45.0), mixParam (38.0), hertzParam ("modrate", "Mod Rate", 0.1, 10.0, 0.6, 0.4, true), modDepthParam (30.0),
        switchParam ("x2", "Time x2", false), switchParam ("filter", "Filter", false),
        choiceParam ("phase", "Delay Phase", { "Normal", "Invert" }, 0), choiceParam ("fbphase", "Feedback Phase", { "Normal", "Invert" }, 0),
        highCutParam(), duckSensParam(), duckPreParam(), duckPostParam(), noteParam(), levelParam(),
        widthParam (100.0),
    };
    addBlock<RackLine> (r, i);
}
} // namespace mr::delay
