// Four Climates: a figure of eight. The sound runs through two halves that feed each other.
//
//   in -> pre-delay (Hall, Plate) | band filter, few bits (Lo-Fi) | octaves below and above (Sonar)
//      -> three all-passes a side -> half A: moving all-pass, line, loss, all-pass, line -> into B
//                                 -> half B: the same with other lengths               -> into A
//   out: six places on the four lines for each side
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

class FourClimates : public ReverbBlock
{
public:
    enum { decayP, dampP, xP, programP, mixP, modP, sustainP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr double kLargest = 1.7, kSize[4] { 1.7, 0.82, 1.05, 1.36 };
    static constexpr double kFirst[2] { 21.7, 29.3 }, kLineA[2] { 83.9, 97.3 }, kSecond[2] { 41.3, 57.1 }, kLineB[2] { 73.7, 61.9 }, kIn[2][3] { { 4.7, 11.9, 8.1 }, { 5.3, 9.1, 13.3 } };

protected:
    void build() override
    {
        for (int h = 0; h < 2; ++h)
        {
            first_[h].prepare (0.001 * kLargest * kFirst[h] * fs_ + 80.0); second_[h].prepare (0.001 * kLargest * kSecond[h] * fs_ + 8.0);
            a_[h].prepare (0.001 * kLargest * kLineA[h] * fs_ + 8.0); b_[h].prepare (0.001 * kLargest * kLineB[h] * fs_ + 8.0);
            for (int k = 0; k < 3; ++k) in_[h][k].prepare (0.001 * kIn[h][k] * fs_);
            low_[h].set (fs_, 55.0);
        }
        before_.prepare (fs_, 400.0); octaves_.prepare (fs_, 12.0, 0x50u); crush_.prepare (fs_); band_.prepare (fs_); floor_.prepare (fs_); change_.prepare (fs_);
        for (auto* g : { &under_, &over_, &plain_ }) g->prepare (fs_, 25.0);
        long_.prepare (fs_, 260.0); damp_.prepare (fs_, 40.0); depth_.prepare (fs_, 90.0);
    }
    void clear() noexcept override
    {
        for (int h = 0; h < 2; ++h) { first_[h].clear(); second_[h].clear(); a_[h].clear(); b_[h].clear(); dull_[h].s = 0.0f; low_[h].reset(); for (auto& p : in_[h]) p.clear(); }
        before_.clear(); octaves_.clear(); crush_.clear(); band_.clear(); floor_.clear(); sway_.clear();
    }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (programP), now); if (now) shape();
        program (now);
        const bool sustain = isOn (sustainP); const double decay = value (decayP);
        long_.set (sustain ? 1.0 : 0.0); damp_.set (between (15000.0, 900.0, 0.01 * value (dampP)));
        mix (value (mixP), dsp::dbToGain (value (levelP)));
        trails (isOn (trailsP), sustain || atMax (decayP) ? kNever : decay + 1.0);
        for (int b = 0; b < kBands; ++b) show (b, sustain ? kNever : decay / (1.0 + std::pow (kBandHz[b] / damp_.goal(), 2.0)));
        if (now) { long_.snap(); damp_.snap(); depth_.snap(); }
    }
    void program (bool now) noexcept
    {
        const int p = change_.program(); const double x = 0.01 * value (xP);
        before_.set (p < 2 ? 320.0 * x * x : 0.0, now);
        under_.set (p == 3 ? 1.25 * std::sqrt (std::min (1.0, 2.0 * (1.0 - x))) : 0.0); over_.set (p == 3 ? 1.0 * std::sqrt (std::min (1.0, 2.0 * x)) : 0.0); plain_.set (p == 3 ? 0.3 : 1.0);
        crush_.set (p == 2 ? 0.34 + 0.22 * x : 0.0, now);
        band_.set (p == 2 ? between (5200.0, 1500.0, x) : 17000.0, p == 2 ? 0.9 + x : 0.71, now); floor_.set (p == 2 ? between (60.0, 620.0, x) : 25.0, 0.8, now);
        const int m = choice (modP); const double ms[3] { p == 3 ? 0.0 : 0.09, 0.42, 1.15 }; depth_.set (0.001 * ms[m] * fs_); rate_ = m == 0 ? 0.35 : m == 1 ? 0.55 : 0.8;
        const double gain[4] { 1.0, 0.95, 0.95 + 0.9 * x, 0.58 }; trim (kTrim * gain[p] * evened (0.12 * kSize[p], value (decayP)));
        if (now) for (auto* g : { &under_, &over_, &plain_ }) g->snap();
    }
    void tick() noexcept override
    {
        if (change_.tick()) { clear(); emptied(); shape(); program (true); }
        for (auto* g : { &under_, &over_, &plain_, &long_, &damp_, &depth_ }) g->tick();
        octaves_.set (-12.0, 12.0, false); octaves_.tick(); crush_.tick(); band_.tick(); floor_.tick(); sway_.tick (rate_, fs_);
        const double s = long_.end(), seconds = s > 0.995 || atMax (decayP) ? kNever : between (value (decayP), 160.0, s);
        const auto k = (float) (seconds >= kNever ? 1.0 : dsp::lerp (Dull::of (damp_.end(), fs_), 1.0, s * s));
        for (int h = 0; h < 2; ++h)
        {
            place_[h].aim (one_[h] + depth_.end() * sway_.at[h]); place_[2 + h].aim (a_len_[h] + 0.6 * depth_.end() * sway_.at[2 + h]); dull_[h].k = k;
            keep_[h][0] = (float) fading (one_[h] + a_len_[h], seconds, fs_); keep_[h][1] = (float) fading (two_[h] + b_len_[h], seconds, fs_);
        }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid];
        std::copy (l, l + n, x[0]); std::copy (r, r + n, x[1]);
        before_.process (x[0], x[1], n);
        const int p = change_.program();
        if (p == 3)
        {
            float u[kGrid], o[kGrid];
            for (int i = 0; i < n; ++i) u[i] = o[i] = 0.5f * (l[i] + r[i]);
            octaves_.process (u, o, n);
            for (int i = 0; i < n; ++i) { const float a = under_.next() * u[i], b = over_.next() * o[i], d = plain_.next(); x[0][i] = d * x[0][i] + a + 0.8f * b; x[1][i] = d * x[1][i] + a - 0.8f * b; }
        }
        crush_.process (x[0], x[1], n);
        for (int i = 0; i < n; ++i)
        {
            const float end[2] { b_[1].at (b_len_[1]), b_[0].at (b_len_[0]) }; // each half hears the end of the other
            for (int h = 0; h < 2; ++h)
            {
                float v = (float) low_[h].high (x[h][i]);
                for (auto& s : in_[h]) v = s.run (v, 0.66f);
                v = first_[h].run (0.6f * v + keep_[h][1] * end[h], -0.66f, place_[h].next());
                const float d = keep_[h][0] * dull_[h].run (a_[h].read (place_[2 + h].next())); a_[h].write (v);
                b_[h].write (second_[h].run (d, 0.52f));
            }
            outL[i] = tap (a_[1], a_len_[1], 0.083) + tap (a_[1], a_len_[1], 0.691) - tap (b_[1], b_len_[1], 0.437) + tap (b_[0], b_len_[0], 0.877) - tap (a_[0], a_len_[0], 0.359) - tap (b_[0], b_len_[0], 0.211);
            outR[i] = tap (a_[0], a_len_[0], 0.101) + tap (a_[0], a_len_[0], 0.733) - tap (b_[0], b_len_[0], 0.491) + tap (b_[1], b_len_[1], 0.823) - tap (a_[1], a_len_[1], 0.307) - tap (b_[1], b_len_[1], 0.173);
        }
        if (p == 2) { band_.process (outL, outR, n, Tone::Kind::low, true); floor_.process (outL, outR, n, Tone::Kind::high, true); }
        change_.process (outL, outR, n);
    }
private:
    static float tap (const Ring& r, int length, double place) noexcept { return r.at (1 + (int) (place * length)); }
    void shape() noexcept
    {
        const double s = 0.001 * fs_ * kSize[change_.program()];
        for (int h = 0; h < 2; ++h)
        {
            one_[h] = prime (s * kFirst[h]); a_len_[h] = prime (s * kLineA[h]); two_[h] = prime (s * kSecond[h]); b_len_[h] = prime (s * kLineB[h]);
            second_[h].length (two_[h]); place_[h].jump (one_[h]); place_[2 + h].jump (a_len_[h]);
        }
    }
    static constexpr double kTrim = 1.0;
    Pass first_[2], second_[2], in_[2][3];
    Ring a_[2], b_[2];
    Mover place_[4];
    Dull dull_[2];
    Sways<4> sway_;
    PreDelay before_;
    Shifter octaves_;
    Crush crush_;
    Tone band_, floor_;
    Changeover change_;
    Glide under_, over_, plain_, long_, damp_, depth_;
    dsp::OnePole low_[2];
    float keep_[2][2] {};
    int one_[2] {}, two_[2] {}, a_len_[2] {}, b_len_[2] {};
    double rate_ = 0.5;
};
} // namespace

void addFourClimates (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.four-climates"; i.name = "Four Climates"; i.reference = "Walrus Audio Fathom";
    i.note = "Hall, plate, a narrow worn-out band, and a reverb fed with octaves below and above; X is pre-delay, filter width or the balance of the octaves, Sustain stretches the tail while it is held. "
             "Our own design after the published controls and behaviour.";
    i.params = { logParam ("decay", "Decay", Unit::seconds, 0.3f, 25, 5), percent ("damp", "Dampen", 30), percent ("x", "X", 55), choices ("program", "Program", { "Hall", "Plate", "Lo-Fi", "Sonar" }, 3),
                 percent ("mix", "Mix", 50), choices ("mod", "Mod", { "Low", "Medium", "High" }, 1), toggle ("sustain", "Sustain"), outLevel(), tailSwitch() };
    addBlock<FourClimates> (r, i);
}
} // namespace mr::reverb
