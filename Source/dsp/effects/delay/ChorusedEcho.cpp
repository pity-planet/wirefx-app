// Clean echo with a chorus or vibrato behind the loop, on the repeats or on everything.
#include "Lines.h"

namespace mr::delay
{
namespace
{
class ChorusedEcho : public EchoBlock
{
public:
    enum Param { time, feedback, mix, modrate, moddepth, mode, note, scope, highcut, lowcut, scale, spread, level };
    static constexpr double kBase = 0.007, kDepth = 0.003; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)) + kBase + kDepth; }

private:
    struct Channel
    {
        Line line, voice;
        FadeTap tap;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            c.line.prepare (2.5 * fs); c.voice.prepare ((kBase + kDepth) * fs + 2.0);
            c.tap.prepare (fs); c.low.prepare (fs); c.high.prepare (fs);
        }
        fb_.prepare (fs, 10.0); balance_.prepare (fs); sweep_.prepare (fs);
        for (auto* g : { &vibrato_, &all_, &turn_ }) g->prepare (fs, 15.0);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.line.clear(); c.voice.clear(); c.low.clear(); c.high.clear(); }
        sweep_.clear();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), samples = 0.001 * timeMs (time, note) * fs;
        for (int c = 0; c < 2; ++c)
        {
            auto& q = ch_[(size_t) c];
            q.tap.to (std::max (samples * (c == 0 ? 1.0 : share (scale)) - 1.0, (double) Line::kNearest), now);
            q.low.set (value (lowcut), ! atMin (lowcut), now);
            q.high.set (value (highcut), ! atMax (highcut), now);
        }
        fb_.to (share (feedback), now);
        balance_.set (share (mix), value (level), now);
        sweep_.set (value (modrate), share (moddepth) * kDepth * fs, now);
        vibrato_.to (choice (mode) == 1 ? 1.0 : 0.0, now);
        all_.to (choice (scope) == 1 ? 1.0 : 0.0, now);
        turn_.to (0.5 * share (spread), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double base = kBase * sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), vibrato = vibrato_.next(), all = all_.next(), turn = turn_.next();
            balance_.next(); sweep_.next();
            const double dry = balance_.dry.value(), wet = balance_.wet.value();
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double w = q.high.process (q.low.process (q.tap.read (q.line)));
                q.line.write (x + loopLimit (fb * w));
                const double direct = dry * x, in = wet * w + all * direct;
                q.voice.write (in);
                const double v = q.voice.read (base + sweep_.sine (c == 0 ? 0.0 : turn));
                x = (float) (direct * (1.0 - all) + 0.5 * (1.0 - vibrato) * in + 0.5 * (1.0 + vibrato) * v);
            }
        }
    }

    std::array<Channel, 2> ch_;
    Glide fb_, vibrato_, all_, turn_;
    Balance balance_;
    Sweep sweep_;
};
} // namespace

void addChorusedEcho (Registry& r)
{
    EffectInfo i;
    i.id = "delay.chorale"; i.name = "Chorused Echo";
    i.reference = "Line 6 HX Mod/Chorus Echo; BOSS ME-90 Cho+Delay";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The chorus voice lies 7 ms behind and swings by up to 3 ms. How the BOSS pedal joins chorus and delay is not published.";
    i.params = {
        timeParam ("time", "Time", 10.0, 2500.0, 430.0), feedbackParam (38.0), mixParam (48.0),
        hertzParam ("modrate", "Mod Speed", 0.1, 8.0, 1.0, 0.4, true), modDepthParam (40.0), choiceParam ("mode", "Mode", { "Chorus", "Vibrato" }, 0),
        noteParam(), choiceParam ("scope", "Applies To", { "Repeats", "All" }, 0), highCutParam(), hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35),
        scaleParam(), percentParam ("spread", "Modulation Spread", 100.0), levelParam(),
    };
    addBlock<ChorusedEcho> (r, i);
}
} // namespace mr::delay
