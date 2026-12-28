#pragma once
// Chert Distortion: a slow op-amp of the first years and a red LED each way behind it.
//
// What makes it itself: the LEDs carry nothing worth counting below 1.1 V, so up to there the
// pedal is a clean amplifier and costs next to nothing to solve; then they stop the wave within
// a tenth of a volt. That is half of what the op-amp can reach, so its own limits are heard: it falls
// faster than it rises (data sheet of the LM108 family, voltage follower pulse response: 10 V down
// in 35 us, 9 V up in 45 us), which leans loud high notes a little to one side. And the
// follower behind the filter gets a swing of 1.8 V, three times that of its relatives.
//
// Step by step: input network, op-amp with its two legs (one unknown), LEDs with everything that
// hangs on them (one unknown), follower and volume. Nothing flows back from one to the one before.

#include "ChipDrive.h"

namespace mr::drive::chip
{
class ChertEngine
{
public:
    static constexpr int kBlend = 3;
    static constexpr double kTrimDb = 0.0, kSupply = 9.0;
    // Unity gain at 1 MHz with 30 pF; both slopes read from the data sheet's figure. It comes within a volt of the supply.
    Chip chip { 1.0e6, 2.0e5, 2.86e5, 3.0e5, 3.5 };

    struct State
    {
        double in = 0.0, top = 0.0;               // input: high-pass, low-pass
        OpAmp::State amp;
        double leg1 = 0.0, leg2 = 0.0, back = 0.0; // 2.2 uF, 4.7 uF, 100 pF: conductance times voltage plus current
        double couple = 0.0, shunt = 0.0, pass = 0.0; // 4.7 uF, 3.3 nF, 22 nF: conductance times voltage plus current
        double v = 0.0, amps = 0.0, slope = 1.0, held = 0.0; // the LEDs' voltage and current; what the 1 uF holds
    };

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        // 22 nF, 1M to the reference, 1k and 1 nF: two real poles, solved for exactly.
        const double b = 22.0e-9 * 1.0e6 + 1.0e-9 * 1.001e6, c = 22.0e-9 * 1.0e6 * 1.0e3 * 1.0e-9, root = std::sqrt (b * b - 4.0 * c);
        const double slow = 0.5 * (b + root), fast = 0.5 * (b - root);
        inGain_ = 22.0e-9 * 1.0e6 / slow;
        inK_ = 0.5 / (rate * slow + 0.5); topK_ = 0.5 / (rate * fast + 0.5);
        r7_ = 0.5 / (rate * 4.7e-6); g8_ = 2.0 * rate * 3.3e-9; g9_ = 2.0 * rate * 22.0e-9;
        follower_.prepare (rate, kSupply);
        knobs (gain_, filter_, level_);
    }

    void knobs (double gain, double filter, double level) noexcept
    {
        gain_ = gain; filter_ = filter; level_ = level;
        // what comes back from the op-amp's output: DISTORTION beside 100 pF, against the two legs
        const double r = 100.0e3 * gain + 1.0;
        amp_.prepare (chip, rate_, kFoot / (r + kFoot));
        r1_ = 0.5 / (rate_ * 2.2e-6); r2_ = 0.5 / (rate_ * 4.7e-6); g3_ = 100.0e-12 * rate_ * (1.0 + kLinger);
        y1_ = 1.0 / (47.0 + r1_); y2_ = 1.0 / (560.0 + r2_);
        const double over = 1.0 / r + g3_, all = 1.0 / (over + y1_ + y2_);
        share_ = over * all; from1_ = y1_ * all * r1_; from2_ = y2_ * all * r2_; from3_ = all;
        amp_.loop (share_);
        // LEDs: 4.7 uF and 1k in front, the filter and what hangs on it behind, trapezoidal rule
        const double front = 1.0 / (1.0e3 + r7_), slide = 1.0 / (100.0e3 * filter + 1.0 + 1.5e3), rest = 1.0e-6;
        const double end = g9_ + rest, both = g9_ * rest / end;
        front_ = front; slide_ = slide; tap_ = rest / end; gate_ = g9_ / end; gateBack_ = 1.0 / end;
        node_ = 1.0 / (slide + g8_ + both);
        perOhms_ = front + slide * (1.0 - slide * node_); ohms_ = 1.0 / perOhms_;
        fromOut_ = ohms_ * front; fromNode_ = ohms_ * slide * node_;
        volume_ = (100.0e3 * level + 1.0) / Follower::kTrack;
        starve_ = ohms_ * kIs / kWide; perStarve_ = 1.0 / starve_;
    }

    static bool differs (const float*) noexcept { return false; }
    static void choose (const float*) noexcept {}
    static void changed (State&) noexcept {}
    static void settle (State& s) noexcept { s = {}; }
    static bool tidy (State& s) noexcept
    {
        for (double* x : { &s.in, &s.top, &s.leg1, &s.leg2, &s.back, &s.couple, &s.shunt, &s.pass, &s.held, &s.amp.out, &s.amp.pace }) if (std::abs (*x) < 1.0e-25) *x = 0.0;
        return std::abs (s.amp.out) + std::abs (s.v) + std::abs (s.held) + std::abs (s.couple) + std::abs (s.leg1) < 1.0e6;
    }

    double run (State& s, double volts) const noexcept { return clip (s, amplify (s, volts)); }

    // Input and op-amp: volts at its output, from its rest.
    double amplify (State& s, double volts) const noexcept
    {
        // input
        double step = (volts - s.in) * inK_; const double low = step + s.in; s.in = low + step;
        step = ((volts - low) * inGain_ - s.top) * topK_; const double b = step + s.top; s.top = b + step;

        const double foot = from1_ * s.leg1 + from2_ * s.leg2 - from3_ * s.back, y = amp_.run (s.amp, b, foot), c = share_ * y + foot;
        s.leg1 += 2.0 * (c - s.leg1 * r1_) * y1_;
        s.leg2 += 2.0 * (c - s.leg2 * r2_) * y2_;
        s.back = (1.0 + kLinger) * g3_ * (y - c) - kLinger * s.back;
        return y;
    }

    // LEDs, filter, follower and volume.
    double clip (State& s, double y) const noexcept
    {
        const double push = y - s.couple * r7_, pull = s.shunt + tap_ * s.pass, p = fromOut_ * push + fromNode_ * pull;
        double amps = light (s, p);
        const double now = amps;
        // The current changes a lot within one step. Its mean over the step, while the open voltage p runs in
        // a straight line, is exact: the difference of kWide i + R i^2 / 2 over the way.
        const double was = s.v + ohms_ * s.amps, way = p - was;
        if (std::abs (way) > 1.0e-4 && (now != 0.0 || s.amps != 0.0))
            amps += (kWide * (std::abs (now) - std::abs (s.amps)) + 0.5 * ohms_ * (now * now - s.amps * s.amps)) / way - 0.5 * (now + s.amps);
        s.v = p - ohms_ * now; s.amps = now;

        const double v = p - ohms_ * amps, j = (slide_ * v + pull) * node_, k = gate_ * j - gateBack_ * s.pass;
        const double through = (push - v) * front_;
        s.couple += 2.0 * through;                // the new g v + i: with v = (i + old) / g that is old + 2 i
        s.shunt = 2.0 * g8_ * j - s.shunt;
        s.pass = 2.0 * g9_ * (j - k) - s.pass;
        return follower_.run (k, s.held) * volume_;
    }

private:
    static constexpr double kFoot = 43.4;          // 47 ohms beside 560: what the feedback sees of the two legs above the band
    // Red LED: 1.79 V at 2 mA, 1.90 V at 20 mA.
    static constexpr double kIs = 2.8e-19, kWide = 1.9 * circuit::kVt;

    // The current of the pair behind an open voltage of p volts and ohms_.
    double light (State& s, double p) const noexcept
    {
        const double a = std::abs (p) * (1.0 / kWide);
        if (a < 22.0) { s.slope = 1.0; return 0.0; }        // below 1.1 V: less than 2 nA
        const double last = std::abs (s.v) * (1.0 / kWide), way = a - last - std::abs (s.amps) * ohms_ * (1.0 / kWide);
        double y = a;
        if (s.slope < 1.0 && s.v * p > 0.0 && std::abs (way) < 3.0) y = std::min (a, last + way * s.slope);  // on from the last answer
        else if (a > 45.0) y = roughLog ((a - roughLog (a * perStarve_)) * perStarve_);                         // or from nothing
        for (int n = 0; n < 60; ++n)
        {
            const double e = starve_ * quickExp (std::min (y, 60.0)), f = 1.0 / (1.0 + e), d = (a - y - e) * f, more = d * (1.0 - 0.5 * e * f * d);
            y += std::abs (d) < 0.5 ? more : d; s.slope = f;   // the tangent, and close to the answer its bend as well
            if (std::abs (d) < 0.02) break;
        }
        const double amps = (a - y) * kWide * perOhms_;
        return p > 0.0 ? amps : -amps;
    }

    double rate_ = 384000.0, gain_ = 0.0, filter_ = 0.0, level_ = 0.0, volume_ = 0.0;
    double inGain_ = 1.0, inK_ = 0.0, topK_ = 1.0;
    OpAmp amp_;
    double r1_ = 1.0, r2_ = 1.0, g3_ = 1.0, y1_ = 0.0, y2_ = 0.0, share_ = 1.0, from1_ = 0.0, from2_ = 0.0, from3_ = 0.0;
    double g8_ = 1.0, g9_ = 1.0, front_ = 0.0, slide_ = 0.0, tap_ = 0.0, gate_ = 1.0, gateBack_ = 0.0, node_ = 0.0, ohms_ = 1.0, fromOut_ = 0.0, fromNode_ = 0.0, starve_ = 0.0, perStarve_ = 1.0, r7_ = 0.0, perOhms_ = 1.0;
    Follower follower_;
};
} // namespace mr::drive::chip
