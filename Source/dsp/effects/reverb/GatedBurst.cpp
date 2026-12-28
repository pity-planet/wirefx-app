// Gated Burst: the thick, straight-walled burst of the 1980s drum sound.
//
//   in, one channel -> two corners -> short all-passes -> tape -> 96 taps a side, in four
//   groups -> a low-pass and a high-pass per group -> short all-passes -> out
//
// Nothing goes round, so there is no tail: the burst keeps its level, or grows, until its
// last tap and is over. The filters of the groups let the end of the burst be darker or
// thinner than its beginning.
#include "Extras.h"
#include "Networks.h"
#include "Parts.h"
#include "Sections.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class GatedBurst : public ReverbBlock
{
public:
    enum { decayP, predelayP, highP, lowP, mixP, riseP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kTaps = 96, kGroups = 4;

    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Length" : ""; }

protected:
    void build() override
    {
        delay_.prepare (fs_, 500.0); tape_.prepare ((int) (kLongest * fs_) + kGrid);
        for (auto& f : edge_) f.lowpass (fs_, 11000.0, 0.7);
        thin_.set (fs_, 90.0);
        const int before[3][2] { { 71, 71 }, { 157, 157 }, { 293, 293 } }, after[2][2] { { 101, 113 }, { 227, 199 } };
        const auto lay = [this] (AllpassBank<2>& a, const int (&d)[2], float gain)
        {
            a.prepare (fs_, (int) (0.008 * fs_) + 64, false);
            for (int c = 0; c < 2; ++c) a.delay.aim (c, std::max (2, (int) std::lround (d[c] / 48000.0 * fs_)));
            a.delay.arrive(); a.gain (gain); a.snap();
        };
        for (size_t k = 0; k < 3; ++k) lay (front_[k], before[k], 0.62f);
        for (size_t k = 0; k < 2; ++k) lay (back_[k], after[k], 0.55f);
        high_.prepare (fs_, 30.0); low_.prepare (fs_, 30.0); step_ = (float) (1.0 / (0.04 * fs_));
        dsp::Noise noise (0xB0057u);
        for (auto& side : draw_) for (auto& d : side) { d.jitter = 0.48 * noise.next(); d.sign = noise.next() < 0.0 ? -1.0f : 1.0f; }
    }
    void clear() noexcept override
    {
        delay_.clear(); tape_.clear(); thin_.clear(); edge_[0].reset(); edge_[1].reset();
        for (auto& a : front_) a.reset();
        for (auto& a : back_) a.reset();
        for (auto& g : tone_) for (auto& f : g) f.clear();
        fading_ = false; fade_ = 0.0f;
    }
    void settings (bool now) noexcept override
    {
        mix (value (mixP), LineSection::gain (value (levelP)));
        delay_.set (value (predelayP), now);
        high_.set (value (highP)); low_.set (value (lowP));
        trails (isOn (trailsP), value (decayP) + 0.001 * value (predelayP) + 0.06);
        show (0, value (decayP));
        due_ = true;
        if (now) { high_.snap(); low_.snap(); tune(); active_ = 0; draw (sets_[0]); }
    }
    void tick() noexcept override
    {
        const bool moving = ! (high_.resting() && low_.resting());
        high_.tick(); low_.tick(); if (moving) tune();
        if (due_ && ! fading_) { draw (sets_[1 - active_]); fading_ = true; fade_ = 0.0f; }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[kGrid], other[kGrid];
        for (int i = 0; i < n; ++i) x[i] = other[i] = 0.5f * (l[i] + r[i]);
        delay_.process (x, other, n);
        for (int i = 0; i < n; ++i)
        {
            alignas (32) float v[2] { (float) edge_[1].process (edge_[0].process (thin_.high (0, x[i]))), 0.0f };
            for (auto& a : front_) a.process (v, 0.0f);
            x[i] = v[0];
        }
        tape_.write (x, n);
        float mixIn[kGrid] {};
        if (fading_) for (int i = 0; i < n; ++i) mixIn[i] = fade_ = std::min (1.0f, fade_ + step_);
        float y[2][kGrid] {};
        for (size_t c = 0; c < 2; ++c) for (size_t g = 0; g < kGroups; ++g)
        {
            float a[kGrid] {}, b[kGrid] {};
            play (sets_[active_], c, g, a, n);
            if (fading_) { play (sets_[1 - active_], c, g, b, n); for (int i = 0; i < n; ++i) a[i] += mixIn[i] * (b[i] - a[i]); }
            auto& f = tone_[g];
            for (int i = 0; i < n; ++i) y[c][i] += f[1].high ((int) c, f[0].low ((int) c, a[i]));
        }
        tape_.move (n);
        if (fading_ && fade_ >= 1.0f) { fading_ = false; active_ = 1 - active_; }
        for (int i = 0; i < n; ++i)
        {
            alignas (32) float v[2] { y[0][i], y[1][i] };
            for (auto& a : back_) a.process (v, 0.0f);
            outL[i] = kLevel * v[0]; outR[i] = kLevel * v[1];
        }
    }

private:
    static constexpr double kLongest = 1.5;
    static constexpr float kLevel = 1.35f;
    struct Draw { double jitter = 0.0; float sign = 1.0f; };
    struct Set { int at[2][kTaps] {}; float gain[2][kTaps] {}; };
    void draw (Set& s) noexcept
    {
        due_ = false;
        const double length = value (decayP) * fs_ - 0.004 * fs_, rise = 0.01 * value (riseP);
        for (size_t c = 0; c < 2; ++c)
        {
            double power = 0.0;
            for (size_t k = 0; k < kTaps; ++k)
            {
                // The grid is a little closer at the start, where the burst has to be dense at once.
                const double u = std::pow (((double) k + 0.5 + draw_[c][k].jitter) / kTaps, 1.15);
                const double g = std::pow (10.0, 0.5 * rise * (u - 0.5)) * std::min (1.0, (1.0 - u) * 40.0 + 0.3);
                s.at[c][k] = (int) (u * length); s.gain[c][k] = (float) g * draw_[c][k].sign; power += g * g;
            }
            for (float& g : s.gain[c]) g *= (float) (1.0 / std::sqrt (power));
        }
    }
    void play (const Set& s, size_t c, size_t group, float* to, int n) const noexcept
    {
        constexpr size_t part = kTaps / kGroups;
        for (size_t k = group * part; k < (group + 1) * part; ++k) addScaled (to, tape_.run (s.at[c][k]), s.gain[c][k], n);
    }
    // Both filters work the more the later a group is: up to three octaves at the end.
    void tune() noexcept
    {
        for (int g = 0; g < kGroups; ++g)
        {
            const double u = (g + 0.4) / kGroups;
            tone_[(size_t) g][0].set (fs_, 9000.0 * std::exp2 (high_.end() / 3.0 * u)); tone_[(size_t) g][1].set (fs_, 60.0 * std::exp2 (-low_.end() / 3.0 * u));
        }
    }
    PreDelay delay_;
    Tape tape_;
    std::array<dsp::Biquad, 2> edge_;
    Corner thin_;
    std::array<AllpassBank<2>, 3> front_;
    std::array<AllpassBank<2>, 2> back_;
    std::array<std::array<Corner, 2>, kGroups> tone_;
    std::array<std::array<Draw, kTaps>, 2> draw_ {};
    std::array<Set, 2> sets_ {};
    Glide high_, low_;
    float fade_ = 0.0f, step_ = 0.001f;
    size_t active_ = 0;
    bool fading_ = false, due_ = false;
};
} // namespace

void addGatedBurst (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.gated-burst"; i.name = "Gated Burst"; i.reference = "AMS RMX16, NonLin 2";
    i.note = "A dense burst that keeps its level and then stops at once, one channel in and two out, as heard on the drums of the 1980s. Our own design after the published behaviour; ranges and tap pattern are ours, and Rise is an addition.";
    i.params = { logParam ("decay", "Decay", Unit::seconds, 0.1f, 1.5f, 0.45f, true), predelay (0, 500, 0), linear ("highfilter", "High Filter", Unit::none, -9, 0, -3), linear ("lowfilter", "Low Filter", Unit::none, -9, 0, 0), knob::mix (36),
                 linear ("rise", "Rise", Unit::percent, -100, 100, 30), levelDb(), knob::trails() };
    addBlock<GatedBurst> (r, i);
}
} // namespace mr::reverb
