#pragma once
// Two-knob sustainer around a transconductance amplifier.
//
//   input coupling, emitter follower, pre-emphasis      solved, one junction
//   OTA                                                 I = Iabc tanh (vd / 2 Vt)
//   de-emphasis, phase splitter, output network         solved, both junctions of the splitter
//   two detector halves                                 solved, one node each, at half the rate
//   memory capacitor and bias current                   integrated from the currents above
//
// The detector halves are driven through the splitter's source resistances and do
// not load it; everything else is the netlist.

#include "Kernel.h"

namespace mr::dynamics
{
class OtaModel
{
public:
    // Supply behind the protection diode. The bias divider is 56k over 27k, as on the drawing
    // of the seventies pedal; one published clone has 22k there.
    static constexpr double kSupply = 9.26, kBias = kSupply * 27.0 / (27.0 + 56.0);
    // The two transistors at the input of a CA3080 are a few millivolts apart. The trimmer takes away
    // the thump this makes, not the even harmonics.
    static constexpr double kOffset = 0.0032;
    // What a cable takes from the top behind a Level pot of 50k; our choice, as no drawing shows a cable.
    static constexpr double kDullHz = 4200.0, kDull = 0.32;
    static constexpr double kMemory = 10.0e-6, kRecharge = 150.0e3, kSeries = 27.0e3;

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        half_ = rate > 150000.0;
        const double detectorRate = half_ ? 0.5 * rate : rate;
        const Junction clamp {};                                     // small-signal silicon, 1N914
        fromEmitter_.prepare (detectorRate, 0.85e3, 10.0e-9, 1.0e6, clamp);
        fromCollector_.prepare (detectorRate, 10.0e3, 10.0e-9, 1.0e6, clamp);
        step_ = 1.0 / (detectorRate * kMemory);
        cable_.set (rate, kDullHz); offset_ = null_ = dull_ = 0.0;

        FrontNet f;
        f.source (kIn, 0); f.source (kSup, 1); f.source (kVb, 2);
        f.c (kIn, kA, 10.0e-9);  f.r (kA, kB, 10.0e3);  f.r (kB, kVb, 1.0e6);
        f.inject (kB, 3, -1.0 / (q_.bf + 1.0));  f.inject (kE, 3, 1.0);
        f.r (kE, 0, 10.0e3);  f.c (kE, kM, 1.0e-6);  f.r (kM, 0, 1.0e6);
        f.r (kM, kW, 1.0e3);  f.r (kW, kP, 1.0e3);   f.r (kW, kSup, 470.0e3); // balance trimmer, centred
        f.r (kP, 0, 1.0e6);   f.r (kP, kQ, 15.0e3);  f.c (kP, kQ, 10.0e-9);  f.c (kQ, 0, 1.0e-6);
        f.out (0, kB, kE); f.out (1, kP, kM); f.out (2, kB); f.out (3, kE);
        f.reduce (rate, front_);
        buildSplitter (true);
    }

    void wear() noexcept { offset_ = kOffset; null_ = std::tanh (0.5 * kOffset / kVt); dull_ = kDull; }
    void setSustain (double position) noexcept { track_ = kSeries + 500.0e3 * (1.0 - position) + 1.0; quiet_ = biasCurrent (restVoltage(), std::log (2.0e-5)); }
    void setLevel (double fraction) noexcept   { if (fraction != level_) { level_ = fraction; buildSplitter (false); } }
    void setAttack (double ohms) noexcept      { attack_ = ohms; }

    // Emitter current of a transistor that is not saturated.
    auto follower() const noexcept
    {
        return [this] (double v, double& i, double& d) { const double g = q_.is * (1.0 + 1.0 / q_.bf), e = g * fastExp (std::min (v / kVt, 60.0)); i = e - g; d = e / kVt; };
    }

    void reset() noexcept
    {
        buildSplitter (true);
        double u[4] { 0.0, kSupply, kBias, 0.0 };
        vbe1_ = restPort (front_, u, { 0.0, 0.0, 0.0, 1.0 }, 0, 0.55, count_, follower());
        double w[5] { 0.0, kSupply, kBias, 0.0, 0.0 };
        const double vbe = restPort (split_, w, { 0.0, 0.0, 0.0, 1.0, -q_.bf / (q_.bf + 1.0) }, 0, 0.55, count_, follower());
        splitV_[0] = vbe; splitV_[1] = split_.out (1, w);
        fromEmitter_.rest (split_.out (2, w));
        fromCollector_.rest (split_.out (3, w));
        memory_ = restVoltage();
        logBias_ = std::log (2.0e-5);
        bias_ = biasCurrent (memory_, logBias_);
        quiet_ = bias_;
        odd_ = false; cable_.reset();
    }

    double tick (double volts) noexcept
    {
        double u[4] { volts, kSupply, kBias, 0.0 };
        double ie = 0.0;
        vbe1_ = solvePort (front_.out (0, u), front_.d[0][3], vbe1_, kVt, ie, count_, follower());
        u[3] = ie;
        const double vd = front_.out (1, u);
        front_.advance (u);

        const double e = fastExp ((vd + offset_) / kVt);
        double w[5] { bias_ * ((e - 1.0) / (e + 1.0) - null_), kSupply, kBias, 0.0, 0.0 };
        // The OTA cannot pull its output below its own negative rail.
        const double base = split_.out (5, w);
        if (base < 0.15) w[0] += (0.15 - base) / split_.d[5][0];
        const double p[2] { split_.out (0, w), split_.out (1, w) };
        double i[2] {};
        // Far from saturation the splitter is one junction whose collector current follows.
        const double share = q_.bf / (q_.bf + 1.0);
        double all = 0.0;
        const double vbe = solvePort (p[0], splitK_[0][0] - share * splitK_[0][1], splitV_[0], kVt, all, count_, follower());
        const double vbc = p[1] + (splitK_[1][0] - share * splitK_[1][1]) * all;
        if (vbc < 0.25) { splitV_[0] = vbe; splitV_[1] = vbc; i[0] = all; i[1] = -share * all; }
        else solvePair (p, splitK_, splitV_, i, true, count_, [this] (const double* v, double* cur, double (*j)[2]) { q_.eval (v[0], v[1], cur, j); });
        w[3] = i[0]; w[4] = i[1];
        const double emitter = split_.out (2, w), collector = split_.out (3, w), o = split_.out (4, w);
        split_.advance (w);

        odd_ = ! odd_;
        if (odd_ || ! half_)
        {
            double pull = fromEmitter_.tick (emitter, count_) + fromCollector_.tick (collector, count_);
            const double most = std::max (memory_ - 0.05, 0.0) / (attack_ + 1.0);
            pull = std::min (pull, most);
            memory_ += step_ * ((kSupply - memory_) / kRecharge - pull - bias_ / (q_.bf + 1.0));
            memory_ = std::max (memory_, 0.05);
            bias_ = biasCurrent (memory_, logBias_);
        }
        return dull_ * cable_.high (o) - o; // the OTA inverts; turned back so that a dry signal adds
    }

    double reduction() const noexcept   { return std::max (0.0, 8.685889638 * std::log (quiet_ / std::max (bias_, 1.0e-12))); }

    // For the tests.
    double biasNow() const noexcept     { return bias_; }
    double memoryVolts() const noexcept { return memory_; }
    long long failures() const noexcept { return count_.failures; }
    struct Volts { double base1, emitter1, base2, emitter2, collector2, emitter5; };
    Volts volts() const noexcept
    {
        double u[4] { 0.0, kSupply, kBias, 0.0 }, d = 0.0, i = 0.0;
        follower() (vbe1_, i, d); u[3] = i;
        double w[5] { 0.0, kSupply, kBias, 0.0, 0.0 }, c[2], j[2][2];
        q_.eval (splitV_[0], splitV_[1], c, j); w[3] = c[0]; w[4] = c[1];
        return { front_.out (2, u), front_.out (3, u), split_.out (5, w), split_.out (2, w), split_.out (3, w), memory_ - kVt * std::log (bias_ / q_.is) };
    }

private:
    enum { kIn = 1, kA, kB, kE, kM, kW, kP, kQ, kSup, kVb };
    using FrontNet = Net<10, 3, 4, 4, 4>;
    using SplitNet = Net<8, 2, 2, 5, 6>;

    void buildSplitter (bool rest) noexcept
    {
        enum { b = 1, e, c, sup, vb, x, o, top };
        SplitNet s;
        s.source (sup, 1); s.source (vb, 2);
        s.inject (b, 0, 1.0);
        s.r (b, vb, 150.0e3);  s.c (b, vb, 1.0e-9);
        s.inject (b, 3, -1.0); s.inject (e, 3, 1.0); s.inject (b, 4, -1.0); s.inject (c, 4, 1.0);
        s.r (e, 0, 10.0e3);    s.r (c, sup, 10.0e3);
        s.c (e, x, 47.0e-9);   s.r (x, top, 10.0e3);
        s.pot (0, o, top, 50.0e3, level_);
        s.out (0, b, e); s.out (1, b, c); s.out (2, e); s.out (3, c); s.out (4, o); s.out (5, b);
        if (rest) s.reduce (rate_, split_); else s.reduceMoving (rate_, split_);
        splitK_[0][0] = split_.d[0][3]; splitK_[0][1] = split_.d[0][4];
        splitK_[1][0] = split_.d[1][3]; splitK_[1][1] = split_.d[1][4];
    }

    // Iabc through R16, the Sustain track, the base-emitter junction of the follower
    // and the input junction of the OTA's mirror, solved for ln (I).
    double biasCurrent (double volts, double& y) const noexcept
    {
        for (int n = 0; n < 20; ++n)
        {
            const double i = fastExp (y), miss = i * track_ + 2.0 * kVt * y - volts - junctions_;
            const double dy = std::clamp (-miss / (i * track_ + 2.0 * kVt), -2.0, 2.0);
            y += dy;
            if (std::abs (dy) < 1.0e-4) break;
        }
        return fastExp (y);
    }
    double biasCurrent (double volts, double&& y) const noexcept { return biasCurrent (volts, y); }
    double restVoltage() const noexcept
    {
        double v = kSupply;
        for (int n = 0; n < 4; ++n) v = kSupply - kRecharge * biasCurrent (v, std::log (2.0e-5)) / (q_.bf + 1.0);
        return v;
    }

    Bjt q_ {};
    FrontNet::Model front_ {};
    SplitNet::Model split_ {};
    PulseHalf fromEmitter_, fromCollector_;
    SolverCount count_;
    // Saturation currents of the follower and of the mirror, 0.66 V at 28.8 uA from the published voltage of that pin.
    double junctions_ = kVt * (std::log (1.0e-14) + std::log (2.3e-16));
    double rate_ = 192000.0, step_ = 0.0, track_ = 277.0e3, level_ = 0.5, attack_ = 0.0;
    double vbe1_ = 0.55, splitV_[2] {}, splitK_[2][2] {}, memory_ = 9.0, bias_ = 2.0e-5, quiet_ = 2.0e-5, logBias_ = -10.0;
    bool half_ = true, odd_ = false;
    dsp::OnePole cable_;
    double offset_ = 0.0, null_ = 0.0, dull_ = 0.0;
};
} // namespace mr::dynamics
