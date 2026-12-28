// Halo: a clean hall, and a ring of light around it.
//
//   in -> three all-passes -> hall: 7 delays, an all-pass each, one reflection --+--> out
//                                                                                |
//        ring: (+) -> two pitch voices -> four long all-passes -> delay ---------+--> out
//               ^                                                      |
//               +------------------ Feedback --------------------------+
//
// The ring listens to the hall, the hall never hears the ring. So the hall stays pure while
// the intervals climb in the ring by themselves. Luster: short windows and little blur,
// every step can be told apart. Sheen: long windows and all of the blur.
#include "Panel.h"
#include "PitchVoice.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class RingOfLight : public own::Engine
{
public:
    static constexpr const char* kOwn[7] { "intensity", "feedback", "pitch1", "pitch2", "type", "blend", "size" };
    static constexpr Curve kCurve { 5.0, 1.0, 250.0, 0.5, 4500.0 };
    static constexpr double kDepth = 0.3, kRate = 0.4, kLonger = 1.3, kLate = 1.2;
    static constexpr double kHall[7] { 67.9, 79.3, 91.7, 103.1, 114.7, 127.9, 139.7 }, kInner[7] { 21.7, 33.1, 17.9, 38.3, 25.9, 30.1, 41.9 }, kRing[2][4] { { 37.1, 58.3, 83.9, 113.3 }, { 41.3, 53.9, 89.1, 107.9 } }, kBack[2] { 61.1, 73.7 }, kEntry[2][3] { { 7.9, 12.7, 19.1 }, { 8.3, 11.9, 20.3 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, v[7], s = 0.0f, y[2];
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], dense_);
            for (int k = 0; k < 7; ++k) { v[k] = inner_[k].pass (loss_[k].run (hall_[k].read()), 0.55f); s += v[k]; }
            s *= 2.0f / 7.0f;
            for (int k = 0; k < 7; ++k) hall_[k].push (v[(k + 1) % 7] - s + 0.53452248f * (k % 4 < 2 ? 1.0f : -1.0f) * x[k & 1]);
            y[0] = 0.55f * (v[0] - v[2] + v[4] - v[6]); y[1] = 0.55f * (v[1] - v[3] + v[5]) + 0.45f * hall_[6].tap (0.37f);

            const float again = again_.next(), sheen = sheen_.next(), plain = plain_.next(), lit = lit_.next(), blur = 0.25f + 0.37f * sheen;
            float light[2], ring[2] { 0.0f, right_ };        // the left side listens to the right one as it was a sample ago
            for (size_t c = 0; c < 2; ++c)
            {
                ring[c] = back_[c].read();
                const float hear = settled (0.8f * y[c] + again * ring[1 - c]), part = part_[c].next();
                const float close = sheen < 1.0f ? tight_[c].process (hear) : (tight_[c].hear (hear), 0.0f), wide = sheen > 0.0f ? broad_[c].process (hear) : (broad_[c].hear (hear), 0.0f);
                light[c] = part * thin_.high ((int) c, close + sheen * (wide - close));
            }
            right_ = ring[1];
            for (size_t c = 0; c < 2; ++c) // each voice goes round on its own side and a little on the other
            {
                float t = 0.8944f * light[c] + (c == 0 ? 0.4472f : -0.4472f) * light[1 - c];
                for (int k = 0; k < 4; ++k) t = ring_[c][k].pass (t, k & 1 ? -blur : blur);
                back_[c].push (t); y[c] = plain * y[c] + lit * (t + 0.5f * ring[1 - c]);
            }
            outL[i] = y[0]; outR[i] = y[1];
        }
    }

protected:
    void build() override
    {
        for (int k = 0; k < 7; ++k) { add (hall_[k], kHall[k], 0.7); add (inner_[k], kInner[k]); }
        for (uint32_t c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 4; ++k) add (ring_[c][k], kRing[c][k], 0.5);
            add (back_[c], kBack[c], 0.4); for (int k = 0; k < 3; ++k) add (entry_[c][k], kEntry[c][k]);
            tight_[c].prepare (fs_, { 2, 50.0, 10.0, 0.0 }, 2.0, 0x11A1u + c); broad_[c].prepare (fs_, { 3, 130.0, 0.0, 30.0 }, 2.0, 0x5EE1u + c); part_[c].prepare (fs_, 30.0);
        }
        thin_.set (fs_, 90.0); for (auto* g : { &again_, &sheen_, &plain_, &lit_ }) g->prepare (fs_, 40.0);
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); for (auto& v : tight_) v.reset(); for (auto& v : broad_) v.reset(); thin_.clear(); right_ = 0.0f; quick_ = true; }
    void design() noexcept override
    {
        static constexpr double sizes[3] { 0.5, 0.75, 1.0 };
        fit (165.0); scale_ = std::min (scale_, sizes[std::clamp ((int) (now_.own[6] + 0.5), 0, 2)]);
        for (int k = 0; k < 7; ++k) lose (loss_[k], kHall[k] + kInner[k]);
        dense_ = (float) denser (0.05, 0.62, now_.density); even (1.68, 133.0);
    }
    void move() noexcept override
    {
        const double mixed = 0.005 * kPi * now_.own[0], angle = 0.25 * kPi * (1.0 + 0.01 * now_.own[5]);
        for (size_t c = 0; c < 2; ++c)
        {
            const double ratio = PitchVoice::ratioOf (0.1 * std::round (10.0 * now_.own[2 + c]));  // steps of a tenth, as on the original
            tight_[c].tune (ratio, 9000.0); broad_[c].tune (ratio, 9000.0);
            part_[c].set (std::min (1.0, 1.41421356 * (c == 0 ? std::cos (angle) : std::sin (angle))));
        }
        again_.set (0.0072 * now_.own[1]); sheen_.set (now_.own[4] >= 0.5 ? 1.0 : 0.0); lit_.set (0.95 * std::sin (mixed)); plain_.set (std::cos (mixed));
        for (auto* g : { &again_, &sheen_, &plain_, &lit_, &part_[0], &part_[1] }) { if (quick_) g->snap(); g->tick(); }
        quick_ = false;
    }

private:
    own::Line hall_[7], inner_[7], ring_[2][4], back_[2], entry_[2][3];
    own::Loss loss_[7];
    std::array<PitchVoice, 2> tight_, broad_;
    std::array<Glide, 2> part_;
    Corner thin_;
    Glide again_, sheen_, plain_, lit_;
    float dense_ = 0.6f, right_ = 0.0f;
    bool quick_ = true;
};
} // namespace

void addHalo (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.halo"; i.name = "Halo"; i.reference = "Line 6 Helix Shimmer";
    i.note = "Follows the published controls and description. The hall stays pure, the intervals climb in a ring of their own beside it; the structure is our own.";
    i.params = { decay (0.1f, 45, 6), percent ("intensity", "Intensity", 45), percent ("feedback", "Feedback", 40), linear ("pitch1", "Pitch 1", Unit::semitones, -12, 12, 12), linear ("pitch2", "Pitch 2", Unit::semitones, -12, 12, 12),
                 knob::mix (35), choices ("type", "Type", { "Luster", "Sheen" }, 1), linear ("blend", "Pitch Blend", Unit::percent, -100, 100, 0), predelay (0, 250, 10), choices ("size", "Room Size", { "10 m", "20 m", "30 m" }, 2),
                 damping (6000), diffusion (70), percent ("motion", "Motion", 30), outLowCut(), outHighCut(), levelDb(), knob::trails(), infinite() };
    addBlock<own::Panel<RingOfLight>> (r, i);
}
} // namespace mr::reverb
