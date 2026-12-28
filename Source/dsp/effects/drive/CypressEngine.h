#pragma once
// Three amplifiers made of single transistors, and no chip: a pair of JFETs, a PNP transistor
// that works against a resistor (the first two) or a current source (the third), and a
// feedback path. What sets this pedal apart is that the third one, which lifts the lows, is
// built the same way as the two that distort, that its input buffer stands on a current source,
// and that with Level far up the output follower is the first to end, on the way down.
// The switch exchanges parts in three places: a path beside the bass resistor in front of the
// diodes, a larger capacitor into the second amplifier, and other values in the tone control
// and the bass lift.
//
// All three are solved in one go. The unknown of each is the voltage from base to emitter of
// its PNP transistor; the fourth lane is the node with the diodes. Between two steps:
//   - each amplifier hears what the part before it gave one step (2.6 us) ago;
//   - the drains of a pair have the voltage they have at rest;
//   - a transistor near the end of its range follows a hyperbola instead of a second junction;
//   - the output follower is a gain of 0.992 with an end below.

#include "OwnEngine.h"

namespace mr::drive
{
class CypressEngine
{
public:
    static constexpr bool kOutputDone = true;
    struct State
    {
        Quad x {}, dx {}, millerPast {}, millerLast {}, backPast {}, backLast {}, legPast {}, legLast {};
        double in = 0.0, between = 0.0, first = 0.0, second = 0.0, third = 0.0, open = 0.0, follows = 1.0, diodes = 0.0, outIn = 0.0, outHeld = 0.0, amps = 0.0, ampsBefore = 0.0, lifted = 0.0, v = 0.6, rest = kMiddle;
        RcWeb::Memory net, tone, lift;
        long long unsolved = 0; int most = 0;
    };

    void prepare (double rate) noexcept
    {
        rate_ = rate; const double g = 1.5 * rate;
        in_.set (rate, 1.01e6 * 2.0e-6); between_.set (rate, 220.0e3 * 100.0e-9); out_.set (rate, 100.0e3 * 1.0e-6); plug_.set (rate, 110.0e3 * 1.0e-6);
        // lanes: first, second, third amplifier, diodes
        const double series = 1.0 / (kMillerOhms + 1.0 / (g * 220.0e-12));
        miller_ = Quad::of (g * 47.0e-12, g * 47.0e-12, series, 0.0);
        backCap_ = Quad::of (g * 47.0e-12, g * 100.0e-12, g * 2.2e-9, 0.0);
        legOne_ = 1.0 / (1.5e3 + 1.0 / (g * 150.0e-9)); legTwo_ = 1.0 / (2.2e3 + 1.0 / (g * 1.0e-6));
        legShare_ = Quad::of (legOne_ / (g * 150.0e-9), legTwo_ / (g * 1.0e-6), 0.0, 0.0);
    }

    void position (int custom) noexcept
    {
        // between the stages; nodes 0: behind the 330k, 1: behind the 100k, 2: the diodes, 3: above the 15k, 4: gate, 5: the extra path
        net_.begin (rate_);
        net_.ohms (RcWeb::driven, 0, 330.0e3); net_.farads (0, 2, 220.0e-12);
        net_.ohms (RcWeb::driven, 1, 100.0e3); net_.farads (1, 2, 100.0e-9); net_.farads (1, 3, 47.0e-9);
        net_.ohms (2, 3, 1.0e6); net_.ohms (3, RcWeb::ground, 15.0e3);
        net_.farads (2, 4, custom ? 102.2e-9 : 2.2e-9); net_.ohms (4, RcWeb::ground, 1.0e6);
        if (custom) { net_.farads (2, 5, 0.5e-6); net_.ohms (5, 3, 10.0e3); }
        net_.finish (custom ? 6 : 5, { 2 }, { 4 }, { 2 });
        across_ = net_.tapAPerAmp();

        // the leg of the third amplifier; nodes 0: between the capacitors, 1: base, 2: emitter, counted from half the supply
        lift_.begin (rate_);
        lift_.farads (RcWeb::driven, 0, 56.0e-9); lift_.farads (0, 1, custom ? 68.0e-9 : 56.0e-9); lift_.ohms (0, 2, custom ? 820.0 : 1.2e3);
        lift_.ohms (2, RcWeb::ground, 10.0e3); lift_.ohms (1, RcWeb::ground, 470.0e3);
        lift_.finish (3, { 1, 2 }, { 2 }, { 2, 1, 1.0 / 301.0, -kMiddle / 10.0e3 });

        shunt_ = custom ? 10.3e-9 : 5.6e-9; high_ = custom ? 40.0e-9 : 18.0e-9;
        tone (toneShare_, levelShare_);
    }

    void gain (double share) noexcept { share_ = share; tie(); }

    void tone (double tone, double level) noexcept
    {
        // nodes 0: behind the 5.6k, 1: top of the tone track, 2: its low end, 3: wiper, 4: wiper of the level, 5: gate of the third amplifier
        toneShare_ = tone; levelShare_ = level;
        tone_.begin (rate_);
        tone_.ohms (RcWeb::driven, 0, 5.6e3); tone_.farads (RcWeb::driven, 0, 6.8e-9); tone_.farads (0, RcWeb::ground, shunt_); tone_.farads (0, 1, high_);
        tone_.ohms (1, 3, 10.0e3 * (1.0 - tone) + 1.0); tone_.ohms (3, 2, 10.0e3 * tone + 1.0); tone_.farads (2, RcWeb::ground, 18.0e-9);
        tone_.ohms (3, 4, 100.0e3 * (1.0 - level) + 1.0); tone_.ohms (4, RcWeb::ground, 100.0e3 * level + 1.0); tone_.farads (4, 5, 47.0e-9); tone_.ohms (5, RcWeb::ground, 470.0e3);
        tone_.finish (6, { 5 }, { 5 }, { RcWeb::ground });
        tie();
    }

    void settle (State& s) const noexcept
    {
        s = {};
        s.between = kMiddle + kPinch - drop();
        double x[3], miller[3], out[3]; alignas (32) double spill[4]; spill_.store (spill);
        for (int k = 0; k < 3; ++k)
        {
            double i = kMiddle;
            for (int n = 0; n < 12; ++n)
            {
                const double lost = kSoft / ((k < 2 ? kEnd : kEndToo) - i) * spill[k], collector = 4.0 * lost + (k < 2 ? i / 2.2e3 : kPull + kLoad * (i - kMiddle)); x[k] = circuit::kVt * std::log (collector / kIs);
                const double p = x[k] + (k < 2 ? 0.0 : kEmitterOhms * collector * (1.0 + 1.0 / kBf));
                const double id = p / (k < 2 ? 2.2e3 : 2.7e3) + collector / kBf + lost, u = std::sqrt (id / kBeta), f = kMiddle + kPinch - u;
                i = f + std::sqrt (f / ((k < 2 ? 4.7e3 : 5.6e3) * kBeta) - u * u) - kPinch;
                miller[k] = i - kSupply + p;
            }
            out[k] = i;
        }
        s.x = Quad::of (x[0], x[1], x[2], 0.0); s.millerPast = s.millerLast = Quad::of (miller[0], miller[1], miller[2], 0.0);
        s.legPast = s.legLast = Quad::of (out[0], out[1], 0.0, 0.0);
        s.rest = out[2]; s.first = out[0]; s.lifted = out[2] - kMiddle;
        for (int c = 0; c < 3; ++c) s.net.rest (c, out[0]);
        s.tone.rest (1, out[1]); s.tone.rest (2, out[1]);
        double lo = 0.2, hi = 0.9;
        for (int n = 0; n < 50; ++n) { s.v = 0.5 * (lo + hi); const double e = kIs * std::exp (s.v / circuit::kVt); (e * (10.0e3 + 470.0e3 / 301.0) + s.v > kMiddle ? hi : lo) = s.v; }
        s.amps = s.ampsBefore = kIs * std::exp (s.v / circuit::kVt);
        const double base = -s.amps * 470.0e3 / 301.0, emitter = base - s.v;
        s.lift.rest (0, s.lifted - emitter); s.lift.rest (1, emitter - base);
    }

    double run (State& s, double volts) const noexcept
    {
        // input capacitor, the follower on its current source, the capacitor behind it
        const double source = std::clamp (in_.high (volts, s.in) * (1.0 / 1.01) + kMiddle + kPinch - drop(), 0.0, kSupply - 0.2);
        const double gate = between_.high (source, s.between) + kMiddle;

        auto net = net_.open (s.net), tone = tone_.open (s.tone), lift = lift_.open (s.lift);
        const double ampsNow = std::max (2.0 * s.amps - s.ampsBefore, 0.0); // what the transistor of the bass lift will be found to do: it is solved after the rest
        const double netDraw = net.draw() - s.diodes * net_.drawPerAmp(), toneDraw = tone.draw(), liftDraw = lift.draw() + ampsNow * lift_.drawPerAmp();
        net_.drive (net, s.first);
        const double open = net.tapA();

        const Quad one = Quad::all (1.0), half = Quad::all (0.5), quarter = Quad::all (0.25), supply = Quad::all (kSupply), pinch = Quad::all (kPinch), beta = Quad::all (kBeta);
        // the feedback path: other gate = share * output + b
        const Quad legs = halves (leg_ * s.legPast, Quad::all (liftLeg_ * kMiddle - liftDraw));
        const Quad b = (legs - backCap_ * s.backPast) * norm_;
        const Quad known = Quad::of (-netDraw, -toneDraw, -kPull + kLoad * kMiddle, 0.0) + mulAdd (back_, b, backCap_ * s.backPast) + miller_ * (supply + s.millerPast);
        // the pairs: gates counted from the pinch-off voltage
        const Quad a = Quad::of (gate, s.second + kMiddle, s.third + kMiddle, 0.0) + pinch, tail = tail_;
        const Quad positive = higher (a, Quad::all (0.0));
        const Quad alone = (positive + half * tail - root (mulAdd (tail, positive, quarter * tail * tail))) * tailMho_; // the other JFET is off

        Quad x = withLast (s.x + s.dx, s.x.lane<3>() + (open - s.open) * s.follows);
        Quad i, p, di, dp, wants, step, least = Quad::all (-20.0), most = Quad::all (4.0); double slopeK = 1.0;
        int n = 0;
        for (;;)
        {
            const Quad e = expQuad (x * perVolt_) * saturation_, ex = e * perVolt_;
            p = mulAdd (e, emitter_, x); dp = mulAdd (ex, emitter_, one);
            wants = (e + known - miller_ * p) * perAmp_; di = (ex - miller_ * dp) * perAmp_;
            // near the supply the transistor lets go gradually: a hyperbola between what it wants and
            // the end; what does not come out goes to its base, a quarter of it
            const Quad inside = higher (wants, lowest_), dw = where (above (wants, lowest_), di), beyond = half * (inside - highest_), reach = root (mulAdd (beyond, beyond, soft_));
            const Quad give = reach - beyond, take = reach + beyond, twice = reach + reach; // to the end, from the wish; di / dw is give / twice
            i = inside - take;

            const Quad other = mulAdd (shareBack_, i, b) + pinch, sum = a + other, apart = a - other;
            const Quad under = mulAdd (quarter * tail, sum, mulAdd (Quad::all (0.0625) * tail, tail, Quad::all (-0.25) * apart * apart));
            const Quad f = mulAdd (half, sum, quarter * tail) - root (higher (under, Quad::all (0.0))), u = a - f, w = other - f;
            const Quad pair = both (above (under, Quad::all (0.0)), both (above (u, Quad::all (0.0)), above (w, Quad::all (0.0))));
            const Quad drain = pick (pair, beta * u * u, where (above (a, other), alone));
            const Quad slopeTop = where (pair, Quad::all (2.0 * kBeta) * u * w), slopeBottom = pick (pair, u + w + half * tail, one);

            const Quad miss = mulAdd (p, drainMho_, mulAdd (e, Quad::all (1.0 / kBf), mulAdd (spill_, take, miller_ * (i - supply + p - s.millerPast)))) - drain;
            const Quad slope = mulAdd (twice, mulAdd (dp, drainMho_ + miller_, ex * Quad::all (1.0 / kBf)), dw * mulAdd (spill_, take, miller_ * give)); // times twice
            // two diodes each way: a hyperbolic sine
            const double k = x.lane<3>(), up = e.lane<3>(), down = kDiode * kDiode / up;
            slopeK = 1.0 + across_ * kPerDiodeVolt * (up + down);
            const Quad top = withLast (miss * slopeBottom * twice, k - open + across_ * (up - down)), bottom = withLast (higher (mulAdd (slope, slopeBottom, slopeTop * shareBack_ * dw * give), Quad::all (1.0e-4) * slopeBottom * twice), slopeK);

            // not far into an exponential at once
            Quad next = higher (lower (x - top / bottom, higher (x + room_, knee_)), lower (x - room_, lowKnee_));
            // what is asked for rises with x: between two tries on either side of the answer lies the answer
            const Quad over = above (top, Quad::all (0.0));
            most = pick (over, x, most); least = pick (over, least, x);
            const Quad middle = pick (above (near_, size (next - x)), next, half * (most + least));
            next = n > 8 && (n & 1) != 0 ? middle : pick (both (above (most, next), above (next, least)), next, middle);
            step = next - x; x = next;
            if (every (above (near_, size (step)))) break;
            if (++n >= 40) { ++s.unsolved; break; }
        }
        if (n > s.most) s.most = n;

        const Quad inside = higher (mulAdd (di, step, wants), lowest_), beyond = half * (inside - highest_);
        i = inside - beyond - root (mulAdd (beyond, beyond, soft_)); p = mulAdd (dp, step, p);
        const Quad moved = x - s.x; s.dx = where (above (Quad::all (0.004), size (moved)), moved); s.x = x; // round a corner the way back is no guide
        s.open = open; s.follows = 1.0 / slopeK;

        const Quad other = mulAdd (shareBack_, i, b), four = Quad::all (4.0 / 3.0), third = Quad::all (-1.0 / 3.0);
        const auto keep = [&] (Quad& past, Quad& last, Quad v) { past = mulAdd (v, four, last * third); last = v; };
        const Quad across = i - supply + p;
        keep (s.millerPast, s.millerLast, across - millerOhms_ * miller_ * (across - s.millerPast));
        keep (s.backPast, s.backLast, i - other);
        keep (s.legPast, s.legLast, mulAdd (legShare_, other - s.legPast, s.legPast));

        // the transistor of the bass lift: a follower that runs out of current when the lows are large
        s.lifted = other.lane<2>() - kMiddle;
        const double base = lift.tapA() + lift_.tapAPerVolt() * s.lifted, per = lift_.tapAPerAmp();
        double v = s.v, amps = 0.0;
        for (int m = 0; m < 24; ++m)
        {
            const double e = kIs * expOne (v * (1.0 / circuit::kVt)), g = e * (1.0 / circuit::kVt);
            const double next = std::min (v + (base + per * e - v) / (1.0 - per * g), std::max (v + 2.0 * circuit::kVt, 0.55)), d = next - v;
            v = next; amps = e + g * d;
            if (std::abs (d) < 2.0e-5) break;
        }
        s.v = v; s.ampsBefore = s.amps; s.amps = amps;
        lift_.drive (lift, s.lifted); lift_.into (lift, amps); RcWeb::keep (s.lift, lift);

        s.diodes = (open - x.lane<3>()) / across_;
        net_.into (net, -s.diodes); RcWeb::keep (s.net, net);
        s.first = i.lane<0>(); s.second = net.tapB();
        tone_.drive (tone, i.lane<1>()); RcWeb::keep (s.tone, tone);
        s.third = tone.tapA();
        // The output follower stands on 10k and feeds a capacitor: downwards it runs out of current
        // before the third amplifier runs out of supply. Its state is what that capacitor holds.
        const double top = out_.high (i.lane<2>() - s.rest, s.outIn), floor = (s.outHeld - 10.0 * kFoot) * (1.0 / 11.0), over = 0.5 * (top - floor);
        const double follower = floor + over + std::sqrt (over * over + kFootSoft);
        return plug_.high (follower - footAdds_, s.outHeld);
    }

private:
    static constexpr double kSupply = 8.05, kMiddle = 0.5 * kSupply;
    // the transistors, general data-sheet figures as in Parts.h; the drain voltage at rest is in kBeta
    static constexpr double kPinch = 0.6, kBeta = 0.0045 / (0.6 * 0.6) * 1.034, kIs = 1.0e-14, kBf = 300.0;
    static constexpr double kDiode = 2.52e-9, kPerDiodeVolt = 1.0 / (2.0 * 1.752 * circuit::kVt);
    // the third amplifier: its emitter resistor, the current that two diodes over 330 ohms allow, what hangs on its output, the resistor in series with its compensation
    static constexpr double kEmitterOhms = 100.0, kPull = 1.312e-3, kLoad = 1.0e-5, kMillerOhms = 1.0e3;
    static constexpr double kEnd = kSupply - 0.05, kEndToo = kSupply - 0.27, kSoft = 0.003;   // where the outputs end, and how softly, volts squared
    static constexpr double kFoot = 3.29, kFootSoft = 0.006;       // where the output follower's emitter rests above ground, and how softly it ends, volts squared
    static double drop() noexcept { return std::sqrt (1.2e-3 / kBeta); }     // of the input follower, at a current that never changes

    void tie() noexcept
    {
        liftLeg_ = lift_.drawPerVolt();
        const Quad one = Quad::all (1.0), back = Quad::of (1.0 / (22.0e3 + 250.0e3 * share_ + 1.0), 1.0 / (33.0e3 + 250.0e3 * share_ + 1.0), 1.0 / 6.8e3, 0.0) + backCap_;
        leg_ = Quad::of (legOne_, legTwo_, liftLeg_, 1.0);
        back_ = back; norm_ = one / (back + leg_); shareBack_ = back * norm_;
        const Quad load = Quad::of (1.0 / 2.2e3 + net_.drawPerVolt(), 1.0 / 2.2e3 + tone_.drawPerVolt(), kLoad, 1.0);
        const Quad all = load + back * (one - shareBack_) + miller_, amplifiers = above (Quad::of (1.0, 1.0, 1.0, 0.0), Quad::all (0.5));
        perAmp_ = where (amplifiers, one / all); spill_ = where (amplifiers, Quad::all (0.25) * all);
    }

    const double footAdds_ = std::sqrt (kFoot * kFoot * 25.0 / 121.0 + kFootSoft) - kFoot * 5.0 / 11.0; // what the soft end adds at rest
    double rate_ = 384000.0, legOne_ = 0.0, legTwo_ = 0.0, liftLeg_ = 0.0, across_ = 1.0, share_ = 0.0, toneShare_ = 0.5, levelShare_ = 0.3, shunt_ = 5.6e-9, high_ = 18.0e-9;
    Coupling in_, between_, out_, plug_;
    RcWeb net_, tone_, lift_;
    Quad miller_ = Quad::all (0.0), backCap_ = miller_, legShare_ = miller_, leg_ = miller_, back_ = miller_, norm_ = miller_, shareBack_ = miller_, perAmp_ = miller_, spill_ = miller_;
    const Quad perVolt_ = Quad::of (1.0 / circuit::kVt, 1.0 / circuit::kVt, 1.0 / circuit::kVt, kPerDiodeVolt), saturation_ = Quad::of (kIs, kIs, kIs, kDiode);
    const Quad emitter_ = Quad::of (0.0, 0.0, kEmitterOhms * (1.0 + 1.0 / kBf), 0.0), millerOhms_ = Quad::of (0.0, 0.0, kMillerOhms, 0.0), drainMho_ = Quad::of (1.0 / 2.2e3, 1.0 / 2.2e3, 1.0 / 2.7e3, 1.0);
    const Quad tailMho_ = Quad::of (1.0 / 4.7e3, 1.0 / 4.7e3, 1.0 / 5.6e3, 1.0 / 5.6e3), tail_ = tailMho_ * Quad::all (1.0 / kBeta);
    const Quad near_ = Quad::all (2.0e-5);
    // the outputs end a little below the supply; the third one also where its current source gives up
    const Quad lowest_ = Quad::of (-1.0, -1.0, 0.23, -1.0), highest_ = Quad::of (kEnd, kEnd, kEndToo, 1.0), soft_ = Quad::all (kSoft);
    const Quad room_ = Quad::of (2.0 * circuit::kVt, 2.0 * circuit::kVt, 2.0 * circuit::kVt, 1.5 / kPerDiodeVolt), knee_ = Quad::of (0.6, 0.6, 0.6, 0.9), lowKnee_ = Quad::of (-1.0e3, -1.0e3, -1.0e3, -0.9);
};
} // namespace mr::drive
