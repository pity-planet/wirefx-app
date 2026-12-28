// A bass compressor whose maker's drawing is on the web (Black Label, August 2007), solved from its values.
//
// Two gain cells stand side by side, each with a filter of fifth order behind it, and what comes out of each filter steers its own cell:
//
//   in -- follower --+-- 100k --+-- 220 -- op-amp, 100k back --- high pass, 5th order, 710 Hz ---+-- 2.2k --+-- 1.5k -- Gain amplifier -- out
//                    |          J113 to a tap of 47 ohms        |                                |          |
//                    |          under the op-amp's output       +-- rectifier -- memory --+      |        two diodes to ground: TubeSim
//                    |                                                                    |      |
//                    +-- the same with a low pass, 5th order, 710 Hz ---------------------|------+-- 2.2k
//                                                                                         |
//   Normal and TubeSim tie the two memories together, MultiBand leaves each band its own.
//
//   cell        the transistor steals the current that would go through 220 ohms into the op-amp. Its source hangs on the output, which
//               pulls it away from the drain, so 68 ohms of channel take 32 dB. Nothing corrects its curve: that is the colour.
//   rectifier   gain 5.3 for the lows and 16.7 for the highs with the trimmers in the middle, both halves of the wave, a diode into 100 nF, then
//               one way into the memory (Schottky diode, 10k or 15k) and another one back (silicon diode, 15k or 22k). 4.7 uF and 0.68 uF.
//   Comp/Limit  50k tracks behind an emitter follower, each loaded by the 6.8k of the lamp's amplifier: most of the voltage comes late, but the loop
//               makes much of little. From 1:1 at the left to 5:1 at the right, as the manual prints.
//   Gain        a track in the feedback of the last op-amp whose foot stands on 10k and 100 nF: turned up, it lifts the lows less.
//   Passive     47k beside the 100k at both cells, 10 dB more, and 1k behind the output, which takes them away again.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class PartedStringsModel
{
public:
    enum { normal, multiBand, tubeSim };
    void prepare (double rate) noexcept
    {
        rate_ = rate; every_ = std::max (1, (int) std::lround (rate / 48000.0)); step_ = every_ / rate;
        in_.set (rate, 2.0); couple_.set (rate, 15.0); block_.set (rate, 3.0); round_.set (rate, 40000.0);
        filters();
        for (int k = 0; k < 2; ++k) { band_[k].ear.set (rate, k == 0 ? 1.0 / (2.0 * kPi * 47.0e3 * 100.0e-9) : 1.0 / (2.0 * kPi * 15.0e3 * 100.0e-9)); }
        setActive (false); setGain (0.4); setAmount (0.5); setMode (normal); setTrim (0, 0.5); setTrim (1, 0.5);
        // The trimmers of the bias: both transistors closed without a signal, a tenth of a volt before they begin.
        bias_ = kPinch - 0.12 - diodeDrop (-kPinch / 100.0e3);
        reset();
    }
    void reset() noexcept
    {
        in_.reset(); couple_.reset(); block_.reset(); round_.reset(); z_ = 0.0; count_ = 0; top_ = 0.0;
        for (auto& b : band_)
        {
            b.ear.reset(); b.i = 0.0; b.most = b.least = 0.0; b.peak = kLift + kDiode;
            for (double& x : b.three.x) x = 0.0;
            for (double& x : b.two.x) x = 0.0;
        }
        band_[0].memory = -0.4 / 1.1; band_[1].memory = -0.4 / 1.15;
        if (tied_) band_[0].memory = band_[1].memory = -0.3571;
        for (auto& b : band_) b.gate = gateFor (b.memory, kPinch);
    }
    // 0: active, 1: passive.
    void setActive (bool active) noexcept
    {
        feed_ = active ? 100.0e3 : 1.0 / (1.0 / 100.0e3 + 1.0 / 47.0e3); behind_ = active ? 100.0 / 102.2 : (1.0 / (1.0 + 0.01)) / (2.2 + 1.0 / (1.0 + 0.01));
        const double z = 1.0 / (1.0 / feed_ + 1.0 / kInto);
        node_ = z; pull_ = 1.0 + kTap * kBack / kInto / 1000.0; alongD_ = pull_ * z + kTap; alongG_ = (pull_ - 1.0) * z + kTap;
    }
    void setAmount (double p) noexcept { const double low = 1.0 / (1.0 / (50.0e3 * p + 1.0) + 1.0 / 6.7e3); share_ = low / (low + 50.0e3 * (1.0 - p) + 1.0); }
    void setTrim (int band, double p) noexcept { band_[band].ears = (500.0e3 * p) / (band == 0 ? 47.0e3 : 15.0e3); }
    void setMode (int m) noexcept
    {
        const bool tied = m != multiBand; tube_ = m == tubeSim;
        if (tied && ! tied_) { const double v = (4.7 * band_[0].memory + 0.68 * band_[1].memory) / 5.38; band_[0].memory = band_[1].memory = v; }
        tied_ = tied; setGain (gain_);
    }
    void setGain (double p) noexcept
    {
        gain_ = p;
        // Track between output and foot, 47k beside its lower part, 94k from the wiper to the input of the op-amp. TubeSim puts 100k
        // to ground in the middle of those: 1.8 dB more, which is what the diodes take.
        const double r1 = 100.0e3 * p + 1.0, r2 = 1.0 / (1.0 / (100.0e3 * (1.0 - p) + 1.0) + 1.0 / 47.0e3), rl = tube_ ? 47.0e3 + 1.0 / (1.0 / 47.0e3 + 1.0 / 100.0e3) : 94.0e3;
        const double t = tube_ ? (100.0 / 147.0) / rl : 1.0 / rl, y1 = 1.0e-6, c = 100.0e-9, rb = r2 + 10.0e3, a = 1.0 + r1 / rl;
        const double n1 = c * (a * rb + r1), d0 = y1 * a + t, d1 = c * (y1 * (a * rb + r1) + t * rb), k = 2.0 * rate_;
        const double n = 1.0 / (d0 + k * d1); b0_ = (a + k * n1) * n; b1_ = (a - k * n1) * n; a1_ = (d0 - k * d1) * n;
        round_.set (rate_, std::min (0.3 * rate_, d1 / n1 / (2.0 * kPi * 22.0e-12)));
    }

    double tick (double volts) noexcept
    {
        const double x = in_.high (volts) / feed_;
        double out[2];
        for (int k = 0; k < 2; ++k)
        {
            Band& b = band_[k];
            const double v = std::clamp (cell (b, x), -kRail, kRail), mid = b.three.out (0, &v); b.three.advance (&v);
            out[k] = b.two.out (0, &mid); b.two.advance (&mid);
            const double e = b.ear.high (out[k]); b.most = std::max (b.most, e); b.least = std::min (b.least, e);
        }
        if (++count_ >= every_) { count_ = 0; steer(); }
        // Both filters through 2.2k each, then into the last amplifier; the diodes are closed for the lower half of the wave only.
        const double sum = 0.5 * (out[0] + out[1]); double i;
        if (tube_) i = couple_.high (diodes (sum)) / 47.0e3; else i = couple_.high (sum) / 49.6e3;
        const double y = b0_ * i + z_; z_ = b1_ * i - a1_ * y;
        // Two inversions, so the wave comes out as it went in.
        return behind_ * block_.high (std::clamp (round_.low (y), -kRail, kRail));
    }
    double reduction (int k) const noexcept
    {
        const double open = band_[k].gate - kPinch; if (open <= 0.0) return 0.0;
        return 8.685889638 * std::log1p (pull_ * node_ / (1.0 / (2.0 * kBeta * open) + kTap));
    }
    double reduction() const noexcept { return std::max (reduction (0), reduction (1)); }

private:
    static constexpr double kInto = 220.0, kBack = 100.0e3, kTap = 1.0 / (1.0 / 1000.0 + 1.0 / 47.0);
    static constexpr double kPinch = -1.5, kBeta = 11.0e-3 / 2.25;                 // J113 near the middle of its sheet: 68 ohms at 0 V
    static constexpr double kRail = 4.4, kLift = -2.7 * 47.0 / 115.0, kDiode = 0.5;
    struct Band { dsp::OnePole ear; Reduced<3, 1, 1> three; Reduced<2, 1, 1> two; double i = 0.0, gate = kPinch, peak = -0.6, memory = -0.36, ears = 5.3, most = 0.0, least = 0.0; };

    void filters() noexcept
    {
        {
            // 1 in, 2 behind the first capacitor, 3 the one fed back, 4 input of the follower, 5 its output
            Net<5, 2, 3, 1, 1> n; n.source (1, 0); n.c (1, 2, 22.0e-9); n.r (2, 0, 6.8e3); n.c (2, 3, 22.0e-9); n.r (3, 5, 2.7e3); n.c (3, 4, 22.0e-9); n.r (4, 0, 47.0e3); n.opamp (4, 5, 5); n.out (0, 5); n.reduce (rate_, band_[1].three);
            Net<4, 2, 2, 1, 1> m; m.source (1, 0); m.c (1, 2, 100.0e-9); m.r (2, 4, 1.5e3); m.c (2, 3, 100.0e-9); m.r (3, 0, 3.3e3); m.opamp (3, 4, 4); m.out (0, 4); m.reduce (rate_, band_[1].two);
        }
        {
            Net<5, 2, 3, 1, 1> n; n.source (1, 0); n.r (1, 2, 10.0e3); n.c (2, 0, 22.0e-9); n.r (2, 3, 10.0e3); n.c (3, 5, 68.0e-9); n.r (3, 4, 10.0e3); n.c (4, 0, 3.3e-9); n.opamp (4, 5, 5); n.out (0, 5); n.reduce (rate_, band_[0].three);
            Net<4, 2, 2, 1, 1> m; m.source (1, 0); m.r (1, 2, 3.3e3); m.c (2, 4, 100.0e-9); m.r (2, 3, 3.3e3); m.c (3, 0, 47.0e-9); m.opamp (3, 4, 4); m.out (0, 4); m.reduce (rate_, band_[0].two);
        }
    }
    // Drain at the 220 ohms, source at the tap: both are straight lines in the current of the channel.
    double cell (Band& b, double x) noexcept
    {
        const double e = node_ * x, vd0 = pull_ * e, vg0 = b.gate + (pull_ - 1.0) * e; double i = b.i;
        if (b.gate <= kPinch && vg0 <= kPinch && vg0 - vd0 <= kPinch) { b.i = 0.0; return -e * (kBack / kInto); }
        for (int n = 0; n < 12; ++n)
        {
            double j, gm, gds; fet_.channel (vg0 - alongG_ * i, vd0 - alongD_ * i, j, gm, gds);
            const double d = (j - i) / (1.0 + gm * alongG_ + gds * alongD_); i += d;
            if (std::abs (d) < 1.0e-10) break;
        }
        b.i = i; return -node_ * (x - i) * (kBack / kInto);
    }
    static double diodeDrop (double amps) noexcept { return 1.752 * kVt * std::log1p (std::max (amps, 0.0) / 2.52e-9); }
    // From the memory over the emitter follower, the track and the op-amp to the gate, which 100k pull to ground.
    double gateFor (double memory, double before) const noexcept
    {
        const double low = -(memory + 0.62) / 0.035, e = -0.035 * (low > 40.0 ? low : std::log1p (std::exp (low)));
        const double amp = std::clamp (bias_ - (1.0e6 / 470.0e3) * share_ * e, -3.9, 3.9);
        double g = std::min (before, 0.0); for (int n = 0; n < 3; ++n) g = std::min (0.0, 0.5 * (g + amp + diodeDrop (-g / 100.0e3)));
        return g;
    }
    void steer() noexcept
    {
        double charge[2], ease[2];
        for (int k = 0; k < 2; ++k)
        {
            Band& b = band_[k];
            // 100 nF that a diode empties at once and 22k fill again; the op-amp ends a volt above the ground of the supply.
            const double want = std::max (kLift - b.ears * std::max (b.most, -b.least), -3.6) + kDiode; b.most = b.least = 0.0;
            b.peak = std::min (want, b.peak - b.peak * step_ / (22.0e3 * 100.0e-9));
            const double grip = k == 0 ? 10.0e3 : 15.0e3, let = k == 0 ? 15.0e3 : 22.0e3, d = b.memory - b.peak;
            charge[k] = -b.memory / 100.0e3; ease[k] = 1.0 / 100.0e3;
            if (d > 0.2)       { charge[k] -= (d - 0.2) / grip; ease[k] += 1.0 / grip; }
            else if (d < -0.5) { charge[k] -= (d + 0.5) / let;  ease[k] += 1.0 / let; }
        }
        constexpr double farads[2] { 4.7e-6, 0.68e-6 };
        if (tied_)
        {
            const double v = band_[0].memory + (charge[0] + charge[1]) * step_ / (5.38e-6 + step_ * (ease[0] + ease[1])); band_[0].memory = band_[1].memory = v;
        }
        else for (int k = 0; k < 2; ++k) band_[k].memory += charge[k] * step_ / (farads[k] + step_ * ease[k]);
        band_[0].gate = gateFor (band_[0].memory, band_[0].gate); band_[1].gate = tied_ ? band_[0].gate : gateFor (band_[1].memory, band_[1].gate);
    }
    // 1.85k in front of two diodes from ground and the 47k of the last amplifier.
    double diodes (double e) noexcept
    {
        constexpr double r = 1.85e3, load = 1.0 + r / 47.0e3, vt = 1.752 * kVt;
        const double open = e / load; if (open > -0.15) { top_ = open; return open; }
        double v = std::min (top_, -0.1);
        for (int n = 0; n < 20; ++n)
        {
            const double x = 2.0 * 2.52e-9 * fastExp (std::min (-v / vt, 40.0)), f = e - load * v + r * (x - 5.04e-9), d = f / (load + r * x / vt);
            const double s = std::clamp (d, -0.09, 0.4); v += s; if (std::abs (s) < 1.0e-8) break;
        }
        top_ = v; return v;
    }

    static constexpr Jfet fet_ { kBeta, kPinch, 0.01 };
    Band band_[2];
    dsp::OnePole in_, couple_, block_, round_;
    double rate_ = 192000.0, step_ = 1.0 / 48000.0, feed_ = 100.0e3, behind_ = 1.0, node_ = 219.5, pull_ = 21.4, alongD_ = 4700.0, alongG_ = 4500.0;
    double share_ = 0.1, bias_ = -2.0, gain_ = 0.4, b0_ = 1.0, b1_ = 0.0, a1_ = 0.0, z_ = 0.0, top_ = 0.0;
    int every_ = 4, count_ = 0;
    bool tied_ = true, tube_ = false;
};

class PartedStrings final : public PedalBlock<PartedStringsModel>
{
public:
    enum Param { amount, gain, mode, input, lows, highs };
    explicit PartedStrings (const EffectInfo& info) : PedalBlock (info, { 4, -1, -1, 1500.0, 0.0 }) {}
    void prepare (double fs, int most) override { hasBands (2); PedalBlock::prepare (fs, most); }
    void process (Block& b) noexcept override
    {
        PedalBlock::process (b);
        // The side that presses harder, which is the one the first readout is of.
        const double most = readout (0); const auto& m = std::abs (model (1).reduction() - most) < std::abs (model (0).reduction() - most) ? model (1) : model (0);
        show (most, m.reduction (0), m.reduction (1));
    }
protected:
    void control (PartedStringsModel& m, int index, double x) noexcept override
    {
        switch (index)
        {
            case amount: m.setAmount (0.1 * x); break;
            case gain:   m.setGain (0.1 * x); break;
            case mode:   m.setMode ((int) std::lround (x)); break;
            case input:  m.setActive (x < 0.5); break;
            case lows:   m.setTrim (0, 0.01 * x); break;
            default:     m.setTrim (1, 0.01 * x); break;
        }
    }
};
} // namespace

void addPartedStrings (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.parted-strings"; i.name = "Parted Strings"; i.reference = "EBS MultiComp"; i.method = Method::circuit;
    i.note = "Solved from the maker's drawing of the Black Label version (August 2007): both transistor cells, both filters of fifth order that part the strings at 710 Hz, both rectifiers with their two ways in and out, the loaded Comp/Limit tracks and the Gain amplifier with its foot. "
             "Normal and TubeSim tie the memories of the two bands together, MultiBand leaves them apart; TubeSim closes two diodes on the lower half of the wave. Low and High Threshold are the trimmers inside: at the left the band is let alone, in the middle they stand as from the factory. "
             "Guessed are the transistor in the middle of its data sheet, how far its bias trimmer closes it, and fixed drops of the diodes in the rectifiers; the lamp is left out. Nothing straightens the transistors, so a middle note in MultiBand gets a second harmonic: that is in the drawing.";
    i.params = { knob ("amount", "Comp/Limit", 4.5f), knob ("gain", "Gain", 8.0f), choices ("mode", "Mode", { "Normal", "MultiBand", "TubeSim" }, 0), choices ("input", "Input", { "Active", "Passive" }, 1),
                 linear ("lows", "Low Threshold", Unit::percent, 0.0f, 100.0f, 50.0f), linear ("highs", "High Threshold", Unit::percent, 0.0f, 100.0f, 50.0f) };
    addBlock<PartedStrings> (r, i);
}
} // namespace mr::dynamics
