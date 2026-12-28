// Eight Glitches: a step machine. Time is cut into steps, and at the start of each step the
// mode names one take: which piece of the past, how fast, plain or as a square wave. Behind
// it stands a comparator with a divider that turns any take into a square wave an octave down.
#include "Parts.h"

namespace mr::grain
{
namespace
{
class EightGlitches : public EchoBlock
{
public:
    enum Param { time, func, mix, mode, every, hold, play, killdry, sense, level, note };
    enum Mode { repeat, random, reverse, trigger, squareTrigger, square, up, down };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (hold) ? kLongestTail : 0.001 * timeMs (time, note) * (2.0 + value (every)); }

private:
    struct Take { double from = 0.0, length = 0.0, speed = 1.0, place = 0.0; bool squared = false, live = false; };

    void setup() override
    {
        const double fs = sampleRate();
        past_.prepare (fs, 11.0); onset_.prepare (fs); mixer_.prepare (fs);
        meter_.prepare (fs); meter_.set (1.0, 30.0);
        for (auto* g : { &dry_, &sub_ }) g->prepare (fs, 4.0);
        blur_.set (fs, 1400.0); slew_.set (4.0 * fs, 7000.0); over_.setFactor (4);
        edge_ = 0.0015 * fs;
    }
    void clear() noexcept override
    {
        past_.reset(); onset_.reset(); meter_.reset(); dice_.reset(); blur_.reset(); slew_.reset(); over_.reset();
        take_ = last_ = caught_ = {}; gate_ = 0.0; fade_ = 1.0; left_ = 0.0; count_ = 0; stair_ = 0; waiting_ = false; caughtAt_ = 0.0; since_ = 0.0; high_ = false; half_ = 1.0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        step_ = std::max (0.012 * fs, 0.001 * timeMs (time, note) * fs);
        if (const int m = choice (mode); m != mode_) { mode_ = m; left_ = 0.0; count_ = 0; stair_ = 0; waiting_ = false; }
        const double f = share (func);
        fast_ = f >= 0.5 ? 2.0 : 1.0;
        back_ = f < 1.0 / 3.0 ? -0.5 : (f < 2.0 / 3.0 ? -1.0 : -2.0);
        rise_ = std::round (1.0 + 6.0 * f);
        times_ = (int) std::lround (value (every));
        onset_.set (share (sense));
        sub_.to (f, now);
        if (on (play) && ! playing_) { left_ = 0.0; count_ = 0; }           // the switch catches the moment it is pressed
        playing_ = on (play);
        mixer_.set (share (mix), value (level), mode_ == square || mode_ == squareTrigger ? 0.8 : 1.05, now);
    }

    void start (Take t) noexcept
    {
        if (t.live && t.speed < 0.0) t.place = t.length - 1.0;
        last_ = take_; take_ = t; fade_ = 0.0;
    }
    // The piece that ends now.
    Take latest (double length, double speed = 1.0) const noexcept { return { past_.now() - past_.margin() - length, length, speed, 0.0, false, true }; }

    void next (bool hit) noexcept
    {
        const bool frozen = on (hold);
        if (mode_ == trigger || mode_ == squareTrigger)
        {
            // A note is caught from its start; when a step has passed, it repeats until the next note.
            if (hit && ! frozen) { caughtAt_ = std::max (0.0, past_.now() - 0.003 * sampleRate()); waiting_ = true; count_ = 0; if (take_.live) start ({}); left_ = step_ + past_.margin() + 0.003 * sampleRate(); }
            if (left_ > 0.0) return;
            if (waiting_) { waiting_ = false; caught_ = { caughtAt_, step_, 1.0, 0.0, mode_ == squareTrigger, true }; }
            if (! caught_.live || caught_.squared != (mode_ == squareTrigger) || (! frozen && count_ >= 4 * times_)) { if (take_.live) start ({}); left_ = step_; return; }
            Take t = caught_;
            t.speed = mode_ == trigger ? fast_ : semitones (-2.0 * (count_ % 12));
            start (t); ++count_;
            left_ += std::max (edge_ * 2.0, t.length / t.speed);
            return;
        }
        if (left_ > 0.0) return;
        switch (mode_)
        {
            case repeat:
                if (count_ <= 0 || ! caught_.live) { if (! frozen || ! caught_.live) caught_ = latest (step_); count_ = times_; }
                --count_; { Take t = caught_; t.speed = fast_; t.squared = false; start (t); left_ += t.length / t.speed; }
                break;
            case random:
            {
                if (count_ <= 0) { const double n = std::max (0.012 * sampleRate(), step_ * (0.08 + 0.92 * dice_.unit() * dice_.unit())); caught_ = latest (n); caught_.from -= dice_.pick (4) * step_; count_ = 1 + dice_.pick (times_); }
                --count_; { Take t = caught_; t.speed = fast_; start (t); left_ += t.length / t.speed; }
                break;
            }
            case reverse:
            {
                const Take t = latest (step_ * std::abs (back_), back_);
                start (t); left_ += step_;
                break;
            }
            case square: left_ += step_; break;
            default:
            {
                // Four steps of a stair, each played by the piece that ends now.
                const double speed = semitones ((mode_ == up ? 1.0 : -1.0) * rise_ * (stair_ + 1));
                start (latest (step_ * speed, speed)); stair_ = (stair_ + 1) & 3; left_ += step_;
                break;
            }
        }
        if (left_ < 1.0) left_ = 1.0;
    }
    Pair read (Take& t) noexcept
    {
        if (! t.live) return {};
        Pair s;
        if (t.place >= 0.0 && t.place < t.length + 8.0 * edge_) s = past_.read (t.from + t.place);
        t.place += t.speed;
        return s;
    }
    double squared (double x, double level) noexcept
    {
        const double y = blur_.low (x) / (level + 1.0e-4), sub = sub_.next();
        const double w = over_.process (y, [&] (double v) noexcept
        {
            if (! high_ && v > 0.08) { high_ = true; half_ = -half_; } else if (high_ && v < -0.08) high_ = false;
            return slew_.low ((high_ ? 1.0 : -1.0) * (1.0 - sub) + half_ * sub);
        });
        return 0.75 * w * level;
    }

    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const Pair in { l[i], r[i] };
            bool hit = onset_.step (in);
            since_ = hit ? 0.0 : since_ + 1.0;
            if (since_ > 8.0 * step_ && since_ > 1.5 * sampleRate() && onset_.sounding()) { hit = true; since_ = 0.0; }
            past_.record (in, ! on (hold));
            left_ -= 1.0;
            if (hit || left_ <= 0.0) next (hit);

            Pair wet;
            const bool plainSquare = mode_ == square;
            if (plainSquare) wet = in;
            else
            {
                wet = read (take_);
                if (fade_ < 1.0) { wet = blend (read (last_), wet, rise (fade_)); fade_ = std::min (1.0, fade_ + 1.0 / edge_); }
            }
            const double level = meter_.process (wet.peak());
            if (plainSquare || take_.squared) { const double s = squared (wet.mid(), level > 0.0004 ? level : 0.0); wet = { s, s }; }
            // The square wave is cut by the steps: the second half of each one is quiet.
            if (plainSquare) wet = wet * (0.5 + 0.5 * std::tanh (12.0 * std::sin (2.0 * kPi * left_ / step_) * -1.0 + 6.0));

            const bool sounds = playing_ && (plainSquare ? onset_.sounding() : take_.live);
            dry_.set (sounds && on (killdry) ? 0.0 : 1.0);
            gate_ += (playing_ ? 1.0 : -1.0) / (2.0 * edge_); gate_ = std::clamp (gate_, 0.0, 1.0);
            mixer_.mix (l[i], r[i], wet * rise (gate_), dry_.next());
        }
    }

    Memory<int16_t> past_;
    Onset onset_;
    Mixer mixer_;
    Dice dice_ { 0x9D2C5680u };
    dsp::Envelope meter_;
    dsp::OnePole blur_, slew_;
    dsp::Oversampler over_;
    Glide dry_, sub_;
    Take take_, last_, caught_;
    double step_ = 6000.0, edge_ = 72.0, fade_ = 1.0, left_ = 0.0, fast_ = 1.0, back_ = -1.0, rise_ = 3.0, caughtAt_ = 0.0, since_ = 0.0, half_ = 1.0, gate_ = 0.0;
    int mode_ = 0, times_ = 4, count_ = 0, stair_ = 0;
    bool waiting_ = false, playing_ = false, high_ = false;
};
} // namespace

void addEightGlitches (Registry& r)
{
    EffectInfo i;
    i.id = "grain.eightglitches"; i.name = "Eight Glitches";
    i.reference = "Bananana Effects Mandala";
    i.note = "Eight ways to break up the sound in steps: repeats, random pieces, reverse, two that follow the pick, a square wave and pitch stairs up and down. "
             "Our own design after published descriptions, which differ from each other in details.";
    i.params = {
        timeParam ("time", "Time", 15.0, 1500.0, 125.0), percentParam ("func", "Function", 60.0), mixParam (50.0),
        choiceParam ("mode", "Mode", { "Repeat", "Random", "Reverse", "Trigger", "Square Trigger", "Square", "Up", "Down" }, 6),
        ParamSpec { "every", "Repeats", Unit::none, 1.0f, 16.0f, 4.0f }, switchParam ("hold", "Hold", false), switchParam ("play", "Glitch", true),
        switchParam ("killdry", "Mute Dry", true), percentParam ("sense", "Sensitivity", 60.0), levelParam(), noteParam(),
    };
    addGrain<EightGlitches> (r, i);
}
} // namespace mr::grain
