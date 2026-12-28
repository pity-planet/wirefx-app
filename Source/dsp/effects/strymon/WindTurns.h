#pragma once
// The machines of Twelve Winds that make loud and soft, and those that count and multiply: Rotary, Vintage Trem, Pattern Trem,
// Destroyer, Quadrature.
#include "WindParts.h"

namespace mr::strymon
{
// A horn and a drum in a wooden box, drawn as a place: the mouth of the horn is a point on a circle, two microphones stand in front
// of it, and way, angle and loudness are worked out from where the mouth is. What the back wall sends comes from a second mouth.
class RotaryWind : public Machine
{
public:
    void prepare (double fs) override
    {
        fs_ = fs; rise_.prepare (fs); for (auto& d : horn_) d.prepare (0.03 * fs); for (auto& d : drum_) d.prepare (0.03 * fs); static const Valve v (290.0, 100.0e3, 1.5e3, 68.0e3); valve_ = &v; over_.setFactor (4); for (auto* g : { &level_, &drive_, &near_, &rear_ }) g->prepare (fs, 25.0);
        split_[0].lowpass (fs, 800.0, 0.7071); split_[1].lowpass (fs, 800.0, 0.7071); split_[2].highpass (fs, 800.0, 0.7071); split_[3].highpass (fs, 800.0, 0.7071); voice_[0].peak (fs, 1750.0, 0.9, 5.0); voice_[1].lowpass (fs, 5600.0, 0.62); voice_[2].highpass (fs, 48.0, 0.7); voice_[3].peak (fs, 170.0, 0.9, 2.5); in_.highpass (fs, 60.0, 0.6); clear();
    }
    void clear() noexcept override { rise_.clear(); for (auto& d : horn_) d.clear(); for (auto& d : drum_) d.clear(); for (auto& f : split_) f.reset(); for (auto& f : voice_) f.reset(); in_.reset(); over_.reset(); for (auto& a : dark_) a = 0.0f; angle_[0] = 0.0; angle_[1] = 0.4; first_ = true; }
    void aim (const Wind& w, bool now) noexcept override
    {
        // Speed is the quick pace of the horn, 3 to 9 turns a second; the drum is a little slower and much heavier.
        const double quick = 3.0 * std::pow (3.0, w.travel), slow = 0.25 * std::pow (7.0, w.rotary.slow); goal_[0] = w.rotary.fast ? quick : slow; goal_[1] = w.rotary.fast ? 0.87 * quick : 0.84 * slow; const double haste = std::pow (12.0, 0.5 - w.rotary.haste); lag_[0] = 1.05 * haste; lag_[1] = 3.4 * haste;
        level_.aim (1.35 * w.rotary.horn * (0.4 + 0.6 * w.rotary.horn), now); drive_.aim (0.55 * std::pow (26.0, w.rotary.drive), now); near_.aim (1.35 - 1.07 * w.depth, now); rear_.aim (w.rotary.rear ? 1.0 : 0.0, now); if (now && first_) { pace_[0] = goal_[0]; pace_[1] = goal_[1]; }
    }
    void tick() noexcept override
    {
        for (auto* g : { &level_, &drive_, &near_, &rear_ }) g->tick();
        for (size_t k = 0; k < 2; ++k)
        {
            // A belt: quicker on the way up than on the way down, and the same share of what is missing in every moment.
            const double tau = lag_[k] * (goal_[k] > pace_[k] ? 0.55 : 0.80); pace_[k] += (1.0 - std::exp (-kGrid / (tau * fs_))) * (goal_[k] - pace_[k]); if (! first_) angle_[k] += (k == 0 ? 1.0 : -1.0) * pace_[k] * kGrid / fs_; angle_[k] -= std::floor (angle_[k]);
        }
        const double far = near_.end(), back = rear_.end();
        for (size_t m = 0; m < 2; ++m)
        {
            const double at = (m == 0 ? -0.155 : 0.155) + 0.5 * back, ph = 2.0 * kPi * (angle_[0] - at), pd = 2.0 * kPi * (angle_[1] - at); static constexpr double a = 0.19, b = 0.16;
            const auto place = [&] (double p, double radius, double away) { const double d = std::sqrt (away * away + radius * radius - 2.0 * away * radius * std::cos (p)); return d; };
            const double d1 = place (ph, a, far), d2 = place (ph + kPi, a, far + 0.52), facing = 0.5 + 0.5 * std::cos (ph), e1 = place (pd, b, far), away = 0.5 + 0.5 * std::cos (ph + kPi);
            const double v[8] { fs_ * d1 / 343.0 + 2.0, (far / d1) * (0.30 + 0.70 * facing * facing), 0.08 + 0.90 * facing, fs_ * d2 / 343.0 + 2.0, 0.34 * (0.35 + 0.65 * away), fs_ * e1 / 343.0 + 2.0, (far / e1) * (0.72 + 0.28 * std::cos (pd)), 0.5 + 0.5 * std::cos (pd) };
            for (size_t j = 0; j < 8; ++j) if (first_) move_[m][j].snap (v[j]); else move_[m][j].go (v[j]);
        }
        first_ = false;
    }
    void run (float* l, float* r, int n, int from) noexcept override
    {
        const float dull = (float) (1.0 - std::exp (-2.0 * kPi * 1150.0 / fs_)), deep = (float) (1.0 - std::exp (-2.0 * kPi * 260.0 / fs_));
        for (int i = 0; i < n; ++i)
        {
            const double g = drive_.next(), x = in_.process (0.5 * rise_.next() * (l[i] + r[i])); near_.next(); rear_.next(); const float f = (float) (from + i + 1) / kGrid;
            // One valve that drives the pair, and the pair, which has no more to give than its supply.
            const double y = over_.process (g * x, [this] (double v) { const double p = valve_->run (1.6 * v); return p / std::sqrt (1.0 + 0.16 * p * p); }) / (0.62 + 0.80 * g);
            double low = split_[1].process (split_[0].process (y)), high = split_[3].process (split_[2].process (y)); high = voice_[1].process (voice_[0].process (high)) * level_.next(); low = voice_[3].process (voice_[2].process (low)); horn_[0].push ((float) high); drum_[0].push ((float) low); float* const out[2] { l + i, r + i };
            for (size_t m = 0; m < 2; ++m)
            {
                auto& v = move_[m]; const float direct = horn_[0].curve (v[0].at (f)), wall = horn_[0].line (v[3].at (f)); float& d = dark_[2 * m]; d += dull * (direct - d); const float shine = (float) v[2].at (f), h = (float) v[1].at (f) * (d + shine * (direct - d)) + (float) v[4].at (f) * wall;
                const float w = drum_[0].curve (v[5].at (f)); float& e = dark_[2 * m + 1]; e += deep * (w - e); const float side = (float) v[7].at (f); *out[m] = 1.35f * (h + (float) v[6].at (f) * (e + (0.45f + 0.55f * side) * (w - e)));
            }
        }
    }
private:
    double fs_ = 48000.0; const Valve* valve_ = nullptr; dsp::Oversampler over_; std::array<Line, 1> horn_, drum_; std::array<dsp::Biquad, 4> split_, voice_; dsp::Biquad in_; Glide level_, drive_, near_, rear_; std::array<double, 2> goal_ { 1.0, 1.0 }, pace_ { 1.0, 1.0 }, lag_ { 1.0, 1.0 }, angle_ {}; std::array<std::array<Between, 8>, 2> move_; std::array<float, 4> dark_ {}; bool first_ = true; Rise rise_;
};

// The three tremolos that the maker has in Flint as well (Tremolos.h).
class VintageWind : public Machine
{
public:
    void prepare (double fs) override { fs_ = fs; harm_.prepare (fs); tube_.prepare (fs); photo_.prepare (fs); depth_.prepare (fs, 14.0); clear(); }
    void clear() noexcept override { harm_.clear(); tube_.clear(); photo_.clear(); turn_.reset(); }
    void aim (const Wind& w, bool now) noexcept override { type_ = w.vintage.type; off_ = 0.25 * w.vintage.pan; turn_.rate (fs_, w.hz); depth_.aim (w.depth, now); }
    void tick() noexcept override { depth_.tick(); }
    void run (float* l, float* r, int n, int) noexcept override
    {
        for (int i = 0; i < n; ++i) { const double d = depth_.next(); float* const x[2] { l + i, r + i }; for (size_t c = 0; c < 2; ++c) { const double p = turn_.at (c == 1 ? off_ : 0.0), in = *x[c]; *x[c] = (float) (type_ == 0 ? tube_.run (c, in, p, d, 1.0) : type_ == 1 ? harm_.run (c, in, p, d, 1.0) : photo_.run (c, in, p, d, 1.0)); } turn_.advance(); }
    }
private:
    double fs_ = 48000.0, off_ = 0.0; int type_ = 0; HarmonicTremolo harm_; TubeTremolo tube_; PhotoTremolo photo_; Turn turn_; Glide depth_;
};

// Up to eight beats, each cut into 1 to 16 pieces, or left whole, or left out. Speed counts the beats.
class PatternWind : public Machine
{
public:
    enum { full = 16, zero = 17, end = 18 };
    void prepare (double fs) override { fs_ = fs; depth_.prepare (fs, 14.0); clear(); }
    void clear() noexcept override { turn_.reset(); beat_ = 0; gain_[0] = gain_[1] = 1.0; first_ = true; }
    void aim (const Wind& w, bool now) noexcept override { shape_ = w.pattern.shape; pan_ = w.pattern.pan; for (int k = 0; k < 8; ++k) list_[(size_t) k] = w.pattern.beat[k]; turn_.rate (fs_, w.hz); depth_.aim (w.depth, now); ease_ = 1.0 - std::exp (-1.0 / (0.0013 * fs_)); }
    void tick() noexcept override { depth_.tick(); }
    void run (float* l, float* r, int n, int) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double d = depth_.next(), p = turn_.at(); const int b = list_[(size_t) beat_]; double v = b == full ? 1.0 : b == zero ? 0.0 : cut (p * (b + 1) - std::floor (p * (b + 1))); const double other = pan_ && b < full ? 1.0 - v : v;
            const double to[2] { 1.0 - d * (1.0 - v), 1.0 - d * (1.0 - other) }; float* const x[2] { l + i, r + i }; for (size_t c = 0; c < 2; ++c) { gain_[c] = first_ ? to[c] : gain_[c] + ease_ * (to[c] - gain_[c]); *x[c] *= (float) (1.12 * gain_[c]); } first_ = false;
            if (turn_.advance()) { ++beat_; if (beat_ > 7 || list_[(size_t) beat_] == end) beat_ = 0; }
        }
    }
private:
    double cut (double p) const noexcept { switch (shape_) { case 0: return 0.5 + 0.5 * std::cos (2.0 * kPi * p); case 1: return std::abs (1.0 - 2.0 * p); case 2: return p < 0.5; case 3: return p < 0.72; case 4: return p < 0.26; case 5: return p; default: return 1.0 - p; } }
    double fs_ = 48000.0, ease_ = 1.0; int shape_ = 0, beat_ = 0; bool pan_ = false, first_ = true; std::array<int, 8> list_ {}; std::array<double, 2> gain_ {}; Turn turn_; Glide depth_;
};

// A record on a tired player: it warps with every turn, a slow counter reads it with few steps, something small and cheap plays it,
// and dust lies on it.
class DestroyerWind : public Machine
{
public:
    static constexpr double kBits[21] { 4, 4.5, 5, 5.5, 6, 6.5, 7, 7.5, 8, 9, 10, 11, 12, 13, 14, 15, 16, 18, 20, 24, 32 }, kRate[21] { 750, 1000, 1500, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000, 11000, 12000, 14000, 16000, 19000, 24000, 32000, 48000, 96000 };
    void prepare (double fs) override { fs_ = fs; rise_.prepare (fs); for (auto& d : line_) d.prepare (0.05 * fs); for (auto* g : { &mix_, &dust_, &depth_ }) g->prepare (fs, 14.0); for (auto& s : grain_) s.bandpass (fs, 2900.0, 0.7); clear(); }
    void clear() noexcept override { rise_.clear(); for (auto& d : line_) d.clear(); for (auto& c : small_) c.clear(); for (auto& g : grain_) g.reset(); count_ = 1.0; held_[0] = held_[1] = 0.0f; turn_.reset(); chance_ = dsp::Noise (0x51ED270Bu); pop_ = 0.0; scratch_ = 0.0; quiet_ = 0; sounds_ = false; }
    void aim (const Wind& w, bool now) noexcept override
    {
        const double bits = kBits[std::clamp (w.destroyer.bits, 0, 20)]; steps_ = bits >= 24.0 ? 0.0 : std::exp2 (bits - 1.0); step_ = std::min (1.0, kRate[std::clamp (w.destroyer.rate, 0, 20)] / fs_); shape_ = w.destroyer.filter; mix_.aim (w.destroyer.mix, now); dust_.aim (w.destroyer.vinyl, now); depth_.aim (w.depth, now); turn_.rate (fs_, (100.0 / 3.0 + w.travel * (78.0 - 100.0 / 3.0)) / 60.0);
        // A small cone moves in a few shapes, each with a pitch of its own, and all of them at once; every second one pushes while its neighbours pull. The lowest is the cone as a
        // whole: it has a way to go and no more. Below it the back of the cone takes away what the front gives, above the last one the coil lets nothing through.
        struct Thing { double hz[4], sharp[4], loud[4], coil, way, gain; }; static constexpr Thing things[8] {
            { { 210, 620, 1450, 3000 }, { 0.8, 0.9, 1.1, 1.6 }, { 1.00, 0.70, 0.75, 0.60 }, 4200, 0.55, 1.70 }, { { 480, 830, 1620, 2300 }, { 1.6, 3.2, 3.6, 3.0 }, { 0.60, 1.30, 0.95, 0.45 }, 2500, 0.80, 2.18 }, { { 290, 680, 1350, 2500 }, { 1.0, 1.7, 1.6, 1.4 }, { 0.80, 1.00, 0.70, 0.55 }, 3100, 0.35, 1.96 }, { { 610, 1150, 1900, 2650 }, { 1.4, 2.6, 2.2, 3.4 }, { 0.45, 1.20, 0.65, 1.05 }, 3600, 0.90, 1.87 },
            { { 420, 910, 1700, 2450 }, { 2.0, 4.2, 3.0, 2.2 }, { 0.55, 1.45, 0.75, 0.40 }, 2700, 0.60, 2.01 }, { { 430, 1000, 1650, 2350 }, { 1.2, 1.5, 1.8, 4.6 }, { 0.60, 0.80, 0.75, 1.15 }, 2700, 0.40, 2.50 }, { { 400, 900, 2050, 2950 }, { 1.7, 1.2, 1.4, 3.0 }, { 0.75, 0.55, 0.80, 0.95 }, 3500, 0.25, 3.09 }, { { 560, 720, 1280, 1800 }, { 2.4, 5.0, 4.4, 2.0 }, { 0.50, 1.15, 1.20, 0.55 }, 2000, 0.45, 3.24 } };
        if (shape_ > 0) { const auto& t = things[shape_ - 1]; gain_ = t.gain; way_ = t.way; for (auto& c : small_) { for (size_t k = 0; k < 4; ++k) { c.shape[k].bandpass (fs_, t.hz[k], t.sharp[k]); loud_[k] = k & 1 ? -t.loud[k] : t.loud[k]; } c.front.set (fs_, 0.8 * t.hz[0]); c.coil.lowpass (fs_, t.coil, 0.8); } }
    }
    void tick() noexcept override { for (auto* g : { &mix_, &dust_, &depth_ }) g->tick(); }
    void run (float* l, float* r, int n, int) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double p = turn_.at(), d = depth_.next(), v = dust_.next(); const float m = mix_.next(), in = rise_.next(); float* const x[2] { l + i, r + i }; const bool any = l[i] != 0.0f || r[i] != 0.0f; if (any) { quiet_ = 0; sounds_ = true; } else if (sounds_ && ++quiet_ > (int) (3.0 * fs_)) sounds_ = false;
            // Warped: once a turn it lifts the needle, and the hole is not quite in the middle.
            const double back = 0.0122 * fs_ * (1.0 + d * (0.62 * wave (p) + 0.21 * wave (2.0 * p + 0.2) + 0.035 * wave (5.0 * p)) * 0.9); for (size_t c = 0; c < 2; ++c) { line_[c].push (in * *x[c]); if (d > 0.0) *x[c] = (float) ((1.0 - std::min (1.0, 12.0 * d)) * *x[c] + std::min (1.0, 12.0 * d) * line_[c].curve (back)); }
            count_ += step_; const bool takes = count_ >= 1.0; if (takes) count_ -= std::floor (count_);
            for (size_t c = 0; c < 2; ++c)
            {
                if (takes) held_[c] = steps_ > 0.0 ? (float) (std::round (std::clamp ((double) *x[c], -1.0, 1.0) * steps_) / steps_) : *x[c]; double y = *x[c] + m * (held_[c] - *x[c]);
                if (shape_ > 0) y = gain_ * small_[c].play (y, loud_, way_); *x[c] = (float) y;
            }
            if (v > 0.0)
            {
                // Dust falls by chance, a scratch comes by at the same place of every turn; the groove itself hisses.
                const double w = chance_.next(), hit = 0.5 + 0.5 * chance_.next(); if (hit < v * v * 26.0 / fs_) pop_ = (0.25 + 0.75 * std::abs (w)) * (w > 0.0 ? 1.0 : -1.0); if (p < 0.0009 || (p > 0.31 && p < 0.3104)) scratch_ = 0.5 * w; pop_ *= 0.90; scratch_ *= 0.94;
                const double noise = sounds_ ? 1.0 : 0.0; for (size_t c = 0; c < 2; ++c) *x[c] += (float) (noise * v * (0.16 * (pop_ + scratch_ * v) * (c == 0 ? 1.0 : 0.8) + 0.010 * grain_[c].process (c == 0 ? w : chance_.next())));
            }
            turn_.advance();
        }
    }
private:
    struct Cone
    {
        std::array<dsp::Biquad, 4> shape; dsp::Biquad coil; dsp::OnePole front;
        void clear() noexcept { for (auto& s : shape) s.reset(); coil.reset(); front.reset(); }
        double play (double x, const std::array<double, 4>& loud, double way) noexcept { x = coil.process (x); const double whole = loud[0] * shape[0].process (x); double y = whole / std::sqrt (1.0 + whole * whole / (way * way)); for (size_t k = 1; k < 4; ++k) y += loud[k] * shape[k].process (x); return front.high (y); }
    };
    double fs_ = 48000.0, steps_ = 0.0, step_ = 1.0, count_ = 0.0, gain_ = 1.0, pop_ = 0.0, scratch_ = 0.0; int shape_ = 0, quiet_ = 0; bool sounds_ = false; std::array<float, 2> held_ {}; std::array<Line, 2> line_; std::array<Cone, 2> small_; std::array<double, 4> loud_ {}; double way_ = 1.0; std::array<dsp::Biquad, 2> grain_; Turn turn_; dsp::Noise chance_; Glide mix_, dust_, depth_; Rise rise_;
};

// The sound is split into two copies a quarter of a turn apart, whatever the pitch, and multiplied with a sine and a cosine: with one
// of them, with both, or with neither, when the oscillator moves a memory instead.
class QuadratureWind : public Machine
{
public:
    void prepare (double fs) override { fs_ = fs; rise_.prepare (fs); for (auto& d : line_) d.prepare (0.02 * fs); share_.prepare (fs); depth_.prepare (fs, 14.0); shift_.prepare (fs, 14.0); mover_.prepare (fs); design(); clear(); }
    void clear() noexcept override { rise_.clear(); for (auto& d : line_) d.clear(); for (auto& c : row_) for (auto& s : c) s = {}; turn_ = 0.25; mover_.clear(); step_.snap (0.0); first_ = true; }
    void aim (const Wind& w, bool now) noexcept override { mode_ = w.quadrature.mode; static constexpr Mover::Shape list[7] { Mover::sine, Mover::triangle, Mover::square, Mover::ramp, Mover::saw, Mover::random, Mover::envelope }; mover_.aim (w.hz, list[std::clamp (w.quadrature.shape, 0, 6)]); depth_.aim (w.depth, now); shift_.aim (std::log (0.4 * std::pow (5500.0, w.quadrature.shift)), now); share_.aim (w.quadrature.mix, now); }
    void tick() noexcept override
    {
        depth_.tick(); shift_.tick(); share_.tick(); if (! first_) mover_.advance(); const double m = mover_.at (0, 0.0, 30.0 * depth_.end() * depth_.end()), hz = std::exp ((double) shift_.end()) * (1.0 - depth_.end() * (0.5 - 0.5 * m)); if (first_) step_.snap (hz / fs_); else step_.go (hz / fs_); first_ = false;
    }
    void run (float* l, float* r, int n, int from) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            mover_.hear (0.5 * (l[i] + r[i])); const float up = rise_.next(), f = (float) (from + i + 1) / kGrid, a = share_.dry.next(), b = share_.wet.next(); const double step = step_.at (f), hz = step * fs_, c = std::cos (2.0 * kPi * turn_), s = std::sin (2.0 * kPi * turn_); turn_ += step; turn_ -= std::floor (turn_); float* const x[2] { l + i, r + i };
            for (size_t k = 0; k < 2; ++k)
            {
                double y; const double in = *x[k];
                if (mode_ == 0) y = 1.30 * in * c;
                else if (mode_ == 1) { line_[k].push (up * *x[k]); const double swing = std::min (0.0024, 0.09 / std::max (hz, 1.0)) * fs_; y = line_[k].curve (3.0 + swing * (1.0 + s)); }
                else { double q[2]; quarter (row_[k], in, q); y = 1.02 * (q[0] * c + (mode_ == 2 ? -1.0 : 1.0) * q[1] * s); }
                *x[k] = (float) (a * in + b * y);
            }
        }
    }
private:
    // Two rows of all-passes whose turns lie a quarter apart from 15 Hz to as near below half the rate. The even and the odd half of an
    // elliptic filter that splits a band in the middle, with the pitch turned round by a quarter: what that filter lets
    // through where it should not is what is left here of the wrong side. Worked out for the rate that plays.
    static constexpr int kRow = 7; struct Stage { double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0; };
    void design() noexcept
    {
        const double t = std::tan ((1.0 - 2.0 * (15.0 / fs_)) * kPi / 4.0), k = t * t, root = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - root) / (1.0 + root), q = e * (1.0 + 2.0 * std::pow (e, 4.0) + 15.0 * std::pow (e, 8.0) + 150.0 * std::pow (e, 12.0)); const int order = 4 * kRow + 1;
        for (int i = 0; i < 2 * kRow; ++i)
        {
            double over = 0.0, under = 0.5; for (int m = 0; m < 24; ++m) { const double s = m & 1 ? -1.0 : 1.0; over += s * std::pow (q, m * (m + 1)) * std::sin ((2 * m + 1) * (i + 1) * kPi / order); if (m > 0) under += s * std::pow (q, m * m) * std::cos (2 * m * (i + 1) * kPi / order); }
            const double w = over * std::pow (q, 0.25) / under, ww = w * w, x = std::sqrt ((1.0 - ww * k) * (1.0 - ww / k)) / (1.0 + ww); coef_[(size_t) (i & 1)][(size_t) (i / 2)] = (1.0 - x) / (1.0 + x);
        }
    }
    void quarter (std::array<Stage, 2 * kRow + 1>& s, double in, double (&out)[2]) noexcept 
    {
        for (size_t j = 0; j < 2; ++j) { double v = in; for (size_t k = 0; k < kRow; ++k) { auto& z = s[j * kRow + k]; const double y = coef_[j][k] * (v + z.y2) - z.x2; z.x2 = z.x1; z.x1 = v; z.y2 = z.y1; z.y1 = y; v = y; } out[j] = v; }
        const double late = s[2 * kRow].x1; s[2 * kRow].x1 = out[1]; out[1] = late;
    }
    double fs_ = 48000.0, turn_ = 0.0; int mode_ = 0; bool first_ = true; std::array<std::array<double, kRow>, 2> coef_ {}; std::array<std::array<Stage, 2 * kRow + 1>, 2> row_ {}; std::array<Line, 2> line_; Mover mover_; Between step_; Share share_; Glide depth_, shift_; Rise rise_;
};
} // namespace mr::strymon
