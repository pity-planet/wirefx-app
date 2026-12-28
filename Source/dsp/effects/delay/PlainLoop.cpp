// Tape loop with four playback heads and nothing else on the panel. The coating is worked in
// two layers: long waves go deep and take a lot, short ones stay at the surface and fill up
// early, so loud playing comes back rounder and not only louder. Every head is worn in its
// own way, and what the heads give together goes round again.
#include "Tape.h"

namespace mr::delay
{
namespace
{
class PlainLoop : public EchoBlock
{
public:
    enum Param { time, intensity, echo, pair12, pair34, input, note, wow, age, mix };
    static constexpr double kPlaces[4] { 1.0, 1.9, 2.75, 3.6 };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note) * kPlaces[last()], around()); }

private:
    struct Head { Glide open; dsp::OnePole worn; };

    double around() const noexcept { return 1.32 * std::pow (0.1 * value (intensity), 1.05); }
    int heads() const noexcept { return choice (pair12) | choice (pair34) << 2; }
    size_t last() const noexcept { for (size_t k = 4; k-- > 1;) if (heads() >> k & 1) return k; return 0; }

    void setup() override
    {
        const double fs = sampleRate();
        tape_.prepare (0.6 * kPlaces[3] * 1.15 * fs); motor_.prepare (fs); motor_.times (0.38, 0.55);
        flutter_.prepare (fs, 0.7, { { 0.55, 0.6 }, { 3.1, 0.35 }, { 9.4, 0.3 } });
        for (auto& h : head_) h.open.prepare (fs, 12.0);
        for (auto* g : { &fb_, &loud_, &dry_, &wet_, &in_ }) g->prepare (fs, 15.0);
        deep_.set (fs, 1500.0); surface_.setFactor (2); valve_.setFactor (2);
        bump_.set (fs, 105.0, 0.8); thin_.set (fs, 65.0); presence_.peak (fs, 3100.0, 0.8, 2.5);
        hiss_.prepare (fs, HeadShape::Out::flux);
    }
    void clear() noexcept override
    {
        tape_.clear(); flutter_.clear(); deep_.reset(); surface_.reset(); valve_.reset(); bump_.reset(); thin_.reset(); presence_.reset(); hiss_.clear();
        for (auto& h : head_) h.worn.reset();
        wait_.fill (0.0); at_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), seconds = 0.001 * timeMs (time, note), old = share (age);
        motor_.to (1.0 / seconds, now);
        flutter_.set (Unsteady::dial (share (wow)), now);
        int used = 0;
        constexpr double wear[4] { 1.0, 0.86, 0.93, 0.78 };
        const double bright = 11000.0 * std::pow (0.16, old) * std::clamp (std::pow (0.25 / seconds, 0.3), 0.6, 1.25); // a slow tape holds shorter waves
        for (size_t k = 0; k < 4; ++k)
        {
            const bool plays = (heads() >> k & 1) != 0; used += plays ? 1 : 0;
            head_[k].open.to (plays ? 1.0 : 0.0, now); head_[k].worn.set (fs, std::min (0.4 * fs, bright * wear[k]));
        }
        // Heads that play together share the way back, or the low notes of all would run away.
        fb_.to (around() / std::max (1, used), now);
        loud_.to (0.52 * std::pow (0.1 * value (echo), 1.5) / std::sqrt ((double) std::max (1, used)), now);
        in_.to (0.2 * value (input), now);
        dry_.to (dryGain (share (mix)), now); wet_.to (wetGain (share (mix)), now);
        hiss_.set (-26.0 + 26.0 * old);
    }
    static double fill (double v, double most) noexcept { const double a = v / most; return v / std::sqrt (1.0 + a * a); }
    void run (float* l, float* r, int n) noexcept override
    {
        const double tick = 1.0 / sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const double step = motor_.next() * (1.0 + flutter_.next (1.0)) * tick, gain = in_.next();
            tape_.advance (step);
            double w = 0.0;
            for (int k = 0; k < 4; ++k)
            {
                auto& h = head_[(size_t) k];
                const double open = h.open.next();
                if (open > 0.0) w += open * h.worn.low (tape_.play (k, kPlaces[k] - step * (Pen::kLag + 5.0)));
            }
            w = presence_.process (w); w = thin_.high (w + 0.4 * bump_.process (w).band);
            // One transistor for the echo: it leans to one side and gives way slowly.
            w = valve_.process (w, [] (double v) { const double a = 1.3 * v + 0.2; return (a / std::sqrt (1.0 + a * a) - 0.19611613513818404) * 0.8157; });

            const double x = gain * 0.5 * ((double) l[i] + r[i]), in = x + fb_.next() * w, low = deep_.low (in);
            const double high = surface_.process (1.9 * (in - low), [] (double v) { return fill (v, 0.40); }) / 1.9;
            // The oversampled layer is four samples late, and the deep one waits for it.
            const double deep = wait_[at_]; wait_[at_] = low; at_ = (at_ + 1) & 3;
            tape_.record (fill (deep, 0.75) + high + hiss_.next());

            const double out = loud_.next() * wet_.next() * w, dry = dry_.next() * gain;
            l[i] = (float) (dry * l[i] + out); r[i] = (float) (dry * r[i] + out);
        }
    }

    Track tape_;
    Motor motor_;
    Unsteady flutter_ { 0x5D588B65u };
    std::array<Head, 4> head_;
    dsp::OnePole deep_, thin_;
    dsp::Oversampler surface_, valve_;
    dsp::Svf bump_;
    dsp::Biquad presence_;
    Hiss hiss_;
    std::array<double, 4> wait_ {};
    size_t at_ = 0;
    Glide fb_, loud_, dry_, wet_, in_;
};
} // namespace

void addPlainLoop (Registry& r)
{
    EffectInfo i;
    i.id = "delay.quadloop"; i.name = "Plain Loop Echo";
    i.reference = "Roland RE-101 Space Echo";
    i.note = "A tape loop with bare controls, built after the published behavior on an engine of its own: a coating in two layers and heads that are worn differently. "
             "The machine has three playback heads; the fourth is an addition.";
    i.params = {
        timeParam ("time", "Repeat Rate", 55.0, 600.0, 300.0), knobParam ("intensity", "Intensity", 4.2), knobParam ("echo", "Echo Volume", 7.0),
        choiceParam ("pair12", "Heads 1-2", { "Off", "1", "2", "1+2" }, 1), choiceParam ("pair34", "Heads 3-4", { "Off", "3", "4", "3+4" }, 0),
        knobParam ("input", "Input Volume", 5.0), noteParam(), percentParam ("wow", "Wow and Flutter", 30.0), percentParam ("age", "Tape Age", 20.0), mixParam (58.0),
    };
    addBlock<PlainLoop> (r, i);
}
} // namespace mr::delay
