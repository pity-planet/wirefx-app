#pragma once
// Compression sustainer with two LED / CdS photocouplers around one op-amp.
//
//   input follower                          ideal
//   op-amp stage with both photocells       solved in closed form every step, clipped at the rails
//   phase splitter                          unity both ways, clipped where the transistor runs out
//   two detector transistors, one emitter   solved as a pair
//   LED string, zener, hold capacitor       one port
//   photocells                              fitted law, see Cell
//
// Audio is counted from the 4.5 V bias rail.

#include "Kernel.h"

namespace mr::dynamics
{
// Resistance of the cell against LED current, with the speed of CdS. Not from a
// data sheet: slope, minimum and speed are fitted to the level table of the
// factory service notes; the idle value brings its small-signal rows into tolerance.
struct Cell
{
    static constexpr double kIdle = 1.05e6, kMinimum = 900.0, kSlope = 1.18;
    static constexpr double kOnMs = 9.0, kOffMs = 90.0;
};

// Phase splitter, two transistors and the LED string they light.
class PhotoDetector
{
public:
    static constexpr double kSupply = 9.0, kZener = 5.1;

    void prepare (double rate) noexcept
    {
        h_ = 0.5 / rate;
        // Current that keeps the LEDs lit through the 330k with no signal.
        double lo = 0.0, hi = kZener;
        for (int n = 0; n < 60; ++n) { const double v = 0.5 * (lo + hi); (led_.is * fastExp ((kZener - v) / led_.vt) > v / 330.0e3 ? lo : hi) = v; }
        idleNode_ = lo; idleCurrent_ = lo / 330.0e3;
        // Coupling into Q4 from the 10k of the collector, into Q5 from the emitter.
        const double source[2] { 10.0e3, 160.0 };
        for (int n = 0; n < 2; ++n)
        {
            series_[n] = source[n] + h_ / 47.0e-9;
            load_[n] = 100.0e3 / (100.0e3 + series_[n]);
        }
        const double shared = 220.0;
        for (int a = 0; a < 2; ++a) for (int b = 0; b < 2; ++b) k_[a][b] = -shared - (a == b ? load_[a] * series_[a] / (kBeta + 1.0) : 0.0);
        reset();
    }
    void reset() noexcept
    {
        split_ = 0.0; vbe_[0] = vbe_[1] = 0.0;
        for (int n = 0; n < 2; ++n) capV_[n] = capI_[n] = 0.0;
        node_ = idleNode_; ledV_ = kZener - node_; current_ = idleCurrent_;
    }

    // One step with the op-amp's output; returns the LED current.
    double tick (double o) noexcept
    {
        // 1 uF into the splitter's bias divider, 69k.
        const double hp = h_ / (1.0e-6 * 68.75e3), v = std::clamp ((o - split_) / (1.0 + hp), -2.2, 2.3);
        split_ += 2.0 * hp * v;
        const double drive[2] { -v, v };
        double p[2], i[2] {}, pull = 0.0;
        for (int n = 0; n < 2; ++n) p[n] = load_[n] * (drive[n] - capV_[n] - h_ / 47.0e-9 * capI_[n]);
        if (std::max (p[0], p[1]) > 0.25)
        {
            solvePair (p, k_, vbe_, i, true, count_, [] (const double* u, double* cur, double (*j)[2])
            {
                for (int n = 0; n < 2; ++n)
                {
                    const double e = kIs * (1.0 + 1.0 / kBeta) * fastExp (std::min (u[n] / kVt, 60.0));
                    cur[n] = e; j[n][n] = e / kVt; j[n][1 - n] = 0.0;
                }
            });
            pull = (i[0] + i[1]) * kBeta / (kBeta + 1.0);
        }
        else { vbe_[0] = p[0]; vbe_[1] = p[1]; }
        for (int n = 0; n < 2; ++n)
        {
            const double base = vbe_[n] + 220.0 * (i[0] + i[1]);
            const double c = (drive[n] - capV_[n] - h_ / 47.0e-9 * capI_[n] - base) / series_[n];
            capV_[n] += h_ / 47.0e-9 * (c + capI_[n]); capI_[n] = c;
        }

        // LED string from the zener rail, which sags once the 4.7k cannot feed it.
        double current = led_.is * fastExp ((kZener - node_) / led_.vt);
        if (current > (kSupply - kZener) / 4.7e3)
            ledV_ = solvePort (kSupply - node_, -4.7e3, ledV_, led_.vt, current, count_, [this] (double u, double& c, double& d) { led_.eval (u, c, d); });
        else ledV_ = kZener - node_;
        node_ = std::clamp (node_ + 2.0 * h_ / 1.0e-6 * (current - node_ / 330.0e3 - pull), 0.1, kZener);
        return current_ = current;
    }

    double current() const noexcept      { return current_; }
    double holdVolts() const noexcept    { return node_; }
    double idleCurrent() const noexcept  { return idleCurrent_; }
    long long failures() const noexcept  { return count_.failures; }

private:
    static constexpr double kBeta = 180.0, kIs = 1.0e-14;
    Junction led_ { 5.2e-17, 4.0 * kVt };                        // two in series, 1.7 V each at 10 mA
    SolverCount count_;
    double h_ = 0.0, idleNode_ = 2.4, idleCurrent_ = 7.0e-6, series_[2] {}, load_[2] {}, k_[2][2] {};
    double split_ = 0.0, vbe_[2] {}, capV_[2] {}, capI_[2] {}, node_ = 2.4, ledV_ = 2.7, current_ = 7.0e-6;
};

class PhotoModel
{
public:
    static constexpr double kUp = 3.6, kDown = -3.6;            // output of the op-amp on 9 V

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        h_ = 0.5 / rate;
        detector_.prepare (rate);
        off_ = 1.0 - std::exp (-1000.0 / (Cell::kOffMs * rate));
        setAttack (0.0);
        buildOutput (true);
        reset();
    }

    void setLevel (double position) noexcept  { level_ = position; buildOutput (false); }
    void setSustain (double fraction) noexcept { sustain_ = 1.0 / 2.2e6 + 1.0 / (15.0e3 + 1.0e6 * fraction + 1.0); }
    // The switch grounds one of two gain legs. The other one stays connected through the resistor
    // that keeps its capacitor charged: 10k in the Normal leg, 100k in the Treble leg.
    void setTreble (bool on) noexcept { legs_[0].r = on ? 2.2e3 + 10.0e3 : 2.2e3; legs_[1].r = on ? 560.0 : 560.0 + 100.0e3; }
    // 0 is the pedal; 1 makes the cells ten times slower to light up.
    void setAttack (double position) noexcept { on_ = 1.0 - std::exp (-1000.0 / (Cell::kOnMs * std::pow (10.0, position) * rate_)); }

    void reset() noexcept
    {
        buildOutput (true);
        const double zero[1] { 0.0 };
        output_.settle (zero);
        inC_ = shuntV_ = shuntI_ = feedV_ = feedI_ = 0.0;
        for (auto& l : legs_) l.v = l.i = 0.0;
        detector_.reset();
        cell_ = conductance (detector_.idleCurrent());
    }

    double tick (double volts) noexcept
    {
        // Input coupling: 0.1 uF into 1k + 220k.
        const double hp = h_ / (0.1e-6 * 221.0e3), in0 = (volts - inC_) / (1.0 + hp);
        inC_ += 2.0 * hp * in0;
        const double in = std::clamp (in0 * 220.0 / 221.0, -3.6, 4.0);

        // Photocell PH2 with 0.47 uF from the op-amp input to ground.
        const double r = 1.0 / cell_, hs = h_ / 0.47e-6, back = shuntV_ + hs * shuntI_;
        const double is = (in - back) / (100.0e3 + r + hs), plus = in - 100.0e3 * is;
        shuntV_ += hs * (is + shuntI_); shuntI_ = is;

        // Both gain legs, then their current through the feedback: 220 pF, the Sustain branch and PH1.
        double ig = 0.0;
        for (auto& l : legs_)
        {
            const double hg = h_ / l.c, i = (plus - l.v - hg * l.i) / (l.r + hg);
            l.v += hg * (i + l.i); l.i = i;
            ig += i;
        }
        const double gc = 220.0e-12 / h_, z = (ig + gc * feedV_ + feedI_) / (sustain_ + cell_ + gc);
        const double free = plus + z, o = std::clamp (free, kDown, kUp), across = o - plus;
        feedI_ = gc * (across - feedV_) - feedI_; feedV_ = across;
        if (o != free) feedI_ = std::clamp (feedI_, -1.0e-3, 1.0e-3);

        const double goal = conductance (detector_.tick (o));
        cell_ += (goal > cell_ ? on_ : off_) * (goal - cell_);

        const double w[1] { o };
        const double y = output_.out (0, w);
        output_.advance (w);
        return y;
    }

    // Against the gain with the cells at rest, at 1 kHz where the capacitors matter little.
    double reduction() const noexcept
    {
        const double leg = 1.0 / legs_[0].r + 1.0 / legs_[1].r;
        const auto gain = [this, leg] (double g) { return (1.0 + leg / (sustain_ + g)) / (1.0 + 100.0e3 * g); };
        return std::max (0.0, 8.685889638 * std::log (gain (conductance (detector_.idleCurrent())) / gain (cell_)));
    }

    double cellOhms() const noexcept      { return 1.0 / cell_; }
    double holdVolts() const noexcept     { return detector_.holdVolts(); }
    double idleCurrent() const noexcept   { return detector_.idleCurrent(); }
    long long failures() const noexcept   { return detector_.failures(); }

private:
    struct Leg { double r, c, v = 0.0, i = 0.0; };
    double conductance (double current) const noexcept
    {
        const double i = std::max (current, 1.0e-9);
        return 1.0 / (Cell::kMinimum + (Cell::kIdle - Cell::kMinimum) * fastExp (-Cell::kSlope * std::log (i / detector_.idleCurrent())));
    }

    void buildOutput (bool rest) noexcept
    {
        Net<4, 1, 1, 1, 1> n;
        n.source (1, 0); n.c (1, 2, 33.0e-9); n.r (2, 3, 47.0e3); n.pot (0, 4, 3, 50.0e3, level_); n.out (0, 4);
        if (rest) n.reduce (rate_, output_); else n.reduceMoving (rate_, output_);
    }

    Net<4, 1, 1, 1, 1>::Model output_ {};
    PhotoDetector detector_;
    double rate_ = 96000.0, h_ = 0.0, level_ = 0.8, sustain_ = 1.0e-5, on_ = 1.0, off_ = 1.0;
    double inC_ = 0.0, shuntV_ = 0.0, shuntI_ = 0.0, feedV_ = 0.0, feedI_ = 0.0, cell_ = 7.0e-7;
    Leg legs_[2] { { 2.2e3, 1.0e-6 }, { 560.0 + 100.0e3, 0.15e-6 } };
};
} // namespace mr::dynamics
