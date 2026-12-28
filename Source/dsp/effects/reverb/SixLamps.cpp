// Six Lamps: three lights in two colours for six reverbs, and three knobs. Every colour stands for a machine of its own.
//
//   Plate   in > [vector] > (+) > [vector] > [vector] > four delays > losses > mirror > back
//           [vector]: an all-pass whose inside is no delay but four of them behind an orthogonal matrix, so four sounds go in and four
//           come out, and all four have been everywhere. Nothing of it is coloured, however strongly it mixes.
//   Mod     the same plate, its delays swayed (pitch), and four turning poles behind it (phase)
//   Room    five hard reflections in front, the slap of a bare flat, then a short and stiller net of the same kind
//   Epic    six echoes that hear each other in a ring: what one sends to another depends only on how far apart they stand. All six move
//   Pad     long, overlapping windows play what was just heard an octave lower and an octave higher, into the plate. Tone is their balance
//   Spring  no delay at all. A coil of wire has tones, some four hundred below the pitch at which nothing travels any more, and they lie closer
//           and closer towards it: f = fc sin (n / (2 fc t)). Two coils of such tones are struck; their sum makes the dripping echo by itself.
//           A bank of tones as Sheet Metal is (StudioPlate.cpp), with the law of a coil for their pitches, signs and weights where that has a plate's
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

inline void mirror (float* v) noexcept // orthogonal, four by four
{
    const float a = 0.5f * (v[0] + v[1]), b = 0.5f * (v[0] - v[1]), c = 0.5f * (v[2] + v[3]), d = 0.5f * (v[2] - v[3]); v[0] = a + c; v[1] = b + d; v[2] = a - c; v[3] = d - b;
}

// Gerzon's all-pass for four sounds at once.
class Vector
{
public:
    Bank<4> line;
    void prepare (double fs, double longestMs) { fs_ = fs; line.prepare (0.001 * longestMs * fs + 0.004 * fs); }
    void clear() noexcept { line.clear(); }
    void aim (const double* ms, double size) noexcept { mean_ = 0.0; for (int i = 0; i < 4; ++i) { const int n = prime (0.001 * ms[i] * size * fs_); line.length (i, n); mean_ += 0.25 * n; } }
    double mean() const noexcept { return mean_; }
    void process (float* __restrict x, float g) noexcept
    {
        alignas (16) float v[4], w[4]; line.read (v); mirror (v); for (int i = 0; i < 4; ++i) { w[i] = x[i] + g * v[i]; x[i] = v[i] - g * w[i]; } line.write (w);
    }
private:
    double fs_ = 48000.0, mean_ = 0.0;
};

// One coil as its tones. Struck at one end and heard at the other, every second tone comes out turned over.
class Coil
{
public:
    static constexpr int kMost = 560, W = 8;
    void prepare (double fs, double edge, double seconds) noexcept
    {
        fs_ = fs; edge_ = edge; const double places = 2.0 * edge * seconds; count_ = std::min (kMost, (int) (0.5 * kPi * places * 0.985)); while (count_ % W != 0) --count_;
        for (int n = 0; n < count_; ++n)
        {
            const double f = edge * std::sin ((n + 1) / places), w = 2.0 * kPi * f / fs; turnRe_[n] = std::cos (w); turnIm_[n] = std::sin (w); hz_[n] = (float) f;
            // The magnets at both ends hold the lowest and let go of the highest; close to the edge the tones crowd, and each is weaker for it.
            const double low = f / std::hypot (f, 90.0), high = 1.0 / (1.0 + std::pow (f / (0.80 * edge), 6.0)); out_[n] = (float) ((n & 1 ? -1.0 : 1.0) * low * high * 0.00034);
        }
        clear();
    }
    void clear() noexcept { for (int n = 0; n < kMost; ++n) re_[n] = im_[n] = 0.0f; next_ = 0; }
    void decay (double seconds, bool now) noexcept { want_ = seconds; if (now) for (int n = 0; n < count_; n += W) lay (n); }
    void tick() noexcept { for (int k = 0; k < 6; ++k) { lay (next_); next_ = next_ + W >= count_ ? 0 : next_ + W; } }
    double lasts (double hz) const noexcept { return want_ / (1.0 + std::pow (hz / 3600.0, 2.0)); }
    float process (float x) noexcept
    {
        alignas (32) float sum[W] {}; x += 1.0e-18f;
        for (int n = 0; n < count_; n += W)
            for (int k = 0; k < W; ++k)
            {
                const float a = re_[n + k], b = im_[n + k], c = stepRe_[n + k], s = stepIm_[n + k], p = c * a - s * b + x; im_[n + k] = s * a + c * b; re_[n + k] = p; sum[k] += out_[n + k] * p;
            }
        float y = 0.0f; for (float s : sum) y += s; return y;
    }
private:
    void lay (int n) noexcept { for (int k = n; k < n + W; ++k) { const double keep = std::pow (10.0, -3.0 / (lasts (hz_[k]) * fs_)); stepRe_[k] = (float) (keep * turnRe_[k]); stepIm_[k] = (float) (keep * turnIm_[k]); } }
    alignas (32) float re_[kMost] {}, im_[kMost] {}, stepRe_[kMost] {}, stepIm_[kMost] {}, out_[kMost] {}, hz_[kMost] {}; double turnRe_[kMost] {}, turnIm_[kMost] {};
    double fs_ = 48000.0, edge_ = 4300.0, want_ = 2.0; int count_ = 0, next_ = 0;
};

// Four windows that overlap by three quarters read the same memory at another speed. Where each of them begins is a little by chance.
class Voices
{
public:
    void prepare (double fs, double windowMs, uint32_t seed) { length_ = std::max (64, (int) (0.001 * windowMs * fs) / 4 * 4); seed_ = seed; line_.prepare (2.7 * length_ + 32.0); clear(); }
    void clear() noexcept { line_.clear(); dice_ = dsp::Noise (seed_); for (int k = 0; k < 4; ++k) { age_[k] = k * length_ / 4; for (int v = 0; v < 2; ++v) back_[v][k] = start (v); } }
    void write (float x) noexcept { line_.write (x); }
    // Voice 0 an octave below, voice 1 an octave above.
    void read (float& low, float& high) noexcept
    {
        low = high = 0.0f;
        for (int k = 0; k < 4; ++k)
        {
            if (age_[k] >= length_) { age_[k] = 0; for (int v = 0; v < 2; ++v) back_[v][k] = start (v); }
            const float s = (float) std::sin (kPi * age_[k] / length_), w = 0.5f * s * s; low += w * line_.read (back_[0][k] + 0.5 * age_[k]); high += w * line_.read (back_[1][k] - age_[k]); ++age_[k];
        }
    }
private:
    double start (int voice) noexcept { const double by = (0.5 + 0.5 * dice_.next()) * 0.5 * length_; return voice == 0 ? 4.0 + by : length_ + 6.0 + by; }
    Line line_; dsp::Noise dice_; uint32_t seed_ = 1; int length_ = 4096, age_[4] {}; double back_[2][4] {};
};

class SixLamps : public ReverbBlock
{
public:
    enum Param { decayP, toneP, mixP, typeP, wetP, trailsP };
    enum Type { plate, spring, epic, mod, room, pad };
    using ReverbBlock::ReverbBlock;

protected:
    static constexpr double kIn[4] { 2.3, 3.7, 5.3, 6.7 }, kFirst[4] { 8.9, 12.7, 17.9, 21.1 }, kSecond[4] { 26.9, 31.7, 37.1, 23.3 }, kRow[4] { 41.3, 47.9, 53.9, 37.7 };
    static constexpr int kRing = 6;
    static constexpr double kEcho[kRing] { 91.0, 137.0, 173.0, 229.0, 281.0, 347.0 };
    struct Slap { double ms; float left, right; };
    static constexpr Slap kSlaps[5] { { 7.9, 0.62f, 0.25f }, { 12.1, -0.22f, 0.55f }, { 19.7, 0.48f, -0.30f }, { 29.3, -0.26f, -0.42f }, { 38.9, 0.30f, 0.34f } };
    void build() override
    {
        in_.prepare (fs_, 7.0); first_.prepare (fs_, 21.1 * 1.7); second_.prepare (fs_, 37.1 * 1.7); row_.prepare (0.001 * 53.9 * 1.7 * fs_ + 0.004 * fs_); ring_.prepare (0.001 * 347.0 * fs_ + 0.008 * fs_);
        for (auto& w : wall_) w.prepare (0.045 * fs_); coil_[0].prepare (fs_, 4350.0, 0.0327); coil_[1].prepare (fs_, 3900.0, 0.0411); voices_.prepare (fs_, 230.0, 0x3C6EF372u);
        for (auto& t : thin_) t.set (fs_, 28.0); for (auto& p : gentle_) p.lowpass (fs_, 3600.0, 0.6);
        // A matrix that looks the same from every place of the ring: all tones around the ring pass with one strength, each turned by another angle.
        for (int d = 0; d < kRing; ++d)
        {
            double s = 0.0; for (int k = 0; k < kRing; ++k) { const int h = std::min (k, kRing - k); const double a = k == 0 ? 0.0 : k == 3 ? kPi : (k < 3 ? 1.0 : -1.0) * (h == 1 ? 1.9 : 0.7); s += std::cos (2.0 * kPi * k * d / kRing + a); }
            around_[d] = (float) (s / kRing);
        }
        change_.prepare (fs_); drift_.prepare (fs_, 0xBB67AE85u); drift_.pace (0.9); tone_.prepare (fs_); body_.prepare (fs_); for (auto* g : { &low_, &high_ }) g->prepare (fs_, 30.0); sweep_.prepare (fs_); sweep_.rate (0.31);
    }
    void clear() noexcept override
    {
        in_.clear(); first_.clear(); second_.clear(); row_.clear(); ring_.clear(); loss_.clear(); far_.clear(); for (auto& w : wall_) w.clear(); for (auto& c : coil_) c.clear(); voices_.clear(); for (auto& t : thin_) t.reset(); for (auto& p : gentle_) p.reset();
        drift_.reset(); sweep_.reset(); tone_.clear(); body_.clear(); for (auto& c : phase_) for (float& s : c) s = 0.0f; bend_ = 0.2f; bendStep_ = 0.0f; for (int i = 0; i < kRing; ++i) turn_[i] = std::fmod (0.618034 * i, 1.0);
    }
    void settings (bool now) noexcept override
    {
        const double m = 0.01 * value (mixP); levels (isOn (wetP) ? 0.0 : 1.0, m * std::sqrt (m)); change_.ask (choice (typeP), now); aim (now);
    }
    double seconds() const noexcept
    {
        const double d = 0.1 * value (decayP); static constexpr double from[6] { 0.5, 0.8, 1.2, 0.6, 0.18, 1.2 }, to[6] { 9.0, 5.0, 24.0, 11.0, 6.0, 26.0 }; const int k = change_.program(); return from[k] * std::pow (to[k] / from[k], d);
    }
    void aim (bool now) noexcept
    {
        const int k = change_.program(); const double t = seconds(), size = k == room ? 0.46 : k == pad ? 1.6 : k == mod ? 1.12 : 1.0; in_.aim (kIn, 1.0); first_.aim (kFirst, size); second_.aim (kSecond, size);
        loss_.corners (fs_, 160.0, k == room ? 3300.0 : k == pad ? 4200.0 : 6300.0); double mean = 0.0;
        for (int i = 0; i < 4; ++i) { const int a = prime (0.001 * kRow[i] * size * fs_); row_.length (i, a); const double way = a + 1.3 * (first_.mean() + second_.mean()); loss_.set (i, way, t, k == room ? 0.8 : 1.12, k == room ? 0.42 : k == pad ? 0.30 : 0.46); mean += 0.25 * way / fs_; }
        far_.corners (fs_, 110.0, 5200.0); double wide = 0.0; for (int i = 0; i < kRing; ++i) { const int a = prime (0.001 * kEcho[i] * fs_); ring_.length (i, a); far_.set (i, a, t, 0.9, 0.55); wide += a / (kRing * fs_); }
        for (auto& c : coil_) c.decay (t, now);
        if (now) { in_.line.jump(); first_.line.jump(); second_.line.jump(); row_.jump(); loss_.jump(); ring_.jump(); far_.jump(); }
        const double x = 0.1 * value (toneP); tone_.set (k == pad ? 7800.0 : 1300.0 * std::pow (k == spring ? 6.0 : 11.0, x), now); body_.set (k == pad ? 40.0 : 30.0 + 150.0 * x * x, now);
        // On the pad the knob is a balance: one octave down at one end, one up at the other, both in the middle.
        low_.set (k == pad ? std::min (1.0, 2.0 - 2.0 * x) : 0.0); high_.set (k == pad ? std::min (1.0, 2.0 * x) : 0.0); if (now) { low_.snap(); high_.snap(); }
        static constexpr double even[6] { 1.42, 1.0, 1.36, 1.56, 1.40, 1.02 }; trim (even[k] * (k == epic ? 1.25 * evened (wide, t) : k == spring ? 1.7 * std::pow (std::min (1.0, 1.6 / t), 0.30) : k == room ? 1.45 * std::pow (evened (mean, t), 0.7) : 1.9 * evened (mean, t)));
        trails (isOn (trailsP), 1.15 * t + (k == pad ? 0.6 : k == epic ? 0.4 : 0.1));
        for (int b = 0; b < kBands; ++b) show (b, k == spring ? coil_[0].lasts (kBandHz[b]) : k == epic ? far_.decay (2, ring_.goal (2), kBandHz[b]) : loss_.decay (1, row_.goal (1) + 1.3 * (first_.mean() + second_.mean()), kBandHz[b]));
    }
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); clear(); aim (true); }
        const int k = change_.program(); drift_.tick(); sweep_.tick(); tone_.tick(); body_.tick(); low_.tick(); high_.tick(); loss_.tick(); far_.tick(); if (k == spring) for (auto& c : coil_) c.tick();
        const double deep = 0.001 * fs_ * (k == mod ? 0.62 : k == pad ? 0.30 : k == plate ? 0.06 : 0.0);
        for (int i = 0; i < 4; ++i) { const double s = 0.7 * drift_.at (i) + 0.6 * sweep_.at (0.25 * i); first_.line.sway (i, deep * s); row_.sway (i, -0.8 * deep * s); } in_.line.tick(); first_.line.tick(); second_.line.tick(); row_.tick();
        if (k == epic) for (int i = 0; i < kRing; ++i) { turn_[i] += (0.21 + 0.067 * i) * kGrid / fs_; turn_[i] -= std::floor (turn_[i]); ring_.sway (i, 0.0013 * fs_ * std::sin (2.0 * kPi * turn_[i])); } ring_.tick();
        const auto to = (float) std::tan (kPi * 520.0 * std::exp2 (1.5 * sweep_.at (0.1)) / fs_), a = (to - 1.0f) / (to + 1.0f); bendStep_ = (a - bend_) / kGrid;
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int k = change_.program();
        for (int i = 0; i < n; ++i)
        {
            float x = (float) thin_[0].high (l[i]), y = (float) thin_[1].high (r[i]), a = 0.0f, b = 0.0f;
            if (k == spring) { const float p = coil_[0].process (0.7f * x + 0.3f * y), q = coil_[1].process (0.3f * x + 0.7f * y); a = 0.85f * p + 0.45f * q; b = 0.45f * p + 0.85f * q; }
            else if (k == epic)
            {
                alignas (32) float v[kRing], w[kRing]; ring_.read (v); far_.process (v); a = 0.75f * (v[0] - v[2] + v[4]); b = 0.75f * (v[1] - v[3] + v[5]);
                for (int j = 0; j < kRing; ++j) { float s = 0.0f; for (int d = 0; d < kRing; ++d) s += around_[d] * v[(j + d) % kRing]; w[j] = s; }
                w[0] += 0.8f * x; w[1] += 0.8f * y; w[3] += 0.4f * x; w[4] += 0.4f * y; ring_.write (w);
                alignas (16) float z[4] { a, b, 0.0f, 0.0f }; in_.process (z, 0.55f); first_.process (z, 0.6f); a = 0.70f * a + 0.55f * z[0]; b = 0.70f * b + 0.55f * z[1];
            }
            else
            {
                float slapL = 0.0f, slapR = 0.0f;
                if (k == room) { wall_[0].write (x); wall_[1].write (y); for (const auto& s : kSlaps) { const int at = (int) (0.001 * s.ms * fs_); slapL += s.left * wall_[0].at (at); slapR += s.right * wall_[1].at (at + 17); } x = 0.45f * x + 0.8f * slapL; y = 0.45f * y + 0.8f * slapR; }
                if (k == pad)
                {
                    voices_.write (0.5f * (x + y)); float down = 0.0f, up = 0.0f; voices_.read (down, up); const float p = low_.next(), q = high_.next(); down = (float) gentle_[0].process (p * down); up = (float) gentle_[1].process (q * up);
                    x = 0.30f * x + 1.5f * down + 1.2f * up; y = 0.30f * y + 1.5f * down - 1.2f * up;
                }
                alignas (16) float z[4] { x, y, 0.5f * (x - y), 0.0f }, v[4]; in_.process (z, 0.60f); row_.read (v); loss_.process (v); a = 0.62f * (v[0] - v[2]) + 0.30f * z[0]; b = 0.62f * (v[1] + v[3]) + 0.30f * z[1]; mirror (v);
                for (int j = 0; j < 4; ++j) v[j] += 0.62f * z[j]; first_.process (v, k == room ? 0.45f : 0.62f); a += 0.30f * v[0]; b += 0.30f * v[3]; second_.process (v, k == room ? 0.40f : 0.55f); a += 0.34f * v[2]; b += 0.34f * v[1]; row_.write (v);
                if (k == room) { a = 1.0f * a + 0.80f * slapL; b = 0.80f * b + 0.66f * slapR; }
                if (k == mod)
                {
                    float* const side[2] { &a, &b }; bend_ += bendStep_;
                    for (int c = 0; c < 2; ++c) { float s = *side[c]; const float g = c == 0 ? bend_ : 0.93f * bend_; for (int j = 0; j < 4; ++j) { const float u = g * s + phase_[c][j]; phase_[c][j] = settled (s - g * u); s = u; } *side[c] = 0.80f * *side[c] + 0.62f * s; }
                }
            }
            outL[i] = body_.high (0, tone_.low (0, a)); outR[i] = body_.high (1, tone_.low (1, b));
        }
        if (k != mod) bend_ += bendStep_ * (float) n;
        change_.process (outL, outR, n);
    }

private:
    Vector in_, first_, second_; Bank<4> row_; Losses<4> loss_; Bank<kRing> ring_; Losses<kRing> far_; Line wall_[2]; Coil coil_[2]; Voices voices_; dsp::OnePole thin_[2]; dsp::Biquad gentle_[2];
    SoftPole tone_, body_; Glide low_, high_; Change change_; Drift<4> drift_; Turn sweep_; double turn_[kRing] {}; float around_[kRing] {}, phase_[2][4] {}, bend_ = 0.2f, bendStep_ = 0.0f;
};
} // namespace

void addSixLamps (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.six-lamps"; i.name = "Six Lamps"; i.reference = "MXR M300 Reverb";
    i.note = "Decay, Tone and Mix, all six reverbs in the order of the lights, and the wet mode of its start-up menu. As the manual says: Mix ends at an even half, on Pad the Tone knob goes from the octave below over both to the octave above, Mod is the plate moved, "
             "Epic is delays that are connected and move, Room has a slap in front. The nets, the tones of the two coils and the seconds behind Decay are our own. The expression jack is what a pedal can be set to here on any dial.";
    i.params = { icon::knob ("decay", "Decay", 4.5f), icon::knob ("tone", "Tone", 5.0f), icon::percent ("mix", "Mix", 45.0f), choices ("type", "Reverb", { "Plate", "Spring", "Epic", "Mod", "Room", "Pad" }, 0), icon::toggle ("wet", "Wet Mode", false), icon::tailSwitch() };
    addBlock<SixLamps> (r, i);
}
} // namespace mr::reverb
