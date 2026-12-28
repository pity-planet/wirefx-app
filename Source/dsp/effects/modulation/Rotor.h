#pragma once
// What turns in a rotary cabinet: the rotor with its inertia, and the sound outlet
// that moves on a circle in front of two microphones, with the walls around it.

#include "Voices.h"

#include <atomic>

namespace mr::modulation::parts
{
// A mass on a belt. Far from the speed of its motor the belt slips and pulls with
// constant force; within `slip` hertz the difference dies away exponentially.
class Rotor
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; turn_.prepare (sampleRate); }
    void reset (double hz, double at = 0.0) noexcept { turn_.reset(); start_ = at; hz_ = hz; turn_.setHz (hz); }
    // Seconds to 90 % of a change of `change` hertz.
    void times (double rise, double fall, double change, double slipShare) noexcept
    {
        // The slipping part takes (1 / share - 1) time constants, the rest ln (10 share).
        slip_ = slipShare * change;
        const double constants = 1.0 / slipShare - 1.0 + std::log (10.0 * slipShare);
        up_ = 1.0 - std::exp (-constants / (rise * fs_)); down_ = 1.0 - std::exp (-constants / (fall * fs_));
    }
    void advance (double motorHz) noexcept
    {
        const double gap = motorHz - hz_;
        hz_ += (gap > 0.0 ? up_ : down_) * std::clamp (gap, -slip_, slip_);
        turn_.setHz (hz_);
        turn_.advance();
    }
    double turns() const noexcept { return start_ + turn_.at(); }
    double hz() const noexcept    { return hz_; }

private:
    Phase turn_;
    double fs_ = 48000.0, hz_ = 0.0, start_ = 0.0, up_ = 1.0, down_ = 1.0, slip_ = 1.0;
};

// Turns per minute for the display, written once per block.
template <size_t N>
struct Tacho
{
    void show (size_t i, double hz) noexcept { rpm[i].store ((float) (60.0 * hz), std::memory_order_relaxed); }
    float read (int i) const noexcept { return i >= 0 && i < (int) N ? rpm[(size_t) i].load (std::memory_order_relaxed) : 0.0f; }
    std::array<std::atomic<float>, N> rpm {};
};

// How an outlet sounds from the side and from behind. `back` and `trebleBack` are
// amplitudes against the front, the second one on top of the first above `corner`.
struct Outlet { double radius, back, trebleBack, corner; };

// The outlet, or its mirror image in a wall. Metres from the axis: x to the right, y to
// the front, z above the microphones. A negative sign turns the picture around.
struct Mirror { double x, y, z, signX, signY, level; };

// One outlet seen from two microphones, directly and by way of the walls. Every path has
// a length, a level that falls with it and with the angle, and a treble of its own.
template <int Paths>
class Radiator
{
public:
    static constexpr double kSound = 343.0;           // metres per second
    static constexpr double kNearest = 0.4;           // metres: just outside a box

    void prepare (double sampleRate, const Outlet& outlet, const std::array<Mirror, Paths>& paths)
    {
        fs_ = sampleRate; outlet_ = outlet; paths_ = paths;
        line_.prepare ((int) (0.02 * sampleRate));
        dark_ = 1.0 - std::exp (-2.0 * kPi * outlet.corner / sampleRate);
    }
    // Microphones at `distance` metres from the axis, `degrees` apart, seen from the front.
    // `depth` 0..1 shrinks the circle and the difference between front and back. That
    // difference also shrinks with the distance, as the room fills in what faces away.
    void place (double distance, double degrees, double depth) noexcept
    {
        const double half = 0.5 * degrees * kPi / 180.0;
        micX_[0] = -distance * std::sin (half); micX_[1] = -micX_[0]; micY_ = distance * std::cos (half);
        depth_ = depth;
        facing_ = depth * (1.0 - 0.5 * std::max (0.0, 1.0 - kNearest / distance));
        // A microphone beside the box no longer sees the inside of the wall it has passed.
        for (size_t m = 0; m < 2; ++m)
            for (size_t k = 0; k < Paths; ++k) seen_[m][k] = paths_[k].x == 0.0 ? 1.0 : std::clamp (1.0 - 2.0 * micX_[m] / paths_[k].x, 0.0, 1.0);
        const double z = paths_[0].z;
        straight_ = std::sqrt (distance * distance + z * z);
        nearest_ = std::sqrt ((distance - outlet_.radius) * (distance - outlet_.radius) + z * z);
        // Equal power over a turn, whatever the distance: the paths taken as unrelated.
        double power = 0.0;
        constexpr int kAngles = 16;
        for (int a = 0; a < kAngles; ++a)
            for (size_t k = 0; k < Paths; ++k) { const Path p = path (0, k, std::sin (2.0 * kPi * a / kAngles), std::cos (2.0 * kPi * a / kAngles)); power += std::pow (p.level * (0.5 + 0.5 * p.treble), 2.0) / kAngles; }
        even_ = 1.0 / std::sqrt (power);
    }
    void reset (double turns) noexcept
    {
        line_.reset();
        for (auto& mic : now_) for (auto& t : mic) t.low = 0.0;
        count_ = 0;
        aim (turns);
        for (auto& mic : now_) for (auto& t : mic) { t.delay += t.delayStep * kEvery; t.level += t.levelStep * kEvery; t.treble += t.trebleStep * kEvery; }
        aim (turns);
    }
    // One sample in; adds what the microphones hear to `left` and `right`.
    void process (double x, double turns, double& left, double& right) noexcept
    {
        if (count_ == 0) aim (turns);
        count_ = (count_ + 1) % kEvery;
        line_.push (x + 1.0e-30);                     // silence that is no subnormal number
        double out[2] { 0.0, 0.0 };
        for (size_t m = 0; m < 2; ++m)
            for (Tap& t : now_[m])
            {
                t.delay += t.delayStep; t.level += t.levelStep; t.treble += t.trebleStep;
                const double v = line_.read (t.delay);
                t.low += dark_ * (v - t.low);
                out[m] += t.level * (t.low + t.treble * (v - t.low));
            }
        left += out[0]; right += out[1];
    }
    // For the tests: the straight path as it is now.
    double seconds (int mic) const noexcept { return (now_[(size_t) mic][0].delay - kSpare) / fs_ + nearest_ / kSound; }

private:
    static constexpr int kEvery = 8;                  // samples between two looks at the geometry
    static constexpr double kSpare = 1.5;             // samples the cubic needs
    struct Path { double metres, level, treble; };
    struct Tap { double delay = kSpare, level = 0.0, treble = 1.0, delayStep = 0.0, levelStep = 0.0, trebleStep = 0.0, low = 0.0; };

    Path path (size_t mic, size_t k, double s, double c) const noexcept
    {
        const Mirror& m = paths_[k];
        const double r = outlet_.radius * depth_, fx = m.signX * s, fy = m.signY * c; // the way the outlet faces
        const double dx = micX_[mic] - m.x - r * fx, dy = micY_ - m.y - r * fy, d = std::sqrt (dx * dx + dy * dy + m.z * m.z);
        const double front = 0.5 + 0.5 * facing_ * (dx * fx + dy * fy) / d;            // 1 towards the microphone, 0 away from it
        return { d, seen_[mic][k] * m.level * straight_ / d * (outlet_.back + (1.0 - outlet_.back) * front), outlet_.trebleBack + (1.0 - outlet_.trebleBack) * front };
    }
    void aim (double turns) noexcept
    {
        const double s = std::sin (2.0 * kPi * turns), c = std::cos (2.0 * kPi * turns);
        for (size_t m = 0; m < 2; ++m)
            for (size_t k = 0; k < Paths; ++k)
            {
                const Path p = path (m, k, s, c);
                Tap& t = now_[m][k];
                t.delayStep = (kSpare + std::max (0.0, p.metres - nearest_) / kSound * fs_ - t.delay) / kEvery;
                t.levelStep = (even_ * p.level - t.level) / kEvery;
                t.trebleStep = (p.treble - t.treble) / kEvery;
            }
    }

    dsp::DelayLine line_;
    Outlet outlet_ { 0.15, 0.4, 0.35, 2500.0 };
    std::array<Mirror, Paths> paths_ {};
    std::array<std::array<Tap, Paths>, 2> now_ {};
    std::array<std::array<double, Paths>, 2> seen_ {};
    std::array<double, 2> micX_ {};
    double fs_ = 48000.0, micY_ = 1.0, depth_ = 1.0, facing_ = 1.0, straight_ = 1.0, nearest_ = 1.0, even_ = 1.0, dark_ = 1.0;
    int count_ = 0;
};

// --- cabinets ----------------------------------------------------------------------------------
constexpr double kInch = 0.0254;

struct Box
{
    double width, depth, horn, drum, microphones; // metres; the last three are heights above the floor

    // Straight, back wall, both side walls, floor. How much each gives back is a choice.
    std::array<Mirror, 5> hornPaths() const noexcept
    {
        const double z = horn - microphones, floor = horn + microphones;
        return { { { 0.0, 0.0, z, 1.0, 1.0, 1.0 }, { 0.0, -depth, z, 1.0, -1.0, 0.5 }, { -width, 0.0, z, -1.0, 1.0, 0.35 }, { width, 0.0, z, -1.0, 1.0, 0.35 }, { 0.0, 0.0, floor, 1.0, 1.0, 0.35 } } };
    }
    std::array<Mirror, 3> drumPaths() const noexcept
    {
        return { { { 0.0, 0.0, drum - microphones, 1.0, 1.0, 1.0 }, { 0.0, -depth, drum - microphones, 1.0, -1.0, 0.5 }, { 0.0, 0.0, drum + microphones, 1.0, 1.0, 0.5 } } };
    }
};
// Boxes of 41 and 33 inches, with the rotors 5 inches below the lid and 12 above the floor.
inline constexpr Box kTallBox { 29.0 * kInch, 20.5 * kInch, 36.0 * kInch, 12.0 * kInch, 24.0 * kInch };
inline constexpr Box kShortBox { 29.0 * kInch, 20.5 * kInch, 28.0 * kInch, 12.0 * kInch, 20.0 * kInch };

// The horn's mouth 0.15 m from the axis. From behind it loses level at every frequency and
// more in the treble. The drum is a scoop in foam: a shorter way, mostly a change of level.
inline constexpr Outlet kHornOutlet { 0.15, 0.4, 0.35, 2500.0 }, kDrumOutlet { 0.10, 0.4, 0.3, 500.0 };

// From just outside the box to two metres.
inline double micMetres (double percent) noexcept { return Radiator<1>::kNearest * std::pow (5.0, percent / 100.0); }

// Passive crossover: a coil and a capacitor for each driver of 16 ohms.
struct Crossover
{
    static constexpr double kOhms = 16.0;
    static double corner (double henries, double farads) noexcept { return 1.0 / (2.0 * kPi * std::sqrt (henries * farads)); }
    static double quality (double henries, double farads) noexcept { return kOhms * std::sqrt (farads / henries); }
    void prepare (double sampleRate) noexcept
    {
        low.lowpass (sampleRate, corner (5.2e-3, 12.5e-6), quality (5.2e-3, 12.5e-6));
        high.highpass (sampleRate, corner (3.2e-3, 7.8e-6), quality (3.2e-3, 7.8e-6));
        reset();
    }
    void reset() noexcept { low.reset(); high.reset(); }
    dsp::Biquad low, high;
};

// Horn and drum behind their crossover filters, up to the microphones.
class HornAndDrum
{
public:
    void prepare (double sampleRate, const Box& box)
    {
        horn_.prepare (sampleRate, kHornOutlet, box.hornPaths()); drum_.prepare (sampleRate, kDrumOutlet, box.drumPaths());
        driver_.lowpass (sampleRate, 7000.0, 0.8); cone_.highpass (sampleRate, 45.0, 0.7);
        split_.prepare (sampleRate); split_.set (200.0);
    }
    void place (double metres, double degrees, double depth) noexcept { horn_.place (metres, degrees, depth); drum_.place (metres, degrees, depth); }
    void reset (double hornTurns, double drumTurns) noexcept { horn_.reset (hornTurns); drum_.reset (drumTurns); driver_.reset(); cone_.reset(); split_.reset(); }
    // The drum turns the other way. Its rotor does nothing to sound longer than itself.
    void process (double horn, double drum, double hornTurns, double drumTurns, double& left, double& right) noexcept
    {
        const auto b = split_.process (cone_.process (drum));
        left += b.low; right += b.low;
        drum_.process (b.high, -drumTurns, left, right);
        horn_.process (driver_.process (horn), hornTurns, left, right);
    }
    const Radiator<5>& horn() const noexcept { return horn_; }
    const Radiator<3>& drum() const noexcept { return drum_; }

private:
    Radiator<5> horn_;
    Radiator<3> drum_;
    dsp::Biquad driver_, cone_;
    BandSplit split_;
};
} // namespace mr::modulation::parts
