// Interval Tank: one tank for the note and one for each interval.
//
//   in -> all-passes -+-> plain tank -----------------------------------------> out
//                     +-> (+) -> voice 1 -> tank 1: three all-passes, delay -+-> out
//                     |    ^                                                  |
//                     |    +--------------- Tank, Both <----------------------+
//                     +-> the same for voice 2 -------------------------------+-> out
//
// Input: the voice shifts the note once and the tank holds it. Tank: the tail itself goes
// through the voice on every turn and climbs step by step. Both: half and half.
#include "Panel.h"
#include "PitchVoice.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class TankPerVoice : public own::Engine
{
public:
    static constexpr const char* kOwn[6] { "pitchmix", "pitch1", "pitch2", "cents1", "cents2", "mode" };
    static constexpr Curve kCurve { 4.5, 1.0, 250.0, 0.5, 4500.0 };
    static constexpr double kDepth = 0.4, kRate = 0.45, kLonger = 1.2, kLate = 0.5;
    static constexpr double kPass[3][2][3] { { { 23.3, 41.9, 67.3 }, { 25.7, 38.3, 71.9 } }, { { 27.1, 45.7, 59.9 }, { 21.1, 49.1, 63.7 } }, { { 29.9, 36.7, 73.1 }, { 31.3, 43.3, 57.1 } } }, kWay[3][2] { { 149.3, 163.7 }, { 137.9, 151.7 }, { 157.3, 143.3 } }, kEntry[2][4] { { 6.1, 11.9, 20.9, 33.7 }, { 6.7, 10.9, 22.1, 31.9 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, y[2] {};
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.62f);
            const float inside = inside_.next(), outside = outside_.next();
            for (size_t t = 0; t < 3; ++t)
            {
                const float h = heard_[t].next(), end[2] { loss_[t][0].run (way_[t][0].read()), loss_[t][1].run (way_[t][1].read()) };
                for (size_t c = 0; c < 2; ++c)
                {
                    const float back = c == 0 ? end[1] : -end[0]; float v = x[c] + back;
                    if (t > 0) v = outside * back + 0.92f * settled (thin_[t - 1].high ((int) c, voice_[t - 1][c].process (settled (x[c] + inside * back))));
                    float middle = 0.0f;
                    for (int k = 0; k < 3; ++k) { v = pass_[t][c][k].pass (v, k & 1 ? -0.58f : 0.58f); if (k == 1) middle = v; }
                    way_[t][c].push (v);
                    y[c] += h * (0.5f * v + 0.35f * middle + 0.4f * way_[t][c].tap (0.44f)); y[1 - c] -= h * 0.35f * way_[t][c].tap (0.69f);
                }
            }
            outL[i] = y[0]; outR[i] = y[1];
        }
    }

protected:
    void build() override
    {
        for (size_t t = 0; t < 3; ++t) for (uint32_t c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 3; ++k) add (pass_[t][c][k], kPass[t][c][k], k == 0 ? 0.6 : 0.0);
            add (way_[t][c], kWay[t][c], 0.6);
            if (t > 0) voice_[t - 1][c].prepare (fs_, { 2, 95.0, 6.0, 0.0 }, 4.2, 0x17A5u + 2 * (uint32_t) t + c);
        }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) add (entry_[c][k], kEntry[c][k]);
        for (auto& f : thin_) f.set (fs_, 65.0);
        for (auto* g : { &inside_, &outside_, &heard_[0], &heard_[1], &heard_[2] }) g->prepare (fs_, 40.0);
    }
    void empty() noexcept override { for (auto& t : loss_) for (auto& f : t) f.clear(); for (auto& t : voice_) for (auto& v : t) v.reset(); for (auto& f : thin_) f.clear(); quick_ = true; }
    void design() noexcept override
    {
        fit (260.0);
        for (int t = 0; t < 3; ++t) for (int c = 0; c < 2; ++c) lose (loss_[t][c], kWay[t][c] + kPass[t][c][0] + kPass[t][c][1] + kPass[t][c][2]);
        even (0.88, 285.0);
    }
    void move() noexcept override
    {
        for (size_t k = 0; k < 2; ++k) for (auto& v : voice_[k]) v.tune (PitchVoice::ratioOf (now_.own[1 + k] + 0.01 * now_.own[3 + k]), 10000.0);
        const int mode = (int) (now_.own[5] + 0.5); const double x = 0.005 * kPi * now_.own[0];
        const double in = mode == 0 ? 0.0 : (mode == 1 ? 1.0 : 0.70710678);
        inside_.set (in); outside_.set (std::sqrt (1.0 - in * in));
        heard_[0].set (std::cos (x)); heard_[1].set (0.85 * std::sin (x)); heard_[2].set (0.7 * std::sin (x));
        for (auto* g : { &inside_, &outside_, &heard_[0], &heard_[1], &heard_[2] }) { if (quick_) g->snap(); g->tick(); }
        quick_ = false;
    }

private:
    own::Line pass_[3][2][3], way_[3][2], entry_[2][4];
    own::Loss loss_[3][2];
    std::array<std::array<PitchVoice, 2>, 2> voice_;
    std::array<Corner, 2> thin_;
    std::array<Glide, 3> heard_;
    Glide inside_, outside_;
    bool quick_ = true;
};
} // namespace

void addIntervalTank (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.interval-tank"; i.name = "Interval Tank"; i.reference = "Line 6 Helix Plateaux";
    i.note = "Follows the published controls and description. Each interval has a tank of its own; the structure is our own.";
    i.params = { decay (0.5f, 20, 5.5f), percent ("pitchmix", "Pitch Mix", 45), linear ("pitch1", "Pitch 1", Unit::semitones, -12, 24, 12), linear ("pitch2", "Pitch 2", Unit::semitones, -12, 24, 19), percent ("modulation", "Modulation", 30),
                 knob::mix (35), linear ("cents1", "Cents 1", Unit::cents, -50, 50, 0), linear ("cents2", "Cents 2", Unit::cents, -50, 50, 0), toneKnob (6), predelay (0, 250, 10), choices ("mode", "Mode", { "Input", "Tank", "Both" }, 2),
                 levelDb(), knob::trails() };
    addBlock<own::Panel<TankPerVoice>> (r, i);
}
} // namespace mr::reverb
