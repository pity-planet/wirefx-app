// Echo Chamber: eight ways through a stone chamber that never meet.
//
//   in -> two all-passes -> first reflections -+-> loop 1: delay, all-pass, all-pass, loss -+
//                                              +-> ...                                      +-> taps -> out
//                                              +-> loop 8: delay, all-pass, all-pass, loss -+
//
// There is no matrix. Each loop thickens by itself, for its two all-passes multiply its
// echoes on every turn, and four taps of each loop are spread over the two sides.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class EightWays : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 1.1, 1.1, 250.0, 0.6, 5000.0 };
    static constexpr double kDepth = 0.35, kRate = 0.4, kLonger = 1.0, kLate = 0.1;
    static constexpr double kWay[8] { 31.3, 35.9, 40.1, 44.3, 48.7, 53.9, 59.3, 64.1 }, kInner[8][2] { { 7.1, 17.9 }, { 11.9, 23.3 }, { 8.7, 19.1 }, { 13.1, 25.7 }, { 9.7, 21.1 }, { 14.9, 27.7 }, { 10.7, 18.5 }, { 12.7, 29.9 } }, kEntry[2][3] { { 2.9, 6.7, 11.3 }, { 3.7, 5.9, 12.1 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, l = 0.0f, r = 0.0f;
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.6f);
            for (int k = 0; k < 8; ++k)
            {
                const float sign = k & 2 ? -1.0f : 1.0f, side = k & 4 ? -1.0f : 1.0f;
                const float y = loss_[k].run (inner_[k][1].pass (inner_[k][0].pass (way_[k].read(), 0.58f), -0.55f));
                const float a = y + 0.5f * way_[k].tap (0.29f), b = 0.6f * inner_[k][1].tap (0.47f) + 0.5f * way_[k].tap (0.71f);
                (k & 1 ? r : l) += sign * a; (k & 1 ? l : r) += side * b;
                way_[k].push (y + 0.35355339f * sign * x[k & 1]);
            }
            outL[i] = l; outR[i] = r;
        }
    }

protected:
    void build() override
    {
        for (int k = 0; k < 8; ++k) { add (way_[k], kWay[k], 0.3); add (inner_[k][0], kInner[k][0], 0.12); add (inner_[k][1], kInner[k][1]); }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) add (entry_[c][k], kEntry[c][k]);
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); }
    void design() noexcept override { fit (100.0); for (int k = 0; k < 8; ++k) lose (loss_[k], kWay[k] + kInner[k][0] + kInner[k][1]); even (1.1, 76.0); }

private:
    own::Line way_[8], inner_[8][2], entry_[2][3];
    own::Loss loss_[8];
};
} // namespace

void addEchoChamber (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.echo-chamber"; i.name = "Echo Chamber"; i.reference = "Line 6 M9/M13 and Helix Legacy Room";
    i.note = "Follows the published controls and description. Eight separate ways through a stone chamber thicken by themselves; the structure is our own.";
    i.params = { decay (0.2f, 5, 1.6f), predelay (20, 200, 20), knob::mix (30), toneKnob (5), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<own::Panel<EightWays>> (r, i);
}
} // namespace mr::reverb
