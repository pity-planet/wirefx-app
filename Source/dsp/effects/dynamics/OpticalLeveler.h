#pragma once
// Tube leveling amplifier with an electroluminescent panel and a photocell.
//
//   attenuator with the cell as shunt     solved in closed form every step, with the Limit switch
//   two 12AX7 stages in a feedback loop   one netlist, both plate currents solved together
//   12BH7 output follower                 unity with clip levels
//   side chain 12AX7 and 6AQ5             gain from their operating points, clipped at the plates
//   panel and cell                        fitted, see LightCell
//   transformers                          turns ratio and low corner; the core of the second one, see Iron.h
//
// Values from the maker's manual; the Limit switch, the resistor from the feedback node to
// ground and the voltages from the factory drawing of 1968 to 1979.

#include "Iron.h"

namespace mr::dynamics
{
// 12AX7 with the constants of core/Circuit.h's triode, without grid current.
struct Triode
{
    static double current (double vg, double vp, double& gm, double& gp) noexcept
    {
        constexpr double mu = 100.0, ex = 1.4, kg1 = 1060.0, kp = 600.0, kvb = 300.0;
        gm = gp = 0.0;
        if (vp <= 0.0) return 0.0;
        const double s = std::sqrt (kvb + vp * vp), arg = kp * (1.0 / mu + vg / s);
        if (arg < -30.0) return 0.0;
        const double e = fastExp (std::min (arg, 40.0)), sp = arg > 30.0 ? arg : std::log1p (e), sg = e / (1.0 + e);
        const double e1 = vp / kp * sp, ip = 2.0 * fastExp (ex * std::log (e1)) / kg1, d = ex * ip / e1;
        gm = d * vp * sg / s;
        gp = d * (sp / kp - vp * vp * vg * sg / (s * s * s));
        return ip;
    }
};

// Panel and cell. The panel's brightness rises steeply with its voltage and ever
// less so the higher it is; the cell answers in three parts. Nothing here is a
// component value: the constants are fitted to the published figures (attack 10 ms,
// half of the release in 60 ms, the rest in 0.5 to 5 s), to the ratio estimates and
// to the times six units took to settle after a tone burst (33 to 81 ms, 0.45 to 1.7 s).
// The attack is long because the loop is closed: the panel flares while the cell is late.
class LightCell
{
public:
    // Conductance in the steady state for a panel voltage: kFactor V^2 exp (-(kOnset / V)^3).
    // Steep where the panel starts to glow, with the square of the voltage once it is bright.
    static constexpr double kFactor = 2.42e-7, kOnset = 22.0;
    static constexpr double kQuick = 0.03, kFast = 0.77, kSlow = 0.20;     // shares
    static constexpr double kQuickMs = 0.2, kAttackMs = 55.0, kFastMs = 22.0, kBuildMs = 25.0;
    static constexpr double kSlowShort = 0.38, kSlowLong = 5.0;            // seconds
    static constexpr double kMemoryOn = 3.0, kMemoryOff = 6.0;             // seconds

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        quick_ = pole (kQuickMs); on_ = pole (kAttackMs); off_ = pole (kFastMs); build_ = pole (kBuildMs);
        slowShort_ = pole (1000.0 * kSlowShort); slowLong_ = pole (1000.0 * kSlowLong);
        remember_ = pole (1000.0 * kMemoryOn); forget_ = pole (1000.0 * kMemoryOff);
    }
    void reset() noexcept { a_ = b_ = c_ = memory_ = 0.0; }
    static double steady (double panel) noexcept { const double r = kOnset / std::max (panel, 0.1); return kFactor * panel * panel * fastExp (-r * r * r); }
    double tick (double panel) noexcept
    {
        const double g = steady (panel);
        a_ += quick_ * (g - a_);
        b_ += (g > b_ ? on_ : off_) * (g - b_);
        // The memory follows how deep and how long the cell has been lit.
        const double lit = b_ / (b_ + 3.5e-5);
        memory_ += (lit > memory_ ? remember_ : forget_) * (lit - memory_);
        c_ += (g > c_ ? build_ : slowShort_ + (slowLong_ - slowShort_) * memory_) * (g - c_);
        return kQuick * a_ + kFast * b_ + kSlow * c_;
    }
    double value() const noexcept  { return kQuick * a_ + kFast * b_ + kSlow * c_; }
    double memory() const noexcept { return memory_; }

private:
    double pole (double ms) const noexcept { return 1.0 - std::exp (-1000.0 / (ms * rate_)); }
    double rate_ = 96000.0, quick_ = 1.0, on_ = 1.0, off_ = 1.0, build_ = 1.0, slowShort_ = 1.0, slowLong_ = 1.0, remember_ = 1.0, forget_ = 1.0;
    double a_ = 0.0, b_ = 0.0, c_ = 0.0, memory_ = 0.0;
};

class OpticalModel
{
public:
    static constexpr double kUp = 10.0;                       // input transformer, 600 ohm to 60k
    static constexpr double kPlate = 205.0;                   // supply of the first two stages, behind R16
    static constexpr double kRail = 275.0;
    static constexpr double kR6 = 68.0e3, kR7 = 2.7e3, kPot = 100.0e3;      // Gain and Peak Reduction are both 100k
    static constexpr double kFollower = 130.0;                // DC at the output follower
    static constexpr double kSwing = 95.0;                    // largest swing of the follower
    static constexpr double kPanelMost = 130.0;               // largest swing of the 6AQ5's plate
    // One tube drives the panel. It pulls further than it lets go, so one half of the wave is lit
    // brighter than the other, and the cell answers with a trace of an even harmonic.
    static constexpr double kLean = 0.02;
    // The cell conducts better the higher the voltage across it: a third harmonic that comes with the
    // reduction, stays while the cell lets go and is the same from 63 Hz to 1 kHz. Six units gave -28 to
    // -41 dB at 6 dB of reduction. The output tube leaves a second one, 0.2 to 0.9 % from 0 to +16 dBu.
    static constexpr double kBend = 0.075, kUneven = 0.0014, kBendMs = 40.0;

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        cell_.prepare (rate);
        amplifier();
        findSideChain();
        const double w = std::tan (3.14159265358979 * 4.6 / rate); // both transformers: 0.1 dB at 30 Hz
        dc_ = w / (1.0 + w);
        core_.prepare (rate, 70.0); core_.set (5.2, 0.0, 0.5); lean_ = bend_ = uneven_ = 0.0;
        meanPole_ = 1.0 - std::exp (-1000.0 / (kBendMs * rate));
        setEmphasis (emphasis_);
        reset();
    }

    // What is not on the drawing: the lean of the panel, the bend of the cell, the last tube and the core of
    // the output transformer, which only bends the lowest notes.
    void wear() noexcept { core_.set (5.2, 0.006, 0.5); lean_ = kLean; bend_ = kBend; uneven_ = kUneven; }
    void setReduction (double fraction) noexcept { reduce_ = fraction; }
    void setGain (double fraction) noexcept      { gain_ = fraction; }
    void setLimit (bool on) noexcept             { limit_ = on; }
    void setTrim (double gain) noexcept          { trim_ = gain; }
    void setEmphasis (double position) noexcept
    {
        emphasis_ = position;
        Net<2, 1, 1, 1, 1> n;                                // R37 parallel C12 into R3
        n.source (1, 0); n.r (1, 2, 1.0e6 * position + 1.0); n.c (1, 2, 1.0e-9); n.r (2, 0, 1.0e6); n.out (0, 2);
        n.reduceMoving (rate_, shape_);
    }

    void reset() noexcept
    {
        // Operating point of the output amplifier: a few passes, since the tubes load each other only through DC feedback.
        double u[5] { 0.0, kPlate, kFollower, 0.0, 0.0 };
        i_[0] = 5.0e-4; i_[1] = 7.0e-4;
        for (int n = 0; n < 400; ++n)
        {
            u[3] = i_[0]; u[4] = i_[1];
            amp_.settle (u);
            for (int k = 0; k < 2; ++k)
            {
                double gm, gp;
                const double now = Triode::current (amp_.out (2 * k, u), amp_.out (2 * k + 1, u), gm, gp);
                i_[k] += 0.05 * (now - i_[k]);
            }
        }
        u[3] = i_[0]; u[4] = i_[1];
        amp_.settle (u);
        rest_ = amp_.out (4, u);
        cell_.reset(); core_.reset();
        shape_.x[0] = 0.0;
        inDc_ = outDc_ = cathode_ = last_ = mean_ = 0.0;
        g_ = 0.0;
    }

    double tick (double volts) noexcept
    {
        const double e = high (volts * kUp, inDc_);
        // R6 to the tap with the Peak Reduction pot; from there R7 to the cell and the Gain pot. In the
        // Compress position the switch shorts R7. In Limit the side chain hears what is left across R7
        // when the cell is nearly a short, so that the output cannot rise any further.
        const double bent = g_ * (1.0 + bend_ * std::min (last_ * last_ / (mean_ + 1.0e-6), 2.5));
        const double r7 = limit_ ? kR7 : 0.0, below = r7 + 1.0 / (1.0 / kPot + bent);
        const double tap = e / (1.0 + kR6 * (1.0 / kPot + 1.0 / below)), node = tap * (1.0 - r7 / below);

        last_ = node;
        mean_ += meanPole_ * (node * node - mean_);

        double u[5] { node * gain_ * kLoss, kPlate, kFollower, i_[0], i_[1] };
        double step = 1.0;
        for (int n = 0; n < 120; ++n)
        {
            double gm[2], gp[2], r[2], move = 0.0;
            for (int k = 0; k < 2; ++k)
                r[k] = Triode::current (amp_.out (2 * k, u), amp_.out (2 * k + 1, u), gm[k], gp[k]) - u[3 + k];
            double j[2][2];
            for (int k = 0; k < 2; ++k) for (int q = 0; q < 2; ++q) j[k][q] = (k == q ? 1.0 : 0.0) - gm[k] * amp_.d[2 * k][3 + q] - gp[k] * amp_.d[2 * k + 1][3 + q];
            const double det = j[0][0] * j[1][1] - j[0][1] * j[1][0];
            const double d0 = (r[0] * j[1][1] - j[0][1] * r[1]) / det, d1 = (j[0][0] * r[1] - j[1][0] * r[0]) / det;
            // A tube at the edge of cut-off can make full steps jump to and fro: shorter ones settle it.
            if (n > 8) step = n > 30 ? 0.2 : 0.5;
            const double a = std::max (u[3] + step * d0, 0.0), b = std::max (u[4] + step * d1, 0.0);
            move = std::abs (a - u[3]) + std::abs (b - u[4]);
            u[3] = a; u[4] = b;
            if (move < 1.0e-9) break;
            if (n == 119) ++count_.failures;
        }
        i_[0] = u[3]; i_[1] = u[4];
        const double swing = std::clamp (amp_.out (4, u) - rest_, -kSwing, kSwing);
        amp_.advance (u);

        const double grid = tap * reduce_ * kTrimmer;
        const double lift = cathode_ += cathodePole_ * (grid - cathode_); // C8 bypasses the cathode for highs only
        const double plate = std::clamp (low_ * lift + highGain_ * (grid - lift), -sideDown_, sideUp_);
        const double w[1] { plate };
        const double drive = shape_.out (0, w);
        shape_.advance (w);
        const double panel = std::clamp (kPower * drive, -kPanelMost, kPanelMost);
        g_ = cell_.tick (panel > 0.0 ? (1.0 + lean_) * panel : (lean_ - 1.0) * panel);

        const double y = core_.tick (swing) * kDown;
        return high ((y + uneven_ * y * y) * trim_, outDc_);
    }

    // The cell against everything it is parallel to: the Gain pot, and R7 before R6 and the other pot.
    double reduction() const noexcept { return 8.685889638 * std::log1p (g_ / (1.0 / kPot + 1.0 / ((limit_ ? kR7 : 0.0) + kR6 * kPot / (kR6 + kPot)))); }

    double cellOhms() const noexcept    { return 1.0 / std::max (g_, 1.0e-12); }
    const LightCell& cell() const noexcept { return cell_; }
    double plateCurrent (int n) const noexcept { return i_[n]; }
    struct Volts { double plate1, cathode1, plate2, cathode2, feedback, plate3, cathode3; };
    Volts volts() const noexcept
    {
        const double u[5] { 0.0, kPlate, kFollower, i_[0], i_[1] };
        return { amp_.out (1, u) + amp_.out (5, u), amp_.out (5, u), amp_.out (3, u) + 2.7e3 * i_[1], 2.7e3 * i_[1], amp_.out (6, u), kRail - sideUp_, sideUp_ / 220.0 };
    }
    double sideGainLow() const noexcept { return low_; }
    double sideGainHigh() const noexcept { return highGain_; }
    long long failures() const noexcept { return count_.failures; }

private:
    using AmpNet = Net<11, 4, 3, 5, 7>;
    static constexpr double kDown = 0.2;                      // output transformer, 15k to 600 ohm
    // The drawing gives 45 dB with lossless transformers, the manual says up to 40. The rest is
    // taken off in front of the tubes, so that they swing as far as the output level asks for.
    static constexpr double kLoss = 0.555;
    static constexpr double kPower = 45.0;                    // 6AQ5 with 22k at its plate and 220k in the screen
    // Side chain sensitivity: R3 and the loss up to the panel. Set so that a -20 dBFS
    // sine loses about 5 dB with Peak Reduction at 4.
    static constexpr double kTrimmer = 0.0815;

    void amplifier() noexcept
    {
        enum { g1 = 1, k1, p1, g2, k2, p2, g3, o, sup, base, fb };
        AmpNet n;
        n.source (g1, 0); n.source (sup, 1); n.source (base, 2);
        n.r (k1, 0, 1.5e3);  n.r (p1, sup, 220.0e3); n.c (p1, g2, 20.0e-9); n.r (g2, 0, 470.0e3);
        n.r (k2, 0, 2.7e3);  n.r (p2, sup, 220.0e3); n.c (p2, g3, 0.1e-6);  n.r (g3, base, 470.0e3 * 15.0); // R15 is lifted by the follower
        n.opamp (g3, o, o);                                                                                  // output follower
        n.r (o, fb, 100.0e3); n.r (fb, 0, 33.0e3); n.c (fb, 0, 200.0e-12); n.r (fb, k1, 68.0e3);                // R21, R22, C4 at the middle of its range, R11
        n.inject (p1, 3, -1.0); n.inject (k1, 3, 1.0); n.inject (p2, 4, -1.0); n.inject (k2, 4, 1.0);
        n.out (0, g1, k1); n.out (1, p1, k1); n.out (2, g2, k2); n.out (3, p2, k2); n.out (4, o); n.out (5, k1); n.out (6, fb);
        n.reduce (rate_, amp_);
    }

    // Both halves of the side chain 12AX7 in parallel: operating point and gains.
    void findSideChain() noexcept
    {
        double lo = 0.0, hi = kRail / 220.0e3, gm = 0.0, gp = 0.0;
        for (int n = 0; n < 60; ++n)
        {
            const double i = 0.5 * (lo + hi);
            (2.0 * Triode::current (-1.0e3 * i, kRail - 221.0e3 * i, gm, gp) > i ? lo : hi) = i;
        }
        const double i = lo;
        Triode::current (-1.0e3 * i, kRail - 221.0e3 * i, gm, gp);
        gm *= 2.0; gp *= 2.0;
        const double load = 1.0 / (1.0 / 220.0e3 + 1.0 / 2.0e6), rp = 1.0 / gp, mu = gm * rp;
        low_ = mu * load / (load + rp + (mu + 1.0) * 1.0e3);
        highGain_ = mu * load / (load + rp);
        const double source = 1.0 / (1.0 / 1.0e3 + (mu + 1.0) / (rp + load)), w = std::tan (std::min (0.5 / (30.0e-9 * source * rate_), 1.4));
        cathodePole_ = 1.0 - std::exp (-2.0 * w);
        sideUp_ = 220.0e3 * i; sideDown_ = kRail - 220.0e3 * i - 40.0;   // cut off, and grid current near 40 V at the plate
    }

    double high (double x, double& state) const noexcept { const double v = (x - state) * dc_, l = v + state; state = l + v; return x - l; }

    AmpNet::Model amp_ {};
    Net<2, 1, 1, 1, 1>::Model shape_ {};
    LightCell cell_;
    Iron core_;
    SolverCount count_;
    double rate_ = 96000.0, reduce_ = 0.1, gain_ = 0.1, emphasis_ = 0.0, trim_ = 1.0, dc_ = 0.0;
    double i_[2] {}, rest_ = 0.0, inDc_ = 0.0, outDc_ = 0.0, cathode_ = 0.0, g_ = 0.0;
    double low_ = 50.0, highGain_ = 80.0, cathodePole_ = 0.5, sideUp_ = 100.0, sideDown_ = 100.0;
    double lean_ = 0.0, bend_ = 0.0, uneven_ = 0.0, last_ = 0.0, mean_ = 0.0, meanPole_ = 0.0;
    bool limit_ = false;
};
} // namespace mr::dynamics
