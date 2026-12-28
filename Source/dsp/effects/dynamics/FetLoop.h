#pragma once
// Feedback limiter with a JFET as a shunt resistor, solved as a closed loop.
//
// With the fastest attack the loop settles within a few microseconds, so the
// detector may not lag a sample behind the gain cell. Every step therefore
// finds the control voltage, the audio and the charging current together.
//
//   e --Rs--+-- drain ---- preamp: output, and two taps of its feedback chain
//           |  JFET        that carry 1/2 of the drain signal to the source and
//           +-- source     about 3/4 of it to the gate, which leaves the channel
//                          resistance nearly free of distortion
//   preamp output --> ratio gain, both polarities --> junction --> attack
//   network --> memory capacitor --> gate, with a release resistor to its rest.

#include "Kernel.h"

namespace mr::dynamics
{
// Attenuator and preamp of one channel.
struct FetStage
{
    Jfet fet;
    double load = 1.0 / 560.0e3;     // conductance of the preamp input
    double gateShare = 0.75;         // of the drain signal, back at the gate
    double tap = 90.0;               // ohms of the tap that holds the source
    double gain = 22.4, forward = 0.0, high = 13.0, low = -9.6;
    double u = 0.0, id = 0.0;        // drain-source voltage and current, kept as a first guess

    // `rest` is the gate-source voltage without signal. Returns the preamp output;
    // `slope` is its derivative with respect to `rest`.
    double solve (double e, double rs, double rest, double& slope) noexcept
    {
        const double y = 1.0 / rs + load, a = 2.0 * (gateShare - 0.5), b = 2.0 * tap * (gateShare - 1.0), c = 1.0 + 2.0 * tap * y;
        double iu = 0.0, ic = 0.0;
        for (int n = 0; n < 40; ++n)
        {
            double i, gm, gds;
            fet.channel (rest + a * u + b * id, u, i, gm, gds);
            const double back = 1.0 / (1.0 - gm * b);
            const double now = id + (i - id) * back;             // closes the loop of the source tap
            iu = (gds + gm * a) * back; ic = gm * back;
            const double f = e / rs - 2.0 * y * u - c * now, du = f / (2.0 * y + c * iu);
            const double miss = std::abs (now - id);
            u += du; id = now + iu * du;
            if (std::abs (du) < 1.0e-9 && miss * rs < 1.0e-8) break;
        }
        const double du = -c * ic / (2.0 * y + c * iu), dvd = 2.0 * du + 2.0 * tap * (ic + iu * du);
        const double vd = 2.0 * (u + tap * id), out = gain * vd - forward * (e - vd);
        slope = out > high || out < low ? 0.0 : (gain + forward) * dvd;
        return std::clamp (out, low, high);
    }

    // Gate-source voltage at which a small signal loses this many dB.
    double restFor (double db, double rs) const noexcept
    {
        const double shunt = (std::pow (10.0, db / 20.0) - 1.0) * (1.0 / rs + load);
        return fet.vp + 0.5 / (fet.beta * (0.5 / shunt - tap));
    }

    // Reduction in dB of a small signal with this gate-source voltage.
    double reduction (double rs, double rest) const noexcept
    {
        const double ov = rest - fet.vp;
        if (ov <= 0.0) return 0.0;
        const double shunt = 0.5 / (0.5 / (fet.beta * ov) + tap);
        return 8.685889638 * std::log1p (shunt / (1.0 / rs + load));
    }
};

// Second-order low cut whose present output is known as b0 x + a remainder, which
// the closed loop needs.
class LoopCut
{
public:
    void set (double fs, double hz) noexcept
    {
        if (hz <= 20.5) { b0_ = 1.0; b1_ = b2_ = a1_ = a2_ = 0.0; return; }
        const double w = 6.283185307179586 * hz / fs, c = std::cos (w), al = std::sin (w) * 0.70710678118654752, a0 = 1.0 + al;
        b0_ = 0.5 * (1.0 + c) / a0; b1_ = -(1.0 + c) / a0; b2_ = b0_; a1_ = -2.0 * c / a0; a2_ = (1.0 - al) / a0;
    }
    void reset() noexcept             { z1_ = z2_ = 0.0; }
    double direct() const noexcept    { return b0_; }
    double pending() const noexcept   { return z1_; }
    void advance (double x) noexcept  { const double y = b0_ * x + z1_; z1_ = b1_ * x - a1_ * y + z2_; z2_ = b2_ * x - a2_ * y; }
private:
    double b0_ = 1.0, b1_ = 0.0, b2_ = 0.0, a1_ = 0.0, a2_ = 0.0, z1_ = 0.0, z2_ = 0.0;
};

template <int Channels>
class FetLoop
{
public:
    struct Side
    {
        FetStage stage;
        LoopCut cut;
        Junction junction;
        double e = 0.0, source = 27.0e3; // Thevenin voltage and resistance in front of the FET
        double out = 0.0;
        double v = 0.0, i = 0.0;         // junction voltage and charging current
        double shift[2] {};              // charge left on the coupling capacitors of the two polarities
        double kick = 0.0, kickI = 0.0;  // voltage and current of the speed-up capacitor
        int which = 0;                   // polarity that charges
    };
    // The control side. Farads and ohms of the drawing, volts for the rest.
    struct Control
    {
        double gain = 1.0;               // from preamp output to each polarity of the rectifier
        double offset = 0.0;             // added to the drive: threshold bias
        double balance = 1.0;            // gain of the second polarity against the first
        double limit = 1.0e3;            // the control amplifier clips here
        double memory = 0.22e-6, release = 1.0e6, rest = 0.0;
        double gateFeed = 4.4e6;         // resistance from the memory to the gate network's far end
        double gateBlock = 0.22e-6;      // capacitor there, 
        double gateBleed = 0.0;          // conductance from there to ground
        double gateShare = 0.5;          // of the memory voltage that reaches the gate at audio speed
        double couple = 0.0, feed = 0.0; // capacitor and resistor in front of the rectifier, 0: direct
        double attackA = 0.0, attackB = 0.0, kickC = 0.0; // (A parallel kickC) + B
        double gateLift = 0.0;           // source voltage, subtracted from the gate
        bool active = true;
    };

    Side side[Channels];
    Control control;

    void prepare (double rate) noexcept { rate_ = rate; }
    void reset() noexcept
    {
        for (auto& s : side)
        {
            s.stage.u = s.stage.id = s.out = s.v = s.i = s.kick = s.kickI = 0.0;
            s.shift[0] = s.shift[1] = 0.0;
            s.cut.reset();
        }
        blocked_ = control.gateBleed > 0.0 ? control.rest / (1.0 + control.gateFeed * control.gateBleed) : control.rest;
        memory_ = control.rest;
    }

    // Inputs in side[n].e, results in side[n].out. Two channels are two units whose
    // memory capacitors, and with them the release and gate networks, are joined.
    void tick (int channels) noexcept
    {
        Control c = control;
        if (channels > 1)
        {
            c.memory *= channels; c.release /= channels;
            c.gateFeed /= channels; c.gateBlock *= channels; c.gateBleed *= channels;
        }
        const double t = 1.0 / rate_, g = c.memory * rate_ + 1.0 / c.release + 1.0 / c.gateFeed;
        const double zc = 1.0 / g, base = (c.memory * rate_ * memory_ + c.rest / c.release + blocked_ / c.gateFeed) * zc;
        const double kickG = c.attackA > 0.0 ? 1.0 / c.attackA + (c.kickC > 0.0 ? 2.0 * c.kickC * rate_ : 0.0) : 0.0;
        const double zn = c.attackB + (kickG > 0.0 ? 1.0 / kickG : 0.0);

        double sum = 0.0;
        for (int n = 0; n < channels; ++n) sum += side[n].i;
        double vm = base + zc * sum;
        for (int pass = 0; pass < 12; ++pass)
        {
            const double rest = c.gateShare * vm + (1.0 - c.gateShare) * blocked_ - c.gateLift;
            double next = 0.0;
            for (int n = 0; n < channels; ++n)
            {
                Side& s = side[n];
                double slope;
                s.out = s.stage.solve (s.e, s.source, rest, slope);
                if (! c.active) { s.i = 0.0; continue; }
                const double heard = s.cut.direct() * s.out + s.cut.pending();
                // Whichever polarity stands higher charges the memory. The first one inverts.
                const double first = -c.gain * heard, second = -c.balance * first;
                const int which = first + s.shift[0] >= second + s.shift[1] ? 0 : 1;
                const double sign = which == 0 ? -1.0 : c.balance, drive = std::min (which == 0 ? first : second, c.limit);
                const double e = drive + s.shift[which] + c.offset;
                const double de = drive < c.limit ? sign * c.gain * s.cut.direct() * slope * c.gateShare : 0.0;
                s.which = which;
                const double behind = kickG > 0.0 && c.kickC > 0.0 ? (2.0 * c.kickC * rate_ * s.kick + s.kickI) / kickG : 0.0;
                const double others = sum - s.i, p = e + (de - 1.0) * (base + zc * others) - de * vm - behind, k = (de - 1.0) * zc - zn;
                if (p < 0.2) { s.i = 0.0; s.v = p; }
                else
                {
                    s.v = solvePort (p, std::min (k, -1.0e-3), s.v, s.junction.vt, s.i, count_, [&s] (double v, double& i, double& d) { s.junction.eval (v, i, d); });
                    s.i = std::max (s.i, 0.0);
                }
                next += s.i;
                sum = others + s.i;
            }
            const double now = base + zc * next, moved = std::abs (now - vm);
            vm = now; sum = next;
            if (moved < 2.0e-5) break;
        }

        memory_ = vm;
        blocked_ += t / c.gateBlock * ((vm - blocked_) / c.gateFeed - blocked_ * c.gateBleed);
        for (int n = 0; n < channels; ++n)
        {
            Side& s = side[n];
            s.cut.advance (s.out);
            if (c.kickC > 0.0 && c.attackA > 0.0)
            {
                const double gk = 2.0 * c.kickC * rate_, v = (s.i + gk * s.kick + s.kickI) / (1.0 / c.attackA + gk);
                s.kickI = gk * (v - s.kick) - s.kickI; s.kick = v;
            }
            if (c.couple > 0.0)
            {
                const double k = t / c.couple;
                for (auto& x : s.shift) x -= k * x / c.feed;
                s.shift[s.which] -= k * s.i;
            }
        }
    }

    double gateRest() const noexcept    { return control.gateShare * memory_ + (1.0 - control.gateShare) * blocked_ - control.gateLift; }
    double memoryVolts() const noexcept { return memory_; }
    double reduction (int n) const noexcept { return side[n].stage.reduction (side[n].source, gateRest()); }
    long long failures() const noexcept { return count_.failures; }

private:
    double rate_ = 192000.0, memory_ = 0.0, blocked_ = 0.0;
    SolverCount count_;
};
} // namespace mr::dynamics
