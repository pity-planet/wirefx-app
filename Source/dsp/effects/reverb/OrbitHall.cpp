// Orbit Hall: four corners of a hall, and a listener who turns.
//
//   corner 1 -> corner 2 -> corner 3 -> corner 4 -> corner 1 ...
//       |___________________|          each corner: two delays, an all-pass each
//                 |___________________|
//
// Sound wanders from corner to corner; opposite corners exchange a part of it across the
// hall. Both ears hear all four corners through a pattern that points where they look, and
// they keep turning, so the tail circles round the player without changing its pitch.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class FourCorners : public own::Engine
{
public:
    static constexpr const char* kOwn[1] { "orbit" };
    static constexpr Curve kCurve { 3.2, 1.1, 250.0, 0.42, 3500.0 };
    static constexpr double kDepth = 0.45, kRate = 0.45, kLonger = 1.0, kLate = 0.2;
    static constexpr double kWay[4][2] { { 57.1, 83.9 }, { 64.3, 91.7 }, { 71.3, 99.1 }, { 77.9, 107.3 } }, kInner[4][2] { { 19.1, 31.7 }, { 27.1, 14.3 }, { 23.3, 35.9 }, { 16.9, 29.3 } }, kEntry[2][4] { { 4.7, 9.1, 16.3, 28.1 }, { 5.3, 8.3, 17.9, 26.9 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, v[4][2], l = 0.0f, r = 0.0f;
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.62f);
            for (int k = 0; k < 4; ++k)
            {
                for (int j = 0; j < 2; ++j) v[k][j] = inner_[k][j].pass (loss_[k][j].run (way_[k][j].read()), j ? -0.55f : 0.55f);
                hear_[0][k] += step_[0][k]; hear_[1][k] += step_[1][k];
                const float corner = v[k][0] + (k & 1 ? 0.8f : -0.8f) * v[k][1];
                l += hear_[0][k] * corner; r += hear_[1][k] * corner;
            }
            for (int k = 0; k < 2; ++k) // across the hall; cosine and sine of 41 degrees
            {
                const float a = v[k][0], b = v[k + 2][0], c = v[k][1], d = v[k + 2][1];
                v[k][0] = 0.75470958f * a - 0.65605903f * b; v[k + 2][0] = 0.65605903f * a + 0.75470958f * b;
                v[k][1] = 0.75470958f * c + 0.65605903f * d; v[k + 2][1] = 0.75470958f * d - 0.65605903f * c;
            }
            for (int k = 0; k < 4; ++k) // and on to the next corner
            {
                const int next = (k + 1) & 3; const float in = 0.5f * (k & 2 ? -1.0f : 1.0f) * x[k & 1];
                way_[next][0].push (0.70710678f * (v[k][0] + v[k][1]) + in); way_[next][1].push (0.70710678f * (v[k][0] - v[k][1]) - in);
            }
            outL[i] = l; outR[i] = r;
        }
    }

protected:
    void build() override
    {
        for (int k = 0; k < 4; ++k) for (int j = 0; j < 2; ++j) { add (way_[k][j], kWay[k][j], 0.45); add (inner_[k][j], kInner[k][j]); }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) add (entry_[c][k], kEntry[c][k]);
    }
    void empty() noexcept override { for (auto& k : loss_) for (auto& f : k) f.clear(); turn_ = 0.0; quick_ = true; }
    void design() noexcept override { fit (125.0); for (int k = 0; k < 4; ++k) for (int j = 0; j < 2; ++j) lose (loss_[k][j], kWay[k][j] + kInner[k][j]); even (1.15, 106.0); }
    void move() noexcept override
    {
        turn_ += 0.5 * now_.rate * kGrid / fs_; turn_ -= std::floor (turn_);
        const double wide = 0.01 * now_.own[0];
        for (int k = 0; k < 4; ++k) for (int c = 0; c < 2; ++c)
        {
            // Orbit at 0: two ears that stand still.
            const double still = (k & 1) == c ? 1.0 : 0.25, turning = 0.72 + 0.72 * std::cos (2.0 * kPi * (turn_ + 0.25 * k + (c ? 0.5 : 0.0)));
            const auto to = (float) (0.72 * (still + wide * (turning - still)) * (k == 3 && c ? -1.0 : 1.0));
            if (quick_) hear_[c][k] = to;
            step_[c][k] = (to - hear_[c][k]) / kGrid;
        }
        quick_ = false;
    }

private:
    own::Line way_[4][2], inner_[4][2], entry_[2][4];
    own::Loss loss_[4][2];
    double turn_ = 0.0;
    float hear_[2][4] {}, step_[2][4] {};
    bool quick_ = true;
};
} // namespace

void addOrbitHall (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.orbit-hall"; i.name = "Orbit Hall"; i.reference = "Line 6 Helix Ganymede";
    i.note = "Follows the published controls and description. Sound wanders round four corners while both ears turn; the structure is our own.";
    i.params = { decay (0.3f, 20, 4), percent ("modulation", "Modulation", 45), toneKnob (6), knob::mix (35), predelay (0, 250, 15), logParam ("modrate", "Mod Rate", Unit::hertz, 0.05f, 4, 0.45f, true),
                 percent ("orbit", "Orbit", 60), levelDb(), knob::trails() };
    addBlock<own::Panel<FourCorners>> (r, i);
}
} // namespace mr::reverb
