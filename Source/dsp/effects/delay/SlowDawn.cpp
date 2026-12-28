// Every note fades in without its pick, then echoes through an early converter whose
// memory bends for one pass when the time moves. Behind it each side turns the phase in three
// places of its own: Width moves those of the right side away from those of the left.
#include "Grit.h"
#include "Swell.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
class SlowDawn : public EchoBlock
{
public:
    enum Param { time, feedback, mix, swell, sens, bits, rate, modrate, moddepth, headroom, note, highcut, scale, level, width };
    static constexpr double kDepth = 0.004;         // seconds at Mod Depth 100
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Channel
    {
        Track memory;                               // a stored sample keeps its place; the clock moves all of them on
        GritStage grit;
        Cut high { Cut::Kind::high };
        std::array<dsp::OnePole, 3> bend;           // all-passes
        TimeGlide seconds;
        Glide sway;                          // deepest sweep, seconds
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_) { c.memory.prepare (2.6 * fs); c.grit.prepare (fs); c.high.prepare (fs); c.seconds.prepare (fs, 50.0, 1.0); c.sway.prepare (fs, 15.0); }
        apart_.prepare (fs / kFilterStep, 20.0); swell_.prepare (fs); fb_.prepare (fs, 10.0); balance_.prepare (fs); sweep_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.memory.clear(); c.grit.clear(); c.high.clear(); for (auto& b : c.bend) b.reset(); }
        count_ = 0;
        swell_.clear(); sweep_.clear();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), t = 0.001 * timeMs (time, note);
        for (int k = 0; k < 2; ++k)
        {
            auto& c = ch_[(size_t) k];
            const double seconds = std::round (std::max (0.001, t * (k == 0 ? 1.0 : share (scale))) * fs) / fs;
            c.seconds.to (seconds, now);
            c.grit.set (value (headroom), value (bits), value (rate), ! atMax (rate), now);
            c.high.set (value (highcut), ! atMax (highcut), now);
            c.sway.to (std::max (0.0, 0.95 * (seconds - (Track::kNearest + 2.0 + c.grit.lag()) / fs)), now);
        }
        swell_.set (value (swell), value (sens));
        fb_.to (share (feedback), now); balance_.set (share (mix), value (level), now);
        apart_.to (share (width), now); turn();
        sweep_.set (value (modrate), share (moddepth) * kDepth, now);
    }
    void turn() noexcept
    {
        constexpr double hz[3] { 210.0, 1150.0, 5200.0 };
        const double off = std::exp2 (1.7 * apart_.value());
        for (size_t b = 0; b < 3; ++b) { ch_[0].bend[b].set (sampleRate(), hz[b] / std::sqrt (off)); ch_[1].bend[b].set (sampleRate(), hz[b] * std::sqrt (off)); }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            if (apart_.moving() && --count_ <= 0) { count_ = kFilterStep; apart_.next(); turn(); }
            const double fb = fb_.next(), open = swell_.next (std::max (std::abs ((double) l[i]), std::abs ((double) r[i]))), swing[2] { sweep_.sine(), -sweep_.sine() };
            balance_.next(); sweep_.next();
            double heard[2] {};
            for (int k = 0; k < 2; ++k)
            {
                auto& c = ch_[(size_t) k];
                float& x = k == 0 ? l[i] : r[i];
                const double t = c.seconds.next(), in = open * x;   // the swell comes first, so the dry sound has it too
                c.memory.advance (1.0 / (t * fs));
                const double reach = c.sway.next(), early = c.grit.lag() / fs + std::clamp (swing[k], -reach, reach);
                const double w = c.high.process (c.memory.play (0, 1.0 - early / t));
                c.memory.record (c.grit.process (in + loopLimit (fb * w), in));
                double turned = w; for (auto& b : c.bend) turned = b.allpass (turned);
                x = (float) in; heard[k] = balance_.wet.value() * turned;
            }
            l[i] = (float) (balance_.dry.value() * l[i] + heard[0]); r[i] = (float) (balance_.dry.value() * r[i] + heard[1]);
        }
    }

    std::array<Channel, 2> ch_;
    Swell swell_;
    Glide fb_, apart_;
    int count_ = 0;
    Balance balance_;
    Sweep sweep_;
};
} // namespace

void addSlowDawn (Registry& r)
{
    EffectInfo i;
    i.id = "delay.swelldigital"; i.name = "Slow Dawn";
    i.reference = "Line 6 HX Vintage Swell";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "A new swell starts at a rise of 6 dB within 10 ms. The converter has no filter in front of it.";
    i.params = {
        timeParam ("time", "Time", 1.0, 2500.0, 450.0), feedbackParam (52.0), mixParam (50.0), timeParam ("swell", "Swell Time", 20.0, 2000.0, 350.0, 0.4),
        decibelParam ("sens", "Threshold", -60.0, -10.0, -38.0), { "bits", "Bit Depth", Unit::none, 4.0f, 24.0f, 12.0f }, hertzParam ("rate", "Sample Rate", 4000.0, 48000.0, 24000.0, 0.5),
        modRateParam(), modDepthParam (12.0), decibelParam ("headroom", "Headroom", -18.0, 18.0, 0.0), noteParam(), highCutParam (9000.0), scaleParam(), decibelParam ("level", "Level", -24.0, 12.0, 6.0),
        widthParam(),
    };
    addBlock<SlowDawn> (r, i);
}
} // namespace mr::delay
