#pragma once
// Three ways in which an amplifier of the sixties got louder and softer. The maker has the same three in two pedals, Flint
// and the Vintage Trem of Mobius, and so they are one piece of code here. Published: how each works (white paper on amplifier
// tremolos), not a single figure; all figures are ours.
//
//   Harmonic   two valves, one behind a low-pass and one behind a high-pass; the oscillator pushes their grids in opposite
//              directions, and each band rides up and down the bent curve of its valve
//   Tube       the bias of a push-pull pair: cold, it hardly passes anything and bites where the halves meet; hot, it is louder;
//              the supply gives way when the pair draws much
//   Photo      a neon bulb that fires at one voltage and goes out at a lower one, and a cell that is quick to see it
#include "Frame.h"

namespace mr::strymon
{
// Asked for with a phase; gives -1..1. A phase-shift oscillator: a sine that is a little fuller at the bottom.
inline double throb (double p) noexcept { return (wave (p) + 0.11 * std::cos (4.0 * kPi * p)) / 1.06; }

class HarmonicTremolo
{
public:
    void prepare (double fs) { static const Valve v (300.0, 220.0e3, 2.7e3, 220.0e3); valve_ = &v; for (auto& s : side_) { s.low.set (fs, 560.0); s.high.set (fs, 830.0); s.flat.set (fs, 28.0); s.under.setFactor (2); s.over.setFactor (2); } clear(); }
    void clear() noexcept { for (auto& s : side_) { s.low.reset(); s.high.reset(); s.flat.reset(); s.under.reset(); s.over.reset(); } }
    double run (size_t c, double x, double p, double depth, double drive) noexcept
    {
        auto& s = side_[c]; const double sway = 1.72 * depth * throb (p), rest = -valve_->bias() - 1.30 * depth, a = rest + sway, b = rest - sway, volts = 1.5 * drive;
        const double low = s.low.low (x) * volts, high = s.high.high (x) * volts;
        // Upright again and as large as it came; what the oscillator itself leaves at the plates is taken away.
        const double ra = valve_->at (a), rb = valve_->at (b), scale = (1.12 + 0.34 * depth) / (valve_->gain() * volts);
        const double one = s.under.process (low, [&] (double v) { return valve_->at (a + v) - ra; }), two = s.over.process (high, [&] (double v) { return valve_->at (b + v) - rb; });
        return s.flat.high (one + two) * scale;
    }
private:
    struct Side { dsp::OnePole low, high, flat; dsp::Oversampler under, over; }; std::array<Side, 2> side_; const Valve* valve_ = nullptr;
};

class TubeTremolo
{
public:
    void prepare (double fs) { lag_ = 1.0 - std::exp (-1.0 / (0.055 * fs)); back_ = 1.0 - std::exp (-1.0 / (0.13 * fs)); for (auto& s : side_) s.over.setFactor (4); clear(); }
    void clear() noexcept { for (auto& s : side_) { s.over.reset(); s.sag = 0.0; } }
    // What a tube of the pair lets through for a grid voltage in units of its own cut-off: nothing, then the power of 3/2, then the knee.
    static double flow (double v) noexcept { const double u = 0.11 * std::log1p (std::exp (std::clamp (v / 0.11, -60.0, 60.0))), i = u * std::sqrt (u); return i / std::sqrt (1.0 + 0.085 * i * i); }
    double run (size_t c, double x, double p, double depth, double drive) noexcept
    {
        auto& s = side_[c]; const double bias = 0.46 - 0.12 * s.sag + depth * (0.40 * throb (p) - 0.30), g = 1.15 * drive, give = 1.0 - 0.16 * s.sag; double drawn = 0.0;
        const double y = s.over.process (x, [&] (double v) { const double a = flow (bias + g * v), b = flow (bias - g * v); drawn += 0.25 * (a + b); return a - b; });
        const double more = std::min (1.5, std::max (0.0, drawn - 0.62)); s.sag += (more > s.sag ? lag_ : back_) * (more - s.sag);
        return y * give / (g * 1.92);
    }
private:
    struct Side { dsp::Oversampler over; double sag = 0.0; }; std::array<Side, 2> side_; double lag_ = 0.0, back_ = 0.0;
};

class PhotoTremolo
{
public:
    void prepare (double fs) { fs_ = fs; quick_ = 1.0 - std::exp (-1.0 / (0.0022 * fs)); slow_ = 1.0 - std::exp (-1.0 / (0.011 * fs)); late_ = 1.0 - std::exp (-1.0 / (0.048 * fs)); clear(); }
    void clear() noexcept { for (auto& s : side_) s = Side(); }
    double run (size_t c, double x, double p, double depth, double) noexcept
    {
        auto& s = side_[c];
        const double volts = 57.0 + (depth > 0.0 ? 33.0 * throb (p) : -40.0); if (volts > 72.0) s.lit = true; else if (volts < 56.0) s.lit = false;
        const double light = s.lit ? std::max (0.0, (volts - 54.0) / 36.0) : 0.0;
        // The cell: its conductance follows light quickly, and forgets it in two steps.
        s.a += (light > s.a ? quick_ : slow_) * (light - s.a); s.b += (light > s.b ? quick_ : late_) * (light - s.b);
        const double siemens = 1.0 / 9.0e6 + (0.72 * s.a + 0.28 * s.b) * depth * (0.25 + 0.75 * depth) / 9.0e3, source = 1.0 / 68.0e3, total = source + siemens;
        // The node has no follower behind it: the capacitance of the next grid and its wire makes a treble that depends on the cell.
        const double g = std::min (0.9, 1.0 - std::exp (-total / (2.2e-10 * fs_))), y = s.z + g * (x * source / total - s.z); s.z = y; return 1.01 * y;
    }
private:
    struct Side { double a = 0.0, b = 0.0, z = 0.0; bool lit = false; }; std::array<Side, 2> side_; double fs_ = 48000.0, quick_ = 0.0, slow_ = 0.0, late_ = 0.0;
};
} // namespace mr::strymon
