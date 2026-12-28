// Clean echo behind which a slow filter sweep is cut into eight pieces and dealt out in
// another order on every turn. Width turns the sweep of the right side round: when the left
// filter is up, the right one is down.
#include "Lines.h"

namespace mr::delay
{
namespace
{
// The order of the pieces. They are taken in pairs of neighbours, and no pair is
// followed by the one that came after it: half of the sweep's joints stay whole.
class Deal
{
public:
    static constexpr int kPieces = 8;
    void clear() noexcept { noise_ = dsp::Noise (0x6C078965u); shuffle(); }
    void shuffle() noexcept
    {
        static constexpr int orders[8][4] { { 0, 2, 1, 3 }, { 0, 3, 2, 1 }, { 1, 3, 2, 0 }, { 1, 0, 3, 2 }, { 2, 0, 3, 1 }, { 2, 1, 0, 3 }, { 3, 1, 0, 2 }, { 3, 2, 1, 0 } };
        const int pick = std::clamp ((int) (8.0 * (0.5 + 0.5 * noise_.next())), 0, 7), shift = noise_.next() < 0.0 ? 0 : 1;
        for (int k = 0; k < kPieces; ++k) order_[(size_t) k] = (2 * orders[pick][k / 2] + k % 2 + shift) % kPieces;
    }
    int piece (int slot) const noexcept { return order_[(size_t) slot]; }

private:
    std::array<int, kPieces> order_ {};
    dsp::Noise noise_;
};

class SteppedFilter : public EchoBlock
{
public:
    enum Param { time, feedback, mix, speed, depth, note, reso, level, width };
    static constexpr double kLow = 300.0, kHigh = 3000.0; // Hz, the whole sweep
    static constexpr int kTune = 4;
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return 0.05 + loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Channel { Line line; FadeTap tap; dsp::Svf svf; };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_) { c.line.prepare (2.5 * fs); c.tap.prepare (fs); }
        for (auto* g : { &width_, &q_, &turned_ }) g->prepare (fs / kTune, 20.0);
        fb_.prepare (fs, 10.0); balance_.prepare (fs);
        glide_ = kTune / (0.004 * fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.line.clear(); c.svf.reset(); }
        deal_.clear(); phase_ = 0.0; count_ = 0; slot_ = 0; left_ = gap_ = 0.0; place_ = sweep (0.0);
    }
    // -1..1 over a turn of the uncut sweep, up and down again.
    static double sweep (double turn) noexcept { return -std::cos (2.0 * kPi * turn); }
    void aim() noexcept
    {
        const double at = phase_ * Deal::kPieces;
        const int slot = std::min ((int) at, Deal::kPieces - 1);
        const double wanted = sweep ((deal_.piece (slot) + (at - slot)) / Deal::kPieces);
        if (slot != slot_) { slot_ = slot; gap_ = place_ - wanted; left_ = 1.0; } // 4 ms from one piece to the next
        left_ = std::max (0.0, left_ - glide_);
        place_ = wanted + gap_ * left_;
        const double q = q_.value(), sides[2] { place_, place_ * (1.0 - 2.0 * turned_.value()) };
        for (size_t c = 0; c < 2; ++c) ch_[c].svf.set (sampleRate(), std::sqrt (kLow * kHigh) * std::pow (kHigh / kLow, 0.5 * width_.value() * sides[c]), q);
        lift_ = 1.4 / std::sqrt (q);
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        for (auto& c : ch_) c.tap.to (0.001 * timeMs (time, note) * fs - 1.0, now);
        width_.to (share (depth), now); q_.to (0.7 * std::pow (17.0, share (reso)), now);
        fb_.to (share (feedback), now); balance_.set (share (mix), value (level), now);
        turned_.to (share (width), now);
        if (now) { slot_ = 0; place_ = sweep (deal_.piece (0) / (double) Deal::kPieces); left_ = 0.0; aim(); }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double turn = value (speed) / sampleRate();
        for (int i = 0; i < n; ++i)
        {
            if (--count_ <= 0) { count_ = kTune; width_.next(); q_.next(); turned_.next(); aim(); }
            phase_ += turn;
            if (phase_ >= 1.0) { phase_ -= 1.0; deal_.shuffle(); slot_ = -1; }
            const double fb = fb_.next();
            balance_.next();
            double heard[2] {};
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double w = q.tap.read (q.line);
                q.line.write (x + loopLimit (fb * w));  // the filter stands behind the loop: peaks do not pile up
                heard[c] = balance_.wet.value() * lift_ * q.svf.process (w).band;
            }
            l[i] = (float) (balance_.dry.value() * l[i] + heard[0]); r[i] = (float) (balance_.dry.value() * r[i] + heard[1]);
        }
    }

    std::array<Channel, 2> ch_;
    Deal deal_;
    Glide width_, q_, fb_, turned_;
    Balance balance_;
    double phase_ = 0.0, place_ = 0.0, gap_ = 0.0, left_ = 0.0, glide_ = 0.1, lift_ = 1.0;
    int count_ = 0, slot_ = 0;
};
} // namespace

void addSteppedFilter (Registry& r)
{
    EffectInfo i;
    i.id = "delay.bubble"; i.name = "Stepped Filter Echo";
    i.reference = "Line 6 Bubble Echo";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Eight pieces between 300 Hz and 3 kHz, dealt in pairs; number, range and rule are our choice.";
    i.params = {
        timeParam ("time", "Time", 20.0, 2500.0, 375.0), feedbackParam (40.0), mixParam (43.0), hertzParam ("speed", "Speed", 0.05, 4.0, 0.75, 0.4, true),
        percentParam ("depth", "Depth", 70.0), noteParam(), percentParam ("reso", "Resonance", 60.0), levelParam(),
        widthParam (80.0),
    };
    addBlock<SteppedFilter> (r, i);
}
} // namespace mr::delay
