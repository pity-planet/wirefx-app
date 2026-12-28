// Sky Wash: two beams of light through a very large space.
//
//   in L -> seven long all-passes, swept together by Intensity -+-> 4 delays, two all-passes each
//   in R -> seven more, swept Spread behind the left ones ------+      ^               |
//                                                                      +-- each line --+
//                                                          feeds two others and never itself
//
// The sweep in front bends the whole sound at once, slowly and widely; Modulation moves the
// delays behind it, each by itself. The matrix has only four entries that count per side, so
// what comes round has always changed its place.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class Beams : public own::Engine
{
public:
    static constexpr const char* kOwn[3] { "intensity", "spread", "speedrate" };
    static constexpr Curve kCurve { 8.0, 1.05, 250.0, 0.35, 3000.0 };
    static constexpr double kDepth = 0.4, kRate = 0.3, kLonger = 1.0, kLate = 0.9;
    static constexpr int kBeam = 7;
    static constexpr double kPass[2][kBeam] { { 13.7, 21.1, 30.7, 41.9, 55.3, 69.1, 84.7 }, { 14.9, 19.9, 32.3, 40.3, 57.1, 67.3, 87.1 } }, kWay[4] { 137.3, 151.7, 167.9, 183.1 }, kInner[4][2] { { 43.1, 71.3 }, { 37.9, 79.3 }, { 47.9, 63.7 }, { 33.1, 83.9 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, v[4], early[2];
            for (int c = 0; c < 2; ++c) { early[c] = 0.0f; for (int k = 0; k < kBeam; ++k) { x[c] = beam_[c][k].pass (x[c], k & 1 ? -blur_ : blur_); if (k == 4) early[c] = x[c]; } }
            for (int k = 0; k < 4; ++k) v[k] = loss_[k].run (inner_[k][1].pass (inner_[k][0].pass (way_[k].read(), 0.55f), -0.5f));
            outL[i] = 0.22f * early[0] + 0.75f * (v[0] - v[2]) + 0.4f * (way_[1].tap (0.37f) - inner_[3][1].tap (0.6f)); outR[i] = 0.22f * early[1] + 0.75f * (v[1] - v[3]) + 0.4f * (way_[2].tap (0.41f) - inner_[0][1].tap (0.55f));
            constexpr float h = 0.70710678f;
            way_[0].push (h * (v[1] + v[2]) + h * x[0]); way_[1].push (-h * (v[0] + v[3]) + h * x[1]);
            way_[2].push (h * (v[0] - v[3]) - h * x[0]); way_[3].push (h * (v[1] - v[2]) - h * x[1]);
        }
    }

protected:
    void build() override
    {
        for (int c = 0; c < 2; ++c) for (int k = 0; k < kBeam; ++k) add (beam_[c][k], kPass[c][k], 0.0, 1.35);
        for (int k = 0; k < 4; ++k) { add (way_[k], kWay[k], 1.1); add (inner_[k][0], kInner[k][0], 0.8); add (inner_[k][1], kInner[k][1]); }
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); turn_ = 0.0; }
    void design() noexcept override
    {
        fit (260.0); for (int k = 0; k < 4; ++k) lose (loss_[k], kWay[k] + kInner[k][0] + kInner[k][1]);
        blur_ = (float) (0.63 * now_.density); even (1.0, 275.0);
    }
    void move() noexcept override
    {
        if (now_.hold) return;
        turn_ += now_.own[2] * kGrid / fs_; turn_ -= std::floor (turn_);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < kBeam; ++k)
        {
            // 10 on Spread: the right side is half a turn behind.
            const double p = turn_ + 0.045 * k - (c ? 0.05 * now_.own[1] : 0.0), most = std::min (2.6, 0.55 / std::max (now_.own[2], 0.05));
            length ((size_t) (c * kBeam + k), kPass[c][k] + 0.01 * now_.own[0] * most * std::sin (2.0 * kPi * p), true);
        }
    }

private:
    own::Line beam_[2][kBeam], way_[4], inner_[4][2];
    own::Loss loss_[4];
    double turn_ = 0.0;
    float blur_ = 0.6f;
};
} // namespace

void addSkyWash (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.sky-wash"; i.name = "Sky Wash"; i.reference = "Line 6 Helix Searchlights";
    i.note = "Follows the published controls and description. Two swept chains of all-passes light up a very large space; the structure is our own.";
    i.params = { decay (1, 50, 8), percent ("modulation", "Modulation", 40), logParam ("speedrate", "Speed", Unit::hertz, 0.05f, 2, 0.3f, true), percent ("intensity", "Intensity", 50),
                 linear ("spread", "Spread", Unit::none, 0, 10, 5), knob::mix (40), predelay (0, 250, 0), diffusion (100), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<own::Panel<Beams>> (r, i);
}
} // namespace mr::reverb
