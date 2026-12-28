// Digital delay with the edge taken off: a gentle low-pass, a small lift of the low
// middle and a peak softener that sees each peak coming. For the width the two sides read
// their lines a millisecond apart, and the distance never stands still.
#include "Lines.h"

namespace mr::delay
{
namespace
{
class FeltEcho : public EchoBlock
{
public:
    enum Param { time, feedback, mix, highcut, modrate, moddepth, ducksens, duckpre, duckpost, note, softness, level, width };
    static constexpr double kDepth = 0.004, kAhead = 0.0012, kLean = 0.0011; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Channel
    {
        Line line;
        Intake intake;
        FadeTap tap, scout; // the scout reads 1.2 ms earlier than the tap
        Cut high { Cut::Kind::high };
        dsp::OnePole edge;
        dsp::Biquad body;
        double level = 0.0, cut = 0.0;
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            c.line.prepare ((1.6 + kDepth + kLean) * fs); c.intake.prepare (fs); c.tap.prepare (fs); c.scout.prepare (fs); c.high.prepare (fs);
            c.body.peak (fs, 300.0, 0.7, 1.5);
        }
        fb_.prepare (fs, 10.0); lean_.prepare (fs, 60.0); slow_.prepare (fs); slow_.setRate (0.17); soft_.prepare (fs / kFilterStep, 15.0); balance_.prepare (fs); sweep_.prepare (fs); duck_.prepare (fs);
        fall_ = std::exp (-1.0 / (0.060 * fs)); attack_ = 1.0 - std::exp (-1.0 / (0.0004 * fs)); release_ = 1.0 - std::exp (-1.0 / (0.030 * fs));
    }
    void clear() noexcept override
    {
        slow_.reset();
        for (auto& c : ch_) { c.line.clear(); c.intake.clear(); c.high.clear(); c.edge.reset(); c.body.reset(); c.level = c.cut = 0.0; }
        sweep_.clear(); duck_.reset(); count_ = 0;
    }
    void tune() noexcept
    {
        // Softness 50: 5 kHz and 3:1. Each half of the travel is worth an octave.
        const double s = soft_.value();
        for (auto& c : ch_) c.edge.set (sampleRate(), 5000.0 * std::exp2 (1.0 - 2.0 * s));
        slope_ = 1.0 - 1.0 / (1.0 + 4.0 * s);
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), samples = 0.001 * timeMs (time, note) * fs - 1.0;
        for (auto& c : ch_)
        {
            c.tap.to (samples, now); c.scout.to (samples - kAhead * fs, now);
            c.intake.nearest (samples - (kAhead + kDepth + kLean) * fs, now);
            c.high.set (value (highcut), ! atMax (highcut), now);
        }
        soft_.to (share (softness), now); tune();
        fb_.to (share (feedback) / kBodyPeak, now); // the lifted band has the gain on the dial
        balance_.set (share (mix), value (level), now);
        lean_.to (std::min (share (width) * kLean * fs, 0.4 * std::max (0.0, samples - (kAhead + kDepth) * fs - 20.0)), now);
        sweep_.set (value (modrate), share (moddepth) * kDepth * fs, now);
        duck_.set (share (ducksens), share (duckpre), share (duckpost));
    }
    // Reduction in nepers for peaks above -20 dBFS.
    double soften (Channel& c, double ahead) const noexcept
    {
        c.level = std::max (std::abs (ahead), c.level * fall_);
        const double want = c.level > 0.1 ? slope_ * std::log (c.level * 10.0) : 0.0;
        c.cut += (want > c.cut ? attack_ : release_) * (want - c.cut);
        return c.cut > 1.0e-7 ? std::exp (-c.cut) : 1.0;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (soft_.moving() && --count_ <= 0) { count_ = kFilterStep; soft_.next(); tune(); }
            const double fb = fb_.next();
            balance_.next(); sweep_.next();
            duck_.step (l[i], r[i]);
            const double pre = duck_.pre(), wet = balance_.wet.value() * duck_.post(), lean = lean_.next() * (0.7 + 0.3 * slow_.next()), swing[2] { sweep_.sine() + lean, -sweep_.sine() - lean };
            double heard[2] {};
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double g = soften (q, q.scout.read (q.line, swing[c]));
                const double w = q.high.process (q.body.process (q.edge.low (g * q.tap.read (q.line, swing[c]))));
                q.intake.write (q.line, x, pre, loopLimit (fb * w));
                heard[c] = wet * w;
            }
            l[i] = (float) (balance_.dry.value() * l[i] + heard[0]); r[i] = (float) (balance_.dry.value() * r[i] + heard[1]);
        }
    }

    static constexpr double kBodyPeak = 1.18850222744; // 1.5 dB
    std::array<Channel, 2> ch_;
    Glide fb_, soft_, lean_;
    dsp::Lfo slow_;
    Balance balance_;
    Sweep sweep_;
    Ducker duck_;
    double fall_ = 0.0, attack_ = 1.0, release_ = 1.0, slope_ = 0.0;
    int count_ = 0;
};
} // namespace

void addFeltEcho (Registry& r)
{
    EffectInfo i;
    i.id = "delay.felt"; i.name = "Felt Echo";
    i.reference = "BOSS DD-8 Warm mode";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Softness 50 % is a first-order low-pass at 5 kHz and 3:1 above -20 dBFS.";
    i.params = {
        timeParam ("time", "Time", 20.0, 1600.0, 460.0), feedbackParam (52.0), mixParam (52.0), highCutParam(), modRateParam(), modDepthParam (18.0),
        duckSensParam(), duckPreParam(), duckPostParam(), noteParam(), percentParam ("softness", "Softness", 72.0), levelParam(),
        widthParam (50.0),
    };
    addBlock<FeltEcho> (r, i);
}
} // namespace mr::delay
