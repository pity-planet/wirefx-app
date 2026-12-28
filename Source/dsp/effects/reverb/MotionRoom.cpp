// Motion Room: three pairs of walls and the waves between them.
//
//   in -> first reflections of the room -> out, and on into the tail
//   tail: six waves, there and back along each of the three axes. In the middle of the room
//   they meet, and each hands a third of itself to all others; at the wall it turns round,
//   goes through two all-passes and loses what the wall takes.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class ThreeAxes : public own::Engine
{
public:
    static constexpr const char* kOwn[4] { "early" };
    static constexpr Curve kCurve { 0.8, 1.05, 250.0, 0.55, 5000.0 };
    static constexpr double kDepth = 0.3, kRate = 0.2, kLonger = 1.0, kLate = 0.09;
    static constexpr double kWave[6] { 63.7, 69.1, 52.3, 57.9, 41.3, 45.1 }, kRough[6][2] { { 7.1, 13.7 }, { 8.3, 12.1 }, { 6.1, 11.3 }, { 9.7, 14.9 }, { 5.3, 10.3 }, { 7.7, 15.7 } }, kEntry[2][2] { { 2.3, 5.9 }, { 2.7, 5.1 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, v[6], early[2] {};
            for (size_t c = 0; c < 2; ++c) { heard_[c].push (x[c]); for (int k = 0; k < kTaps; ++k) early[c] += level_[c][k] * (float) heard_[(size_t) (k % 3 == 2 ? 1 - c : c)].tap (at_[c][k]); }
            for (int c = 0; c < 2; ++c) { x[c] = 0.7f * x[c] + 0.5f * early[c]; for (auto& e : entry_[c]) x[c] = e.pass (x[c], dense_); }
            float sum = 0.0f;
            for (int k = 0; k < 6; ++k) { v[k] = loss_[k].run (rough_[k][1].pass (rough_[k][0].pass (wave_[k].read(), mesh_), -mesh_)); sum += v[k]; }
            sum *= 0.33333333f;
            outL[i] = first_ * early[0] + 0.6f * (v[0] - v[2] + v[4]) + 0.35f * wave_[3].tap (0.41f); outR[i] = first_ * early[1] + 0.6f * (v[1] + v[3] - v[5]) + 0.35f * wave_[2].tap (0.45f);
            for (int k = 0; k < 6; ++k) wave_[k ^ 1].push (v[k] - sum + 0.40824829f * (k % 5 < 2 ? 1.0f : -1.0f) * x[k & 1]);
        }
    }

protected:
    static constexpr int kTaps = 9;
    void build() override
    {
        for (int k = 0; k < 6; ++k) add (wave_[k], kWave[k], 0.3);
        for (int k = 0; k < 6; ++k) { add (rough_[k][0], kRough[k][0], 0.12); add (rough_[k][1], kRough[k][1]); }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 2; ++k) add (entry_[c][k], kEntry[c][k]);
        // Side walls, ceiling, back wall and the first corners of a room of 8 x 6 x 3 m, in ms.
        static constexpr double ms[2][kTaps] { { 4.7, 9.3, 13.1, 17.9, 21.7, 26.9, 31.1, 38.3, 44.9 }, { 5.9, 8.1, 14.3, 16.7, 23.3, 25.1, 33.7, 36.1, 47.3 } };
        for (size_t c = 0; c < 2; ++c) { heard_[c].prepare ((int) (0.05 * fs_)); for (int k = 0; k < kTaps; ++k) { at_[c][k] = (int) (0.001 * ms[c][k] * fs_); level_[c][k] = (float) ((k + (int) c) % 3 == 1 ? -1.0 : 1.0) * (float) (0.62 * std::pow (10.0, -0.012 * ms[c][k])); } }
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); for (auto& d : heard_) d.reset(); }
    void design() noexcept override
    {
        fit (95.0); for (int k = 0; k < 6; ++k) lose (loss_[k], kWave[k] + kRough[k][0] + kRough[k][1]);
        dense_ = (float) denser (0.05, 0.58, now_.density); mesh_ = (float) denser (0.15, 0.55, now_.density); first_ = (float) (0.016 * now_.own[0]); even (0.58, 75.0);
    }

private:
    own::Line wave_[6], rough_[6][2], entry_[2][2];
    own::Loss loss_[6];
    std::array<dsp::DelayLine, 2> heard_;
    int at_[2][kTaps] {};
    float level_[2][kTaps] {}, dense_ = 0.55f, mesh_ = 0.55f, first_ = 1.0f;
};
} // namespace

void addMotionRoom (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.motion-room"; i.name = "Motion Room"; i.reference = "Line 6 Helix Dynamic Room";
    i.note = "Follows the published controls, ranges and description. Waves run along the three axes of the room and meet in the middle; the structure is our own.";
    i.params = { logParam ("decay", "Decay", Unit::seconds, 0.1f, 3, 1.2f), predelay (0, 250, 0), percent ("early", "EarlyReflc", 60), damping (5000), diffusion (70), knob::mix (27),
                 logParam ("motrate", "Mot Rate", Unit::hertz, 0.02f, 2, 0.2f, true), lowFreq(), lowGain(), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<own::Panel<ThreeAxes>> (r, i);
}
} // namespace mr::reverb
