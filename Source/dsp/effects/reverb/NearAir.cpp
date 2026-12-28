// Near Air: the air around an instrument, without any loop.
//
//   in -> four all-passes -> seven reflections a side -> out                         (early)
//                        -> four chains of three all-passes, side by side -> out    (late)
//
// An all-pass whose gain is just what sound loses in the time of its delay fades exactly
// like a room of that decay. Twelve of them, none feeding back into another, are the whole
// tail: it can neither ring nor flutter, for nothing goes round.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class NoLoop : public own::Engine
{
public:
    static constexpr const char* kOwn[2] { "size", "shape" };
    static constexpr Curve kCurve { 0.42, 1.0, 200.0, 0.7, 5000.0 };
    static constexpr double kDepth = 0.35, kRate = 0.3, kLonger = 1.3, kLate = 0.1;
    static constexpr double kPass[4][3] { { 13.3, 23.9, 41.9 }, { 15.1, 27.7, 37.3 }, { 11.7, 30.1, 45.1 }, { 17.3, 21.1, 48.7 } }, kEntry[2][4] { { 1.3, 3.1, 5.3, 8.9 }, { 1.7, 2.7, 5.9, 8.3 } }, kGap[4] { 2.1, 3.7, 5.9, 7.3 };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, first[2] {}, y[4];
            for (size_t c = 0; c < 2; ++c) { for (auto& e : entry_[c]) x[c] = e.pass (x[c], dense_); heard_[c].push (x[c]); for (int k = 0; k < kTaps; ++k) first[c] += level_[k] * (float) heard_[k % 3 == 1 ? 1 - c : c].tap (at_[c][k]); }
            const float e = early_.next(), t = late_.next();
            for (int k = 0; k < 4; ++k)
            {
                y[k] = dull_[(size_t) (k >> 1)].low (k & 1, (float) heard_[(size_t) (k & 1)].tap (gap_[k]));
                for (int j = 0; j < 3; ++j) y[k] = pass_[k][j].pass (y[k], (j + k) & 1 ? -gain_[k][j] : gain_[k][j]);
            }
            outL[i] = e * first[0] + t * (y[0] - y[2]); outR[i] = e * first[1] + t * (y[1] - y[3]);
        }
    }

protected:
    static constexpr int kTaps = 7;
    void build() override
    {
        for (int k = 0; k < 4; ++k) for (int j = 0; j < 3; ++j) add (pass_[k][j], kPass[k][j], j == 2 ? 0.3 : 0.12);
        for (int c = 0; c < 2; ++c) { heard_[(size_t) c].prepare ((int) (0.06 * fs_)); for (int k = 0; k < 4; ++k) add (entry_[c][k], kEntry[c][k]); }
        early_.prepare (fs_, 25.0); late_.prepare (fs_, 25.0);
        for (int k = 0; k < kTaps; ++k) level_[k] = (float) ((k % 4 == 2 ? -0.62 : 0.62) * std::pow (0.86, k));
    }
    void empty() noexcept override { for (auto& d : heard_) d.reset(); for (auto& d : dull_) d.clear(); quick_ = true; }
    void design() noexcept override
    {
        static constexpr double metres[3] { 8.0, 10.0, 12.0 }, ms[2][kTaps] { { 3.1, 7.7, 11.9, 17.3, 22.1, 29.9, 36.7 }, { 4.3, 6.1, 13.7, 15.9, 24.7, 27.1, 38.9 } };
        const double room = metres[std::clamp ((int) (now_.own[0] + 0.5), 0, 2)] / 12.0, last = now_.decay * room;
        scale_ = room;
        for (int k = 0; k < 4; ++k) { gap_[k] = (int) (0.001 * kGap[k] * room * fs_); for (int j = 0; j < 3; ++j) gain_[k][j] = (float) std::pow (10.0, -0.003 * kPass[k][j] * room / last); }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < kTaps; ++k) at_[c][k] = (int) (0.001 * ms[c][k] * room * fs_);
        for (auto& d : dull_) d.set (fs_, std::min (now_.highHz, 0.45 * fs_));
        dense_ = (float) denser (0.0, 0.55, now_.density);
        // Shape goes from the first reflections alone to the tail alone, at the same energy.
        const double angle = 0.25 * kPi * (1.0 + 0.01 * now_.own[1]); early_.set (std::cos (angle)); late_.set (1.35 * std::sin (angle));
        even (0.6, 1.0e5);                             // nothing piles up here
    }
    void move() noexcept override { for (auto* g : { &early_, &late_ }) { if (quick_) g->snap(); g->tick(); } quick_ = false; }

private:
    own::Line pass_[4][3], entry_[2][4];
    std::array<dsp::DelayLine, 2> heard_;
    std::array<Corner, 2> dull_;
    Glide early_, late_;
    int at_[2][kTaps] {}, gap_[4] {};
    float level_[kTaps] {}, gain_[4][3] {}, dense_ = 0.5f;
    bool quick_ = true;
};
} // namespace

void addNearAir (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.near-air"; i.name = "Near Air"; i.reference = "Line 6 Helix Dynamic Ambience";
    i.note = "Follows the published controls and description. The tail comes from all-passes side by side, nothing goes round; the structure and the decay of each size are our own.";
    i.params = { choices ("size", "Room Size", { "8 m", "10 m", "12 m" }, 2), linear ("shape", "Shape", Unit::percent, -100, 100, 40), knob::mix (25), damping (7000), diffusion (70), predelay (0, 250, 0),
                 outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<own::Panel<NoLoop>> (r, i);
}
} // namespace mr::reverb
