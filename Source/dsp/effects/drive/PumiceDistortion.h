#pragma once
// Pumice Distortion: the second model, with the later op-amp that compensates itself, and the two silicon
// diodes of the first.
//
// What makes it itself: the values around the op-amp are those of the first model, the chip is not. It has
// 0.6 MHz instead of 1, so at high gain the treble is gone before the diodes see the note, and it stops 2 V
// short of the supply. What it can do it does the same way up and down. Silicon has a threshold: up to a
// third of a volt nothing flows, so most steps of a soft note need no solving at all; past it the pair is
// one hyperbolic sine, and as the current grows tenfold with every tenth of a volt, its logarithm says where to look.

#include "ChipDrive.h"

namespace mr::drive::chip
{
class PumiceEngine
{
public:
    static constexpr int kBlend = 3;
    static constexpr double kTrimDb = 0.0, kSupply = 9.0;
    Chip chip { 0.6e6, 3.0e5, 3.0e5, 4.0e5, 2.45 };

    struct State
    {
        double in = 0.0, top = 0.0;                      // input: 22 nF, then 1k with 1 nF
        OpAmp::State amp;
        double bass = 0.0, mid = 0.0, lag = 0.0, bassAmps = 0.0, midAmps = 0.0, lagAmps = 0.0; // 2.2 uF, 4.7 uF, 100 pF
        double couple = 0.0, shunt = 0.0, pass = 0.0;    // 4.7 uF, 3.3 nF, 22 nF: conductance times voltage plus current
        double open = 0.0, amps = 0.0, stored = 0.0;     // the pair: open voltage, current, integral of i dv;
        double z = 0.0, ease = 1.0;                      // its own voltage in units of kWide, and how much of a change it follows
        double held = 0.0;
    };

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        const double b = 22.0e-9 * 1.0e6 + 1.0e-9 * 1.001e6, c = 22.0e-9 * 1.0e6 * 1.0e3 * 1.0e-9, root = std::sqrt (b * b - 4.0 * c);
        inGain_ = 22.0e-9 * 1.0e6 / (0.5 * (b + root));
        inK_ = 0.5 / (rate * 0.5 * (b + root) + 0.5); topK_ = 0.5 / (rate * 0.5 * (b - root) + 0.5);
        rBass_ = 0.5 / (rate * 2.2e-6); rMid_ = 0.5 / (rate * 4.7e-6);
        bass_ = 1.0 / (47.0 + rBass_); mid_ = 1.0 / (560.0 + rMid_);
        gLag_ = rate * (1.0 + kLinger) * 100.0e-12; rLag_ = 1.0 / gLag_;
        follower_.prepare (rate, kSupply);
        knobs (gain_, filter_, level_);
    }

    void knobs (double gain, double filter, double level) noexcept
    {
        gain_ = gain; filter_ = filter; level_ = level;
        const double r = 100.0e3 * gain + 1.0, legs = 47.0 * 560.0 / (47.0 + 560.0);
        amp_.prepare (chip, rate_, legs / (r + legs));
        const double back = 1.0 / r + gLag_, all = 1.0 / (back + bass_ + mid_);
        share_ = back * all; fromBass_ = bass_ * all; fromMid_ = mid_ * all; fromLag_ = gLag_ * all;
        amp_.loop (share_);

        // Seen from the diodes: 4.7 uF and 1k on one side; the filter, 3.3 nF, and 22 nF with 1M on the other.
        const double t = 2.0 * rate_, g7 = t * 4.7e-6;
        g8_ = t * 3.3e-9; g9_ = t * 22.0e-9; r7_ = 1.0 / g7;
        end_ = 1.0 / (g9_ + 1.0e-6); gate_ = g9_ * end_;
        front_ = 1.0 / (1.0e3 + r7_); slide_ = 1.0 / (100.0e3 * filter + 1.0 + 1.5e3);
        node_ = 1.0 / (slide_ + g8_ + g9_ * (1.0 - gate_));
        ohms_ = 1.0 / (front_ + slide_ * (1.0 - slide_ * node_));
        fromOut_ = ohms_ * front_; fromNode_ = ohms_ * slide_ * node_;
        volume_ = (100.0e3 * level + 1.0) / Follower::kTrack;
        bite_ = ohms_ * kIs / kWide; logBite_ = std::log (bite_);
        // Up to here the pair takes less than a millionth of the open voltage and is left out.
        quiet_ = std::asinh (0.5e-6 / bite_) * kWide;
    }

    static bool differs (const float*) noexcept { return false; }
    static void choose (const float*) noexcept {}
    static void changed (State&) noexcept {}
    static void settle (State& s) noexcept { s = {}; }
    static bool tidy (State& s) noexcept
    {
        for (double* x : { &s.in, &s.top, &s.amp.out, &s.amp.pace, &s.bass, &s.mid, &s.lag, &s.bassAmps, &s.midAmps, &s.lagAmps, &s.couple, &s.shunt, &s.pass, &s.open, &s.amps, &s.stored, &s.z, &s.held }) if (std::abs (*x) < 1.0e-25) *x = 0.0;
        return std::abs (s.amp.out) + std::abs (s.open) + std::abs (s.held) + std::abs (s.couple) + std::abs (s.bass) + std::abs (s.pass) < 1.0e6;
    }

    double run (State& s, double volts) const noexcept { return clip (s, amplify (s, volts)); }

    double amplify (State& s, double volts) const noexcept
    {
        double d = (volts - s.in) * inK_; const double low = d + s.in; s.in = low + d;
        d = ((volts - low) * inGain_ - s.top) * topK_; const double b = d + s.top; s.top = b + d;
        const double bass = s.bass + rBass_ * s.bassAmps, mid = s.mid + rMid_ * s.midAmps, lag = s.lag + rLag_ * kLinger * s.lagAmps;
        const double foot = fromBass_ * bass + fromMid_ * mid - fromLag_ * lag, y = amp_.run (s.amp, b, foot), c = share_ * y + foot;
        s.bassAmps = (c - bass) * bass_; s.bass = bass + rBass_ * s.bassAmps;
        s.midAmps = (c - mid) * mid_; s.mid = mid + rMid_ * s.midAmps;
        s.lag = y - c; s.lagAmps = (s.lag - lag) * gLag_;
        return y;
    }

    double clip (State& s, double y) const noexcept
    {
        const double push = y - s.couple * r7_, pull = s.shunt + (1.0 - gate_) * s.pass, open = fromOut_ * push + fromNode_ * pull;
        double amps = 0.0, stored = 0.0;
        if (std::abs (open) > quiet_) silicon (s, open, amps, stored); else s.z = 0.0;
        // The mean over the step, exact while the open voltage runs in a straight line.
        const double way = open - s.open;
        double flown = amps;
        if ((amps != 0.0 || s.amps != 0.0) && std::abs (way) > 1.0e-4) flown = amps + (stored - s.stored + 0.5 * ohms_ * (amps * amps - s.amps * s.amps)) / way - 0.5 * (amps + s.amps);
        s.open = open; s.amps = amps; s.stored = stored;

        const double v = open - ohms_ * flown, j = (slide_ * v + pull) * node_, k = gate_ * j - end_ * s.pass;
        s.couple += 2.0 * (push - v) * front_;
        s.shunt = 2.0 * g8_ * j - s.shunt;
        s.pass = 2.0 * g9_ * (j - k) - s.pass;
        return follower_.run (k, s.held) * volume_;
    }

private:
    static constexpr double kIs = 2.52e-9, kWide = 1.752 * circuit::kVt; // 1N4148, as in the first model

    // z + 2 bite sinh z = a. Far above the threshold z is the logarithm of what is left of a, below it a itself: whichever
    // is less is near enough for a step that knows slope and bend, and one or two of those are exact to five digits.
    void silicon (State& s, double open, double& amps, double& stored) const noexcept
    {
        const double a = std::abs (open) * (1.0 / kWide);
        double z = a;
        const double way = a - std::abs (s.open) * (1.0 / kWide);
        if (s.z > 0.0 && s.open * open > 0.0 && std::abs (way) < 3.0) z = std::min (a, std::max (0.0, s.z + way * s.ease)); // on from the last answer
        else if (a > 2.0) { z = std::min (a, std::max (1.0, roughLog (a) - logBite_)); z = std::min (a, std::max (1.0, roughLog (std::max (a - z, 0.05)) - logBite_)); }
        double up = 1.0, down = 1.0;
        for (int n = 0; n < 40; ++n)
        {
            up = quickExp (z); down = 1.0 / up;
            const double miss = z + bite_ * (up - down) - a, slope = 1.0 + bite_ * (up + down), bend = bite_ * (up - down), step = miss * slope / (slope * slope - 0.5 * miss * bend);
            z -= step; up *= 1.0 - step + 0.5 * step * step; down *= 1.0 + step + 0.5 * step * step;
            s.ease = 1.0 / slope;
            if (std::abs (step) < 0.03) break;
        }
        s.z = z;
        const double i = (a - z) * kWide / ohms_;
        stored = kIs * kWide * (up + down - 2.0);
        amps = open > 0.0 ? i : -i;
    }

    double rate_ = 384000.0, gain_ = 0.0, filter_ = 0.0, level_ = 0.0, volume_ = 0.0;
    double inGain_ = 1.0, inK_ = 0.0, topK_ = 1.0;
    OpAmp amp_;
    double rBass_ = 0.0, rMid_ = 0.0, rLag_ = 1.0, gLag_ = 1.0, bass_ = 0.0, mid_ = 0.0, share_ = 1.0, fromBass_ = 0.0, fromMid_ = 0.0, fromLag_ = 0.0;
    double g8_ = 1.0, g9_ = 1.0, r7_ = 0.0, end_ = 0.0, gate_ = 1.0, front_ = 0.0, slide_ = 0.0, node_ = 0.0, ohms_ = 1.0, fromOut_ = 0.0, fromNode_ = 0.0;
    double bite_ = 1.0, logBite_ = 0.0, quiet_ = 0.0;
    Follower follower_;
};
} // namespace mr::drive::chip
