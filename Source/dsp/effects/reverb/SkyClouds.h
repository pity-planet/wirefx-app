#pragma once
// Five machines of Weather Map that no place has: Swell, Bloom, Cloud, Chorale, Shimmer.
#include "SkyParts.h"

namespace mr::reverb::sky
{
// Swell. A hand on a volume pedal: every new note or chord starts it from nothing. Wet: the reverb rises behind the dry
// sound. Dry: the dry sound rises in front of the reverb. The tank has four long lines, one phase of the same slow
// oscillator for each, and an all-pass within an all-pass in every line.
//   in > (hand) > 4 lines > loss > all-pass ( all-pass ) > four by four > back
class Swell final : public Machine
{
public:
    void prepare (double fs) override
    {
        fs_ = fs; line_.prepare (0.150 * fs); inner_.prepare (0.030 * fs); outer_.prepare (0.060 * fs); for (int c = 0; c < 2; ++c) soft_[c].prepare (fs, c == 0 ? std::array<double, 3> { 4.9, 8.3, 13.7 } : std::array<double, 3> { 5.3, 7.9, 14.9 });
        hears_.prepare (fs); turn_.prepare (fs); fall_ = 1.0 / (0.012 * fs); dries = true;
    }
    void clear() noexcept override { line_.clear(); inner_.clear(); outer_.clear(); loss_.clear(); for (auto& s : soft_) s.clear(); hears_.clear(); turn_.reset(); place_ = 0.0; down_ = false; }
    void aim (const Dials& d, bool now) noexcept override
    {
        seconds_ = d.hold ? kNever : d.seconds; loss_.corners (fs_, 240.0, 2900.0); mean_ = 0.0;
        for (int k = 0; k < 4; ++k) { const int a = prime (0.001 * kMs[k] * fs_), b = prime (0.001 * kIn[k] * fs_), c = prime (0.001 * kOut[k] * fs_); line_.length (k, a); inner_.length (k, b); outer_.length (k, c); const double t = a + 1.2 * b + 1.2 * c; loss_.set (k, t, seconds_, bassOf (d.low), trebleOf (d.tone, 0.16, 0.95)); mean_ += t / (4.0 * fs_); }
        first_ = mean_ * fs_; step_ = 1.0 / (std::max (0.02, d.rise) * fs_); onDry_ = d.dries == 1; turn_.rate (0.22 + 1.5 * d.mod * d.mod); sway_ = 0.0016 * d.mod * fs_;
        if (now) { line_.jump(); inner_.jump(); outer_.jump(); loss_.jump(); tick(); line_.jump(); }
    }
    void tick() noexcept override { turn_.tick(); for (int k = 0; k < 4; ++k) line_.sway (k, sway_ * turn_.at (0.25 * k)); line_.tick(); inner_.tick(); outer_.tick(); loss_.tick(); }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            // The hand goes down at once and comes up in its own time.
            if (hears_.hears (0.5f * (std::abs (l[i]) + std::abs (r[i])))) down_ = true;
            if (down_) { place_ = std::max (0.0, place_ - fall_); if (place_ <= 0.0) down_ = false; } else place_ = std::min (1.0, place_ + step_);
            const float hand = (float) (place_ * place_ * (3.0 - 2.0 * place_)); dry[0][i] = dry[1][i] = onDry_ ? hand : 1.0f;
            const float send = (onDry_ ? 0.8f : hand), after = onDry_ ? 1.0f : 0.4f + 0.6f * hand; const float in[2] { soft_[0].process (send * l[i], 0.6f), soft_[1].process (send * r[i], 0.6f) };
            alignas (32) float v[4], a[4], b[4], x[4], y[4]; line_.read (v); loss_.process (v);
            // The inner all-pass sits in the delay of the outer one.
            outer_.read (b); inner_.read (a); for (int k = 0; k < 4; ++k) { const float g = 0.52f, h = 0.44f, w = b[k] - h * a[k], in1 = a[k] + h * w; y[k] = w; x[k] = v[k] - g * in1; v[k] = in1 + g * x[k]; } inner_.write (y); outer_.write (x);
            outL[i] = after * (v[0] - 0.7f * v[1] + 0.8f * v[2]); outR[i] = after * (v[1] + 0.7f * v[0] - 0.8f * v[3]);
            const float p = v[0] + v[1], q = v[0] - v[1], s = v[2] + v[3], t = v[2] - v[3]; v[0] = full (0.5f * (p + s) + 0.7f * in[0]); v[1] = full (0.5f * (q + t) + 0.7f * in[1]); v[2] = full (0.5f * (p - s) - 0.7f * in[1]); v[3] = full (0.5f * (q - t) + 0.7f * in[0]); line_.write (v);
        }
    }
    double gain() const noexcept override { return 1.7 * icon::evened (mean_, seconds_); }
    double lasts() const noexcept override { return seconds_ * 1.75 + 0.3; }
    double shown (double hz) const noexcept override { return loss_.decay (0, first_, hz); }

private:
    static constexpr double kMs[4] { 83.0, 97.0, 109.0, 127.0 }, kIn[4] { 13.1, 17.3, 21.1, 24.7 }, kOut[4] { 31.9, 37.3, 43.7, 50.3 };
    Bank<4> line_, inner_, outer_; Losses<4> loss_; Chain<3> soft_[2]; Pluck hears_; Turn turn_;
    double fs_ = 48000.0, seconds_ = 4.0, mean_ = 0.1, first_ = 5000.0, place_ = 0.0, step_ = 0.001, fall_ = 0.01, sway_ = 0.0; bool onDry_ = false, down_ = false;
};

// Bloom. More and more diffusion, until it is no longer smooth but a sound of its own: eight all-passes a side, tapped
// ever louder towards their end, with a way back around all of them. That goes into a plain tank of sixteen lines, four
// rings of four whose lines hand over from ring to ring. Two oscillators of sixteen phases, one for each part. Tone is
// a low-pass that stands out at its corner.
//   in + feedback > 8 all-passes (Length) > rising taps > 4 x 4 lines (Decay) > resonant low-pass
class Bloom final : public Machine
{
public:
    static constexpr int kSteps = 8;
    void prepare (double fs) override { fs_ = fs; for (int c = 0; c < 2; ++c) for (int k = 0; k < kSteps; ++k) { petal_[c][k].prepare (0.001 * kPetal[c][k] * 2.6 * fs + 0.004 * fs); } tank_.prepare (fs, 78.0, 15.0); a_.prepare (fs); b_.prepare (fs); for (auto* g : { &back_, &pitch_ }) g->prepare (fs, 40.0); }
    void clear() noexcept override { for (auto& side : petal_) for (auto& p : side) p.clear(); tank_.clear(); a_.reset(); b_.reset(); for (int c = 0; c < 2; ++c) { last_[c] = dull_[c] = 0.0f; sharp_[(size_t) c].reset(); } }
    void aim (const Dials& d, bool now) noexcept override
    {
        seconds_ = d.hold ? kNever : d.seconds; const double size = 0.30 * std::pow (8.0, d.length); bloom_ = 0.0;
        for (int c = 0; c < 2; ++c) for (int k = 0; k < kSteps; ++k) { rest_[c][k] = prime (0.001 * kPetal[c][k] * size * fs_); bloom_ += rest_[c][k] / (2.0 * fs_); }
        tank_.aim (kMs, kPassMs, 1.0, { seconds_, bassOf (d.low), 230.0, 0.55, 3600.0 }, now);
        back_.set (0.82 * d.around); pitch_.set (std::log2 (520.0 * std::pow (26.0, 0.5 + 0.5 * d.tone))); a_.rate (0.13 + 0.5 * d.mod); b_.rate (0.19 + 0.8 * d.mod); sway_ = 0.0010 * d.mod * fs_; sway2_ = 0.0006 * d.mod * fs_; dim_ = (float) (1.0 - std::exp (-2.0 * kPi * 3800.0 / fs_));
        if (now) { back_.snap(); pitch_.snap(); tune(); lay (true); tank_.line.jump(); }
    }
    void tick() noexcept override { a_.tick(); b_.tick(); back_.tick(); if (! pitch_.resting()) { pitch_.tick(); tune(); } lay (false); tank_.tick(); }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float again = back_.next(); float in[2]; const float from[2] { l[i], r[i] };
            for (int c = 0; c < 2; ++c)
            {
                float x = from[c] + again * dull_[1 - c], sum = 0.0f;
                for (int k = 0; k < kSteps; ++k) { at_[c][k] += go_[c][k]; const float g = k % 2 ? -0.60f : 0.60f, d = petal_[c][k].read (at_[c][k] - 1.0), w = x - g * d; petal_[c][k].write (w); x = d + g * w; sum += kRise[k] * (k % 3 == 1 ? -x : x); }
                last_[c] = full (x); in[c] = sum;
            }
            for (int c = 0; c < 2; ++c) dull_[c] = settled (dull_[c] + dim_ * (last_[c] - dull_[c]));
            alignas (32) float v[16], w[16]; tank_.line.read (v); tank_.loss.process (v); tank_.pass.process (v, 0.55f);
            float x = 0.40f * in[0] + 0.5f * (v[0] - v[5] + v[10] - v[15]), y = 0.40f * in[1] + 0.5f * (v[1] - v[4] + v[11] - v[14]);
            for (int g = 0; g < 4; ++g) { const float* const f = v + 4 * g; float* const t = w + 4 * ((g + 1) & 3); const float p = f[0] + f[1], q = f[0] - f[1], s = f[2] + f[3], u = f[2] - f[3]; t[0] = 0.5f * (p + s); t[1] = 0.5f * (q + u); t[2] = 0.5f * (p - s); t[3] = 0.5f * (q - u); }
            for (int k = 0; k < 16; ++k) w[k] = full (w[k] + (k & 4 ? -0.30f : 0.30f) * in[k & 1]); tank_.line.write (w);
            outL[i] = (float) sharp_[0].process (x).low; outR[i] = (float) sharp_[1].process (y).low;
        }
    }
    double gain() const noexcept override { return 1.75 * icon::evened (tank_.mean, seconds_); }
    double lasts() const noexcept override { return seconds_ * 1.75 + 2.0 * bloom_ * (1.0 + 7.0 / std::max (0.2, -std::log (std::max (0.02, (double) back_.goal())))); }
    double shown (double hz) const noexcept override { return tank_.decay (hz); }

private:
    void lay (bool now) noexcept { for (int c = 0; c < 2; ++c) for (int k = 0; k < kSteps; ++k) { const double to = std::max (6.0, rest_[c][k] + sway_ * a_.at ((c * kSteps + k) / 16.0)); if (now) { at_[c][k] = to; go_[c][k] = 0.0; } else go_[c][k] = std::clamp (to - at_[c][k], -0.4 * kGrid, 0.4 * kGrid) / kGrid; } for (int k = 0; k < 16; ++k) tank_.line.sway (k, sway2_ * b_.at (k / 16.0)); }
    void tune() noexcept { for (auto& s : sharp_) s.set (fs_, std::exp2 ((double) pitch_.end()), 2.1); }
    static constexpr float kRise[kSteps] { 0.05f, 0.09f, 0.14f, 0.21f, 0.30f, 0.40f, 0.52f, 0.66f };
    static constexpr double kPetal[2][kSteps] { { 7.9, 12.7, 18.1, 25.3, 33.7, 43.1, 54.7, 67.9 }, { 8.7, 11.9, 19.3, 24.1, 35.9, 41.3, 57.1, 65.3 } };
    static constexpr double kMs[16] { 31.1, 43.7, 37.3, 52.9, 34.9, 47.9, 41.1, 58.7, 39.1, 50.3, 45.7, 64.1, 36.1, 55.1, 48.7, 71.3 }, kPassMs[16] { 5.3, 7.1, 6.1, 8.9, 5.9, 9.7, 7.7, 11.3, 6.7, 8.3, 10.3, 12.1, 5.1, 9.1, 7.3, 13.3 };
    Line petal_[2][kSteps]; int rest_[2][kSteps] {}; double at_[2][kSteps] {}, go_[2][kSteps] {}; Lanes<16> tank_; Turn a_, b_; Glide back_, pitch_; std::array<dsp::Svf, 2> sharp_;
    double fs_ = 48000.0, seconds_ = 3.0, bloom_ = 0.3, sway_ = 0.0, sway2_ = 0.0; float last_[2] {}, dull_[2] {}, dim_ = 0.4f;
};

// Cloud. Very long diffusers stand in front of the generator and inside it. With Diffusion down they shrink to almost
// nothing and a pick stays a rain of grains; up, an attack is spread over half a second. The generator is of the kind of
// the late seventies: a few long delays with many places to listen, their returns turned against each other in pairs.
// The first two thirds of Mod set how far the front diffusers move, the rest makes their two oscillators faster.
//   in > 6 long all-passes a side > 8 delays, tapped twice, an all-pass within > pairs turned by 38 degrees, moved on by three > back
class Cloud final : public Machine
{
public:
    static constexpr int kFront = 6;
    void prepare (double fs) override { fs_ = fs; for (int c = 0; c < 2; ++c) for (int k = 0; k < kFront; ++k) front_[c][k].prepare (0.001 * kFrontMs[c][k] * fs + 0.006 * fs); tank_.prepare (fs, 176.0, 64.0); turn_.prepare (fs); soft_.prepare (fs, 60.0); }
    void clear() noexcept override { for (auto& side : front_) for (auto& f : side) f.clear(); tank_.clear(); turn_.reset(); for (auto& d : dull_) d.reset(); }
    void aim (const Dials& d, bool now) noexcept override
    {
        seconds_ = d.hold ? kNever : d.seconds; const double size = 0.05 + 0.95 * std::pow (d.soft, 0.8); front_total_ = 0.0;
        for (int c = 0; c < 2; ++c) for (int k = 0; k < kFront; ++k) { rest_[c][k] = prime (0.001 * kFrontMs[c][k] * size * fs_); front_total_ += rest_[c][k] / (2.0 * fs_); }
        double pass[8]; for (int k = 0; k < 8; ++k) pass[k] = kPassMs[k] * (0.08 + 0.92 * d.soft);
        tank_.aim (kMs, pass, 1.0, { seconds_, 1.05 * bassOf (d.low), 210.0, trebleOf (d.tone, 0.17, 0.98), 2600.0 }, now);
        soft_.set (0.12 + 0.56 * d.soft); if (now) soft_.snap(); const double most = 0.64; sway_ = std::min (1.0, d.mod / most) * 0.0013 * fs_; turn_.rate (0.26 * std::exp2 (3.2 * std::max (0.0, d.mod - most) / (1.0 - most)));
        for (auto& p : dull_) p.set (fs_, 2600.0 * std::pow (5.5, 0.5 + 0.5 * d.tone)); if (now) { lay (true); tank_.line.jump(); }
    }
    void tick() noexcept override { turn_.tick(); soft_.tick(); lay (false); tank_.tick(); }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = soft_.next(); float in[2] { l[i], r[i] };
            for (int c = 0; c < 2; ++c) for (int k = 0; k < kFront; ++k) { at_[c][k] += go_[c][k]; const float h = k & 1 ? -g : g, d = front_[c][k].read (at_[c][k] - 1.0), w = in[c] - h * d; front_[c][k].write (w); in[c] = d + h * w; }
            alignas (32) float v[8], w[8]; tank_.line.read (v); tank_.loss.process (v); tank_.pass.process (v, g);
            // Every delay is heard at its end and at one place on the way.
            float x = v[0] - v[3] + v[4] - v[7], y = v[1] - v[2] + v[5] - v[6];
            for (int k = 0; k < 4; ++k) { x += (k & 1 ? -0.55f : 0.55f) * tank_.line.tap (2 * k, hear_[2 * k]); y += (k & 1 ? 0.55f : -0.55f) * tank_.line.tap (2 * k + 1, hear_[2 * k + 1]); }
            outL[i] = 0.46f * (float) dull_[0].low (x); outR[i] = 0.46f * (float) dull_[1].low (y);
            for (int k = 0; k < 4; ++k) { const float a = v[k], b = v[k + 4]; w[(k + 3) & 7] = 0.7880108f * a - 0.6156615f * b; w[(k + 7) & 7] = 0.6156615f * a + 0.7880108f * b; }
            for (int k = 0; k < 8; ++k) w[k] = full (w[k] + ((k * 5) & 4 ? -0.5f : 0.5f) * in[k & 1]); tank_.line.write (w);
        }
    }
    double gain() const noexcept override { return 1.55 * icon::evened (tank_.mean, seconds_); }
    double lasts() const noexcept override { return seconds_ * 1.75 + 5.0 * front_total_; }
    double shown (double hz) const noexcept override { return tank_.decay (hz); }

private:
    void lay (bool now) noexcept { for (int c = 0; c < 2; ++c) for (int k = 0; k < kFront; ++k) { const double to = std::max (6.0, rest_[c][k] + std::min (sway_, 0.3 * rest_[c][k]) * turn_.at (0.25 * k + 0.125 * c)); if (now) { at_[c][k] = to; go_[c][k] = 0.0; } else go_[c][k] = std::clamp (to - at_[c][k], -0.4 * kGrid, 0.4 * kGrid) / kGrid; } for (int k = 0; k < 8; ++k) { tank_.line.sway (k, 0.35 * sway_ * turn_.at (0.25 * k + 0.4)); hear_[k] = std::max (8, (int) (kMs[k] * 0.001 * fs_ * kHear[k])); } }
    static constexpr double kFrontMs[2][kFront] { { 18.7, 31.3, 47.9, 63.7, 82.3, 101.9 }, { 20.9, 29.1, 51.7, 60.1, 86.9, 97.3 } };
    static constexpr double kMs[8] { 97.1, 113.3, 131.9, 149.3, 104.7, 121.1, 141.7, 163.1 }, kPassMs[8] { 41.3, 29.9, 53.3, 37.1, 33.7, 47.3, 26.9, 58.1 }, kHear[8] { 0.31, 0.43, 0.57, 0.23, 0.67, 0.37, 0.49, 0.71 };
    Line front_[2][kFront]; int rest_[2][kFront] {}, hear_[8] {}; double at_[2][kFront] {}, go_[2][kFront] {}; Lanes<8> tank_; Turn turn_; Glide soft_; dsp::OnePole dull_[2];
    double fs_ = 48000.0, seconds_ = 6.0, sway_ = 0.0, front_total_ = 0.3;
};

// Chorale. Six singers stand between the player and a hall. Each has a pitch that wavers in its own way and a mouth of
// three resonances, larger for the low voices, smaller for the high ones; the mouths move from vowel to vowel with every
// new note. The hall is a row of parallel combs with a dull return and three all-passes behind it, as in the first
// books on the matter: it colours less evenly than a tank, which suits voices.
//   in > singer (wavering delay > breath + three resonances) x 6 > 6 combs a side (Decay) > 3 all-passes
class Chorale final : public Machine
{
public:
    static constexpr int kSingers = 6, kCombs = 6;
    void prepare (double fs) override
    {
        fs_ = fs; for (auto& m : mouth_) m.prepare (0.050 * fs); for (auto& c : comb_) c.prepare (0.120 * fs); for (int c = 0; c < 2; ++c) end_[c].prepare (fs, c == 0 ? std::array<double, 3> { 5.1, 7.7, 11.3 } : std::array<double, 3> { 5.5, 7.3, 11.9 });
        waver_.prepare (fs, 0x0C401A5Eu); waver_.pace (0.16); wander_.prepare (fs, 0x0C401A5Fu); wander_.pace (1.3); hears_.prepare (fs); for (auto* g : { &breath_, &tight_, &chest_ }) g->prepare (fs, 30.0); air_ = dsp::Noise (0xB4EA7Bu);
    }
    void clear() noexcept override { for (auto& m : mouth_) m.clear(); for (auto& c : comb_) c.clear(); for (auto& e : end_) e.clear(); for (auto& s : tone_) for (auto& f : s) f.reset(); for (auto& h : high_) h.reset(); for (auto& b : body_) b.reset(); for (auto& d : dim_) d.clear(); waver_.reset(); wander_.reset(); hears_.clear(); since_ = 9.0; pick_ = dsp::Noise (0x51464E47u); for (auto& t : to_) t = 0; air_ = dsp::Noise (0xB4EA7Bu); level_ = 0.0f; }
    void aim (const Dials& d, bool now) noexcept override
    {
        seconds_ = d.hold ? kNever : d.seconds; vowel_ = d.vowel; const double q[3] { 3.2, 6.5, 12.0 }; tight_.set (q[d.sharp]); level2_ = (float) (d.sharp == 0 ? 1.0 : d.sharp == 1 ? 1.35 : 1.8); breath_.set (0.05 + 0.75 * std::pow (0.5 + 0.5 * d.tone, 1.5)); chest_.set (d.low < 0.0 ? 0.8 * d.low : 1.1 * d.low); for (auto& c : body_) c.set (fs_, 330.0); if (now) { breath_.snap(); tight_.snap(); chest_.snap(); }
        waverDepth_ = (0.10 + 1.3 * d.mod) * 0.001 * fs_; wanderDepth_ = (0.2 + 4.2 * d.mod) * 0.001 * fs_; loose_ = 0.03 + 0.10 * d.mod;
        // A longer decay is a larger house.
        const double house = 0.72 + 0.10 * std::log2 (1.0 + std::min (d.seconds, 20.0)); for (int k = 0; k < 2 * kCombs; ++k) { len_[k] = std::min (comb_[k].room() - 4, prime (0.001 * kCombMs[k] * house * fs_)); dim_[k].corners (fs_, 250.0, 2800.0); dim_[k].set (len_[k] / fs_, seconds_, 0.9 * bassOf (d.low), trebleOf (d.tone, 0.30, 0.75)); if (now) at_[k] = len_[k]; }
        if (now) { shape (true); lay (true); }
    }
    void tick() noexcept override { waver_.tick(); wander_.tick(); breath_.tick(); tight_.tick(); chest_.tick(); since_ += kGrid / fs_; if (vowel_ == 6 && (hold_ -= kGrid / fs_) <= 0.0) { hold_ = 0.45; to_[next_] = (int) std::min (2.0, 1.5 + 1.5 * pick_.next()); next_ = (next_ + 1) % kSingers; } shape (false); lay (false); }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (hears_.hears (0.5f * (std::abs (l[i]) + std::abs (r[i])))) since_ = 0.0;
            level_ += 0.004f * (hears_.level() - level_); const float breath = breath_.next(); (void) tight_.next(); const float puff = 0.35f * level_ * (float) air_.next(); float sum[2] {};
            for (int k = 0; k < kSingers; ++k)
            {
                mouth_[k].write (k & 1 ? r[i] : l[i]); place_[k] += pace_[k]; const float x = mouth_[k].read (place_[k]); float y = 0.0f;
                for (int f = 0; f < 3; ++f) y += kTall[f] * (float) tone_[k][(size_t) f].process (x).band;
                y = 1.5f * level2_ * y + 0.10f * x + breath * (float) high_[k].high (0.8f * x + puff); sum[0] += y * kLeft[k]; sum[1] += y * kLeft[kSingers - 1 - k];
            }
            float out[2] {}; const float chest = chest_.next(); for (int c = 0; c < 2; ++c) sum[c] += chest * (float) body_[c].low (sum[c]);
            for (int k = 0; k < 2 * kCombs; ++k) { const int c = k / kCombs; if (at_[k] != len_[k]) at_[k] += std::clamp (len_[k] - at_[k], -0.3, 0.3); const float d = comb_[k].read (at_[k]); comb_[k].write (full (0.40f * sum[c] + dim_[k].run (d))); out[c] += k & 1 ? -d : d; }
            outL[i] = 0.35f * sum[0] + end_[0].process (0.62f * out[0], 0.6f); outR[i] = 0.35f * sum[1] + end_[1].process (0.62f * out[1], 0.6f);
        }
    }
    double gain() const noexcept override { return 1.5 * icon::evened (0.055, seconds_); }
    double lasts() const noexcept override { return seconds_ * 1.8 + 0.1; }
    double shown (double hz) const noexcept override { return dim_[0].decay (hz, fs_, len_[0] / fs_); }

private:
    // Where every singer stands, and how far the pitch has wandered.
    void lay (bool now) noexcept
    {
        for (int k = 0; k < kSingers; ++k) { const double to = std::max (4.0, 0.001 * fs_ * kFar[k] + waverDepth_ * waver_.at (k) + wanderDepth_ * wander_.at (k)); if (now) place_[k] = to; pace_[k] = now ? 0.0 : (to - place_[k]) / kGrid; }
    }
    void shape (bool now) noexcept
    {
        // Averages of adult voices: the first three resonances of "ah", "oh", "oo".
        static constexpr double hz[3][3] { { 730.0, 1090.0, 2440.0 }, { 520.0, 880.0, 2410.0 }, { 310.0, 870.0, 2240.0 } };
        for (int k = 0; k < kSingers; ++k)
        {
            double from = 0.0, to = 0.0; const double way = std::clamp ((since_ - 0.12 - 0.05 * k) / 0.8, 0.0, 1.0), s = way * way * (3.0 - 2.0 * way);
            switch (vowel_) { case 0: from = 0.0; to = 2.0; break; case 1: break; case 2: to = 1.0; break; case 3: from = to = 1.0; break; case 4: from = 2.0; to = 1.0; break; case 5: from = to = 2.0; break; default: from = to = to_[k]; break; }
            const double goal = from + s * (to - from); mouthAt_[k] = now ? goal : mouthAt_[k] + 0.012 * (goal - mouthAt_[k]);
            const int a = std::min (1, (int) mouthAt_[k]); const double part = mouthAt_[k] - a, size = kSize[k] * (1.0 + loose_ * wander_.at (kSingers - 1 - k) * 0.5);
            for (int f = 0; f < 3; ++f) tone_[k][(size_t) f].set (fs_, size * hz[a][f] * std::pow (hz[a + 1][f] / hz[a][f], part), tight_.end() * (f == 0 ? 0.8 : 1.0)); if (now) high_[k].set (fs_, 3600.0);
        }
    }
    static constexpr double kFar[kSingers] { 9.0, 13.0, 17.5, 22.0, 26.5, 31.0 }, kSize[kSingers] { 0.86, 1.14, 0.93, 1.08, 1.0, 1.22 };
    static constexpr float kLeft[kSingers] { 0.80f, 0.68f, 0.56f, 0.44f, 0.32f, 0.22f }, kTall[3] { 1.0f, 0.75f, 0.42f };
    static constexpr double kCombMs[2 * kCombs] { 50.1, 56.3, 61.1, 68.3, 72.7, 78.1, 51.7, 54.9, 62.9, 66.7, 73.9, 79.7 };
    Line mouth_[kSingers], comb_[2 * kCombs]; double len_[2 * kCombs] {}, at_[2 * kCombs] {}; int to_[kSingers] {}, next_ = 0, vowel_ = 0; own::Loss dim_[2 * kCombs]; Chain<3> end_[2]; std::array<std::array<dsp::Svf, 3>, kSingers> tone_; dsp::OnePole high_[kSingers];
    Drift<kSingers> waver_, wander_; Pluck hears_; Glide breath_, tight_, chest_; dsp::OnePole body_[2]; dsp::Noise air_, pick_; double place_[kSingers] {}, pace_[kSingers] {}, mouthAt_[kSingers] {};
    double fs_ = 48000.0, seconds_ = 3.0, waverDepth_ = 0.0, wanderDepth_ = 0.0, loose_ = 0.0, since_ = 9.0, hold_ = 0.0; float level_ = 0.0f, level2_ = 1.0f;
};

// Shimmer. Two voices, each at its own interval. Input: what is played is shifted once and goes into the tank beside
// itself. Regen: the tank hears itself through the voices, so every round climbs on. The tank is a left and a right group
// of three lines; a group is mirrored in its own sum and then crosses to the other side.
//   in > (voices) + > 2 x 3 lines > loss > two all-passes > mirror, change sides > back      tank out > (voices) > in
class Shimmer final : public Machine
{
public:
    void prepare (double fs) override
    {
        fs_ = fs; tank_.prepare (fs, 108.0, 24.0); more_.line.prepare (0.040 * fs); turn_.prepare (fs);
        for (int v = 0; v < 2; ++v) for (int c = 0; c < 2; ++c) { voice_[v][c].prepare (fs, { 3, v == 0 ? 84.0 : 96.0, 10.0, 0.0 }, 4.0, 0x70C4A1u + (uint32_t) (4 * v + c)); wave_[v][c].prepare (0.020 * fs); }
        for (auto* g : { &front_, &round_, &keep_ }) g->prepare (fs, 40.0); for (auto& g : on_) g.prepare (fs, 40.0);
    }
    void clear() noexcept override { tank_.clear(); more_.clear(); turn_.reset(); for (auto& v : voice_) for (auto& s : v) s.reset(); for (auto& v : wave_) for (auto& s : v) s.clear(); far_[0] = far_[1] = 0.0f; for (auto& f : thin_) f.reset(); }
    void aim (const Dials& d, bool now) noexcept override
    {
        seconds_ = d.hold ? kNever : d.seconds; for (int k = 0; k < 6; ++k) more_.line.length (k, prime (0.001 * kMore[k] * fs_)); if (now) more_.line.jump();
        tank_.aim (kMs, kPassMs, 1.0, { seconds_ >= kNever ? kNever : 0.88 * seconds_, 1.05 * bassOf (d.low), 230.0, trebleOf (d.tone, 0.22, 0.98), 3600.0 }, now);
        for (int v = 0; v < 2; ++v) for (int c = 0; c < 2; ++c) voice_[v][c].tune (PitchVoice::ratioOf (d.up[v] + (c == 0 ? 0.03 : -0.03)), 9000.0 + 3500.0 * d.tone);
        const bool in = d.source != 1, regen = d.source != 0; front_.set (in ? 1.1 * d.amount * (regen ? 0.8 : 1.0) : 0.0);
        // What the voices bring back must never be more than what the lines have lost, or the tail would grow.
        const double w = regen && ! d.hold ? 0.62 * d.amount : 0.0; round_.set (w); keep_.set (std::sqrt (std::max (0.0, 1.0 - w * w * (1.0 + 0.2 * d.amount))));
        on_[0].set (d.second ? 0.68 : 0.95); on_[1].set (d.second ? 0.68 : 0.0); sway_ = 0.0010 * d.mod * fs_; bend_ = 0.0011 * d.mod * fs_; turn_.rate (0.35 + 1.2 * d.mod); for (auto& t : thin_) t.set (fs_, 120.0);
        if (now) { for (auto* g : { &front_, &round_, &keep_ }) g->snap(); for (auto& g : on_) g.snap(); lay (true); tank_.line.jump(); }
    }
    void tick() noexcept override { turn_.tick(); for (auto* g : { &front_, &round_, &keep_ }) g->tick(); for (auto& g : on_) g.tick(); lay (false); tank_.tick(); more_.line.tick(); }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float front = front_.next(), round = round_.next(), keep = keep_.next(), on[2] { on_[0].next(), on_[1].next() }; const float in[2] { l[i], r[i] }; float sung[2] {};
            for (int c = 0; c < 2; ++c) { const float hear = front * in[c] + round * far_[c]; for (int v = 0; v < 2; ++v) { slip_[v][c] += slide_[v][c]; if (on[v] <= 0.0f) { voice_[v][c].hear (hear); wave_[v][c].write (0.0f); continue; } wave_[v][c].write (voice_[v][c].process (hear)); sung[c] += on[v] * wave_[v][c].read (slip_[v][c]); } sung[c] = (float) thin_[c].high (sung[c]); }
            alignas (32) float v[6], w[6]; tank_.line.read (v); tank_.loss.process (v); tank_.pass.process (v, 0.60f); more_.process (v, 0.50f);
            outL[i] = 0.64f * (v[0] - v[1] + 0.8f * v[2]) + 0.10f * sung[0]; outR[i] = 0.64f * (v[3] - v[4] + 0.8f * v[5]) + 0.10f * sung[1];
            far_[0] = 0.577f * (v[0] + v[1] + v[2]); far_[1] = 0.577f * (v[3] + v[4] + v[5]);
            const float a = (2.0f / 3.0f) * (v[0] + v[1] + v[2]), b = (2.0f / 3.0f) * (v[3] + v[4] + v[5]);
            // The voices listen to one direction of each group, its sum. That direction makes room for them.
            const float ka = (1.0f - keep) * (1.0f / 3.0f) * (v[0] + v[1] + v[2]), kb = (1.0f - keep) * (1.0f / 3.0f) * (v[3] + v[4] + v[5]);
            for (int k = 0; k < 3; ++k) { const float s = k == 1 ? -0.55f : 0.55f; w[k + 3] = v[k] - a + ka + s * in[1] + 0.577f * sung[1]; w[k] = -(v[k + 3] - b + kb) + s * in[0] + 0.577f * sung[0]; } for (float& x : w) x = full (x); tank_.line.write (w);
        }
    }
    double gain() const noexcept override { return 1.55 * icon::evened (tank_.mean, seconds_); }
    double lasts() const noexcept override { return seconds_ * 2.6 + 0.3; }
    double shown (double hz) const noexcept override { return tank_.decay (hz) / 0.88; }

private:
    void lay (bool now) noexcept { for (int k = 0; k < 6; ++k) tank_.line.sway (k, sway_ * turn_.at (0.25 * k)); for (int v = 0; v < 2; ++v) for (int c = 0; c < 2; ++c) { const double to = 0.004 * fs_ + bend_ * turn_.at (0.25 * (2 * v + c)); if (now) slip_[v][c] = to; slide_[v][c] = now ? 0.0 : (to - slip_[v][c]) / kGrid; } }
    static constexpr double kMs[6] { 67.9, 83.3, 101.3, 71.3, 79.1, 97.9 }, kPassMs[6] { 15.1, 19.9, 12.3, 16.7, 21.7, 13.9 }, kMore[6] { 27.7, 23.3, 34.1, 25.1, 31.3, 29.3 };
    Lanes<6> tank_; Passes<6> more_; PitchVoice voice_[2][2]; Line wave_[2][2]; double slip_[2][2] {}, slide_[2][2] {}; Turn turn_; Glide front_, round_, keep_, on_[2]; dsp::OnePole thin_[2];
    double fs_ = 48000.0, seconds_ = 5.0, sway_ = 0.0, bend_ = 0.0; float far_[2] {};
};
} // namespace mr::reverb::sky
