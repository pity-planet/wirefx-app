// Umbra: a dark pad whose two halves are played at pitches of their own.
//
//   in -> (+) -> lag -> 4 all-passes a side -> six long lines, each hearing all the others
//          ^                                     | lines 1 3 5 -> pitch A -+
//          |                                     | lines 2 4 6 -> pitch B -+-> crush -> filter -> out
//          +---------------- Multiply x limiter <-------------------------------------------+
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

class Umbra : public ReverbBlock
{
public:
    enum { decayP, pitchAP, pitchBP, crushP, lagP, mixP, multiplyP, filterP, holdP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kLines = 6;
    static constexpr double kMs[kLines] { 67.3, 79.9, 96.7, 113.9, 134.3, 157.1 }, kIn[2][4] { { 4.1, 9.7, 17.3, 31.9 }, { 4.9, 8.3, 19.1, 29.3 } };

protected:
    void build() override
    {
        for (int i = 0; i < kLines; ++i) { line_[i].prepare (0.001 * kMs[i] * fs_ + 80.0); length_[i] = prime (0.001 * kMs[i] * fs_); }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) in_[c][k].prepare (0.001 * kIn[c][k] * fs_);
        lag_.prepare (fs_, 1500.0); a_.prepare (fs_, 24.0, 11u); b_.prepare (fs_, 24.0, 23u); crush_.prepare (fs_); for (auto& t : tone_) t.prepare (fs_);
        keeper_.prepare (fs_, 0.7);
        for (auto* g : { &open_, &again_, &top_ }) g->prepare (fs_, 30.0);
        for (auto& g : keep_) g.prepare (fs_, 30.0);
        for (auto& t : thin_) t.set (fs_, 45.0);
    }
    void clear() noexcept override
    {
        for (auto& l : line_) l.clear();
        for (auto& s : in_) for (auto& p : s) p.clear();
        for (auto& d : dull_) d.s = 0.0f;
        for (auto& t : thin_) t.reset();
        lag_.clear(); a_.clear(); b_.clear(); crush_.clear(); for (auto& t : tone_) t.clear(); keeper_.clear(); back_.clear(); sway_.clear();
        for (int i = 0; i < kLines; ++i) place_[i].jump (length_[i]);
    }
    void settings (bool now) noexcept override
    {
        const bool held = isOn (holdP); const double decay = held || atMax (decayP) ? kNever : value (decayP);
        for (int i = 0; i < kLines; ++i) keep_[i].set (fading (length_[i], decay, fs_));
        open_.set (held ? 0.0 : 1.0); again_.set (held ? 0.0 : 0.0088 * value (multiplyP)); top_.set (decay >= kNever ? 1.0 : Dull::of (5200.0, fs_));
        a_.set (value (pitchAP), value (pitchAP), now); b_.set (value (pitchBP), value (pitchBP), now);
        crush_.set (0.01 * value (crushP), now); lag_.set (value (lagP), now);
        // Bass goes to the right of the middle, treble to the left of it: there one filter hands over to the other.
        const double f = 0.01 * value (filterP); const int side = f > 0.0 ? 1 : 0; if (now) { side_ = side; over_ = 1.0f; } else if (side != side_ && over_ >= 1.0f) { side_ = side; over_ = 0.0f; tone_[side].clear(); tone_[side].set (side == 1 ? between (25.0, 2500.0, f) : between (17000.0, 260.0, -f), 0.9, true); }
        tone_[side_].set (side_ == 1 ? between (25.0, 2500.0, std::max (0.0, f)) : between (17000.0, 260.0, std::max (0.0, -f)), 0.9, now);
        if (! held || now) { decay_ = value (decayP); trim (kTrim * evened (0.11, decay_)); }
        mix (value (mixP), dsp::dbToGain (value (levelP)));
        trails (isOn (trailsP), decay >= kNever ? kNever : decay + 0.001 * value (lagP) * (1.0 + 3.0 / std::max (0.02, -std::log10 (std::max (0.001, 0.0088 * value (multiplyP))))) + 0.3);
        for (int b = 0; b < kBands; ++b) show (b, decay >= kNever ? kNever : decay / (1.0 + std::pow (kBandHz[b] / 3800.0, 2.0)));
        if (now) { for (auto* g : { &open_, &again_, &top_ }) g->snap(); for (auto& g : keep_) g.snap(); }
    }
    void tick() noexcept override
    {
        for (auto* g : { &open_, &again_, &top_ }) g->tick();
        for (auto& g : keep_) g.tick();
        a_.tick(); b_.tick(); crush_.tick(); for (auto& t : tone_) t.tick(); if (over_ >= 1.0f && side_ != (value (filterP) > 0.0f ? 1 : 0)) settings (false); sway_.tick (0.21, fs_);
        for (int i = 0; i < kLines; ++i) { place_[i].aim (length_[i] + 0.00028 * fs_ * sway_.at[i]); dull_[i].k = top_.end(); }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid], back[2][kGrid], p[2][kGrid], q[2][kGrid];
        back_.read (back[0], back[1], n);
        for (int i = 0; i < n; ++i)
        {
            const float o = open_.next(), m = again_.next();
            x[0][i] = o * (float) thin_[0].high (l[i]) + m * back[1][i]; x[1][i] = o * (float) thin_[1].high (r[i]) + m * back[0][i];
        }
        lag_.process (x[0], x[1], n);
        for (int i = 0; i < n; ++i)
        {
            float d[2] { x[0][i], x[1][i] }, v[kLines], sum = 0.0f;
            for (int c = 0; c < 2; ++c) for (auto& s : in_[c]) d[c] = s.run (d[c], 0.62f);
            for (int k = 0; k < kLines; ++k) { v[k] = keep_[k].next() * dull_[k].run (line_[k].read (place_[k].next())); sum += v[k]; }
            sum *= 2.0f / kLines;
            for (int k = 0; k < kLines; ++k) line_[k].write (v[k] - sum + ((k & 2) ? -0.55f : 0.55f) * d[k & 1]);
            p[0][i] = v[0] - 0.6f * v[4]; p[1][i] = v[2] + 0.6f * v[4]; q[0][i] = v[1] + 0.6f * v[5]; q[1][i] = v[3] - 0.6f * v[5];
        }
        a_.process (p[0], p[1], n); b_.process (q[0], q[1], n);
        for (int i = 0; i < n; ++i) { outL[i] = p[0][i] + q[0][i]; outR[i] = p[1][i] + q[1][i]; }
        crush_.process (outL, outR, n);
        float a[kGrid], b[kGrid]; const bool both = over_ < 1.0f; if (both) { std::copy (outL, outL + n, a); std::copy (outR, outR + n, b); tone_[side_ ^ 1].process (a, b, n, side_ == 0 ? Tone::Kind::high : Tone::Kind::low); }
        tone_[side_].process (outL, outR, n, side_ == 1 ? Tone::Kind::high : Tone::Kind::low);
        if (both) for (int i = 0; i < n; ++i) { over_ = std::min (1.0f, over_ + (float) (1.0 / (0.02 * fs_))); outL[i] = a[i] + over_ * (outL[i] - a[i]); outR[i] = b[i] + over_ * (outR[i] - b[i]); }
        for (int c = 0; c < 2; ++c) std::copy (c ? outR : outL, (c ? outR : outL) + n, back[c]);
        keeper_.process (back[0], back[1], n); back_.write (back[0], back[1], n);
    }
private:
    static constexpr double kTrim = 1.0;
    Ring line_[kLines];
    Pass in_[2][4];
    Mover place_[kLines];
    Dull dull_[kLines];
    Sways<kLines> sway_;
    Glide keep_[kLines], open_, again_, top_;
    PreDelay lag_;
    Shifter a_, b_;
    Crush crush_;
    Tone tone_[2]; int side_ = 0; float over_ = 1.0f;
    Keeper keeper_;
    Behind back_;
    dsp::OnePole thin_[2];
    int length_[kLines] {};
    double decay_ = 5.0;
};
} // namespace

void addUmbra (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.umbra"; i.name = "Umbra"; i.reference = "Old Blood Noise Endeavors Dark Star";
    i.note = "A pad reverb whose tail is split into two halves, each with a pitch of its own, then crushed and filtered; Multiply sends all of it round again. "
             "Our own design after the published controls and behaviour.";
    i.params = { logParam ("decay", "Reverb", Unit::seconds, 0.5f, 40, 8), linear ("pitcha", "Pitch 1", Unit::semitones, -24, 24, -12), linear ("pitchb", "Pitch 2", Unit::semitones, -24, 24, 12),
                 percent ("crush", "Crush", 18), linear ("lag", "Lag", Unit::milliseconds, 0, 1500, 180, true), percent ("mix", "Mix", 50),
                 percent ("multiply", "Multiply", 35), linear ("filter", "Filter", Unit::percent, -100, 100, -22), toggle ("hold", "Hold"), outLevel(), tailSwitch() };
    addBlock<Umbra> (r, i);
}
} // namespace mr::reverb
