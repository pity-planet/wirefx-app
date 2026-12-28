// Swirl Hall: a hall in which every echo passes a phaser on every turn.
//
//   in -> three all-passes -> 6 delays -> loss -> all-pass -> four swept corners -> shift -+
//                                ^                                                        |
//                                +----------------- one reflection <----------------------+
//
// The corners are first-order all-passes: they turn phases and take nothing. Swept in six
// phases they pull the resonances apart and together, more with every turn.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class SweptCorners : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 2.8, 1.05, 250.0, 0.5, 4500.0 };
    static constexpr double kDepth = 0.5, kRate = 0.8, kLonger = 1.0, kLate = 0.15;
    static constexpr double kWay[6] { 61.3, 73.9, 84.7, 97.9, 108.1, 121.3 }, kInner[6] { 19.3, 31.1, 23.9, 37.7, 16.7, 28.3 }, kEntry[2][3] { { 6.1, 14.9, 26.7 }, { 6.9, 13.7, 28.1 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, v[6], s = 0.0f;
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], dense_);
            for (int k = 0; k < 6; ++k)
            {
                float y = inner_[k].pass (loss_[k].run (way_[k].read()), mesh_);
                Sweep& w = sweep_[k]; w.a += w.step;
                for (int j = 0; j < 4; ++j) { const float o = w.z[j] - w.a * y; w.z[j] = settled (y + w.a * o); y = o; }
                v[k] = y; s += y;
            }
            s *= 0.33333333f;
            for (int k = 0; k < 6; ++k) way_[k].push (v[(k + 1) % 6] - s + 0.57735f * (k % 4 < 2 ? 1.0f : -1.0f) * x[k & 1]);
            outL[i] = 0.6f * (v[0] - v[2] + v[4]) + 0.35f * (inner_[1].tap (0.5f) - way_[5].tap (0.35f)); outR[i] = 0.6f * (v[1] - v[3] + v[5]) + 0.35f * (inner_[2].tap (0.5f) - way_[4].tap (0.39f));
        }
    }

protected:
    void build() override
    {
        for (int k = 0; k < 6; ++k) { add (way_[k], kWay[k], 0.35); add (inner_[k], kInner[k]); }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) add (entry_[c][k], kEntry[c][k]);
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); for (int k = 0; k < 6; ++k) { sweep_[k] = {}; sweep_[k].phase = k / 6.0; sweep_[k].a = -2.0f; } }
    void design() noexcept override
    {
        fit (145.0); for (int k = 0; k < 6; ++k) lose (loss_[k], kWay[k] + kInner[k]);
        dense_ = (float) denser (0.05, 0.62, now_.density); mesh_ = (float) denser (0.1, 0.55, now_.density); even (2.1, 118.0);
    }
    void move() noexcept override
    {
        for (int k = 0; k < 6; ++k)
        {
            Sweep& w = sweep_[k]; w.phase += now_.rate * (1.0 + 0.045 * k) * kGrid / fs_; w.phase -= std::floor (w.phase);
            const double hz = 900.0 * std::exp2 (2.0 * now_.depth * std::sin (2.0 * kPi * w.phase)), t = std::tan (kPi * hz / fs_); const auto a = (float) ((1.0 - t) / (1.0 + t));
            if (w.a < -1.0f) w.a = a;
            w.step = (a - w.a) / kGrid;
        }
    }

private:
    struct Sweep { double phase = 0.0; float a = 0.5f, step = 0.0f, z[4] {}; };
    own::Line way_[6], inner_[6], entry_[2][3];
    own::Loss loss_[6];
    Sweep sweep_[6];
    float dense_ = 0.6f, mesh_ = 0.55f;
};
} // namespace

void addSwirlHall (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.swirl-hall"; i.name = "Swirl Hall"; i.reference = "BOSS GT-100 and GT-1 MODULATE";
    i.note = "Follows the published controls and description. Every echo passes a slow phaser on every turn; the structure is our own.";
    i.params = { knob::time (3.4f), effectLevel (42), preDelay (500, 10), linear ("density", "Density", Unit::none, 0, 10, 7), modDepth (50),
                 logParam ("modrate", "Mod Rate", Unit::hertz, 0.1f, 3.0f, 0.8f, true),
                 logParam ("lowcut", "Low Cut", Unit::hertz, 20, 800, 20), logParam ("highcut", "High Cut", Unit::hertz, 630, 20000, 20000), percent ("direct", "Direct Level", 100) };
    addBlock<own::Panel<SweptCorners>> (r, i);
}
} // namespace mr::reverb
