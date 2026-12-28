#pragma once
// Swell pedal: a JFET that shorts the signal until the note has been there for a while.
//
//   divider, JFET, its gate network, followers   one netlist, two ports
//   Sens pot and detector coupling               linear
//   op-amp, 48 dB                                linear with its bandwidth, clipped
//   phase splitter                               unity both ways, clipped where the transistor runs out
//   two detector transistors                     their bases, common emitter, collectors and the
//                                                diode to the trimmer solved together
//   trimmer node                                 integrated
//
// The audio side is counted from the 5.6 V zener that holds the JFET's source, the
// detector from ground.

#include "Kernel.h"

namespace mr::dynamics
{
// Coupling capacitor, base return and clamp diode of one detector transistor, all against
// its emitter. solve() looks at a drive without taking the step, keep() takes it.
class SwellHalf
{
public:
    void prepare (double rate, double farads, double returnOhms) noexcept { half_ = 0.5 / (rate * farads); g_ = 1.0 / returnOhms; }
    void rest() noexcept { vc_ = vb_ = last_ = i = ic = slope = icSlope = 0.0; }
    void solve (double drive, double series, SolverCount& count) noexcept
    {
        const double ohms = series + half_; double g = 0.0;
        vb_ = solvePort (drive - vc_ - half_ * last_, -ohms, vb_, kVt, i, count, [&] (double v, double& cur, double& d)
        {
            const double e = 1.0e-14 * fastExp (std::min (v / kVt, 60.0));
            ic = e; icSlope = e / kVt;
            cur = e / 200.0 + g_ * v; d = icSlope / 200.0 + g_;
            if (v < 0.25) { double c, dc; clamp_.eval (-v, c, dc); cur -= c; d += dc; }
            g = d;
        });
        slope = g / (1.0 + ohms * g);                        // of the current against the drive
        icSlope *= 1.0 / (1.0 + ohms * g);
    }
    void keep() noexcept { vc_ += half_ * (i + last_); last_ = i; }

    double i = 0.0, ic = 0.0, slope = 0.0, icSlope = 0.0;    // into the emitter node, into the collector, and their slopes
private:
    double half_ = 0.0, g_ = 1.0e-5, vc_ = 0.0, vb_ = 0.0, last_ = 0.0;
    Junction clamp_ {};
};

class SwellModel
{
public:
    static constexpr double kZener = 5.6, kSwell = 0.47e-6;
    // 2SK30A without a printed grade: nominal values. Trimmer TR1 makes up for the FET's pinch-off.
    // Its factory setting is not published. The replica's notes adjust it at the longest Attack: here
    // it stands where a loud note still opens fully there, which gives the longest swell.
    static constexpr double kIdss = 2.0e-3, kPinch = -1.5, kTrimmer = 0.61;

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        // The control side moves in milliseconds and runs at the host's rate or near it.
        every_ = rate > 150000.0 ? 4 : (rate > 70000.0 ? 2 : 1);
        const double slow = rate / every_;
        t_ = 1.0 / slow;
        eye_ = 1.0 - std::exp (-1.0 / (0.005 * rate));
        upper_.prepare (slow, 1.0e-6, 100.0e3);
        lower_.prepare (slow, 1.0e-6, 100.0e3);
        // 741: 1 MHz over a gain of 257.
        const double g = std::tan (3.14159265358979 * std::min (1.0e6 / kGain, 0.45 * slow) / slow);
        pole_ = g / (1.0 + g);
        // R19 with C12 into the splitter's base: 0.83 for lows, 1 from about 2.4 kHz up.
        const double h = std::tan (3.14159265358979 * 408.0 / slow); low_ = h / (1.0 + h);
        build (true); buildSens (true);
    }

    void setSens (double fraction) noexcept     { sens_ = fraction; buildSens (false); }
    void setRise (double position) noexcept     { rise_ = 20.0e3 * position + 1.0; }  // the Attack pot
    void setRange (double times) noexcept
    {
        audio_.x[kSwellState] *= times / range_;                 // the larger capacitor holds the same voltage
        range_ = times;
        build (false);
    }

    void reset() noexcept
    {
        build (true); buildSens (true);
        const double u[4] {}, z[1] {};
        audio_.settle (u); sensNet_.settle (z);
        v_[0] = v_[1] = 0.0;
        amp_ = shelf_ = leg_ = waiting_ = 0.0; step_ = 0;
        upper_.rest(); lower_.rest();
        trim_ = emitter_ = rest_ = open(); collector_ = kZener; gate_ = 0.0; hold_ = 0.0; seen_ = 0.0;
    }

    double tick (double volts) noexcept
    {
        double u[4] { volts, 0.0, 0.0, -hold_ };
        const double p[2] { audio_.out (0, u), audio_.out (1, u) };
        double i[2] {};
        solvePair (p, k_, v_, i, false, count_, [this] (const double* v, double* cur, double (*j)[2])
        {
            double id, gm, gds, ig = 0.0, dg = 0.0;
            fet_.channel (v[0], v[1], id, gm, gds);
            if (v[0] > 0.2) { const double e = 1.0e-14 * fastExp (std::min (v[0] / kVt, 60.0)); ig = e; dg = e / kVt; }
            cur[0] = ig; cur[1] = id;
            j[0][0] = dg; j[0][1] = 0.0; j[1][0] = gm; j[1][1] = gds;
        });
        u[1] = i[0]; u[2] = i[1];
        const double y = audio_.out (2, u);
        gate_ = audio_.out (3, u);
        seen_ += eye_ * (v_[0] - seen_);
        const double follower = audio_.out (4, u);
        audio_.advance (u);
        waiting_ += follower;
        if (++step_ >= every_) { detect (waiting_ / every_); waiting_ = 0.0; step_ = 0; }
        return y;
    }

    // Gain of the divider in dB: 0 is open. From the gate itself, which 1M and 33 nF keep behind
    // the swell capacitor, without the share of the audio on it.
    double reduction() const noexcept
    {
        const double g = 2.0 * fet_.beta * std::max (0.0, seen_ - fet_.vp);
        return -8.685889638 * std::log1p (g * 22.0e3);
    }

    double gateVolts() const noexcept   { return kZener + gate_; }
    double trimVolts() const noexcept   { return trim_; }
    long long failures() const noexcept { return count_.failures; }

private:
    static constexpr double kGain = 1.0 + 1.0e6 / 3.9e3, kSaturation = 0.015;
    static constexpr double kPush = 1.0e3, kLoad = 4.7e3, kStand = 3.05;      // splitter: source, R20 = R21, volts across them at rest
    static constexpr int kSwellState = 4;
    using AudioNet = Net<13, 3, 6, 4, 5>;

    static double open() noexcept { return kZener * 25.0e3 * kTrimmer / 35.0e3; }

    void detect (double heard) noexcept
    {
        const double s[1] { heard };
        const double plus = sensNet_.out (0, s);
        sensNet_.advance (s);
        // Gain leg of 3.9k and 1 uF: 40.8 Hz.
        const double h = 0.5 * t_ / (1.0e-6 * 3.9e3), i = (plus - leg_) / (1.0 + h);
        leg_ += 2.0 * h * i;
        const double goal = plus + (kGain - 1.0) * i, d = (goal - amp_) * pole_, o = std::clamp (amp_ + d, -2.6, 2.5);
        amp_ = std::clamp (o + d, -2.6, 2.5);
        const double l = (o - shelf_) * low_, lows = shelf_ + l; shelf_ = lows + l;
        const double split = std::clamp (o - 0.17 * lows, -3.05, 1.45);

        // The Attack pot and what one step takes out of the swell capacitor act in series. Without the
        // second part a short Rise time would pull more charge out than the capacitor holds.
        const double rise = rise_ + t_ / (kSwell * range_);

        // The common emitter hangs on a diode to the trimmer. In every half wave the clamp of one
        // transistor also draws current out of it, which the other one has to deliver: the emitter
        // is where all of that adds up to nothing.
        const double swell = kZener + gate_, g15 = 47.0e-9 / t_, pull = 1.0 / rise + g15;   // C15 from the collectors to the trimmer
        const double open15 = (swell / rise + g15 * collector_) / pull;                     // collectors without current
        double e = emitter_, collected = 0.0, i4 = 0.0, lo = -100.0, hi = 100.0;
        for (int n = 0; ; ++n)
        {
            // Splitter transistor: its emitter pushes through 1k, but only R21 pulls down once it is
            // cut off. What the emitter side draws is missing at the collector, down to saturation.
            const double lift = e - rest_;
            lower_.solve (split - lift, kPush, count_);
            double node = split - kPush * lower_.i, other = -split - (kLoad - kPush) * lower_.i;
            if (node < -kStand - kLoad * lower_.i)
            {
                lower_.solve (-kStand - lift, kLoad, count_);
                node = -kStand - kLoad * lower_.i; other = kStand;
            }
            upper_.solve (std::max (other, node - 2.8) - lift, kLoad, count_);
            const double able = upper_.ic + lower_.ic, most = std::max (0.0, (open15 - e - kSaturation) * pull);
            const bool full = able > most;
            collected = full ? most : able;
            double d4; diode_.eval (e - trim_, i4, d4);
            const double sum = collected + upper_.i + lower_.i - i4;
            const double slope = (full ? (most > 0.0 ? pull : 0.0) : upper_.icSlope + lower_.icSlope) + upper_.slope + lower_.slope + d4;
            // The sum falls as the emitter rises, so every look narrows the place of the answer.
            (sum > 0.0 ? lo : hi) = e;
            const double move = std::clamp (sum / slope, -0.3, 0.1);
            if (std::abs (move) < 1.0e-4 || hi - lo < 1.0e-4) break;
            if (n >= 40) { ++count_.failures; break; }
            e = e + move > lo && e + move < hi && n < 8 ? e + move : 0.5 * (std::max (lo, e - 1.0) + std::min (hi, e + 1.0));
        }
        upper_.keep(); lower_.keep();
        emitter_ = e;
        const double before = collector_;
        collector_ = open15 - collected / pull;
        hold_ = (swell - collector_) / rise;            // through the Attack pot, out of the swell capacitor
        constexpr double source = 1.0 / (1.0 / (10.0e3 + 25.0e3 * (1.0 - kTrimmer)) + 1.0 / (25.0e3 * kTrimmer));
        trim_ += t_ / 10.0e-6 * (i4 + g15 * (collector_ - before) - (trim_ - open()) / source);
    }

    void build (bool rest) noexcept
    {
        enum { in = 1, a, b, e1, d0, d, g, w, b3, e3, m, x, o };
        AudioNet n;
        n.source (in, 0);
        n.r (in, a, 1.0e3);  n.c (a, b, 47.0e-9);  n.r (b, 0, 470.0e3); n.opamp (b, e1, e1);
        n.r (e1, d0, 22.0e3); n.c (d0, d, 1.0e-6);  n.r (d, 0, 470.0e3);
        n.c (d, b3, 1.0e-6); n.r (b3, 0, 1.0e6);   n.opamp (b3, e3, e3);
        n.r (e3, m, 1.0e6);  n.c (m, g, 33.0e-9);  n.r (g, w, 1.0e6);
        n.c (w, 0, kSwell * range_);                                // state 4: the swell capacitor
        n.r (w, 0, 47.0e3);  n.inject (w, 3, 1.0);
        n.r (e3, x, 1.0e3);  n.c (x, o, 1.0e-6);   n.r (o, 0, 100.0e3);
        n.inject (g, 1, -1.0); n.inject (d, 2, -1.0);              // the source is the reference
        n.out (0, g); n.out (1, d); n.out (2, o); n.out (3, w); n.out (4, e1);
        if (rest) n.reduce (rate_, audio_); else n.reduceMoving (rate_, audio_);
        k_[0][0] = audio_.d[0][1]; k_[0][1] = audio_.d[0][2]; k_[1][0] = audio_.d[1][1]; k_[1][1] = audio_.d[1][2];
    }
    void buildSens (bool rest) noexcept
    {
        Net<5, 1, 2, 1, 1> n;
        n.source (1, 0); n.c (1, 2, 1.0e-6); n.pot (4, 3, 2, 100.0e3, sens_); n.r (4, 0, 1.0e3);
        n.c (3, 5, 22.0e-9); n.r (5, 0, 220.0e3); n.out (0, 5);
        if (rest) n.reduce (1.0 / t_, sensNet_); else n.reduceMoving (1.0 / t_, sensNet_);
    }

    Jfet fet_ = Jfet::of (kIdss, kPinch);
    Junction diode_ {};
    AudioNet::Model audio_ {};
    Net<5, 1, 2, 1, 1>::Model sensNet_ {};
    SwellHalf upper_, lower_;
    SolverCount count_;
    double rate_ = 96000.0, t_ = 1.0 / 96000.0, sens_ = 0.15, rise_ = 10.0e3, range_ = 1.0, pole_ = 1.0, low_ = 0.0;
    double k_[2][2] {}, v_[2] {}, amp_ = 0.0, shelf_ = 0.0, leg_ = 0.0, trim_ = 2.0, collector_ = kZener, emitter_ = 2.0, rest_ = 2.0, gate_ = 0.0, hold_ = 0.0, seen_ = 0.0, eye_ = 1.0, waiting_ = 0.0;
    int every_ = 1, step_ = 0;
};
} // namespace mr::dynamics
