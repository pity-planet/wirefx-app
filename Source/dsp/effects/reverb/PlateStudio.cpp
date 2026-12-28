// Studio Plate: a plate that gets dense quickly, because its matrix takes time.
//
//   in -> five all-passes -> 8 delays -> loss -> Hadamard -> 8 very short delays -> Hadamard -+
//                                ^                                                              |
//                                +--------------------------------------------------------------+
//
// Each echo that enters the two matrices leaves them as sixty-four, none at the same time as
// another. No all-pass is needed in the loop, and nothing in it can ring by itself.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class SlowMatrix : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 1.6, 0.95, 250.0, 0.55, 5500.0 };
    static constexpr double kDepth = 0.45, kRate = 0.7, kLonger = 1.0, kLate = 0.1;
    static constexpr double kWay[8] { 29.7, 34.3, 39.1, 43.9, 49.3, 55.1, 61.7, 68.9 }, kInside[8] { 0.9, 2.3, 4.3, 6.7, 9.1, 11.9, 14.3, 17.9 }, kEntry[2][5] { { 1.3, 2.9, 4.7, 7.9, 13.1 }, { 1.7, 2.3, 5.3, 8.3, 12.1 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, v[8], w[8];
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.66f);
            for (int k = 0; k < 8; ++k) v[k] = loss_[k].run (way_[k].read());
            hadamard<8> (v);
            for (int k = 0; k < 8; ++k) { w[k] = inside_[k].read(); inside_[k].push (v[k]); }
            outL[i] = 0.38f * (w[0] - w[3] + w[4] + w[7]) + 0.34f * (v[1] - v[6]); outR[i] = 0.38f * (w[1] + w[2] - w[5] + w[6]) + 0.34f * (v[2] - v[5]);
            hadamard<8> (w);
            for (int k = 0; k < 8; ++k) way_[k].push (w[k] + 0.35355339f * (k & 2 ? -1.0f : 1.0f) * x[k & 1]);
        }
    }

protected:
    void build() override
    {
        for (int k = 0; k < 8; ++k) add (way_[k], kWay[k], 0.35);
        for (int k = 0; k < 8; ++k) add (inside_[k], kInside[k], k > 3 ? 0.12 : 0.0);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 5; ++k) add (entry_[c][k], kEntry[c][k]);
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); }
    void design() noexcept override { fit (80.0); for (int k = 0; k < 8; ++k) lose (loss_[k], kWay[k] + 8.4); even (2.14, 56.0); }

private:
    own::Line way_[8], inside_[8], entry_[2][5];
    own::Loss loss_[8];
};
} // namespace

void addStudioPlate (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.studio-plate"; i.name = "Studio Plate"; i.reference = "Line 6 M9/M13 and Helix Legacy Plate";
    i.note = "Follows the published controls and description. Very short delays inside the mixing make it dense at once; the structure is our own.";
    i.params = { decay (0.2f, 8, 2.4f), predelay (20, 200, 20), knob::mix (30), toneKnob (5), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<own::Panel<SlowMatrix>> (r, i);
}
} // namespace mr::reverb
