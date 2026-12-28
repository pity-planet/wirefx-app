// Clear Evening: three rooms times three weathers. One tank of twelve lines whose shape follows the room: short and
// crowded for the plate, with reflections in front for the room, behind two coils for the spring. Shimmer lifts
// a part of what goes round by an octave, in the spring and the room by a fifth more on top, so it climbs with every turn.
//   in > pre-delay > (reflections | coils) > diffusion > 12 x [ line, losses, two all-passes ] > reflection between groups of three
//      > back, a third of it through the octave voices with Shimmer
#include "BoutiqueParts.h"
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

class ClearEvening : public ReverbBlock
{
public:
    enum Param { decay, mix, predelay, lowdamp, highdamp, type, mode, level, trails };
    enum Type { plate, room, spring };
    enum Mode { norm, mod, shimmer };
    static constexpr int N = 12, kEarly = 14;
    using ReverbBlock::ReverbBlock;

protected:
    static constexpr double kLine[N] { 37.3, 43.9, 51.1, 58.3, 40.1, 47.7, 54.7, 62.9, 38.9, 45.3, 49.3, 60.7 }, kOne[N] { 6.1, 8.9, 7.3, 11.3, 9.7, 5.9, 10.3, 8.3, 11.9, 7.9, 6.7, 9.1 }, kTwo[N] { 17.9, 13.7, 21.1, 15.7, 19.7, 14.9, 18.7, 22.3, 16.3, 20.3, 12.9, 17.3 };
    struct Kind { double size, build, high, sway; }; static constexpr Kind kKinds[3] { { 0.66, 0.68, 0.95, 0.10 }, { 1.05, 0.58, 0.80, 0.16 }, { 0.60, 0.50, 0.55, 0.08 } };
    void build() override
    {
        line_.prepare (0.001 * 63.0 * 1.1 * fs_ + 0.004 * fs_); one_.line.prepare (0.001 * 12.0 * 1.1 * fs_ + 8.0); two_.line.prepare (0.001 * 22.5 * 1.1 * fs_ + 0.004 * fs_); for (int c = 0; c < 2; ++c) { soft_[c].prepare (fs_, c == 0 ? std::array<double, 4> { 2.1, 3.7, 6.7, 9.7 } : std::array<double, 4> { 2.5, 3.3, 7.3, 8.9 }); front_[c].prepare (0.42 * fs_); coil_[c].prepare (fs_, 4600.0 + 400.0 * c, 44 + 8 * c, 0.64); }
        for (int k = 0; k < 6; ++k) turn_[k].prepare (fs_); drift_.prepare (fs_, 0x5BE0CD19u); drift_.pace (1.1); change_.prepare (fs_); wait_.prepare (fs_, 22.0); lift_.prepare (fs_, 19.0, 0x1234567u, 92.0); shimmerOn_.prepare (fs_, 60.0); for (auto& e : edge_) e.lowpass (fs_, 5000.0, 0.65); for (auto& t : top_) t.set (fs_, 5200.0); for (auto& t : low_) t.set (fs_, 260.0);
    }
    void clear() noexcept override { line_.clear(); one_.clear(); two_.clear(); loss_.clear(); for (int c = 0; c < 2; ++c) { soft_[c].clear(); front_[c].clear(); coil_[c].clear(); edge_[(size_t) c].reset(); top_[c].reset(); low_[c].reset(); up_[c] = 0.0f; } for (auto& t : turn_) t.reset(); drift_.reset(); lift_.clear(); behind_.clear(); }
    double seconds() const noexcept { constexpr double least[3] { 0.6, 0.35, 0.9 }, most[3] { 14.0, 25.0, 9.0 }; const int k = kindNow(); return least[k] * std::pow (most[k] / least[k], 0.1 * value (decay)); }
    int kindNow() const noexcept { return change_.program(); }
    void settings (bool now) noexcept override { change_.ask (choice (type), now); reverb::ReverbBlock::mix (value (mix), dsp::dbToGain (value (level))); aim (now); }
    void aim (bool now) noexcept
    {
        const int k = kindNow(), m = choice (mode); const Kind& q = kKinds[k]; const double t = seconds(); double mean = 0.0;
        // Both damping knobs open towards the right, like the tone controls they are on the pedal.
        const double hi = std::clamp (q.high * std::pow (0.09, 1.0 - 0.1 * value (highdamp)), 0.06, 0.95), lo = 0.30 * std::pow (4.4, 0.1 * value (lowdamp)); loss_.corners (fs_, 260.0, 3000.0 + 350.0 * value (highdamp));
        for (int i = 0; i < N; ++i) { const int a = prime (0.001 * kLine[i] * q.size * fs_), b = prime (0.001 * kOne[i] * q.size * fs_), c = prime (0.001 * kTwo[i] * q.size * fs_); line_.length (i, a); one_.line.length (i, b); two_.line.length (i, c); const double sum = a + b + c; mean += sum / N; loss_.set (i, sum, t, lo, hi); }
        if (now) { line_.jump(); one_.line.jump(); two_.line.jump(); loss_.jump(); }
        build_ = (float) q.build; wait_.set (1 + (int) (0.001 * value (predelay) * fs_), now); reach_ = 0.001 * q.sway * fs_; wide_ = m == mod ? 0.0014 * fs_ : 0.0; for (int j = 0; j < 6; ++j) turn_[j].rate (0.52 * (1.0 + 0.19 * j));
        shimmerOn_.set (m == shimmer ? 1.0 : 0.0); if (now) shimmerOn_.snap(); lift_.set (12.0, k == plate ? 12.0 : 19.0, now); octave_ = (float) (std::min (0.86, toGain (mean / fs_, t)) * 0.58);
        // The reflections of the old program keep their places until it is silent; with Decay they move by a cross-fade.
        if (now || ! change_.going())
        {
            double power = 0.0; const double span = 0.020 + 0.0060 * value (decay); for (int e = 0; e < kEarly; ++e) { const double x = (e + 0.6) / kEarly, h = std::exp (-1.7 * x); power += h * h; for (int c = 0; c < 2; ++c) { next_[c][e] = (int) (span * std::pow (x, 1.25) * (1.0 + 0.07 * std::sin (5.0 * e + 2.4 * c)) * fs_); tall_[c][e] = (float) (h * (std::sin (8.7 * e + 1.7 * c) > -0.1 ? 1.0 : -1.0)); } } for (auto& c : tall_) for (float& h : c) h *= (float) (1.0 / std::sqrt (power));
        }
        if (now) { std::copy (&next_[0][0], &next_[0][0] + 2 * kEarly, &place_[0][0]); moved_ = 1.0f; }
        trim (2.35 * evened (mean / fs_, t) * (m == shimmer ? 0.86 : 1.0)); reverb::ReverbBlock::trails (isOn (trails), (m == shimmer ? 1.8 : 1.1) * t); for (int b = 0; b < kBands; ++b) show (b, loss_.decay (0, line_.goal (0) + one_.line.goal (0) + two_.line.goal (0), kBandHz[b]));
    }
    void tick() noexcept override
    {
        if (change_.tick()) { line_.clear(); one_.clear(); two_.clear(); loss_.clear(); behind_.clear(); aim (true); }
        if (moved_ >= 1.0f && ! std::equal (&next_[0][0], &next_[0][0] + 2 * kEarly, &place_[0][0])) { std::copy (&place_[0][0], &place_[0][0] + 2 * kEarly, &from_[0][0]); std::copy (&next_[0][0], &next_[0][0] + 2 * kEarly, &place_[0][0]); moved_ = 0.0f; }
        loss_.tick(); drift_.tick(); shimmerOn_.tick(); lift_.tick(); for (auto& t : turn_) t.tick();
        for (int i = 0; i < N; ++i) { line_.sway (i, reach_ * drift_.at (i)); two_.line.sway (i, wide_ > 0.0 ? wide_ * turn_[i % 6].at (i < 6 ? 0.0 : 0.5) : 0.0); } line_.tick(); one_.line.tick(); two_.line.tick();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int k = kindNow(); const bool lifts = ! (shimmerOn_.resting() && shimmerOn_.end() == 0.0f); float a[kGrid], b[kGrid]; float upL[kGrid], upR[kGrid]; behind_.read (upL, upR, n);
        for (int i = 0; i < n; ++i)
        {
            front_[0].write (l[i]); front_[1].write (r[i]); wait_.tick(); if (moved_ < 1.0f) moved_ = std::min (1.0f, moved_ + (float) (1.0 / (0.015 * fs_))); const float enter = change_.enter(); float in[2], first[2] {};
            for (int c = 0; c < 2; ++c)
            {
                in[c] = wait_.read (front_[c]);
                if (k == room) { for (int e = 0; e < kEarly; ++e) { const auto at = [&] (int place) { return wait_.read (front_[c], place); }; first[c] += tall_[c][e] * (moved_ >= 1.0f ? at (place_[c][e]) : (1.0f - moved_) * at (from_[c][e]) + moved_ * at (place_[c][e])); } in[c] = 0.55f * in[c] + 0.45f * first[c]; }
                if (k == spring) { in[c] = first[c] = coil_[c].run ((float) edge_[(size_t) c].process (in[c])); }
                in[c] = soft_[c].process (in[c], build_);
            }
            alignas (32) float v[N + 4] {}; line_.read (v); loss_.process (v); one_.process (v, 0.5f); two_.process (v, build_);
            const float p = 0.36f * (v[0] - v[3] + v[5] - v[6] + v[8] - v[11]), q = 0.36f * (v[1] - v[2] + v[4] - v[7] + v[9] - v[10]); outL[i] = p + (k == plate ? 0.10f * in[0] : 0.30f * first[0]); outR[i] = q + (k == plate ? 0.10f * in[1] : 0.30f * first[1]);
            const float on = shimmerOn_.next(), stay = 1.0f - 0.42f * on;
            if (lifts) { a[i] = (float) low_[0].high (p); b[i] = (float) low_[1].high (q); }
            // Four threes: each is turned within itself, then the groups are reflected in each other.
            for (int g = 0; g < N; g += 3) { const float s = 0.6666667f * (v[g] + v[g + 1] + v[g + 2]), f = v[g]; v[g] = v[g + 1] - s; v[g + 1] = v[g + 2] - s; v[g + 2] = f - s; }
            for (int j = 0; j < 3; ++j) { const float s = 0.5f * (v[j] + v[3 + j] + v[6 + j] + v[9 + j]); for (int g = 0; g < N; g += 3) v[g + j] -= s; }
            // What was lifted a moment ago comes back between the lines.
            const float up[2] { on * octave_ * upL[i], on * octave_ * upR[i] };
            for (int j = 0; j < N; ++j) v[j] = stay * v[j] + (j & 2 ? -0.42f : 0.42f) * enter * in[j & 1] + (j & 4 ? -0.62f : 0.62f) * up[j & 1];
            line_.write (v);
        }
        if (lifts) { lift_.process (a, b, n); for (int i = 0; i < n; ++i) { a[i] = (float) top_[0].low (a[i]); b[i] = (float) top_[1].low (b[i]); } } else for (int i = 0; i < n; ++i) a[i] = b[i] = 0.0f;
        behind_.write (a, b, n);
        change_.process (outL, outR, n);
    }

private:
    Bank<N> line_;
    Passes<N> one_, two_;
    Losses<N> loss_;
    Chain<4> soft_[2];
    Line front_[2];
    boutique::Chirp coil_[2];
    boutique::Shifter lift_;
    Turn turn_[6];
    Drift<N> drift_;
    Glide shimmerOn_;
    Change change_;
    std::array<dsp::Biquad, 2> edge_;
    dsp::OnePole top_[2], low_[2];
    boutique::Behind behind_;
    int place_[2][kEarly] {}, from_[2][kEarly] {}, next_[2][kEarly] {}; Hop wait_; float moved_ = 1.0f; float tall_[2][kEarly] {}, up_[2] {}, build_ = 0.6f, octave_ = 0.0f; double reach_ = 0.0, wide_ = 0.0;
};
} // namespace

void addClearEvening (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.clear-evening"; i.name = "Clear Evening";
    i.reference = "Strymon blueSky";
    i.note = "Plate, Room and Spring, each plain, moved or with a shimmer inside the tank: an octave for the plate, an octave and a fifth for room and spring, as the manual says. Decay, mix, pre-delay and both damping knobs that open to the right. Tank, times and depths are our own. Level and Trails are added.";
    i.params = {
        icon::knob ("decay", "Decay", 4.4f), icon::percent ("mix", "Mix", 32.0f), linear ("predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 400.0f, 12.0f), icon::knob ("lowdamp", "Low Damp", 6.0f), icon::knob ("highdamp", "High Damp", 6.5f),
        choices ("type", "Type", { "Plate", "Room", "Spring" }, 0), choices ("mode", "Mode", { "Norm", "Mod", "Shimmer" }, 1), icon::outLevel(), icon::tailSwitch(),
    };
    addBlock<ClearEvening> (r, i);
}
} // namespace mr::reverb
