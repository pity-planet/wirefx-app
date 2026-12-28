// Slow Bloom: three rooms in a row, and one listens in the last.
//
//   in -> room 1 <-> door <-> room 2 <-> door <-> room 3 -> out
//
// A room is four delays with an all-pass each around a small matrix. A door is a rotation
// between two rooms: the narrower it is, the longer the sound needs to get through, and
// the later the bloom. Nothing is lost in a door, so Decay means the same for every Rise.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class ThreeRooms : public own::Engine
{
public:
    static constexpr const char* kOwn[4] { "rise" };
    static constexpr Curve kCurve { 4.0, 1.15, 250.0, 0.4, 3500.0 };
    static constexpr double kDepth = 0.4, kRate = 0.3, kLonger = 1.0, kLate = 1.4;
    static constexpr double kWay[3][4] { { 51.7, 62.9, 73.1, 86.3 }, { 56.9, 67.3, 79.9, 91.1 }, { 54.1, 65.3, 76.7, 88.7 } }, kInner[3][4] { { 17.9, 26.3, 13.7, 21.1 }, { 23.3, 14.9, 28.1, 19.1 }, { 16.3, 24.7, 20.1, 29.3 } }, kEntry[2][3] { { 8.9, 17.3, 31.3 }, { 9.7, 16.1, 33.1 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, v[3][4];
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.62f);
            for (int r = 0; r < 3; ++r) { for (int k = 0; k < 4; ++k) v[r][k] = inner_[r][k].pass (loss_[r][k].run (way_[r][k].read()), k & 1 ? -0.56f : 0.56f); }
            const float middle = near_;
            outL[i] = 0.75f * (v[2][0] - v[2][2]) + middle * (v[1][1] - v[1][3]) + 0.4f * way_[2][1].tap (0.44f); outR[i] = 0.75f * (v[2][1] - v[2][3]) + middle * (v[1][0] - v[1][2]) + 0.4f * way_[2][2].tap (0.38f);
            for (int d = 0; d < 2; ++d) for (int k = 0; k < 4; ++k) { const float a = v[d][k], b = v[d + 1][k]; v[d][k] = open_[0] * a - open_[1] * b; v[d + 1][k] = open_[1] * a + open_[0] * b; }
            for (int r = 0; r < 3; ++r) { hadamard<4> (v[r]); for (int k = 0; k < 4; ++k) way_[r][k].push (v[r][k] + (r == 0 ? 0.70710678f * (k & 2 ? -1.0f : 1.0f) * x[k & 1] : 0.0f)); }
        }
    }

protected:
    void build() override
    {
        for (int r = 0; r < 3; ++r) for (int k = 0; k < 4; ++k) add (way_[r][k], kWay[r][k], 0.4);
        for (int r = 0; r < 3; ++r) for (int k = 0; k < 4; ++k) add (inner_[r][k], kInner[r][k]);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) add (entry_[c][k], kEntry[c][k]);
    }
    void empty() noexcept override { for (auto& r : loss_) for (auto& f : r) f.clear(); quick_ = true; }
    void design() noexcept override
    {
        fit (110.0); for (int r = 0; r < 3; ++r) for (int k = 0; k < 4; ++k) lose (loss_[r][k], kWay[r][k] + kInner[r][k]);
        even (3.7, 93.0);
    }
    void move() noexcept override
    {
        static constexpr double doors[3] { 0.95, 0.55, 0.33 }, middle[3] { 0.55, 0.28, 0.1 };
        const auto k = (size_t) std::clamp ((int) (now_.own[0] + 0.5), 0, 2);
        angle_ += (quick_ ? 1.0 : 0.02) * (doors[k] - angle_); near_ += (quick_ ? 1.0f : 0.02f) * ((float) middle[k] - near_); quick_ = false;
        open_[0] = (float) std::cos (angle_); open_[1] = (float) std::sin (angle_);
    }

private:
    own::Line way_[3][4], inner_[3][4], entry_[2][3];
    own::Loss loss_[3][4];
    double angle_ = 0.55;
    float open_[2] { 0.85f, 0.52f }, near_ = 0.3f;
    bool quick_ = true;
};
} // namespace

void addSlowBloom (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.slow-bloom"; i.name = "Slow Bloom"; i.reference = "Line 6 Helix Dynamic Bloom";
    i.note = "Follows the published controls, ranges and description. The sound has to find its way through three rooms, which makes it bloom; the structure is our own.";
    i.params = { decay (0.1f, 45, 5), choices ("rise", "Rise Time", { "Short", "Medium", "Long" }, 1), percent ("ducking", "Ducking", 30), knob::mix (34), damping (4500), logParam ("motrate", "Mot Rate", Unit::hertz, 0.02f, 3, 0.3f, true),
                 lowFreq(), lowGain(), outLowCut(), outHighCut(), levelDb(), knob::trails(), infinite() };
    addBlock<own::Panel<ThreeRooms>> (r, i);
}
} // namespace mr::reverb
