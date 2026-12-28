// Small Space: boxes inside boxes.
//
//   in -> eight reflections -> out
//   in -> (+) -> box { box { box }, box } -> delay -> loss -> other side
//
// A box is an all-pass, and what is inside it lies in the way of its delay. Three deep, each
// turn through the loop gives a hundred echoes that crowd together towards the end. Whatever
// lies below 150 Hz stays in the middle: made to leave a bass alone.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class Boxes : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 0.6, 1.05, 200.0, 0.5, 3800.0 };
    static constexpr double kDepth = 0.5, kRate = 0.5, kLonger = 1.0, kLate = 0.08;
    static constexpr double kBox[2][5] { { 53.3, 29.9, 11.3, 17.9, 41.9 }, { 49.7, 33.1, 12.7, 16.3, 45.1 } }, kEntry[2][4] { { 2.3, 4.9, 8.7, 14.3 }, { 2.9, 4.3, 9.7, 13.1 } }; // outer, middle, inner, beside it, delay

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, early[2] {}, y[2] {};
            for (size_t c = 0; c < 2; ++c) { heard_[c].push (x[c]); for (int k = 0; k < 4; ++k) early[c] += level_[k] * (float) heard_[k & 1 ? 1 - c : c].tap (at_[c][k]); }
            const float back[2] { loss_[0][1].run (box_[0][4].read()), loss_[1][1].run (box_[1][4].read()) };
            for (int c = 0; c < 2; ++c)
            {
                for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.55f);
                own::Line* const b = box_[c]; const float in = x[c] + (c == 0 ? back[1] : -back[0]);
                const float outer = loss_[c][0].run (b[0].read());
                const float inner = b[2].pass (b[1].read(), 0.5f), m = outer - 0.45f * inner; b[1].push (m);
                const float d = b[3].pass (inner + 0.45f * m, -0.5f), w = in - 0.5f * d; b[0].push (w);
                const float o = d + 0.5f * w; b[4].push (o);
                y[c] += 0.7f * o + 0.45f * inner; y[1 - c] -= 0.45f * b[0].tap (0.57f);
            }
            const float l = early[0] + y[0], r = early[1] + y[1], mid = 0.5f * (l + r), side = deep_.high (0, 0.5f * (l - r));
            outL[i] = mid + side; outR[i] = mid - side;
        }
    }

protected:
    void build() override
    {
        for (int c = 0; c < 2; ++c) { for (int k = 0; k < 5; ++k) add (box_[c][k], kBox[c][k], k == 2 || k == 4 ? 0.3 : 0.12); for (int k = 0; k < 4; ++k) add (entry_[c][k], kEntry[c][k]); }
        static constexpr double ms[2][4] { { 3.1, 7.9, 12.3, 19.1 }, { 4.3, 6.7, 14.1, 17.3 } };
        for (size_t c = 0; c < 2; ++c) { heard_[c].prepare ((int) (0.022 * fs_)); for (int k = 0; k < 4; ++k) at_[c][k] = (int) (0.001 * ms[c][k] * fs_); }
        deep_.set (fs_, 150.0);
    }
    void empty() noexcept override { for (auto& c : loss_) for (auto& f : c) f.clear(); for (auto& d : heard_) d.reset(); deep_.clear(); }
    void design() noexcept override
    {
        fit (90.0);
        for (int c = 0; c < 2; ++c) { lose (loss_[c][0], kBox[c][0] + kBox[c][1] + kBox[c][2] + kBox[c][3]); lose (loss_[c][1], kBox[c][4]); }
        even (0.95, 150.0);
    }

private:
    static constexpr float level_[4] { 0.55f, 0.42f, -0.36f, 0.3f };
    own::Line box_[2][5], entry_[2][4];
    own::Loss loss_[2][2];
    std::array<dsp::DelayLine, 2> heard_;
    Corner deep_;
    int at_[2][4] {};
};
} // namespace

void addSmallSpace (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.small-space"; i.name = "Small Space"; i.reference = "Darkglass Anagram Room Reverb";
    i.note = "Follows the published controls and description. All-passes inside all-passes; below 150 Hz the reverb stays in the middle. The structure is our own.";
    i.params = { ten ("wet", "Wet", 5), decay (0.15f, 2.5f, 1), ten ("damping", "Damping", 5), ten ("modulation", "Modulation", 5), ten ("hicut", "Hi Cut", 0), ten ("locut", "Lo Cut", 0), ten ("dry", "Dry", 10), knob::trails() };
    addBlock<own::Panel<Boxes>> (r, i);
}
} // namespace mr::reverb
