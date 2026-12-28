#pragma once
// The two valve amplifiers of the rotary cabinets. Both end in a push-pull pair of 6550
// with 25 V at their cathodes. The balanced one drives it from a pair of ECC82 with
// local feedback; the other from a long-tailed pair, with feedback around everything.

#include "Modulation.h"
#include "Valve.h"

namespace mr::modulation::parts
{
// Power stage. A grid swings 25 V before it starts to conduct; from there on the source
// behind the coupling capacitor can hardly push it any further and charges the capacitor
// instead, which leaves the valve too cold for the 23 ms that 0.1 uF and 229k take.
class PowerPair
{
public:
    static constexpr double kBias = 25.0, kSource = 9.0e3, kLeak = 220.0e3, kFarads = 0.1e-6, kGrid = 1.0e3;

    void prepare (double rate) noexcept
    {
        charge_ = 1.0 / ((kSource + kGrid) * kFarads * rate);
        leak_ = 1.0 / ((kSource + kLeak) * kFarads * rate);
        reset();
    }
    void reset() noexcept { cold_ = {}; }

    struct Out { double volts, slope; };
    // Grid voltages against the bias; a small signal comes out as large as it is at each grid.
    Out at (double up, double down) const noexcept
    {
        const Out a = half (up - cold_[0]), b = half (down - cold_[1]);
        const double y = (a.volts - b.volts) / kSlope, size = std::abs (y), slope = (a.slope + b.slope) / kSlope;
        if (size <= kKnee) return { y, slope };
        // The plates run out of supply voltage.
        const double t = std::tanh ((size - kKnee) / (kPlates - kKnee)), limited = kKnee + (kPlates - kKnee) * t;
        return { y > 0.0 ? limited : -limited, slope * (1.0 - t * t) };
    }
    void settle (double up, double down) noexcept
    {
        const double v[2] { up, down };
        for (size_t i = 0; i < 2; ++i) cold_[i] += std::max (0.0, v[i] - cold_[i] - kBias) * charge_ - cold_[i] * leak_;
    }
    double cold (int side) const noexcept { return cold_[(size_t) side]; }

private:
    // Current of one valve after the 3/2 law, cut off 15 V below its bias.
    static constexpr double kPlates = 23.0, kKnee = 19.5; // the plates give out just above what grid current allows
    static constexpr double kOpen = 15.0, kSlope = 11.618950038622252;  // 3 sqrt (kOpen)
    static Out half (double v) noexcept
    {
        constexpr double knee = 3.0, from = kBias - 0.5 * knee, rest = 1.0 - kGrid / (kGrid + kSource);
        double slope = 1.0;
        if (v > from)
        {
            const double x = std::min (v - from, knee);                 // the slope falls from 1 to kGrid / (kGrid + kSource)
            slope = 1.0 - rest * x / knee;
            v -= rest * (0.5 * x * x / knee + (v - from - x));
        }
        const double open = v + kOpen;
        if (open <= 0.0) return { 0.0, 0.0 };
        const double root = std::sqrt (open);
        return { open * root, 1.5 * root * slope };
    }
    double charge_ = 0.0, leak_ = 0.0;
    std::array<double, 2> cold_ {};
};

// Input network, driver, power stage and output transformer. A signal of kFull volts just
// reaches grid current; a quiet one comes out as large as it went in.
class RotaryAmp
{
public:
    static constexpr double kFull = 2.5;

    // Off the audio thread: solves the driver stage.
    void prepare (double rate, bool feedback)
    {
        feedback_ = feedback;
        if (feedback) longTail(); else balanced();
        power_.prepare (rate);
        if (feedback) closed_.fill (-1.02 * kEasy, 1.02 * kEasy, [this] (double x) { return std::abs (x) < 1.0e-9 ? 0.0 : solve (x, x).y; }); // silence stays exactly silent
        top_.set (rate, feedback ? 15000.0 : 9300.0);  // balanced: 20k beside 100k into 1 nF
        in_.set (rate, 7.0);                           // 0.1 uF into 220k
        iron_.set (rate, 18.0);
        // Local feedback through 390k and 4.7 nF lets go in the bass: 3.5 dB more below 60 Hz.
        shelf_.set (rate, 60.0 / std::sqrt (kShelf));
        reset();
    }
    void reset() noexcept { power_.reset(); top_.reset(); in_.reset(); iron_.reset(); shelf_.reset(); last_ = older_ = oldest_ = miss_ = 0.0; }

    double run (double x) noexcept
    {
        x = in_.high (top_.low (x));
        if (! feedback_)
        {
            x += (kShelf - 1.0) * shelf_.low (x);
            const double u = x * kGrids, a = -plateA_ (u), b = -plateB_ (u);
            const double y = power_.at (a, b).volts / kGrids;
            power_.settle (a, b);
            return iron_.high (y);
        }
        // Up to the edge of grid current, and with nothing left of an overload, the loop has
        // been solved beforehand.
        const bool easy = std::abs (x) < kEasy && power_.cold (0) + power_.cold (1) < 1.0e-5;
        const Loop l = easy ? Loop { closed_ (x), 0.0, 0.0 } : solve (x, 3.0 * (last_ - older_) + oldest_); // starts on the curve through the last three samples
        power_.settle (l.up, l.down);
        oldest_ = older_; older_ = last_; last_ = std::abs (l.y) < 1.0e-15 ? 0.0 : l.y;
        return iron_.high (l.y);
    }
    const PowerPair& power() const noexcept { return power_; }
    // How far the feedback loop is from closing, in volts.
    double miss() const noexcept { return std::abs (miss_); }

private:
    struct Loop { double y, up, down; };                // output and both grid voltages

    // y = F (4 (x - 0.75 y)): 12 dB of feedback. F never falls, so `miss` grows at least as
    // fast as y does: there is one answer, and a miss tells its side and its largest distance.
    Loop solve (double x, double y) noexcept
    {
        double a = 0.0, b = 0.0, slope = 0.0;
        const auto miss = [&] (double v) noexcept
        {
            const double u = kOpenLoop * (x - kReturn * v) * kGrids;
            a = -plateA_ (u); b = -plateB_ (u);
            const auto p = power_.at (a, b);
            slope = p.slope;
            return v - p.volts / kGrids;
        };
        double f = miss (y);
        if (std::abs (f) > kClose)
        {
            double y0 = y, f0 = f;
            y -= f / (1.0 + kOpenLoop * kReturn * slope);
            f = miss (y);
            if (std::abs (f) > kClose)
            {
                // Beyond a bend: close in from both sides, along the line between them.
                if (f * f0 > 0.0) { y0 = y; f0 = f; y -= f; f = miss (y); }
                for (int k = 0; k < 40 && std::abs (f) > kClose; ++k)
                {
                    const double z = (f0 * y - f * y0) / (f0 - f), g = miss (z);
                    if (g * f < 0.0) { y0 = y; f0 = f; } else f0 *= 0.5; // the end that stays counts half
                    y = z; f = g;
                }
            }
        }
        miss_ = f;
        return { y, a, b };
    }

    static constexpr double kGrids = PowerPair::kBias / kFull, kShelf = 1.4962, kOpenLoop = 4.0, kReturn = 0.75, kClose = 4.0e-5, kEasy = 2.2;
    static constexpr double kSupply = 300.0, kPlates = 56.0e3;

    static circuit::TriodeModel ecc82() { circuit::TriodeModel m; m.mu = kEcc82.mu; m.ex = kEcc82.ex; m.kg1 = kEcc82.kg1; m.kp = kEcc82.kp; m.kvb = kEcc82.kvb; return m; }
    // Curves of both plates against the input, for a gain of -1 and +1 in the middle.
    void keep (Curve& a, Curve& b, double low, double high)
    {
        const double d = 0.01 * high, ga = (a (d) - a (-d)) / (2.0 * d), gb = (b (d) - b (-d)) / (2.0 * d);
        const double size = 0.5 * (std::abs (ga) + std::abs (gb)); // unequal halves stay unequal
        const Curve wasA = a, wasB = b;
        plateA_.fill (low * size, high * size, [&] (double u) { return wasA (u / size); });
        plateB_.fill (low * size, high * size, [&] (double u) { return wasB (u / size); });
    }
    // Two halves, each with 56k in its plate and 6 V under its cathode, driven in opposition.
    void balanced()
    {
        circuit::Circuit c;
        c.input ("s");
        c.supply ("b", "0", kSupply); c.supply ("k", "0", 6.0);
        c.R ("b", "p", kPlates); c.R ("p", "0", PowerPair::kLeak); c.R ("s", "g", 10.0e3);
        c.triode ("p", "g", "k", ecc82());
        c.output ("p");
        Curve half;
        traceStage<1> (c, -20.0, 20.0, { &half });
        Curve other;
        other.fill (-20.0, 20.0, [&] (double u) { return half (-u); });
        keep (half, other, -20.0, 20.0);
    }
    // The second half gets its signal through the common cathode and is a little weaker.
    void longTail()
    {
        const auto stage = [] (circuit::Circuit& c)
        {
            c.supply ("b", "0", kSupply);
            c.R ("b", "p", kPlates); c.R ("b", "q", kPlates);
            c.R ("k", "t", 1.0e3); c.R ("t", "0", 15.0e3);
            c.triode ("p", "g", "k", ecc82()); c.triode ("q", "h", "k", ecc82());
        };
        circuit::Circuit rest;
        stage (rest);
        rest.R ("g", "t", 1.0e6); rest.R ("h", "t", 1.0e6);
        rest.output ("t"); rest.output ("p");
        [[maybe_unused]] const bool ok = rest.prepare (48000.0);
        assert (ok);
        rest.process (0.0);
        circuit::Circuit c;
        c.input ("s");
        stage (c);
        c.supply ("u", "s", rest.out (0)); c.R ("u", "g", 10.0e3);
        c.supply ("h", "0", rest.out (0));             // held by its capacitor
        c.R ("p", "0", PowerPair::kLeak); c.R ("q", "0", PowerPair::kLeak);
        c.output ("p"); c.output ("q");
        Curve a, b;
        traceStage<2> (c, -40.0, 40.0, { &a, &b });
        keep (a, b, -40.0, 40.0);
    }

    bool feedback_ = false;
    Curve plateA_, plateB_, closed_;
    PowerPair power_;
    dsp::OnePole top_, in_, iron_, shelf_;
    double last_ = 0.0, older_ = 0.0, oldest_ = 0.0, miss_ = 0.0;
};

// Drive dial 0..10 of a cabinet: what goes into the amplifier and how much of that is
// taken back behind it. At 2 a quiet signal leaves as loud as it came; every step
// further makes it 2.6 dB louder inside and 0.65 dB louder outside.
struct DriveDial
{
    explicit DriveDial (double position) noexcept : into (dsp::dbToGain (-14.0 + 2.6 * position)), after (dsp::dbToGain (12.7 - 1.95 * position)) {}
    double into, after;
};
} // namespace mr::modulation::parts
