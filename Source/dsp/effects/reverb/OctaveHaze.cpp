// Octave Haze: a tail that listens to itself at double speed.
//
//   in -> (+) -> five all-passes -> long delay -+-> loss -> (+) other side
//                                       |       |            ^
//                                       +-- two heads, twice as fast, in turn
//
// The heads run along the same memory the tail lives in, one fading in while the other fades
// out, three times a second. That is rough by itself; on the way round it passes five
// all-passes again and again and turns into a soft octave that piles up behind a note.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class FastHeads : public own::Engine
{
public:
    static constexpr const char* kOwn[4] { "intensity" };
    static constexpr Curve kCurve { 5.0, 0.85, 300.0, 0.45, 4000.0 };
    static constexpr double kDepth = 0.4, kRate = 0.35, kLonger = 1.6, kLate = 0.8;
    static constexpr double kPass[2][5] { { 19.7, 31.1, 47.3, 67.9, 89.7 }, { 21.1, 29.3, 49.9, 63.7, 93.1 } }, kLong[2] { 331.0, 347.0 }, kRun = 290.0;

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = up_.next(), k = keep_.next(), h = shown_.next();
            float y[2], octave[2], end[2];
            place_ += run_; if (place_ >= 1.0) place_ -= 1.0;
            for (size_t c = 0; c < 2; ++c)
            {
                end[c] = loss_[c].run (long_[c].read());
                float o = 0.0f;
                for (int j = 0; j < 2; ++j)
                {
                    double p = place_ + 0.5 * j + 0.23 * (double) c; p -= std::floor (p);
                    // Hann windows: at any time the squares of the two add up to about one.
                    const float w = (float) std::min (1.0, 1.35 * std::min (p, 1.0 - p) * 2.0);
                    o += w * w * (3.0f - 2.0f * w) * (float) tape_[c].readLinear (2.0 + (1.0 - p) * span_);
                }
                octave[c] = settled (thin_.high ((int) c, top_[c].process (o).low));
            }
            for (size_t c = 0; c < 2; ++c)
            {
                float v = (c == 0 ? xl[i] : xr[i]) + (c == 0 ? k : -k) * end[1 - c] + g * octave[1 - c];
                float inner = 0.0f;
                for (int j = 0; j < 5; ++j) { v = pass_[c][j].pass (v, j & 1 ? -0.6f : 0.6f); if (j == 2) inner = v; }
                long_[c].push (v); tape_[c].push (v);
                y[c] = 0.5f * v + 0.4f * inner + 0.5f * end[c] + 0.35f * long_[c].tap (0.43f) + h * octave[c];
            }
            outL[i] = y[0] - 0.3f * long_[1].tap (0.27f); outR[i] = y[1] - 0.3f * long_[0].tap (0.31f);
        }
    }

protected:
    void build() override
    {
        for (size_t c = 0; c < 2; ++c) { for (int j = 0; j < 5; ++j) add (pass_[c][j], kPass[c][j], 0.6); add (long_[c], kLong[c]); tape_[c].prepare ((int) (0.001 * (kRun + 10.0) * fs_)); top_[c].set (fs_, 5200.0, 0.6); }
        thin_.set (fs_, 110.0); for (auto* g : { &up_, &keep_, &shown_ }) g->prepare (fs_, 40.0);
        span_ = 0.001 * kRun * fs_; run_ = 1.0 / span_;
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); for (size_t c = 0; c < 2; ++c) { tape_[c].reset(); top_[c].reset(); } thin_.clear(); place_ = 0.0; quick_ = true; }
    void design() noexcept override
    {
        fit (400.0);
        for (int c = 0; c < 2; ++c) { double t = kLong[c]; for (double ms : kPass[c]) t += ms; lose (loss_[c], t); }
        even (0.92, 590.0);
    }
    void move() noexcept override
    {
        // What the octave brings is taken from the plain way, and never more than both can bear.
        const double x = 0.01 * now_.own[0], share = 0.62 * x;
        up_.set (0.8 * share * std::pow (10.0, -0.003 * 590.0 * scale_ / now_.decay)); keep_.set (std::sqrt (1.0 - share * share)); shown_.set (0.75 * x);
        for (auto* g : { &up_, &keep_, &shown_ }) { if (quick_) g->snap(); g->tick(); }
        quick_ = false;
    }

private:
    own::Line pass_[2][5], long_[2];
    own::Loss loss_[2];
    std::array<dsp::DelayLine, 2> tape_;
    std::array<dsp::Svf, 2> top_;
    Corner thin_;
    Glide up_, keep_, shown_;
    double place_ = 0.0, span_ = 14000.0, run_ = 0.0001;
    bool quick_ = true;
};
} // namespace

void addOctaveHaze (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.octave-haze"; i.name = "Octave Haze"; i.reference = "Line 6 M9/M13 and Helix Legacy Octo";
    i.note = "Follows the published controls and description. The tail reads itself at double speed and becomes a soft octave; the structure is our own.";
    i.params = { decay (0.2f, 20, 6), percent ("intensity", "Intensity", 64), knob::mix (40), toneKnob (5), outLowCut(), outHighCut(), predelay (0, 200, 0), levelDb(), knob::trails() };
    addBlock<own::Panel<FastHeads>> (r, i);
}
} // namespace mr::reverb
