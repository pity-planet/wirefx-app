// Big Space: two storeys. The bass has a hall of its own below the other one.
//
//   in -> split at 450 Hz -+-> high: six delays, an all-pass each, one reflection -> out
//                          +-> low, at a quarter of the rate: four delays, two all-passes
//                              each, Hadamard -> back to full rate -> out
//
// The lower storey is larger, and at the lower rate it costs next to nothing.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class TwoStoreys : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 4.5, 1.15, 220.0, 0.45, 4000.0 };
    static constexpr double kDepth = 0.4, kRate = 0.35, kLonger = 1.0, kLate = 0.15;
    static constexpr double kHigh[6] { 53.3, 64.9, 73.7, 86.1, 95.9, 109.3 }, kInner[6] { 17.9, 27.7, 21.1, 33.1, 14.3, 37.9 }, kEntry[2][4] { { 6.7, 13.9, 24.3, 38.1 }, { 7.3, 12.7, 25.9, 36.3 } };
    static constexpr double kDeep[4] { 87.1, 103.9, 127.3, 149.7 }, kDeepInner[4][2] { { 29.3, 47.9 }, { 37.1, 55.3 }, { 33.7, 61.9 }, { 41.3, 51.1 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, low[2], v[6];
            for (int c = 0; c < 2; ++c) { low[c] = split_[1].low (c, split_[0].low (c, x[c])); sum_[c] += 0.25f * low[c]; x[c] -= low[c]; for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.62f); }
            if (++count_ == 4) { count_ = 0; below(); sum_[0] = sum_[1] = 0.0f; }
            float s = 0.0f;
            for (int k = 0; k < 6; ++k) { v[k] = inner_[k].pass (loss_[k].run (high_[k].read()), 0.55f); s += v[k]; }
            s *= 0.33333333f;
            for (int k = 0; k < 6; ++k) high_[k].push (v[(k + 1) % 6] - s + 0.57735f * (k % 4 < 2 ? 1.0f : -1.0f) * x[k & 1]);
            const float part = 0.25f * (float) (count_ + 1);
            outL[i] = 0.62f * (v[0] - v[2] + v[4]) + 0.3f * high_[3].tap (0.36f); outR[i] = 0.62f * (v[1] - v[3] + v[5]) + 0.3f * high_[4].tap (0.41f);
            for (int c = 0; c < 2; ++c) { const float b = smooth_[1].low (c, smooth_[0].low (c, was_[c] + part * (is_[c] - was_[c]))); (c == 0 ? outL : outR)[i] += b; }
        }
    }

protected:
    void build() override
    {
        for (int k = 0; k < 6; ++k) { add (high_[k], kHigh[k], 0.5); add (inner_[k], kInner[k]); }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) add (entry_[c][k], kEntry[c][k]);
        for (auto& f : split_) f.set (fs_, 450.0);
        for (auto& f : smooth_) f.set (fs_, 1100.0);
        for (int k = 0; k < 4; ++k) { deep_[k].prepare ((int) (0.00025 * kDeep[k] * fs_) + 8); for (int j = 0; j < 2; ++j) deepInner_[k][j].prepare ((int) (0.00025 * kDeepInner[k][j] * fs_) + 8); }
    }
    void empty() noexcept override
    {
        for (auto& f : loss_) f.clear(); for (auto& f : split_) f.clear(); for (auto& f : smooth_) f.clear();
        for (int k = 0; k < 4; ++k) { deep_[k].reset(); for (auto& d : deepInner_[k]) d.reset(); }
        count_ = 0; for (int c = 0; c < 2; ++c) sum_[c] = is_[c] = was_[c] = 0.0f;
    }
    void design() noexcept override
    {
        fit (130.0);
        for (int k = 0; k < 6; ++k) lose (loss_[k], kHigh[k] + kInner[k]);
        for (int k = 0; k < 4; ++k)
        {
            const auto at = [this] (double ms) { return std::max (1, (int) std::lround (0.00025 * ms * scale_ * fs_)); };
            deepAt_[k] = at (kDeep[k]); for (int j = 0; j < 2; ++j) innerAt_[k][j] = at (kDeepInner[k][j]);
            deepGain_[k] = (float) std::pow (10.0, -0.003 * (kDeep[k] + kDeepInner[k][0] + kDeepInner[k][1]) * scale_ / (now_.decay * std::sqrt (now_.low)));
        }
        even (1.0, 105.0);
    }

private:
    // One sample of the lower storey.
    void below() noexcept
    {
        float v[4];
        for (int k = 0; k < 4; ++k)
        {
            float y = deepGain_[k] * (float) deep_[k].tap (deepAt_[k] - 1);
            for (int j = 0; j < 2; ++j) { const float d = (float) deepInner_[k][j].tap (innerAt_[k][j] - 1), w = y - 0.5f * d; deepInner_[k][j].push (settled (w)); y = d + 0.5f * w; }
            v[k] = y;
        }
        for (int c = 0; c < 2; ++c) was_[c] = is_[c];
        is_[0] = 0.9f * (v[0] - v[2]); is_[1] = 0.9f * (v[1] - v[3]);
        hadamard<4> (v);
        for (int k = 0; k < 4; ++k) deep_[k].push (settled (v[k] + 0.7071f * (k & 2 ? -1.0f : 1.0f) * sum_[k & 1]));
    }
    own::Line high_[6], inner_[6], entry_[2][4];
    own::Loss loss_[6];
    std::array<Corner, 2> split_, smooth_;
    dsp::DelayLine deep_[4], deepInner_[4][2];
    int deepAt_[4] { 1, 1, 1, 1 }, innerAt_[4][2] {}, count_ = 0;
    float deepGain_[4] {}, sum_[2] {}, is_[2] {}, was_[2] {};
};
} // namespace

void addBigSpace (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.big-space"; i.name = "Big Space"; i.reference = "Line 6 M9/M13 and Helix Legacy Hall and Ducking";
    i.note = "Follows the published controls and description. The bass has a hall of its own below the other one; Ducking at 0 is the hall type, about 70 the ducking type. The structure is our own.";
    i.params = { decay (0.2f, 20, 5.5f), predelay (20, 200, 20), knob::mix (30), percent ("ducking", "Ducking", 0), toneKnob (5), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<own::Panel<TwoStoreys>> (r, i);
}
} // namespace mr::reverb
