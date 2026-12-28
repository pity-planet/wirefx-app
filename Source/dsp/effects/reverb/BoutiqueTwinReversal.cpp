// Twin Reversal: two machines in a row that run backwards, each with a way back of its own.
//
//   I    in -> tape read backwards in stretches -> all-pass cloud -> second tape read backwards
//   II   in -> backwards -> cloud with an octave above climbing in it
//   III  in -> backwards -> cloud with an octave below sinking in it, driven
//   IV   in -> cloud -> backwards (octave below and above in its way back) -> second, forward cloud
//   V    in -> echo whose pitch steps up -> echo whose pitch steps down
//   the clouds: four all-passes and two crossing lines a side; Dive and Rise turn the clock of everything
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

// Reads a memory backwards, stretch after stretch. Each stretch starts where its wave goes on
// from the last one, and the two overlap for a seventh of their length.
class Backwards
{
public:
    void prepare (double fs, double longest) { fs_ = fs; for (auto& m : memory_) m.prepare (2.3 * longest + 0.03 * fs + 64.0); clear(); }
    void clear() noexcept { for (auto& m : memory_) m.clear(); for (auto& v : voices_) v = {}; left_ = 0; next_ = 0; }
    void stretch (double samples) noexcept { length_ = std::max (256, (int) samples); }
    void write (float l, float r) noexcept { memory_[0].write (l); memory_[1].write (r); }
    void read (float& l, float& r) noexcept
    {
        if (--left_ <= 0)
        {
            const Voice& old = voices_[next_ ^ 1]; const int edge = length_ / 7;
            const int from = old.left > 0 ? match (old.back) : 2;
            voices_[next_] = { from, length_ + edge, length_ + edge, edge }; next_ ^= 1; left_ = length_;
        }
        l = r = 0.0f;
        for (auto& v : voices_)
        {
            if (v.left <= 0) continue;
            const int in = v.whole - v.left, near = std::min (in, v.left); float w = 1.0f;
            if (near < v.edge) { const float t = (float) near / (float) v.edge; w = t * t * (3.0f - 2.0f * t); }
            l += w * memory_[0].at (v.back); r += w * memory_[1].at (v.back); v.back += 2; --v.left;
        }
    }
    float forward (int c, double samples) const noexcept { return memory_[c].at (std::max (1, (int) samples)); }
private:
    struct Voice { int back = 2, left = 0, whole = 1, edge = 1; };
    // Up to 12 ms back: the start whose wave, read backwards, looks most like what is being read.
    int match (int old) const noexcept
    {
        const int reach = (int) (0.012 * fs_), stride = std::max (1, (int) (fs_ / 9000.0)), points = 48; int best = 2; float top = -1.0e30f;
        for (int s = 2; s < reach; s += std::max (1, stride / 2))
        {
            float ab = 0.0f, bb = 1.0e-9f;
            for (int k = 0; k < points; ++k) { const float a = memory_[0].at (old + k * stride) + memory_[1].at (old + k * stride), b = memory_[0].at (s + k * stride) + memory_[1].at (s + k * stride); ab += a * b; bb += b * b; }
            const float like = ab / std::sqrt (bb); if (like > top) { top = like; best = s; }
        }
        return best;
    }
    Ring memory_[2];
    Voice voices_[2];
    double fs_ = 48000.0;
    int length_ = 12000, left_ = 0, next_ = 0;
};

class TwinReversal : public ReverbBlock
{
public:
    enum { feedbackP, regenP, timeP, xP, toneP, mixP, programP, modP, shiftP, modRateP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;

protected:
    // Four all-passes, then two lines that feed each other; big, and cheap to have twice.
    struct Mist
    {
        Pass pass[2][4]; Ring line[2]; Dull dull[2]; Mover at[2]; int length[2] {}; float keep[2] {};
        void prepare (double fs, double size)
        {
            const double ms[2][4] { { 13.3, 27.1, 47.9, 71.7 }, { 15.7, 24.1, 52.3, 66.1 } }, lines[2] { 113.0, 131.0 };
            for (int c = 0; c < 2; ++c) { for (int k = 0; k < 4; ++k) pass[c][k].prepare (0.001 * size * ms[c][k] * fs); length[c] = prime (0.001 * size * lines[c] * fs); line[c].prepare (length[c] + 0.004 * fs + 16.0); }
        }
        void clear() noexcept { for (int c = 0; c < 2; ++c) { for (auto& p : pass[c]) p.clear(); line[c].clear(); dull[c].s = 0.0f; at[c].jump (length[c]); } }
        void set (double seconds, double hz, double fs) noexcept
        {
            for (int c = 0; c < 2; ++c) { double all = length[c]; for (auto& p : pass[c]) all += p.length(); keep[c] = (float) fading (all, seconds, fs); dull[c].k = (float) Dull::of (hz, fs); }
        }
        void run (float& l, float& r) noexcept
        {
            float x[2] { l, r }, d[2];
            for (int c = 0; c < 2; ++c) d[c] = keep[c] * dull[c].run (line[c].read (at[c].next()));
            for (int c = 0; c < 2; ++c)
            {
                float v = 0.8f * x[c] + d[1 - c];
                for (auto& p : pass[c]) v = p.run (v, 0.63f);
                line[c].write (v); x[c] = 0.62f * v + 0.5f * d[c];
            }
            l = x[0]; r = x[1];
        }
    };

    void build() override
    {
        first_.prepare (fs_, 1.25 * fs_); second_.prepare (fs_, 1.25 * fs_); mist_.prepare (fs_, 1.0); far_.prepare (fs_, 0.79);
        up_.prepare (fs_, 12.0, 0x11u); down_.prepare (fs_, 12.0, 0x22u); clock_.prepare (fs_, 12.0, 0x44u, 60.0); wow_.prepare (fs_, 0x55u);
        tone_.prepare (fs_); change_.prepare (fs_); keeper_.prepare (fs_, 0.6); keeper2_.prepare (fs_, 0.6);
        for (auto& e : echo_) for (auto& l : e) l.prepare (1.25 * fs_ + 16.0);
        for (auto* g : { &again_, &regen_, &turn_, &low_, &high_ }) g->prepare (fs_, 25.0);
        for (auto& t : thin_) t.set (fs_, 70.0);
    }
    void clear() noexcept override
    {
        first_.clear(); second_.clear(); mist_.clear(); far_.clear(); up_.clear(); down_.clear(); clock_.clear(); wow_.clear(); tone_.clear(); keeper_.clear(); keeper2_.clear();
        for (auto& e : echo_) for (auto& l : e) l.clear();
        for (auto& t : thin_) t.reset();
        backA_.clear(); backB_.clear(); sway_.clear(); beat_ = 0.0; step_ = 0; bend_ = 0.0;
    }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (programP), now); program (now);
        wow_.set (value (modRateP), 0.45 * value (modP), 0.25, now);
        mix (value (mixP), dsp::dbToGain (value (levelP)));
        const double again = std::max (0.0096 * value (feedbackP), 0.0085 * value (regenP));
        trails (isOn (trailsP), decay() + 0.0022 * value (timeP) * (1.0 + 3.0 / std::max (0.03, -std::log10 (std::max (again, 0.001)))) + 0.5);
        for (int b = 0; b < kBands; ++b) show (b, decay());
    }
    double decay() const noexcept { const int p = change_.program(); return p == 0 ? 2.6 : p == 4 ? 0.8 : between (0.8, 22.0, 0.01 * value (xP)); }
    void program (bool now) noexcept
    {
        const int p = change_.program(); const double t = 0.01 * value (toneP), samples = 0.001 * value (timeP) * fs_;
        again_.set (0.0096 * value (feedbackP)); regen_.set (0.0085 * value (regenP)); turn_.set (p == 0 ? 0.01 * value (xP) : 1.0);
        first_.stretch (samples); second_.stretch (p == 0 ? 0.72 * samples : 0.9 * samples);
        for (auto& e : echoAt_) e.set (samples, now);
        if (p == 0 || p == 4) tone_.set (between (320.0, 3600.0, t), 0.75, now); else tone_.set (between (700.0, 14000.0, t) * (p == 2 ? 0.45 : 1.0), 0.8, now);
        mist_.set (p == 3 ? 1.6 : decay(), p == 2 ? 2600.0 : 6500.0, fs_); far_.set (decay(), 6000.0, fs_);
        const double gain[5] { 2.1, 1.25, 1.15, 1.4, 1.9 }; trim (gain[p] * (p == 0 || p == 4 ? 1.0 : std::pow (3.0 / std::max (1.0, decay()), 0.2)));
        if (now) for (auto* g : { &again_, &regen_, &turn_ }) g->snap();
        steps (now);
    }
    // The two echoes of V step in opposite directions; X picks the order of the intervals.
    void steps (bool now) noexcept
    {
        static constexpr int order[6][4] { { 5, 7, 12, 7 }, { 7, 12, 5, 12 }, { 12, 7, 5, 0 }, { 12, 5, 7, 12 }, { 0, 12, 7, 5 }, { 7, 5, 12, 0 } };
        const int p = change_.program(), k = order[std::min (5, (int) (0.06 * value (xP)))][step_ & 3], j = order[std::min (5, (int) (0.06 * value (xP)))][(step_ + 2) & 3];
        up_.set (p == 4 ? k : 12.0, p == 4 ? k : 12.0, now); down_.set (p == 4 ? -j : -12.0, p == 4 ? -j : -12.0, now);
    }
    void tick() noexcept override
    {
        if (change_.tick()) { clear(); emptied(); program (true); }       // the lines of the other programs still hold what was played long ago
        for (auto* g : { &again_, &regen_, &turn_ }) g->tick();
        const double want = choice (shiftP) == 0 ? 0.0 : choice (shiftP) == 1 ? -12.0 : 12.0;
        bend_ += (1.0 - std::exp (-kGrid / (0.28 * fs_))) * (want - bend_); if (std::abs (bend_ - want) < 0.01) bend_ = want;
        clock_.set (bend_, bend_, false); clock_.tick(); wow_.tick(); tone_.tick(); up_.tick(); down_.tick(); sway_.tick (0.31, fs_);
        for (int c = 0; c < 2; ++c) { mist_.at[c].aim (mist_.length[c] + 0.0006 * fs_ * (1.0 + sway_.at[c])); far_.at[c].aim (far_.length[c] + 0.0006 * fs_ * (1.0 + sway_.at[2 + c])); }
        for (int e = 0; e < 2; ++e) echoPlace_[e].aim (std::max (20.0, echoAt_[e].tick()));
        beat_ += kGrid / std::max (480.0, 0.001 * value (timeP) * fs_);
        if (beat_ >= 1.0) { beat_ -= std::floor (beat_); ++step_; if (change_.program() == 4) steps (false); }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float a[2][kGrid], b[2][kGrid], x[2][kGrid], y[2][kGrid], g[kGrid], h[kGrid], t[kGrid];
        backA_.read (a[0], a[1], n); backB_.read (b[0], b[1], n);
        for (int i = 0; i < n; ++i) { x[0][i] = (float) thin_[0].high (l[i]); x[1][i] = (float) thin_[1].high (r[i]); g[i] = again_.next(); h[i] = regen_.next(); t[i] = turn_.next(); }
        const int p = change_.program();
        if (p < 3)
        {
            // The first machine: a tape read backwards. X leaves some of it running forwards in I.
            const double ahead = 0.001 * value (timeP) * fs_;
            for (int i = 0; i < n; ++i)
            {
                float v[2]; first_.read (v[0], v[1]);
                for (int c = 0; c < 2; ++c) v[c] = std::sqrt (t[i]) * v[c] + std::sqrt (1.0f - t[i]) * first_.forward (c, ahead);
                first_.write (x[0][i] + g[i] * tame (v[1]), x[1][i] + g[i] * tame (v[0]));
                y[0][i] = v[0]; y[1][i] = v[1];
            }
            if (p == 0)
            {
                for (int i = 0; i < n; ++i)
                {
                    float m[2] { y[0][i] + b[0][i], y[1][i] + b[1][i] }, w[2]; mist_.run (m[0], m[1]);
                    second_.read (w[0], w[1]); second_.write (m[0], m[1]);
                    outL[i] = 0.35f * y[0][i] + w[0]; outR[i] = 0.35f * y[1][i] + w[1]; b[0][i] = h[i] * w[1]; b[1][i] = h[i] * w[0];
                }
            }
            else
            {
                for (int i = 0; i < n; ++i)
                {
                    float m[2] { y[0][i], y[1][i] };
                    if (p == 2) for (float& v : m) v = 0.6f * tame (2.6f * v);
                    m[0] += b[0][i]; m[1] += b[1][i];
                    mist_.run (m[0], m[1]); outL[i] = 0.25f * y[0][i] + m[0]; outR[i] = 0.25f * y[1][i] + m[1]; b[0][i] = m[0]; b[1][i] = m[1];
                }
                (p == 1 ? up_ : down_).process (b[0], b[1], n); (p == 1 ? down_ : up_).process (a[0], a[1], 0);
                for (int i = 0; i < n; ++i) { b[0][i] *= 1.1f * h[i]; b[1][i] *= 1.1f * h[i]; }
            }
        }
        else if (p == 3)
        {
            for (int i = 0; i < n; ++i)
            {
                float m[2] { x[0][i] + a[0][i] + b[0][i], x[1][i] + a[1][i] + b[1][i] }, w[2]; mist_.run (m[0], m[1]);
                second_.read (w[0], w[1]); second_.write (m[0], m[1]);
                a[0][i] = b[0][i] = w[0]; a[1][i] = b[1][i] = w[1];
                float f[2] { 0.9f * w[0], 0.9f * w[1] }; far_.run (f[0], f[1]); outL[i] = f[0] + 0.7f * w[0]; outR[i] = f[1] + 0.7f * w[1];
            }
            down_.process (a[0], a[1], n); up_.process (b[0], b[1], n);
            for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c) { a[c][i] *= 0.8f * g[i]; b[c][i] *= 0.8f * h[i]; }
        }
        else
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) y[c][i] = x[c][i] + a[c][i];
            up_.process (y[0], y[1], n);
            for (int i = 0; i < n; ++i)
            {
                const double at = echoPlace_[0].next();
                for (int c = 0; c < 2; ++c) { const float d = echo_[0][c].read (at); echo_[0][c].write (y[c][i]); y[c][i] = d; a[1 - c][i] = g[i] * d; }
            }
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) x[c][i] = 0.8f * y[c][i] + b[c][i];
            down_.process (x[0], x[1], n);
            for (int i = 0; i < n; ++i)
            {
                const double at = echoPlace_[1].next();
                for (int c = 0; c < 2; ++c) { const float d = echo_[1][c].read (at); echo_[1][c].write (x[c][i]); b[1 - c][i] = h[i] * d; (c ? outR : outL)[i] = (c ? 0.6f : 1.0f) * y[c][i] + (c ? 1.0f : 0.6f) * d; }
            }
        }
        keeper_.process (a[0], a[1], n); keeper2_.process (b[0], b[1], n);
        if (p < 3) for (auto& s : a) for (float& v : s) v = 0.0f;
        backA_.write (a[0], a[1], n); backB_.write (b[0], b[1], n);
        tone_.process (outL, outR, n, p == 0 || p == 4 ? Tone::Kind::band : Tone::Kind::low);
        wow_.process (outL, outR, n); clock_.process (outL, outR, n);
        change_.process (outL, outR, n);
    }
private:
    Backwards first_, second_;
    Mist mist_, far_;
    Ring echo_[2][2];
    Stretch echoAt_[2];
    Mover echoPlace_[2];
    Shifter up_, down_, clock_;
    Wow wow_;
    Tone tone_;
    Changeover change_;
    Keeper keeper_, keeper2_;
    Behind backA_, backB_;
    Sways<4> sway_;
    Glide again_, regen_, turn_, low_, high_;
    dsp::OnePole thin_[2];
    double beat_ = 0.0, bend_ = 0.0;
    int step_ = 0;
};
} // namespace

void addTwinReversal (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.twin-reversal"; i.name = "Twin Reversal"; i.reference = "Walrus Audio Lore";
    i.note = "Two machines in a row that run backwards, with a way back each: reversed echo into reversed, rising or sinking clouds, a reversed cloud into a forward one, and two echoes whose pitches step against each other. "
             "Our own design after the published controls and behaviour.";
    i.params = { percent ("feedback", "Feedback", 45), percent ("regen", "Regen", 55), linear ("time", "Time", Unit::milliseconds, 40, 1200, 520, true), percent ("x", "X", 60), percent ("tone", "Tone", 60), percent ("mix", "Mix", 52),
                 choices ("program", "Program", { "Reverse > Reverse", "Reverse > Rising", "Reverse > Sinking", "Reversed Cloud", "Pitch Duel" }, 1), percent ("mod", "Mod", 25),
                 choices ("shift", "Shift", { "Off", "Dive", "Rise" }, 0), logParam ("modrate", "Mod Rate", Unit::hertz, 0.05f, 10, 0.6f, true), outLevel(), tailSwitch() };
    addBlock<TwinReversal> (r, i);
}
} // namespace mr::reverb
