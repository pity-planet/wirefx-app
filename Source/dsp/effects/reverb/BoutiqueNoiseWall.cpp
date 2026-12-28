// Noise Wall: a reverb with fuzz in front, inside and behind.
//
//   in -> fuzz -> (+) -> six echoes, each with its own wall it can hit, traded in pairs -> fuzz L, R -> tone -> out
//                  ^         ^                                              |                 |
//                  |         +----------- Drone: more than comes in <-------+                 |
//                  +---------------------------- Feedback, limited <--------------------------+
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

class NoiseWall : public ReverbBlock
{
public:
    enum { gainP, depthP, feedbackP, toneP, mixP, droneP, swellP, infiniteP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kN = 6;
    static constexpr double kMs[kN] { 43.1, 47.9, 61.7, 68.3, 86.9, 95.3 }, kIn[2] { 9.3, 21.1 };

protected:
    void build() override
    {
        for (int k = 0; k < kN; ++k) { line_[k].prepare (0.001 * kMs[k] * fs_ + 0.02 * fs_); length_[k] = prime (0.001 * kMs[k] * fs_); smear_[k].prepare (0.00023 * kMs[k] * fs_); }
        for (int k = 0; k < 2; ++k) in_[k].prepare (0.001 * kIn[k] * fs_);
        pre_.prepare (fs_); for (auto& p : post_) p.prepare (fs_);
        tone_.prepare (fs_); floor_.prepare (fs_); keeper_.prepare (fs_, 0.35); thin_.set (fs_, 110.0);
        for (auto* g : { &open_, &again_, &made_ }) g->prepare (fs_, 25.0);
        swell_.prepare (fs_, 350.0);
    }
    void clear() noexcept override
    {
        for (int k = 0; k < kN; ++k) { line_[k].clear(); smear_[k].clear(); at_[k].jump (length_[k]); dull_[k].s = 0.0f; hum_[k].s = 0.0f; }
        for (auto& p : in_) p.clear();
        pre_.clear(); for (auto& p : post_) p.clear();
        tone_.clear(); floor_.clear(); keeper_.clear(); thin_.reset(); back_.clear(); sway_.clear(); swell_.snap (0.0);
    }
    void settings (bool now) noexcept override
    {
        const double g = 0.01 * value (gainP), t = 0.01 * value (toneP); const bool held = isOn (infiniteP);
        pre_.set (4.0 + 40.0 * g, 0.4, now); for (auto& p : post_) p.set (8.0 + 40.0 * g, 0.15, now);
        open_.set (held ? 0.0 : 0.5 / std::pow (dsp::dbToGain (40.0 * g), 0.3)); again_.set (held ? 0.0 : 0.011 * value (feedbackP)); swell_.set (isOn (swellP) ? 1.0 : 0.0);
        made_.set (0.088 / std::pow (dsp::dbToGain (40.0 * g), 0.12));
        tone_.set (between (900.0, 11000.0, t), 0.9, now); floor_.set (between (60.0, 420.0, t), 0.8, now);
        mix (value (mixP), dsp::dbToGain (value (levelP)));
        const bool endless = held || value (feedbackP) > 45.0f || value (droneP) > 20.0f || atMax (depthP);
        trails (isOn (trailsP), endless ? kNever : 2.5 * decay() + 1.0);
        for (int b = 0; b < kBands; ++b) show (b, endless ? kNever : decay());
        if (now) for (auto* v : { &open_, &again_, &made_ }) v->snap();
    }
    double decay() const noexcept { return between (0.4, 30.0, 0.01 * value (depthP)); }
    void tick() noexcept override
    {
        for (auto* g : { &open_, &again_, &made_, &swell_ }) g->tick();
        pre_.tick(); for (auto& p : post_) p.tick();
        tone_.tick(); floor_.tick();
        const double drone = 0.01 * value (droneP), s = swell_.end(); const bool held = isOn (infiniteP) || atMax (depthP);
        sway_.tick (0.19 + 0.9 * drone, fs_);
        for (int k = 0; k < kN; ++k)
        {
            // The drone leans on the lines, so that it wanders and never settles on a note.
            at_[k].aim (length_[k] + (0.0004 + 0.0045 * drone * drone) * fs_ * (1.0 + sway_.at[k]));
            const double g = held ? 1.0 : dsp::lerp (fading (length_[k] + smear_[k].length(), decay(), fs_), 1.0, s);
            keep_[k] = (float) (g + 0.16 * drone); dull_[k].k = held && drone < 0.01 ? 1.0f : (float) Dull::of (between (7500.0, 2300.0, drone), fs_); hum_[k].k = (float) Dull::of (55.0, fs_);
        }
        turnC_ = std::cos (0.78 + 0.5 * sway_.at[0] * (0.3 + drone)); turnS_ = std::sin (0.78 + 0.5 * sway_.at[0] * (0.3 + drone));
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float back[2][kGrid]; back_.read (back[0], back[1], n);
        const auto c = (float) turnC_, s = (float) turnS_;
        for (int i = 0; i < n; ++i)
        {
            const float w = swell_.next();
            float x = open_.next() * (1.0f + 2.0f * w) * pre_.process ((float) thin_.high (0.5f * (l[i] + r[i]))); for (auto& p : in_) x = p.run (x, 0.6f);
            const float g = again_.next(); float v[kN];
            for (int k = 0; k < kN; ++k)
            {
                const float d = smear_[k].run (line_[k].read (at_[k].next()), 0.5f); hum_[k].s += hum_[k].k * (d - hum_[k].s);
                v[k] = keep_[k] * dull_[k].run (d - hum_[k].s);
            }
            // Pairs trade places by an angle that never rests; then each shifts to the next line.
            for (int k = 0; k < kN; k += 2) { const float a = v[k], b = v[k + 1]; v[k] = c * a - s * b; v[k + 1] = s * a + c * b; }
            for (int k = 0; k < kN; ++k) line_[(k + 1) % kN].write (tame (v[k] + ((k & 2) ? -0.55f : 0.55f) * x + g * back[k & 1][i]));
            const float m = made_.next() * (1.0f + 0.9f * w);
            outL[i] = m * post_[0].process (0.42f * (v[0] - v[2] + v[4])); outR[i] = m * post_[1].process (0.42f * (v[1] + v[3] - v[5]));
        }
        tone_.process (outL, outR, n, Tone::Kind::low); floor_.process (outL, outR, n, Tone::Kind::high);
        for (int i = 0; i < n; ++i) { back[0][i] = 3.6f * outR[i]; back[1][i] = -3.6f * outL[i]; }
        keeper_.process (back[0], back[1], n); back_.write (back[0], back[1], n);
    }
private:
    Ring line_[kN];
    Pass smear_[kN], in_[2];
    Mover at_[kN];
    Dull dull_[kN], hum_[kN];
    Sways<kN> sway_;
    Fuzz pre_, post_[2];
    Tone tone_, floor_;
    Keeper keeper_;
    Behind back_;
    Glide open_, again_, made_, swell_;
    dsp::OnePole thin_;
    int length_[kN] {};
    float keep_[kN] {};
    double turnC_ = 0.7, turnS_ = 0.7;
};
} // namespace

void addNoiseWall (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.noise-wall"; i.name = "Noise Wall"; i.reference = "Industrialectric RM-1N";
    i.note = "Reverb with clipping before it, in every one of its lines and behind it. Drone lets it live by itself, Swell pushes it up while held, Infinite keeps what is inside. "
             "Our own design after the published controls and behaviour.";
    i.params = { percent ("gain", "Gain", 62), percent ("depth", "Depth", 60), percent ("feedback", "Feedback", 30), percent ("tone", "Tone", 50), percent ("mix", "Mix", 55), percent ("drone", "Drone", 0),
                 toggle ("swell", "Swell"), toggle ("infinite", "Infinite"), outLevel(), tailSwitch() };
    addBlock<NoiseWall> (r, i);
}
} // namespace mr::reverb
