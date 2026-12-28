#pragma once
// The machines of Twelve Winds that turn or cut what is there: Vibe, Phaser, Filter, Formant.
#include "WindParts.h"

namespace mr::strymon
{
// Four turns of phase that a lamp moves together, each with a capacitor of its own size, so they never stand on one note; between
// them a transistor each that runs out of room. The lamp is a wire that takes its time to glow and longer to cool.
class VibeWind : public Machine
{
public:
    void prepare (double fs) override { fs_ = fs; for (auto* g : { &room_, &low_, &depth_ }) g->prepare (fs, 20.0); clear(); for (auto& s : side_) s.over.setFactor (2); }
    void clear() noexcept override { for (auto& s : side_) { s.z.fill (0.0); s.thin = 0.0; s.over.reset(); } turn_.reset (0.1); glow_[0] = glow_[1] = 0.35; first_ = true; }
    void aim (const Wind& w, bool now) noexcept override { turn_.rate (fs_, w.hz); depth_.aim (w.depth, now); shape_ = w.vibe.shape; low_.aim (std::max (0.0, w.vibe.low - 0.08) / 0.92, now); room_.aim (0.17 * std::pow (24.0, w.vibe.room), now); pure_ = w.vibe.vibrato; }
    void tick() noexcept override
    {
        for (auto* g : { &room_, &low_, &depth_ }) g->tick(); if (! first_) turn_.advance (kGrid);
        for (size_t c = 0; c < 2; ++c)
        {
            // Shape moves the turning point: from a throb that comes up late to an even wave to a slow fall.
            const double duty = 0.20 + 0.60 * shape_; double p = turn_.at (c == 0 ? 0.0 : 0.11); p = p < duty ? 0.5 * p / duty : 0.5 + 0.5 * (p - duty) / (1.0 - duty); const double want = 0.5 - 0.5 * depth_.end() * std::cos (2.0 * kPi * p);
            const double tau = want > glow_[c] ? 0.013 : 0.030; if (first_) { glow_[c] = want; } else glow_[c] += (1.0 - std::exp (-kGrid / (tau * fs_))) * (want - glow_[c]);
            const double hz = 20.0e3 * std::pow (std::max (glow_[c], 0.02), 1.75) + 190.0;               // for one nanofarad
            for (size_t k = 0; k < 4; ++k) { static constexpr double nano[4] { 15.0, 220.0, 0.47, 4.7 }; const double g = std::tan (kPi * std::min (0.2 * fs_, 4.6 * hz / nano[k] + 14.0) / (2.0 * fs_)); const double v = g / (1.0 + g); if (first_) g_[c][k].snap (v); else g_[c][k].go (v); }
        }
        first_ = false;
    }
    void run (float* l, float* r, int n, int from) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double room = room_.next(), cut = low_.next(), f = (from + i + 1) / (double) kGrid, thin = 1.0 - std::exp (-2.0 * kPi * (15.0 + 560.0 * cut * cut) / fs_); float* const x[2] { l + i, r + i };
            for (size_t c = 0; c < 2; ++c)
            {
                auto& s = side_[c]; double k[4]; for (size_t j = 0; j < 4; ++j) k[j] = g_[c][j].at ((float) f); const double in = *x[c];
                const double y = s.over.process (in, [&] (double v) { double a = short_ (v, room); for (size_t j = 0; j < 4; ++j) { const double q = (a - s.z[j]) * k[j], low = q + s.z[j]; s.z[j] = low + q; a = short_ (a - 2.0 * low, 1.25 * room); } return a; });
                // What goes through thins out at the bottom with Low End; the direct half does so too.
                const double all = pure_ ? y : 0.70 * (y + in); s.thin += thin * (all - s.thin); *x[c] = (float) (cut > 0.0 ? all - std::min (1.0, 6.0 * cut) * s.thin : all);
            }
        }
    }
private:
    static double short_ (double v, double room) noexcept { const double u = v / room; return u >= 0.0 ? v / (1.0 + 0.55 * u) : v / std::sqrt (1.0 + 0.6 * u * u); }
    struct Side { std::array<double, 4> z {}; double thin = 0.0; dsp::Oversampler over; };
    double fs_ = 48000.0, shape_ = 0.5; bool pure_ = false, first_ = true; std::array<Side, 2> side_; std::array<std::array<Between, 4>, 2> g_; std::array<double, 2> glow_ {}; Turn turn_; Glide room_, low_, depth_;
};

// 2 to 16 turns on one note, closed over themselves without a sample of delay: the way back is worked out, not waited for. Barber is
// another thing: nine notches an octave apart that all climb, new ones fade in below and old ones fade out above.
class PhaserWind : public Machine
{
public:
    static constexpr int kNotches = 9;
    void prepare (double fs) override { fs_ = fs; mover_.prepare (fs); for (auto* g : { &regen_, &room_, &depth_ }) g->prepare (fs, 20.0); clear(); }
    void clear() noexcept override { for (auto& s : side_) s = Side(); mover_.clear(); at_ = 0.0; first_ = true; }
    void aim (const Wind& w, bool now) noexcept override
    {
        static constexpr int stages[6] { 2, 4, 6, 8, 12, 16 }; pole_ = w.phaser.mode == 6; stages_ = pole_ ? 0 : stages[std::clamp (w.phaser.mode, 0, 5)]; static constexpr Mover::Shape list[5] { Mover::sine, Mover::square, Mover::ramp, Mover::triangle, Mover::saw };
        shape_ = std::clamp (w.phaser.shape, 0, 4); mover_.aim (w.hz, list[shape_]); hz_ = w.hz; off_ = 0.125 * w.phaser.spread; regen_.aim (w.phaser.regen, now); room_.aim (0.16 * std::pow (26.0, w.phaser.room), now); depth_.aim (w.depth, now);
    }
    void tick() noexcept override
    {
        for (auto* g : { &regen_, &room_, &depth_ }) g->tick(); if (! first_) mover_.advance();
        if (pole_)
        {
            // Ramp climbs without end, Saw falls without end; the round waves carry the ladder up and down.
            const double way = shape_ == 2 ? 1.0 : shape_ == 4 ? -1.0 : 0.0; if (! first_) at_ += way * hz_ * kGrid / fs_; at_ -= std::floor (at_); const double d = depth_.end();
            for (size_t c = 0; c < 2; ++c)
            {
                const double off = way != 0.0 ? at_ + off_ * (c == 1) : 0.5 + 0.5 * mover_.at (c, c == 1 ? off_ : 0.0, 0.0);
                for (int k = 0; k < kNotches; ++k)
                {
                    double p = (k + off) / kNotches; p -= std::floor (p); const double hz = 48.0 * std::exp2 (kNotches * p), w = std::sin (kPi * p), deep = d * w * w, q = 0.9 + 3.6 * regen_.end();
                    auto& s = side_[c].notch[(size_t) k]; const double g = std::tan (kPi * std::min (hz, 0.42 * fs_) / fs_), r = 1.0 / q; const bool jumps = first_ || std::abs (p - s.p) > 0.5; s.p = p; const double v[3] { g, r, deep }; Between* const b[3] { &s.g, &s.r, &s.deep }; for (int j = 0; j < 3; ++j) if (jumps) b[j]->snap (v[j]); else b[j]->go (v[j]);
                    if (jumps) s.a = s.b = 0.0;
                }
            }
        }
        else for (size_t c = 0; c < 2; ++c)
        {
            const double m = mover_.at (c, c == 1 ? off_ : 0.0, 0.0), centre = stages_ <= 6 ? 620.0 : 760.0, hz = centre * std::exp2 ((stages_ <= 6 ? 2.05 : 2.35) * depth_.end() * m), g = std::tan (kPi * std::min (hz, 0.45 * fs_) / fs_); if (first_) side_[c].g.snap (g / (1.0 + g)); else side_[c].g.go (g / (1.0 + g));
        }
        first_ = false;
    }
    void run (float* l, float* r, int n, int from) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double back = regen_.next(), room = room_.next(); const float f = (float) (from + i + 1) / kGrid; float* const x[2] { l + i, r + i };
            for (size_t c = 0; c < 2; ++c) *x[c] = (float) (pole_ ? pole (side_[c], bend (*x[c], 1.6 * room), f) : stages (side_[c], *x[c], back, room, f));
        }
    }
private:
    struct Notch { Between g, r, deep; double a = 0.0, b = 0.0, p = 0.0; };
    struct Side { std::array<double, 16> z {}; Between g; std::array<Notch, kNotches> notch; };
    double stages (Side& s, double x, double back, double room, float f) const noexcept
    {
        // Every stage: out = a in + b. The whole row is of that form too, and so the loop can be solved before it is played.
        const double k = s.g.at (f), a = 1.0 - 2.0 * k; double gain = 1.0, held = 0.0; for (int j = 0; j < stages_; ++j) { gain *= a; held = a * held - 2.0 * (1.0 - k) * s.z[(size_t) j]; }
        const double g = (stages_ % 4 == 0 ? 0.93 : -0.93) * back * (stages_ > 8 ? 0.93 : 1.0); double v = (x + g * held) / (1.0 - g * gain); v = bend (v, room * 1.4); const double in = v;
        for (int j = 0; j < stages_; ++j) { double& z = s.z[(size_t) j]; const double q = (v - z) * k, low = q + z; z = low + q; v -= 2.0 * low; } return 0.68 * (0.5 * (x + in) + v) / (1.0 + 0.35 * back);
    }
    static double pole (Side& s, double x, float f) noexcept
    {
        for (auto& q : s.notch) { const double g = q.g.at (f), r = q.r.at (f), d = 1.0 / (1.0 + g * (g + r)), hp = (x - (g + r) * q.a - q.b) * d, bp = g * hp + q.a, lp = g * bp + q.b; q.a = g * hp + bp; q.b = g * bp + lp; x -= q.deep.at (f) * r * bp; } return x;
    }
    double fs_ = 48000.0, hz_ = 1.0, off_ = 0.0, at_ = 0.0; int stages_ = 4, shape_ = 0; bool pole_ = false, first_ = true; std::array<Side, 2> side_; Mover mover_; Glide regen_, room_, depth_;
};

// A low-pass or a high-pass of four poles whose way back bends, or the band of a wah; a wave or the player moves it.
class FilterWind : public Machine
{
public:
    void prepare (double fs) override { fs_ = fs; mover_.prepare (fs); for (auto* g : { &mid_, &sharp_, &dry_, &depth_ }) g->prepare (fs, 20.0); clear(); }
    void clear() noexcept override { for (auto& s : side_) s = Side(); mover_.clear(); first_ = true; }
    void aim (const Wind& w, bool now) noexcept override { mode_ = w.filter.mode; static constexpr Mover::Shape list[8] { Mover::sine, Mover::triangle, Mover::square, Mover::ramp, Mover::saw, Mover::random, Mover::envelope, Mover::inverse }; mover_.aim (w.hz, list[std::clamp (w.filter.shape, 0, 7)]); off_ = 0.125 * w.filter.spread; mid_.aim (w.filter.mid, now); sharp_.aim (w.filter.sharp, now); dry_.aim (w.filter.dry, now); depth_.aim (w.depth, now); }
    void tick() noexcept override
    {
        for (auto* g : { &mid_, &sharp_, &dry_, &depth_ }) g->tick(); if (! first_) mover_.advance();
        for (size_t c = 0; c < 2; ++c)
        {
            const double d = depth_.end(), m = mover_.at (c, c == 1 ? off_ : 0.0, 26.0 * d * d), reach = mover_.listens() ? 2.6 * std::min (1.0, 4.0 * d) : 2.7 * d, hz = 110.0 * std::pow (46.0, mid_.end()) * std::exp2 (reach * m * (mode_ == 2 ? 0.62 : 1.0)), g = std::tan (kPi * std::clamp (hz, 28.0, 0.40 * fs_) / fs_); if (first_) side_[c].g.snap (g); else side_[c].g.go (g);
        }
        first_ = false;
    }
    void run (float* l, float* r, int n, int from) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            mover_.hear (0.5 * (l[i] + r[i])); const double q = sharp_.next(), dry = dry_.next(); const float f = (float) (from + i + 1) / kGrid; float* const x[2] { l + i, r + i };
            for (size_t c = 0; c < 2; ++c)
            {
                auto& s = side_[c]; const double g = s.g.at (f), in = *x[c]; double y;
                if (mode_ == 2) { const double k = 1.0 / (1.6 + 9.0 * q), d = 1.0 / (1.0 + g * (g + k)), hp = (in - (g + k) * s.z[0] - s.z[1]) * d, bp = g * hp + s.z[0], lp = g * bp + s.z[1]; s.z[0] = g * hp + bp; s.z[1] = g * bp + lp; s.z[0] = bend (s.z[0], 3.0); y = (1.25 + 0.9 * q) * std::sqrt (k) * 1.9 * bp + 0.10 * lp; }
                else
                {
                    // Two halves of two poles; only the second one rings, and what rings runs into a wall that gives.
                    const double k1 = 1.75, k2 = 1.35 - 1.29 * q, d1 = 1.0 / (1.0 + g * (g + k1)), h1 = (in - (g + k1) * s.z[0] - s.z[1]) * d1, b1 = g * h1 + s.z[0], l1 = g * b1 + s.z[1]; s.z[0] = g * h1 + b1; s.z[1] = g * b1 + l1;
                    const double m = mode_ == 0 ? l1 : h1, d2 = 1.0 / (1.0 + g * (g + k2)), h2 = (m - (g + k2) * s.z[2] - s.z[3]) * d2, b2 = g * h2 + s.z[2], l2 = g * b2 + s.z[3]; s.z[2] = bend (g * h2 + b2, 1.8); s.z[3] = g * b2 + l2; y = (mode_ == 0 ? l2 : h2) / (1.0 + 0.55 * q);
                }
                *x[c] = (float) (y * 1.12 + dry * in);
            }
        }
    }
private:
    struct Side { std::array<double, 4> z {}; Between g; }; double fs_ = 48000.0, off_ = 0.0; int mode_ = 0; bool first_ = true; std::array<Side, 2> side_; Mover mover_; Glide mid_, sharp_, dry_, depth_;
};

// A mouth: five hollows side by side whose pitches, widths and strengths belong to a vowel; between two vowels the hollows walk.
class FormantWind : public Machine
{
public:
    static constexpr int kHollows = 5;
    void prepare (double fs) override { fs_ = fs; mover_.prepare (fs); depth_.prepare (fs, 20.0); pedal_.prepare (fs, 20.0); clear(); }
    void clear() noexcept override { for (auto& s : side_) s = Side(); mover_.clear(); dice_ = dsp::Noise (0x6A09E667u); now_[0] = roll(); now_[1] = roll(); first_ = true; }
    void aim (const Wind& w, bool now) noexcept override { ask_[0] = w.formant.one; ask_[1] = w.formant.two; static constexpr Mover::Shape list[7] { Mover::sine, Mover::square, Mover::ramp, Mover::saw, Mover::random, Mover::envelope, Mover::sine }; foot_ = w.formant.shape == 6; mover_.aim (w.hz, list[std::clamp (w.formant.shape, 0, 6)]); off_ = 0.125 * w.formant.spread; depth_.aim (w.depth, now); pedal_.aim (w.formant.pedal, now); }
    void tick() noexcept override
    {
        depth_.tick(); pedal_.tick(); if (! first_ && mover_.advance()) now_[1] = roll(); if (! foot_ && ! mover_.listens() && mover_.phase() >= 0.5 && ! half_) { now_[0] = roll(); } half_ = mover_.phase() >= 0.5;
        const Vowel& a = kVowels[(size_t) (ask_[0] < 6 ? ask_[0] : now_[0])]; const Vowel& b = kVowels[(size_t) (ask_[1] < 6 ? ask_[1] : now_[1])]; const double d = depth_.end();
        for (size_t c = 0; c < 2; ++c)
        {
            const double m = foot_ ? 2.0 * pedal_.end() - 1.0 : mover_.at (c, c == 1 ? off_ : 0.0, 34.0 * d * d), t = 0.5 + 0.5 * m;
            for (size_t k = 0; k < kHollows; ++k)
            {
                // Between the vowels the hollows go by ratios. Depth makes the hollows narrow and the mouth clear.
                const double hz = a.hz[k] * std::pow (b.hz[k] / a.hz[k], t), wide = (a.wide[k] + t * (b.wide[k] - a.wide[k])) * (2.6 - 1.75 * d), g = std::tan (kPi * std::min (hz, 0.45 * fs_) / fs_), r = wide / hz, s = dsp::dbToGain (a.db[k] + t * (b.db[k] - a.db[k])) * (k & 1 ? -1.0 : 1.0); auto& h = side_[c].hollow[k];
                if (first_) { h.g.snap (g); h.r.snap (r); h.s.snap (s); } else { h.g.go (h.g.is + ease_ * (g - h.g.is)); h.r.go (h.r.is + ease_ * (r - h.r.is)); h.s.go (h.s.is + ease_ * (s - h.s.is)); }
            }
        }
        first_ = false;
    }
    void run (float* l, float* r, int n, int from) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            mover_.hear (0.5 * (l[i] + r[i])); const float f = (float) (from + i + 1) / kGrid, d = depth_.next(); float* const x[2] { l + i, r + i };
            for (size_t c = 0; c < 2; ++c)
            {
                double y = 0.0; const double in = *x[c]; for (auto& h : side_[c].hollow) { const double g = h.g.at (f), k = h.r.at (f), q = 1.0 / (1.0 + g * (g + k)), hp = (in - (g + k) * h.a - h.b) * q, bp = g * hp + h.a, lp = g * bp + h.b; h.a = g * hp + bp; h.b = g * bp + lp; y += h.s.at (f) * k * bp; }
                *x[c] = (float) (2.05 * y + (0.22 - 0.20 * d) * in);
            }
        }
    }
private:
    struct Vowel { double hz[kHollows], wide[kHollows], db[kHollows]; };
    // AA father, A day, EE, EYE on its way from the one to the other, OH, OOH: figures of a man's voice as phonetics has them, rounded.
    static constexpr std::array<Vowel, 6> kVowels { { { { 730, 1090, 2440, 3400, 4500 }, { 90, 110, 170, 250, 350 }, { 0, -3, -12, -20, -28 } }, { { 440, 1990, 2550, 3450, 4600 }, { 70, 120, 180, 260, 350 }, { 0, -9, -11, -19, -28 } }, { { 270, 2290, 3010, 3600, 4700 }, { 60, 110, 190, 270, 350 }, { 0, -12, -12, -19, -28 } },
        { { 600, 1650, 2500, 3400, 4550 }, { 80, 130, 180, 260, 350 }, { 0, -6, -11, -19, -27 } }, { { 470, 830, 2400, 3300, 4400 }, { 80, 90, 160, 250, 350 }, { 0, -5, -20, -27, -34 } }, { { 300, 720, 2240, 3250, 4400 }, { 65, 80, 160, 250, 350 }, { 0, -11, -26, -32, -38 } } } };
    struct Hollow { Between g, r, s; double a = 0.0, b = 0.0; }; struct Side { std::array<Hollow, kHollows> hollow; };
    int roll() noexcept { return std::clamp ((int) (3.0 * (dice_.next() + 1.0)), 0, 5); }
    double fs_ = 48000.0, off_ = 0.0, ease_ = 0.35; int ask_[2] {}, now_[2] {}; bool foot_ = false, half_ = false, first_ = true; std::array<Side, 2> side_; Mover mover_; dsp::Noise dice_; Glide depth_, pedal_;
};
} // namespace mr::strymon
