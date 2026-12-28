// Long Space: a braid of six strands.
//
//   in -> five all-passes -> strands -> crossings (1 2)(3 4)(5 6) -> 6 delays
//                               ^    -> crossings (2 3)(4 5)(6 1) -> 6 delays
//                               |    -> crossings (1 2)(3 4)(5 6) -> 6 delays -> loss -+
//                               +------------------------------------------------------+
//
// A sound only ever meets its neighbours, so it needs a while to spread over the braid: the
// tail grows wide and even slowly, and goes on changing while it fades.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class Braid : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 3.0, 1.15, 250.0, 0.4, 3500.0 };
    static constexpr double kDepth = 0.5, kRate = 0.4, kLonger = 1.0, kLate = 0.2;
    static constexpr double kWay[3][6] { { 23.9, 41.3, 31.1, 47.9, 27.7, 37.1 }, { 44.3, 29.3, 51.7, 34.9, 39.7, 25.3 }, { 36.1, 53.3, 26.9, 42.7, 57.1, 33.7 } }, kEntry[2][5] { { 5.9, 11.3, 18.1, 29.9, 43.1 }, { 6.7, 10.7, 19.3, 28.1, 45.7 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, v[6], l = 0.0f, r = 0.0f;
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.62f);
            for (int k = 0; k < 6; ++k) v[k] = loss_[k].run (way_[2][k].read()) + 0.57735f * (k % 4 < 2 ? 1.0f : -1.0f) * x[k & 1];
            for (int s = 0; s < 3; ++s)
            {
                for (int k = s & 1; k < 6 + (s & 1); k += 2) { float& a = v[k % 6]; float& b = v[(k + 1) % 6]; const float p = 0.76604444f * a - 0.64278761f * b; b = 0.64278761f * a + 0.76604444f * b; a = p; }
                if (s < 2) for (int k = 0; k < 6; ++k) { const float y = way_[s][k].read(); way_[s][k].push (v[k]); v[k] = y; }
                const float g = s == 2 ? 0.55f : 0.42f;
                l += g * (v[0] - v[2] + v[4]); r += g * (v[1] - v[3] + v[5]);
            }
            for (int k = 0; k < 6; ++k) way_[2][k].push (v[(k + 1) % 6]);
            outL[i] = l; outR[i] = r;
        }
    }

protected:
    void build() override
    {
        for (int s = 0; s < 3; ++s) for (int k = 0; k < 6; ++k) add (way_[s][k], kWay[s][k], (s + k) % 2 ? 0.5 : 0.2);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 5; ++k) add (entry_[c][k], kEntry[c][k]);
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); }
    void design() noexcept override { fit (150.0); for (int k = 0; k < 6; ++k) lose (loss_[k], 72.0 + kWay[2][k]); even (0.78, 114.0); }

private:
    own::Line way_[3][6], entry_[2][5];
    own::Loss loss_[6];
};
} // namespace

void addLongSpace (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.long-space"; i.name = "Long Space"; i.reference = "Darkglass Anagram Hall Reverb";
    i.note = "Follows the published controls and description. Six strands cross each other like a braid; the structure is our own.";
    i.params = { ten ("wet", "Wet", 5), decay (0.8f, 12, 4.5f), ten ("damping", "Damping", 5), ten ("modulation", "Modulation", 5), ten ("hicut", "Hi Cut", 0), ten ("locut", "Lo Cut", 0), ten ("dry", "Dry", 10), knob::trails() };
    addBlock<own::Panel<Braid>> (r, i);
}
} // namespace mr::reverb
