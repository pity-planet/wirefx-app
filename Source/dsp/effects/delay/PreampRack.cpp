// Studio rack of the early eighties: an input stage that colors everything, dry sound
// included, two memories on one swinging clock, and stepped filters in the loop. The right
// side may stand in another ratio, which makes the galloping dotted pattern.
#include "Tape.h"

namespace mr::delay
{
namespace
{
class PreampRack : public EchoBlock
{
public:
    enum Param { time, feedback, mix, preamp, modrate, moddepth, wave, right, lowcut, highcut, fbphase, phase, note, level };
    enum Wave { triangle, square, random, envelope };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note) * std::max (1.0, ratio()), share (feedback)); }

private:
    struct Side
    {
        Track memory;
        dsp::Oversampler stage;
        dsp::Biquad edge;
        dsp::OnePole low, high, block;
    };
    double ratio() const noexcept { constexpr double r[4] { 1.0, 4.0 / 3.0, 0.75, 2.0 / 3.0 }; return r[choice (right)]; }

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& s : side_) { s.memory.prepare (1.6 * fs); s.stage.setFactor (2); s.edge.highShelf (fs, 2200.0, 0.6, 2.5); s.block.set (fs, 22.0); }
        for (auto* g : { &drive_, &make_, &fb_, &sign_, &lows_, &highs_, &swing_ }) g->prepare (fs, 15.0);
        for (auto& g : time_) g.prepare (fs, 70.0);
        ease_.set (fs, 28.0); rise_ = 1.0 - std::exp (-1.0 / (0.006 * fs)); fall_ = 1.0 - std::exp (-1.0 / (0.180 * fs));
        lfo_.prepare (fs); balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { s.memory.clear(); s.stage.reset(); s.edge.reset(); s.low.reset(); s.high.reset(); s.block.reset(); }
        lfo_.reset(); ease_.reset(); follow_ = 0.0;
    }
    static constexpr double kLean = 0.28;           // a class A stage: one side gives way sooner
    static double bend (double v) noexcept { const double a = v + kLean; return a / std::sqrt (1.0 + a * a); }
    void update (bool now) noexcept override
    {
        const double seconds = 0.001 * timeMs (time, note);
        time_[0].to (seconds, now); time_[1].to (seconds * ratio(), now);
        // From nearly straight to well into the curve, as loud as it came for a peak of -12 dBFS.
        const double g = dsp::dbToGain (34.0 * share (preamp) - 14.0), probe = 0.25;
        drive_.to (g, now); make_.to (2.0 * probe / (bend (g * probe) - bend (-g * probe)), now);
        fb_.to (share (feedback) * (choice (fbphase) == 1 ? -1.0 : 1.0), now); sign_.to (choice (phase) == 1 ? -1.0 : 1.0, now);
        constexpr double lowHz[4] { 20.0, 125.0, 250.0, 500.0 }, highHz[4] { 17000.0, 8000.0, 4000.0, 2000.0 };
        lows_.to (choice (lowcut) > 0 ? 1.0 : 0.0, now); highs_.to (choice (highcut) > 0 ? 1.0 : 0.0, now);
        for (auto& s : side_)
        {
            if (choice (lowcut) > 0) s.low.set (sampleRate(), lowHz[choice (lowcut)]);
            if (choice (highcut) > 0) s.high.set (sampleRate(), highHz[choice (highcut)]);
        }
        const int w = choice (wave);
        lfo_.setShape (w == square ? dsp::Lfo::Shape::square : (w == random ? dsp::Lfo::Shape::sampleHold : dsp::Lfo::Shape::triangle)); lfo_.setRate (value (modrate));
        swing_.to (0.09 * share (moddepth) * share (moddepth), now);
        balance_.set (share (mix), value (level), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        const bool follows = choice (wave) == envelope;
        for (int i = 0; i < n; ++i)
        {
            const double drive = drive_.next(), make = make_.next(), fb = fb_.next(), lows = lows_.next(), highs = highs_.next();
            balance_.next();
            const double loud = std::min (1.0, 3.0 * std::max (std::abs (l[i]), std::abs (r[i])));
            follow_ += (loud > follow_ ? rise_ : fall_) * (loud - follow_);
            // The control voltage is a little lazy, so a square glides into its two pitches.
            const double lfo = lfo_.next(), pull = swing_.next() * ease_.low (follows ? follow_ : lfo), dry = balance_.dry.value(), wet = sign_.next() * balance_.wet.value();
            for (int c = 0; c < 2; ++c)
            {
                auto& s = side_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double in = s.block.high (make * s.stage.process (drive * s.edge.process (x), [] (double v) { return bend (v); }) - make * bend (0.0));
                const double step = (1.0 + (c == 0 ? pull : -pull)) / (time_[(size_t) c].next() * fs);
                s.memory.advance (step);
                double w = s.memory.play (0, 1.0);
                if (highs > 0.0) w += highs * (s.high.low (w) - w);
                if (lows > 0.0) w -= lows * s.low.low (w);
                s.memory.record (in + loopLimit (fb * w));
                x = (float) (dry * in + wet * w);
            }
        }
    }

    std::array<Side, 2> side_;
    std::array<Glide, 2> time_;
    Glide drive_, make_, fb_, sign_, lows_, highs_, swing_;
    dsp::Lfo lfo_;
    dsp::OnePole ease_;
    Balance balance_;
    double follow_ = 0.0, rise_ = 1.0, fall_ = 1.0;
};
} // namespace

void addPreampRack (Registry& r)
{
    EffectInfo i;
    i.id = "delay.preamprack"; i.name = "Preamp Rack";
    i.reference = "Korg SDD-3000";
    i.note = "An early digital rack: its input stage thickens the dry sound and the echo alike, the modulation bends the pitch of what is stored, and the filters bite again on every repeat. "
             "Our own design after the published controls and behavior.";
    i.params = {
        timeParam ("time", "Delay Time", 2.0, 1023.0, 375.0), feedbackParam (50.0), mixParam (38.0), percentParam ("preamp", "Preamp Drive", 60.0), hertzParam ("modrate", "Mod Speed", 0.05, 10.0, 0.45, 0.35, true), percentParam ("moddepth", "Mod Intensity", 25.0),
        choiceParam ("wave", "Waveform", { "Triangle", "Square", "Random", "Envelope" }, 0), choiceParam ("right", "Right Side", { "Same Time", "x 4/3", "x 3/4", "x 2/3" }, 1),
        choiceParam ("lowcut", "Low Cut", { "Off", "125 Hz", "250 Hz", "500 Hz" }, 1), choiceParam ("highcut", "High Cut", { "Off", "8 kHz", "4 kHz", "2 kHz" }, 1),
        choiceParam ("fbphase", "Feedback Phase", { "Normal", "Invert" }, 0), choiceParam ("phase", "Effect Phase", { "Normal", "Invert" }, 0), noteParam(), levelParam(),
    };
    addBlock<PreampRack> (r, i);
}
} // namespace mr::delay
