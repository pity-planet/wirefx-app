// Two overdrives in one box, tied together in either order, or lying side by side.
//
// Nobody has published a trace. What the maker says is the plan: the channels come from two pedals of his, a "D"-amp drive and a
// low-gain one with diodes in the loop, both changed so that one can be pushed by the other, and each has a switch of its own. Built here:
//
//   Channel 1   op-amp with a foot of two legs (full bass at little gain, more gain from 700 Hz up). Smooth: four silicon diodes in its loop and
//               two LEDs behind it, so it bends twice. Fat: the diodes leave the loop, and a resistor in line with the LEDs lets the peaks
//               through: louder, later and less squeezed.
//   Channel 2   op-amp with one pair of diodes and a resistor in line with them, which lets the peaks through. Throaty: no resistor, more
//               gain below 1 kHz, and a step down in the upper middle that the top comes back over. Natural: the resistor, a flat way out.
//
// Each stage has one unknown, the voltage across its diodes, and is solved for it at every step.
#include "Rails.h"

#include "../../core/CircuitEffect.h"
#include "../dynamics/Kernel.h"

#include <array>
#include <cstring>

namespace mr::drive
{
namespace
{
enum Control { carOn1, carVolume1, carTone1, carGain1, carVoice1, carOn2, carVolume2, carTone2, carGain2, carVoice2, carOrder, carSupply, carCount };
enum Order { oneFirst, apart, twoFirst };

EffectInfo carrick()
{
    EffectInfo i;
    i.id = "drive.carrick"; i.name = "Carrick Drive"; i.category = "Drive"; i.reference = "Wampler Dual Fusion"; i.method = Method::behavioural;
    i.note = "Both channels with their switches, both foot switches and the order. The maker publishes the controls, what each switch does to loudness, squeeze and tone, and from which of his pedals the channels come; the circuit is not published, and no trace was found. "
             "So the stages are ours: two op-amp stages with diodes in the loop, solved at every step, LEDs behind the first, a resistor in line with the diodes of the second, and tone controls that go from dark to forward. "
             "Order in the middle, Apart, is the two separate pedals of the original with their own jacks: here the left side goes through channel 1 and the right side through channel 2. 9 or 18 V move the point where the op-amps end.";
    const auto knob = [] (const char* id, const char* name, float def) { return ParamSpec { id, name, mr::Unit::none, 0.0f, 10.0f, def }; };
    const auto list = [] (const char* id, const char* name, std::vector<std::string> words, float def) { const float most = (float) words.size() - 1.0f; return ParamSpec { id, name, mr::Unit::choice, 0.0f, most, def, 1.0f, std::move (words) }; };
    i.params = { { "channel1", "Channel 1", mr::Unit::onOff, 0.0f, 1.0f, 1.0f }, knob ("volume", "Volume 1", 5.0f), knob ("tone", "Tone 1", 5.0f), knob ("gain", "Gain 1", 2.0f), list ("voice", "Smooth / Fat", { "Smooth", "Fat" }, 0.0f),
                 { "channel2", "Channel 2", mr::Unit::onOff, 0.0f, 1.0f, 0.0f }, knob ("volume2", "Volume 2", 5.0f), knob ("tone2", "Tone 2", 5.0f), knob ("gain2", "Gain 2", 2.0f), list ("voice2", "Throaty / Natural", { "Throaty", "Natural" }, 0.0f),
                 list ("order", "Order", { "1 > 2", "Apart", "2 > 1" }, 0.0f), list ("voltage", "Voltage", { "9 V", "18 V" }, 0.0f) };
    return i;
}

constexpr double kThermal = 0.02585;

// A pair of diode strings back to back: current and slope.
struct Pair
{
    double is = 2.52e-9, vt = 1.752 * kThermal, knee = 0.5;
    // Where the strings take as much as what stands beside them: below it a step is taken as it comes, above it in logarithms.
    void meet (double g0) noexcept { knee = vt * std::log (vt * g0 / is); }
    void at (double u, double& i, double& g) const noexcept
    {
        const double a = std::clamp (u / vt, -60.0, 60.0), e = dynamics::fastExp (a), f = 1.0 / e;
        i = is * (e - f); g = is * (e + f) / vt;
    }
    // Finds u with conductance g0 in parallel, `series` ohms in line and `amps` coming in.
    double solve (double u, double g0, double series, double amps) const noexcept
    {
        for (int n = 0; n < 40; ++n)
        {
            double i, g; at (u, i, g);
            const double miss = (u + series * i) * g0 + i - amps, step = -miss / ((1.0 + series * g) * g0 + g), next = u + step;
            if (std::abs (next) > knee && std::abs (next) > std::abs (u)) u = std::abs (u) >= 0.98 * knee && u * next > 0.0 ? u + std::copysign (vt * std::log1p (std::abs (step) / vt), step) : std::copysign (knee, next);
            else u = next;
            if (std::abs (step) < 1.0e-5) break;
        }
        return u;
    }
};

// Means of a curve over the way from one step to the next: far less folds back than from points.
struct Mean
{
    double x = 0.0, sum = 0.0;
    void reset (const Rails& r) noexcept { x = 0.0; sum = r.integral (0.0); }
    double process (const Rails& r, double next) noexcept
    {
        const double s = r.integral (next), d = next - x, y = std::abs (d) > 1.0e-6 ? (s - sum) / d : r.value (0.5 * (next + x));
        x = next; sum = s; return y;
    }
};

// The state of a leg, a resistor with a capacitor to ground, by the trapezoidal rule.
struct Leg { double v = 0.0; double amps (double x, double g, double k) noexcept { const double i = (x - v) * g; v += k * i; return i; } };

struct Side
{
    dsp::OnePole in1, in2, out1, out2, low1, body1, low2, cut2, air2;
    Leg a1, b1, a2, b2;
    double u1 = 0.0, c1 = 0.0, led = 0.0, cl = 0.0, u2 = 0.0, c2 = 0.0;
    Mean end1, end2, after1;
    bool sane() const noexcept { return std::isfinite (u1 + c1 + led + cl + u2 + c2 + a1.v + b1.v + a2.v + b2.v + end1.sum + end2.sum + after1.sum); }
};

class Carrick final : public Effect
{
public:
    static constexpr int kOver = 4;
    explicit Carrick (const EffectInfo& info) { for (size_t i = 0; i < carCount; ++i) { stepped_[i] = info.params[i].unit != mr::Unit::none; smooth_[i].snap (info.params[i].def); } }

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate; rate_ = sampleRate * kOver;
        for (auto& o : over_) o.setFactor (kOver);
        for (auto& s : smooth_) s.prepare (sampleRate / kLook, 12.0);
        for (auto& c : couple_) c.set (sampleRate, 2.0);
        footStep_ = 1.0 / (0.010 * sampleRate * kOver);
        fadeOut_ = 1.0 / (0.003 * sampleRate); fadeIn_ = 1.0 / (0.008 * sampleRate);
        reset();
    }
    void reset() noexcept override
    {
        for (auto& s : smooth_) s.snap (s.target());
        pick(); knobs(); rest();
        for (auto& o : over_) o.reset();
        for (auto& c : couple_) c.reset();
        fade_ = 1.0; look_ = 0; changed_ = false;
    }
    double tailSeconds() const noexcept override { return 0.3; }
    void setParameter (int index, float value) noexcept override
    {
        const auto i = (size_t) index; if (i >= carCount) return;
        if (! stepped_[i]) { smooth_[i].set (value); return; }
        const double v = std::round (value);
        if (v != smooth_[i].target() && i != carOn1 && i != carOn2) changed_ = true;       // the foot switches go over by themselves
        smooth_[i].set (v);
    }
    void process (Block& b) noexcept override
    {
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--look_ <= 0)
            {
                look_ = kLook; bool moved = false;
                for (size_t k = 0; k < carCount; ++k) if (! stepped_[k] && smooth_[k].moving()) { smooth_[k].next(); moved = true; }
                if (moved) knobs();
            }
            if (changed_ || fade_ < 1.0)
            {
                if (changed_ && fade_ > 0.0) fade_ = std::max (0.0, fade_ - fadeOut_);
                else if (changed_) { changed_ = false; pick(); knobs(); rest(); }
                else fade_ = std::min (1.0, fade_ + fadeIn_);
            }
            // Separate: each side has a pedal of its own, so both are needed even for one signal.
            const bool two = ! same || order_ == apart || twoBefore_;
            if (two && ! twoBefore_) { side_[1] = side_[0]; over_[1] = over_[0]; couple_[1] = couple_[0]; }
            twoBefore_ = ! same || order_ == apart;
            const double on1 = on_[0], on2 = on_[1];
            const float l = channel (0, b.left[i]);
            if (two) { on_[0] = on1; on_[1] = on2; b.right[i] = channel (1, b.right[i]); } else b.right[i] = l;
            b.left[i] = l;
        }
        if (! side_[0].sane() || ! side_[1].sane()) { rest(); for (auto& o : over_) o.reset(); for (auto& c : couple_) c.reset(); fade_ = 0.0; }
    }

private:
    static constexpr int kLook = 32;
    // An audio track: 15 % at half its way.
    static double audio (double x) noexcept { x *= 0.1; return x < 0.5 ? 0.3 * x : 0.15 + 1.7 * (x - 0.5); }
    double knobAt (Control c) const noexcept { return smooth_[c].value(); }
    bool at (Control c) const noexcept { return smooth_[c].value() > 0.5; }

    void pick() noexcept
    {
        for (size_t k = 0; k < carCount; ++k) if (stepped_[k]) smooth_[k].snap (smooth_[k].target());
        order_ = (int) std::lround (smooth_[carOrder].value()); fat_ = at (carVoice1); natural_ = at (carVoice2);
        const double half = at (carSupply) ? 8.9 : 4.4;
        // The chip comes nearer to the upper supply than to the lower one.
        op_ = { half - 0.9, half - 1.2, 0.12 };
        const double t = 1.0 / rate_;
        const auto leg = [&] (double ohms, double farads, double& g, double& k) { g = 1.0 / (ohms + 0.5 * t / farads); k = t / farads; };
        leg (2.7e3, 82.0e-9, foot1_[0], charge1_[0]); leg (15.0e3, 1.0e-6, foot1_[1], charge1_[1]);
        leg (natural_ ? 4.7e3 : 3.3e3, natural_ ? 100.0e-9 : 150.0e-9, foot2_[0], charge2_[0]); leg (22.0e3, 1.0e-6, foot2_[1], charge2_[1]);
        cap1_ = 2.0 * 68.0e-12 / t; cap2_ = 2.0 * (natural_ ? 47.0e-12 : 100.0e-12) / t; capLed_ = 2.0 * 2.2e-9 / t;
        loop1_ = { 2.52e-9, 2.0 * 1.752 * kThermal }; led_ = { 2.8e-19, 1.9 * kThermal }; loop2_ = {}; series2_ = natural_ ? 6.8e3 : 0.0;
        for (auto& s : side_)
        {
            s.in1.set (rate_, 14.0); s.in2.set (rate_, 12.0); s.out1.set (rate_, 4.0); s.out2.set (rate_, 4.0);
            s.low1.set (rate_, 900.0); s.body1.set (rate_, 170.0); s.low2.set (rate_, 1100.0); s.cut2.set (rate_, 700.0); s.air2.set (rate_, 3600.0);
        }
    }
    void knobs() noexcept
    {
        back1_ = 1.0 / (10.0e3 + 470.0e3 * audio (knobAt (carGain1))); back2_ = 1.0 / (10.0e3 + 500.0e3 * audio (knobAt (carGain2)));
        // From 14 dB down to 7 dB up above the corner, flat a little past the middle.
        top1_ = dsp::dbToGain (-14.0 + 2.1 * knobAt (carTone1)); top2_ = dsp::dbToGain (-13.0 + 2.1 * knobAt (carTone2));
        loop1_.meet (back1_ + cap1_); loop2_.meet (back2_ + cap2_); led_.meet (1.0 / 3.3e3 + capLed_);
        level1_ = 1.1 * audio (knobAt (carVolume1)); level2_ = 1.8 * audio (knobAt (carVolume2));
    }
    void rest() noexcept
    {
        for (auto& s : side_)
        {
            for (auto* f : { &s.in1, &s.in2, &s.out1, &s.out2, &s.low1, &s.body1, &s.low2, &s.cut2, &s.air2 }) f->reset();
            s.a1 = s.b1 = s.a2 = s.b2 = {}; s.u1 = s.c1 = s.led = s.cl = s.u2 = s.c2 = 0.0; s.end1.reset (op_); s.end2.reset (op_); s.after1.reset (op_);
        }
        on_[0] = smooth_[carOn1].target(); on_[1] = smooth_[carOn2].target(); twoBefore_ = false;
    }

    // An op-amp that adds the voltage of its loop to its input. c: the capacitor beside the diodes.
    static double loop (double x, double amps, double& u, double& c, double back, double cap, const Pair* diodes, double series) noexcept
    {
        const double g = back + cap; double v;
        if (diodes != nullptr) { u = diodes->solve (u, g, series, amps + c); double i, slope; diodes->at (u, i, slope); v = u + series * i; }
        else v = u = (amps + c) / g;
        c = 2.0 * cap * v - c;
        return x + v;
    }
    double first (Side& s, double x) noexcept
    {
        x = s.in1.high (x);
        const double amps = s.a1.amps (x, foot1_[0], charge1_[0]) + s.b1.amps (x, foot1_[1], charge1_[1]);
        double y = s.end1.process (op_, loop (x, amps, s.u1, s.c1, back1_, cap1_, fat_ ? nullptr : &loop1_, 0.0));
        // Twice as much, then 3.3k into the LEDs with 2.2 nF beside them.
        y = s.after1.process (op_, 1.9 * y);
        const double line = fat_ ? 4.7e3 : 0.0; s.led = led_.solve (s.led, 1.0 / 3.3e3 + capLed_, line, y / 3.3e3 + s.cl);
        double i, slope; led_.at (s.led, i, slope); y = s.led + line * i; s.cl = 2.0 * capLed_ * y - s.cl;
        const double low = s.low1.low (y); y = low + top1_ * (y - low);
        // Fat is the more forward of the two and keeps all of its bass.
        const double body = s.body1.low (y); y += (fat_ ? 0.35 : 0.15) * (y - body) - (fat_ ? 0.0 : 0.12) * body;
        return s.out1.high (level1_ * y);
    }
    double second (Side& s, double x) noexcept
    {
        x = s.in2.high (x);
        const double amps = s.a2.amps (x, foot2_[0], charge2_[0]) + s.b2.amps (x, foot2_[1], charge2_[1]);
        double y = s.end2.process (op_, loop (x, amps, s.u2, s.c2, back2_, cap2_, &loop2_, series2_));
        if (! natural_)
        {
            // The step in the upper middle: 6 dB down from 700 Hz, back up from 3.6 kHz.
            const double under = s.cut2.low (y), over = y - s.air2.low (y); y = 1.5 * (under + 0.5 * (y - under) + 0.35 * over);
        }
        const double low = s.low2.low (y); y = low + top2_ * (y - low);
        return s.out2.high (level2_ * y);
    }

    float channel (int c, float x) noexcept
    {
        Side& s = side_[c];
        const double y = over_[c].process ((std::isfinite (x) ? std::clamp (x, -8.0f, 8.0f) : 0.0f) * kFullScaleVolts, [&] (double v)
        {
            for (int k = 0; k < 2; ++k) { const double goal = smooth_[k == 0 ? carOn1 : carOn2].target(); on_[k] += std::clamp (goal - on_[k], -footStep_, footStep_); }
            // A channel that is out rests; its capacitors stand at the bias.
            const auto one = [&] (double z) { return on_[0] > 0.0 ? z + on_[0] * (first (s, z) - z) : z; };
            const auto two = [&] (double z) { return on_[1] > 0.0 ? z + on_[1] * (second (s, z) - z) : z; };
            return order_ == apart ? (c == 0 ? one (v) : two (v)) : order_ == oneFirst ? two (one (v)) : one (two (v));
        });
        return (float) (couple_[c].high (y) * fade_ / kFullScaleVolts);
    }

    std::array<dsp::Smoother, carCount> smooth_;
    std::array<bool, carCount> stepped_ {};
    Side side_[2];
    dsp::Oversampler over_[2];
    dsp::OnePole couple_[2];
    Rails op_ {};
    Pair loop1_, loop2_, led_;
    double foot1_[2] {}, charge1_[2] {}, foot2_[2] {}, charge2_[2] {}, cap1_ = 0.0, cap2_ = 0.0, capLed_ = 0.0, series2_ = 0.0;
    double back1_ = 1.0e-5, back2_ = 1.0e-5, top1_ = 1.0, top2_ = 1.0, level1_ = 1.0, level2_ = 1.0, on_[2] { 1.0, 0.0 };
    double fs_ = 48000.0, rate_ = 192000.0, footStep_ = 0.0, fade_ = 1.0, fadeOut_ = 0.01, fadeIn_ = 0.01;
    int look_ = 0, order_ = oneFirst;
    bool fat_ = false, natural_ = false, changed_ = false, twoBefore_ = false;
};
} // namespace

void addCarrickDrive (Registry& r) { r.add ({ carrick(), [] { return std::make_unique<Carrick> (carrick()); } }); }
} // namespace mr::drive
