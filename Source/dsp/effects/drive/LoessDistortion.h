#pragma once
// Loess Distortion: the later, internally compensated op-amp and a germanium diode each way.
//
// What makes it itself: germanium has no threshold. Even at rest the pair is a resistor of 90k
// beside the filter, a tenth of a volt already bends it, and from there on it gives way slowly: the
// note is squeezed long before it breaks. So there is no straight range to take a short cut
// through; the pair is solved as one hyperbolic sine at every step, both directions at once.
// The op-amp has less speed than that of the first years (0.6 MHz) and stops two volts short of the supply,
// but what it can do it does the same way up and down.

#include "ChipDrive.h"

namespace mr::drive::chip
{
class LoessEngine
{
public:
    static constexpr int kBlend = 3;
    static constexpr double kTrimDb = 6.0, kSupply = 9.0;
    Chip chip { 0.6e6, 3.0e5, 3.0e5, 4.0e5, 2.45 };

    struct State
    {
        double in = 0.0, top = 0.0;                               // input
        OpAmp::State amp;
        double bass = 0.0, mid = 0.0, lag = 0.0;                  // volts across 2.2 uF, 4.7 uF and 100 pF,
        double bassAmps = 0.0, midAmps = 0.0, lagAmps = 0.0;      // and what flows into them
        double couple = 0.0, dark = 0.0, pass = 0.0;              // volts across 4.7 uF, 3.3 nF and 22 nF,
        double coupleAmps = 0.0, darkAmps = 0.0, passAmps = 0.0;  // and what flows into them
        double y = 0.0, ease = 1.0, amps = 0.0, stored = 0.0;     // the pair: its voltage in units of kWide
        double held = 0.0;
    };

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        const double b = 22.0e-9 * 1.0e6 + 1.0e-9 * 1.001e6, c = 22.0e-9 * 1.0e6 * 1.0e3 * 1.0e-9, root = std::sqrt (b * b - 4.0 * c);
        inGain_ = 22.0e-9 * 1.0e6 / (0.5 * (b + root));
        inK_ = 0.5 / (rate * 0.5 * (b + root) + 0.5); topK_ = 0.5 / (rate * 0.5 * (b - root) + 0.5);
        r5_ = 0.5 / (rate * 2.2e-6); r6_ = 0.5 / (rate * 4.7e-6); r7_ = 0.5 / (rate * 4.7e-6); r8_ = 0.5 / (rate * 3.3e-9); r9_ = 0.5 / (rate * 22.0e-9);
        follower_.prepare (rate, kSupply);
        knobs (gain_, filter_, level_);
    }

    void knobs (double gain, double filter, double level) noexcept
    {
        gain_ = gain; filter_ = filter; level_ = level;
        // The two bass legs, 47 ohms with 2.2 uF and 560 ohms with 4.7 uF, against DISTORTION beside 100 pF.
        const double r = 100.0e3 * gain + 1.0, legs = 47.0 * 560.0 / (47.0 + 560.0);
        amp_.prepare (chip, rate_, legs / (r + legs));
        g4_ = rate_ * (1.0 + kLinger) * 100.0e-12; r4_ = 1.0 / g4_;
        bass_ = 1.0 / (47.0 + r5_); mid_ = 1.0 / (560.0 + r6_);
        const double back = 1.0 / r + 1.0 / r4_, all = 1.0 / (back + bass_ + mid_);
        share_ = back * all; fromBass_ = bass_ * all; fromMid_ = mid_ * all; fromLag_ = all / r4_;
        amp_.loop (share_);

        // Seen from the diodes: 1k towards the op-amp, and the filter with its two capacitors, by the trapezoidal rule.
        slide_ = 100.0e3 * filter + 1.0 + 1.5e3;
        const double tail = r9_ + 1.0e6, foot = r8_ * tail / (r8_ + tail); // 3.3 nF beside 22 nF and 1M
        byDark_ = tail / (r8_ + tail); byPass_ = r8_ / (r8_ + tail); leak_ = 1.0 / tail;
        front_ = 1.0 / (1.0e3 + r7_); load_ = 1.0 / (slide_ + foot); foot_ = foot;
        perOhms_ = front_ + load_; ohms_ = 1.0 / perOhms_;
        bySlide_ = 1.0 / slide_; alone_ = 1.0 / (1.0e-3 + bySlide_);
        volume_ = (100.0e3 * level + 1.0) / Follower::kTrack;
        bite_ = 2.0 * kIs * ohms_ / kWide; perHalf_ = 2.0 / bite_; flat_ = 1.0 / (1.0 + bite_);
    }

    static bool differs (const float*) noexcept { return false; }
    static void choose (const float*) noexcept {}
    static void changed (State&) noexcept {}
    static void settle (State& s) noexcept { s = {}; }
    static bool tidy (State& s) noexcept
    {
        for (double* x : { &s.in, &s.top, &s.bass, &s.mid, &s.lag, &s.bassAmps, &s.midAmps, &s.lagAmps, &s.amp.out, &s.amp.pace, &s.couple, &s.dark, &s.pass, &s.coupleAmps, &s.darkAmps, &s.passAmps, &s.held, &s.y, &s.amps, &s.stored }) if (std::abs (*x) < 1.0e-25) *x = 0.0;
        return std::abs (s.amp.out) + std::abs (s.y) + std::abs (s.held) + std::abs (s.couple) + std::abs (s.bass) + std::abs (s.pass) < 1.0e6;
    }

    double run (State& s, double volts) const noexcept { return clip (s, amplify (s, volts)); }

    double amplify (State& s, double volts) const noexcept
    {
        double d = (volts - s.in) * inK_; const double low = d + s.in; s.in = low + d;
        d = ((volts - low) * inGain_ - s.top) * topK_; const double b = d + s.top; s.top = b + d;

        // op-amp
        const double bass = s.bass + r5_ * s.bassAmps, mid = s.mid + r6_ * s.midAmps, lag = s.lag + r4_ * kLinger * s.lagAmps;
        const double foot = fromBass_ * bass + fromMid_ * mid - fromLag_ * lag, y = amp_.run (s.amp, b, foot), c = share_ * y + foot;
        s.bassAmps = (c - bass) * bass_; s.bass = bass + r5_ * s.bassAmps;
        s.midAmps = (c - mid) * mid_; s.mid = mid + r6_ * s.midAmps;
        s.lag = y - c; s.lagAmps = (s.lag - lag) * g4_;
        return y;
    }

    double clip (State& s, double y) const noexcept
    {
        // What the capacitors say before anything flows, and the open voltage at the diodes.
        const double front = y - s.couple - r7_ * s.coupleAmps, dark = s.dark + r8_ * s.darkAmps, pass = s.pass + r9_ * s.passAmps, end = byDark_ * dark + byPass_ * pass;
        const double open = ohms_ * (front * front_ + end * load_);
        const double before = openBefore (s);
        double amps, stored;
        germanium (s, open, amps, stored);

        // Mean current over the step, with the open voltage running in a straight line: the difference of
        // integral i dv + R i^2 / 2  over the way.
        const double way = open - before;
        double flown = amps;                      // the current at the end that would have carried as much
        if (std::abs (way) > 1.0e-4) flown = 2.0 * (stored - s.stored + 0.5 * ohms_ * (amps * amps - s.amps * s.amps)) / way - s.amps;
        s.amps = amps; s.stored = stored;

        // The capacitors get the charge that really flowed ...
        const double v = open - ohms_ * flown, down = (v - end) * load_;
        s.couple += r7_ * ((front - v) * front_ + s.coupleAmps);
        s.dark = end + foot_ * down; s.pass = pass + r9_ * (s.dark - pass) * leak_;
        // ... and stand from now on in the currents of this very moment.
        const double drive = y - s.couple, now = (drive * 1.0e-3 + s.dark * bySlide_ - amps) * alone_, through = (s.dark - s.pass) * 1.0e-6;
        s.coupleAmps = (drive - now) * 1.0e-3; s.darkAmps = (now - s.dark) * bySlide_ - through; s.passAmps = through;
        return follower_.run (s.dark - s.pass, s.held) * volume_;
    }

private:
    // A gold-bonded germanium diode, laid through 0.35 V at 5 mA: ours, the makers print only an upper limit.
    static constexpr double kIs = 2.0e-7, kWide = 1.35 * circuit::kVt;

    double openBefore (const State& s) const noexcept { return s.y * kWide + ohms_ * s.amps; }

    // y + bite sinh y = open voltage, in units of kWide. Gives the current and the integral of i dv.
    void germanium (State& s, double open, double& amps, double& stored) const noexcept
    {
        const double a = std::abs (open) * (1.0 / kWide), last = std::abs (s.y), way = a - last - std::abs (s.amps) * ohms_ * (1.0 / kWide);
        double y = a * flat_;
        if (s.y * open > 0.0 && std::abs (way) < 3.0) y = std::min (y, std::max (0.0, last + way * s.ease)); // on from the last answer
        else if (a > 12.0) y = roughLog ((a - roughLog (a * perHalf_)) * perHalf_);                         // or from nothing
        double half = 0.0, full = 1.0, d = 0.0;
        for (int n = 0; n < 40; ++n)
        {
            const double e = quickExp (y), r = quickExp (-y);
            half = 0.5 * (e - r); full = 0.5 * (e + r);
            s.ease = 1.0 / (1.0 + bite_ * full); d = (a - y - bite_ * half) * s.ease;
            if (std::abs (d) < 0.5) d -= 0.5 * bite_ * half * s.ease * d * d; // the tangent, and close to the answer its bend as well
            y += d;
            if (std::abs (d) < 0.02) break;
        }
        s.y = open > 0.0 ? y : -y;
        amps = (open > 0.0 ? a - y : y - a) * kWide * perOhms_;
        stored = 2.0 * kIs * kWide * (full + d * (half + 0.5 * d * (full + d * half * (1.0 / 3.0))) - 1.0);
    }

    double rate_ = 384000.0, gain_ = 0.0, filter_ = 0.0, level_ = 0.0, volume_ = 0.0;
    double inGain_ = 1.0, inK_ = 0.0, topK_ = 1.0;
    OpAmp amp_;
    double r4_ = 1.0, g4_ = 1.0, r5_ = 0.0, r6_ = 0.0, bass_ = 0.0, mid_ = 0.0, share_ = 1.0, fromBass_ = 0.0, fromMid_ = 0.0, fromLag_ = 0.0;
    double r7_ = 0.0, r8_ = 0.0, r9_ = 0.0, slide_ = 1.5e3, byDark_ = 1.0, byPass_ = 0.0, leak_ = 0.0, front_ = 1.0e-3, load_ = 0.0, foot_ = 0.0, ohms_ = 1.0, bySlide_ = 0.0, alone_ = 1.0, bite_ = 0.0, perHalf_ = 1.0, flat_ = 1.0, perOhms_ = 1.0;
    Follower follower_;
};
} // namespace mr::drive::chip
