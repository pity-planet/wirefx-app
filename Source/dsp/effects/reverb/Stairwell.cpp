// Stairwell: seven landings, each one inside the next.
//
// Per side one long delay, closed over a lattice of seven stages. A wave goes up through the
// lattice, part of it is thrown back at every landing and comes down again; whatever way it
// takes, all of its energy arrives at the end. The two stairs change sides at the bottom.
// The delays of the landings are what one hears between the first echo and the tail.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class SevenLandings : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 2.6, 1.0, 250.0, 0.6, 5000.0 };
    static constexpr double kDepth = 0.4, kRate = 0.45, kLonger = 1.0, kLate = 0.2;
    static constexpr int kStages = 7;
    static constexpr double kStep[2][kStages] { { 11.3, 17.9, 24.7, 31.9, 39.1, 47.3, 56.9 }, { 12.7, 16.3, 26.3, 30.1, 41.9, 45.7, 58.3 } }, kShaft[2] { 73.1, 79.7 }, kEntry[2][3] { { 5.1, 9.9, 18.7 }, { 5.7, 9.1, 19.9 } };
    static constexpr float kTurn[kStages] { 0.52f, -0.6f, 0.48f, -0.55f, 0.62f, -0.5f, 0.58f };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, y[2] {}; const float back[2] { shaft_[0].read(), shaft_[1].read() };
            for (int c = 0; c < 2; ++c)
            {
                for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.6f);
                // Up: from the last stage to the first. Down: each stage hands on what its delay held.
                float up = x[c] + (c == 0 ? back[1] : -back[0]), held[kStages], down;
                for (int k = kStages - 1; k >= 0; --k) { held[k] = lost_[c][k].run (step_[c][k].read()); up -= kTurn[k] * held[k]; way_[k] = up; }
                down = way_[0];
                for (int k = 0; k < kStages; ++k) { const float next = held[k] + kTurn[k] * way_[k]; step_[c][k].push (down); down = next; }
                y[c] += 0.5f * held[1] - 0.45f * held[4] + 0.5f * down; y[1 - c] += 0.42f * held[2] - 0.45f * held[5];
                shaft_[c].push (loss_[c].run (down));
            }
            outL[i] = y[0]; outR[i] = y[1];
        }
    }

protected:
    void build() override
    {
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < kStages; ++k) add (step_[c][k], kStep[c][k], k % 2 ? 0.35 : 0.2);
            add (shaft_[c], kShaft[c], 0.4); for (int k = 0; k < 3; ++k) add (entry_[c][k], kEntry[c][k]);
        }
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); for (auto& c : lost_) for (auto& f : c) f.clear(); }
    void design() noexcept override
    {
        double t = 0.0; fit (180.0);
        for (int c = 0; c < 2; ++c) { lose (loss_[c], kShaft[c]); for (int k = 0; k < kStages; ++k) { lose (lost_[c][k], kStep[c][k]); t += 0.5 * kStep[c][k]; } }
        even (0.5, t + 76.0);
    }

private:
    own::Line step_[2][kStages], shaft_[2], entry_[2][3];
    own::Loss loss_[2], lost_[2][kStages];
    float way_[kStages] {};
};
} // namespace

void addStairwell (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.stairwell"; i.name = "Stairwell"; i.reference = "Line 6 M9/M13 and Helix Legacy Chamber";
    i.note = "Follows the published controls and description. The sound climbs seven landings and is thrown back at each; the structure is our own.";
    i.params = { decay (0.2f, 10, 3.2f), predelay (20, 200, 20), knob::mix (30), toneKnob (5), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<own::Panel<SevenLandings>> (r, i);
}
} // namespace mr::reverb
