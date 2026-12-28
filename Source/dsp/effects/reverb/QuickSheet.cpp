// Quick Sheet: a plate folded eleven times.
//
//   in -> two all-passes -> (+) -> [ turn both sides by 45 degrees, hold one of them back ] x 11 -+-> out
//                            ^                                                                    |
//                            +---------------- loss <- one long delay a side <--------------------+
//
// Each fold doubles the number of echoes and loses no energy: one pass makes two thousand of
// them. The folds go from under a millisecond to eighty, so the plate is thick at once.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class Folded : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 2.0, 0.9, 250.0, 0.65, 6500.0 };
    static constexpr double kDepth = 0.5, kRate = 0.6, kLonger = 1.0, kLate = 0.15;
    static constexpr int kFolds = 11;
    static constexpr double kFold[kFolds] { 0.71, 1.37, 2.39, 3.97, 6.13, 9.71, 15.1, 23.3, 35.9, 54.7, 81.1 }, kBack[2] { 97.3, 113.9 }, kEntry[2][2] { { 1.9, 4.7 }, { 2.3, 4.1 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, l = 0.0f, r = 0.0f;
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.6f);
            float a = x[0] + loss_[0].run (back_[1].read()), b = x[1] - loss_[1].run (back_[0].read());
            for (int k = 0; k < kFolds; ++k)
            {
                const float s = 0.70710678f * (a + b), d = 0.70710678f * (a - b);
                a = s; b = fold_[k].read(); fold_[k].push (d);
                if (k == 6) { l += 0.6f * a; r += 0.6f * b; } else if (k == 9) { l -= 0.55f * b; r += 0.55f * a; }
            }
            back_[0].push (a); back_[1].push (b);
            outL[i] = l + 0.7f * a; outR[i] = r + 0.7f * b;
        }
    }

protected:
    void build() override
    {
        for (int k = 0; k < kFolds; ++k) add (fold_[k], kFold[k], k > 3 ? 0.3 : 0.0);
        for (int c = 0; c < 2; ++c) { add (back_[c], kBack[c], 0.35); for (int k = 0; k < 2; ++k) add (entry_[c][k], kEntry[c][k]); }
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); }
    void design() noexcept override
    {
        fit (130.0); for (int c = 0; c < 2; ++c) lose (loss_[c], kBack[1 - c] + 117.0);
        even (1.0, 222.0);
    }

private:
    own::Line fold_[kFolds], back_[2], entry_[2][2];
    own::Loss loss_[2];
};
} // namespace

void addQuickSheet (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.quick-sheet"; i.name = "Quick Sheet"; i.reference = "Darkglass Anagram Plate Reverb";
    i.note = "Follows the published controls and description. One pass folds the sound eleven times, which makes thousands of echoes; the structure is our own.";
    i.params = { ten ("wet", "Wet", 4.5f), decay (0.4f, 8, 2.8f), ten ("damping", "Damping", 5), ten ("modulation", "Modulation", 5), ten ("hicut", "Hi Cut", 0), ten ("locut", "Lo Cut", 0), ten ("dry", "Dry", 10), knob::trails() };
    addBlock<own::Panel<Folded>> (r, i);
}
} // namespace mr::reverb
