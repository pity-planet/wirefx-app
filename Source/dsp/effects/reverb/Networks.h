#pragma once
// The recirculating structures of this family. Delays are listed in samples at
// 48 kHz; at another rate the nearest prime to the same time is taken.
//
//   Diffuser      all-passes in a row, two channels
//   LineNetwork   delay lines around a mixing matrix, all-passes inside the lines
//   Ring          sections one after the other, closed to a loop
//   TankPair      two tanks, the end of each one the input of the other
//
// design() works out delays and losses for a decay curve. It neither allocates nor
// takes long, so it runs between two samples; the change is faded in.

#include "Loops.h"

namespace mr::reverb
{
// What a design starts from.
struct Plan
{
    Plan (const Curve& c, double fs, double size) noexcept : decay (c, fs), scale (size) {}
    Decay decay;
    double scale;
    // The place in samples for a listed delay; never shorter than 0.35 ms.
    double samples (int listed) const noexcept { return std::max (0.35e-3, listed / 48000.0 * scale) * decay.sampleRate(); }
};

inline int longestOf (std::initializer_list<int> v) noexcept { int m = 0; for (int x : v) m = std::max (m, x); return m; }
inline int roomFor (int listed, double fs, double scale, double swayMs) noexcept { return (int) (listed / 48000.0 * fs * std::max (scale, 1.0)) + (int) (0.002 * swayMs * fs) + 200; }

// Gain of an all-pass for a density of 0 to 2, where 1 is the listed gain.
inline double denser (double least, double listed, double x) noexcept
{
    const double most = std::max (listed, 0.78);
    return x <= 1.0 ? least + (listed - least) * std::max (x, 0.0) : listed + (most - listed) * std::min (x - 1.0, 1.0);
}
// A knob from `min` to `max` whose usual place `def` stands for the listed gains.
inline double densityOf (double v, double min, double max, double def) noexcept { return v <= def ? (v - min) / (def - min) : 1.0 + (v - def) / (max - def); }

// --- all-passes in a row ------------------------------------------------------------
template <int K>
struct DiffuserSet { std::array<int, (size_t) K> delay; std::array<double, (size_t) K> gain; };

template <int K>
class Diffuser
{
public:
    // `lossy`: the delays lose as much per second as the network behind. A long all-pass
    // rings by itself; without that it could outlast a short tail.
    void prepare (double fs, const DiffuserSet<K>& set, double maxScale = 1.0, bool lossy = true, double swayMs = 0.0)
    {
        lossy_ = lossy; fs_ = fs;
        int longest = 0;
        for (int d : set.delay) longest = std::max (longest, d);
        for (auto& s : stage_) { s.prepare (fs, roomFor (longest, fs, maxScale, swayMs), lossy); if (swayMs > 0.0) s.delay.allMoving(); }
        morph_.prepare (fs);
    }
    void reset() noexcept { for (auto& s : stage_) s.reset(); }
    bool busy() const noexcept { return morph_.busy(); }

    void design (const DiffuserSet<K>& set, const Plan& plan, Primes& primes, bool now, double swayPeak = 0.0) noexcept
    {
        bool moves = false;
        for (size_t k = 0; k < stage_.size(); ++k)
        {
            auto& s = stage_[k];
            const int d = primes.take (plan.samples (set.delay[k]));
            s.delay.aim (0, d); s.delay.aim (1, d);
            moves = moves || s.delay.moves();
            if (lossy_) for (int c = 0; c < 2; ++c) s.loss.set (c, plan.decay.at (d / fs_, interpolationLoss (swayPeak, fs_)));
        }
        if (! now) morph_.start (moves);
        for (auto& s : stage_) { if (now) s.delay.arrive(); if (lossy_) s.loss.go (now ? 0 : morph_.length()); }
        if (now) morph_.reset();
    }
    // 0: no diffusion, 1: the listed gains, 2: as much as an all-pass takes without ringing.
    void density (const DiffuserSet<K>& set, double x, bool now) noexcept
    {
        for (size_t k = 0; k < stage_.size(); ++k) { stage_[k].gain ((float) denser (0.0, set.gain[k], x)); if (now) stage_[k].snap(); }
    }
    void tick() noexcept { for (auto& s : stage_) s.tick(); }
    void process (float& l, float& r) noexcept
    {
        alignas (32) float x[2] { l, r };
        const float share = morph_.place();
        for (auto& s : stage_) s.process (x, share);
        if (morph_.advance()) for (auto& s : stage_) s.delay.arrive();
        l = x[0]; r = x[1];
    }
    AllpassBank<2>& stage (int k) noexcept { return stage_[(size_t) k]; }
    double seconds() const noexcept { double t = 0.0; for (const auto& s : stage_) t += s.delay.length (0) / fs_; return t; }
private:
    std::array<AllpassBank<2>, (size_t) K> stage_;
    Morph morph_;
    double fs_ = 48000.0;
    bool lossy_ = false;
};

// --- delay lines around a matrix ------------------------------------------------------
template <int N, int K>
struct LineSet
{
    std::array<int, (size_t) N> line;
    std::array<std::array<int, (size_t) N>, (size_t) (K > 0 ? K : 1)> allpass {};
    std::array<double, (size_t) (K > 0 ? K : 1)> gain {};

    int longest() const noexcept
    {
        int m = 0;
        for (int d : line) m = std::max (m, d);
        if constexpr (K > 0) for (const auto& a : allpass) for (int d : a) m = std::max (m, d);
        return m;
    }
    double seconds() const noexcept
    {
        int s = 0;
        for (int d : line) s += d;
        if constexpr (K > 0) for (const auto& a : allpass) for (int d : a) s += d;
        return s / 48000.0;
    }
    double size (double decay, double usual) const noexcept { return sizeFor (decay, usual, longest() / 48000.0, seconds()); }
};

// Sections inside every line, after its loss: none.
struct Nothing
{
    void prepare (double) {}
    void reset() noexcept {}
    void process (float*) noexcept {}
    double seconds (double /*cosine*/) const noexcept { return 0.0; }
    static constexpr bool present = false;
};

template <int N, int K, typename Mix, typename Inside = Nothing>
class LineNetwork
{
public:
    using Set = LineSet<N, K>;
    static constexpr int P = lanesFor (N);

    void prepare (double fs, int longest, double maxScale, double swayMs = 0.0)
    {
        fs_ = fs;
        lines.prepare (roomFor (longest, fs, maxScale, swayMs));
        if constexpr (K > 0) for (auto& a : allpass) a.prepare (fs, roomFor (longest, fs, maxScale, swayMs), true);
        inside.prepare (fs);
        morph_.prepare (fs);
    }
    void reset() noexcept
    {
        lines.reset(); loss_.reset(); inside.reset();
        if constexpr (K > 0) for (auto& a : allpass) a.reset();
    }
    bool busy() const noexcept { return morph_.busy(); }

    // Lines from `split` on follow a decay of their own.
    void design (const Set& set, const Plan& plan, Primes& primes, bool now, double linePeak = 0.0, double allpassPeak = 0.0, const Plan* other = nullptr, int split = N) noexcept
    {
        first_ = second_ = {};
        bool moves = false;
        const auto moved = [] (const auto& bank, int lane) { for (int m = 0; m < bank.movers(); ++m) if (bank.mover (m) == lane) return true; return false; };
        for (int i = 0; i < N; ++i)
        {
            const Decay& decay = other != nullptr && i >= split ? other->decay : plan.decay;
            Balance& sum = i >= split ? second_ : first_;
            const int d = primes.take (plan.samples (set.line[(size_t) i]));
            const double t = d / fs_, lift = moved (lines, i) ? interpolationLoss (linePeak, fs_) : 0.0;
            lines.aim (i, d);
            LossGains g;
            if constexpr (Inside::present)
            {
                const double low = inside.seconds (std::cos (2.0 * kPi * 60.0 / fs_)), mid = inside.seconds (decay.cosine (3)), high = inside.seconds (std::cos (2.0 * kPi * std::min (12000.0, 0.4 * fs_) / fs_));
                g = decay.at (t + low, t + mid, t + high, lift);
                for (int b = 0; b < kBands; ++b) sum.extra[(size_t) b] += inside.seconds (decay.cosine (b));
            }
            else g = decay.at (t, lift);
            loss_.set (i, g);
            sum.add (decay, t, g, lift);
        }
        moves = lines.moves();
        if constexpr (K > 0)
            for (int k = 0; k < K; ++k)
            {
                auto& a = allpass[(size_t) k];
                for (int i = 0; i < N; ++i)
                {
                    const Decay& decay = other != nullptr && i >= split ? other->decay : plan.decay;
                    const int d = primes.take (plan.samples (set.allpass[(size_t) k][(size_t) i]));
                    const double lift = moved (a.delay, i) ? interpolationLoss (allpassPeak, fs_) : 0.0;
                    a.delay.aim (i, d);
                    const LossGains g = decay.at (d / fs_, lift);
                    a.loss.set (i, g);
                    (i >= split ? second_ : first_).add (decay, d / fs_, g, lift);
                }
                moves = moves || a.delay.moves();
            }
        if (now) morph_.reset(); else morph_.start (moves);
        const int samples = now ? 0 : morph_.length();
        loss_.go (samples);
        if (now) lines.arrive();
        if constexpr (K > 0) for (auto& a : allpass) { a.loss.go (samples); if (now) a.delay.arrive(); }
    }
    void allpassGain (int k, double g, bool now) noexcept { allpass[(size_t) k].gain ((float) g); if (now) allpass[(size_t) k].snap(); }
    void tick() noexcept { if constexpr (K > 0) for (auto& a : allpass) a.tick(); }

    // `in` goes into the lines behind the matrix, `out` is what the lines give.
    void process (const float* __restrict in, float* __restrict out) noexcept
    {
        alignas (32) float v[P] {};
        const float share = morph_.place();
        lines.read (v, share);
        loss_.process (v);
        if constexpr (Inside::present) inside.process (v);
        if constexpr (K > 0) for (auto& a : allpass) a.process (v, share);
        for (int i = 0; i < P; ++i) out[i] = v[i];
        finish (in, v);
    }
    // The same in two halves, for networks that change what goes round.
    void begin (float* __restrict v) noexcept
    {
        const float share = morph_.place();
        for (int i = 0; i < P; ++i) v[i] = 0.0f;
        lines.read (v, share);
        loss_.process (v);
        if constexpr (Inside::present) inside.process (v);
        if constexpr (K > 0) for (auto& a : allpass) a.process (v, share);
    }
    void finish (const float* __restrict in, float* __restrict v) noexcept
    {
        mix (v);
        for (int i = 0; i < P; ++i) v[i] += in[i];
        lines.write (v);
        if (morph_.advance()) { lines.arrive(); if constexpr (K > 0) for (auto& a : allpass) a.delay.arrive(); }
    }

    const Balance& balance() const noexcept { return first_; }
    const Balance& second() const noexcept  { return second_; }

    DelayBank<N> lines;
    std::array<AllpassBank<N>, (size_t) (K > 0 ? K : 1)> allpass;
    Inside inside;
    Mix mix;

private:
    LossBank<N> loss_;
    Balance first_, second_;
    Morph morph_;
    double fs_ = 48000.0;
};

// Even lines to the left, odd lines to the right, the sign changes from pair to pair.
template <int N>
inline void spreadOut (const float* __restrict v, float& l, float& r) noexcept
{
    l = r = 0.0f;
    for (int i = 0; i + 1 < N; i += 2) { const float s = (i >> 1) % 2 ? -1.0f : 1.0f; l += s * v[i]; r += s * v[i + 1]; }
}
// The left input into even lines, the right one into odd lines, unit energy for equal inputs.
template <int N>
inline void spreadIn (float* __restrict in, float l, float r) noexcept
{
    const float k = N == 16 ? 0.25f : (N == 12 ? 0.28867513f : 0.35355339f);
    for (int i = 0; i + 1 < N; i += 2) { in[i] = k * l; in[i + 1] = -k * r; }
}

// --- sections in a ring -----------------------------------------------------------------
template <int S>
struct RingSet
{
    std::array<int, (size_t) S> first, second, delay;    // two all-passes and a delay per section
    double gain;
    int longest() const noexcept { int m = 0; for (const auto& a : { first, second, delay }) for (int d : a) m = std::max (m, d); return m; }
    double seconds() const noexcept { int s = 0; for (const auto& a : { first, second, delay }) for (int d : a) s += d; return s / 48000.0; }
    double size (double decay, double usual) const noexcept { return sizeFor (decay, usual, longest() / 48000.0, seconds()); }
};

template <int S>
class Ring
{
public:
    static constexpr int P = lanesFor (S);
    void prepare (double fs, const RingSet<S>& set, double maxScale, double swayMs = 0.0)
    {
        fs_ = fs;
        const int room = roomFor (set.longest(), fs, maxScale, swayMs);
        delay.prepare (room);
        for (auto& a : allpass) a.prepare (fs, room, true);
        morph_.prepare (fs);
    }
    void reset() noexcept { delay.reset(); loss_.reset(); for (auto& a : allpass) a.reset(); }
    bool busy() const noexcept { return morph_.busy(); }

    void design (const RingSet<S>& set, const Plan& plan, Primes& primes, bool now, double delayPeak = 0.0, double allpassPeak = 0.0) noexcept
    {
        sum_ = {};
        const auto place = [&] (DelayBank<S>& bank, LossBank<S>& loss, const std::array<int, (size_t) S>& listed, double peak)
        {
            for (int i = 0; i < S; ++i)
            {
                const int d = primes.take (plan.samples (listed[(size_t) i]));
                bool moved = false;
                for (int m = 0; m < bank.movers(); ++m) moved = moved || bank.mover (m) == i;
                const double lift = moved ? interpolationLoss (peak, fs_) : 0.0;
                bank.aim (i, d);
                const LossGains g = plan.decay.at (d / fs_, lift);
                loss.set (i, g);
                sum_.add (plan.decay, d / fs_, g, lift);
            }
        };
        place (delay, loss_, set.delay, delayPeak);
        place (allpass[0].delay, allpass[0].loss, set.first, allpassPeak);
        place (allpass[1].delay, allpass[1].loss, set.second, 0.0);
        const bool moves = delay.moves() || allpass[0].delay.moves() || allpass[1].delay.moves();
        if (now) morph_.reset(); else morph_.start (moves);
        const int samples = now ? 0 : morph_.length();
        loss_.go (samples);
        for (auto& a : allpass) a.loss.go (samples);
        if (now) arrive();
    }
    void gain (double g, bool now) noexcept { for (auto& a : allpass) { a.gain ((float) g); if (now) a.snap(); } }
    void tick() noexcept { for (auto& a : allpass) a.tick(); }

    // `in` enters in front of every section. `out` is the end of each delay.
    void process (const float* __restrict in, float* __restrict out) noexcept
    {
        alignas (32) float v[P] {};
        begin (out, v);
        finish (in, v);
    }
    // The same in two halves: `v` is what each section hands to the next one.
    void begin (float* __restrict out, float* __restrict v) noexcept
    {
        for (int i = 0; i < P; ++i) out[i] = 0.0f;
        delay.read (out, morph_.place());
        for (int i = 0; i < P; ++i) v[i] = out[i];
        loss_.process (v);
    }
    void finish (const float* __restrict in, const float* __restrict v) noexcept
    {
        const float share = morph_.place();
        alignas (32) float x[P] {};
        for (int i = 0; i < S; ++i) x[i] = in[i] + v[i == 0 ? S - 1 : i - 1];
        for (auto& a : allpass) a.process (x, share);
        delay.write (x);
        if (morph_.advance()) arrive();
    }
    const Balance& balance() const noexcept { return sum_; }
    // Share of the new delays while the ring changes its size.
    float share() const noexcept { return morph_.place(); }
    // A place inside a delay, given as a part of its length; it moves with the size.
    float inside (int i, float part) const noexcept
    {
        const float a = delay.tap (i, (int) (part * (float) delay.length (i))), k = share();
        return k > 0.0f ? a + k * (delay.tap (i, (int) (part * (float) delay.aimed (i))) - a) : a;
    }

    DelayBank<S> delay;
    std::array<AllpassBank<S>, 2> allpass;
private:
    void arrive() noexcept { delay.arrive(); for (auto& a : allpass) a.delay.arrive(); }
    LossBank<S> loss_;
    Balance sum_;
    Morph morph_;
    double fs_ = 48000.0;
};

// Ends of the sections to alternating sides, and a second look at 37 % of each delay
// on the other side, a little softer and with the sign turned.
template <int S>
inline void ringOut (const Ring<S>& ring, const float* __restrict e, float& l, float& r) noexcept
{
    l = r = 0.0f;
    for (int i = 0; i < S; ++i)
    {
        const float s = (i >> 1) % 2 ? -1.0f : 1.0f, inner = 0.7f * ring.inside (i, 0.37f);
        if (i % 2 == 0) { l += s * e[i]; r -= s * inner; } else { r += s * e[i]; l -= s * inner; }
    }
}
template <int S>
inline void ringIn (float* __restrict in, float l, float r) noexcept
{
    const float k = S == 8 ? 0.35355339f : (S == 6 ? 0.40824829f : (S == 5 ? 0.4472136f : 0.5f));
    for (int i = 0; i < S; ++i) in[i] = i % 2 ? -k * r : k * l;
}

// --- a figure of eight -------------------------------------------------------------------
struct TankSet
{
    // Per tank: two all-passes, a delay, two all-passes, a delay.
    std::array<std::array<int, 2>, 2> early, late;       // [which][tank]
    std::array<int, 2> firstDelay, secondDelay;
    double earlyGain, lateGain;
    std::array<std::array<int, 7>, 2> taps;              // [side]: opposite tank four times, then the own one three times
    int longest() const noexcept
    {
        return longestOf ({ early[0][0], early[0][1], early[1][0], early[1][1], late[0][0], late[0][1], late[1][0], late[1][1], firstDelay[0], firstDelay[1], secondDelay[0], secondDelay[1] });
    }
    double seconds() const noexcept
    {
        int s = 0;
        for (int t = 0; t < 2; ++t) s += early[0][(size_t) t] + early[1][(size_t) t] + late[0][(size_t) t] + late[1][(size_t) t] + firstDelay[(size_t) t] + secondDelay[(size_t) t];
        return s / 48000.0;
    }
    double size (double decay, double usual) const noexcept { return sizeFor (decay, usual, longest() / 48000.0, seconds()); }
};

class TankPair
{
public:
    void prepare (double fs, const TankSet& set, double maxScale, double swayMs)
    {
        fs_ = fs;
        const int room = roomFor (set.longest(), fs, maxScale, swayMs);
        for (auto& a : early_) { a.prepare (fs, room, true); a.delay.allMoving(); }
        for (auto& a : late_) a.prepare (fs, room, true);
        first_.prepare (room); second_.prepare (room);
        morph_.prepare (fs);
    }
    void reset() noexcept
    {
        for (auto& a : early_) a.reset();
        for (auto& a : late_) a.reset();
        first_.reset(); second_.reset(); firstLoss_.reset(); secondLoss_.reset();
        back_[0] = back_[1] = 0.0f;
    }
    bool busy() const noexcept { return morph_.busy(); }

    // `moving`: how many of the all-passes in front are read between samples.
    void design (const TankSet& set, const Plan& plan, Primes& primes, bool now, int moving, double peak) noexcept
    {
        sum_ = {}; bool moves = false;
        const auto place = [&] (DelayBank<2>& bank, LossBank<2>& loss, const std::array<int, 2>& listed, double lift)
        {
            for (int t = 0; t < 2; ++t)
            {
                const int d = primes.take (plan.samples (listed[(size_t) t]));
                bank.aim (t, d);
                const LossGains g = plan.decay.at (d / fs_, lift);
                loss.set (t, g);
                sum_.add (plan.decay, d / fs_, g, lift);
            }
            moves = moves || bank.moves();
        };
        for (size_t k = 0; k < 2; ++k) place (early_[k].delay, early_[k].loss, set.early[k], (int) k < moving ? interpolationLoss (peak, fs_) : 0.0);
        place (first_, firstLoss_, set.firstDelay, 0.0);
        for (size_t k = 0; k < 2; ++k) place (late_[k].delay, late_[k].loss, set.late[k], 0.0);
        place (second_, secondLoss_, set.secondDelay, 0.0);
        for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < 7; ++i) nextTaps_[c][i] = std::max (1, (int) (set.taps[c][i] / 48000.0 * fs_ * plan.scale * (plan.scale == 1.0 ? 1.0 : 0.95)));
        if (now) morph_.reset(); else morph_.start (moves);
        const int samples = now ? 0 : morph_.length();
        firstLoss_.go (samples); secondLoss_.go (samples);
        for (auto* pair : { &early_, &late_ }) for (auto& a : *pair) a.loss.go (samples);
        if (now) arrive();
        for (auto& a : early_) { a.gain ((float) set.earlyGain); if (now) a.snap(); }
        for (auto& a : late_) { a.gain ((float) set.lateGain); if (now) a.snap(); }
    }
    void tick() noexcept { for (auto* pair : { &early_, &late_ }) for (auto& a : *pair) a.tick(); }
    AllpassBank<2>& early (int k) noexcept { return early_[(size_t) k]; }

    // What tank `t` hands over now; a caller may change it before going on.
    float handover (int t) const noexcept { return back_[t]; }
    void process (float inA, float inB, float fromB, float fromA, float& l, float& r) noexcept
    {
        const float share = morph_.place();
        alignas (32) float x[2] { inA + fromB, inB + fromA }, e[2], f[2];
        for (auto& a : early_) a.process (x, share);
        first_.read (e, share); first_.write (x);
        firstLoss_.process (e);
        for (auto& a : late_) a.process (e, share);
        second_.read (f, share); second_.write (e);
        firstEnd_[0] = x[0]; firstEnd_[1] = x[1];
        secondLoss_.process (f);
        back_[0] = f[0]; back_[1] = f[1];
        l = opposite (0, taps_) - own (0, taps_); r = opposite (1, taps_) - own (1, taps_);
        if (share > 0.0f)
        {
            l += share * (opposite (0, nextTaps_) - own (0, nextTaps_) - l); r += share * (opposite (1, nextTaps_) - own (1, nextTaps_) - r);
        }
        if (morph_.advance()) arrive();
    }
    // The parts of the last output that came from the opposite and from the own tank.
    float oppositeShare (int c) const noexcept { return opposite (c, taps_); }
    float entering (int t) const noexcept { return firstEnd_[t]; }
    const Balance& balance() const noexcept { return sum_; }

private:
    using Taps = std::array<std::array<int, 7>, 2>;
    float opposite (int c, const Taps& taps) const noexcept
    {
        const int other = 1 - c; const auto& k = taps[(size_t) c];
        return first_.tap (other, k[0]) + first_.tap (other, k[1]) - late_[0].delay.tap (other, k[2]) + second_.tap (other, k[3]);
    }
    float own (int c, const Taps& taps) const noexcept
    {
        const auto& k = taps[(size_t) c];
        return first_.tap (c, k[4]) + late_[0].delay.tap (c, k[5]) + second_.tap (c, k[6]);
    }
    void arrive() noexcept { for (auto* pair : { &early_, &late_ }) for (auto& a : *pair) a.delay.arrive(); first_.arrive(); second_.arrive(); taps_ = nextTaps_; }
    std::array<AllpassBank<2>, 2> early_, late_;
    DelayBank<2> first_, second_;
    LossBank<2> firstLoss_, secondLoss_;
    Taps taps_ {}, nextTaps_ {};
    float back_[2] {}, firstEnd_[2] {};
    Balance sum_;
    Morph morph_;
    double fs_ = 48000.0;
};
} // namespace mr::reverb
