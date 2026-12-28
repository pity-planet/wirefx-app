// Held, the sound begins to spin and gets faster and faster. Let go, it runs down with
// falling pitch, or fades while it goes on spinning. At rest the input passes untouched.
#include "Stage.h"

namespace mr::delay
{
namespace
{
class Gyre : public EchoBlock
{
public:
    enum Param { trigger, rise, fall, fade, mode, effect, top };
    enum class State { rest, held, falling, fading };
    static constexpr double kSlowest = 0.3, kNear = 0.001, kFar = 0.012; // Hz, seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return 0.001 * value (choice (mode) == 0 ? fall : fade) + 0.1; }

private:
    struct Channel { Line line; dsp::OnePole shade; };

    void setup() override
    {
        const double fs = sampleRate();
        // Running down for 10 s at a pitch that falls by an octave leaves the sound 2.8 s behind.
        for (auto& c : ch_) c.line.prepare ((kFar + 2.9) * fs);
        level_.prepare (fs, 10.0);
        in_ = 1.0 / (0.020 * fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.line.clear(); c.shade.reset(); }
        state_ = State::rest; phase_ = 0.0; speed_ = kSlowest; behind_ = down_ = share_ = 0.0; count_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        level_.to (share (effect), now);
        // The speed grows by the same factor in equal times and has 90 % of the top after Rise.
        faster_ = std::pow (0.9 * value (top) / kSlowest, 1000.0 / (value (rise) * fs));
        runDown_ = 1000.0 / (value (fall) * fs);
        fadeOut_ = std::pow (0.01, 1000.0 / (value (fade) * fs)); // -40 dB after Fade
        const bool held = on (trigger);
        if (held && state_ != State::held)
        {
            if (state_ == State::rest) { speed_ = kSlowest; phase_ = behind_ = 0.0; } // else it picks up from where it is
            speed_ = std::max (speed_, kSlowest);
            state_ = State::held;
        }
        else if (! held && state_ == State::held)
        {
            state_ = choice (mode) == 0 ? State::falling : State::fading;
            down_ = 0.0; from_ = speed_; start_ = share_;
        }
    }
    void turn() noexcept
    {
        switch (state_)
        {
            case State::rest: return;
            case State::held:
                speed_ = std::min (value (top), speed_ * faster_);
                share_ = std::min (1.0, share_ + in_);
                behind_ = std::max (0.0, behind_ - 0.25 * std::min (1.0, behind_ / (0.02 * sampleRate()))); // what a stopped fall left is caught up at a pitch no more than a major third higher
                break;
            case State::falling:
                down_ += runDown_;
                if (down_ >= 1.0) { stop(); return; }
                speed_ = from_ * (1.0 - down_);
                behind_ += 1.0 - std::exp2 (-down_); // the pitch goes down by an octave
                share_ = start_ * (1.0 - down_ * down_ * down_);
                break;
            case State::fading:
                share_ *= fadeOut_;
                if (share_ < 1.0e-4) { stop(); return; }
                break;
        }
        phase_ += speed_ / sampleRate(); phase_ -= std::floor (phase_);
    }
    void stop() noexcept
    {
        state_ = State::rest; share_ = behind_ = 0.0; speed_ = kSlowest;
        for (auto& c : ch_) c.shade.reset();
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), middle = 0.5 * (kNear + kFar) * fs - 1.0, swing = 0.5 * (kFar - kNear) * fs;
        for (int i = 0; i < n; ++i)
        {
            turn();
            const double level = level_.next();
            if (state_ == State::rest) // the lines go on listening, so that the spin begins with sound in it
            {
                ch_[0].line.write (l[i]); ch_[1].line.write (r[i]);
                continue;
            }
            const double s = std::sin (2.0 * kPi * phase_), a = share_ * level;
            if (--count_ <= 0)
            {
                count_ = kFilterStep;
                ch_[0].shade.set (fs, 5200.0 * std::exp2 (1.4 * s)); ch_[1].shade.set (fs, 5200.0 * std::exp2 (-1.4 * s)); // away from you it gets darker
            }
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double side = c == 0 ? s : -s;
                const double w = q.line.read (middle - swing * side + behind_);     // near when bright and loud
                q.line.write (x + loopLimit (kLoop * share_ * w));
                const double y = q.shade.low (w) * (0.95 + 0.58 * side);     // as loud on the whole as the input
                x = (float) (x + a * (y - x));
            }
        }
    }

    static constexpr double kLoop = 0.6;
    std::array<Channel, 2> ch_;
    Glide level_;
    State state_ = State::rest;
    double phase_ = 0.0, speed_ = kSlowest, behind_ = 0.0, down_ = 0.0, share_ = 0.0, from_ = 0.0, start_ = 0.0;
    double faster_ = 1.0, runDown_ = 0.0, fadeOut_ = 1.0, in_ = 0.001;
    int count_ = 0;
};
} // namespace

void addGyre (Registry& r)
{
    EffectInfo i;
    i.id = "delay.gyre"; i.name = "Gyre";
    i.reference = "BOSS GX / GT Twist";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Only \"aggressive sense of rotation\" is published. Speeds from 0.3 Hz up, lines of 1 to 12 ms and the octave the pitch falls while the spin runs down are our choice.";
    i.params = {
        switchParam ("trigger", "Trigger", true), timeParam ("rise", "Rise Time", 100.0, 10000.0, 1500.0, 0.4), timeParam ("fall", "Fall Time", 100.0, 10000.0, 1200.0, 0.4), timeParam ("fade", "Fade Time", 100.0, 10000.0, 1500.0, 0.4),
        choiceParam ("mode", "Mode", { "Rise > Fall", "Rise > Fade" }, 0), percentParam ("effect", "Level", 90.0), hertzParam ("top", "Top Speed", 2.0, 14.0, 9.0, 1.0, true),
    };
    addBlock<Gyre> (r, i);
}
} // namespace mr::delay
