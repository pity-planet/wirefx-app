#pragma once
// What the two drives of this folder (FourWeirs.cpp, TwoSuns.cpp) share because their maker shares it: the way in through a field-effect
// transistor and the expander that makes the pauses quiet. And one tool: a pair of diodes, solved.
#include "Frame.h"

#include "../../core/CircuitEffect.h"
#include "../../core/Exp.h"

namespace mr::strymon
{
constexpr double kVolts = kFullScaleVolts;

// A transistor in class A: the current goes with the square of the gate voltage, and less so with a resistor at the source, which
// gives a part of the signal back. The source resistor makes a square equation, so nothing has to be searched for.
struct Fet
{
    double pinch = 2.4, back = 0.9, rest = 0.0, slope = 1.0, u0 = 0.0;      // volts; share of the source resistor at rest
    void set (double pinchOff, double source) noexcept { pinch = pinchOff; back = source; u0 = 0.55; rest = u0 * u0; slope = at (1.0e-4) / 1.0e-4; }
    // u: how far the channel is open, 0 shut, 1 at the gate that conducts. u + back (u^2 - rest) = u0 + v / pinch
    double at (double v) const noexcept { const double w = std::clamp (v / pinch, -4.0, 4.0) + u0 + back * rest, u = w <= 0.0 ? 0.0 : 2.0 * w / (1.0 + std::sqrt (1.0 + 4.0 * back * w)), o = u < 1.0 ? u : 1.0 + (u - 1.0) / (1.0 + 3.0 * (u - 1.0)); return o * o - rest; }
    double run (double v) const noexcept { return at (v) / slope; }
};

// i = c (v - before) + v / r + is (e^(v / up) - e^(-v / down)): the voltage over two diodes, a resistor and a capacitor, for a
// current that is known. Newton, from where it stood one step ago.
struct Diodes
{
    double is = 4.0e-9, up = 0.048, down = 0.048, v = 0.0, last = 0.0;
    double run (double amps, double siemens, double cap) noexcept                 // cap: farads times twice the rate
    {
        const double in = amps + last; double x = v;                              // trapezoidal: `last` carries the capacitor
        for (int k = 0; k < 8; ++k)
        {
            const double a = is * dsp::quickExp (std::min (x / up, 60.0)), b = is * dsp::quickExp (std::min (-x / down, 60.0)), f = (cap + siemens) * x + a - b - in, g = cap + siemens + a / up + b / down; double d = f / g; const double most = 2.5 * (up + down); d = std::clamp (d, -most, most); x -= d; if (std::abs (d) < 1.0e-7) break;
        }
        v = x; last = 2.0 * cap * x - last; return x;
    }
    void clear() noexcept { v = last = 0.0; }
};

// The expander of both pedals. Published: that it is a downward expander, that it takes short strokes and notes that die slowly
// alike, and that its threshold rises from noon on. Here two ears listen: a quick one for the stroke, and one that knows how
// fast this note has been dying and expects it to go on so. While the sound follows that line it is a note; when it stays level
// below the threshold it is hum, and the door closes at the pace of the note.
class Hush
{
public:
    void prepare (double fs) noexcept { fs_ = fs; ear_.highpass (fs, 85.0, 0.7); peak_ = std::exp (-1.0 / (0.024 * fs)); clear(); }
    void clear() noexcept { ear_.reset(); quick_ = 0.0; line_ = -120.0; slope_ = 0.0; gain_ = floor_ = 0.0; n_ = 0; shown_.store (0.0f, std::memory_order_relaxed); }
    void set (double part) noexcept { on_ = part > 0.001; limit_ = -74.0 + 40.0 * part; }              // dB of full scale
    void hear (double x) noexcept { const double a = std::abs (ear_.process (x)); quick_ = std::max (a, peak_ * quick_); }
    // Every kGrid samples.
    void tick() noexcept
    {
        const double now = 20.0 * std::log10 (quick_ + 1.0e-7), step = kGrid / fs_; const double rate = std::clamp ((now - line_) / step, -400.0, 4000.0); line_ = now; slope_ += (1.0 - std::exp (-step / 0.09)) * (std::min (rate, 0.0) - slope_);
        const double under = limit_ - now, dies = std::clamp (-slope_ / 12.0, 0.0, 1.0);               // 12 dB a second and more: a note that dies
        const double want = ! on_ || under <= 0.0 ? 0.0 : -std::min (78.0, under * (2.2 + 2.6 * (1.0 - dies)) + 4.0 * std::max (0.0, under - 9.0));
        const double tau = want > floor_ ? 0.0016 : 0.020 + 0.075 * dies; was_ = std::pow (10.0, 0.05 * floor_); floor_ += (1.0 - std::exp (-step / tau)) * (want - floor_); if (floor_ > -0.001) floor_ = 0.0; is_ = std::pow (10.0, 0.05 * floor_); shown_.store ((float) floor_, std::memory_order_relaxed);
    }
    double gain (int from) const noexcept { return was_ + (is_ - was_) * (from + 1) / kGrid; }
    float shown() const noexcept { return shown_.load (std::memory_order_relaxed); }
private:
    double fs_ = 48000.0, peak_ = 0.99, quick_ = 0.0, line_ = -120.0, slope_ = 0.0, limit_ = -60.0, gain_ = 0.0, floor_ = 0.0, was_ = 1.0, is_ = 1.0; int n_ = 0; bool on_ = false; dsp::Biquad ear_; std::atomic<float> shown_ { 0.0f };
};

// Both sides carry the same as a rule: then only one of them is worked out, until they differ.
template <typename Side> class Sides
{
public:
    void clear() noexcept { for (auto& s : side) s.clear(); one_ = true; alike_ = 0; }
    template <typename Fn> void run (float* l, float* r, int n, double fs, Fn&& play) noexcept
    {
        if (! std::equal (l, l + n, r)) { if (one_) { side[1] = side[0]; one_ = false; } alike_ = 0; }
        play (side[0], l, n); if (one_) { std::copy_n (l, n, r); return; }
        play (side[1], r, n); if (std::equal (l, l + n, r)) { if ((alike_ += n) > (int) fs) one_ = true; } else alike_ = 0;
    }
    std::array<Side, 2> side;
private:
    bool one_ = true; int alike_ = 0;
};
} // namespace mr::strymon
