// Hand Tape: a reel moved by hand. The place on the tape and the pitch that is heard are two
// things: a motor with inertia moves the place, and two gaps on a turning head read there at a
// rate of their own. Without pitch or time correction both agree and it is plain tape.
#include "Parts.h"

namespace mr::grain
{
namespace
{
class HandTape : public EchoBlock
{
public:
    enum Param { speed, pitch, time, random, mix, hold, overdub, overmode, direction, size, stop, stoptime, level, note };
    enum OverMode { add, replace, next };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (hold) ? kLongestTail : 0.002 * timeMs (size, note) + 0.1; }

private:
    struct Gap { double at = 0.0, age = 1.0e9; bool looped = false; };

    void setup() override
    {
        const double fs = sampleRate();
        tape_.prepare (fs, 15.0); mixer_.prepare (fs);
        motor_.prepare (fs, 45.0); tune_.prepare (fs, 15.0); pace_.prepare (fs, 15.0); pen_.prepare (fs, 5.0);
        turning_ = 0.060 * fs; seam_ = 0.005 * fs;
    }
    void clear() noexcept override
    {
        tape_.reset(); dice_.reset(); cell_.reset (1.0); gap_ = {}; which_ = 0;
        place_ = 0.0; from_ = to_ = 0.0; reel_ = 1.0; turn_ = way_ = 1.0; flip_ = 0.0; penAt_ = 0.0; fresh_ = 0.0; held_ = false; seek_ = true;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        motor_.to (value (speed), now);
        tune_.to (semitones (std::round (value (pitch))), now);
        pace_.to (100.0 / value (time), now);
        length_ = 0.001 * timeMs (size, note) * fs;
        way_ = choice (direction) == 0 ? 1.0 : (choice (direction) == 2 ? -1.0 : way_);
        chance_ = share (random); if (chance_ <= 0.0) turn_ = 1.0;
        brake_ = 1.0 / (0.001 * value (stoptime) * fs);
        mixer_.set (share (mix), value (level), 0.85, now);
        if (on (hold) != held_)
        {
            held_ = on (hold);
            if (held_) { to_ = tape_.now(); from_ = to_ - std::max (4.0 * seam_, std::min (length_, to_)); if (place_ < from_ || place_ >= to_) place_ = from_; penAt_ = 0.0; fresh_ = 0.0; }
            else seek_ = true;
        }
        const bool dub = held_ && on (overdub);
        if (dub && ! dubbing_) { penAt_ = std::clamp (place_ - from_, 0.0, to_ - from_ - 1.0); fresh_ = 0.0; }
        dubbing_ = dub;
        pen_.to (dub && choice (overmode) != next ? 1.0 : 0.0, now);
    }

    // The held stretch as a ring: its end runs into its start.
    Pair ring (double p) const noexcept
    {
        const double n = to_ - from_;
        double q = p - from_; q -= std::floor (q / n) * n;
        const Pair s = tape_.read (from_ + q);
        return q > n - seam_ ? blend (s, tape_.read (from_ + q - n), rise ((q - n + seam_) / seam_)) : s;
    }

    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const Pair in { l[i], r[i] };
            const bool renewing = dubbing_ && choice (overmode) == next && fresh_ >= 0.0;
            tape_.record (in, ! held_ || renewing);

            if (cell_.step (std::max (0.04 * sampleRate(), length_ / (1.0 + 3.0 * chance_))) && chance_ > 0.0)
            {
                constexpr double turns[] { -1.0, 2.0, 0.5, -0.5 };
                turn_ = dice_.chance (chance_) ? turns[dice_.pick (4)] : 1.0;
                if (dice_.chance (chance_)) place_ += dice_.both() * 0.5 * length_;
            }
            reel_ = on (stop) ? std::max (0.0, reel_ - brake_) : std::min (1.0, reel_ + brake_);
            const double tape = motor_.next() * turn_ * way_ * reel_, travel = tape * pace_.next(), rate = tape * tune_.next();
            place_ += travel;

            const bool alternate = choice (direction) == 1;
            if (held_)
            {
                const double span = to_ - from_;
                if (place_ >= to_ || place_ < from_)
                {
                    if (alternate) { way_ = -way_; place_ = std::clamp (2.0 * (place_ >= to_ ? to_ : from_) - place_, from_, to_ - 1.0); }
                    else place_ -= std::floor ((place_ - from_) / span) * span;
                }
                if (const double p = pen_.next(); p > 0.0)
                {
                    // Sound on sound takes a little away each time, or a long session would never stop growing.
                    tape_.overwrite (from_ + penAt_, limit (in * p), choice (overmode) == add ? 1.0 - 0.04 * p : 1.0 - p);
                    if ((penAt_ += 1.0) >= span) penAt_ = 0.0;
                }
                if (renewing && ++fresh_ >= std::max (4.0 * seam_, length_))
                {
                    const double part = (place_ - from_) / span;
                    to_ = tape_.now(); from_ = to_ - fresh_; place_ = from_ + part * fresh_;
                    fresh_ = -1.0;                                   // taken: the next press records the next one
                }
            }
            else
            {
                const double newest = tape_.now() - tape_.margin() - std::max (0.0, rate - 1.0) * turning_, eldest = newest - length_;
                if (alternate && ++flip_ >= length_) { flip_ = 0.0; way_ = -way_; place_ = newest; }
                if (seek_) { place_ = newest; seek_ = false; }
                if (place_ > newest) place_ = travel > 1.0 ? eldest : newest;
                else if (place_ < eldest) place_ = travel > 1.0 ? eldest : newest;
            }

            if (gap_[(size_t) which_].age >= 0.5 * turning_) { which_ ^= 1; gap_[(size_t) which_] = { place_, 0.0, held_ }; }
            Pair wet;
            for (auto& g : gap_)
            {
                if (g.age >= turning_) continue;
                const double x = 2.0 * g.age / turning_;
                wet += (g.looped ? ring (g.at) : tape_.read (g.at)) * rise (x < 1.0 ? x : 2.0 - x);
                g.at += rate; g.age += 1.0;
            }
            mixer_.mix (l[i], r[i], wet * std::min (1.0, 12.0 * std::abs (rate))); // a tape that stands still is silent
        }
    }

    Memory<float> tape_;
    Mixer mixer_;
    Dice dice_ { 0x5A17C0DEu };
    Pulse cell_;
    Glide motor_, tune_, pace_, pen_;
    std::array<Gap, 2> gap_ {};
    double turning_ = 2880.0, seam_ = 240.0, length_ = 24000.0, place_ = 0.0, from_ = 0.0, to_ = 0.0;
    double reel_ = 1.0, brake_ = 0.001, turn_ = 1.0, way_ = 1.0, chance_ = 0.0, flip_ = 0.0, penAt_ = 0.0, fresh_ = 0.0;
    int which_ = 0;
    bool held_ = false, seek_ = true, dubbing_ = false;
};
} // namespace

void addHandTape (Registry& r)
{
    EffectInfo i;
    i.id = "grain.handtape"; i.name = "Hand Tape";
    i.reference = "Red Panda Tensor";
    i.note = "A reel turned by hand from double speed backwards to double speed forwards, with pitch and time on knobs of their own, random turns, a held loop and a tape stop. "
             "Our own design after the published controls and ranges.";
    i.params = {
        ParamSpec { "speed", "Speed", Unit::ratio, -2.0f, 2.0f, 0.5f }, ParamSpec { "pitch", "Pitch", Unit::semitones, -24.0f, 24.0f, 0.0f },
        ParamSpec { "time", "Time Stretch", Unit::percent, 25.0f, 400.0f, 100.0f, 0.5f }, percentParam ("random", "Random", 30.0), mixParam (50.0),
        switchParam ("hold", "Hold", false), switchParam ("overdub", "Overdub", false), choiceParam ("overmode", "Overdub Mode", { "Add", "Replace", "Next Loop" }, 0),
        choiceParam ("direction", "Direction", { "Forward", "Alternate", "Reverse" }, 0), timeParam ("size", "Loop Length", 40.0, 4800.0, 600.0),
        switchParam ("stop", "Tape Stop", false), ParamSpec { "stoptime", "Stop Time", Unit::milliseconds, 50.0f, 3000.0f, 600.0f, 0.5f }, levelParam(), noteParam(),
    };
    addGrain<HandTape> (r, i);
}
} // namespace mr::grain
