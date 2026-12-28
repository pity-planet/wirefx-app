// Up to four more takes of the same part. Each has its own timing, drawn again when a
// new note is struck, and strays from it slowly; none of them sweeps.
#include "Movement.h"

namespace mr::modulation
{
namespace
{
using namespace movement;

// Tells a new note by how far a quick follower gets ahead of a slow one.
class StrikeFinder
{
public:
    void prepare (double sampleRate) noexcept
    {
        quick_.prepare (sampleRate); quick_.set (0.5, 12.0);
        slow_.prepare (sampleRate); slow_.set (40.0, 160.0);
        rest_ = (int) (0.07 * sampleRate);
        reset();
    }
    void reset() noexcept { quick_.reset(); slow_.reset(); wait_ = 0; }
    void setAhead (double decibels) noexcept { ahead_ = dsp::dbToGain (decibels); }
    bool push (double x) noexcept // digital level
    {
        const double a = quick_.process (std::abs (x)), b = slow_.process (std::abs (x));
        if (wait_ > 0) { --wait_; return false; }
        if (a < 0.0015 || a < ahead_ * b) return false;
        wait_ = rest_;
        return true;
    }
private:
    dsp::Envelope quick_, slow_;
    double ahead_ = 2.0;
    int rest_ = 0, wait_ = 0;
};

class LooseDouble : public ModEffect
{
public:
    enum Param { voices, slop, dryLevel, wetLevel, sense, timing, source, width, highcut };
    explicit LooseDouble (const EffectInfo& i) : ModEffect (i, 1) {}

private:
    static constexpr int kTakes = 4;
    static constexpr double kDrawn = 0.15, kStray = 0.10; // shares of Timing at full Slop: 25 % together
    static constexpr double kCents = 8.0;                 // fastest straying at full Slop

    struct Take
    {
        Jump place;
        SlowNoise pull;
        double draw = 0.0, stray = 0.0;                   // both -1 to 1
    };

    void build() override
    {
        for (auto& l : line_) l.prepare ((int) (0.070 * fs()));
        for (size_t v = 0; v < kTakes; ++v) { take_[v].place.prepare (fs(), 20.0); take_[v].pull.prepare (fs(), 0.6, 0x4D21u + 977u * (uint32_t) v); }
        strike_.prepare (fs());
        for (auto& h : band_) h.prepare (fs());
        for (auto& v : gain_) for (auto& g : v) g.seconds (fs(), 0.012);
        dry_.seconds (fs(), 0.012);
    }
    void clear() noexcept override
    {
        for (auto& l : line_) l.reset();
        for (auto& h : band_) h.reset();
        for (size_t v = 0; v < kTakes; ++v) for (size_t s = 0; s < 2; ++s) gain_[v][s].snap (wanted_[v][s]);
        dry_.snap (wantedDry_);
        strike_.reset();
        random_ = dsp::Noise (0x5EEDu);
        doubled_ = 0.0;
        used_ = value (timing); usedSlop_ = value (slop) / 100.0;
        for (auto& t : take_) { t.pull.reset(); t.stray = 0.0; t.draw = random_.next(); t.place.snap (delayOf (t)); }
    }
    double delayOf (const Take& t) const noexcept { return std::max (1.0, 0.001 * used_ * fs() * (1.0 + usedSlop_ * (kDrawn * t.draw + kStray * t.stray))); }

    void dials() noexcept override
    {
        const int n = picked (voices) + 1;
        const double spread = value (width) / 100.0, high = target (wetLevel), dry = target (dryLevel);
        const double share = (high <= -59.99 ? 0.0 : dsp::dbToGain (high)) / std::sqrt ((double) n);
        for (int v = 0; v < kTakes; ++v)
        {
            // From one side to the other in equal steps; a single take stays in the middle.
            const Place p (n == 1 ? 0.0 : spread * (2.0 * v / (n - 1) - 1.0));
            wanted_[(size_t) v] = { v < n ? share * p.left : 0.0, v < n ? share * p.right : 0.0 };
        }
        wantedDry_ = dry <= -59.99 ? 0.0 : dsp::dbToGain (dry);
        strike_.setAhead (15.0 - 11.5 * value (sense) / 100.0);
        for (auto& h : band_) h.set (20.0, value (highcut));
    }
    void frame (double& l, double& r) noexcept override
    {
        line_[0].push (l); line_[1].push (r);
        // A new note arrives, and while it is still on its way through the line the takes
        // change places. A turned dial does the same.
        const double listen = picked (source) == 0 ? 0.5 * (l + r) : doubled_;
        const bool struck = strike_.push (listen / kFullScaleVolts);
        const bool turned = std::abs (value (timing) - used_) > 0.02 * used_ || std::abs (value (slop) / 100.0 - usedSlop_) > 0.02;
        const bool idle = ! take_[0].place.busy();
        const bool jump = idle && (struck || turned);
        if (jump) { used_ = value (timing); usedSlop_ = value (slop) / 100.0; }

        double a = 0.0, b = 0.0;
        const double fastest = (centsToRatio (kCents) - 1.0) * 1000.0 / (kStray * used_ * fs()); // in shares of the stray, per sample
        for (size_t v = 0; v < kTakes; ++v)
        {
            Take& t = take_[v];
            if (struck && idle) t.draw = random_.next();
            if (jump) t.place.to (delayOf (t));
            // Pulled about at random, and back the harder the further it is out: it cannot
            // leave its range, nor bend the pitch by more than kCents.
            const double was = t.stray;
            t.stray += fastest * std::clamp (t.pull.next() - t.stray * t.stray * t.stray, -1.0, 1.0);
            if (! t.place.busy()) t.place.drift (0.001 * used_ * fs() * usedSlop_ * kStray * (t.stray - was));
            const double toLeft = gain_[v][0].next (wanted_[v][0]), toRight = gain_[v][1].next (wanted_[v][1]);
            if (toLeft + toRight > 1.0e-7)
            {
                a += toLeft * t.place.next ([this] (double d) noexcept { return line_[0].read (d); });
                b += toRight * t.place.next ([this] (double d) noexcept { return line_[1].read (d); });
            }
            t.place.advance();
        }
        doubled_ = 0.5 * (a + b);
        const double dry = dry_.next (wantedDry_);
        l = dry * l + band_[0].process (a);
        r = dry * r + band_[1].process (b);
    }

    std::array<dsp::DelayLine, 2> line_;
    std::array<Take, kTakes> take_;
    StrikeFinder strike_;
    std::array<parts::WetBand, 2> band_;
    std::array<std::array<Lag, 2>, kTakes> gain_;
    std::array<std::array<double, 2>, kTakes> wanted_ {};
    Lag dry_;
    dsp::Noise random_;
    double wantedDry_ = 1.0, used_ = 18.0, usedSlop_ = 0.4, doubled_ = 0.0;
};
} // namespace

void addLooseDouble (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.take-doubler";
    i.name = "Loose Double";
    i.method = Method::behavioural;
    i.note = "Follows the published control names; timing, scatter and the detector are our own. At full Slop every new note draws a timing within 15 % of Timing, and each take strays by another 10 % at no more than 8 cents. "
             "One take stays in the middle, more are spread from side to side. What Source means in the original is not documented; here it is what the detector of new notes listens to. Levels at -60 dB are off. Timing and Width are additions.";
    i.params = {
        choice ("voices", "Doubles", { "1", "2", "3", "4" }, 0),
        percent ("slop", "Slop", 40.0f),
        decibels ("dry", "Dry Level", -60.0f, 6.0f, -1.0f),
        decibels ("wet", "Wet Level", -60.0f, 6.0f, -3.0f),
        percent ("sense", "Sensitivity", 50.0f),
        dial ("timing", "Timing", Unit::milliseconds, 5.0f, 50.0f, 18.0f, 1.0f, true),
        choice ("source", "Source", { "Input", "Doubles" }, 0),
        percent ("width", "Width", 100.0f),
        hertz ("highcut", "High Cut", 500.0f, 20000.0f, 12000.0f, 0.348f, false),
    };
    addBlock<LooseDouble> (r, i);
}
} // namespace mr::modulation
