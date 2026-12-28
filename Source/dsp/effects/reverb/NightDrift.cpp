// Night Drift: two large loops made of all-passes inside all-passes.
//
//   in -> three all-passes -> ( all-pass around two others ) -> delay -> loss
//                          -> ( all-pass around two others ) -> delay -> loss -> other side
//
// Dark puts a shifter into the loop: the octave below, then the one below that. Rise has a
// hand on the volume of the input. Dream stirs the whole tail with a vibrato, and Hold
// closes the loops without a loss so that one can play over the chord. Behind the tail a
// moving delay bends its pitch in one of three ways.
#include "Cells.h"
#include "Extras.h"
#include "PitchVoice.h"
#include "Sections.h"

namespace mr::reverb
{
namespace
{
using namespace knob;
using own::Line;
using own::Loss;

// An all-pass whose delay contains two more.
struct Nest
{
    Line outer, first, second;
    float pass (float x, float g) noexcept
    {
        const float d = second.pass (first.pass (outer.read(), 0.45f), -0.4f), v = x - g * d;
        outer.push (v);
        return d + g * v;
    }
};

class NightDrift : public ReverbBlock
{
public:
    enum { decayP, filterP, mixP, depthP, xP, modeP, rateP, shapeP, holdP, levelP, trailsP };
    enum { dark, rise, dream };
    using ReverbBlock::ReverbBlock;
    static constexpr double kNest[2][2][3] { { { 127.3, 41.9, 58.7 }, { 97.1, 31.3, 47.9 } }, { { 119.9, 37.7, 63.1 }, { 101.3, 34.9, 43.3 } } }; // [side][half]: outer, two inside
    static constexpr double kGap[2][2] { { 88.3, 113.7 }, { 93.1, 107.9 } }, kEntry[3][2] { { 6.1, 6.7 }, { 13.3, 12.1 }, { 27.7, 29.9 } };

protected:
    void build() override
    {
        for (int c = 0; c < 2; ++c)
        {
            for (int h = 0; h < 2; ++h) { auto& n = nest_[c][h]; const auto& ms = kNest[c][h]; n.outer.prepare (fs_, ms[0] + 4.0); n.first.prepare (fs_, ms[1] + 4.0); n.second.prepare (fs_, ms[2] + 4.0); gap_[c][h].prepare (fs_, kGap[c][h] + 4.0); }
            for (int k = 0; k < 3; ++k) entry_[k][c].prepare (fs_, kEntry[k][c] + 2.0);
            bend_[c].prepare (fs_, 80.0); voice_[(size_t) c].prepare (fs_, { 2, 90.0, 12.0, 0.0 }, 1.0, 0xD0A2u + (uint32_t) c);
        }
        thin_.set (fs_, 38.0); swell_.prepare (fs_); filter_.prepare (fs_); drift_.prepare (fs_, 0x57E9u); drift_.pace (1.7);
        for (auto* g : { &hand_, &below_, &sung_, &kept_, &feed_, &ownDepth_, &vibrato_, &stir_ }) g->prepare (fs_, 45.0);
    }
    void clear() noexcept override
    {
        for (int c = 0; c < 2; ++c)
        {
            for (int h = 0; h < 2; ++h) { nest_[c][h].outer.clear(); nest_[c][h].first.clear(); nest_[c][h].second.clear(); gap_[c][h].clear(); loss_[c][h].clear(); }
            for (auto& k : entry_) k[c].clear();
            bend_[c].clear(); voice_[(size_t) c].reset();
        }
        thin_.clear(); swell_.clear(); filter_.clear(); drift_.reset(); phase_ = shake_ = 0.0;
        lay (true);
    }
    void settings (bool now) noexcept override
    {
        mix (value (mixP), LineSection::gain (value (levelP)));
        const int mode = choice (modeP); const bool hold = isOn (holdP), still = hold && mode == dream; const double x = 0.01 * value (xP), tone = 0.1 * value (filterP);
        const double decay = still ? kNever : (hold ? std::max (30.0, value (decayP)) : value (decayP)), low = mode == dark ? 1.05 : 0.8, high = 0.15 + 0.45 * tone;
        double mean = 0.0;
        for (int c = 0; c < 2; ++c) for (int h = 0; h < 2; ++h)
        {
            const double t = 0.001 * (kNest[c][h][0] + kNest[c][h][1] + kNest[c][h][2] + kGap[c][h]); mean += 0.25 * t;
            loss_[c][h].corners (fs_, 240.0, 2000.0 + 3500.0 * tone); loss_[c][h].set (t, decay, low, high);
        }
        for (int b = 0; b < kBands; ++b) show (b, still ? kNever : loss_[0][0].decay (kBandHz[b], fs_, 0.001 * (kNest[0][0][0] + kNest[0][0][1] + kNest[0][0][2] + kGap[0][0])));
        filter_.set (420.0 * std::pow (14000.0 / 420.0, tone), true, now);
        const Return round = Return::of (mode == dark ? 0.7 * x : 0.0, 0.0, -12.0, 4, mean, decay * low);
        sung_.set (round.gain); kept_.set (round.keep); below_.set (mode == dark ? 1.2 * x : 0.0);
        for (auto& v : voice_) v.tune (0.5, 4000.0);
        swell_.time (0.08 * std::pow (40.0, x)); hand_.set (mode == rise ? 1.0 : 0.0);
        feed_.set (still ? 0.0 : 1.0); stir_.set (still ? 0.0 : 0.45);
        rate_ = value (rateP); shape_ = choice (shapeP);
        // Delays in ms whose movement bends the pitch by so many cents.
        const auto cents = [] (double c, double hz) { return 1000.0 * (std::exp2 (c / 1200.0) - 1.0) / (2.0 * kPi * hz); };
        ownDepth_.set (std::min (cents (0.5 * value (depthP), rate_), 18.0)); vibrato_.set (mode == dream ? cents (36.0 * x, kShakeHz) : 0.0);
        if (now) for (auto* g : { &hand_, &below_, &sung_, &kept_, &feed_, &ownDepth_, &vibrato_, &stir_ }) g->snap();
        if (! still || now) trim (0.95 * std::pow (1.0 - std::pow (10.0, -6.0 * mean / std::min (decay, 60.0)), 0.3));
        trails (isOn (trailsP), still ? kNever : decay * std::max (1.0, low) * Return::longer (mode == dark ? x : 0.0) + 0.9);
        if (now) lay (true);
    }
    void tick() noexcept override
    {
        swell_.tick(); filter_.tick(); drift_.tick();
        for (auto* g : { &hand_, &below_, &sung_, &kept_, &feed_, &ownDepth_, &vibrato_, &stir_ }) g->tick();
        phase_ += rate_ * (1.0 + 0.15 * drift_.at (0)) * kGrid / fs_; phase_ -= std::floor (phase_);
        shake_ += kShakeHz * (1.0 + 0.08 * drift_.at (1)) * kGrid / fs_; shake_ -= std::floor (shake_);
        lay (false);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        swell_.listen (l, r, n);
        const bool octave = ! (below_.resting() && below_.end() == 0.0f);
        for (int i = 0; i < n; ++i)
        {
            const float open = feed_.next() * (1.0f + hand_.next() * (swell_.next() - 1.0f)), below = below_.next(), sung = sung_.next(), kept = kept_.next();
            const float in[2] { open * l[i], open * r[i] };
            const float back[2] { gap_[0][1].read(), gap_[1][1].read() };
            float y[2] {};
            for (int c = 0; c < 2; ++c)
            {
                float v = in[c];
                for (auto& k : entry_) v = k[c].pass (v, 0.6f);
                float b = c == 0 ? back[1] : -back[0];
                float w = 0.0f;
                if (octave) { w = thin_.high (c, voice_[(size_t) c].process (b)); b = kept * b + sung * w; } else voice_[(size_t) c].hear (b);
                const float a = nest_[c][0].pass (v + b, 0.52f), m = loss_[c][0].run (gap_[c][0].read());
                gap_[c][0].push (a);
                const float e = nest_[c][1].pass (m, -0.5f);
                gap_[c][1].push (loss_[c][1].run (e));
                y[c] += 0.40f * a + 0.52f * e + 0.45f * gap_[c][1].tap (0.41f) + below * w;
                y[1 - c] += 0.40f * gap_[c][0].tap (0.57f) - 0.36f * nest_[c][1].outer.tap (0.37f);
            }
            for (int c = 0; c < 2; ++c) { const float v = bend_[c].read(); bend_[c].push (y[c]); y[c] = v; }
            outL[i] = y[0]; outR[i] = y[1];
        }
        filter_.process (outL, outR, n);
    }

private:
    static constexpr double kShakeHz = 5.1;
    // Course of the delay over one turn, -1 .. 1: a sine; a quick pull and a slow return;
    // or a long sagging that recovers near the end.
    double wave (double p) const noexcept
    {
        p -= std::floor (p);
        if (shape_ == 0) return std::sin (2.0 * kPi * p);
        const double turn = shape_ == 1 ? 0.24 : 0.78, t = p < turn ? p / turn : (1.0 - p) / (1.0 - turn);
        return -0.6 * std::cos (kPi * t);
    }
    void lay (bool now) noexcept
    {
        const auto put = [now] (Line& line, double to) { if (now) line.jump (to); else line.to (to); };
        const auto at = [this] (double ms) { return std::round (0.001 * ms * fs_); };
        for (int c = 0; c < 2; ++c)
        {
            for (int h = 0; h < 2; ++h)
            {
                const double s = stir_.end() * 0.001 * fs_, a = s == 0.0 ? 0.0 : s * drift_.at (2 + 2 * c + h), b = s == 0.0 ? 0.0 : s * drift_.at (6 + 2 * c + h);
                put (nest_[c][h].outer, at (kNest[c][h][0])); put (nest_[c][h].first, at (kNest[c][h][1]) + a); put (nest_[c][h].second, at (kNest[c][h][2]) + b); put (gap_[c][h], at (kGap[c][h]));
            }
            for (int k = 0; k < 3; ++k) put (entry_[k][c], at (kEntry[k][c]));
            put (bend_[c], 3.0 + 0.001 * fs_ * (ownDepth_.end() * (1.0 + wave (phase_ + 0.22 * c)) + vibrato_.end() * (1.0 + std::sin (2.0 * kPi * (shake_ + 0.08 * c)))));
        }
    }
    Nest nest_[2][2];
    Line gap_[2][2], entry_[3][2], bend_[2];
    Loss loss_[2][2];
    std::array<PitchVoice, 2> voice_;
    Corner thin_;
    Swell swell_;
    Cut filter_ { Cut::Kind::high };
    Glide hand_, below_, sung_, kept_, feed_, ownDepth_, vibrato_, stir_;
    Drift<10> drift_;
    double phase_ = 0.0, shake_ = 0.0, rate_ = 0.5;
    int shape_ = 0;
};
} // namespace

void addNightDrift (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.night-drift"; i.name = "Night Drift"; i.reference = "Walrus Audio Slö";
    i.note = "Three slow spaces: Dark with an octave below, Rise that swells every note, and Dream with vibrato, whose tail Hold keeps as a pad to play over. X sets the octave, the swell time or the vibrato. Our own design after the published controls.";
    i.params = { decay (0.8f, 40, 7), linear ("filter", "Filter", Unit::none, 0, 10, 5.5f), knob::mix (42), percent ("depth", "Depth", 45), percent ("x", "X", 55), choices ("mode", "Mode", { "Dark", "Rise", "Dream" }, 0),
                 logParam ("rate", "Rate", Unit::hertz, 0.05f, 5, 0.45f, true), choices ("shape", "Shape", { "Sine", "Warp", "Sink" }, 2), choices ("hold", "Hold", { "Off", "On" }, 0), levelDb(), knob::trails() };
    addBlock<NightDrift> (r, i);
}
} // namespace mr::reverb
