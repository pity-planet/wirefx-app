// Overtone: three generations.
//
//   in -> two all-passes -> room 1 -+-> out
//                                   +-> octave -> room 2 -+-> out
//                                                         +-> octave -> room 3 -> out
//
// Each room is three pairs of delays around a reflection. The octave is heard from what is
// already reverberation, and nothing ever returns to an earlier room: the overtones come one
// after the other, always in tune, and can never run away. Dark: one octave up without its
// top, and one octave down.
#include "Panel.h"
#include "PitchVoice.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class Generations : public own::Engine
{
public:
    static constexpr const char* kOwn[4] { "pitch" };
    static constexpr Curve kCurve { 4.0, 0.95, 250.0, 0.45, 4000.0 };
    static constexpr double kDepth = 0.5, kRate = 0.4, kLonger = 1.4, kLate = 0.5;
    static constexpr double kWay[3][6] { { 71.9, 83.3, 97.1, 109.9, 123.7, 137.3 }, { 67.3, 78.1, 89.9, 101.3, 113.1, 127.9 }, { 61.1, 70.3, 81.7, 93.7, 106.1, 118.3 } }, kInner[6] { 23.3, 31.7, 19.9, 37.9, 27.1, 41.3 }, kEntry[2][3] { { 7.3, 15.7, 28.7 }, { 8.1, 14.9, 30.1 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, l = 0.0f, r = 0.0f;
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.6f);
            for (int g = 0; g < 3; ++g)
            {
                float v[6], s = 0.0f;
                for (int k = 0; k < 6; ++k) { v[k] = loss_[g][k].run (way_[g][k].read()); if (g == 0) v[k] = inner_[k].pass (v[k], 0.55f); s += v[k]; }
                s *= 0.33333333f;
                for (int k = 0; k < 6; ++k) way_[g][k].push (v[(k + 1) % 6] - s + 0.57735f * (k % 4 < 2 ? 1.0f : -1.0f) * x[k & 1]);
                const float a = 0.6f * (v[0] - v[2] + v[4]), b = 0.6f * (v[1] - v[3] + v[5]), h = heard_[g].next();
                l += h * a; r += h * b;
                if (g < 2) for (size_t c = 0; c < 2; ++c) x[c] = settled (thin_[(size_t) g].high ((int) c, voice_[(size_t) g][c].process (c == 0 ? b : a)));
            }
            outL[i] = l; outR[i] = r;
        }
    }

protected:
    void build() override
    {
        for (int g = 0; g < 3; ++g) for (int k = 0; k < 6; ++k) add (way_[g][k], kWay[g][k], 0.45);
        for (int k = 0; k < 6; ++k) add (inner_[k], kInner[k]);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) add (entry_[c][k], kEntry[c][k]);
        for (uint32_t g = 0; g < 2; ++g) { thin_[g].set (fs_, 60.0); for (uint32_t c = 0; c < 2; ++c) voice_[g][c].prepare (fs_, { 2, 85.0, 10.0, 0.0 }, 2.0, 0x0C7Au + 2 * g + c); }
        for (auto& h : heard_) h.prepare (fs_, 60.0);
    }
    void empty() noexcept override { for (auto& g : loss_) for (auto& f : g) f.clear(); for (auto& g : voice_) for (auto& v : g) v.reset(); for (auto& t : thin_) t.clear(); quick_ = true; }
    void design() noexcept override
    {
        fit (165.0);
        for (int k = 0; k < 6; ++k) { lose (loss_[0][k], kWay[0][k] + kInner[k]); lose (loss_[1][k], kWay[1][k]); lose (loss_[2][k], kWay[2][k]); }
        even (1.35, 130.0);
    }
    void move() noexcept override
    {
        const bool bright = now_.own[0] >= 0.5;
        for (auto& v : voice_[0]) v.tune (2.0, bright ? 9500.0 : 2800.0);
        for (auto& v : voice_[1]) v.tune (bright ? 2.0 : 0.25, bright ? 9500.0 : 2000.0); // two octaves below the second room: one below the first
        const double level[3] { 1.0, bright ? 0.62 : 0.6, bright ? 0.42 : 0.5 };
        for (size_t g = 0; g < 3; ++g) { heard_[g].set (level[g]); if (quick_) heard_[g].snap(); heard_[g].tick(); }
        quick_ = false;
    }

private:
    own::Line way_[3][6], inner_[6], entry_[2][3];
    own::Loss loss_[3][6];
    std::array<std::array<PitchVoice, 2>, 2> voice_;
    std::array<Corner, 2> thin_;
    std::array<Glide, 3> heard_;
    bool quick_ = true;
};
} // namespace

void addOvertone (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.overtone"; i.name = "Overtone"; i.reference = "Darkglass Anagram Shimmer Reverb";
    i.note = "Follows the published controls and description. The octaves are born one after the other in rooms of their own. Bright: octaves up; Dark: one octave up without its top and one down. The structure is our own.";
    i.params = { ten ("wet", "Wet", 5), decay (1, 15, 5.5f), ten ("damping", "Damping", 5), choices ("pitch", "Pitch", { "Dark", "Bright" }, 1), ten ("modulation", "Modulation", 5), ten ("hicut", "Hi Cut", 0), ten ("locut", "Lo Cut", 0),
                 ten ("dry", "Dry", 10), knob::trails() };
    addBlock<own::Panel<Generations>> (r, i);
}
} // namespace mr::reverb
