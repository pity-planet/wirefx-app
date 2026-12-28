// Open Hall: a large rectangular hall whose tail lives on a grid of three by three.
//
//   in -> twenty reflections of a 30 x 18 x 12 m hall -> out
//   in -> four all-passes -> 9 long delays -> loss -> reflect along the rows -> 9 all-passes
//                             ^                                                  |
//                             +------------ reflect along the columns <----------+
//
// Two small reflections do the work of one large matrix: after two rounds every place of
// the grid has reached every other one by several ways of unlike length.
#include "Panel.h"
#include "Walls.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class HallGrid : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 2.4, 1.15, 250.0, 0.5, 4000.0 };
    static constexpr double kDepth = 0.2, kRate = 0.5, kLonger = 1.0, kLate = 0.15;
    static constexpr Room kRoom { { 30, 18, 12 }, { 6, 8, 1.5 }, { { { 18, 8.6, 1.7 }, { 18, 9.4, 1.7 } } },
        { surface::plaster, surface::panel, surface::plaster, surface::plaster, surface::mixed (surface::wood, surface::seats, 0.55), surface::plaster } };
    static constexpr double kFar[9] { 49.3, 64.7, 83.9, 55.9, 74.3, 91.7, 60.1, 78.7, 97.3 }, kNear[9] { 11.3, 20.7, 32.9, 26.3, 14.1, 23.3, 17.9, 35.1, 29.9 }, kEntry[2][4] { { 5.3, 12.7, 21.1, 33.7 }, { 6.1, 11.9, 22.3, 31.3 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        const float* const in[2] { xl, xr }; float* const out[2] { outL, outR };
        walls_.process (in, out, n, 0.62f);
        static constexpr float a[9] { 1, 1, -1, -1, 1, 1, 1, -1, 1 }, b[9] { 1, -1, 1, 1, 1, -1, 1, 1, 1 };
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, v[9], l = 0.0f, r = 0.0f;
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], dense_);
            for (int k = 0; k < 9; ++k) { const float y = far_[k].read(); l += a[k] * y; r += b[k] * y; v[k] = loss_[k].run (y); }
            for (int k = 0; k < 9; k += 3) { const float s = 0.66666667f * (v[k] + v[k + 1] + v[k + 2]); for (int j = k; j < k + 3; ++j) v[j] = near_[j].pass (v[j] - s, mesh_); }
            for (int k = 0; k < 3; ++k) { const float s = 0.66666667f * (v[k] + v[k + 3] + v[k + 6]); for (int j = k; j < 9; j += 3) far_[j].push (v[j] - s + 0.33333333f * b[j] * x[j % 2]); }
            outL[i] += 0.95f * l; outR[i] += 0.95f * r;
        }
    }

protected:
    void build() override
    {
        walls_.prepare (fs_, kRoom, 20, 9000.0);
        for (int k = 0; k < 9; ++k) add (far_[k], kFar[k], k % 2 ? 0.32 : 0.45);
        for (int k = 0; k < 9; ++k) add (near_[k], kNear[k], k % 2 ? 0.0 : 0.25);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) add (entry_[c][k], kEntry[c][k]);
    }
    void empty() noexcept override { walls_.clear(); for (auto& f : loss_) f.clear(); }
    void design() noexcept override
    {
        fit (120.0); walls_.fade ({ now_.decay, now_.low, now_.lowHz, now_.high, now_.highHz }, kCurve);
        for (int k = 0; k < 9; ++k) lose (loss_[k], kFar[k] + kNear[k]);
        dense_ = (float) denser (0.1, 0.62, now_.density); mesh_ = (float) denser (0.2, 0.55, now_.density); even (0.9, 96.0);
    }

private:
    Reflections walls_;
    own::Line far_[9], near_[9], entry_[2][4];
    own::Loss loss_[9];
    float dense_ = 0.6f, mesh_ = 0.55f;
};
} // namespace

void addOpenHall (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.open-hall"; i.name = "Open Hall"; i.reference = "BOSS GT-1000 HALL1, GX-100 HALL S";
    i.note = "Follows the published controls, ranges and description. The reflections are those of a 30 x 18 x 12 m hall of our choice, the tail lives on a grid of nine delays; the structure is our own.";
    i.params = { knob::time (3.0f), effectLevel (43), tone(), density (7), preDelay (200, 10), modDepth (20), modRate() };
    studioRest (i.params);
    addBlock<own::Panel<HallGrid>> (r, i);
}
} // namespace mr::reverb
