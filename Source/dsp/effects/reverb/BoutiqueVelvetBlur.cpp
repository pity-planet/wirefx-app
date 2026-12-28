// Velvet Blur: a wall of fuzz seen through frosted glass.
//
//   in -> [fuzz: two clipping stages, voice, filter] -> blend with one of
//           Focus    two detuned readers -> two fixed echoes that cross, each repeat smeared
//           Reverse  28 taps a side that rise to a sudden end
//           Hall     four lines with an all-pass each, sums and differences
//   or the glass first and the fuzz behind it
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

class VelvetBlur : public ReverbBlock
{
public:
    enum { fuzzP, blendP, decayP, depthP, warmthP, filterP, modeP, voiceP, fuzzLevelP, orderP, fuzzOnP, blurOnP, rateP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kTaps = 28;
    static constexpr double kEcho[2] { 0.1873, 0.2811 }, kSmear[2][3] { { 5.9, 13.7, 27.1 }, { 7.1, 11.3, 31.3 } }, kHall[4] { 57.7, 73.9, 92.3, 109.1 }, kInner[4] { 14.3, 19.1, 22.7, 27.9 };

protected:
    void build() override
    {
        for (int c = 0; c < 2; ++c)
        {
            memory_[c].prepare (0.56 * fs_); for (int k = 0; k < 3; ++k) smear_[c][k].prepare (0.001 * kSmear[c][k] * fs_);
            fuzz_[c].prepare (fs_); thin_[c].set (fs_, 90.0); clean_[c].set (fs_, 45.0);
        }
        for (int i = 0; i < 4; ++i) { hall_[i].prepare (0.001 * kHall[i] * fs_ + 0.01 * fs_); hallLength_[i] = prime (0.001 * kHall[i] * fs_); inner_[i].prepare (0.001 * kInner[i] * fs_); }
        bend_.prepare (fs_, 0xB1u); warm_.prepare (fs_); filter_.prepare (fs_); mode_.prepare (fs_); order_.prepare (fs_);
        for (auto* g : { &dry_, &wet_, &on_, &loud_, &back_ }) g->prepare (fs_, 20.0);
        dsp::Noise noise (0x5B1u);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < kTaps; ++k) { place_[c][k] = (k + 0.5 + 0.42 * noise.next()) / kTaps; sign_[c][k] = noise.next() < 0.0 ? -1.0f : 1.0f; }
    }
    void clear() noexcept override
    {
        for (int c = 0; c < 2; ++c) { memory_[c].clear(); fuzz_[c].clear(); thin_[c].reset(); clean_[c].reset(); body_[c].reset(); bottom_[c].reset(); for (auto& p : smear_[c]) p.clear(); echoDull_[c].s = 0.0f; }
        for (int i = 0; i < 4; ++i) { hall_[i].clear(); inner_[i].clear(); hallDull_[i].s = 0.0f; hallAt_[i].jump (hallLength_[i]); }
        bend_.clear(); warm_.clear(); filter_.clear(); sway_.clear();
    }
    void settings (bool now) noexcept override
    {
        mode_.ask (choice (modeP), now); order_.ask (choice (orderP), now);
        const double drive = 0.01 * value (fuzzP), blend = isOn (blurOnP) ? 0.01 * value (blendP) : 0.0;
        for (auto& f : fuzz_) f.set (24.0 + 40.0 * drive, 0.35, now);
        on_.set (isOn (fuzzOnP) ? 1.0 : 0.0); loud_.set (0.032 * dsp::dbToGain (value (fuzzLevelP)));
        dry_.set (std::min (1.0, 2.0 * (1.0 - blend))); wet_.set (std::min (1.0, 2.0 * blend));
        filter_.set (value (filterP), 0.8, now);
        const int v = choice (voiceP);
        for (int c = 0; c < 2; ++c) { body_[c].peak (fs_, v == 2 ? 620.0 : 900.0, 0.7, v == 1 ? 3.0 : v == 2 ? -13.0 : 0.0); bottom_[c].lowShelf (fs_, 180.0, 0.7, v == 1 ? 6.0 : v == 2 ? 4.0 : 0.0); }
        const double depth = 0.01 * value (depthP); bend_.set (value (rateP), 70.0 * depth * depth + 6.0 * depth, 0.3, now);
        warm_.set (between (12000.0, 900.0, 0.01 * value (warmthP)), 0.75, now);
        design (now); levels (0.0, dsp::dbToGain (value (levelP)));
        const double decay = seconds(); trails (isOn (trailsP), decay + 0.6);
        for (int b = 0; b < kBands; ++b) show (b, decay);
        if (now) for (auto* g : { &dry_, &wet_, &on_, &loud_, &back_ }) g->snap();
    }
    double seconds() const noexcept
    {
        const double d = 0.01 * value (decayP), g = 0.93 * d;
        return mode_.program() == 0 ? 0.3 + 0.235 * 3.0 / std::max (0.03, -std::log10 (std::max (g, 0.001))) : mode_.program() == 1 ? 0.5 : between (0.5, 22.0, d);
    }
    void design (bool now) noexcept
    {
        back_.set (0.93 * 0.01 * value (decayP)); if (now) back_.snap();
        // Eight lengths from 150 to 500 ms, 50 ms apart.
        const int step = (int) std::lround (0.07 * value (decayP)); const double window = (0.150 + 0.050 * step) * fs_;
        if (step != step_ || now)
        {
            step_ = step; from_ = to_; age_ = now ? 1.0f : 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                double power = 0.0;
                for (int k = 0; k < kTaps; ++k) { to_.at[c][k] = 1 + (int) (place_[c][k] * window); const double g = std::pow (place_[c][k], 1.7); to_.gain[c][k] = (float) g * sign_[c][k]; power += g * g; }
                for (float& g : to_.gain[c]) g *= (float) (1.35 / std::sqrt (power));
            }
        }
        if (now) from_ = to_;
        const double decay = between (0.5, 22.0, 0.01 * value (decayP));
        for (int i = 0; i < 4; ++i) hallKeep_[i] = (float) fading (hallLength_[i] + inner_[i].length(), decay, fs_);
        hallEven_ = (float) (1.35 * evened (0.1, decay));
    }
    void tick() noexcept override
    {
        if (mode_.tick()) { for (int c = 0; c < 2; ++c) { memory_[c].clear(); for (auto& p : smear_[c]) p.clear(); } for (auto& h : hall_) h.clear(); for (auto& p : inner_) p.clear(); design (true); }
        order_.tick();
        for (auto* g : { &dry_, &wet_, &on_, &loud_, &back_ }) g->tick();
        for (auto& f : fuzz_) f.tick();
        bend_.tick(); warm_.tick(); filter_.tick(); sway_.tick (0.5 * value (rateP) + 0.1, fs_);
        for (int i = 0; i < 4; ++i) { hallAt_[i].aim (hallLength_[i] + (0.0003 + 0.00001 * value (depthP) / std::max (0.6, value (rateP))) * fs_ * (1.0 + sway_.at[i])); hallDull_[i].k = (float) Dull::of (5600.0, fs_); }
        for (auto& d : echoDull_) d.k = (float) Dull::of (4300.0, fs_);
        for (int c = 0; c < 2; ++c) detune_[c].aim (0.004 * fs_ * (1.0 + 0.9 * sway_.at[4 + c]) * (0.15 + 0.0085 * value (depthP)) + 8.0);
        age_ = std::min (1.0f, age_ + (float) (kGrid / (0.03 * fs_)));
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid], w[2][kGrid];
        std::copy (l, l + n, x[0]); std::copy (r, r + n, x[1]);
        const bool last = order_.program() == 1;
        if (! last) dirt (x, n);
        std::copy (&x[0][0], &x[0][0] + 2 * kGrid, &w[0][0]); blur (w, n);
        for (int i = 0; i < n; ++i) { const float d = dry_.next(), e = wet_.next(); outL[i] = d * x[0][i] + e * w[0][i]; outR[i] = d * x[1][i] + e * w[1][i]; }
        if (last) { std::copy (outL, outL + n, x[0]); std::copy (outR, outR + n, x[1]); dirt (x, n); std::copy (x[0], x[0] + n, outL); std::copy (x[1], x[1] + n, outR); }
        order_.process (outL, outR, n);
    }
private:
    struct Taps { int at[2][kTaps] {}; float gain[2][kTaps] {}; };
    void dirt (float (&x)[2][kGrid], int n) noexcept
    {
        if (on_.resting() && on_.end() == 0.0f) return;
        float y[2][kGrid], g[kGrid], v[kGrid];
        for (int i = 0; i < n; ++i) { g[i] = on_.next(); v[i] = loud_.next(); }
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) y[c][i] = v[i] * (float) bottom_[c].process (body_[c].process (fuzz_[c].process ((float) thin_[c].high (x[c][i]))));
        filter_.process (y[0], y[1], n, Tone::Kind::low);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) x[c][i] += g[i] * (y[c][i] - x[c][i]);
    }
    void blur (float (&x)[2][kGrid], int n) noexcept
    {
        const int mode = mode_.program();
        for (int i = 0; i < n; ++i)
        {
            const float in[2] { (float) clean_[0].high (x[0][i]), (float) clean_[1].high (x[1][i]) }, g = back_.next();
            if (mode == 0)
            {
                float d[2];
                for (int c = 0; c < 2; ++c) d[c] = echoDull_[c].run (memory_[c].read (kEcho[c] * fs_ - 8.0 + detune_[c].next()));
                for (int c = 0; c < 2; ++c)
                {
                    float v = 0.75f * in[c] + g * d[1 - c]; for (auto& p : smear_[c]) v = p.run (v, 0.6f);
                    memory_[c].write (tame (v)); x[c][i] = 0.8f * v + 0.9f * d[c];
                }
            }
            else if (mode == 1)
            {
                for (int c = 0; c < 2; ++c)
                {
                    float v = in[c]; v = smear_[c][0].run (v, 0.5f); v = smear_[c][1].run (v, 0.5f); memory_[c].write (v);
                    float y = 0.0f; for (int k = 0; k < kTaps; ++k) y += to_.gain[c][k] * memory_[c].at (to_.at[c][k]);
                    if (age_ < 1.0f) { float o = 0.0f; for (int k = 0; k < kTaps; ++k) o += from_.gain[c][k] * memory_[c].at (from_.at[c][k]); y = o + age_ * (y - o); }
                    x[c][i] = 1.15f * y;
                }
            }
            else
            {
                float v[4];
                for (int k = 0; k < 4; ++k) v[k] = hallKeep_[k] * inner_[k].run (hallDull_[k].run (hall_[k].read (hallAt_[k].next())), 0.55f);
                float d[2] { in[0], in[1] }; for (int c = 0; c < 2; ++c) for (auto& p : smear_[c]) d[c] = p.run (d[c], 0.62f);
                const float a = v[0] + v[1], b = v[0] - v[1], e = v[2] + v[3], f = v[2] - v[3];
                hall_[0].write (0.5f * (a + e) + 0.7f * d[0]); hall_[1].write (0.5f * (b + f) + 0.7f * d[1]); hall_[2].write (0.5f * (a - e) - 0.5f * d[1]); hall_[3].write (0.5f * (b - f) + 0.5f * d[0]);
                x[0][i] = hallEven_ * (v[0] - 0.8f * v[3] + 0.5f * v[2]); x[1][i] = hallEven_ * (v[1] + 0.8f * v[2] - 0.5f * v[3]);
            }
        }
        bend_.process (x[0], x[1], n); warm_.process (x[0], x[1], n, Tone::Kind::low); mode_.process (x[0], x[1], n);
    }
    Ring memory_[2], hall_[4];
    Pass smear_[2][3], inner_[4];
    Mover hallAt_[4], detune_[2];
    Dull hallDull_[4], echoDull_[2];
    Sways<6> sway_;
    Fuzz fuzz_[2];
    dsp::Biquad body_[2], bottom_[2];
    Wow bend_;
    Tone warm_, filter_;
    Changeover mode_, order_;
    Glide dry_, wet_, on_, loud_, back_;
    dsp::OnePole thin_[2], clean_[2];
    Taps from_, to_;
    double place_[2][kTaps] {};
    float sign_[2][kTaps] {}, hallKeep_[4] {}, hallEven_ = 1.0f, age_ = 1.0f;
    int hallLength_[4] {}, step_ = -1;
};
} // namespace

void addVelvetBlur (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.velvet-blur"; i.name = "Velvet Blur"; i.reference = "Keeley Loomer";
    i.note = "A two-stage fuzz in front of, or behind, one of three blurs: detuned crossing echoes, a rising reverse burst in eight lengths, and a hall; Depth bends all of them. "
             "Our own design after the published controls and behaviour. Rate is an addition.";
    i.params = { percent ("fuzz", "Fuzz", 60), percent ("blend", "Blend", 55), percent ("decay", "Decay", 60), percent ("depth", "Depth", 50), percent ("warmth", "Warmth", 40), logParam ("filter", "Filter", Unit::hertz, 400, 9000, 3800),
                 choices ("mode", "Blur", { "Focus", "Reverse", "Hall" }, 1), choices ("voice", "Voice", { "Flat", "Full", "Scoop" }, 1), linear ("fuzzlevel", "Fuzz Level", Unit::decibel, -24, 12, 0),
                 choices ("order", "Order", { "Fuzz First", "Fuzz Last" }, 0), turnedOn ("fuzzon", "Fuzz On"), turnedOn ("bluron", "Blur On"), logParam ("rate", "Rate", Unit::hertz, 0.1f, 8, 0.9f, true), outLevel(), tailSwitch() };
    addBlock<VelvetBlur> (r, i);
}
} // namespace mr::reverb
