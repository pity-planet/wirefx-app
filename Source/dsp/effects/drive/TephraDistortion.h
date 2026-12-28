#pragma once
// Tephra Distortion by hand: the seven op-amp stages of the pedal one after the other. Nothing flows
// back from a stage to the one before it, so each is solved on its own: capacitors by the trapezoidal
// rule, and where diodes stand, one unknown, the voltage across them. The op-amps are ideal up to the
// ends of their supply, except that the two with much gain need a voltage between their inputs to move
// their output, as much as its last step asks for at 3 MHz.
//
// The same circuit as a netlist is in Tests/DriveTestTephra.cpp, which holds the two against each other.

#include "ChipDrive.h"

namespace mr::drive
{
// Two equal clippers back to back: the current behind an open voltage and a resistance.
struct Clipper
{
    double is, wide;                              // A; n Vt of one of them, or of two in a row
    double quiet;                                 // volts below which it carries nothing worth counting
    Clipper (double current, double ideality, int inSeries) noexcept : is (current), wide (ideality * inSeries * circuit::kVt), quiet (wide * chip::quickLog (2.0e-12 / current + 1.0)) {}

    // The voltage across it. `last` is where it stood one step before.
    double hold (double open, double ohms, double last) const noexcept
    {
        const double a = std::abs (open);
        if (a < quiet) return open;
        const double per = 1.0 / wide, x = a * per, k = ohms * is * per;                         // y + k (exp y - exp -y) = x
        double y = open * last > 0.0 ? std::min (std::abs (last) * per, x) : x;
        if (x - y > 6.0 || y > 45.0) y = std::min (x, chip::roughLog (std::max (x, 1.0) / k));
        for (int n = 0; n < 40; ++n)
        {
            const double e = chip::quickExp (std::min (y, 60.0)), f = 1.0 / e, d = (x - y - k * (e - f)) / (1.0 + k * (e + f));
            y = std::clamp (y + std::clamp (d, -4.0, 1.5), 0.0, x);
            if (std::abs (d) < 1.0e-7) break;
        }
        return open > 0.0 ? y * wide : -y * wide;
    }

    // The same for a clipper whose voltage is what one hears. Its current changes a lot within a step; the mean
    // over the step, while the open voltage runs in a straight line, is exact: wide i + R i^2 / 2 over the way.
    struct Held { double v = 0.0, open = 0.0, amps = 0.0; };
    double hold (double open, double ohms, Held& last) const noexcept
    {
        last.v = hold (open, ohms, last.v); const double now = (open - last.v) / ohms, way = open - last.open; double amps = now;
        if (std::abs (way) > 1.0e-4 && (now != 0.0 || last.amps != 0.0)) amps += (wide * (std::abs (now) - std::abs (last.amps)) + 0.5 * ohms * (now * now - last.amps * last.amps)) / way - 0.5 * (now + last.amps);
        last.open = open; last.amps = now;
        return open - ohms * amps;
    }
};

class TephraEngine
{
public:
    enum Knob { volume, gain, tight, bass, treble, presence, trim, numKnobs };
    static constexpr double kReference = 4.56, kHigh = 7.3 - kReference, kLow = kReference - 1.4;   // how far an output gets from its rest

    // Every capacitor as conductance times voltage plus current, one step ago; and where the clippers stood.
    struct State { double c1 = 0.0, c3 = 0.0, c4 = 0.0, c5 = 0.0, c6 = 0.0, c7 = 0.0, c8 = 0.0, c9 = 0.0, c10 = 0.0, c11 = 0.0, c12 = 0.0, c13 = 0.0, c16 = 0.0, w1 = 0.0, w2 = 0.0, g = 0.0, k = 0.0, g0 = 0.0, k0 = 0.0; Clipper::Held w3; };

    void prepare (double rate) noexcept
    {
        const double two = 2.0 * rate; lag_ = rate / (2.0 * dsp::kPi * 3.0e6);
        g1_ = two * 22.0e-9; g3_ = two * 10.0e-9; g4_ = two * 1.0e-9; g5_ = two * 47.0e-12; g6_ = two * 100.0e-9; g7_ = two * 47.0e-9; g8_ = two * 120.0e-12; g9_ = two * 220.0e-12;
        g10_ = two * 10.0e-9; g11_ = two * 4.7e-9; g12_ = two * 22.0e-9; g13_ = two * 220.0e-9; g16_ = two * 220.0e-9;
        q1_ = 1.0 / (g1_ + 1.0 / 330.0e3); k1_ = 1.0 / (1.0e-4 + g4_);
        q6_ = 1.0 / (1.0 + 22.0e3 * g6_); q7_ = 1.0 / (1.0 + 22.0e3 * g7_); q16_ = 1.0 / (g16_ + 1.0 / 100.0e3 + 1.0 / 1.0022e6);
        knobs (knob_);
    }

    // Shares of the turn, 0..1.
    void knobs (const std::array<double, numKnobs>& k) noexcept
    {
        using circuit::Taper; using circuit::taperFraction;
        knob_ = k;
        const auto audio = [] (double x) { return taperFraction (Taper::audio, x); }; const auto reverse = [] (double x) { return taperFraction (Taper::reverseAudio, x); };
        // tight
        perTight_ = 1.0 / (4.7e3 + kEnd + 100.0e3 * (1.0 - reverse (k[tight]))); d_ = 1.0 / (g3_ + perTight_ + 1.0e-4 * (1.0 - 1.0e-4 * k1_));
        // gain stage: LEDs beside Gain, 22 k before them, 47 pF across it all
        const double perGain = 1.0 / (1.0e6 * audio (k[gain]) + kEnd);
        u_ = 1.0 / (g5_ + kR22); led1_ = 1.0 / ((1.0 - kR22 * u_) * kR22 + perGain);
        m_ = 1.0 / (g6_ * q6_ + g5_ + kR22); led1Stuck_ = 1.0 / ((1.0 - kR22 * m_) * kR22 + perGain);
        // the next one: 220 k, beside it 22 k and four diodes with 120 pF
        v_ = 1.0 / (kR220 + kR22); pair_ = 1.0 / ((1.0 - kR22 * v_) * kR22 + g8_);
        j_ = 1.0 / (g7_ * q7_ + kR220 + kR22); pairStuck_ = 1.0 / ((1.0 - kR22 * j_) * kR22 + g8_);
        // trimmer stage
        trim_ = 1.0 / (1.0 / (100.0e3 * k[trim] + kEnd) + g9_); all_ = 1.0 / (37.0e3 + trim_);
        // presence, LEDs, treble
        perPresence_ = 1.0 / (10.0e3 * (1.0 - reverse (k[presence])) + kEnd + 2.2e3); q11_ = 1.0 / (1.0 + g11_ * (100.0e3 + 2.0 * kEnd)); upper_ = 100.0e3 * (1.0 - k[treble]) + kEnd;
        led2_ = 1.0 / (perPresence_ + g10_ + g11_ * q11_);
        // bass: two equations for the output and the middle of the T
        q13_ = 1.0 / (1.0 + g13_ * (100.0e3 * (1.0 - reverse (k[bass])) + kEnd)); down_ = g13_ * q13_;
        t_ = 1.0 / (kR33 * g12_ + g12_ * (kR33 + down_) + kR33 * kR33);
        s_ = 1.0 / ((kR33 + g12_) * (2.0 * kR33 + down_) - kR33 * kR33);
        // volume with what hangs on it
        const double low = 50.0e3 * audio (k[volume]) + kEnd, foot = low * 470.0e3 / (low + 470.0e3), high = 50.0e3 * (1.0 - audio (k[volume])) + kEnd + 2.2e3;
        level_ = foot / (foot + high) * 1.0e6 / 1.0022e6;
    }

    static void settle (State& s) noexcept { s = {}; }
    static bool tidy (State& s) noexcept
    {
        double sum = 0.0; for (double* x : { &s.c1, &s.c3, &s.c4, &s.c5, &s.c6, &s.c7, &s.c8, &s.c9, &s.c10, &s.c11, &s.c12, &s.c13, &s.c16, &s.w1, &s.w2, &s.w3.v, &s.w3.open, &s.w3.amps, &s.g, &s.k, &s.g0, &s.k0 }) { if (std::abs (*x) < 1.0e-25) *x = 0.0; sum += std::abs (*x); }
        return sum < 1.0e6;
    }

    double run (State& s, double volts) const noexcept
    {
        // input and first stage
        const double a = (g1_ * volts - s.c1) * q1_; s.c1 = 2.0 * g1_ * (volts - a) - s.c1;
        const double c = stop (a * (1.0 + 39.0 / 22.0));

        // tight: 10 nF into its resistor, then 10 k into 1 nF
        const double d = (g3_ * c - s.c3 + 1.0e-4 * k1_ * s.c4) * d_, e = (1.0e-4 * d + s.c4) * k1_;
        s.c3 = 2.0 * g3_ * (c - d) - s.c3; s.c4 = 2.0 * g4_ * e - s.c4;

        // gain stage
        double m = e - lag_ * (s.g - s.g0), leg = (g6_ * m - s.c6) * q6_, over = (leg + s.c5) * u_;
        s.w1 = kLed.hold (over * kR22 * led1_, led1_, s.w1); over += kR22 * u_ * s.w1;
        double g = m + over; const double limit = stop (g);
        if (std::abs (limit - g) > kNear)         // it stands at its supply and no longer holds its input
        {
            g = limit; const double free = (s.c6 * q6_ + (g5_ + kR22) * g - s.c5) * m_;
            s.w1 = kLed.hold ((g - free) * kR22 * led1Stuck_, led1Stuck_, s.w1); m = free - kR22 * m_ * s.w1; leg = (g6_ * m - s.c6) * q6_;
        }
        else g = limit;
        s.g0 = s.g; s.g = g;
        s.c6 = 2.0 * leg + s.c6;
        s.c5 = 2.0 * g5_ * (g - m) - s.c5;

        // the second clipper, inverting
        const double foot = -lag_ * (s.k - s.k0); double in = (g7_ * (g - foot) - s.c7) * q7_, u = in * v_;
        s.w2 = kSilicon.hold ((u * kR22 + s.c8) * pair_, pair_, s.w2); u += kR22 * v_ * s.w2;
        double k = foot - u; const double end = stop (k);
        if (std::abs (end - k) > kNear)
        {
            k = end; const double free = ((g7_ * g - s.c7) * q7_ + (kR220 + kR22) * k) * j_;
            s.w2 = kSilicon.hold (((free - k) * kR22 + s.c8) * pairStuck_, pairStuck_, s.w2); const double j = free + kR22 * j_ * s.w2; in = (g7_ * (g - j) - s.c7) * q7_;
        }
        else k = end;
        s.k0 = s.k; s.k = k;
        s.c7 = 2.0 * in + s.c7;
        s.c8 = 2.0 * g8_ * s.w2 - s.c8;

        // trimmer stage, inverting
        double i = k * (1.0 / 27.0e3), n = -(i * 10.0e3 + (i + s.c9) * trim_); const double top = stop (n);
        if (std::abs (top - n) > kNear) i = (k - top - s.c9 * trim_) * all_;
        n = top; s.c9 = 2.0 * g9_ * (i + s.c9) * trim_ - s.c9;

        // presence, LEDs across the signal, treble
        const double q = kLed.hold ((n * perPresence_ + s.c10 + s.c11 * q11_) * led2_, led2_, s.w3), through = (g11_ * q - s.c11) * q11_, r = q - through * upper_;
        s.c10 = 2.0 * g10_ * q - s.c10; s.c11 = 2.0 * through + s.c11;

        // bass: 22 nF across two resistors of 33 k with a way to ground between them
        const double fed = s.c13 * q13_, p = r * (kR33 + g12_) - s.c12, b = r * kR33 + fed;
        // p = kR33 mid + g12 out,  b = (2 kR33 + down) mid - kR33 out
        double mid = (p * kR33 + b * g12_) * t_, out = (p * (2.0 * kR33 + down_) - b * kR33) * t_, minus = r; const double rail = stop (out);
        if (std::abs (rail - out) > kNear)
        {
            const double x = g12_ * rail + s.c12, y = kR33 * rail + fed;       // (kR33 + g12) minus - kR33 mid = x,  (2 kR33 + down) mid - kR33 minus = y
            minus = (x * (2.0 * kR33 + down_) + y * kR33) * s_; mid = (y * (kR33 + g12_) + x * kR33) * s_;
        }
        out = rail; s.c12 = 2.0 * g12_ * (minus - out) - s.c12; s.c13 = 2.0 * (down_ * mid - fed) + s.c13;

        // volume, follower, last capacitor
        const double w = stop (out * level_ * (1.0022e6 / 1.0e6)) * (1.0e6 / 1.0022e6), y = (g16_ * w - s.c16) * q16_; s.c16 = 2.0 * g16_ * (w - y) - s.c16;
        return y;
    }

private:
    static constexpr double kEnd = 1.0, kR22 = 1.0 / 22.0e3, kR220 = 1.0 / 220.0e3, kR33 = 1.0 / 33.0e3, kNear = 1.0e-7;
    static constexpr double kSoft = 0.02;         // how softly an output meets the end of its supply

    static double stop (double x) noexcept
    {
        const bool up = x > 0.0; const double over = (up ? x - kHigh : -x - kLow) * (1.0 / kSoft);
        if (over < -14.0) return x;
        const double back = over > 40.0 ? over : chip::quickLog (1.0 + chip::quickExp (over));
        return up ? x - kSoft * back : x + kSoft * back;
    }

    const Clipper kLed { 2.8e-19, 1.9, 1 }, kSilicon { 2.52e-9, 1.752, 2 };
    std::array<double, numKnobs> knob_ {};
    double g1_ = 1.0, g3_ = 1.0, g4_ = 1.0, g5_ = 1.0, g6_ = 1.0, g7_ = 1.0, g8_ = 1.0, g9_ = 1.0, g10_ = 1.0, g11_ = 1.0, g12_ = 1.0, g13_ = 1.0, g16_ = 1.0;
    double q1_ = 1.0, k1_ = 1.0, lag_ = 0.0, q6_ = 1.0, q7_ = 1.0, q11_ = 1.0, q13_ = 1.0, q16_ = 1.0, perTight_ = 1.0, d_ = 1.0, u_ = 1.0, led1_ = 1.0, m_ = 1.0, led1Stuck_ = 1.0, v_ = 1.0, pair_ = 1.0, j_ = 1.0, pairStuck_ = 1.0;
    double trim_ = 1.0, all_ = 1.0, perPresence_ = 1.0, upper_ = 1.0, led2_ = 1.0, down_ = 1.0, t_ = 1.0, s_ = 1.0, level_ = 0.0;
};
} // namespace mr::drive
