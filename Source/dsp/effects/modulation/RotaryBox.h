#pragma once
// The wood around the rotors: what stands between the boards of a cabinet for a few
// hundredths of a second, and what the boards themselves add. Each cabinet has its own.

#include "Voices.h"

namespace mr::modulation::parts
{
// Four ways between the boards, joined so that every one feeds the others.
class WoodBox
{
public:
    struct Boards { std::array<double, 4> metres; double seconds, dark, level; };   // there and back; to -60 dB; hertz; gain

    void prepare (double sampleRate, const Boards& b)
    {
        for (size_t i = 0; i < 4; ++i)
        {
            const double time = b.metres[i] / 343.0;
            length_[i] = std::max (2, (int) (time * sampleRate));
            keep_[i] = std::pow (10.0, -3.0 * time / b.seconds);
            line_[i].prepare (length_[i] + 4);
            soak_[i].set (sampleRate, b.dark);
        }
        level_ = b.level;
        reset();
    }
    void reset() noexcept { for (auto& l : line_) l.reset(); for (auto& s : soak_) s.reset(); }
    // Adds to both microphones; `apart` 0..1 is how different they hear it.
    void process (double x, double apart, double& left, double& right) noexcept
    {
        std::array<double, 4> y {};
        double sum = 0.0;
        for (size_t i = 0; i < 4; ++i) { y[i] = keep_[i] * soak_[i].low (line_[i].tap (length_[i] - 1)); sum += y[i]; }
        for (size_t i = 0; i < 4; ++i) line_[i].push (x + y[i] - 0.5 * sum + 1.0e-30);
        const double both = level_ * (y[0] - y[2] + 0.5 * (y[1] + y[3])), side = level_ * apart * (y[1] - y[3] + 0.5 * (y[0] + y[2]));
        left += both + side; right += both - side;
    }

private:
    std::array<dsp::DelayLine, 4> line_;
    std::array<dsp::OnePole, 4> soak_;
    std::array<int, 4> length_ {};
    std::array<double, 4> keep_ {};
    double level_ = 0.2;
};

// Three broad humps and dips of a box or a driver, one behind the other.
class Voicing
{
public:
    struct Hump { double hertz, q, db; };
    void prepare (double sampleRate, const std::array<Hump, 3>& humps) noexcept
    {
        for (size_t i = 0; i < 3; ++i) part_[i].peak (sampleRate, std::min (humps[i].hertz, 0.45 * sampleRate), humps[i].q, humps[i].db);
        reset();
    }
    void reset() noexcept { for (auto& p : part_) p.reset(); }
    double process (double x) noexcept { for (auto& p : part_) x = p.process (x); return x; }
private:
    std::array<dsp::Biquad, 3> part_;
};
} // namespace mr::modulation::parts
