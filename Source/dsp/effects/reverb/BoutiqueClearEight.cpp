// Clear Eight: no loop in front. Eight strands are spread three times and mixed after each
// spread, so the sound is a cloud before anything has gone round once.
//
//   in -> [ 8 delays -> mix ] x 3 -> eight lines, each reflected in the sum of all -> out
//   around it: pre-delay | coils | sustainer | echo | detuned pair | octave in the lines
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

class ClearEight : public ReverbBlock
{
public:
    enum { mixP, depthP, toneP, blendP, modeP, timeP, levelP, trailsP };
    enum { wet, plate, hall, spring, sustain, echo, detune, shimmer };
    using ReverbBlock::ReverbBlock;
    static constexpr int kN = 8, kStages = 3;
    static constexpr double kSpan[kStages] { 11.0, 29.0, 67.0 }, kMs[kN] { 71.3, 79.9, 90.1, 101.9, 88.7, 113.3, 124.7, 137.9 };

protected:
    void build() override
    {
        dsp::Noise noise (0xC1EAu);
        for (int s = 0; s < kStages; ++s) for (int k = 0; k < kN; ++k)
        {
            const double ms = kSpan[s] * (k + 0.5 + 0.45 * noise.next()) / kN; spread_[s][k].prepare (0.0016 * kSpan[s] * fs_); share_[s][k] = ms;
            turn_[s][k] = noise.next() < 0.0 ? -1.0f : 1.0f;
        }
        for (int k = 0; k < kN; ++k) line_[k].prepare (0.0015 * kMs[k] * fs_ + 0.005 * fs_ + 16.0);
        before_.prepare (fs_, 200.0); octave_.prepare (fs_, 12.0, 0x88u); pair_.prepare (fs_, 1.0, 0x12u, 50.0); tone_.prepare (fs_); change_.prepare (fs_); keeper_.prepare (fs_, 0.5);
        for (int c = 0; c < 2; ++c) { echo_[c].prepare (1.6 * fs_ + 16.0); coil_[c].prepare (fs_, c ? 4900.0 : 4500.0, 58, 0.62); wire_[c].prepare (0.05 * fs_); thin_[c].set (fs_, 40.0); }
        for (auto* g : { &blend_, &again_, &squeeze_ }) g->prepare (fs_, 25.0);
        ear_.prepare (fs_, 4.0, 140.0);
    }
    void clear() noexcept override
    {
        for (auto& s : spread_) for (auto& r : s) r.clear();
        for (int k = 0; k < kN; ++k) { line_[k].clear(); dull_[k].s = 0.0f; place_[k].jump (length_[k]); }
        for (int c = 0; c < 2; ++c) { echo_[c].clear(); coil_[c].clear(); wire_[c].clear(); wireBack_[c] = 0.0f; echoDull_[c].s = 0.0f; thin_[c].reset(); }
        before_.clear(); octave_.clear(); pair_.clear(); tone_.clear(); keeper_.clear(); ear_.clear(); back_.clear(); sway_.clear(); echoAt_.jump (echoGoal_.now);
    }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (modeP), now); if (now) shape();
        program (now); mix (value (mixP), dsp::dbToGain (value (levelP)));
        const double d = decay(), reach = change_.program() == echo ? 0.003 * value (timeP) / std::max (0.03, -std::log10 (std::max (0.01, 0.0092 * value (depthP)))) : 0.0;
        trails (isOn (trailsP), d >= kNever ? kNever : d + reach + 0.6);
        for (int b = 0; b < kBands; ++b) show (b, d >= kNever ? kNever : d / (1.0 + std::pow (kBandHz[b] / corner(), 2.0)));
    }
    double decay() const noexcept
    {
        const double d = 0.01 * value (depthP); const int m = change_.program();
        if (m == sustain) return atMax (depthP) ? kNever : std::max (1.0, 0.012 * value (timeP)) * (0.3 + 1.5 * d);
        return m == echo ? 2.2 : m == plate ? between (0.4, 9.0, d) : m == hall ? between (0.8, 26.0, d) : between (0.5, 18.0, d);
    }
    double corner() const noexcept { const int m = change_.program(); return between (2200.0, 15000.0, 0.01 * value (toneP)) * (m == plate ? 1.25 : m == hall ? 0.62 : m == shimmer ? 0.6 : 1.0); }
    void program (bool now) noexcept
    {
        const int m = change_.program(); const double b = 0.01 * value (blendP);
        before_.set (m == wet || m == plate ? 160.0 * b * b : 0.0, now); blend_.set (b); again_.set (0.0092 * value (depthP)); squeeze_.set (m == sustain ? 1.0 : 0.0);
        echoGoal_.set (std::max (0.02, 0.001 * value (timeP)) * fs_, now); pair_.set (-14.0 * 0.01, 14.0 * 0.01, now); octave_.set (12.0, 12.0, now);
        tone_.set (between (2600.0, 18000.0, 0.01 * value (toneP)), 0.71, now);
        const double loop = 0.1 * size_, d = decay(), gain[8] { 2.8, 2.5, 2.8, 2.3, 1.7, 2.2, 2.2, 2.5 };
        if (d < kNever || now) trim (0.85 * gain[m] * evened (loop, d));
        for (int k = 0; k < kN; ++k) { keep_[k] = (float) fading (length_[k], d, fs_); dull_[k].k = d >= kNever ? 1.0f : (float) Dull::of (corner(), fs_); }
        for (int c = 0; c < 2; ++c) wireKeep_[c] = (float) fading (0.033 * fs_ + coil_[c].delay(), 0.8 * std::min (d, 8.0), fs_);
        if (now) { for (auto* g : { &blend_, &again_, &squeeze_ }) g->snap(); echoAt_.jump (echoGoal_.now); }
    }
    void tick() noexcept override
    {
        if (change_.tick()) { clear(); emptied(); shape(); program (true); for (int c = 0; c < 2; ++c) echo_[c].clear(); back_.clear(); }
        for (auto* g : { &blend_, &again_, &squeeze_ }) g->tick();
        octave_.tick(); pair_.tick(); tone_.tick(); echoAt_.aim (echoGoal_.tick());
        const int m = change_.program(); const double depth = m == hall || m == sustain ? 0.00012 + 0.0011 * blend_.end() : 0.00022;
        sway_.tick (m == hall ? 0.45 : 0.27, fs_);
        for (int k = 0; k < kN; ++k) place_[k].aim (length_[k] + depth * fs_ * (1.0 + sway_.at[k]));
        // The sustainer lifts what is quiet towards one level.
        const double want = squeeze_.end() * std::clamp (-20.0 - ear_.db(), 0.0, 24.0) * (ear_.db() < -66.0 ? 0.0 : 1.0);
        lift_ += 0.01 * (dsp::dbToGain (want) - lift_);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid], side[2][kGrid] {}, back[2][kGrid], sung[2][kGrid], b[kGrid];
        ear_.listen (l, r, n); back_.read (back[0], back[1], n);
        for (int i = 0; i < n; ++i) { x[0][i] = (float) (lift_ * thin_[0].high (l[i])); x[1][i] = (float) (lift_ * thin_[1].high (r[i])); b[i] = blend_.next(); }
        const int m = change_.program();
        if (m == wet || m == plate) before_.process (x[0], x[1], n);
        if (m == spring) coils (x, side, n);
        if (m == echo)
            for (int i = 0; i < n; ++i)
            {
                const double at = echoAt_.next(); const float g = again_.next();
                for (int c = 0; c < 2; ++c) { side[c][i] = echoDull_[c].run (echo_[c].read (at)); }
                for (int c = 0; c < 2; ++c) { echo_[c].write (x[c][i] + g * side[1 - c][i]); x[c][i] = 0.6f * x[c][i] + 0.7f * side[c][i]; }
            }
        if (m == detune) { std::copy (&x[0][0], &x[0][0] + 2 * kGrid, &side[0][0]); pair_.process (side[0], side[1], n); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) x[c][i] = 0.6f * x[c][i] + 0.6f * side[c][i]; }
        for (int i = 0; i < n; ++i)
        {
            float v[kN], y[kN], sum = 0.0f;
            for (int k = 0; k < kN; ++k) v[k] = 0.5f * ((k & 1 ? x[1][i] : x[0][i]) + 0.3f * (k & 1 ? x[0][i] : x[1][i]));
            for (int s = 0; s < kStages; ++s)
            {
                for (int k = 0; k < kN; ++k) { const float d = turn_[s][k] * spread_[s][k].at (gap_[s][k]); spread_[s][k].write (v[k]); v[k] = d; }
                for (int h = 1; h < kN; h <<= 1) for (int j = 0; j < kN; j += 2 * h) for (int q = j; q < j + h; ++q) { const float a = v[q], c = v[q + h]; v[q] = 0.70710678f * (a + c); v[q + h] = 0.70710678f * (a - c); }
            }
            for (int k = 0; k < kN; ++k) { y[k] = keep_[k] * dull_[k].run (line_[k].read (place_[k].next())); sum += y[k]; }
            sum *= 2.0f / kN;
            const float up = m == shimmer ? 0.75f * b[i] : 0.0f;
            for (int k = 0; k < kN; ++k) line_[k].write (sum - y[k] + 0.7f * v[k] + up * ((k & 2) ? -back[k & 1][i] : back[k & 1][i]));
            outL[i] = 0.55f * (y[0] + y[2] - y[4] + y[6]) + 0.35f * (v[0] - v[2]); outR[i] = 0.55f * (y[1] - y[3] + y[5] + y[7]) + 0.35f * (v[1] - v[3]);
        }
        if (m == shimmer) { std::copy (outL, outL + n, sung[0]); std::copy (outR, outR + n, sung[1]); octave_.process (sung[0], sung[1], n); keeper_.process (sung[0], sung[1], n); }
        else for (auto& s : sung) for (float& v : s) v = 0.0f;
        back_.write (sung[0], sung[1], n);
        if (m == spring || m == echo || m == detune)
            for (int i = 0; i < n; ++i) { const float e = std::min (1.0f, 2.0f * b[i]), d = std::min (1.0f, 2.0f - 2.0f * b[i]); outL[i] = d * outL[i] + e * side[0][i]; outR[i] = d * outR[i] + e * side[1][i]; }
        tone_.process (outL, outR, n, Tone::Kind::low); change_.process (outL, outR, n);
    }
private:
    void coils (const float (&x)[2][kGrid], float (&y)[2][kGrid], int n) noexcept
    {
        for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c)
        {
            const float d = wire_[c].at ((int) ((c ? 0.0357 : 0.0303) * fs_)); wire_[c].write (x[c][i] - 0.95f * wireBack_[c]);
            const float v = coil_[c].run (d); wireBack_[c] = wireKeep_[c] * v; y[c][i] = 0.75f * v;
        }
    }
    void shape() noexcept
    {
        const double sizes[8] { 1.0, 0.48, 1.45, 0.7, 1.3, 0.85, 1.0, 1.25 }; size_ = sizes[change_.program()];
        for (int s = 0; s < kStages; ++s) for (int k = 0; k < kN; ++k) gap_[s][k] = std::max (1, (int) (0.001 * share_[s][k] * std::min (1.5, size_) * fs_));
        for (int k = 0; k < kN; ++k) { length_[k] = prime (0.001 * kMs[k] * size_ * fs_); place_[k].jump (length_[k]); }
    }
    Ring spread_[kStages][kN], line_[kN], echo_[2], wire_[2];
    Mover place_[kN], echoAt_;
    Stretch echoGoal_;
    Dull dull_[kN], echoDull_[2] { { 0.45f, 0.0f }, { 0.45f, 0.0f } };
    Sways<kN> sway_;
    Chirp coil_[2];
    PreDelay before_;
    Shifter octave_, pair_;
    Tone tone_;
    Changeover change_;
    Keeper keeper_;
    Behind back_;
    Ear ear_;
    Glide blend_, again_, squeeze_;
    dsp::OnePole thin_[2];
    double share_[kStages][kN] {}, size_ = 1.0, lift_ = 1.0;
    float turn_[kStages][kN] {}, keep_[kN] {}, wireKeep_[2] {}, wireBack_[2] {};
    int gap_[kStages][kN] {}, length_[kN] {};
};
} // namespace

void addClearEight (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.clear-eight"; i.name = "Clear Eight"; i.reference = "Neunaber Immerse Reverberator MkII";
    i.note = "A clear, soft reverb that is dense from the first moment, and seven relatives: plate, hall, spring, sustainer, echo, detuned pair and shimmer. Blend is pre-delay, movement or the share of the effect, as the mode asks; Time serves Echo and Sustain. "
             "Our own design after the published controls and behaviour.";
    i.params = { percent ("mix", "Mix", 52), percent ("depth", "Depth", 60), percent ("tone", "Tone", 65), percent ("blend", "Blend", 35),
                 choices ("mode", "Mode", { "Wet", "Plate", "Hall", "Spring", "Sustain", "Echo", "Detune", "Shimmer" }, 0), logParam ("time", "Time", Unit::milliseconds, 40, 1500, 420, true), outLevel(), tailSwitch() };
    addBlock<ClearEight> (r, i);
}
} // namespace mr::reverb
