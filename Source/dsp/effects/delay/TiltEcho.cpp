// Long echo in two bands. The lows run in one memory in the middle, the highs in two of
// their own, and Tone decides which band outlives the other: every repeat tips a little
// further. The analog voice presses and rounds each band by itself, so a loud bass note
// does not choke what lies above it.
#include "Bucket.h"
#include "Lines.h"

namespace mr::delay
{
namespace
{
class TiltEcho : public EchoBlock
{
public:
    enum Param { time, feedback, mix, tone, mode, highcut, modrate, moddepth, ducksens, duckpre, duckpost, note, level, width };
    static constexpr double kLongest = 23.0, kDepth = 0.004; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return std::max (loopTail (0.001 * timeMs (time, note), share (feedback)), 0.001 * timeMs (time, note)); }

private:
    struct Band
    {
        Line line; Intake intake; FadeTap tap;
        Compander press, open;
        dsp::Svf soft;
        void prepare (double fs, double longest, double hz) { line.prepare (longest); intake.prepare (fs); tap.prepare (fs); press.prepare (fs, 0.5e-6); open.prepare (fs, 0.5e-6); soft.set (fs, hz, 0.6); }
        void clear() noexcept { line.clear(); intake.clear(); press.clear(); open.clear(); soft.reset(); }
        // Pressed two to one, rounded, darkened, opened again: noise and edges breathe with the note.
        double worn (double x) noexcept
        {
            const double v = press.compress (x * kFullScaleVolts / 20.0e3), y = 2.2 * std::tanh (v / 2.2);
            return open.expand (soft.process (y).low, 20.0e3) / kFullScaleVolts;
        }
    };

    void setup() override
    {
        const double fs = sampleRate();
        low_.prepare (fs, kLongest * fs, 1200.0);
        for (auto& h : top_) h.prepare (fs, (kLongest + kDepth) * fs, 3000.0);
        for (auto& c : split_) c.set (fs, 420.0);
        for (auto& c : high_) c.prepare (fs);
        for (auto* g : { &fbLow_, &fbTop_, &loud_, &bright_, &voice_, &wide_ }) g->prepare (fs, 15.0);
        balance_.prepare (fs); sweep_.prepare (fs); duck_.prepare (fs); wander_.prepare (fs); wander_.setShape (dsp::Lfo::Shape::drift);
        room_.prepare (0.014 * fs + 64.0); far_ = (int) (0.0117 * fs);
    }
    void clear() noexcept override
    {
        low_.clear(); for (auto& h : top_) h.clear();
        for (auto& c : split_) c.reset();
        for (auto& c : high_) c.clear();
        sweep_.clear(); duck_.reset(); wander_.reset(); room_.clear();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), samples = std::max (0.001 * timeMs (time, note) * fs - 1.0, (double) Line::kNearest);
        const double depth = std::min (share (moddepth) * kDepth * fs, 0.95 * (samples - Line::kNearest));
        low_.tap.to (samples, now); low_.intake.nearest (samples - depth, now);
        for (auto& h : top_) { h.tap.to (samples, now); h.intake.nearest (samples - depth, now); }
        for (auto& c : high_) c.set (value (highcut), ! atMax (highcut), now);
        // Up to 7 dB at once and 5 dB more with every repeat; the band that wins never gains.
        const double t = 0.02 * value (tone) - 1.0;
        loud_.to (dsp::dbToGain (-7.0 * t), now); bright_.to (dsp::dbToGain (7.0 * t), now);
        fbLow_.to (share (feedback) * dsp::dbToGain (-5.0 * std::max (0.0, t)), now); fbTop_.to (share (feedback) * dsp::dbToGain (-5.0 * std::max (0.0, -t)), now);
        voice_.to (choice (mode) == 1 ? 1.0 : 0.0, now); wide_.to (share (width), now);
        balance_.set (share (mix), value (level), now);
        sweep_.set (value (modrate), depth, now); wander_.setRate (0.7 * value (modrate));
        duck_.set (share (ducksens), share (duckpre), share (duckpost));
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double back = fbLow_.next(), backTop = fbTop_.next(), loud = loud_.next(), bright = bright_.next(), analog = voice_.next(), wide = wide_.next();
            balance_.next(); sweep_.next();
            duck_.step (l[i], r[i]);
            const double pre = duck_.pre(), wet = balance_.wet.value() * duck_.post(), loose = 0.3 * sweep_.depth() * wander_.next();
            const double bassL = split_[0].low (l[i]), bassR = split_[1].low (r[i]);
            double low = low_.tap.read (low_.line);
            if (analog > 0.0) low += analog * (low_.worn (low) - low);
            low_.intake.write (low_.line, 0.5 * (bassL + bassR), pre, loopLimit (back * low));
            double up[2];
            for (size_t c = 0; c < 2; ++c)
            {
                auto& h = top_[c];
                double w = h.tap.read (h.line, c == 0 ? 0.7 * sweep_.sine() + loose : -0.7 * sweep_.sine() - loose);
                if (analog > 0.0) w += analog * (h.worn (w) - w);
                up[c] = high_[c].process (w);
                h.intake.write (h.line, c == 0 ? l[i] - bassL : r[i] - bassR, pre, loopLimit (backTop * up[c]));
            }
            // Only the highs open out, by an early reflection that is added left and taken away right.
            const double m = 0.5 * (up[0] + up[1]), open = 0.95 * wide * room_.at (far_);
            room_.write (m);
            l[i] = (float) (balance_.dry.value() * l[i] + wet * (loud * low + bright * (up[0] + open)));
            r[i] = (float) (balance_.dry.value() * r[i] + wet * (loud * low + bright * (up[1] - open)));
        }
    }

    Band low_;
    std::array<Band, 2> top_;
    std::array<dsp::OnePole, 2> split_;
    std::array<Cut, 2> high_ { Cut (Cut::Kind::high), Cut (Cut::Kind::high) };
    Glide fbLow_, fbTop_, loud_, bright_, voice_, wide_;
    Balance balance_;
    Sweep sweep_;
    dsp::Lfo wander_;
    Ducker duck_;
    Line room_;
    int far_ = 500;
};
} // namespace

void addTiltEcho (Registry& r)
{
    EffectInfo i;
    i.id = "delay.tilt"; i.name = "Tilt Echo";
    i.reference = "BOSS DD-20 Giga Delay (Standard, Analog)";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "It runs in two bands, and Tone sets which of them lasts longer. The split, the range of Tone and the analog voice are our choice.";
    i.params = {
        timeParam ("time", "Time", 1.0, 23000.0, 640.0, 0.25), feedbackParam (50.0), mixParam (37.0), percentParam ("tone", "Tone", 85.0),
        choiceParam ("mode", "Mode", { "Standard", "Analog" }, 0), highCutParam(), modRateParam(), modDepthParam (0.0),
        duckSensParam(), duckPreParam(), duckPostParam(), noteParam(), levelParam(),
        widthParam(),
    };
    addBlock<TiltEcho> (r, i);
}
} // namespace mr::delay
