// Three Heads: one endless tape under one recording head and up to three playing heads.
// Each playing head runs at its own speed and direction inside a stretch of the tape and is
// set back by its length when it leaves it. A sequencer can change the speeds in steps.
#include "Parts.h"

namespace mr::grain
{
namespace
{
class ThreeHeads : public EchoBlock
{
public:
    enum Param { speed1, speed2, speed3, length, feedback, mix, mode, random, record, hold, quantize, level1, level2, level3, tone, modrate, moddepth,
                 trigger, jump, steps, steprate, vary, width, level, note };
    enum Mode { echo, slices, heads };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (hold) || held_ ? kLongestTail : 0.004 * timeMs (length, note) + 20.0 * share (feedback); }

private:
    struct Head { double at = 0.0, old = 0.0, fade = 1.0, turn = 1.0; Glide speed, gain; };

    void setup() override
    {
        const double fs = sampleRate();
        tape_.prepare (fs, 26.0); onset_.prepare (fs); mixer_.prepare (fs); lfo_.prepare (fs);
        for (auto& h : head_) { h.speed.prepare (fs, 15.0); h.gain.prepare (fs, 10.0); }
        for (auto* g : { &back_, &add_ }) g->prepare (fs, 8.0);
        splice_ = 1.0 / (0.005 * fs);
    }
    void clear() noexcept override
    {
        tape_.reset(); onset_.reset(); lfo_.reset(); step_.reset(); dice_.reset();
        for (auto& h : head_) { h.at = h.old = 0.0; h.fade = 1.0; h.turn = 1.0; }
        for (auto& f : dull_) f.reset();
        from_ = to_ = 0.0; left_ = 0.0; pressed_ = held_ = false; start_ = pressedAt_ = 0.0; clock_ = 0.0; dubAt_ = 0.0; side_ = 0.0; last_ = {};
    }
    double tuned (double s) const noexcept
    {
        const double a = std::abs (s);
        if (choice (quantize) == 0) return s;
        if (a < 0.2) return 0.0;
        if (choice (quantize) == 1) return std::copysign (semitones (std::round (12.0 * std::log2 (a))), s);
        constexpr double grid[] { 0.25, 0.375, 0.5, 0.75, 1.0, 1.5, 2.0 };
        double best = 0.25;
        for (double g : grid) if (std::abs (g - a) < std::abs (best - a)) best = g;
        return std::copysign (best, s);
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        mode_ = choice (mode);
        for (int k = 0; k < 3; ++k)
        {
            auto& h = head_[(size_t) k];
            h.speed.to (tuned (value (speed1 + k)), now);
            const bool used = k == 0 || mode_ == heads;
            h.gain.to (used && value (level1 + k) > -59.9 ? dsp::dbToGain (value (level1 + k)) : 0.0, now);
        }
        long_ = 0.001 * timeMs (length, note) * fs;
        back_.to (0.98 * share (feedback), now);
        for (auto& f : dull_) f.set (fs, value (tone));
        lfo_.setRate (value (modrate)); swing_ = share (moddepth);
        onset_.set (share (trigger)); listening_ = value (trigger) > 0.5; hop_ = 0.001 * value (jump) * fs;
        stepping_ = choice (steps); stepLength_ = fs / value (steprate);
        if (stepping_ == 0) for (auto& h : head_) h.turn = 1.0;
        wide_ = share (width);
        constexpr double trims[] { 0.9, 0.9, 0.6 };
        mixer_.set (share (mix), value (level), trims[mode_], now);
        if (on (record) != pressed_)
        {
            pressed_ = on (record);
            if (pressed_) { pressedAt_ = clock_; dubAt_ = 0.0; if (! held_) start_ = tape_.now(); }
            else if (clock_ - pressedAt_ < 0.15 * fs) { held_ = false; left_ = 0.0; }  // a tap gives the tape back to the player
            else if (! held_)
            {
                held_ = true; to_ = tape_.now(); from_ = std::max (start_, to_ - (mode_ == slices ? 4.0 : 8.0) * fs); left_ = 0.0;
                for (auto& h : head_) move (h, h.speed.value() < 0.0 ? to_ : from_);
            }
        }
        add_.to (pressed_ && held_ ? 1.0 : 0.0, now);
    }

    static void move (Head& h, double place) noexcept { if (h.fade >= 1.0) { h.old = h.at; h.fade = 0.0; } h.at = place; }
    // One sample of a head that has to stay between two places.
    Pair turnHead (Head& h, double from, double to, double speed) noexcept
    {
        h.at += speed; h.old += speed;
        if (h.fade >= 1.0)
        {
            const double span = to - from;
            if (h.at > to) move (h, h.at - to > span ? from : h.at - span);
            else if (h.at < from) move (h, from - h.at > span ? to : h.at + span);
        }
        Pair s = tape_.read (h.at);
        if (h.fade < 1.0) { h.fade = std::min (1.0, h.fade + splice_); s = blend (tape_.read (h.old), s, rise (h.fade)); }
        return s * (h.gain.next() * std::min (1.0, 12.0 * std::abs (speed)));   // a standing head is silent
    }
    // The end is kept this far behind the recording head, so a fast head never overtakes it while it is set back.
    double guard (double speed) const noexcept { return tape_.margin() + std::max (0.0, speed - (still_ ? 0.0 : 1.0)) * 1.2 / splice_; }

    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const Pair in { l[i], r[i] };
            const bool hit = onset_.step (in);
            clock_ += 1.0;
            still_ = held_ || on (hold);
            const Pair feed { dull_[0].low (last_.l), dull_[1].low (last_.r) };
            const double back = back_.next(), add = add_.next();
            // In the modes with a stretch of tape the feedback writes the heads' sound into the next one.
            tape_.record (limit (in + feed * (mode_ == echo ? back : 0.45 * back)), ! still_);
            if (add > 0.0 && held_) { tape_.overwrite (from_ + dubAt_, in * add, 1.0); if ((dubAt_ += 1.0) >= to_ - from_) dubAt_ = 0.0; }

            if (stepping_ > 0 && step_.step (stepLength_))
            {
                constexpr double turns[] { 0.5, 2.0, -1.0, 1.5, -0.5, 0.75 };
                for (int k = 0; k < 3; ++k) if (k >= 3 - stepping_) head_[(size_t) k].turn = dice_.chance (0.15 + 0.85 * share (vary)) ? turns[dice_.pick (6)] : 1.0;
            }
            const double sway = 1.0 + swing_ * lfo_.next();
            double speed[3];
            for (int k = 0; k < 3; ++k) speed[k] = std::clamp (head_[(size_t) k].speed.next() * head_[(size_t) k].turn, -4.0, 4.0) * sway;

            Pair wet;
            if (mode_ == echo)
            {
                // The stretch moves with the recording head: slow and backward heads drift away from it and are set back.
                const double end = (held_ ? to_ : tape_.now()) - guard (speed[0]), span = held_ ? to_ - from_ : long_;
                if (listening_ && hit) move (head_[0], end - std::fmod (std::abs (end - head_[0].at) + hop_, span));
                wet = turnHead (head_[0], end - span, end, speed[0]);
            }
            else if (mode_ == slices)
            {
                auto& h = head_[0];
                if ((left_ -= 1.0) <= 0.0)
                {
                    const double size = std::max (0.012 * fs, long_), end = held_ ? to_ : tape_.now(), room = held_ ? to_ - from_ : std::min (4.0 * fs, tape_.now());
                    const double used = std::min (room, size * std::abs (speed[0]) + guard (speed[0]));
                    const double away = dice_.unit() * share (random) * std::max (0.0, room - used);
                    const double start = held_ ? from_ + away : end - used - away;
                    move (h, speed[0] < 0.0 ? start + used - tape_.margin() : start);
                    left_ = size; side_ = 0.8 * dice_.both();
                }
                wet = panned (turnHead (h, -1.0e15, 1.0e15, speed[0]), side_ * wide_ * share (random));
            }
            else
            {
                if (! still_ && (left_ -= 1.0) <= 0.0)
                {
                    // Nobody recorded a phrase: the heads take what was played last and start again together.
                    left_ = long_; to_ = tape_.now() - 0.012 * fs; from_ = to_ - long_;
                    for (int k = 0; k < 3; ++k) move (head_[(size_t) k], speed[k] < 0.0 ? to_ : from_);
                }
                for (int k = 0; k < 3; ++k)
                    if (auto& h = head_[(size_t) k]; h.gain.moving() || h.gain.value() > 0.0)
                        wet += panned (turnHead (h, from_, to_, speed[k]), (k - 1) * 0.85 * wide_);
            }
            last_ = wet;
            mixer_.mix (l[i], r[i], wet);
        }
    }

    Memory<float> tape_;
    Onset onset_;
    Mixer mixer_;
    Pulse step_;
    Dice dice_ { 0x3C6EF372u };
    dsp::Lfo lfo_;
    std::array<dsp::OnePole, 2> dull_;
    std::array<Head, 3> head_;
    Glide back_, add_;
    Pair last_;
    double splice_ = 0.01, long_ = 1000.0, from_ = 0.0, to_ = 0.0, start_ = 0.0, left_ = 0.0, side_ = 0.0, wide_ = 1.0;
    double swing_ = 0.0, hop_ = 0.0, stepLength_ = 1000.0, clock_ = 0.0, pressedAt_ = 0.0, dubAt_ = 0.0;
    int mode_ = 0, stepping_ = 0;
    bool pressed_ = false, held_ = false, still_ = false, listening_ = false;
};
} // namespace

void addThreeHeads (Registry& r)
{
    EffectInfo i;
    i.id = "grain.threeheads"; i.name = "Three Heads";
    i.reference = "Montreal Assembly Count to 5";
    i.note = "Three playing heads with their own speed and direction on one tape, a single echoing head, or random slices of the tape. "
             "Our own design after the published modes and controls; the range of the speeds is our choice. Hold Record to catch a phrase, tap it to let go.";
    const auto speed = [] (const char* id, const char* name, float def) { return ParamSpec { id, name, Unit::ratio, -2.0f, 2.0f, def }; };
    i.params = {
        speed ("speed1", "Speed 1", 0.5f), speed ("speed2", "Speed 2", -1.0f), speed ("speed3", "Speed 3", 2.0f),
        timeParam ("length", "Length", 16.0, 8000.0, 500.0, 0.35), percentParam ("feedback", "Feedback", 45.0), mixParam (50.0),
        choiceParam ("mode", "Mode", { "Echo Head", "Random Slices", "Three Heads" }, 2), percentParam ("random", "Random", 60.0),
        switchParam ("record", "Record", false), switchParam ("hold", "Hold", false), choiceParam ("quantize", "Speed Steps", { "Off", "Semitones", "Octaves and Fifths" }, 1),
        decibelParam ("level1", "Level 1", -60.0, 6.0, 0.0), decibelParam ("level2", "Level 2", -60.0, 6.0, 0.0), decibelParam ("level3", "Level 3", -60.0, 6.0, -3.0),
        hertzParam ("tone", "Feedback Tone", 300.0, 20000.0, 7000.0, 0.35), hertzParam ("modrate", "Mod Rate", 0.05, 10.0, 0.5, 0.35, true), percentParam ("moddepth", "Mod Depth", 0.0),
        percentParam ("trigger", "Trigger", 0.0), timeParam ("jump", "Trigger Jump", 0.0, 2000.0, 250.0),
        choiceParam ("steps", "Sequencer", { "Off", "Head 3", "Heads 2 and 3", "All Heads" }, 0), hertzParam ("steprate", "Step Rate", 0.25, 16.0, 4.0, 0.4, true),
        percentParam ("vary", "Step Variety", 50.0), percentParam ("width", "Width", 100.0), levelParam(), noteParam(),
    };
    addGrain<ThreeHeads> (r, i);
}
} // namespace mr::grain
