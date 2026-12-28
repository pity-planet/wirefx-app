// Preset Ninety: the half-price rack of 1985. Its reverbs are a bank of combs side by side, the oldest plan there is, but
// sixteen of them and long, so that no two agree on a note; behind them three all-passes for each side, in front of
// them twenty early reflections in one of four patterns. The gate and the backward burst are made of the same parts.
//   in > slow clock (31.25 kHz) > high-pass, low-pass > delay -+> 20 early reflections ---------------------------+-> (gate) > out
//                                                              +> 16 combs, each with its own losses > 3 all-passes +
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

class PresetNinety : public ReverbBlock
{
public:
    enum Param { program, time, high, delay, hpf, lpf, type, size, live, trigger, hold, release, rate, depth, mix, level, trails };
    enum Program { hall, room, vocal, plate, early1, early2, gated, backward, together, symphonic };
    static constexpr int N = 16, kEarly = 20;
    using ReverbBlock::ReverbBlock;

protected:
    static constexpr double kComb[N] { 53.3, 57.1, 61.9, 66.1, 69.7, 74.3, 78.1, 83.5, 55.3, 59.3, 63.7, 67.9, 72.1, 76.3, 80.9, 86.3 };
    struct Kind { double size, build, early, tail; };
    static constexpr Kind kKinds[10] { { 1.00, 0.62, 0.5, 1.0 }, { 0.80, 0.66, 0.9, 0.9 }, { 0.90, 0.60, 0.35, 1.0 }, { 0.72, 0.74, 0.2, 1.1 }, { 1.0, 0.0, 1.0, 0.0 }, { 1.0, 0.7, 1.0, 0.0 }, { 0.74, 0.74, 0.3, 1.0 }, { 1.0, 0.7, 1.0, 0.0 }, { 0.90, 0.66, 0.4, 1.0 }, { 1.0, 0.0, 0.0, 0.0 } };
    void build() override
    {
        clock_.prepare (fs_, 31250.0, 12000.0); const double fs = clock_.rate(); comb_.prepare (0.001 * 88.0 * fs + 8.0); front_.prepare (1.02 * fs);
        for (int c = 0; c < 2; ++c) { row_[c].prepare (fs, c == 0 ? std::array<double, 3> { 5.7, 9.1, 13.3 } : std::array<double, 3> { 6.3, 8.3, 14.7 }); blur_[c].prepare (fs, c == 0 ? std::array<double, 2> { 2.9, 4.7 } : std::array<double, 2> { 3.3, 4.1 }); }
        change_.prepare (fs_); row20_.prepare (fs, 22.0); lead_.prepare (fs, 22.0); drift_.prepare (fs_, 0x3C6EF372u); drift_.pace (1.4); for (auto& t : wave_) t.prepare (fs_); fall_ = std::exp (-1.0 / (0.012 * fs));
    }
    void clear() noexcept override
    {
        clock_.clear(); comb_.clear(); loss_.clear(); drift_.reset(); front_.clear(); for (int c = 0; c < 2; ++c) { row_[c].clear(); blur_[c].clear(); thin_[c].reset(); dull_[c].reset(); } for (auto& t : wave_) t.reset(); level_ = 0.0; gate_ = 0.0f; open_ = 0; armed_ = true; for (auto& m : voice_) m = 100.0;
    }
    void settings (bool now) noexcept override { change_.ask (choice (program), now); reverb::ReverbBlock::mix (value (mix), dsp::dbToGain (value (level))); aim (now); }
    void aim (bool now) noexcept
    {
        const int m = change_.program(); const Kind& k = kKinds[m]; const double fs = clock_.rate(), t = value (time); double mean = 0.0;
        loss_.corners (fs, 200.0, 3200.0); for (int i = 0; i < N; ++i) { const int len = prime (0.001 * kComb[i] * k.size * fs); comb_.length (i, len); mean += (double) len / N; loss_.set (i, len, t, 1.0, value (high)); } if (now) { comb_.jump(); loss_.jump(); }
        build_ = (float) k.build; early_ = (float) k.early; tail_ = (float) k.tail; for (int c = 0; c < 2; ++c) { thin_[c].set (fs, atMin (hpf) ? 8.0 : value (hpf)); dull_[c].set (fs, atMax (lpf) ? 0.42 * fs : value (lpf)); }
        // Twenty reflections. The room size spreads them, liveness is how slowly they get weaker.
        const int kind = m == backward ? 3 : choice (type); const double lead = 0.001 * std::min (value (delay), m == early1 || m == early2 ? 400.0 : 50.0) * fs, span = (m >= early1 && m <= early2) || m == backward ? 0.032 * value (size) : 0.055 * k.size, dead = 10.0 - value (live); double power = 0.0; const int used = m == early1 ? 11 : kEarly;
        for (int e = 0; e < kEarly; ++e)
        {
            const double x = (e + 1.0) / used; double at = x, h = std::exp (-x * (0.6 + 0.55 * dead));
            if (kind == 0) at = std::pow (x, 1.35) * (1.0 + 0.05 * std::sin (7.7 * e)); else if (kind == 1) at = x + 0.6 / used * std::sin (12.9898 * e * e + 1.3); else if (kind == 2) at = std::pow (x, 0.75); else { at = x; h = std::pow (x, 1.0 + 0.16 * dead); }
            if (e >= used) h = 0.0;
            for (int c = 0; c < 2; ++c) { const double side = 1.0 + 0.045 * std::sin (3.1 * e + 2.6 * c); row20_.next.at[c][e] = std::clamp ((int) (lead + std::min (0.60, std::max (0.0, at * span)) * side * fs) + 1, 1, front_.room()); row20_.next.tall[c][e] = (float) (h * (std::sin (5.3 * e + 1.9 * c + 0.7) > -0.15 ? 1.0 : -1.0)); }
            power += h * h;
        }
        for (auto& c : row20_.next.tall) for (float& h : c) h *= (float) (1.0 / std::sqrt (std::max (power, 1.0e-6)));
        row20_.go (now); lead_.set (1 + (int) lead, now); limit_ = dsp::dbToGain (-60.0 + 0.5 * value (trigger)); holds_ = (int) (0.001 * value (hold) * fs); close_ = (float) std::exp (-6.9 / (0.001 * value (release) * fs)); rise_ = (float) (1.0 - std::exp (-1.0 / (0.004 * fs)));
        for (int v = 0; v < 6; ++v) wave_[v].rate (value (rate) * (1.0 + 0.13 * v)); swing_ = 0.0042 * fs * 0.01 * value (depth);
        const bool rings = m <= plate || m == gated || m == together; trim (rings ? 1.5 * std::pow (mean / fs / std::max (t, 0.1), 0.42) * 1.9 : m == symphonic ? 0.75 : 1.05); reverb::ReverbBlock::trails (isOn (trails), rings ? 1.1 * t : 1.2);
        for (int b = 0; b < kBands; ++b) show (b, rings ? loss_.decay (0, comb_.goal (0), kBandHz[b]) : span);
    }
    void tick() noexcept override { if (change_.tick()) { emptied(); clear(); aim (true); } loss_.tick(); comb_.tick(); for (auto& t : wave_) t.tick(); drift_.tick(); for (int i = 0; i < N; ++i) comb_.sway (i, 7.0 * drift_.at (i)); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int m = change_.program(); const bool gates = m == gated || m == together, comb = tail_ > 0.0f;
        clock_.process (l, r, outL, outR, n, [this, m, gates, comb] (float a, float b, float& x, float& y)
        {
            const float mono = 0.5f * (a + b), in = (float) dull_[0].low (thin_[0].high (mono)); front_.write (in); row20_.tick(); lead_.tick();
            if (m == symphonic)
            {
                // Three voices for each side on sines that drift apart: a section, not a wobble.
                const double fs = clock_.rate(); x = y = 0.0f; for (int v = 0; v < 6; ++v) { const double want = fs * (0.0090 + 0.0027 * v) + swing_ * wave_[v].at (v / 6.0); voice_[v] += 0.02 * (want - voice_[v]); (v & 1 ? y : x) += 0.58f * front_.read (std::max (4.0, voice_[v])); } return;
            }
            x = y = 0.0f; if (early_ > 0.0f) { x = row20_.read (0, front_); y = row20_.read (1, front_); if (build_ > 0.0f) { x = blur_[0].process (x, 0.55f * build_); y = blur_[1].process (y, 0.55f * build_); } }
            x *= early_; y *= early_;
            if (comb)
            {
                const float feed = lead_.read (front_); alignas (32) float v[N], w[N]; comb_.read (v); loss_.process (v); for (int k = 0; k < N; ++k) w[k] = feed + v[k]; comb_.write (w);
                float p = 0.0f, q = 0.0f; for (int k = 0; k < N; k += 4) { const float a1 = v[k] - v[k + 2], b1 = v[k + 1] - v[k + 3]; p += a1 + b1; q += a1 - b1; }         // every comb on both sides, in another order of signs
                x += 0.255f * tail_ * row_[0].process (p, build_); y += 0.255f * tail_ * row_[1].process (q, build_);
            }
            if (gates)
            {
                level_ = std::max (level_ * fall_, (double) std::abs (mono)); if (level_ < 0.5 * limit_) armed_ = true; if (armed_ && level_ > limit_) { armed_ = false; open_ = holds_; }
                if (open_ > 0) { --open_; gate_ += rise_ * (1.0f - gate_); } else gate_ = settled (gate_ * close_); x *= gate_; y *= gate_;
            }
        });
        change_.process (outL, outR, n);
    }

private:
    SlowClock clock_;
    Bank<N> comb_;
    Losses<N> loss_;
    Line front_;
    Chain<3> row_[2];
    Chain<2> blur_[2];
    dsp::OnePole thin_[2], dull_[2];
    Turn wave_[6];
    Drift<N> drift_;
    Change change_;
    Places<kEarly> row20_;
    Hop lead_;
    int open_ = 0, holds_ = 0; float build_ = 0.6f, early_ = 0.5f, tail_ = 1.0f, gate_ = 0.0f, close_ = 0.99f, rise_ = 0.01f;
    double level_ = 0.0, fall_ = 0.99, limit_ = 0.01, swing_ = 0.0, voice_[6] {}; bool armed_ = true;
};
} // namespace

void addPresetNinety (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.preset-ninety"; i.name = "Preset Ninety";
    i.reference = "Yamaha SPX90";
    i.note = "Ten of its preset programs with the parameters and ranges of the manual: reverb time to 99 s, high ratio, delay, both filters, the four types of early reflections, room size, liveness, trigger, hold and release. The clock of 31.25 kHz and its 12 kHz. "
             "The algorithms are not published: combs and patterns are our own. Its pitch, flange, freeze and pan programs are left out. Mix, Level and Trails are added.";
    i.params = {
        choices ("program", "Program", { "Rev 1 Hall", "Rev 2 Room", "Rev 3 Vocal", "Rev 4 Plate", "Early Ref 1", "Early Ref 2", "Gate Reverb", "Reverse Gate", "Reverb & Gate", "Symphonic" }, 0), logParam ("time", "Rev Time", Unit::seconds, 0.3f, 99.0f, 2.6f), linear ("high", "High", Unit::ratio, 0.1f, 1.0f, 0.6f), logParam ("delay", "Delay", Unit::milliseconds, 0.1f, 400.0f, 18.0f),
        logParam ("hpf", "HPF", Unit::hertz, 20.0f, 1000.0f, 60.0f), logParam ("lpf", "LPF", Unit::hertz, 1000.0f, 12000.0f, 8000.0f), choices ("type", "Type", { "Hall", "Random", "Plate", "Reverse" }, 0), logParam ("size", "Room Size", Unit::none, 0.1f, 20.0f, 6.0f), icon::knob ("live", "Liveness", 5.0f),
        icon::percent ("trigger", "Trigger Level", 45.0f), logParam ("hold", "Hold", Unit::milliseconds, 5.0f, 3000.0f, 260.0f), logParam ("release", "Release", Unit::milliseconds, 5.0f, 3000.0f, 60.0f), logParam ("rate", "Mod Freq", Unit::hertz, 0.1f, 20.0f, 0.6f), icon::percent ("depth", "Mod Depth", 50.0f), icon::percent ("mix", "Mix", 32.0f), icon::outLevel(), icon::tailSwitch(),
    };
    addBlock<PresetNinety> (r, i);
}
} // namespace mr::reverb
