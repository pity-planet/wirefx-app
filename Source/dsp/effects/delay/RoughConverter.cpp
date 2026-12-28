// Repeats through a converter whose word length and sample rate are free. Nothing in
// front of it keeps high tones from folding, nothing behind it takes the images away.
// Width lets the right converter run slower than the left one: what folds, folds elsewhere.
#include "Stage.h"
#include "Words.h"

namespace mr::delay
{
namespace
{
class RoughConverter : public EchoBlock
{
public:
    enum Param { time, feedback, mix, bits, rate, tone, headroom, modrate, moddepth, note, scale, level, width };
    static constexpr double kLongest = 4.0, kDepth = 0.004; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Channel
    {
        Words words;
        Cut tone { Cut::Kind::high };
        TimeGlide seconds;
        double quiet = 0.0; // samples since the input was louder than half a step
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_) { c.words.prepare ((kLongest + kDepth) * fs + 64.0); c.tone.prepare (fs); c.seconds.prepare (fs, 40.0, 1.0); }
        lag_.prepare (fs, 25.0);
        for (auto* g : { &fb_, &clean_ }) g->prepare (fs, 10.0);
        for (auto* g : { &rate_, &steps_, &ceiling_ }) g->prepare (fs, 20.0);
        balance_.prepare (fs); sweep_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.words.clear(); c.tone.clear(); c.quiet = 0.0; }
        sweep_.clear(); stepped_ = false;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        // At the end of its travel the converter runs with the host and holds nothing: the neutral setting.
        const bool full = atMax (rate);
        rate_.to (full ? 1.0 : std::min (1.0, value (rate) / fs), now); // ticks per sample
        clean_.to (full ? 1.0 : 0.0, now);
        steps_.to (value (bits) - 1.0, now);
        ceiling_.to (value (headroom), now); // dB
        const double least = (Words::kIn + Words::kAhead + 3.0 + 2.6 * fs / std::min (fs, (double) value (rate))) / fs, whole = 0.001 * timeMs (time, note);
        double shortest = 1.0e9;
        for (int c = 0; c < 2; ++c)
        {
            auto& q = ch_[(size_t) c];
            const double t = std::max (whole * (c == 0 ? 1.0 : share (scale)), full ? (Words::kIn + Words::kNearest + 2.0) / fs : least);
            // Whole samples, so that the neutral setting loses nothing in a loop that holds.
            q.seconds.to (std::round (t * fs) / fs, now);
            q.tone.set (value (tone), ! atMax (tone), now);
            shortest = std::min (shortest, t);
        }
        fb_.to (share (feedback), now);
        balance_.set (share (mix), value (level), now);
        lag_.to (0.22 * share (width), now);
        sweep_.set (value (modrate), std::clamp (share (moddepth) * kDepth, 0.0, 0.95 * (shortest - least)) * fs, now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), clean = clean_.next(), rate = rate_.next(), apart = lag_.next();
            if (steps_.moving() || ceiling_.moving() || i == 0)
            {
                top_ = dsp::dbToGain (ceiling_.next());
                step_ = top_ / std::exp2 (steps_.next());
            }
            balance_.next(); sweep_.next();
            const double swing[2] { sweep_.sine(), -sweep_.sine() };
            const bool steps = clean < 1.0;
            if (! steps && stepped_) for (auto& c : ch_) c.words.rest();
            stepped_ = steps;
            double heard[2] {};
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double pass = 1.0 / (q.seconds.next() * fs), words = c == 0 ? rate : rate * (1.0 - (1.0 - clean) * apart);
                double w = 0.0;
                if (clean > 0.0) w = clean * q.words.smooth (1.0 - (Words::kIn + 1.0 + swing[c]) * pass);
                if (steps) w += (1.0 - clean) * q.words.held (1.0 - (Words::kIn + 1.0 + Words::kAhead + swing[c]) * pass);
                w = q.tone.process (w);

                // While nothing is played, the remainder is cut off instead of rounded.
                // Rounding would keep a trail alive for ever at the height of one step.
                q.quiet = std::abs (x) > 0.5 * step_ ? 0.0 : q.quiet + 1.0;
                const bool playing = q.quiet < 0.05 * fs;
                q.words.write (x + loopLimit (fb * w), words, pass, [&] (double v)
                {
                    const double s = std::clamp (v, -top_, top_) / step_;
                    return step_ * (playing ? std::nearbyint (s) : std::trunc (s * (1.0 + 1.0e-7)));
                });
                heard[c] = balance_.wet.value() * w;
            }
            l[i] = (float) (balance_.dry.value() * l[i] + heard[0]); r[i] = (float) (balance_.dry.value() * r[i] + heard[1]);
        }
    }

    std::array<Channel, 2> ch_;
    Glide fb_, clean_, rate_, steps_, ceiling_, lag_;
    Balance balance_;
    Sweep sweep_;
    double top_ = 1.0, step_ = 1.0 / 2048.0;
    bool stepped_ = false;
};
} // namespace

void addRoughConverter (Registry& r)
{
    EffectInfo i;
    i.id = "delay.converter"; i.name = "Rough Converter";
    i.reference = "Line 6 HX Vintage Digital; Line 6 Lo Res Delay";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The converter sits in the loop, so noise and images grow with every repeat. At 48 kHz it runs with the host and only the rounding is left.";
    i.params = {
        timeParam ("time", "Time", 1.0, 4000.0, 320.0), feedbackParam (50.0), mixParam (38.0),
        { "bits", "Bit Depth", Unit::none, 4.0f, 24.0f, 8.0f, 1.0f, {} }, hertzParam ("rate", "Sample Rate", 4000.0, 48000.0, 9000.0, 0.5),
        hertzParam ("tone", "Tone", 500.0, 20000.0, 7000.0, 0.35), decibelParam ("headroom", "Headroom", -18.0, 18.0, 0.0),
        modRateParam(), modDepthParam (12.0), noteParam(), scaleParam(), levelParam(),
        widthParam (60.0),
    };
    addBlock<RoughConverter> (r, i);
}
} // namespace mr::delay
