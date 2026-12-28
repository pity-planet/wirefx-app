// Deep Cavern: a chamber near the entrance, and behind it two tunnels that lead to each other.
//
//   in -> chamber: 4 delays around a Hadamard matrix, dies away four times as fast -> out
//            |
//            +-> tunnel left:  long delay, four all-passes, loss --+--> tunnel right -> ...
//            +-> tunnel right: long delay, four all-passes, loss --+--> tunnel left  -> ...
//
// The sound goes into the mountain and does not come back to the chamber. So there are two
// slopes, first the stone close by, then only the far rumble.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class Tunnels : public own::Engine
{
public:
    static constexpr const char* kOwn[1] {};
    static constexpr Curve kCurve { 6.5, 1.35, 250.0, 0.3, 2200.0 };
    static constexpr double kDepth = 0.45, kRate = 0.22, kLonger = 1.0, kLate = 0.7;
    static constexpr double kNear[4] { 31.3, 43.7, 57.1, 69.7 }, kFar[2] { 213.7, 241.3 }, kPass[2][4] { { 37.9, 61.3, 83.1, 109.7 }, { 41.3, 57.7, 89.9, 103.9 } }, kEntry[2][3] { { 5.9, 12.3, 21.7 }, { 6.7, 11.3, 23.1 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, v[4], y[2];
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.6f);
            for (int k = 0; k < 4; ++k) v[k] = stone_[k].run (near_[k].read());
            const float a = v[0] - v[2], b = v[1] - v[3];
            hadamard<4> (v);
            for (int k = 0; k < 4; ++k) near_[k].push (v[k] + 0.70710678f * (k & 2 ? -1.0f : 1.0f) * x[k & 1]);
            const float end[2] { far_[0].read(), far_[1].read() };
            for (int c = 0; c < 2; ++c)
            {
                float t = 0.75f * (c == 0 ? a : b) + (c == 0 ? end[1] : -end[0]), middle = 0.0f;
                for (int k = 0; k < 4; ++k) { t = pass_[c][k].pass (t, k & 1 ? -0.6f : 0.6f); if (k == 1) middle = t; }
                t = loss_[c].run (t); far_[c].push (t);
                y[c] = 0.62f * t + 0.45f * middle - 0.4f * far_[c].tap (0.39f);
            }
            outL[i] = 0.62f * a + y[0] - 0.25f * far_[1].tap (0.71f); outR[i] = 0.62f * b + y[1] - 0.25f * far_[0].tap (0.67f);
        }
    }

protected:
    void build() override
    {
        for (int k = 0; k < 4; ++k) add (near_[k], kNear[k], 0.15);
        for (int c = 0; c < 2; ++c) { add (far_[c], kFar[c], 0.8); for (int k = 0; k < 4; ++k) add (pass_[c][k], kPass[c][k], k % 2 ? 0.0 : 0.7); for (int k = 0; k < 3; ++k) add (entry_[c][k], kEntry[c][k]); }
    }
    void empty() noexcept override { for (auto& f : stone_) f.clear(); for (auto& f : loss_) f.clear(); }
    void design() noexcept override
    {
        fit (330.0);
        for (int k = 0; k < 4; ++k) { stone_[k].corners (fs_, now_.lowHz, 3200.0); stone_[k].set (0.001 * kNear[k] * scale_, 0.25 * now_.decay, 1.1, std::min (1.0, 1.4 * now_.high)); }
        for (int c = 0; c < 2; ++c) { double t = kFar[c]; for (double ms : kPass[c]) t += ms; lose (loss_[c], t); }
        even (0.98, 520.0);
    }

private:
    own::Line near_[4], far_[2], pass_[2][4], entry_[2][3];
    own::Loss stone_[4], loss_[2];
};
} // namespace

void addDeepCavern (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.deep-cavern"; i.name = "Deep Cavern"; i.reference = "Line 6 M9/M13 and Helix Legacy Cave";
    i.note = "Follows the published controls and description. A chamber near the entrance leads into two tunnels that lead to each other; the structure is our own.";
    i.params = { decay (0.2f, 25, 6.5f), predelay (20, 200, 20), knob::mix (30), toneKnob (5), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<own::Panel<Tunnels>> (r, i);
}
} // namespace mr::reverb
