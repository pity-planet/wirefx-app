// Motion Plate: waves that run round a plate in both directions.
//
//      +--> segment --> rib --> segment --> rib --> ... six of each --+
//      +------------------------------------------------------------->+   and the same back
//
// At every rib part of a wave goes on and the rest is thrown back into the wave that comes
// the other way; the two parts together have the energy of the whole. Each segment holds a
// delay and an all-pass. The tension of the sheet changes slowly, and all segments with it.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class BothWays : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 3.0, 0.9, 250.0, 0.55, 6500.0 };
    static constexpr double kDepth = 0.3, kRate = 0.25, kLonger = 1.0, kLate = 0.1;
    static constexpr int kRibs = 6;
    static constexpr double kWay[2][kRibs] { { 24.7, 29.3, 34.9, 39.7, 45.1, 51.7 }, { 26.3, 30.7, 33.1, 41.9, 43.7, 53.3 } }, kInner[2][kRibs] { { 7.3, 12.1, 9.1, 15.7, 10.9, 18.1 }, { 13.3, 8.3, 16.9, 11.7, 19.3, 9.9 } }, kEntry[2][4] { { 1.9, 3.1, 5.3, 8.7 }, { 1.7, 3.7, 4.9, 9.1 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        static constexpr float s[kRibs] { 0.62f, -0.55f, 0.68f, -0.6f, 0.52f, -0.66f }, c[kRibs] { 0.7846f, 0.8352f, 0.7332f, 0.8f, 0.8542f, 0.7513f };
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, on[kRibs], back[kRibs];
            for (int k = 0; k < 2; ++k) for (auto& e : entry_[k]) x[k] = e.pass (x[k], 0.62f);
            for (int k = 0; k < kRibs; ++k) { on[k] = loss_[0][k].run (inner_[0][k].pass (way_[0][k].read(), 0.52f)); back[k] = loss_[1][k].run (inner_[1][k].pass (way_[1][k].read(), -0.52f)); }
            outL[i] = 0.45f * (on[0] - on[2] + back[4] - back[1]) + 0.33f * (on[4] + back[5]) - 0.3f * way_[0][3].tap (0.43f);
            outR[i] = 0.45f * (on[1] - on[3] + back[3] - back[0]) + 0.33f * (on[5] + back[2]) - 0.3f * way_[1][4].tap (0.47f);
            // Rib k lies behind segment k of the way there and behind segment k + 1 of the way back.
            for (int k = 0; k < kRibs; ++k)
            {
                const int next = (k + 1) % kRibs; const float a = on[k], b = back[next], in = 0.40824829f * (k % 4 < 2 ? 1.0f : -1.0f) * x[k & 1];
                way_[0][next].push (c[k] * a + s[k] * b + in); way_[1][k].push (c[k] * b - s[k] * a + (k & 1 ? in : -in));
            }
        }
    }

protected:
    void build() override
    {
        for (int d = 0; d < 2; ++d) for (int k = 0; k < kRibs; ++k) add (way_[d][k], kWay[d][k] * 1.0, 0.45);
        for (int d = 0; d < 2; ++d) for (int k = 0; k < kRibs; ++k) add (inner_[d][k], kInner[d][k]);
        for (int d = 0; d < 2; ++d) for (int k = 0; k < 4; ++k) add (entry_[d][k], kEntry[d][k]);
    }
    void empty() noexcept override { for (auto& d : loss_) for (auto& f : d) f.clear(); turn_ = 0.0; }
    void design() noexcept override { fit (100.0); for (int d = 0; d < 2; ++d) for (int k = 0; k < kRibs; ++k) lose (loss_[d][k], kWay[d][k] + kInner[d][k]); even (1.55, 51.0); }
    void move() noexcept override { turn_ += 0.61 * now_.rate * kGrid / fs_; turn_ -= std::floor (turn_); pull_ = 0.008 * now_.depth * std::sin (2.0 * kPi * turn_); }

private:
    own::Line way_[2][kRibs], inner_[2][kRibs], entry_[2][4];
    own::Loss loss_[2][kRibs];
    double turn_ = 0.0;
};
} // namespace

void addMotionPlate (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.motion-plate"; i.name = "Motion Plate"; i.reference = "Line 6 Helix Dynamic Plate";
    i.note = "Follows the published controls, ranges and description. Waves run round the plate in both directions while its tension changes; the structure is our own.";
    i.params = { decay (0.1f, 45, 3.4f), damping (7000), logParam ("motrate", "Mot Rate", Unit::hertz, 0.02f, 3, 0.25f, true), percent ("motrange", "MotRange", 30), predelay (0, 250, 0), knob::mix (30),
                 lowFreq(), lowGain(), outLowCut(), outHighCut(), levelDb(), knob::trails(), infinite() };
    addBlock<own::Panel<BothWays>> (r, i);
}
} // namespace mr::reverb
