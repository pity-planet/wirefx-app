// Two lines that feed each other. The input enters the left one only, so the repeats
// go left, right, left; the right line may be shorter or longer than the left one.
#include "Stage.h"

namespace mr::delay
{
namespace
{
class Volley : public EchoBlock
{
public:
    enum Param { time, feedback, mix, offset, spread, voice, filter, movement, moddepth, note, modrate, lowcut, highcut, level };
    static constexpr double kLongest = 2.5, kDepth = 0.004; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note) * 0.5 * (1.0 + share (offset)), share (feedback)) + 0.001 * timeMs (time, note) * share (offset); }

private:
    struct Side
    {
        Line line;
        FadeTap tap;
        Cut filter { Cut::Kind::high }, low { Cut::Kind::low }, high { Cut::Kind::high };
        DarkVoice dark { 3000.0 };
    };
    void setup() override
    {
        const double fs = sampleRate();
        for (int k = 0; k < 2; ++k)
        {
            auto& s = side_[(size_t) k];
            s.line.prepare (((k == 0 ? 1.0 : 2.0) * kLongest + kDepth) * fs);
            s.tap.prepare (fs); s.filter.prepare (fs); s.low.prepare (fs); s.high.prepare (fs); s.dark.prepare (fs);
        }
        fb_.prepare (fs, 10.0); analog_.prepare (fs, 15.0); balance_.prepare (fs); sweep_.prepare (fs); picture_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { s.line.clear(); s.filter.clear(); s.low.clear(); s.high.clear(); s.dark.clear(); }
        sweep_.clear(); picture_.clear();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), samples = 0.001 * timeMs (time, note) * fs, least = Line::kNearest;
        const bool analog = choice (voice) == 1;
        double shortest = 1.0e9;
        for (int k = 0; k < 2; ++k)
        {
            auto& s = side_[(size_t) k];
            // The dark voice is a little late by itself; the line is that much shorter.
            const double t = std::max (samples * (k == 0 ? 1.0 : share (offset)) - 1.0 - (analog ? s.dark.lag() : 0.0), least);
            s.tap.to (t, now);
            s.filter.set (20000.0 * std::pow (0.05, share (filter)), ! atMin (filter), now); // 20 kHz to 1 kHz
            s.low.set (value (lowcut), ! atMin (lowcut), now);
            s.high.set (value (highcut), ! atMax (highcut), now);
            shortest = std::min (shortest, t);
        }
        fb_.to (share (feedback), now);
        analog_.to (analog ? 1.0 : 0.0, now);
        balance_.set (share (mix), value (level), now);
        picture_.set (share (spread), share (movement), now);
        sweep_.set (value (modrate), std::min (share (moddepth) * kDepth * fs, 0.95 * (shortest - least)), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), analog = analog_.next();
            balance_.next(); sweep_.next();
            const double swing = sweep_.sine();
            double w[2];
            for (int k = 0; k < 2; ++k)
            {
                auto& s = side_[(size_t) k];
                w[k] = s.tap.read (s.line, swing);
                if (analog > 0.0) w[k] += analog * (s.dark.process (w[k]) - w[k]);
                w[k] = s.high.process (s.low.process (s.filter.process (w[k])));
            }
            side_[0].line.write (0.5 * ((double) l[i] + r[i]) + loopLimit (fb * w[1]));
            side_[1].line.write (loopLimit (fb * w[0]));
            picture_.place (w[0], w[1]);
            l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * w[0]);
            r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * w[1]);
        }
    }

    std::array<Side, 2> side_;
    Picture picture_;
    Glide fb_, analog_;
    Balance balance_;
    Sweep sweep_;
};
} // namespace

void addVolley (Registry& r)
{
    EffectInfo i;
    i.id = "delay.volley"; i.name = "Volley";
    i.reference = "Line 6 HX Ping Pong; Darkglass Anagram Ping Pong Delay";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The Analog voice is a low-pass at 3 kHz with a soft curve. What Movement does in the original is not described; here the sides change places every five seconds.";
    i.params = {
        timeParam ("time", "Time", 10.0, 2500.0, 560.0), feedbackParam (50.0), mixParam (38.0), percentParam ("offset", "Offset", 100.0, 5.0, 200.0),
        percentParam ("spread", "Spread", 100.0), choiceParam ("voice", "Voice", { "Digital", "Analog" }, 1), percentParam ("filter", "Filter", 20.0),
        percentParam ("movement", "Movement", 0.0), modDepthParam (0.0), noteParam(), modRateParam(),
        hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35), highCutParam(), levelParam(),
    };
    addBlock<Volley> (r, i);
}
} // namespace mr::delay
