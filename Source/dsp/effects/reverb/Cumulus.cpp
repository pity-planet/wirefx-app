// Cumulus: a cloud without a first echo.
//
//   in L -> 12 long all-passes, each longer than the last -> loss -> delay --+--> in R chain
//   in R -> 12 long all-passes, each longer than the last -> loss -> delay --+--> in L chain
//                 |      |      |      |
//                 +------+------+------+--> out, the later the louder
//
// One pass through a chain takes more than half a second and is nothing but diffusion, so
// the sound gathers in the shape of a bell and has no edges. The two chains close on each
// other. Every all-pass moves on a slow sine of its own.
#include "Cells.h"
#include "Extras.h"
#include "Sections.h"

namespace mr::reverb
{
namespace
{
using namespace knob;
using own::Line;
using own::Loss;

class Cumulus : public ReverbBlock
{
public:
    enum { decayP, predelayP, mixP, toneP, modP, diffusionP, lowP, levelP, trailsP, holdP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kLinks = 12;
    static constexpr double kMs[2][kLinks] {
        { 4.73, 7.61, 11.27, 16.03, 21.79, 27.91, 34.67, 42.19, 50.33, 59.51, 69.07, 80.23 },
        { 5.17, 8.09, 12.31, 15.13, 22.93, 29.21, 33.41, 43.87, 48.79, 61.13, 67.43, 82.51 } };
    static constexpr double kGapMs[2] { 61.9, 57.3 };
    static constexpr int kTap[4] { 4, 7, 9, 11 };

protected:
    void build() override
    {
        for (int c = 0; c < 2; ++c) { for (int k = 0; k < kLinks; ++k) link_[c][k].prepare (fs_, kMs[c][k] + 8.0); gap_[c].prepare (fs_, kGapMs[c] + 8.0); }
        delay_.prepare (fs_, 1000.0); shelf_.prepare (fs_, 240.0, 3500.0);
        for (auto* g : { &soft_, &feed_, &depth_ }) g->prepare (fs_, 40.0);
    }
    void clear() noexcept override
    {
        for (int c = 0; c < 2; ++c) { for (auto& l : link_[c]) l.clear(); gap_[c].clear(); loss_[c].clear(); }
        delay_.clear(); shelf_.clear();
        for (int k = 0; k < 2 * kLinks + 2; ++k) phase_[k] = std::fmod (0.381966 * k, 1.0);
        lay (true);
    }
    void settings (bool now) noexcept override
    {
        mix (value (mixP), LineSection::gain (value (levelP)));
        const bool hold = isOn (holdP); const double tone = 0.1 * value (toneP), low = 0.01 * value (lowP), decay = hold ? kNever : value (decayP);
        delay_.set (value (predelayP), now);
        shelf_.set (-6.0 + 11.0 * low, -5.0 + 10.0 * tone, now);
        feed_.set (hold ? 0.0 : 1.0); soft_.set (0.42 + 0.0024 * value (diffusionP)); depth_.set (hold ? 0.0 : 0.01 * value (modP));
        if (now) for (auto* g : { &soft_, &feed_, &depth_ }) g->snap();
        rate_ = 0.11 + 0.0035 * value (modP);
        double all = 0.0;
        for (int c = 0; c < 2; ++c)
        {
            double t = kGapMs[c]; for (double ms : kMs[c]) t += ms;
            loss_[c].corners (fs_, 260.0, 2600.0 * std::pow (2.8, tone)); loss_[c].set (0.001 * t, decay, 0.5 + 0.8 * low, 0.2 + 0.4 * tone); all += 0.0005 * t;
        }
        for (int b = 0; b < kBands; ++b) show (b, hold ? kNever : loss_[0].decay (kBandHz[b], fs_, all));
        if (! hold || now) trim (0.80 * std::pow (1.0 - std::pow (10.0, -6.0 * all / std::min (decay, 60.0)), 0.3));
        trails (isOn (trailsP), hold ? kNever : value (decayP) * 1.3 + 0.001 * value (predelayP) + 1.2);
        if (now) lay (true);
    }
    void tick() noexcept override { shelf_.tick(); for (auto* g : { &soft_, &feed_, &depth_ }) g->tick(); lay (false); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid];
        for (int i = 0; i < n; ++i) { x[0][i] = l[i]; x[1][i] = r[i]; }
        delay_.process (x[0], x[1], n);
        for (int i = 0; i < n; ++i)
        {
            const float g = soft_.next(), in = feed_.next(); (void) depth_.next();
            const float back[2] { gap_[0].read(), gap_[1].read() };
            float y[2] {};
            for (int c = 0; c < 2; ++c)
            {
                // The sign on one of the crossings keeps low notes from piling up.
                float v = in * x[c][i] + (c == 0 ? back[1] : -back[0]);
                for (int k = 0; k < kLinks; ++k)
                {
                    v = link_[c][k].pass (v, k % 2 ? -g : g);
                    if (k == kTap[0]) y[c] += 0.28f * v; else if (k == kTap[1]) y[1 - c] -= 0.46f * v; else if (k == kTap[2]) y[c] -= 0.58f * v; else if (k == kTap[3]) y[c] += 0.62f * v;
                }
                gap_[c].push (loss_[c].run (v));
            }
            outL[i] = y[0]; outR[i] = y[1];
        }
        shelf_.process (outL, outR, n);
    }

private:
    void lay (bool now) noexcept
    {
        for (int c = 0; c < 2; ++c) for (int k = 0; k <= kLinks; ++k)
        {
            double& p = phase_[c * (kLinks + 1) + k];
            p += rate_ * (1.0 + 0.083 * ((5 * k + 3 * c) % 7)) * kGrid / fs_; p -= std::floor (p);
            Line& line = k < kLinks ? link_[c][k] : gap_[c];
            const double ms = k < kLinks ? kMs[c][k] : kGapMs[c], d = depth_.end(), rest = std::round (0.001 * ms * fs_);
            const double to = d == 0.0 ? rest : rest + d * 0.001 * fs_ * std::min (0.9, 0.03 * ms) * std::sin (2.0 * kPi * p);
            if (now) line.jump (to); else line.to (to);
        }
    }
    Line link_[2][kLinks], gap_[2];
    Loss loss_[2];
    PreDelay delay_;
    ShelfPair shelf_;
    Glide soft_, feed_, depth_;
    double phase_[2 * kLinks + 2] {}, rate_ = 0.2;
};
} // namespace

void addCumulus (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.cumulus"; i.name = "Cumulus"; i.reference = "Strymon BigSky, Cloud";
    i.note = "A huge soft reverb that gathers behind the note instead of answering it, with its own controls for diffusion and low end. Our own design after the published controls and description.";
    i.params = { decay (0.6f, 60, 8), predelay (0, 1000, 0), knob::mix (42), toneKnob (6), percent ("mod", "Mod", 45), percent ("diffusion", "Diffusion", 65), percent ("lowend", "Low End", 55), levelDb(), knob::trails(), infinite() };
    addBlock<Cumulus> (r, i);
}
} // namespace mr::reverb
