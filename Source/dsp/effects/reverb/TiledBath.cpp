// Tiled Bath: sixteen tiles, and waves that run between them.
//
// Four by four nodes, joined to their neighbours above, below, left and right, the edges to
// the opposite edges. What reaches a node from four sides leaves it on the same four, half
// of the sum less what came: nothing is lost. The joints are 2 to 15 ms long and none like
// another. All sixty-four waves are lost to the walls by two rows of small filters.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class SixteenTiles : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 0.9, 0.95, 250.0, 0.7, 6500.0 };
    static constexpr double kDepth = 0.4, kRate = 0.5, kLonger = 1.0, kLate = 0.08;
    static constexpr int kWaves = 64;
    static constexpr double kEntry[2][3] { { 1.3, 2.9, 5.3 }, { 1.7, 2.3, 5.9 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }; alignas (32) float v[kWaves];
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.58f);
            for (int k = 0; k < kWaves; ++k) v[k] = memory_[(size_t) (k * size_ + ((w_ - at_[k]) & (size_ - 1)))];
            for (int k = 0; k < kWaves; ++k) { dull_[k] = settled (dull_[k] + treble_ * (v[k] - dull_[k])); v[k] = high_[k] * v[k] + rest_[k] * dull_[k]; }
            float l = 0.0f, r = 0.0f;
            for (int t = 0; t < 16; ++t)
            {
                float* const q = v + 4 * t;
                q[0] += feed_[t] * x[t & 1]; q[2] -= feed_[t] * x[t & 1];
                const float s = 0.5f * (q[0] + q[1] + q[2] + q[3]);
                l += hear_[0][t] * s; r += hear_[1][t] * s;
                // Up, right, down, left: a wave that goes up arrives at the tile above from below.
                static constexpr int dx[4] { 0, 1, 0, 3 }, dy[4] { 3, 0, 1, 0 };
                for (int d = 0; d < 4; ++d)
                {
                    const int there = 4 * ((t / 4 + dy[d]) & 3) + ((t + dx[d]) & 3), k = 4 * there + ((d + 2) & 3);
                    memory_[(size_t) (k * size_ + (w_ & (size_ - 1)))] = s - q[d];
                }
            }
            ++w_; outL[i] = l; outR[i] = r;
        }
    }

protected:
    void build() override
    {
        size_ = 64; while (size_ < (int) (0.0165 * fs_)) size_ <<= 1;
        memory_.assign ((size_t) (size_ * kWaves), 0.0f);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) add (entry_[c][k], kEntry[c][k], 0.25);
        // Spread evenly from 1.8 to 15 ms, in an order that keeps like ones apart.
        for (int k = 0; k < kWaves; ++k) ms_[k] = 1.8 * std::pow (8.55, ((k * 27) % 64 + 0.5) / 64.0);
        for (int t = 0; t < 16; ++t) { feed_[t] = t % 5 < 2 ? 0.35f : 0.0f; hear_[0][t] = (t * 7) % 16 < 8 ? (t % 3 ? 0.5f : -0.5f) : 0.0f; hear_[1][t] = (t * 7) % 16 < 8 ? 0.0f : (t % 3 ? 0.5f : -0.5f); }
        treble_ = (float) (1.0 - std::exp (-2.0 * kPi * 5000.0 / fs_));
    }
    void empty() noexcept override { std::fill (memory_.begin(), memory_.end(), 0.0f); for (float& d : dull_) d = 0.0f; w_ = 0; }
    void design() noexcept override
    {
        fit (80.0);
        for (int k = 0; k < kWaves; ++k)
        {
            const double t = 0.001 * ms_[k] * scale_; at_[k] = std::clamp ((int) std::lround (t * fs_), 1, size_ - 1);
            const double m = std::pow (10.0, -3.0 * t / now_.decay), h = std::pow (10.0, -3.0 * t / (now_.decay * std::min (now_.high * now_.highHz / 6500.0, 1.0)));
            high_[k] = (float) h; rest_[k] = (float) (m - h);
        }
        even (1.65, 6.9);
    }

private:
    std::vector<float> memory_;
    own::Line entry_[2][3];
    alignas (32) float dull_[kWaves] {};
    alignas (32) float high_[kWaves] {};
    alignas (32) float rest_[kWaves] {};
    double ms_[kWaves] {};
    int at_[kWaves] {}, size_ = 64, w_ = 0;
    float feed_[16] {}, hear_[2][16] {}, treble_ = 0.5f;
};
} // namespace

void addTiledBath (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.tiled-bath"; i.name = "Tiled Bath"; i.reference = "Line 6 M9/M13 and Helix Legacy Tile";
    i.note = "Follows the published controls and description. Waves run between sixteen tiles joined to a net; the structure is our own.";
    i.params = { decay (0.2f, 4, 1.4f), predelay (20, 200, 20), knob::mix (30), toneKnob (5), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<own::Panel<SixteenTiles>> (r, i);
}
} // namespace mr::reverb
