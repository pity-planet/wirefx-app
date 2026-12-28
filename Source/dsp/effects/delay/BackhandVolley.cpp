// Backward stretches that change sides: one on the left, the next on the right. What
// is played back goes into the line again and so comes out on the other side.
#include "Backward.h"
#include "Stage.h"

namespace mr::delay
{
namespace
{
class BackhandVolley : public EchoBlock
{
public:
    enum Param { time, feedback, mix, spread, voice, filter, movement, moddepth, note, modrate, level };
    static constexpr double kLongest = 2.0, kDepth = 0.004; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.002 * timeMs (time, note), share (feedback)); }

private:
    struct Side
    {
        Cut filter { Cut::Kind::high };
        DarkVoice dark { 3000.0 };
    };
    void setup() override
    {
        const double fs = sampleRate();
        line_.prepare (Backward::reach (kLongest * fs, fs) + 2.0 * kDepth * fs);
        for (auto& s : side_) { s.filter.prepare (fs); s.dark.prepare (fs); }
        back_.prepare (fs); picture_.prepare (fs);
        fb_.prepare (fs, 10.0); analog_.prepare (fs, 15.0); balance_.prepare (fs); sweep_.prepare (fs);
    }
    void clear() noexcept override
    {
        line_.clear(); back_.clear(); picture_.clear(); sweep_.clear();
        for (auto& s : side_) { s.filter.clear(); s.dark.clear(); }
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        back_.length (0.001 * timeMs (time, note) * fs); back_.loop (share (feedback));
        for (auto& s : side_) s.filter.set (20000.0 * std::pow (0.05, share (filter)), ! atMin (filter), now); // 20 kHz to 1 kHz
        fb_.to (share (feedback), now);
        analog_.to (choice (voice) == 1 ? 1.0 : 0.0, now);
        balance_.set (share (mix), value (level), now);
        picture_.set (share (spread), share (movement), now);
        sweep_.set (value (modrate), share (moddepth) * kDepth * fs, now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), analog = analog_.next();
            balance_.next(); sweep_.next();
            back_.step (line_, line_, false);
            double w[2];
            for (int s = 0; s < 2; ++s)
            {
                auto& q = side_[(size_t) s];
                w[s] = back_.read (line_, sweep_.depth() + sweep_.sine(), s);
                if (analog > 0.0) w[s] += analog * (q.dark.process (w[s]) - w[s]);
                w[s] = q.filter.process (w[s]);
            }
            line_.write (0.5 * ((double) l[i] + r[i]) + loopLimit (fb * (w[0] + w[1])));
            picture_.place (w[0], w[1]);
            l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * w[0]);
            r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * w[1]);
        }
    }

    Line line_;
    Backward back_;
    std::array<Side, 2> side_;
    Picture picture_;
    Glide fb_, analog_;
    Balance balance_;
    Sweep sweep_;
};
} // namespace

void addBackhandVolley (Registry& r)
{
    EffectInfo i;
    i.id = "delay.backhand"; i.name = "Backhand Volley";
    i.reference = "Darkglass Anagram Reverse Ping Pong";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Only the control list of the original is known. The Analog voice is a low-pass at 3 kHz with a soft curve, Movement lets the sides change places every five seconds.";
    i.params = {
        timeParam ("time", "Time", 60.0, 2000.0, 600.0), feedbackParam (30.0), mixParam (45.0), percentParam ("spread", "Stereo Image", 100.0),
        choiceParam ("voice", "Voice", { "Digital", "Analog" }, 0), percentParam ("filter", "Filter", 20.0), percentParam ("movement", "Movement", 0.0),
        modDepthParam (40.0), noteParam(), modRateParam(), levelParam(),
    };
    addBlock<BackhandVolley> (r, i);
}
} // namespace mr::delay
