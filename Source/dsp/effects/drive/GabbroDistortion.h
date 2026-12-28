#pragma once
// Gabbro Distortion: the distortion with two switches, from the values of a published trace.
//
// What makes it itself:
//   Clipping   two silicon diodes, or a MOSFET against a Schottky diode. The MOSFET's gate is tied to its
//              source, so its channel stays shut and the diode in its body does the work: 0.66 V one way.
//              The Schottky diode is a sharp junction of 0.35 V with 55 ohms behind it (data sheet), so the other
//              way the wave does not stop but goes on rising slowly. The capacitors in front and
//              behind carry no direct current and so take most of the unevenness out again.
//   Fat        6.8 uF beside the 2.2 uF of the bass leg let four times lower notes have the full gain, and
//              2.2 nF at the follower's gate take off treble, more of it the further the filter is closed.
//   Op-Amp     it comes with the later chip; the older one can take its place. That one is faster,
//              reaches a volt further and falls quicker than it rises.
// A Schottky diode protects the supply: 8.75 V are left.

#include "ChipDrive.h"

namespace mr::drive::chip
{
class GabbroEngine
{
public:
    static constexpr int kClipping = 3, kFat = 4, kBlend = 5, kOpAmp = 6;
    static constexpr double kTrimDb = 4.0, kSupply = 8.75;
    Chip chips[2] { { 0.6e6, 3.0e5, 3.0e5, 4.0e5, 2.3 }, { 1.0e6, 2.0e5, 2.86e5, 3.0e5, 3.4 } };

    // One way through a clipper: a junction with a resistance behind it.
    struct Way { double is, wide, ohms; };
    // Silicon as in the first model; the diode in the body of a BS170; a BAT41 read from its data sheet's curve: 0.29 V at 0.1 mA, 0.40 V at 1 mA, 0.47 V at 2 mA.
    Way ways[2][2]                                // [clipping][out of the node, into it]
    {
        { { 2.52e-9, 1.752 * circuit::kVt, 0.0 }, { 2.52e-9, 1.752 * circuit::kVt, 0.0 } },
        { { 1.6e-14, circuit::kVt, 0.0 }, { 2.3e-9, 1.02 * circuit::kVt, 55.0 } }
    };

    struct State
    {
        double in = 0.0, top = 0.0;
        OpAmp::State amp;
        double bass = 0.0, mid = 0.0, lag = 0.0;                  // volts across the bass leg, 4.7 uF and 100 pF; and what flows
        double bassAmps = 0.0, midAmps = 0.0, lagAmps = 0.0;
        double couple = 0.0, shunt = 0.0, pass = 0.0, fat = 0.0;  // conductance times voltage plus current
        double y = 0.0, ease = 1.0, amps = 0.0, stored = 0.0, gate = 0.0, held = 0.0; // the junction that conducts, in units of its own
    };

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        const double b = 22.0e-9 * 1.0e6 + 1.0e-9 * 1.001e6, c = 22.0e-9 * 1.0e6 * 1.0e3 * 1.0e-9, root = std::sqrt (b * b - 4.0 * c);
        inGain_ = 22.0e-9 * 1.0e6 / (0.5 * (b + root));
        inK_ = 0.5 / (rate * 0.5 * (b + root) + 0.5); topK_ = 0.5 / (rate * 0.5 * (b - root) + 0.5);
        follower_.prepare (rate, kSupply);
        knobs (gain_, filter_, level_);
    }

    static int on (float v) noexcept { return v >= 0.5f ? 1 : 0; }
    bool differs (const float* v) const noexcept { return on (v[kClipping]) != clipping_ || on (v[kFat]) != fat_ || on (v[kOpAmp]) != opamp_; }
    void choose (const float* v) noexcept { clipping_ = on (v[kClipping]); fat_ = on (v[kFat]); opamp_ = on (v[kOpAmp]); knobs (gain_, filter_, level_); }
    // The 6.8 uF hang on the same node as the 2.2 uF and take over their voltage; the 2.2 nF that of the gate.
    void changed (State& s) const noexcept { s.fat = gFat_ * s.gate; s.y = s.amps = s.stored = 0.0; s.ease = 1.0; }
    static void settle (State& s) noexcept { s = {}; }
    static bool tidy (State& s) noexcept
    {
        for (double* x : { &s.in, &s.top, &s.amp.out, &s.amp.pace, &s.bass, &s.mid, &s.lag, &s.bassAmps, &s.midAmps, &s.lagAmps, &s.couple, &s.shunt, &s.pass, &s.fat, &s.y, &s.amps, &s.stored, &s.held }) if (std::abs (*x) < 1.0e-25) *x = 0.0;
        return std::abs (s.amp.out) + std::abs (s.y) + std::abs (s.held) + std::abs (s.couple) + std::abs (s.bass) + std::abs (s.pass) < 1.0e6;
    }

    void knobs (double gain, double filter, double level) noexcept
    {
        gain_ = gain; filter_ = filter; level_ = level;
        // Feedback: DISTORTION beside 100 pF against 47 ohms with 2.2 or 9 uF and 560 ohms with 4.7 uF.
        const double r = 100.0e3 * gain + 1.0, legs = 47.0 * 560.0 / (47.0 + 560.0);
        amp_.prepare (chips[opamp_], rate_, legs / (r + legs));
        gLag_ = rate_ * (1.0 + kLinger) * 100.0e-12; rLag_ = 1.0 / gLag_;
        rBass_ = 0.5 / (rate_ * (fat_ ? 9.0e-6 : 2.2e-6)); rMid_ = 0.5 / (rate_ * 4.7e-6);
        bass_ = 1.0 / (47.0 + rBass_); mid_ = 1.0 / (560.0 + rMid_);
        const double back = 1.0 / r + 1.0 / rLag_, all = 1.0 / (back + bass_ + mid_);
        share_ = back * all; fromBass_ = bass_ * all; fromMid_ = mid_ * all; fromLag_ = all / rLag_;
        amp_.loop (share_);

        // Clipper node: 4.7 uF and 1k in front; filter, 3.3 nF, 22 nF, and at the gate 1M and perhaps 2.2 nF.
        const double t = 2.0 * rate_, g7 = t * 4.7e-6;
        g8_ = t * 3.3e-9; g9_ = t * 22.0e-9; gFat_ = fat_ ? t * 2.2e-9 : 0.0; r7_ = 1.0 / g7;
        const double end = 1.0 / (g9_ + gFat_ + 1.0e-6);
        gateBack_ = end; gate_ = g9_ * end; rest_ = 1.0 - gate_;
        front_ = 1.0 / (1.0e3 + r7_); slide_ = 1.0 / (100.0e3 * filter + 1.0 + 1.5e3);
        node_ = 1.0 / (slide_ + g8_ + g9_ * rest_);
        ohms_ = 1.0 / (front_ + slide_ * (1.0 - slide_ * node_));
        fromOut_ = ohms_ * front_; fromNode_ = ohms_ * slide_ * node_;
        volume_ = (100.0e3 * level + 1.0) / Follower::kTrack;
        for (int i = 0; i < 2; ++i) { const Way& w = ways[clipping_][i]; path_[i] = { w.is, w.wide, ohms_ + w.ohms, (ohms_ + w.ohms) * w.is / w.wide, 1.0 / w.wide, 0.0, 0.0, 1.0 / (ohms_ + w.ohms) }; path_[i].edge = 8.0 - std::log (path_[i].bite); path_[i].perBite = 1.0 / path_[i].bite; }
    }

    double run (State& s, double volts) const noexcept { return clip (s, amplify (s, volts)); }

    double amplify (State& s, double volts) const noexcept
    {
        double d = (volts - s.in) * inK_; const double low = d + s.in; s.in = low + d;
        d = ((volts - low) * inGain_ - s.top) * topK_; const double b = d + s.top; s.top = b + d;

        // op-amp
        const double bass = s.bass + rBass_ * s.bassAmps, mid = s.mid + rMid_ * s.midAmps, lag = s.lag + rLag_ * kLinger * s.lagAmps;
        const double foot = fromBass_ * bass + fromMid_ * mid - fromLag_ * lag, y = amp_.run (s.amp, b, foot), c = share_ * y + foot;
        s.bassAmps = (c - bass) * bass_; s.bass = bass + rBass_ * s.bassAmps;
        s.midAmps = (c - mid) * mid_; s.mid = mid + rMid_ * s.midAmps;
        s.lag = y - c; s.lagAmps = (s.lag - lag) * gLag_;
        return y;
    }

    double clip (State& s, double y) const noexcept
    {
        const double push = y - s.couple * r7_, pull = s.shunt + rest_ * s.pass + gate_ * s.fat, open = fromOut_ * push + fromNode_ * pull;
        const double before = s.y == 0.0 ? 0.0 : openBefore (s), was = s.amps, wasStored = s.stored;
        conduct (s, open);
        double amps = s.amps;
        const double travel = open - before;
        if (std::abs (travel) > 1.0e-4) amps += (s.stored - wasStored + 0.5 * ohms_ * (s.amps * s.amps - was * was)) / travel - 0.5 * (s.amps + was); // the mean over the step, exact while the open voltage runs in a straight line

        const double v = open - ohms_ * amps, j = (slide_ * v + pull) * node_, k = gate_ * j + gateBack_ * (s.fat - s.pass);
        s.couple += 2.0 * (push - v) * front_;
        s.shunt = 2.0 * g8_ * j - s.shunt;
        s.pass = 2.0 * g9_ * (j - k) - s.pass;
        s.fat = 2.0 * gFat_ * k - s.fat;
        s.gate = k;
        return follower_.run (k, s.held) * volume_;
    }

private:
    struct Path { double is, wide, ohms, bite, per, edge, perBite, perOhms; };

    double openBefore (const State& s) const noexcept { const Path& w = path_[s.y > 0.0 ? 0 : 1]; return s.y * w.wide + w.ohms * s.amps; }

    // y + bite (exp y - 1) = open voltage, in units of the junction that it opens. The resistance
    // behind the junction belongs to the way in front of it. `stored` is the integral of i dv at the node.
    void conduct (State& s, double open) const noexcept
    {
        const Path& w = path_[open > 0.0 ? 0 : 1];
        const double a = std::abs (open) * w.per;
        const double last = std::abs (s.y), way = a - last - std::abs (s.amps) * w.ohms * w.per;
        double y = a;
        if (s.y * open > 0.0 && std::abs (way) < 3.0) y = std::min (a, std::max (0.0, last + way * s.ease)); // on from the last answer
        else if (a > w.edge) y = roughLog ((a - roughLog (a * w.perBite)) * w.perBite);                     // or from nothing
        double e = 0.0, step = 0.0;
        for (int n = 0; n < 60; ++n)
        {
            e = w.bite * quickExp (std::min (y, 80.0));
            s.ease = 1.0 / (1.0 + e); step = (a - y - e + w.bite) * s.ease;
            if (std::abs (step) < 0.5) step -= 0.5 * e * s.ease * step * step; // the tangent, and close to the answer its bend as well
            y += step;
            if (std::abs (step) < 0.02) break;
        }
        y = std::max (y, 0.0);
        const double amps = (a - y) * w.wide * w.perOhms;
        s.stored = w.wide * (amps - w.is * y) + 0.5 * (w.ohms - ohms_) * amps * amps;
        s.y = open > 0.0 ? y : -y; s.amps = open > 0.0 ? amps : -amps;
    }

    double rate_ = 384000.0, gain_ = 0.0, filter_ = 0.0, level_ = 0.0, volume_ = 0.0;
    double inGain_ = 1.0, inK_ = 0.0, topK_ = 1.0;
    OpAmp amp_;
    double rBass_ = 0.0, rMid_ = 0.0, rLag_ = 1.0, gLag_ = 1.0, bass_ = 0.0, mid_ = 0.0, share_ = 1.0, fromBass_ = 0.0, fromMid_ = 0.0, fromLag_ = 0.0;
    double g8_ = 1.0, g9_ = 1.0, gFat_ = 0.0, r7_ = 0.0, gateBack_ = 0.0, gate_ = 1.0, rest_ = 0.0, front_ = 0.0, slide_ = 0.0, node_ = 0.0, ohms_ = 1.0, fromOut_ = 0.0, fromNode_ = 0.0;
    Path path_[2] { { 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0 }, { 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0 } };
    int clipping_ = 1, fat_ = 1, opamp_ = 0;
    Follower follower_;
};
} // namespace mr::drive::chip
