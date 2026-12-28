#pragma once
// The same circuit as Redwood Drive in a housing of its own, by its maker's word part for
// part except for the JFETs, "a Toshiba device" whose type is not published. So the JFETs are
// what this engine is built around. Its unknown is what they see: the voltage at the output of
// an amplifier, which comes back to the second gate of the pair. From the two gates follow the
// two currents, each JFET with the voltage across it as it is at that moment, and from the
// current of the first follows the rest. Everything behind the JFETs that is a curve and
// nothing else is a curve here, laid out once in prepare() and read for all lanes at once: the
// PNP transistor with the resistor at its base, the diodes with the network they hang on, the
// transistor of the bass lift. No exponential is left in a step.
//
// Between two steps:
//   - each part hears what the one before it gave one step (2.6 us) ago;
//   - a transistor near the supply loses its gain by a smooth law instead of a second junction;
//   - the chip is ideal up to a volt from either supply, the output follower a gain of 0.992.
// If the type of the JFETs becomes known, its figures belong in kJfet below.

#include "OwnEngine.h"

namespace mr::drive
{
class SequoiaEngine
{
public:
    static constexpr bool kOutputDone = false;
    struct State
    {
        Quad out {}, was {}, base {}, millerPast {}, millerLast {}, backPast {}, backLast {}, legPast {}, legLast {}; // lanes: the two amplifiers
        double in = 0.0, between = 0.0, second = 0.0, third = 0.0, diodes = 0.0, chip = 0.0, chipPast = 0.0, chipLast = 0.0;
        bool atRail = false;
        RcWeb::Memory net, tone, lift;
        long long unsolved = 0; int most = 0;
    };

    void prepare (double rate) noexcept
    {
        rate_ = rate; const double g = 1.5 * rate;
        in_.set (rate, 1.01e6 * 100.0e-9); between_.set (rate, 220.0e3 * 100.0e-9);
        cap_ = Quad::of (g * 47.0e-12, g * 100.0e-12, 0.0, 0.0);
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

        // current into the base node -> collector current: x = v / 2.2k + ic / 300
        const double vt = circuit::kVt;
        curves_.lay (0, 0.0, 2.2e-3, [vt] (double x, double& slope)
        {
            const double v = rising (0.0, 1.0, [&] (double u) { return u / 2.2e3 + kIs / kBf * std::exp (u / vt) - x; }), ic = kIs * std::exp (v / vt);
            slope = ic / vt / (1.0 / 2.2e3 + ic / (kBf * vt)); return ic;
        });
        // voltage of the diode node without the diodes -> with them; two rectifiers one way, one the other
        const double behind = net_.tapAPerAmp(), g1 = 1.0 / (2.0 * 1.984 * vt), g2 = 1.0 / (1.984 * vt);
        curves_.lay (1, -12.0, 12.0, [=] (double x, double& slope)
        {
            const double k = rising (-12.0, 12.0, [&] (double u) { return u + behind * kDiode * (std::exp (std::min (u * g1, 200.0)) - std::exp (std::min (-u * g2, 200.0))) - x; });
            slope = 1.0 / (1.0 + behind * kDiode * (g1 * std::exp (k * g1) + g2 * std::exp (-k * g2))); return k;
        });
        // the same for base to emitter of the transistor in the bass lift
        const double under = -lift_.tapAPerAmp();
        curves_.lay (2, -12.0, 18.0, [=] (double x, double& slope)
        {
            const double v = rising (-12.0, 18.0, [&] (double u) { return u + under * kIs * std::exp (std::min (u / vt, 200.0)) - x; });
            slope = 1.0 / (1.0 + under * kIs / vt * std::exp (v / vt)); return v;
        });
        perBehind_ = 1.0 / behind; perUnder_ = 1.0 / under;
        tone (toneShare_, levelShare_);
    }

    void position (int phat) noexcept { high_ = phat ? 33.0e-9 + 68.0e-9 : 33.0e-9; tone (toneShare_, levelShare_); }
    void gain (double share) noexcept
    {
        share_ = share;
        const Quad one = Quad::all (1.0);
        back_ = Quad::of (1.0 / (22.0e3 + 250.0e3 * share + 1.0), 1.0 / (33.0e3 + 250.0e3 * share + 1.0), 0.0, 0.0) + cap_; norm_ = one / (back_ + leg_); shareBack_ = back_ * norm_;
        load_ = Quad::of (1.0 / 2.2e3 + net_.drawPerVolt(), 1.0 / 2.2e3 + tone_.drawPerVolt(), 1.0, 1.0) + back_ * (one - shareBack_) + cap_;
    }

    void tone (double tone, double level) noexcept
    {
        // nodes 0: behind the 5.6k, 1: top of the tone track, 2: its low end, 3: wiper, 4: wiper of the level, 5: input of the chip
        toneShare_ = tone; levelShare_ = level;
        tone_.begin (rate_);
        tone_.ohms (RcWeb::driven, 0, 5.6e3); tone_.farads (RcWeb::driven, 0, 6.8e-9); tone_.farads (0, RcWeb::ground, 5.6e-9); tone_.farads (0, 1, high_);
        tone_.ohms (1, 3, 10.0e3 * (1.0 - tone) + 1.0); tone_.ohms (3, 2, 10.0e3 * tone + 1.0); tone_.farads (2, RcWeb::ground, 18.0e-9);
        tone_.ohms (3, 4, 100.0e3 * (1.0 - level) + 1.0); tone_.ohms (4, RcWeb::ground, 100.0e3 * level + 1.0); tone_.farads (4, 5, 47.0e-9); tone_.ohms (5, RcWeb::ground, 470.0e3);
        tone_.finish (6, { 5 }, { 5 }, { RcWeb::ground });
        gain (share_);
    }

    void settle (State& s) const noexcept
    {
        s = {};
        s.between = follower (kMiddle);
        double i = kMiddle, x = 0.65;              // both amplifiers rest alike
        const double more = (kSupply - 0.77 - kMiddle) * kJfet.perVolt, soft = kLoose / (1.0 + more), tail = kLoose * (1.0 - more * (1.0 - more)) / 4.7e3;
        for (int n = 0; n < 12; ++n)
        {
            const double free = kSupply - i, collector = i / 2.2e3 * (1.0 + kHalf * kHalf / (free * free)); x = circuit::kVt * std::log (collector / kIs);
            const double u = std::sqrt ((x / 2.2e3 + collector / kBf) * soft), f = kMiddle + kJfet.pinch - u;
            i = f + std::sqrt (f * tail - u * u) - kJfet.pinch;
        }
        s.out = s.was = s.legPast = s.legLast = Quad::of (i, i, 0.0, 0.0); s.base = Quad::of (x, x, 0.0, 0.0); s.millerPast = s.millerLast = Quad::of (i - kSupply + x, i - kSupply + x, 0.0, 0.0);
        for (int c = 0; c < 3; ++c) s.net.rest (c, i);
        s.tone.rest (1, i); s.tone.rest (2, i);
        const double e = rising (0.0, 1.0e-3, [] (double amps) { return amps * (10.0e3 + 470.0e3 / 301.0) + circuit::kVt * std::log (amps / kIs + 1.0) - kMiddle; });
        const double base = -e * 470.0e3 / 301.0, v = circuit::kVt * std::log (e / kIs + 1.0);
        s.lift.rest (0, v - base); s.lift.rest (1, -v);
    }

    double run (State& s, double volts) const noexcept
    {
        const double plug = in_.high (volts, s.in) * (1.0 / 1.01) + kMiddle, gate = between_.high (follower (plug), s.between) + kMiddle;
        auto net = net_.open (s.net), tone = tone_.open (s.tone), lift = lift_.open (s.lift);
        const double pushed = s.diodes * net_.drawPerAmp() - net.draw(), pushedToo = -tone.draw();
        net_.drive (net, s.out.lane<0>());
        const double open = net.tapA(), third = s.third, chip = s.atRail ? s.chip : third, base = lift.tapA() + lift_.tapAPerVolt() * chip;

        const Quad zero = Quad::all (0.0), one = Quad::all (1.0), half = Quad::all (0.5), quarter = Quad::all (0.25), supply = Quad::all (kSupply), share = shareBack_, cap = cap_;
        const Quad b = (leg_ * s.legPast - cap * s.backPast) * norm_;
        const Quad known = Quad::of (pushed, pushedToo, 0.0, 0.0) + mulAdd (back_, b, cap * (s.backPast + supply - s.base + s.millerPast));
        // The JFETs: volts squared per ampere, less the more voltage is across them; and the tail
        // resistor in the same terms. Gates from the pinch-off voltage.
        const Quad gates = Quad::of (gate, s.second + kMiddle, kMiddle, kMiddle), more = (Quad::all (kSupply - 0.77) - gates) * Quad::all (kJfet.perVolt);
        const Quad loose = Quad::all (kLoose) * (one - more * (one - more)), beta = Quad::all (1.0 / kLoose) * (one + more), tail = loose * Quad::all (1.0 / 4.7e3), tail4 = quarter * tail;
        const Quad a = gates + Quad::all (kJfet.pinch), positive = higher (a, zero);
        const Quad alone = (mulAdd (half, tail, positive) - root (mulAdd (tail, positive, tail4 * tail))) * Quad::all (1.0 / 4.7e3); // the second JFET is off

        const Quad ahead = s.out - s.was, limits = Quad::of (kSupply, kSupply, 0.0, 0.0), soon = Quad::all (kSupply - 0.5 * kHalf);
        Quad i = lower (s.out + where (above (half, size (ahead)), ahead), limits), least = Quad::all (-1.0), most = limits, into = zero, found = zero; // round a corner the way back is no guide
        int n = 0;
        for (;;)
        {
            // the pair: how much of the tail's current the first JFET takes, and how that falls with the other gate
            const Quad other = mulAdd (share, i, b) + Quad::all (kJfet.pinch), sum = a + other, apart = a - other;
            const Quad under = mulAdd (tail4, mulAdd (quarter, tail, sum), Quad::all (-0.25) * apart * apart);
            const Quad f = mulAdd (half, sum, tail4) - root (higher (under, zero)), u = a - f, w = other - f;
            const Quad pair = both (above (under, zero), both (above (u, zero), above (w, zero)));
            const Quad drain = pick (pair, beta * u * u, where (above (apart, zero), alone));
            const Quad fallTop = where (pair, (beta + beta) * u * w), fallBottom = pick (pair, mulAdd (half, tail, u + w), one);
            // what is behind it, and beside it the diodes and the bass lift: they hang on what is known already
            Quad slope;
            into = drain - cap * (i - supply + s.base - s.millerPast);
            found = curves_.at (halves (into, Quad::of (0.0, 0.0, open, base)), slope);
            // Near the supply the transistor saturates: its collector junction conducts as well and robs
            // the base, so that less and less of the current is left. Half of it at kHalf volts.
            const Quad free = supply - i, per = one / mulAdd (free, free, Quad::all (kHalf * kHalf)), left = free * free * per;
            const Quad comes = found * left, lets = found * free * per * per * Quad::all (2.0 * kHalf * kHalf);
            const Quad miss = halves (load_ * i - comes - known, zero), rise = mulAdd (load_ + lets, fallBottom, slope * left * mulAdd (fallTop, share, cap * fallBottom));
            Quad next = lower (i - miss * fallBottom / rise, higher (half * (i + supply), soon)); // not into the end at once
            const Quad over = above (miss, zero), under0 = above (zero, miss);
            most = pick (over, i, most); least = pick (under0, i, least);
            const Quad middle = pick (above (near_, size (next - i)), next, half * (most + least));
            next = n > 8 && (n & 1) != 0 ? middle : pick (both (above (most, next), above (next, least)), next, n > 1 ? middle : lower (higher (next, least), most));
            const Quad step = next - i; i = next;
            if (every (above (near_, size (step)))) break;
            if (++n >= 40) { ++s.unsolved; break; }
        }
        if (n > s.most) s.most = n;

        const Quad four = Quad::all (4.0 / 3.0), minus = Quad::all (-1.0 / 3.0);
        const auto keep = [&] (Quad& past, Quad& last, Quad v) { past = mulAdd (v, four, last * minus); last = v; };
        const Quad back = mulAdd (share, i, b);
        s.was = s.out; s.out = i; s.base = halves ((into - found * Quad::all (1.0 / kBf)) * Quad::all (2.2e3), zero);
        keep (s.millerPast, s.millerLast, i - supply + s.base);
        keep (s.backPast, s.backLast, i - back);
        keep (s.legPast, s.legLast, mulAdd (legShare_, back - s.legPast, s.legPast));

        s.diodes = (open - found.lane<2>()) * perBehind_;
        net_.into (net, -s.diodes); RcWeb::keep (s.net, net);
        s.second = net.tapB();
        tone_.drive (tone, i.lane<1>()); RcWeb::keep (s.tone, tone);
        s.third = tone.tapA();

        // the chip and its bass lift
        const double emitter = (base - found.lane<3>()) * perUnder_, leg = lift.draw() + lift_.drawPerAmp() * emitter, remembered = chipCap_ * s.chipPast;
        const double free = third + (leg + lift_.drawPerVolt() * third + remembered) * chipOhms_;
        const double out = std::min (std::max (free, kChipLow - kMiddle), kChipHigh - kMiddle);
        s.atRail = out != free;                    // then the other input goes where the network pulls it
        s.chip = s.atRail ? (out - (remembered + leg) * chipOhms_) / (1.0 + lift_.drawPerVolt() * chipOhms_) : third;
        const double held = out - s.chip; s.chipPast = (4.0 * held - s.chipLast) * (1.0 / 3.0); s.chipLast = held;
        lift_.drive (lift, s.chip); lift_.into (lift, emitter); RcWeb::keep (s.lift, lift);
        return out;
    }

private:
    // The one part that differs from the pedal this one grew out of, and nobody says which it is.
    // These are the general figures of the type in that pedal: current at zero volts, pinch-off
    // voltage, and how much a volt across it adds.
    struct Jfet { double full, pinch, perVolt; };
    static constexpr Jfet kJfet { 0.0045, 0.6, 0.01 };
    static constexpr double kLoose = kJfet.pinch * kJfet.pinch / kJfet.full;
    static constexpr double kSupply = 8.4, kMiddle = 0.5 * kSupply, kChipHigh = 7.4, kChipLow = 1.0;
    static constexpr double kHalf = 0.12;                    // two junctions with the figures of Parts.h: 0.119
    static constexpr double kIs = 1.0e-14, kBf = 300.0, kDiode = 1.41e-8;      // PNP transistor; 1N4002, the usual published model

    // The three curves as cubic pieces, straight beyond their ends. Four are read at once: the
    // first for either amplifier, then the diodes, then the bass lift.
    class Curves
    {
    public:
        template <typename Fn> void lay (int which, double from, double to, Fn&& fn)
        {
            const double width = (to - from) / kPieces; double s0 = 0.0, y0 = fn (from, s0);
            for (int k = 0; k < kPieces; ++k)
            {
                double s1 = 0.0; const double y1 = fn (from + width * (k + 1), s1), a = s0 * width, b = s1 * width, d = y1 - y0;
                piece_[(size_t) (which * kPieces + k)] = { y0, a, 3.0 * d - 2.0 * a - b, a + b - 2.0 * d }; y0 = y1; s0 = s1;
            }
            from_[which] = from; per_[which] = 1.0 / width;
            start_ = Quad::of (from_[0], from_[0], from_[1], from_[2]); scale_ = Quad::of (per_[0], per_[0], per_[1], per_[2]);
        }
        MR_AT_ONCE Quad at (Quad x, Quad& slope) const noexcept
        {
            // adding 2^52 and a half of it rounds; the whole number is in the last bits
            const Quad t = (x - start_) * scale_, inside = lower (higher (t, Quad::all (0.0)), Quad::all (kPieces - 1.0e-9));
            const Quad shift = Quad::all (6755399441055744.0), whole = inside - Quad::all (0.5) + shift, f = inside - (whole - shift);
            alignas (32) double place[4]; whole.store (place);
            const auto row = [&] (int lane, int which) { return Quad::load (piece_[(size_t) (which * kPieces + (std::bit_cast<std::int64_t> (place[lane]) & (2 * kPieces - 1)))].data()); };
            Quad c0 = row (0, 0), c1 = row (1, 0), c2 = row (2, 1), c3 = row (3, 2); turn (c0, c1, c2, c3);
            const Quad rise = mulAdd (f, mulAdd (f * Quad::all (3.0), c3, c2 + c2), c1), bend = mulAdd (f, c3, c2);
            slope = rise * scale_;
            return mulAdd (f, mulAdd (f, bend, c1), c0) + (t - inside) * rise;
        }
    private:
        static constexpr int kPieces = 1024;
        double from_[3] {}, per_[3] { 1.0, 1.0, 1.0 };
        Quad start_ = Quad::all (0.0), scale_ = Quad::all (1.0);
        alignas (32) std::array<std::array<double, 4>, (size_t) (3 * kPieces)> piece_ {};
    };
    // Where a rising function crosses nothing.
    template <typename Fn> static double rising (double lo, double hi, Fn&& fn) { for (int n = 0; n < 60; ++n) { const double m = 0.5 * (lo + hi); (fn (m) > 0.0 ? hi : lo) = m; } return 0.5 * (lo + hi); }

    // Volts squared per ampere of a JFET; less the more voltage is across it. For a pair whose gates are near `gate`.
    static double loosenessAcross (double volts) noexcept { const double more = kJfet.perVolt * volts; return kLoose * (1.0 - more * (1.0 - more)); }
    // The input JFET with 10k at its source.
    static double follower (double gate) noexcept
    {
        const double pull = loosenessAcross (kSupply - gate - 0.4) * (1.0 / 10.0e3), reach = std::max (gate + kJfet.pinch, 0.0);
        return std::min (reach + 0.5 * pull - std::sqrt (pull * reach + 0.25 * pull * pull), kSupply - 0.1);
    }

    double rate_ = 384000.0, share_ = 0.0, toneShare_ = 0.5, levelShare_ = 0.3, high_ = 33.0e-9, chipCap_ = 0.0, chipOhms_ = 0.0, perBehind_ = 1.0, perUnder_ = 1.0;
    Coupling in_, between_;
    RcWeb net_, tone_, lift_;
    Quad cap_ = Quad::all (0.0), leg_ = cap_, legShare_ = cap_, back_ = cap_, norm_ = cap_, shareBack_ = cap_, load_ = cap_; // cap_: the same value sits across the feedback and across the transistor
    const Quad near_ = Quad::all (1.0e-3);
    Curves curves_;
};
} // namespace mr::drive
