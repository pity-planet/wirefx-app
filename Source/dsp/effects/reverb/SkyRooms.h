#pragma once
// Three machines of Weather Map that are places or things: Room, Plate, Spring. Hall has a file of its own, SkyHall.h.
#include "SkyParts.h"

namespace mr::reverb::sky
{
// Room. The first walls of a real box are worked out from its measures, everything behind them is a tank whose eight
// lines meet in one sum (a Householder mirror).
//   in > fourteen nearest mirror images per ear > smear, as strong as Diffusion > (stir) > 8 lines > loss > all-pass > less a quarter of their sum > back
class Room final : public Machine
{
public:
    static constexpr int kWalls = 14;
    void prepare (double fs) override
    {
        fs_ = fs; tank_.prepare (fs, 74.0, 17.0); stir_.prepare (fs); drift_.prepare (fs, 0x51A7E001u);
        for (int c = 0; c < 2; ++c) { front_[c].prepare (0.16 * fs); soft_[c].prepare (fs, c == 0 ? std::array<double, 4> { 2.3, 3.7, 6.1, 9.7 } : std::array<double, 4> { 2.6, 3.3, 6.7, 9.1 }); }
        for (auto* g : { &smear_, &early_, &late_ }) g->prepare (fs, 30.0);
        // A studio of 5.6 x 4.3 x 2.8 m and a club of 16 x 11 x 4.2 m, the player off the middle, two ears 40 cm apart.
        const Box box[2] { { 5.6, 4.3, 2.8 }, { 16.0, 11.0, 4.2 } }; const double keep[2] { 0.80, 0.88 };
        for (int s = 0; s < 2; ++s) for (int c = 0; c < 2; ++c)
        {
            const double from[3] { 0.37 * box[s].wide, 0.29 * box[s].deep, 1.1 }, ear[3] { 0.56 * box[s].wide + (c == 0 ? -0.2 : 0.2), 0.66 * box[s].deep, 1.45 }; std::array<Wall, 124> all; int n = 0;
            for (int i = -2; i <= 2; ++i) for (int j = -2; j <= 2; ++j) for (int k = -2; k <= 2; ++k) if (i != 0 || j != 0 || k != 0) all[(size_t) n++] = mirrored (box[s], from, ear, { i, j, k }, keep[s], fs);
            std::sort (all.begin(), all.end(), [] (const Wall& a, const Wall& b) { return a.at < b.at; });
            double power = 0.0; for (int k = 0; k < kWalls; ++k) power += (double) all[(size_t) k].tall * all[(size_t) k].tall;
            for (int k = 0; k < kWalls; ++k) { wall_[s][c][k] = all[(size_t) k]; wall_[s][c][k].at = std::min (all[(size_t) k].at, front_[c].room()); wall_[s][c][k].tall *= (float) (1.5 / std::sqrt (power)); }
        }
    }
    void clear() noexcept override { tank_.clear(); stir_.clear(); drift_.reset(); for (int c = 0; c < 2; ++c) { front_[c].clear(); soft_[c].clear(); } }
    void aim (const Dials& d, bool now) noexcept override
    {
        size_ = d.size; const double s = d.size == 0 ? 1.0 : 2.5; seconds_ = d.hold ? kNever : d.seconds;
        tank_.aim (kMs, kPassMs, s, { seconds_, bassOf (d.low), 280.0, trebleOf (d.tone, 0.16, 0.92), d.size == 0 ? 3400.0 : 2700.0 }, now);
        smear_.set (0.72 * d.soft); early_.set (d.size == 0 ? 0.62 : 0.48); late_.set (0.62); if (now) for (auto* g : { &smear_, &early_, &late_ }) g->snap();
        sway_ = std::min (1.0, 2.0 * d.mod) * (d.size == 0 ? 0.00035 : 0.0006) * fs_; drift_.pace (0.55); stir_.set (d.mod, now); if (now) tick(); if (now) tank_.line.jump();
       
    }
    void tick() noexcept override { drift_.tick(); for (int k = 0; k < 8; ++k) tank_.line.sway (k, sway_ * drift_.at (k)); tank_.tick(); stir_.tick(); for (auto* g : { &smear_, &early_, &late_ }) g->tick(); }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            front_[0].write (l[i]); front_[1].write (r[i]); const float g = smear_.next(), e = early_.next(), t = late_.next(); float first[2] {};
            for (int c = 0; c < 2; ++c) { for (const auto& w : wall_[size_][c]) first[c] += w.tall * front_[c].at (w.at); first[c] = soft_[c].process (first[c], g); }
            float in[2] { first[0], first[1] }; stir_.run (in[0], in[1]);
            alignas (32) float v[8]; tank_.line.read (v); tank_.loss.process (v); tank_.pass.process (v, 0.58f);
            outL[i] = e * first[0] + t * (v[0] - v[2] + v[5] - v[7]); outR[i] = e * first[1] + t * (v[1] - v[3] + v[4] - v[6]);
            float sum = 0.0f; for (const float x : v) sum += x; sum *= 0.25f;
            for (int k = 0; k < 8; ++k) v[k] = full (v[k] - sum + (k & 2 ? -0.42f : 0.42f) * in[k & 1]);
            tank_.line.write (v);
        }
    }
    double gain() const noexcept override { return 2.1 * icon::evened (tank_.mean, seconds_); }
    double lasts() const noexcept override { return seconds_ * 1.75; }
    double shown (double hz) const noexcept override { return tank_.decay (hz); }

private:
    static constexpr double kMs[8] { 11.9, 14.3, 17.1, 19.7, 21.3, 23.9, 26.3, 29.1 }, kPassMs[8] { 3.1, 4.7, 2.9, 5.3, 3.7, 6.1, 4.3, 6.7 };
    Lanes<8> tank_; Stir stir_; Drift<8> drift_; Line front_[2]; Chain<4> soft_[2]; Wall wall_[2][2][kWalls] {}; Glide smear_, early_, late_;
    double fs_ = 48000.0, seconds_ = 1.0, sway_ = 0.0; int size_ = 0;
};

// Plate. Waves that bend a sheet of steel: high tones run ahead, low ones come after, and the edges throw all of them
// back. Eight ways across the sheet, each with a row of sixteen first-order all-passes for that spread, meet in turns
// of unequal angles. There is no front: the first wave is already the plate. Large 4 x 6 ft, small 1.5 x 2.25 ft.
//   in > way across > spread > loss at the edge > three turns of the lanes > back      out: two pick-ups > felt (Tone)
class Plate final : public Machine
{
public:
    static constexpr int kSpread = 16;
    void prepare (double fs) override { fs_ = fs; way_.prepare (0.060 * fs); for (auto& t : felt_) t.prepare (fs, 25.0); thud_.prepare (fs, 25.0); a_.prepare (fs); b_.prepare (fs); }
    void clear() noexcept override { way_.clear(); loss_.clear(); for (auto& s : x_) for (float& v : s) v = 0.0f; for (auto& s : y_) for (float& v : s) v = 0.0f; for (auto& p : pole_) p.reset(); for (auto& p : low_) p.reset(); a_.reset(); b_.reset(); }
    void aim (const Dials& d, bool now) noexcept override
    {
        const double s = d.size == 0 ? 0.42 : 1.0; seconds_ = d.hold ? kNever : d.seconds; mean_ = 0.0;
        loss_.corners (fs_, 210.0, 5200.0);
        for (int k = 0; k < 8; ++k)
        {
            // What the spread adds to a low tone: 13 samples at 48 kHz for each of its parts, less on the small sheet.
            const double part = (d.size == 0 ? 6.0 : 13.0) * (1.0 + 0.04 * k) * fs_ / 48000.0; c_[k] = (float) ((1.0 - part) / (1.0 + part));
            const int way = prime (0.001 * kMs[k] * s * fs_); way_.length (k, way); const double t = way + 0.6 * kSpread * part; loss_.set (k, t, seconds_, bassOf (d.low), trebleOf (d.tone, 0.12, 0.62)); mean_ += t / (8.0 * fs_);
        }
        first_ = way_.goal (0) + 0.6 * kSpread * 13.0; if (now) { way_.jump(); loss_.jump(); }
        // The top of the dial is the bare plate.
        felt_[0].set (std::log2 (900.0 * std::pow (22.0, 0.5 + 0.5 * d.tone))); felt_[1].set (std::clamp (1.0 - 1.0 * d.tone, 0.0, 1.0)); thud_.set (d.low < 0.0 ? 0.75 * d.low : 0.6 * d.low); if (now) { for (auto& t : felt_) t.snap(); thud_.snap(); tune(); }
        sway_ = 0.00030 * d.mod * fs_; a_.rate (0.31 + 0.5 * d.mod); b_.rate (1.13 + 1.9 * d.mod); for (auto& p : low_) p.set (fs_, 260.0); if (now) { tick(); way_.jump(); }
    }
    void tick() noexcept override
    {
        // One slow wave times a quicker one: the sheet trembles and rests.
        a_.tick(); b_.tick(); for (int k = 0; k < 8; ++k) way_.sway (k, sway_ * a_.at (0.125 * k) * (1.0 + 0.8 * b_.at (0.31 * k)));
        way_.tick(); loss_.tick(); const bool moves = ! felt_[0].resting(); for (auto& t : felt_) t.tick(); thud_.tick(); if (moves) tune();
    }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            alignas (32) float v[8]; way_.read (v);
            for (int s = 0; s < kSpread; ++s) for (int k = 0; k < 8; ++k) { const float y = c_[k] * (v[k] - y_[s][k]) + x_[s][k]; x_[s][k] = v[k]; y_[s][k] = settled (y); v[k] = y; }
            loss_.process (v);
            float out[2] { v[0] - 0.8f * v[3] + 0.6f * v[5] - 0.7f * v[6], v[1] - 0.8f * v[2] + 0.6f * v[4] - 0.7f * v[7] };
            const float w = felt_[1].next(), t = thud_.next(); (void) felt_[0].next(); for (int c = 0; c < 2; ++c) { out[c] += t * (float) low_[c].low (out[c]); out[c] += w * ((float) pole_[c].low (out[c]) - out[c]); }
            outL[i] = out[0]; outR[i] = out[1];
            turn (v, 1, 0.8290376f, 0.5591929f); turn (v, 2, 0.7547096f, 0.6560590f); turn (v, 4, 0.6755902f, 0.7372773f);
            const float a = 0.55f * l[i], b = 0.55f * r[i]; v[0] += a; v[1] += b; v[2] -= b; v[3] -= a; v[4] += b; v[5] += a; v[6] += a; v[7] -= b; for (float& x : v) x = full (x);
            way_.write (v);
        }
    }
    double gain() const noexcept override { return 2.0 * icon::evened (mean_, seconds_); }
    double lasts() const noexcept override { return seconds_ * 1.75; }
    double shown (double hz) const noexcept override { return loss_.decay (0, first_, hz); }

private:
    static void turn (float* v, int by, float c, float s) noexcept { for (int k = 0; k < 8; ++k) if ((k & by) == 0) { const float a = v[k], b = v[k + by]; v[k] = c * a - s * b; v[k + by] = s * a + c * b; } }
    void tune() noexcept { for (auto& p : pole_) p.set (fs_, std::exp2 ((double) felt_[0].end())); }
    static constexpr double kMs[8] { 8.7, 13.1, 10.3, 17.9, 12.1, 21.3, 15.7, 19.1 };
    Bank<8> way_; Losses<8> loss_; float c_[8] {}, x_[kSpread][8] {}, y_[kSpread][8] {}; dsp::OnePole pole_[2], low_[2]; Glide felt_[2], thud_; Turn a_, b_;
    double fs_ = 48000.0, seconds_ = 2.0, mean_ = 0.02, first_ = 400.0, sway_ = 0.0;
};

// Spring. A valve or transistor drives up to three coils. In a coil the low tones arrive first and the higher ones later
// and later up to about 4 kHz: a long row of stretched all-passes, run again on every return. Above that only a thin splash goes by.
//   in, mono > driver (Dwell) > coil: 84 stretched all-passes > loss > way back, turned over > driver end        out: two pick-ups
class Spring final : public Machine
{
public:
    static constexpr int kTurns = 84, kLanesHere = 8;                              // lanes 0-2: coils at the left end, 4-6: at the right end
    void prepare (double fs) override
    {
        fs_ = fs; stretch_ = std::max (2, (int) std::lround (fs / (2.0 * 4050.0))); ring_.assign ((size_t) (kTurns * stretch_ * kLanesHere), 0.0f); way_.prepare (0.070 * fs); drive_.setFactor (4); edge_ = fs / (2.0 * stretch_);
        for (auto* g : { &splash_, &thick_, &heat_, &out_ }) g->prepare (fs, 30.0); for (auto& g : coil_) g.prepare (fs, 30.0); wobble_.prepare (fs, 0x9E3779B1u); wobble_.pace (0.22);
    }
    void clear() noexcept override { std::fill (ring_.begin(), ring_.end(), 0.0f); way_.clear(); loss_.clear(); drive_.reset(); in_.reset(); place_ = 0; for (auto& s : steep_) for (auto& f : s) f.reset(); for (auto& f : thin_) f.reset(); body_.reset(); wobble_.reset(); for (float& v : back_) v = 0.0f; }
    void aim (const Dials& d, bool now) noexcept override
    {
        dwell_ = d.dwell; seconds_ = d.hold ? kNever : d.seconds; loss_.corners (fs_, 190.0, 2500.0);
        for (int k = 0; k < kLanesHere; ++k)
        {
            const double turns = kStretch[k]; c_[k] = (float) turns; const double inside = kTurns * stretch_ * (1.0 - turns) / (1.0 + turns), way = std::max (32.0, 0.001 * kMs[k] * fs_ - inside);
            way_.length (k, way); loss_.set (k, way + inside, seconds_, bassOf (d.low), trebleOf (d.tone, 0.24, 0.9));
        }
        first_ = 0.001 * kMs[0] * fs_; for (int k = 0; k < 3; ++k) coil_[k].set (k < d.coils ? 1.0 / std::sqrt ((double) d.coils) : 0.0);
        constexpr double push[4] { 1.0, 2.6, 6.5, 17.0 }, back[4] { 1.0, 0.62, 0.42, 0.29 }; heat_.set (push[d.dwell]); out_.set (back[d.dwell]);
        splash_.set (0.32 * std::pow (0.5 + 0.5 * d.tone, 1.6)); thick_.set (d.low < 0.0 ? 0.8 * d.low : 0.9 * d.low); sway_ = 0.00055 * d.mod * fs_;
        for (auto& s : steep_) { s[0].set (fs_, 0.90 * edge_, 0.541); s[1].set (fs_, 0.90 * edge_, 1.307); } for (auto& f : thin_) f.set (fs_, 1.05 * edge_, 0.8); in_.set (fs_, 85.0); body_.set (fs_, 240.0);
        if (now) { way_.jump(); loss_.jump(); for (auto* g : { &splash_, &thick_, &heat_, &out_ }) g->snap(); for (auto& g : coil_) g.snap(); tick(); way_.jump(); }
    }
    void tick() noexcept override { wobble_.tick(); for (int k = 0; k < kLanesHere; ++k) way_.sway (k, sway_ * wobble_.at (k & 3)); way_.tick(); loss_.tick(); for (auto* g : { &splash_, &thick_, &heat_, &out_ }) g->tick(); for (auto& g : coil_) g.tick(); }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int s = stretch_;
        for (int i = 0; i < n; ++i)
        {
            const double heat = heat_.next(); const float even = out_.next(); double x = in_.high (0.5 * (l[i] + r[i])) * heat;
            if (dwell_ > 0) x = drive_.process (x, [this] (double u) { return driver (u); });
            const float in = even * (float) x; const float g[3] { coil_[0].next(), coil_[1].next(), coil_[2].next() };
            alignas (32) float v[kLanesHere]; for (int k = 0; k < kLanesHere; ++k) v[k] = (k % 4 < 3 ? in : 0.0f) - back_[k];
            // The coil. All of its turns share one place in the ring.
            float* ring = ring_.data() + place_ * kLanesHere;
            for (int t = 0; t < kTurns; ++t, ring += s * kLanesHere) for (int k = 0; k < kLanesHere; ++k) { const float d = ring[k], w = settled (v[k] - c_[k] * d); ring[k] = w; v[k] = d + c_[k] * w; }
            if (++place_ >= s) place_ = 0;
            alignas (32) float b[kLanesHere]; for (int k = 0; k < kLanesHere; ++k) b[k] = full (v[k]);
            alignas (32) float after[kLanesHere]; way_.read (after); way_.write (b); loss_.process (after); for (int k = 0; k < kLanesHere; ++k) back_[k] = after[k];
            float y[2] { g[0] * after[0] + g[1] * after[1] + g[2] * after[2], g[0] * after[4] + g[1] * after[5] + g[2] * after[6] };
            const float top = splash_.next(), low = thick_.next(); const float thud = (float) body_.low (0.5f * (y[0] + y[1]));
            for (int c = 0; c < 2; ++c) { const float thin = top * (float) thin_[c].process (in * g[0] * 0.6f + y[c]).high; y[c] = (float) steep_[c][1].process (steep_[c][0].process (y[c]).low).low + thin + low * thud; }
            outL[i] = y[0]; outR[i] = y[1];
        }
    }
    double gain() const noexcept override { return 1.25 * icon::evened (0.036, seconds_); }
    double lasts() const noexcept override { return seconds_ * 1.75; }
    double shown (double hz) const noexcept override { return loss_.decay (0, first_, hz); }

private:
    // Combo: one transistor stage that runs out of one side first. Tube: a triode whose grid begins to draw current.
    // Overdrive: the same twice, the second one square. All rest at zero.
    double driver (double u) noexcept
    {
        switch (dwell_)
        {
            case 1: return u >= 0.0 ? u / std::sqrt (1.0 + u * u) : u / std::pow (1.0 + std::pow (-0.7 * u, 3.0), 1.0 / 3.0);
            case 2: { const double g = u - 0.35 * std::log1p (std::exp (4.0 * (u - 0.5))) * 0.5 + 0.0222; return 1.2 * (std::tanh (0.9 * g + 0.35) - 0.3364); }
            default: { const double a = 1.3 * (std::tanh (0.8 * u + 0.30) - 0.2913); return std::tanh (2.4 * a) + 0.12 * a * a; }
        }
    }
    static constexpr double kMs[8] { 33.0, 37.4, 41.3, 35.0, 34.1, 36.3, 42.4, 35.0 }, kStretch[8] { 0.60, 0.63, 0.585, 0.6, 0.605, 0.625, 0.59, 0.6 };
    std::vector<float> ring_ = std::vector<float> (kTurns * 2 * kLanesHere, 0.0f); Bank<8> way_; Losses<8> loss_; dsp::Oversampler drive_; dsp::OnePole in_, body_; std::array<std::array<dsp::Svf, 2>, 2> steep_; std::array<dsp::Svf, 2> thin_; Drift<4> wobble_;
    Glide splash_, thick_, heat_, out_, coil_[3]; float c_[8] {}, back_[8] {}; double fs_ = 48000.0, seconds_ = 2.5, edge_ = 4000.0, first_ = 1600.0, sway_ = 0.0; int stretch_ = 6, place_ = 0, dwell_ = 0;
};
} // namespace mr::reverb::sky
