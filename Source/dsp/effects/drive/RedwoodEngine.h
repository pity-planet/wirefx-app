#pragma once
// Two amplifiers of single transistors, a lopsided string of rectifier diodes between them,
// and a chip that lifts the lows. The changes that make this pedal: twice the capacitor at
// the input, power rectifiers where small signal diodes were, two one way and one the other,
// so that the two halves of a wave are not held alike, and a larger capacitor in front of the
// tone control, to which the switch adds twice as much again.
//
// Every step has four junctions to find, and they are found together: base to emitter of the
// PNP transistor in either amplifier, the node of the diodes, and base to emitter of the
// transistor that plays the coil in the bass lift. One exponential serves all four; the lone
// diode needs none of its own, because one drop is half of two. Between two steps:
//   - each part hears what the one before it gave one step (2.6 us) ago;
//   - the drains of a pair have the voltage they have at rest;
//   - a transistor near the end of its range follows a hyperbola instead of a second junction;
//   - the chip is ideal up to a volt from either supply, the output follower a gain of 0.992.

#include "OwnEngine.h"

namespace mr::drive
{
class RedwoodEngine
{
public:
    static constexpr bool kOutputDone = false;
    struct State
    {
        Quad x {}, dx {}, millerPast {}, millerLast {}, backPast {}, backLast {}, legPast {}, legLast {}; // lanes: two amplifiers, diodes, the transistor of the bass lift
        double in = 0.0, source = 0.0, between = 0.0, first = 0.0, second = 0.0, third = 0.0, open = 0.0, follows = 1.0, diodes = 0.0;
        double chip = 0.0, chipPast = 0.0, chipLast = 0.0;     // the chip's other input; what its feedback capacitor remembers
        bool atRail = false;
        RcWeb::Memory net, tone, lift;
        long long unsolved = 0; int most = 0;
    };

    void prepare (double rate) noexcept
    {
        rate_ = rate; const double g = 1.5 * rate;
        in_.set (rate, 1.01e6 * 100.0e-9); between_.set (rate, 220.0e3 * 100.0e-9);
        miller_ = Quad::of (g * 47.0e-12, g * 100.0e-12, 0.0, 0.0); backCap_ = miller_;
        const double one = 1.0 / (1.5e3 + 1.0 / (g * 150.0e-9)), two = 1.0 / (2.2e3 + 1.0 / (g * 1.0e-6));
        leg_ = Quad::of (one, two, 1.0, 1.0); legShare_ = Quad::of (one / (g * 150.0e-9), two / (g * 1.0e-6), 0.0, 0.0);
        chipCap_ = g * 2.2e-9; chipOhms_ = 1.0 / (1.0 / 6.8e3 + chipCap_);

        // between the amplifiers; nodes 0: behind the 330k, 1: behind the 100k, 2: the diodes, 3: above the 15k, 4: gate
        net_.begin (rate);
        net_.ohms (RcWeb::driven, 0, 330.0e3); net_.farads (0, 2, 220.0e-12); net_.ohms (RcWeb::driven, 1, 100.0e3); net_.farads (1, 2, 100.0e-9);
        net_.farads (1, 3, 47.0e-9); net_.ohms (2, 3, 1.0e6); net_.ohms (3, RcWeb::ground, 15.0e3); net_.farads (2, 4, 2.2e-9); net_.ohms (4, RcWeb::ground, 1.0e6);
        net_.finish (5, { 2 }, { 4 }, { 2 });
        // the coil of the bass lift; nodes 0: between the capacitors, 1: base, 2: emitter, counted from half the supply
        lift_.begin (rate);
        lift_.farads (RcWeb::driven, 0, 56.0e-9); lift_.farads (0, 1, 56.0e-9); lift_.ohms (0, 2, 1.2e3); lift_.ohms (2, RcWeb::ground, 10.0e3); lift_.ohms (1, RcWeb::ground, 470.0e3);
        lift_.finish (3, { 1, 2 }, { 2 }, { 2, 1, 1.0 / 301.0, -kMiddle / 10.0e3 });
        across_ = Quad::of (0.0, 0.0, net_.tapAPerAmp(), -lift_.tapAPerAmp());
        tone (toneShare_, levelShare_);
    }

    void position (int phat) noexcept { high_ = phat ? 33.0e-9 + 68.0e-9 : 33.0e-9; tone (toneShare_, levelShare_); }
    void gain (double share) noexcept { share_ = share; tie(); }

    void tone (double tone, double level) noexcept
    {
        // nodes 0: behind the 5.6k, 1: top of the tone track, 2: its low end, 3: wiper, 4: wiper of the level, 5: input of the chip
        toneShare_ = tone; levelShare_ = level;
        tone_.begin (rate_);
        tone_.ohms (RcWeb::driven, 0, 5.6e3); tone_.farads (RcWeb::driven, 0, 6.8e-9); tone_.farads (0, RcWeb::ground, 5.6e-9); tone_.farads (0, 1, high_);
        tone_.ohms (1, 3, 10.0e3 * (1.0 - tone) + 1.0); tone_.ohms (3, 2, 10.0e3 * tone + 1.0); tone_.farads (2, RcWeb::ground, 18.0e-9);
        tone_.ohms (3, 4, 100.0e3 * (1.0 - level) + 1.0); tone_.ohms (4, RcWeb::ground, 100.0e3 * level + 1.0); tone_.farads (4, 5, 47.0e-9); tone_.ohms (5, RcWeb::ground, 470.0e3);
        tone_.finish (6, { 5 }, { 5 }, { RcWeb::ground });
        tie();
    }

    void settle (State& s) const noexcept
    {
        s = {};
        const double reach = kMiddle + kPinch, pull = 1.0 / (10.0e3 * kBetaIn);
        s.source = s.between = reach + 0.5 * pull - std::sqrt (pull * reach + 0.25 * pull * pull);
        double rest[2], x[2]; alignas (32) double spill[4]; spill_.store (spill);
        for (int k = 0; k < 2; ++k)
        {
            double& i = rest[k]; i = kMiddle;
            for (int n = 0; n < 12; ++n)
            {
                const double lost = kSoft / (kEnd - i) * spill[k], collector = i / 2.2e3 + 4.0 * lost; x[k] = circuit::kVt * std::log (collector / kIs);
                const double u = std::sqrt ((x[k] / 2.2e3 + collector / kBf + lost) / kBeta), f = reach - u;
                i = f + std::sqrt (f / (4.7e3 * kBeta) - u * u) - kPinch;
            }
        }
        double lo = 0.2, hi = 0.9, v = 0.6;        // the transistor of the bass lift: 10k in its emitter, 470k in its base
        for (int n = 0; n < 50; ++n) { v = 0.5 * (lo + hi); (kIs * std::exp (v / circuit::kVt) * (10.0e3 + 470.0e3 / 301.0) + v > kMiddle ? hi : lo) = v; }
        s.x = Quad::of (x[0], x[1], 0.0, v);
        s.millerPast = s.millerLast = Quad::of (rest[0] - kSupply + x[0], rest[1] - kSupply + x[1], 0.0, 0.0); s.legPast = s.legLast = Quad::of (rest[0], rest[1], 0.0, 0.0);
        s.first = rest[0];
        for (int c = 0; c < 3; ++c) s.net.rest (c, rest[0]);
        s.tone.rest (1, rest[1]); s.tone.rest (2, rest[1]);
        const double base = -kIs * std::exp (v / circuit::kVt) * 470.0e3 / 301.0;
        s.lift.rest (0, v - base); s.lift.rest (1, -v);
    }

    double run (State& s, double volts) const noexcept
    {
        const double gate = between_.high (s.source, s.between) + kMiddle, plug = in_.high (volts, s.in) * (1.0 / 1.01) + kMiddle;
        auto net = net_.open (s.net), tone = tone_.open (s.tone), lift = lift_.open (s.lift);
        const double netDraw = net.draw() - s.diodes * net_.drawPerAmp(), toneDraw = tone.draw();
        net_.drive (net, s.first);
        const double open = net.tapA(), chip = s.atRail ? s.chip : s.third, base = lift.tapA() + lift_.tapAPerVolt() * chip;

        const Quad zero = Quad::all (0.0), one = Quad::all (1.0), half = Quad::all (0.5), supply = Quad::all (kSupply), beta = Quad::all (kBeta), share = shareBack_;
        // the feedback path of an amplifier: its other gate = share * output + b
        const Quad b = (leg_ * s.legPast - backCap_ * s.backPast) * norm_;
        const Quad known = Quad::of (-netDraw, -toneDraw, 0.0, 0.0) + mulAdd (back_, b, backCap_ * s.backPast) + miller_ * (supply + s.millerPast);
        // Gates from the pinch-off voltage. Where the other JFET of a pair is off, the first is a
        // follower on the tail resistor, and that is what the input JFET always is: lane 2.
        const Quad a = higher (Quad::of (gate + kPinch, s.second + kMiddle + kPinch, plug + kPinch, 0.0), zero);
        const Quad follower = mulAdd (half, tail_, a) - root (mulAdd (tail_, a, tailSquare_)), alone = follower * Quad::all (1.0 / 4.7e3);
        s.source = std::min (follower.lane<2>(), kSupply - 0.1);

        const Quad wanted = Quad::of (0.0, 0.0, open, base);
        const Quad guess = s.x + s.dx;
        Quad x = halves (guess, Quad::of (0.0, 0.0, s.x.lane<2>() + (open - s.open) * s.follows, guess.lane<3>()));
        Quad i = zero, di = zero, wants = zero, step = zero, bottom = one, least = Quad::all (-20.0), most = Quad::all (4.0);
        int n = 0;
        for (;;)
        {
            const Quad e = expQuad (x * perVolt_) * saturation_, ex = e * perVolt_;
            // lanes 2 and 3: a junction behind a resistance
            const double up = e.lane<2>(), turned = kDiode / up;
            const Quad back = Quad::of (0.0, 0.0, kDiode * turned * turned, 0.0);          // the lone diode: exp (-2 y) from exp (y)
            const Quad lineMiss = mulAdd (across_, e - back, x - wanted), lineSlope = mulAdd (across_, ex + back * twicePerVolt_, one);
            // lanes 0 and 1: an amplifier
            wants = (e + known - miller_ * x) * perAmp_; di = (ex - miller_) * perAmp_;
            // near the supply the transistor lets go gradually: a hyperbola between what it wants and
            // the end; what does not come out goes to its base, a quarter of it
            const Quad beyond = half * (wants - highest_), reach = root (mulAdd (beyond, beyond, soft_)), give = reach - beyond, take = reach + beyond, twice = reach + reach;
            i = wants - take;
            const Quad other = mulAdd (share, i, b) + Quad::all (kPinch), sum = a + other, apart = a - other;
            const Quad under = mulAdd (Quad::all (0.25) * tail_, sum, mulAdd (Quad::all (0.25), tailSquare_, Quad::all (-0.25) * apart * apart));
            const Quad f = mulAdd (half, sum, Quad::all (0.25) * tail_) - root (higher (under, zero)), u = a - f, w = other - f;
            const Quad pair = both (above (under, zero), both (above (u, zero), above (w, zero)));
            const Quad drain = pick (pair, beta * u * u, where (above (a, other), alone));
            const Quad slopeTop = where (pair, Quad::all (2.0 * kBeta) * u * w), slopeBottom = pick (pair, mulAdd (half, tail_, u + w), one);
            const Quad miss = mulAdd (x, Quad::all (1.0 / 2.2e3), mulAdd (e, Quad::all (1.0 / kBf), mulAdd (spill_, take, miller_ * (i - supply + x - s.millerPast)))) - drain;
            const Quad slope = mulAdd (twice, mulAdd (ex, Quad::all (1.0 / kBf), miller_ + Quad::all (1.0 / 2.2e3)), di * mulAdd (spill_, take, miller_ * give)); // times twice

            const Quad top = halves (miss * slopeBottom * twice, lineMiss);
            bottom = halves (higher (mulAdd (slope, slopeBottom, slopeTop * share * di * give), Quad::all (1.0e-4) * slopeBottom * twice), lineSlope);
            // not far into an exponential at once, and never past a place that was too far already
            Quad next = higher (lower (x - top / bottom, higher (x + room_, knee_)), lower (x - room_, lowKnee_));
            const Quad over = above (top, zero);
            most = pick (over, x, most); least = pick (over, least, x);
            const Quad middle = pick (above (near_, size (next - x)), next, half * (most + least));
            next = n > 8 && (n & 1) != 0 ? middle : pick (both (above (most, next), above (next, least)), next, middle);
            step = next - x; x = next;
            if (every (above (near_, size (step)))) break;
            if (++n >= 40) { ++s.unsolved; break; }
        }
        if (n > s.most) s.most = n;

        wants = mulAdd (di, step, wants);
        const Quad beyond = half * (wants - highest_); i = wants - beyond - root (mulAdd (beyond, beyond, soft_));
        const Quad moved = x - s.x; s.dx = where (above (Quad::all (0.004), size (moved)), moved); s.x = x; // round a corner the way back is no guide
        s.open = open; s.follows = (one / bottom).lane<2>();

        const Quad other = mulAdd (share, i, b), four = Quad::all (4.0 / 3.0), third = Quad::all (-1.0 / 3.0);
        const auto keep = [&] (Quad& past, Quad& last, Quad v) { past = mulAdd (v, four, last * third); last = v; };
        keep (s.millerPast, s.millerLast, i - supply + x);
        keep (s.backPast, s.backLast, i - other);
        keep (s.legPast, s.legLast, mulAdd (legShare_, other - s.legPast, s.legPast));

        const Quad amps = (wanted - x) * ampsPerVolt_;     // through the diodes, and out of the emitter
        s.diodes = amps.lane<2>(); net_.into (net, -s.diodes); RcWeb::keep (s.net, net);
        s.first = i.lane<0>(); s.second = net.tapB();
        tone_.drive (tone, i.lane<1>()); RcWeb::keep (s.tone, tone);
        s.third = tone.tapA();

        // The chip holds its two inputs together until its output is a volt from a supply; then
        // the other one goes where the network pulls it.
        const double emitter = amps.lane<3>(), leg = lift.draw() + lift_.drawPerAmp() * emitter, remembered = chipCap_ * s.chipPast;
        s.chip = chip;
        double out = chip + (leg + lift_.drawPerVolt() * chip + remembered) * chipOhms_;
        s.atRail = out > kChipHigh - kMiddle || out < kChipLow - kMiddle;
        if (s.atRail)
        {
            out = out > 0.0 ? kChipHigh - kMiddle : kChipLow - kMiddle;
            s.chip = (out - (remembered + leg) * chipOhms_) / (1.0 + lift_.drawPerVolt() * chipOhms_);
            const double free = s.third + (leg + lift_.drawPerVolt() * s.third + remembered) * chipOhms_;
            s.atRail = free > kChipHigh - kMiddle || free < kChipLow - kMiddle;
        }
        const double held = out - s.chip; s.chipPast = (4.0 * held - s.chipLast) * (1.0 / 3.0); s.chipLast = held;
        lift_.drive (lift, s.chip); lift_.into (lift, emitter); RcWeb::keep (s.lift, lift);
        return out;
    }

private:
    static constexpr double kSupply = 8.4, kMiddle = 0.5 * kSupply, kChipHigh = 7.4, kChipLow = 1.0;
    // the transistors, general data-sheet figures as in Parts.h; the drain voltage at rest is in kBeta
    static constexpr double kPinch = 0.6, kBeta = 0.0045 / (0.6 * 0.6) * 1.034, kBetaIn = 0.0045 / (0.6 * 0.6) * 1.04, kIs = 1.0e-14, kBf = 300.0;
    static constexpr double kEnd = kSupply - 0.045, kSoft = 0.004;       // where an output ends, and how softly, volts squared
    static constexpr double kDiode = 1.41e-8, kPerDiodeVolt = 1.0 / (2.0 * 1.984 * circuit::kVt);       // 1N4002, the usual published model; two in a row

    void tie() noexcept
    {
        const Quad one = Quad::all (1.0), back = Quad::of (1.0 / (22.0e3 + 250.0e3 * share_ + 1.0), 1.0 / (33.0e3 + 250.0e3 * share_ + 1.0), 0.0, 0.0) + backCap_;
        back_ = back; norm_ = one / (back + leg_); shareBack_ = back * norm_;
        const Quad all = Quad::of (1.0 / 2.2e3 + net_.drawPerVolt(), 1.0 / 2.2e3 + tone_.drawPerVolt(), 1.0, 1.0) + back * (one - shareBack_) + miller_;
        perAmp_ = halves (one / all, Quad::all (0.0)); spill_ = halves (Quad::all (0.25) * all, Quad::all (0.0));
        ampsPerVolt_ = halves (Quad::all (0.0), one / higher (across_, Quad::all (1.0e-3)));
    }

    double rate_ = 384000.0, share_ = 0.0, toneShare_ = 0.5, levelShare_ = 0.3, high_ = 33.0e-9, chipCap_ = 0.0, chipOhms_ = 0.0;
    Coupling in_, between_;
    RcWeb net_, tone_, lift_;
    Quad miller_ = Quad::all (0.0), backCap_ = miller_, legShare_ = miller_, leg_ = miller_, back_ = miller_, norm_ = miller_, shareBack_ = miller_, perAmp_ = miller_, spill_ = miller_, across_ = miller_, ampsPerVolt_ = miller_;
    const Quad perVolt_ = Quad::of (1.0 / circuit::kVt, 1.0 / circuit::kVt, kPerDiodeVolt, 1.0 / circuit::kVt), twicePerVolt_ = Quad::of (0.0, 0.0, 2.0 * kPerDiodeVolt, 0.0), saturation_ = Quad::of (kIs, kIs, kDiode, kIs);
    const Quad tail_ = Quad::of (1.0 / (4.7e3 * kBeta), 1.0 / (4.7e3 * kBeta), 1.0 / (10.0e3 * kBetaIn), 0.0), tailSquare_ = Quad::all (0.25) * tail_ * tail_;
    const Quad highest_ = Quad::all (kEnd), soft_ = Quad::all (kSoft), near_ = Quad::all (2.0e-5);
    const Quad room_ = Quad::of (2.0 * circuit::kVt, 2.0 * circuit::kVt, 0.75 / kPerDiodeVolt, 2.0 * circuit::kVt), knee_ = Quad::of (0.6, 0.6, 0.8, 0.55), lowKnee_ = Quad::of (-1.0e3, -1.0e3, -0.4, -1.0e3);
};
} // namespace mr::drive
