#pragma once
// What the reverbs of Reverses.cpp and FlipAnchor.cpp have in common: a memory that is read in pieces, reflections that
// get louder and stop, a hall that can be held, and two gliding cuts.
#include "BoutiqueParts.h"

namespace mr::reverb::reverses
{
using namespace boutique;

// Memory that is read in pieces of a grid step without looking for its end.
class Strip
{
public:
    void prepare (double longest) { size_t n = 64; while ((double) n < longest + 64.0) n <<= 1; d_.assign (n + kGrid, 0.0f); mask_ = n - 1; w_ = 0; }
    void clear() noexcept { std::fill (d_.begin(), d_.end(), 0.0f); }
    void write (const float* x, int n) noexcept { for (int i = 0; i < n; ++i) { d_[w_] = settled (x[i]); if (w_ < (size_t) kGrid) d_[mask_ + 1 + w_] = d_[w_]; w_ = (w_ + 1) & mask_; } }
    // What was written `delay` samples before each of the last n samples.
    const float* back (int delay, int n) const noexcept { return d_.data() + ((w_ - (size_t) n - (size_t) delay) & mask_); }
private:
    std::vector<float> d_ = std::vector<float> (64 + kGrid, 0.0f);
    size_t mask_ = 63, w_ = 0;
};

// Reflections that get louder and stop. The list is drawn once; length and steepness only move it.
template <int kTaps>
class Rising
{
public:
    void prepare (double fs, double longest, uint32_t seed)
    {
        fs_ = fs; dsp::Noise noise (seed);
        for (int c = 0; c < 2; ++c) { memory_[c].prepare (longest); for (int k = 0; k < kTaps; ++k) { place_[c][k] = (k + 0.5 + 0.46 * noise.next()) / kTaps; sign_[c][k] = noise.next() < 0.0 ? -1.0f : 1.0f; } }
        clear();
    }
    void clear() noexcept { for (auto& m : memory_) m.clear(); for (auto& c : gate_) std::fill (std::begin (c), std::end (c), 1.0f); age_ = 1 << 28; fade_ = 1.0f; }
    // `length` in samples; `rise` in dB from the first reflection to the last. While one list still fades into the next, the
    // newest wish waits for it: begun again in the middle, the fade would jump, which was heard as a click when Time was turned.
    void design (double length, double rise, bool now) noexcept
    {
        wish_[0] = length; wish_[1] = rise; if (! now && fade_ < 1.0f) return;
        if (! now && length == length_ && rise == rise_) return;
        length_ = length; rise_ = rise; old_ = new_; fade_ = now ? 1.0f : 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            double power = 0.0;
            for (int k = 0; k < kTaps; ++k) { const double g = dsp::dbToGain (-rise * (1.0 - place_[c][k])); new_.at[c][k] = 1 + (int) (place_[c][k] * length); new_.gain[c][k] = (float) g * sign_[c][k]; power += g * g; }
            for (float& g : new_.gain[c]) g *= (float) (1.0 / std::sqrt (power));
        }
        if (now) old_ = new_;
    }
    // From here on only what is played now may swell.
    void cut() noexcept { age_ = 0; }
    void process (const float* l, const float* r, float* outL, float* outR, int n) noexcept
    {
        const float* const in[2] { l, r }; float* const out[2] { outL, outR };
        const bool gated = age_ < (int) (length_ + 0.02 * fs_), moving = fade_ < 1.0f;
        const float most = (float) (n / (0.006 * fs_)), next = std::min (1.0f, fade_ + (float) (n / (0.05 * fs_)));
        age_ = std::min (age_ + n, 1 << 28);
        for (int c = 0; c < 2; ++c)
        {
            memory_[c].write (in[c], n);
            std::fill (out[c], out[c] + n, 0.0f);
            for (int k = 0; k < kTaps; ++k)
            {
                float& gate = gate_[c][k]; const float was = gate;
                const float want = ! gated || new_.at[c][k] < age_ ? 1.0f : 0.0f;
                gate = want > gate ? std::min (want, gate + most) : std::max (want, gate - most);
                if (gate == 1.0f && was == 1.0f && ! moving) { addScaled (out[c], memory_[c].back (new_.at[c][k], n), new_.gain[c][k], n); continue; }
                const float* a = memory_[c].back (new_.at[c][k], n); const float* o = memory_[c].back (old_.at[c][k], n);
                const float from = was * fade_ * new_.gain[c][k], to = gate * next * new_.gain[c][k], from2 = was * (1.0f - fade_) * old_.gain[c][k], to2 = gate * (1.0f - next) * old_.gain[c][k];
                for (int i = 0; i < n; ++i) { const float t = (float) (i + 1) / (float) n; out[c][i] += (from + t * (to - from)) * a[i] + (from2 + t * (to2 - from2)) * o[i]; }
            }
        }
        fade_ = next; if (fade_ >= 1.0f && moving) design (wish_[0], wish_[1], false);
    }
private:
    struct List { int at[2][kTaps] {}; float gain[2][kTaps] {}; };
    Strip memory_[2];
    List old_, new_;
    double fs_ = 48000.0, length_ = 1.0, rise_ = 0.0, wish_[2] { 1.0, 0.0 }, place_[2][kTaps] {};
    float sign_[2][kTaps] {}, gate_[2][kTaps] {}, fade_ = 1.0f;
    int age_ = 1 << 28;
};

// A hall of eight lines whose outputs meet in sums and differences. It can stop losing anything.
class Air
{
public:
    static constexpr int kLines = 8;
    static constexpr double kMs[kLines] { 41.3, 47.9, 53.7, 59.3, 67.1, 73.3, 79.9, 89.9 }, kEarly[2][3] { { 4.7, 9.1, 16.3 }, { 5.3, 8.3, 17.9 } };
    void prepare (double fs, double size)
    {
        fs_ = fs;
        for (int i = 0; i < kLines; ++i) { length_[i] = prime (0.001 * size * kMs[i] * fs); line_[i].prepare (length_[i] + 0.003 * fs + 16.0); }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) early_[c][k].prepare (0.001 * kEarly[c][k] * fs);
        clear();
    }
    void clear() noexcept
    {
        for (int i = 0; i < kLines; ++i) { line_[i].clear(); dull_[i].s = 0.0f; at_[i].jump (length_[i]); keep_[i] = keepGoal_[i]; }
        for (auto& c : early_) for (auto& p : c) p.clear();
        sway_.clear(); open_ = held_ ? 0.0f : 1.0f; k_ = kGoal_; even_ = evenGoal_; evenStep_ = 0.0f;
    }
    void set (double seconds, double hz, bool now = false) noexcept
    {
        for (int i = 0; i < kLines; ++i) keepGoal_[i] = held_ ? 0.99999f : (float) std::min (0.9999, fading (length_[i], seconds, fs_));
        kGoal_ = held_ ? 1.0f : (float) Dull::of (hz, fs_);
        evenGoal_ = (float) (1.6 * evened (0.064, seconds));
        if (now) { even_ = evenGoal_; std::copy (std::begin (keepGoal_), std::end (keepGoal_), std::begin (keep_)); k_ = kGoal_; open_ = held_ ? 0.0f : 1.0f; }
    }
    void hold (bool on) noexcept { held_ = on; }
    void tick (double depth) noexcept
    {
        sway_.tick (0.31, fs_);
        const float step = (float) (1.0 - std::exp (-kGrid / (0.02 * fs_)));
        for (int i = 0; i < kLines; ++i) { at_[i].aim (length_[i] + 0.0012 * depth * fs_ * (1.0 + sway_.at[i & 3] * ((i & 4) != 0 ? -1.0 : 1.0)) + 2.0); keep_[i] += step * (keepGoal_[i] - keep_[i]); }
        open_ += step * ((held_ ? 0.0f : 1.0f) - open_); k_ += step * (kGoal_ - k_); evenStep_ = step * (evenGoal_ - even_) / kGrid;
        for (auto& d : dull_) d.k = k_;
    }
    void run (float& l, float& r) noexcept
    {
        float a = open_ * l, b = open_ * r; even_ += evenStep_;
        for (auto& p : early_[0]) a = p.run (a, 0.58f);
        for (auto& p : early_[1]) b = p.run (b, 0.58f);
        float v[kLines];
        for (int i = 0; i < kLines; ++i) v[i] = keep_[i] * dull_[i].run (line_[i].read (at_[i].next()));
        l = even_ * (v[0] - v[3] + v[4] - v[7]) * 0.6f; r = even_ * (v[1] - v[2] + v[5] - v[6]) * 0.6f;
        for (int s = 1; s < kLines; s <<= 1) for (int i = 0; i < kLines; ++i) if ((i & s) == 0) { const float x = v[i], y = v[i | s]; v[i] = x + y; v[i | s] = x - y; }
        for (int i = 0; i < kLines; ++i) line_[i].write (0.35355339f * v[i] + ((i & 1) != 0 ? b : a) * ((i & 2) != 0 ? -0.5f : 0.5f));
    }
private:
    Ring line_[kLines];
    Pass early_[2][3];
    Dull dull_[kLines];
    Mover at_[kLines];
    Sways<4> sway_;
    double fs_ = 48000.0;
    float keep_[kLines] {}, keepGoal_[kLines] {}, even_ = 1.0f, evenGoal_ = 1.0f, evenStep_ = 0.0f, open_ = 1.0f, k_ = 1.0f, kGoal_ = 1.0f;
    int length_[kLines] {};
    bool held_ = false;
};

// Low cut and high cut for two channels, both gliding.
class Edges
{
public:
    void prepare (double fs) noexcept { low_.prepare (fs); high_.prepare (fs); }
    void clear() noexcept { low_.clear(); high_.clear(); }
    void set (double lowCut, double highCut, bool now) noexcept { low_.set (lowCut, 0.7071, now); high_.set (highCut, 0.7071, now); }
    void tick() noexcept { low_.tick(); high_.tick(); }
    void process (float* l, float* r, int n) noexcept { low_.process (l, r, n, Tone::Kind::high); high_.process (l, r, n, Tone::Kind::low); }
private:
    Tone low_, high_;
};
} // namespace mr::reverb::reverses
