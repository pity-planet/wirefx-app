// A phase-locked loop for a guitar. The string is turned into a square wave; an
// oscillator is pulled by a phase detector until, divided by a whole number, it runs
// in step with it; a counter behind makes a tone below. Nothing in it is a pitch
// shifter: between two notes the oscillator has to travel, and one hears it.
//
//   string -> gain -> trigger -+-> square                                     level 1
//                              +-> detector -> loop filter -> oscillator ---> level 2
//                                     ^------ divided by "Times" ------+
//                                                                      +-> / "Over" --> level 3
#include "Pedal.h"
#include "Shapers.h"

namespace mr::fuzz
{
namespace
{
enum Role { preamp, trigger, square, multiplier, divider, times, over, turnMultiplier, turnDivider, speed, lag, response, track, volume };

class TetherVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 2.0;

    void prepare (double rate, double fs) noexcept
    {
        rate_ = rate;
        bottom_.set (fs, 45.0); top_.lowpass (fs, 900.0, 0.707); out_.set (fs, 25.0); air_.lowpass (fs, 7500.0, 0.6);
        fall_ = std::exp (-1.0 / (0.040 * rate));
        settle();
    }
    void reset() noexcept
    {
        bottom_.reset(); top_.reset(); out_.reset(); air_.reset();
        for (auto* w : { &one_, &two_, &three_ }) w->reset (-1.0);
        peak_ = last_ = control_ = smooth_ = phase_ = 0.0;
        high_ = upper_ = lower_ = false; state_ = count_ = under_ = 0;
    }
    void control (int role, double value) noexcept
    {
        const double x = fraction (value), loud = circuit::taperFraction (Taper::audio, x);
        switch (role)
        {
            case preamp:         gain_ = dsp::dbToGain (10.0 + 4.0 * value); break;
            case trigger:        offset_ = 0.16 * (value - 5.0); break;
            case square:         level_[0] = loud; break;
            case multiplier:     level_[1] = loud; break;
            case divider:        level_[2] = loud; break;
            case times:          times_ = (int) value + 1; break;
            case over:           over_ = (int) value + 1; break;
            case turnMultiplier: sign_[0] = value > 0.5 ? -1.0 : 1.0; break;
            case turnDivider:    sign_[1] = value > 0.5 ? -1.0 : 1.0; break;
            case speed:          fast_ = value > 0.5; settle(); break;
            case lag:            lagSeconds_ = between (0.0004, 0.12, x); settle(); break;
            case response:       seconds_ = between (0.012, 1.0, x); settle(); break;
            case track:          grip_ = between (0.12, 1.3, x); settle(); break;
            case volume:         volume_ = 0.5 * loud; break;
        }
    }
    double before (double x) noexcept { return top_.process (bottom_.high (x)) * gain_; }

    double tick (double x) noexcept
    {
        // What the operational amplifier leaves of it, moved by Trigger.
        const double y = x / std::sqrt (1.0 + x * x) + 0.0, was = last_;
        last_ = y;
        peak_ = std::max (std::abs (y), peak_ * fall_);
        double jump = 0.0, since = 0.0, charge = (double) state_;
        // Schmitt trigger. Its width follows the strength of the note, so that overtones
        // count less than they would in the original.
        const double middle = offset_ * peak_, half = 0.30 * peak_ + kFloor;
        bool edge = false;
        if (high_ ? y < middle - half : y > middle + half)
        {
            const double at = high_ ? middle - half : middle + half;
            since = std::abs (y - was) > 1.0e-12 ? std::clamp ((y - at) / (y - was), 0.0, 1.0) : 0.0;
            high_ = ! high_; edge = high_; jump = high_ ? 2.0 : -2.0;
        }
        const double first = one_ (high_ ? 1.0 : -1.0, jump, since);
        if (edge) { const int next = std::min (state_ + 1, 1); charge += (next - state_) * since; state_ = next; }

        // The oscillator, `times_` cycles for one of the string.
        const double speedNow = std::max (smooth_ + push_ * (double) state_, 0.0) * kHighest * times_;
        double second = upper_ ? 1.0 : -1.0, third = lower_ ? 1.0 : -1.0, step2 = 0.0, since2 = 0.0, step3 = 0.0, since3 = 0.0;
        if (speedNow > kLowest)
        {
            const double d = std::min (speedNow, kFastest) / rate_;
            phase_ += d;
            if (! upper_ && phase_ >= 1.0)
            {
                phase_ -= 1.0; since2 = phase_ / d; upper_ = true; step2 = 2.0; second = 1.0;
                if (++count_ >= times_)
                {
                    count_ = 0;
                    const int next = std::max (state_ - 1, -1); charge += (next - state_) * since2; state_ = next;
                    // The counter behind: high for the first half of its round.
                    if (++under_ >= over_) under_ = 0;
                    const bool up = over_ == 1 ? ! lower_ : under_ < (over_ + 1) / 2;
                    if (up != lower_) { lower_ = up; since3 = since2; step3 = up ? 2.0 : -2.0; third = up ? 1.0 : -1.0; }
                }
            }
            else if (upper_ && phase_ >= 0.5) { since2 = (phase_ - 0.5) / d; upper_ = false; step2 = -2.0; second = -1.0; }
        }
        // Up pulls towards the supply, down towards ground, between two pulses it holds.
        control_ += charge_ * (charge > 0.0 ? charge * (1.0 - control_) : charge * control_);
        control_ = std::clamp (control_, 0.0, 1.0);
        smooth_ += drag_ * (control_ - smooth_);
        if (state_ < 0 && control_ < 1.0e-9) control_ = 0.0;
        // Counted from their lower side, where all three rest: silence is silence from the first sample on, whatever the levels say.
        return level_[0] * (first + 1.0) + level_[1] * sign_[0] * (two_ (second, step2, since2) + 1.0) + level_[2] * sign_[1] * (three_ (third, step3, since3) + 1.0);
    }
    double after (double y) noexcept { return volume_ * air_.process (out_.high (y)); }

private:
    static constexpr double kHighest = 1600.0;               // of the string, in hertz
    static constexpr double kFastest = 12000.0, kLowest = 18.0, kFloor = 0.012;

    void settle() noexcept
    {
        const double seconds = seconds_ * (fast_ ? 0.2 : 1.0);
        charge_ = 1.0 / (seconds * rate_);
        drag_ = 1.0 - std::exp (-1.0 / (lagSeconds_ * rate_));
        push_ = 2.0 * grip_ / std::sqrt (kHighest * seconds);
    }

    double rate_ = 384000.0, gain_ = 10.0, offset_ = 0.0, level_[3] { 0.3, 0.3, 0.3 }, sign_[2] { 1.0, 1.0 }, volume_ = 0.5;
    double seconds_ = 0.1, lagSeconds_ = 0.001, grip_ = 0.7, charge_ = 0.0, drag_ = 1.0, push_ = 0.0, fall_ = 1.0;
    double peak_ = 0.0, last_ = 0.0, control_ = 0.0, smooth_ = 0.0, phase_ = 0.0;
    int times_ = 2, over_ = 2, state_ = 0, count_ = 0, under_ = 0;
    bool high_ = false, upper_ = false, lower_ = false, fast_ = true;
    JumpRounder one_, two_, three_;
    dsp::OnePole bottom_, out_;
    dsp::Biquad top_, air_;
};

std::vector<std::string> ratios (const char* sign)
{
    std::vector<std::string> all;
    for (int n = 1; n <= 10; ++n) all.push_back (sign + std::to_string (n));
    return all;
}
} // namespace

void addTether (Registry& r)
{
    addPedal<TetherVoice> (r, Method::behavioural, "fuzz.tether", "Tether Harmonic Fuzz", "Schumann PLL (Electronics PLL Analog Harmonizer)",
        "A real phase-locked loop: comparator, phase and frequency detector, loop filter, oscillator and counters, all in time steps of a few microseconds. "
        "Structure and the job of each control follow a paper on the original and the panel of a later pedal of its kind. Single notes only; chords make it search. "
        "Guesses: the time constants, ratios up to ten, that the lower tone is taken from the oscillator, and a trigger whose width follows the strength of the note, which tracks better than the original's.",
        { dial (preamp, "preamp", "Preamp", 6.0f), dial (trigger, "trigger", "Trigger", 5.0f), dial (square, "square", "Square Wave", 6.0f), dial (multiplier, "multiplier", "Multiplier", 6.0f), dial (divider, "divider", "Divider", 6.0f),
          choice (times, "times", "Multiply by", ratios ("x "), 2.0f), choice (over, "over", "Divide by", ratios ("/ "), 1.0f), onOff (turnMultiplier, "turnM", "Turn Multiplier", 0.0f), onOff (turnDivider, "turnD", "Turn Divider", 0.0f),
          choice (speed, "speed", "Loop Speed", { "Slow", "Fast" }, 1.0f), dial (lag, "lag", "Lag Time", 2.0f), dial (response, "response", "Response", 4.0f), dial (track, "track", "Loop Track", 7.0f),
          dial (volume, "volume", "Volume", 5.0f), direct() });
}
} // namespace mr::fuzz
