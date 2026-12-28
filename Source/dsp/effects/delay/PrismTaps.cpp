// Six taps in a pattern, each through a band of its own.
#include "TapWork.h"

namespace mr::delay
{
namespace
{
class PrismTaps : public EchoBlock
{
public:
    enum Param { time, feedback, mix, pattern, mode, note, focus, spread, low, high, level };
    static constexpr int kTaps = 6;
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return 0.05 + loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    // Places within the time, in the order of the menu. The last one is where the pattern starts again.
    static constexpr std::array<std::array<double, kTaps>, 6> kPatterns { {
        { 1.0 / 6.0, 2.0 / 6.0, 3.0 / 6.0, 4.0 / 6.0, 5.0 / 6.0, 1.0 },
        { 3.0 / 12.0, 4.0 / 12.0, 7.0 / 12.0, 8.0 / 12.0, 11.0 / 12.0, 1.0 },      // long and short, 3 : 1
        { 2.0 / 9.0, 3.0 / 9.0, 5.0 / 9.0, 6.0 / 9.0, 8.0 / 9.0, 1.0 },            // 2 : 1
        { 0.34000, 0.57800, 0.74460, 0.86122, 0.94286, 1.0 },                      // each step 0.7 of the one before
        { 0.05714, 0.13878, 0.25540, 0.42200, 0.66000, 1.0 },                      // the same backwards
        { 3.0 / 16.0, 6.0 / 16.0, 8.0 / 16.0, 10.0 / 16.0, 12.0 / 16.0, 1.0 },     // strokes at 3, 6, 10 and 12 of 16, and the half
    } };
    static constexpr std::array<std::array<int, kTaps>, 4> kOrders { { { 0, 1, 2, 3, 4, 5 }, { 5, 4, 3, 2, 1, 0 }, { 0, 5, 1, 4, 2, 3 }, { 3, 0, 5, 1, 4, 2 } } };

    struct Channel
    {
        Line line;
        FadeTap loop;
        std::array<FadeTap, kTaps> tap;
        std::array<dsp::Svf, kTaps> band;
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& q : ch_)
        {
            q.line.prepare (4.0 * fs); q.loop.prepare (fs);
            for (auto& t : q.tap) t.prepare (fs);
        }
        for (auto& s : seat_) s.prepare (fs);
        for (auto& g : centre_) g.prepare (fs / kFilterStep, 20.0);
        q_.prepare (fs / kFilterStep, 20.0); fb_.prepare (fs, 10.0); balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& q : ch_) { q.line.clear(); for (auto& b : q.band) b.reset(); }
        count_ = 0;
    }
    void tune() noexcept
    {
        const double q = std::exp (q_.value());
        // A narrow band lets less of a chord through. The lift keeps the taps as loud as the dry sound.
        lift_ = 2.0 * std::sqrt (q) / q;            // the band output peaks at q
        for (size_t k = 0; k < kTaps; ++k) for (auto& c : ch_) c.band[k].set (sampleRate(), std::exp (centre_[k].value()), q);
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), samples = 0.001 * timeMs (time, note) * fs;
        const auto& places = kPatterns[(size_t) choice (pattern)];
        const auto& order = kOrders[(size_t) choice (mode)];
        const double from = std::log (value (low)), way = std::log (value (high)) - from;
        for (size_t k = 0; k < kTaps; ++k)
        {
            for (auto& q : ch_) q.tap[k].to (std::max (places[k] * samples - 1.0, (double) Line::kNearest), now);
            centre_[k].to (from + way * order[k] / (kTaps - 1.0), now);
            seat_[k].set (evenPower (kTaps), share (spread) * (2.0 * (double) k / (kTaps - 1.0) - 1.0), now);
        }
        for (auto& q : ch_) q.loop.to (samples - 1.0, now);
        q_.to (std::log (value (focus)), now); tune();
        fb_.to (share (feedback), now); balance_.set (share (mix), value (level), now);
    }
    bool moving() const noexcept
    {
        bool m = q_.moving();
        for (const auto& g : centre_) m = m || g.moving();
        return m;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (--count_ <= 0 && moving()) { count_ = kFilterStep; q_.next(); for (auto& g : centre_) g.next(); tune(); }
            const double fb = fb_.next();
            balance_.next();
            double w[2] {};
            for (size_t k = 0; k < kTaps; ++k)
            {
                seat_[k].next();
                seat_[k].add (lift_ * ch_[0].band[k].process (ch_[0].tap[k].read (ch_[0].line)).band,
                              lift_ * ch_[1].band[k].process (ch_[1].tap[k].read (ch_[1].line)).band, w[0], w[1]);
            }
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                q.line.write (x + loopLimit (fb * q.loop.read (q.line))); // without the bands: the pattern comes back whole
                x = (float) (balance_.dry.value() * x + balance_.wet.value() * w[c]);
            }
        }
    }

    std::array<Channel, 2> ch_;
    std::array<Seat, kTaps> seat_;
    std::array<Glide, kTaps> centre_;
    Glide q_, fb_;
    Balance balance_;
    double lift_ = 1.0;
    int count_ = 0;
};
} // namespace

void addPrismTaps (Registry& r)
{
    EffectInfo i;
    i.id = "delay.prism"; i.name = "Prism Taps";
    i.reference = "Line 6 HX Multi Pass";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Bands, patterns and the meaning of Band Order are our choice.";
    i.params = {
        timeParam ("time", "Time", 50.0, 4000.0, 800.0), feedbackParam (30.0), mixParam (39.0),
        choiceParam ("pattern", "Tap Pattern", { "Even", "Dotted", "Triplet", "Rush", "Slow Down", "Clave" }, 0),
        choiceParam ("mode", "Band Order", { "Up", "Down", "Zigzag", "Scattered" }, 0), noteParam(),
        { "focus", "Focus", Unit::ratio, 0.7f, 12.0f, 2.5f, 0.5f }, percentParam ("spread", "Tap Spread", 70.0),
        hertzParam ("low", "Lowest Band", 80.0, 1000.0, 250.0, 0.5), hertzParam ("high", "Highest Band", 1000.0, 8000.0, 4000.0, 0.5), levelParam(),
    };
    addBlock<PrismTaps> (r, i);
}
} // namespace mr::delay
