#pragma once
// Three machines of Weather Map that are no reverbs by birth: Magneto, Nonlinear, Reflections.
#include "SkyParts.h"

namespace mr::reverb::sky
{
// Magneto. A magnetic echo with all of its heads down. Decay sets the time of the last head, Pre-Delay the feedback:
// from the last head when they stand evenly, from the last two when they do not. Every head speaks through the smear,
// and with much of it the row of echoes becomes a tail. Mod is the transport: a slow wow, a quick flutter, a loose rest.
//   in + feedback > record (bends softly) > moving medium > 3, 4 or 6 heads, left and right in turns > playback (Low End, Tone) > smear
class Magneto final : public Machine
{
public:
    void prepare (double fs) override
    {
        fs_ = fs; for (int c = 0; c < 2; ++c) { medium_[c].prepare (2.12 * fs); smear_[c].prepare (fs, c == 0 ? std::array<double, 5> { 6.1, 11.3, 17.9, 27.7, 41.3 } : std::array<double, 5> { 6.7, 10.7, 19.1, 26.3, 43.1 }); }
        for (auto& g : tall_) g.prepare (fs, 25.0); for (auto* g : { &back_, &soft_, &through_, &held_ }) g->prepare (fs, 25.0); for (auto& g : part_) g.prepare (fs, 180.0); wow_.prepare (fs); flutter_.prepare (fs); rest_.prepare (fs, 0x3A6E7011u); rest_.pace (0.35);
    }
    void clear() noexcept override { for (auto& m : medium_) m.clear(); for (auto& s : smear_) s.clear(); for (auto& f : low_) f.reset(); for (auto& f : top_) f.reset(); for (auto& f : loop_) f.reset(); wow_.reset(); flutter_.reset(); rest_.reset(); move_ = 0.0; go_ = 0.0; }
    void aim (const Dials& d, bool now) noexcept override
    {
        time_ = d.seconds; last_.set (time_ * fs_, now); const int heads = d.heads == 0 ? 3 : d.heads == 1 ? 4 : 6;
        static constexpr double loose[3][6] { { 0.29, 0.71, 1.0, 1.0, 1.0, 1.0 }, { 0.19, 0.42, 0.79, 1.0, 1.0, 1.0 }, { 0.13, 0.31, 0.43, 0.64, 0.87, 1.0 } };
        for (int h = 0; h < 6; ++h) { part_[h].set (h >= heads ? 1.0 : d.spread == 0 ? (h + 1.0) / heads : loose[d.heads][h]); tall_[h].set (h < heads ? (1.0 - 0.45 * h / (heads - 1.0)) * std::sqrt (3.0 / heads) : 0.0); }
        heads_ = heads; two_ = d.spread == 1; back_.set (d.hold ? 1.0 : 1.04 * d.pre); soft_.set (0.15 + 0.60 * d.soft); through_.set (std::min (1.0, 4.0 * d.soft)); held_.set (d.hold ? 1.0 : 0.0);
        for (int c = 0; c < 2; ++c) { low_[c].set (fs_, d.low < 0.0 ? 60.0 * std::pow (7.0, -d.low) : 60.0 * std::pow (0.35, d.low)); top_[(size_t) c].set (fs_, 1300.0 * std::pow (9.0, 0.5 + 0.5 * d.tone), 0.66); loop_[c].set (fs_, 5200.0); }
        depth_ = d.mod * d.mod; if (now) { for (auto& g : tall_) g.snap(); for (auto& g : part_) g.snap(); for (auto* g : { &back_, &soft_, &through_, &held_ }) g->snap(); }
        gain_ = d.hold ? 1.0 : std::clamp (1.04 * d.pre, 0.02, 0.999);
    }
    void tick() noexcept override
    {
        for (auto& g : tall_) g.tick(); for (auto& g : part_) g.tick(); for (auto* g : { &back_, &soft_, &through_, &held_ }) g->tick(); last_.tick(); wow_.rate (0.62); flutter_.rate (6.7); wow_.tick(); flutter_.tick(); rest_.tick();
        // How far the medium is behind or ahead of its place: in time, so the pitch bends alike at every head.
        const double to = fs_ * depth_ * (0.0026 * wow_.at() + 0.00016 * flutter_.at() + 0.0016 * rest_.at (0)); go_ = (to - move_) / kGrid;
    }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double last = last_.next(); move_ += go_; const float back = back_.next(), g = soft_.next(), w = through_.next(), held = held_.next(); float sum[2] {}, end[2] {};
            for (int h = 0; h < 6; ++h)
            {
                const float t = tall_[h].next(); const double at = std::max (4.0, part_[h].next() * last + move_ + 0.0045 * fs_ * std::min (1.0, depth_ * 4.0)); if (t <= 0.0f) continue;
                const float a = medium_[0].read (at), b = medium_[1].read (at), near = h & 1 ? 0.45f : 1.0f, far = h & 1 ? 1.0f : 0.45f; sum[0] += t * near * a; sum[1] += t * far * b;
                if (h == heads_ - 1) { end[0] += (two_ ? 0.60f : 1.0f) * a; end[1] += (two_ ? 0.60f : 1.0f) * b; } else if (two_ && h == heads_ - 2) { end[0] += 0.40f * b; end[1] += 0.40f * a; }
            }
            const float in[2] { l[i], r[i] };
            for (int c = 0; c < 2; ++c)
            {
                // Held, the loop loses nothing: the filters step aside.
                const float all = in[c] + back * end[c], less = (float) loop_[c].low (low_[c].high (all)), x = less + held * (all - less);
                // The medium takes only so much: odd harmonics that grow with the level, no edge.
                const float q = x * x; medium_[c].write (x / std::sqrt (1.0f + 0.30f * (1.0f - 0.97f * held) * q));
                const float y = (float) top_[(size_t) c].process (sum[c]).low, s = smear_[c].process (y, g); (c == 0 ? outL[i] : outR[i]) = y + w * (s - y);
            }
        }
    }
    double lasts() const noexcept override { return time_ * (1.0 + 6.9 / std::max (0.004, -std::log (gain_))) + 1.2; }
    double shown (double) const noexcept override { return gain_ >= 0.9999 ? kNever : -3.0 * time_ / std::log10 (gain_); }

private:
    Line medium_[2]; Chain<5> smear_[2]; Slide last_; Glide tall_[6], part_[6], back_, soft_, through_, held_; dsp::OnePole low_[2], loop_[2]; std::array<dsp::Svf, 2> top_; Turn wow_, flutter_; Drift<1> rest_;
    double fs_ = 48000.0, time_ = 0.5, depth_ = 0.0, move_ = 0.0, go_ = 0.0, gain_ = 0.3; int heads_ = 6; bool two_ = false;
};

// Nonlinear. A shape no room has: sixty places of a delay for each ear, as tall as the shape says, and then nothing.
// Four moving groups keep them from ringing. The sound can go round again, from the end of the burst to the beginning of the next one: as one
// place and not as sixty, whose sum has peaks that would howl long before the last round is as loud as the first. A small plain reverb may follow.
//   in + feedback (one place at Time) > delay, 4 x 15 places (Time, Shape) > a moving wait per group > 4 all-passes (Diffusion) > out, late reverb
class Nonlinear final : public Machine
{
public:
    static constexpr int kGroups = 4, kEach = 15;
    enum { swoosh, reverse, ramp, gate, gauss, bounce };
    void prepare (double fs) override
    {
        fs_ = fs; for (int c = 0; c < 2; ++c) { store_[c].prepare (2.12 * fs); smear_[c].prepare (fs, c == 0 ? std::array<double, 4> { 4.3, 7.9, 12.7, 21.1 } : std::array<double, 4> { 4.7, 7.3, 13.9, 19.7 }); for (auto& w : wait_[c]) w.prepare (0.016 * fs); }
        for (auto& p : places_) p.prepare (fs, 30.0); round_.prepare (fs, 30.0); for (auto* g : { &soft_, &back_, &late_, &body_ }) g->prepare (fs, 25.0); turn_.prepare (fs); for (int c = 0; c < 2; ++c) { long_[c].prepare (fs, c == 0 ? 71.3 + 12.0 : 78.1 + 12.0); short_[c].prepare (fs, c == 0 ? 43.7 + 6.0 : 39.1 + 6.0); first_[c].prepare (fs, 26.0); second_[c].prepare (fs, 45.0); }
    }
    void clear() noexcept override { for (int c = 0; c < 2; ++c) { store_[c].clear(); smear_[c].clear(); for (auto& w : wait_[c]) w.clear(); burst_[c] = 0.0f; low_[c].reset(); again_[c].reset(); thick_[c].reset(); top_[c].reset(); long_[c].clear(); short_[c].clear(); first_[c].clear(); second_[c].clear(); loss_[c].clear(); end_[c] = 0.0f; } turn_.reset(); }
    void aim (const Dials& d, bool now) noexcept override
    {
        time_ = d.seconds; double power = 0.0; static const auto height = [] (int shape, double x)
        {
            const double edge = std::min (1.0, (1.0 - x) * 28.0);                               // the last few places close the door
            switch (shape) { case swoosh: return edge * std::exp (5.5 * (x - 1.0)); case reverse: return edge * std::pow (x, 1.9); case ramp: return edge * x; case gate: return 1.0; case gauss: return std::exp (-std::pow ((x - 0.5) / 0.19, 2.0)); default: return 1.0 - 0.94 * std::exp (-std::pow ((x - 0.5) / 0.20, 2.0)); }
        };
        for (int g = 0; g < kGroups; ++g) for (int k = 0; k < kEach; ++k) for (int c = 0; c < 2; ++c)
        {
            const int n = k * kGroups + g; const double x = (n + 0.5 + 0.42 * std::sin (12.9898 * n + 4.1 * c)) / (kGroups * kEach), h = height (d.shape, x); power += h * h;
            places_[g].next.at[c][k] = std::clamp ((int) (x * time_ * fs_) + 1, 1, store_[c].room()); places_[g].next.tall[c][k] = (float) (std::sin (78.233 * n + 2.7 * c) > 0.0 ? h : -h);
        }
        const auto even = (float) (1.0 / std::sqrt (0.5 * power)); for (auto& p : places_) { for (auto& side : p.next.tall) for (float& h : side) h *= even; p.go (now); }
        for (int c = 0; c < 2; ++c) { round_.next.at[c][0] = std::clamp ((int) (time_ * fs_) + 1, 1, store_[c].room()); round_.next.tall[c][0] = 1.0f; again_[c].set (fs_, 9000.0); } round_.go (now);
        soft_.set (0.76 * d.soft); back_.set (d.hold ? 0.0 : 0.97 * d.pre); late_.set (d.late * d.late * 1.3); body_.set (d.low < 0.0 ? 0.0 : 0.6 * d.low); lateT_ = d.hold ? kNever : d.lateSeconds;
        for (int c = 0; c < 2; ++c) { low_[c].set (fs_, d.low < 0.0 ? 30.0 * std::pow (16.0, -d.low) : 30.0); thick_[c].set (fs_, 230.0); top_[c].set (fs_, 1700.0 * std::pow (9.0, 0.5 + 0.5 * d.tone)); loss_[c].corners (fs_, 240.0, 3300.0); loss_[c].set (0.001 * (c == 0 ? 71.3 + 43.7 + 60.0 : 78.1 + 39.1 + 60.0), lateT_, bassOf (d.low), trebleOf (d.tone, 0.2, 0.9)); }
        turn_.rate (0.06 * std::pow (90.0, d.pace)); // the dial goes up to 5.4 Hz, and quick turns go less far
        depth_ = 0.0030 * d.mod * fs_ / (1.0 + 2.2 * d.pace); if (now) { for (auto* g : { &soft_, &back_, &late_, &body_ }) g->snap(); lay (true); }
    }
    void tick() noexcept override { for (auto* g : { &soft_, &back_, &late_, &body_ }) g->tick(); turn_.tick(); lay (false); }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = soft_.next(), back = back_.next(), late = late_.next(), body = body_.next(), in[2] { l[i], r[i] }; float x[2]; for (auto& p : places_) p.tick(); round_.tick();
            const float again[2] { (float) again_[0].low (round_.read (1, store_[1])), (float) again_[1].low (round_.read (0, store_[0])) };
            for (int c = 0; c < 2; ++c) store_[c].write (full (in[c] + back * again[c]));
            for (int c = 0; c < 2; ++c)
            {
                float y = 0.0f; for (int q = 0; q < kGroups; ++q) { at_[c][q] += go_[c][q]; wait_[c][q].write (places_[(size_t) q].read (c, store_[c])); y += wait_[c][q].read (at_[c][q]); }
                y = smear_[c].process (y, g); y = (float) low_[c].high (y); burst_[c] = y; y += body * (float) thick_[c].low (y); x[c] = (float) top_[c].low (y);
            }
            // The late part: two halves, each an all-pass, a delay, another all-pass, another delay, and over to the other half.
            const float was[2] { end_[0], end_[1] };
            for (int c = 0; c < 2; ++c) { float v = 0.5f * burst_[c] + was[1 - c]; v = first_[c].pass (v, 0.62f); const float a = long_[c].read(); long_[c].push (v); v = second_[c].pass (loss_[c].run (a), -0.5f); const float b = short_[c].read(); short_[c].push (full (v)); end_[c] = b; x[c] += late * (0.8f * a - 0.6f * b); }
            outL[i] = x[0]; outR[i] = x[1];
        }
    }
    double lasts() const noexcept override { return std::min (60.0, time_ * (1.2 + (back_.goal() > 0.0f ? 6.9 / -std::log (std::min (0.99, (double) back_.goal())) : 0.0))) + 0.2 + (late_.goal() > 0.0f ? 1.6 * lateT_ : 0.0); }
    double shown (double hz) const noexcept override { return late_.goal() > 0.0f ? loss_[0].decay (hz, fs_, 0.175) : time_; }

private:
    void lay (bool now) noexcept
    {
        for (int c = 0; c < 2; ++c) for (int q = 0; q < kGroups; ++q) { const double to = 3.0 + depth_ * (1.0 + turn_.at (0.25 * q + 0.125 * c)); if (now) at_[c][q] = to; go_[c][q] = now ? 0.0 : (to - at_[c][q]) / kGrid; }
        for (int c = 0; c < 2; ++c) { const double s = 0.15 * depth_ * turn_.at (0.5 * c); const double a = 0.001 * (c == 0 ? 71.3 : 78.1) * fs_ + s, b = 0.001 * (c == 0 ? 43.7 : 39.1) * fs_ - s, p = 0.001 * (c == 0 ? 21.7 : 23.9) * fs_, q = 0.001 * (c == 0 ? 37.3 : 41.9) * fs_; if (now) { long_[c].jump (a); short_[c].jump (b); first_[c].jump (std::round (p)); second_[c].jump (std::round (q)); } else { long_[c].to (a); short_[c].to (b); first_[c].to (std::round (p)); second_[c].to (std::round (q)); } }
    }
    Line store_[2], wait_[2][kGroups]; std::array<icon::Places<kEach>, kGroups> places_; icon::Places<1> round_; dsp::OnePole again_[2]; Chain<4> smear_[2]; own::Line long_[2], short_[2], first_[2], second_[2]; own::Loss loss_[2]; dsp::OnePole low_[2], thick_[2], top_[2]; Glide soft_, back_, late_, body_; Turn turn_;
    double fs_ = 48000.0, time_ = 0.4, lateT_ = 1.0, depth_ = 0.0, at_[2][kGroups] {}, go_[2][kGroups] {}; float burst_[2] {}, end_[2] {};
};

// Reflections. The amplifier stands somewhere in a small room, and 250 mirror images of it are worked out for each ear:
// where they are, how far, how often they have met a wall. There is no tank behind them. Decay is the floor, 100 to 1000
// square feet, and with it the time the room needs to fall by 60 dB, 133 to 400 ms. The nearest 110 images are all there. A room of
// 100 square feet has sixteen thousand more within its time, so the other 140 are spread over the rest of it, ever further apart: each
// is a true image that lies in its own direction, as loud as all those of its shell together. Moving the amplifier also moves the
// dry sound from side to side.
//   in > wandering wait (Mod) > store > 250 places per ear, in three classes by the number of walls > each class duller than the last
class Reflections final : public Machine
{
public:
    static constexpr int kImages = 250, kNear = 110, kClasses = 3, kMost = 575;
    void prepare (double fs) override
    {
        fs_ = fs; int n = 0; for (int i = -7; i <= 7; ++i) for (int j = -7; j <= 7; ++j) for (int k = -7; k <= 7; ++k) if (const int o = std::abs (i) + std::abs (j) + std::abs (k); o > 0 && o <= 7 && n < kMost) all_[(size_t) n++] = { i, j, k }; count_ = n;
        const int longest = (int) (0.46 * fs); for (auto& s : store_) s.prepare (longest); far_ = longest - 2; for (auto& w : wait_) w.prepare (0.020 * fs); drift_.prepare (fs, 0x7E51DE01u); drift_.pace (0.45); for (auto& p : pan_) p.prepare (fs, 40.0); step_ = (float) (kGrid / (0.028 * fs)); dries = true;
    }
    void clear() noexcept override { for (auto& s : store_) s.clear(); for (auto& w : wait_) w.clear(); for (auto& c : dull_) for (auto& f : c) f.reset(); for (auto& c : deep_) for (auto& f : c) f.reset(); drift_.reset(); }
    void aim (const Dials& d, bool now) noexcept override
    {
        want_ = d; stale_ = true; sway_ = 0.0042 * d.mod * fs_; seconds_ = d.seconds;
        const double turn = 0.25 * kPi * (1.0 + 0.86 * d.x); pan_[0].set (std::sqrt (2.0) * std::cos (turn)); pan_[1].set (std::sqrt (2.0) * std::sin (turn));
        // Carpet to tiles, and how much of the bass the walls let through.
        for (int k = 0; k < kClasses; ++k) for (int c = 0; c < 2; ++c) { dull_[k][c].set (fs_, 2300.0 * std::pow (8.0, 0.5 + 0.5 * d.tone) * std::pow (0.62, k)); deep_[k][c].set (fs_, 260.0); }
        for (int k = 0; k < kClasses; ++k) deepBy_[k] = (float) (dsp::dbToGain (d.low * (2.5 + 3.0 * k)) - 1.0);
        if (now) { for (auto& p : pan_) p.snap(); work (now_); fade_ = 1.0f; stale_ = false; lay (true); }
    }
    void tick() noexcept override
    {
        drift_.tick(); for (auto& p : pan_) p.tick(); lay (false);
        // A new place is worked out when the last one has been reached, and fades in.
        if (fade_ < 1.0f) fade_ = std::min (1.0f, fade_ + step_); else if (stale_) { stale_ = false; std::swap (now_, old_); work (now_); fade_ = 0.0f; }
    }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid], sum[kClasses][2][kGrid] {}; for (int i = 0; i < n; ++i) { dry[0][i] = pan_[0].next(); dry[1][i] = pan_[1].next(); const float in[2] { l[i], r[i] }; for (int c = 0; c < 2; ++c) { wait_[c].write (in[c]); at_[c] += go_[c]; x[c][i] = wait_[c].read (at_[c]); } }
        // One amplifier: what comes in on both sides stands at one place.
        for (int i = 0; i < n; ++i) { const float m = 0.5f * (x[0][i] + x[1][i]), s = 0.25f * (x[0][i] - x[1][i]); x[0][i] = m + s; x[1][i] = m - s; }
        for (int c = 0; c < 2; ++c) store_[c].write (x[c], n);
        const float to = fade_ * fade_ * (3.0f - 2.0f * fade_);
        for (int c = 0; c < 2; ++c) { for (const auto& w : now_.wall[c]) addScaled (sum[w.hits][c], store_[c].run (w.at), to * w.tall, n); if (to < 1.0f) for (const auto& w : old_.wall[c]) addScaled (sum[w.hits][c], store_[c].run (w.at), (1.0f - to) * w.tall, n); }
        for (auto& s : store_) s.move (n);
        for (int c = 0; c < 2; ++c) { float* const out = c == 0 ? outL : outR; for (int i = 0; i < n; ++i) { float y = 0.0f; for (int k = 0; k < kClasses; ++k) { float v = (float) dull_[k][c].low (sum[k][c][i]); v += deepBy_[k] * (float) deep_[k][c].low (v); y += v; } out[i] = y; } }
    }
    double lasts() const noexcept override { return 1.1 * seconds_ + 0.06; }
    double shown (double) const noexcept override { return seconds_; }
    double feet (const Dials& d) const noexcept { return 100.0 * std::pow (10.0, d.travel); }

private:
    struct Set { std::array<Wall, kImages> wall[2]; };
    Box box (const Dials& d) const noexcept { const double floor = 0.0929 * feet (d), ratio = d.walls == 0 ? 1.0 : d.walls == 1 ? 1.618 : 1.0 / 1.618, wide = std::sqrt (floor * ratio); return { wide, floor / wide, 2.6 }; }
    // The image of the source that lies nearest to a point.
    static int nearest (double size, double source, double to) noexcept { const int even = 2 * (int) std::lround ((to - source) / (2.0 * size)), odd = 2 * (int) std::lround ((to + source) / (2.0 * size)) - 1; return std::abs (even * size + source - to) < std::abs ((odd + 1) * size - source - to) ? even : odd; }
    void work (Set& to) noexcept
    {
        const Box b = box (want_); const double from[3] { b.wide * (0.5 + 0.40 * want_.x), b.deep * (0.5 + 0.38 * want_.y), 0.65 }, falls = -6.9077553 / (want_.seconds * fs_);
        for (int c = 0; c < 2; ++c)
        {
            const double ear[3] { 0.5 * b.wide + (c == 0 ? -0.11 : 0.11), 0.16 * b.deep, 1.55 }; for (int k = 0; k < count_; ++k) { work_[(size_t) k] = mirrored (b, from, ear, all_[(size_t) k], 1.0, fs_); }
            std::nth_element (work_.begin(), work_.begin() + kNear, work_.begin() + count_, [] (const Wall& p, const Wall& q) { return p.at < q.at; });
            // The rest: shell after shell, a direction for each that keeps away from the last ones.
            double direct = 0.0; for (int a = 0; a < 3; ++a) direct += (from[a] - ear[a]) * (from[a] - ear[a]); direct = std::sqrt (direct); const double first = direct + 343.0 * work_[kNear].at / fs_, last = direct + 343.0 * want_.seconds, grows = std::log (last / first) / (kImages - kNear);
            for (int k = 0; k < kImages - kNear; ++k)
            {
                const double far = first * std::exp (grows * (k + 0.5)), z = 1.0 - (2.0 * ((k * 89) % (kImages - kNear)) + 1.0) / (kImages - kNear), side = far * std::sqrt (1.0 - z * z), round = 2.39996323 * k + 1.1 * c;
                Wall& w = work_[(size_t) (kNear + k)]; w = mirrored (b, from, ear, { nearest (b.wide, from[0], ear[0] + side * std::cos (round)), nearest (b.deep, from[1], ear[1] + side * std::sin (round)), nearest (b.tall, from[2], ear[2] + far * z) }, 1.0, fs_);
                w.tall *= (float) std::sqrt (std::max (1.0, 4.0 * kPi * far * far * far * grows / (b.wide * b.deep * b.tall)));
            }
            double power = 0.0; for (int k = 0; k < kImages; ++k) { Wall w = work_[(size_t) k]; w.at = std::min (w.at, far_); w.tall *= (float) std::exp (falls * w.at); w.hits = w.hits <= 2 ? 0 : w.hits <= 4 ? 1 : 2; power += (double) w.tall * w.tall; to.wall[c][(size_t) k] = w; }
            // A far corner sounds weaker than the middle, but not by all that the distance would take.
            const auto even = (float) std::pow (0.9 / std::max (1.0e-6, power), 0.35); for (auto& w : to.wall[c]) w.tall *= even;
        }
    }
    void lay (bool now) noexcept { for (int c = 0; c < 2; ++c) { const double to = 3.0 + sway_ * (1.0 + drift_.at (c)); if (now) at_[c] = to; go_[c] = now ? 0.0 : (to - at_[c]) / kGrid; } }
    std::array<Image, kMost> all_ {}; std::array<Wall, kMost> work_ {}; Set now_, old_; Tape store_[2]; Line wait_[2]; Drift<2> drift_; Glide pan_[2]; dsp::OnePole dull_[kClasses][2], deep_[kClasses][2]; Dials want_;
    double fs_ = 48000.0, seconds_ = 0.3, sway_ = 0.0, at_[2] {}, go_[2] {}; float fade_ = 1.0f, step_ = 0.01f, deepBy_[kClasses] {}; int count_ = 0, far_ = 1000; bool stale_ = false;
};
} // namespace mr::reverb::sky
