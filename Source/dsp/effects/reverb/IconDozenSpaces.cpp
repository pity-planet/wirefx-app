// Dozen Spaces: twelve ways through the same machine. A large tank of sixteen lines and a small one of eight stand in
// the middle; what lies in front of them, behind them and around them is chosen by the algorithm, and the last four
// dials change their job with it.
//   in > pre-delay > (coils | rising row | diffusion) > large tank <(octaves | the whole way back)> > small tank beside or behind it
//      > (echo with a filter | tremolo | expander and compressor | two clippers) > shelves > out
#include "BoutiqueParts.h"
#include "IconCells.h"
#include "Networks.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

enum Space { hall, room, plate, spring, dual, reverse, modecho, blackhole, mangled, tremolo, dyna, shimmer };

template <int N>
class SpaceTank
{
public:
    void prepare (double fs, const std::array<double, (size_t) N>& line, const std::array<double, (size_t) N>& pass, double most, uint32_t seed)
    {
        fs_ = fs; ms_ = line; in_ = pass; line_.prepare (0.001 * *std::max_element (line.begin(), line.end()) * most * fs + 0.006 * fs); pass_.line.prepare (0.001 * *std::max_element (pass.begin(), pass.end()) * std::min (most, 1.6) * fs + 8.0); drift_.prepare (fs, seed); clear();
    }
    void clear() noexcept { line_.clear(); pass_.clear(); loss_.clear(); drift_.reset(); }
    void set (double size, double t, double lowHz, double low, double highHz, double high, float g, double sway, double pace, bool now) noexcept
    {
        g_ = g; sway_ = sway * 0.001 * fs_; drift_.pace (pace); loss_.corners (fs_, lowHz, highHz); mean_ = 0.0;
        for (int i = 0; i < N; ++i) { const int a = prime (0.001 * ms_[(size_t) i] * size * fs_), b = prime (0.001 * in_[(size_t) i] * std::min (size, 1.6) * fs_); line_.length (i, a); pass_.line.length (i, b); mean_ += (double) (a + b) / N; loss_.set (i, a + 1.15 * b, t, low, high); }
        if (now) { line_.jump(); pass_.line.jump(); loss_.jump(); }
    }
    void tick() noexcept { drift_.tick(); loss_.tick(); for (int i = 0; i < N; ++i) line_.sway (i, sway_ * drift_.at (i)); line_.tick(); pass_.line.tick(); }
    // `stay`: what goes on round; the rest makes room for something that comes back from outside.
    void process (float inL, float inR, float stay, float& outL, float& outR) noexcept
    {
        alignas (32) float v[N]; line_.read (v); loss_.process (v); pass_.process (v, g_); float a = 0.0f, b = 0.0f;
        for (int k = 0; k < N; k += 4) { a += v[k] - v[k + 2]; b += v[k + 1] - v[k + 3]; } outL = kOut * a; outR = kOut * b; hadamard<N> (v);
        for (int k = 0; k < N; ++k) v[k] = stay * v[k] + ((k * 3) & 4 ? -kIn : kIn) * (k & 1 ? inR : inL); line_.write (v);
    }
    double pass() const noexcept { return mean_ / fs_; }
    double decay (double hz) const noexcept { return loss_.decay (0, line_.goal (0) + 1.15 * pass_.line.goal (0), hz); }

private:
    static constexpr float kIn = N == 16 ? 0.354f : 0.5f, kOut = N == 16 ? 0.354f : 0.5f;
    std::array<double, (size_t) N> ms_ {}, in_ {}; Bank<N> line_; Passes<N> pass_; Losses<N> loss_; Drift<N> drift_; float g_ = 0.6f; double fs_ = 48000.0, sway_ = 0.0, mean_ = 0.0;
};

class DozenSpaces : public ReverbBlock
{
public:
    enum Param { algorithm, mix, decay, size, delay, low, high, seven, eight, nine, ten, level, trails };
    static constexpr int kRow = 40;
    using ReverbBlock::ReverbBlock;

protected:
    void build() override
    {
        large_.prepare (fs_, { 37.3, 53.9, 71.1, 88.3, 43.1, 61.7, 79.3, 94.7, 40.1, 57.3, 75.7, 91.1, 47.9, 66.3, 83.9, 97.9 }, { 7.9, 11.3, 15.7, 9.1, 13.3, 17.9, 8.3, 12.1, 16.7, 9.7, 14.3, 10.7, 18.7, 12.9, 7.3, 15.1 }, 3.2, 0x243F6A88u);
        small_.prepare (fs_, { 31.9, 41.3, 47.7, 58.1, 36.7, 44.9, 52.3, 63.1 }, { 6.7, 9.3, 12.7, 10.1, 7.7, 11.9, 8.9, 14.1 }, 2.6, 0x85A308D3u);
        for (int c = 0; c < 2; ++c) { soft_[c].prepare (fs_, c == 0 ? std::array<double, 4> { 3.1, 5.9, 9.7, 14.9 } : std::array<double, 4> { 3.5, 5.3, 10.9, 13.7 }); front_[c].prepare (2.1 * fs_); echo_[c].prepare (2.1 * fs_); voice_[c].prepare (0.030 * fs_); for (int k = 0; k < 3; ++k) coil_[c][k].prepare (fs_, 3600.0 + 900.0 * k + 300.0 * c, 34 + 8 * k, 0.58 + 0.03 * k); }
        lift_.prepare (fs_, 24.0, 0x0B00B1E5u, 88.0); fuzz_[0].prepare (fs_); fuzz_[1].prepare (fs_); lfo_.prepare (fs_); lfo2_.prepare (fs_); change_.prepare (fs_); rising_.prepare (fs_, 30.0); far_.prepare (fs_, 30.0); ear_.prepare (fs_, 1.0, 60.0); shelf_.prepare (fs_, 350.0, 700.0, 2000.0); for (auto* g : { &gap_, &wait_, &dual_ }) g->prepare (fs_, 70.0);
    }
    void clear() noexcept override
    {
        large_.clear(); small_.clear(); lift_.clear(); behind_.clear(); for (int c = 0; c < 2; ++c) { soft_[c].clear(); front_[c].clear(); echo_[c].clear(); voice_[c].clear(); for (auto& k : coil_[c]) k.clear(); metal_[(size_t) c].reset(); metal_[(size_t) c].set (fs_, 3100.0, 7.0); fuzz_[(size_t) c].clear(); dull_[c] = 0.0f; back_[c] = 0.0f; at_[c] = 0.008 * fs_; tone_[c].reset(); } shelf_.clear(); lfo_.reset(); lfo2_.reset(); ear_.clear(); gain_ = 1.0f; hold_ = next_ = 0.0;
    }
    double d (int i) const noexcept { return 0.01 * value (i); }
    double centre (int i) const noexcept { return 0.02 * value (i) - 1.0; }                                        // -1 .. 1, nothing in the middle
    double seconds() const noexcept { const double x = d (decay); switch (change_.program()) { case room: return 0.2 * std::pow (25.0, x); case spring: return 0.5 * std::pow (12.0, x); case blackhole: return 1.2 * std::pow (55.0, x); case dyna: return 0.2 * std::pow (60.0, x); default: return 0.4 * std::pow (75.0, x); } }
    void settings (bool now) noexcept override { change_.ask (choice (algorithm), now); reverb::ReverbBlock::mix (value (mix), dsp::dbToGain (value (level))); aim (now); }
    void aim (bool now) noexcept
    {
        const int m = change_.program(); const double t = seconds(), s = 0.30 * std::pow (8.0, d (size)), a = d (seven), b = d (eight), c = d (nine), e = d (ten); double lo = 1.1, hi = 0.42, loHz = 300.0, hiHz = 3600.0, sway = 0.12, pace = 0.9, lowDb = 15.0 * centre (low), highDb = 15.0 * centre (high), midDb = 0.0, lowAt = 350.0, highAt = 2000.0; float g = 0.60f; feed_ = 0.0f; stay_ = 1.0f; soften_ = 0.6f; double small = 0.0, smallT = t, smallSize = s; mixB_ = 0.0f;
        if (now) { const double f = d (nine); now_ = shapeNow(); turned_ = 1.0; kind_ = f < 0.334 ? 0 : f < 0.667 ? 1 : 2; deep_ = 3.0 * (f - kind_ / 3.0); }
        double wait = 0.5 * d (delay) * d (delay) * fs_ * (m == reverse || m == modecho || m == shimmer ? 0.0 : 1.0);
        switch (m)
        {
            case hall:      lowAt = 300.0; highAt = 1500.0; lo = 0.35 * std::pow (6.0, a); hi = 0.10 * std::pow (8.0, b); sway = 0.10 + 0.9 * c * c; midDb = 15.0 * centre (ten); break;
            case room:      soften_ = (float) (0.15 + 0.6 * b); g = (float) (0.30 + 0.38 * b); sway = 0.05 + 0.6 * c * c; highAt = 1000.0 * std::pow (9.0, e); hi = 0.5; break;
            case plate:     lowDb = highDb = 0.0; lo = 0.30 + 1.2 * d (low); hi = 0.08 + 0.8 * d (high); hiHz = 5200.0; wait += 0.045 * a * fs_; soften_ = (float) (0.3 + 0.42 * b); g = 0.68f; sway = 0.06 + 0.6 * c * c; break;
            case spring:    lowDb = highDb = 0.0; lo = 0.4 + d (low); hi = 0.10 + 0.6 * d (high); hiHz = 2600.0; sway = 0.05 + 0.7 * c * c; g = 0.45f; wait = 0.0; break;
            case dual:      lowDb = highDb = 0.0; small = 1.0; smallT = 0.4 * std::pow (75.0, a); smallSize = 0.8 * s; mixB_ = (float) c; break;
            case reverse:   small = 1.0; smallT = 0.5 + 6.0 * d (size); smallSize = 0.7 + 1.3 * d (size); soften_ = (float) (0.72 * b); lowAt = 900.0 * std::pow (0.16, e); highAt = 900.0 * std::pow (6.0, e); break;
            case blackhole: lo = 1.3; hi = 0.5; sway = 0.1 + 1.4 * a * a; pace = 2.4 * std::pow (0.05, b); g = 0.70f; soften_ = 0.7f; feed_ = (float) (0.72 * c); break;
            case mangled:   sway = 0.1 + 2.6 * c * c; pace = 0.35; midDb = 15.0 * centre (ten); break;
            case tremolo:   highAt = 1000.0 * std::pow (9.0, e); break;
            case shimmer:   lowDb = highDb = 0.0; lo = 0.35 + 1.0 * d (low); hi = 0.10 + 0.75 * d (high); stay_ = (float) (1.0 - 0.33 * std::min (1.0, c)); break;
            default: break;
        }
        const double tank = m == shimmer ? t * (0.4 + 0.6 * e) : t; large_.set (m == dyna || m == mangled ? 0.7 * s : m == blackhole ? 1.25 * s : m == plate ? 0.6 * s : s, tank, loHz, lo, hiHz, hi, g, sway, pace, now); small_.set (smallSize, smallT, 280.0, 1.05, 4600.0, 0.5, 0.62f, 0.15, 0.7, now);
        useSmall_ = small > 0.0; wait_.set (wait + 2.0); gap_.set (std::clamp (2.0 * d (delay) * fs_, 24.0, 2.0 * fs_)); dual_.set (0.5 * b * b * fs_ + 2.0); if (now) { wait_.snap(); gap_.snap(); dual_.snap(); }
        shelf_.corners (lowAt, highAt); shelf_.set (lowDb, midDb, highDb, m == blackhole ? 1.6 * e * e : 0.0, now); for (int q = 0; q < 2; ++q) tone_[q].set (fs_, m == modecho ? 700.0 * std::pow (24.0, e) : m == dual ? 900.0 * std::pow (16.0, d (q == 0 ? low : high)) : 700.0 * std::pow (22.0, e));
        lift_.set (std::round (0.24 * value (seven)), std::round (0.24 * value (eight)), now); octave_ = (float) (0.75 * c * std::min (0.92, toGain (large_.pass(), tank)));
        for (auto& f : fuzz_) f.set (4.0 + 34.0 * a, a > 0.5 ? 0.30 : 0.02, now);
        lfo_.rate (m == spring ? 0.5 * std::pow (24.0, b) : m == modecho ? 0.05 * std::pow (100.0, b) : m == tremolo ? 0.2 * std::pow (60.0, b) : 0.4); lfo2_.rate (0.31);
        // The rising row of the reverse: up to two seconds, forty places.
        if (m == reverse) { double power = 0.0; const double span = (0.12 + 1.8 * d (decay)) * fs_; far_.set ((int) span, now); for (int k = 0; k < kRow; ++k) { const double x = (k + 0.6) / kRow, h = std::pow (x, 2.2); power += h * h; for (int q = 0; q < 2; ++q) { rising_.next.at[q][k] = std::clamp ((int) ((x + 0.011 * std::sin (7.9 * k + 2.0 * q)) * span) + 1, 1, front_[q].room()); rising_.next.tall[q][k] = (float) (h * (std::sin (5.7 * k + 1.1 * q) > 0.0 ? 1.0 : -1.0)); } } for (auto& q : rising_.next.tall) for (float& h : q) h *= (float) (1.0 / std::sqrt (power)); rising_.go (now); }
        threshold_ = -62.0 + 50.0 * c; ratio_ = a < 0.25 ? 6.0 - 20.0 * a : a < 0.75 ? 1.0 - 2.0 * (a - 0.25) : -1.6 * (a - 0.75); up_ = 1.0 - std::exp (-1000.0 * kGrid / ((0.5 + 200.0 * d (delay) * d (delay)) * fs_)); down_ = 1.0 - std::exp (-1000.0 * kGrid / ((20.0 + 1500.0 * b * b) * fs_));
        const double lasts = m == reverse ? 2.2 + smallT : m == dual ? std::max (t, smallT) : m == modecho ? t + 2.0 * d (delay) * (1.0 + 6.9 / std::max (0.06, -std::log (std::max (0.01, 0.95 * a)))) : t * (m == shimmer ? 1.6 : m == blackhole ? 1.0 + 2.0 * c : 1.0);
        constexpr double even[12] { 5.5, -6.5, 4.5, -7.5, 3.5, -8.5, 1.0, 0.0, -5.5, 5.5, 4.5, 2.0 }; trim (dsp::dbToGain (even[m]) * (m == reverse ? 1.35 : 1.95 * evened (large_.pass(), tank) * (m == mangled ? 0.8 : m == blackhole ? 0.9 : 1.0))); evenB_ = (float) (evened (small_.pass(), smallT) / std::max (0.05, evened (large_.pass(), tank))); reverb::ReverbBlock::trails (isOn (trails), 1.15 * lasts);
        for (int q = 0; q < kBands; ++q) show (q, m == reverse ? small_.decay (kBandHz[q]) : large_.decay (kBandHz[q]));
    }
    // One dial goes through seven shapes: the next one comes up beside the last.
    double wave (double p) const noexcept { p -= std::floor (p); const double y = shape (now_, p); return turned_ >= 1.0 ? y : dsp::lerp (shape (then_, p), y, turned_); }
    int shapeNow() const noexcept { return (int) std::min (6.0, 7.0 * d (seven)); }
    double shape (int kind, double p) const noexcept
    {
        switch (kind) { case 0: return 0.5 - 0.5 * std::cos (2.0 * kPi * p); case 1: return p < 0.5 ? 2.0 * p : 2.0 - 2.0 * p; case 2: return std::pow (0.5 + 0.5 * std::cos (2.0 * kPi * p), 4.0); case 3: return p; case 4: return 1.0 / (1.0 + std::exp (14.0 * std::cos (2.0 * kPi * p))); case 5: return hold_; default: return 0.5 + 0.5 * std::sin (2.0 * kPi * p + 2.1 * std::sin (2.0 * kPi * 0.618 * p)); }
    }
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); clear(); aim (true); }
        large_.tick(); shelf_.tick(); if (useSmall_) small_.tick(); const double was = lfo_.phase(); lfo_.tick(); lfo2_.tick(); if (lfo_.phase() < was) next_ = noise_.next() * 0.5 + 0.5; hold_ += 0.12 * (next_ - hold_); lift_.tick(); for (auto& f : fuzz_) f.tick(); for (auto* g : { &gap_, &wait_, &dual_ }) g->tick();
        if (change_.program() == dyna)
        {
            // One knob from a gate over an expander, a compressor and a limiter to a gain that turns over: what is loud gets soft.
            const double over = ear_.db() - threshold_, g = ratio_ > 1.0 ? (over < 0.0 ? over * (ratio_ - 1.0) : 0.0) : (over > 0.0 ? over * (ratio_ - 1.0) : 0.0); want_ = dsp::dbToGain (std::clamp (g, -70.0, 12.0)); level_ += (want_ > level_ ? up_ : down_) * (want_ - level_);
        }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int m = change_.program(); const double c = d (nine); float upL[kGrid], upR[kGrid]; behind_.read (upL, upR, n); if (m == dyna) { const double mixS = d (ten); if (mixS < 0.5) ear_.listen (l, r, n); }
        for (int i = 0; i < n; ++i)
        {
            front_[0].write (l[i]); front_[1].write (r[i]); const double wait = wait_.next(), gap = gap_.next(), second = dual_.next(); float in[2] { front_[0].read (std::clamp (wait, 2.0, (double) front_[0].room() - 2.0)), front_[1].read (std::clamp (wait, 2.0, (double) front_[0].room() - 2.0)) }, x = 0.0f, y = 0.0f;
            if (m == spring)
            {
                // The tremolo of an old amplifier in front of up to three coils.
                const float trem = (float) (1.0 - d (seven) * (0.5 - 0.5 * lfo_.at())); const double springs = 1.0 + 2.0 * d (delay); for (int q = 0; q < 2; ++q) { float s = 0.0f; for (int k = 0; k < 3; ++k) { const float w = (float) std::clamp (springs - k, 0.0, 1.0); if (w > 0.0f) s += w * coil_[q][k].run (trem * in[q]); } in[q] = 0.8f * s; }
                large_.process (in[0], in[1], 1.0f, x, y); x += 0.5f * in[0]; y += 0.5f * in[1]; const float ring = (float) (2.6 * d (ten)); for (int q = 0; q < 2; ++q) { float& v = q == 0 ? x : y; v += ring * (float) metal_[q].process (v).band; }
            }
            else if (m == reverse)
            {
                rising_.tick(); far_.tick(); float a[2] {}; for (int q = 0; q < 2; ++q) { a[q] = rising_.read (q, front_[q]); a[q] = soft_[q].process (a[q], soften_); }
                const float round = (float) (0.80 * d (delay)); for (int q = 0; q < 2; ++q) { echo_[q].write (a[q] + round * far_.read (echo_[q])); a[q] = echo_[q].at (1); }
                float p, q2; small_.process (0.8f * a[0], 0.8f * a[1], 1.0f, p, q2); const float more = (float) (1.3 * d (size)), late = (float) d (seven); x = a[0] + more * p + late * far_.read (front_[0]); y = a[1] + more * q2 + late * far_.read (front_[1]);
                const double wide = 0.004 * d (nine) * d (nine) * fs_; for (int q = 0; q < 2; ++q) { float& v = q == 0 ? x : y; voice_[q].write (v); if (wide > 1.0) v = 0.7f * (v + voice_[q].read (4.0 + wide * (1.0 + lfo2_.at (0.5 * q)))); }
            }
            else
            {
                for (int q = 0; q < 2; ++q) { in[q] = soft_[q].process (in[q] + feed_ * back_[q], soften_); if (m == shimmer) in[q] += octave_ * (q == 0 ? upL[i] : upR[i]); }
                large_.process (in[0], in[1], stay_, x, y);
                if (m == room) { const float early = (float) std::min (1.0, 2.0 * d (seven)), first = (float) std::min (1.0, 2.0 - 2.0 * d (seven)); x = early * x + 0.8f * first * in[0]; y = early * y + 0.8f * first * in[1]; }
                if (m == dual)
                {
                    float p, q2; const double w = std::clamp (second, 2.0, (double) front_[0].room() - 2.0); small_.process (front_[0].read (w), front_[1].read (w), 1.0f, p, q2); x = (float) tone_[0].low (x); y = (float) tone_[0].low (y); p = evenB_ * (float) tone_[1].low (p); q2 = evenB_ * (float) tone_[1].low (q2); const float u = std::min (1.0f, 2.0f - 2.0f * mixB_), v = std::min (1.0f, 2.0f * mixB_); x = u * x + v * p; y = u * y + v * q2;
                }
                if (m == modecho)
                {
                    // Reverb into a moving echo: swept room, flanger or chorus by where the dial stands.
                    const double f = d (nine); const int wants = f < 0.334 ? 0 : f < 0.667 ? 1 : 2, kind = kind_;
                    const double depth = deep_, base = kind == 0 ? 0.010 : kind == 1 ? 0.0012 : 0.014, range = kind == 0 ? 0.008 : kind == 1 ? 0.0011 : 0.0045; const float again = (float) (0.95 * d (seven));
                    // Another kind of movement begins where the last one has ended.
                    const double goal = wants == kind_ ? 3.0 * (f - wants / 3.0) : 0.0, by = 1.0 / (0.012 * fs_); deep_ += std::clamp (goal - deep_, -by, by); if (wants != kind_ && deep_ <= 0.0) { kind_ = wants; for (double& at : at_) at = fs_ * (wants == 0 ? 0.010 : wants == 1 ? 0.0012 : 0.014); }
                    for (int q = 0; q < 2; ++q) { float& v = q == 0 ? x : y; const float e = echo_[q].read (std::clamp (gap, 4.0, (double) echo_[q].room() - 3.0)); dull_[q] = (float) tone_[q].low (e); echo_[q].write (v + again * dull_[q]); v += 0.85f * dull_[q]; voice_[q].write (v); at_[q] += 0.01 * (fs_ * (base + range * depth * lfo_.at (0.25 * q)) - at_[q]); v = 0.75f * (v + (float) depth * voice_[q].read (std::max (3.0, at_[q]))); }
                }
            }
            back_[0] = 0.9f * std::clamp (x, -2.0f, 2.0f); back_[1] = 0.9f * std::clamp (y, -2.0f, 2.0f);
            shelf_.process (x, y); if (m == plate) { x = (float) tone_[0].low (x); y = (float) tone_[1].low (y); }
            if (m == mangled) { const float out = (float) (0.15 + 0.55 * d (eight)); x = out * fuzz_[0].process (1.4f * x); y = out * fuzz_[1].process (1.4f * y); }
            if (m == tremolo) { if (turned_ < 1.0) turned_ = std::min (1.0, turned_ + 1.0 / (0.02 * fs_)); else if (const int kind = shapeNow(); kind != now_) { then_ = now_; now_ = kind; turned_ = 0.0; } const double depth = std::abs (2.0 * c - 1.0) , other = c > 0.5 ? 0.25 : 0.0; x *= (float) (1.0 - depth * (1.0 - wave (lfo_.phase()))); y *= (float) (1.0 - depth * (1.0 - wave (lfo_.phase() + other))); }
            if (m == dyna) { gain_ += 0.05f * ((float) level_ - gain_); x *= gain_; y *= gain_; }
            outL[i] = x; outR[i] = y;
        }
        if (m == dyna && d (ten) >= 0.5) ear_.listen (outL, outR, n);
        if (m == shimmer) { float a[kGrid], b[kGrid]; for (int i = 0; i < n; ++i) { a[i] = outL[i]; b[i] = outR[i]; } lift_.process (a, b, n); behind_.write (a, b, n); } else { const float none[kGrid] {}; behind_.write (none, none, n); }
        change_.process (outL, outR, n);
    }

private:
    SpaceTank<16> large_;
    SpaceTank<8> small_;
    Chain<4> soft_[2];
    Line front_[2], echo_[2], voice_[2];
    boutique::Chirp coil_[2][3];
    boutique::Shifter lift_;
    boutique::Behind behind_;
    std::array<boutique::Fuzz, 2> fuzz_;
    boutique::Ear ear_;
    Shares shelf_;
    std::array<dsp::Svf, 2> metal_;
    dsp::OnePole tone_[2];
    dsp::Noise noise_;
    Turn lfo_, lfo2_;
    Glide gap_, wait_, dual_;
    Change change_;
    Places<kRow> rising_;
    Hop far_;
    float dull_[2] {}, back_[2] {}, feed_ = 0.0f, stay_ = 1.0f, soften_ = 0.6f, mixB_ = 0.0f, octave_ = 0.0f, evenB_ = 1.0f, gain_ = 1.0f;
    int now_ = 0, then_ = 0, kind_ = 0; double turned_ = 1.0, deep_ = 0.0;
    double at_[2] {}, hold_ = 0.0, next_ = 0.0, threshold_ = -40.0, ratio_ = 1.0, up_ = 1.0, down_ = 0.1, want_ = 1.0, level_ = 1.0; bool useSmall_ = false;
};
} // namespace

void addDozenSpaces (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.dozen-spaces"; i.name = "Dozen Spaces";
    i.reference = "Eventide Space";
    i.note = "All twelve algorithms with ten dials in the order of the guide. Dials 7 to 10: Hall: low and high decay, modulation, middle. Room: early to late, diffusion, modulation, corner. Plate: distance, diffusion, modulation, tone. Spring: tremolo, its rate, modulation, resonance. DualVerb: decay and pre-delay of B, A to B, none. "
             "Reverse: dry sound at the end, diffusion, detuning, contour. ModEchoVerb: echo feedback, rate, kind and depth, echo tone. Blackhole: modulation, rate, feedback, resonance. MangledVerb: drive, output, wobble, middle. TremoloVerb: shape, speed, depth mono or stereo, corner. DynaVerb: ratio, release, threshold, source. Shimmer: both pitches, amount, middle decay. All sound is our own.";
    i.params = {
        choices ("algorithm", "Algorithm", { "Hall", "Room", "Plate", "Spring", "DualVerb", "Reverse", "ModEchoVerb", "Blackhole", "MangledVerb", "TremoloVerb", "DynaVerb", "Shimmer" }, blackhole), icon::percent ("mix", "Mix", 31.0f), icon::percent ("decay", "Decay", 42.0f), icon::percent ("size", "Size", 58.0f), icon::percent ("delay", "Delay", 12.0f), icon::percent ("low", "Low", 48.0f), icon::percent ("high", "High", 40.0f),
        icon::percent ("seven", "Dial 7", 35.0f), icon::percent ("eight", "Dial 8", 40.0f), icon::percent ("nine", "Dial 9", 30.0f), icon::percent ("ten", "Dial 10", 40.0f), icon::outLevel(), icon::tailSwitch(),
    };
    addBlock<DozenSpaces> (r, i);
}
} // namespace mr::reverb
