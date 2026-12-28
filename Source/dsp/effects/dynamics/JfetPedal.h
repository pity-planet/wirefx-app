#pragma once
// Feedback compressor with a JFET as a shunt resistor.
//
//   divider, JFET, its gate network and the memory capacitor   one netlist, two ports
//   op-amp with its gain network                               linear, clipped at the rails
//   output coupling, rectifier diode                           one port
//
// The rectifier's current reaches the memory capacitor one step later. That
// capacitor needs milliseconds to move, a step is five microseconds.

#include "Kernel.h"

namespace mr::dynamics
{
class JfetModel
{
public:
    static constexpr double kSupply = 9.0;
    // A 2N5457 may have 1 to 5 mA and -0.5 to -6 V. These are chosen so that a source
    // bias of 1.5 V closes the FET at rest, as the published trimming voltage requires.
    static constexpr double kIdss = 1.3e-3, kPinch = -1.1;
    // It sits on the guitar's jack without a cable in between. The treble that is kept that way is a lift of our choice.
    static constexpr double kBite = 0.56, kBiteHz = 2800.0, kKept = 0.935;
    static constexpr double kHigh = 8.0, kLow = 1.5; // output range of the 4558 on 9 V

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        edge_.set (rate, kBiteHz); bite_ = 0.0; kept_ = 1.0;
        drain_ = 1.0 - std::exp (-2.0 * 3.14159265358979 * 3.0 / rate);
        // Constant current of the second JFET with 2.4k between its source and gate.
        double lo = 0.0, hi = kIdss;
        for (int n = 0; n < 60; ++n) { const double i = 0.5 * (lo + hi), v = 1.0 - 2400.0 * i / -kPinch; (v > 0.0 && kIdss * v * v > i ? lo : hi) = i; }
        feed_ = lo;
        Net<4, 2, 1, 1, 1> g;
        g.source (1, 0); g.opamp (1, 2, 3); g.r (2, 3, 220.0e3); g.r (2, 4, 10.0e3); g.c (4, 0, 4.7e-6); g.out (0, 3);
        g.reduce (rate, gain_);
        buildInput (true); buildOutput (true);
    }

    void wear() noexcept { bite_ = kBite; kept_ = kKept; }
    void setBias (double volts) noexcept         { bias_ = volts; buildInput (false); }
    void setLevel (double fraction) noexcept     { level_ = fraction; buildOutput (false); }
    void setAttackOhms (double ohms) noexcept    { series_ = ohms; buildOutput (false); }

    void reset() noexcept
    {
        buildInput (true); buildOutput (true);
        double u[6] { 0.0, kSupply, 0.0, 0.0, 0.0, feed_ };
        // Only the closed channel's leakage holds the drain: it rests at the source's voltage.
        input_.settle (u);
        const double open = input_.out (1, u);
        u[3] = 1.0e-12; input_.settle (u);
        u[3] *= -open / (input_.out (1, u) - open);
        input_.settle (u);
        v_[0] = input_.out (0, u); v_[1] = 0.0;
        const double k[1] { input_.out (2, u) };
        gain_.settle (k);
        memory_ = 0.0; source_ = input_.out (4, u);
        const double w[3] { gain_.out (0, k), 0.0, 0.0 };
        output_.settle (w);
        diodeV_ = 0.0; charge_ = 0.0; drift_ = 0.0; edge_.reset();
    }

    double tick (double volts) noexcept
    {
        double u[6] { volts, kSupply, 0.0, 0.0, charge_, feed_ };
        const double p[2] { input_.out (0, u), input_.out (1, u) };
        double i[2] {};
        solvePair (p, k_, v_, i, false, count_, [this] (const double* v, double* cur, double (*j)[2])
        {
            double id, gm, gds, ig = 0.0, dg = 0.0;
            fet_.channel (v[0], v[1], id, gm, gds);
            if (v[0] > 0.2) { const double e = 1.0e-14 * fastExp (std::min (v[0] / kVt, 60.0)); ig = e; dg = e / kVt; }
            cur[0] = ig; cur[1] = id;
            j[0][0] = dg; j[0][1] = 0.0; j[1][0] = gm; j[1][1] = gds;
        });
        u[2] = i[0]; u[3] = i[1];
        const double k[1] { input_.out (2, u) };
        memory_ = input_.out (3, u); source_ = input_.out (4, u);
        input_.advance (u);

        const double o = std::clamp (gain_.out (0, k), kLow, kHigh);
        gain_.advance (k);

        double w[3] { o, memory_, 0.0 };
        diodeV_ = solvePort (output_.out (0, w), output_.d[0][2], diodeV_, diode_.vt, charge_, count_, [this] (double v, double& c, double& d) { diode_.eval (v, c, d); });
        w[2] = charge_;
        const double y = output_.out (1, w);
        output_.advance (w);
        // The rectifier leaves a small DC voltage on the output pot. The next input's coupling
        // capacitor would take it away; here a 3 Hz corner does.
        drift_ += drain_ * (y - drift_);
        const double ac = y - drift_;
        return kept_ * (ac + bite_ * edge_.high (ac));
    }

    // Channel conductance against the 82k in front of it and the op-amp's 213k bias.
    double reduction() const noexcept { return 8.685889638 * std::log1p (2.0 * fet_.beta * std::max (0.0, memory_ - source_ - fet_.vp) * 59.2e3); }

    double memoryVolts() const noexcept { return memory_; }
    double sourceVolts() const noexcept { return source_; }
    double inputBias() const noexcept   { const double u[6] { 0.0, kSupply, 0.0, 0.0, 0.0, feed_ }; return input_.out (2, u); }
    double feedCurrent() const noexcept { return feed_; }
    long long failures() const noexcept { return count_.failures; }

private:
    using InputNet = Net<9, 2, 5, 6, 5>;
    using OutputNet = Net<5, 2, 1, 3, 2>;

    void buildInput (bool rest) noexcept
    {
        enum { in = 1, a, d, k, x, g, h, s, sup };
        InputNet n;
        n.source (in, 0); n.source (sup, 1);
        n.c (in, a, 47.0e-9); n.r (a, d, 82.0e3);
        n.c (d, k, 47.0e-9);  n.r (k, sup, 390.0e3); n.r (k, 0, 470.0e3);
        n.c (d, x, 2.2e-9);   n.r (x, g, 470.0e3);   n.r (g, h, 470.0e3);
        n.r (h, 0, 100.0e3);  n.c (h, 0, 4.7e-6);    n.inject (h, 4, 1.0);
        n.c (s, 0, 4.7e-6);   n.r (s, 0, bias_ / feed_); n.inject (s, 5, 1.0);
        n.inject (g, 2, -1.0); n.inject (s, 2, 1.0); n.inject (d, 3, -1.0); n.inject (s, 3, 1.0);
        n.out (0, g, s); n.out (1, d, s); n.out (2, k); n.out (3, h); n.out (4, s);
        if (rest) n.reduce (rate_, input_); else n.reduceMoving (rate_, input_);
        k_[0][0] = input_.d[0][2]; k_[0][1] = input_.d[0][3]; k_[1][0] = input_.d[1][2]; k_[1][1] = input_.d[1][3];
    }
    void buildOutput (bool rest) noexcept
    {
        enum { o = 1, y, z, h, w };
        OutputNet n;
        n.source (o, 0); n.source (h, 1);
        n.c (o, y, 4.7e-6); n.pot (0, w, y, 10.0e3, level_); n.r (y, z, series_);
        n.inject (z, 2, -1.0); n.inject (h, 2, 1.0);
        n.out (0, z, h); n.out (1, w);
        if (rest) n.reduce (rate_, output_); else n.reduceMoving (rate_, output_);
    }

    Jfet fet_ = Jfet::of (kIdss, kPinch);
    Junction diode_ { 2.0e-7, 1.3 * kVt };      // point-contact germanium, typical law
    InputNet::Model input_ {};
    Net<4, 2, 1, 1, 1>::Model gain_ {};
    OutputNet::Model output_ {};
    dsp::OnePole edge_;
    double bite_ = 0.0, kept_ = 1.0;
    SolverCount count_;
    double rate_ = 192000.0, bias_ = 1.5, level_ = 0.6, series_ = 1.5e3, feed_ = 2.5e-4;
    double k_[2][2] {}, v_[2] {}, memory_ = 0.0, source_ = 1.5, diodeV_ = 0.0, charge_ = 0.0, drift_ = 0.0, drain_ = 0.0;
};
} // namespace mr::dynamics
