// Motion Hall: a hall whose walls turn.
//
//   in -> two all-passes -> 8 delays -> loss -> 8 all-passes -> four turning pairs -> Hadamard -+
//                              ^                                                                |
//                              +----------------------------------------------------------------+
//
// Each pair of ways is a small rotation whose angle swings slowly. So the resonances of the
// hall wander all the time while every single echo keeps its place and its pitch.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class TurningWalls : public own::Engine
{
public:
    static constexpr const char* kOwn[4] { "size" };
    static constexpr Curve kCurve { 3.0, 1.1, 250.0, 0.5, 4500.0 };
    static constexpr double kDepth = 0.35, kRate = 0.23, kLonger = 1.0, kLate = 0.15;
    static constexpr double kWay[8] { 59.9, 68.3, 75.1, 83.9, 91.3, 99.7, 109.1, 118.9 }, kInner[8] { 13.1, 23.9, 17.3, 31.7, 14.9, 27.1, 20.3, 34.9 }, kEntry[2][4] { { 4.9, 9.7, 17.1, 28.9 }, { 5.3, 8.9, 18.3, 27.7 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, v[8];
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], dense_);
            for (int k = 0; k < 8; ++k) v[k] = inner_[k].pass (loss_[k].run (way_[k].read()), mesh_);
            outL[i] = 0.48f * (v[0] - v[2] + v[4] - v[6]) + 0.3f * (inner_[1].tap (0.5f) - way_[5].tap (0.31f)); outR[i] = 0.48f * (v[1] - v[3] + v[5] - v[7]) + 0.3f * (inner_[2].tap (0.5f) - way_[6].tap (0.29f));
            for (int p = 0; p < 4; ++p)
            {
                Pair& t = pair_[p]; const float a = v[2 * p], b = v[2 * p + 1];
                v[2 * p] = t.c * a - t.s * b; v[2 * p + 1] = t.s * a + t.c * b; t.c += t.dc; t.s += t.ds;
            }
            hadamard<8> (v);
            for (int k = 0; k < 8; ++k) way_[k].push (v[k] + 0.35355339f * (k & 2 ? -1.0f : 1.0f) * x[k & 1]);
        }
    }

protected:
    void build() override
    {
        for (int k = 0; k < 8; ++k) add (way_[k], kWay[k], 0.4);
        for (int k = 0; k < 8; ++k) add (inner_[k], kInner[k]);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) add (entry_[c][k], kEntry[c][k]);
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); for (int p = 0; p < 4; ++p) pair_[p] = { 0.27 * p }; }
    void design() noexcept override
    {
        static constexpr double sizes[3] { 0.5, 0.75, 1.0 };
        fit (130.0); scale_ = std::min (scale_, sizes[std::clamp ((int) (now_.own[0] + 0.5), 0, 2)]);
        for (int k = 0; k < 8; ++k) lose (loss_[k], kWay[k] + kInner[k]);
        dense_ = (float) denser (0.05, 0.62, now_.density); mesh_ = (float) denser (0.1, 0.55, now_.density); even (1.6, 111.0);
    }
    void move() noexcept override
    {
        for (int p = 0; p < 4; ++p)
        {
            Pair& t = pair_[p];
            t.phase += now_.rate * (1.0 + 0.19 * p) * kGrid / fs_; t.phase -= std::floor (t.phase);
            // Straight from one angle to the next: on the way the pair is never more than a rotation.
            const double angle = 0.5 + 0.4 * p + (now_.hold ? 0.0 : 1.5 * now_.depth) * std::sin (2.0 * kPi * t.phase);
            t.c = t.toC; t.s = t.toS; t.toC = (float) std::cos (angle); t.toS = (float) std::sin (angle);
            if (t.c == 0.0f && t.s == 0.0f) { t.c = t.toC; t.s = t.toS; }
            t.dc = (t.toC - t.c) / kGrid; t.ds = (t.toS - t.s) / kGrid;
        }
    }

private:
    struct Pair { double phase = 0.0; float c = 0.0f, s = 0.0f, dc = 0.0f, ds = 0.0f, toC = 0.0f, toS = 0.0f; };
    own::Line way_[8], inner_[8], entry_[2][4];
    own::Loss loss_[8];
    Pair pair_[4];
    float dense_ = 0.6f, mesh_ = 0.55f;
};
} // namespace

void addMotionHall (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.motion-hall"; i.name = "Motion Hall"; i.reference = "Line 6 Helix Dynamic Hall";
    i.note = "Follows the published controls, ranges and description. Motion turns the way the delays are joined, not the delays themselves; the structure is our own.";
    i.params = { decay (0.1f, 45, 3.6f), predelay (0, 250, 15), choices ("size", "Room Size", { "10 m", "20 m", "30 m" }, 1), damping (6000), percent ("motion", "Motion", 35), knob::mix (30),
                 diffusion (70), lowFreq(), lowGain(), outLowCut(), outHighCut(), levelDb(), knob::trails(), infinite() };
    addBlock<own::Panel<TurningWalls>> (r, i);
}
} // namespace mr::reverb
