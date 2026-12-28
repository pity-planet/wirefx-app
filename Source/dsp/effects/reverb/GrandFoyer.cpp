// Grand Foyer: rooms that are thrown, not grown. What is known of the maker's reverbs from its racks is that the first
// reflections come from a shape and a size, round, curved or square, and that the diffuse field is worked out beside them. Square is the mirror images
// of a box, round is polygons under a dome, curved is the box with every way a little longer or shorter. The field is done here without
// a net: nothing in this tail is ever mixed with anything else, and there is no all-pass in it.
//
//   in > pre-delay -+-> 24 reflections per side, from the shape and the size of the place ---------------------------------+-> tone > out
//                   +-> (a rising row: Hall, Church) > five long rolls. Each repeats itself, a little weaker and duller -> +
//                        each time, and is heard through 96 needle-thin holes per side at random places and with random signs.
//                        A row of needles without order is the sound of a dense room from its first moment; how high they stand is the decay
//   Spring      sixteen bands. In a coil every pitch has a speed of its own, so every band runs up and down two coils on its own time
//   LoFi        the tail goes through a clock of 11 kHz and eight bits      Gate     a dense tail behind a door that the playing opens
//   Mod         the rolls sway and three moving voices stand behind them    Shimmer  what was heard comes back an octave higher
//   TonePrint   the spring, louder when one plays harder
#include "BoutiqueParts.h"
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

// Memory that is read a stretch at a time.
class Roll
{
public:
    void prepare (double longest) { size_t n = 64; while ((double) n < longest + 3.0 * kGrid) n <<= 1; d_.assign (n + kGrid, 0.0f); mask_ = (uint32_t) n - 1; w_ = 0; }
    void clear() noexcept { std::fill (d_.begin(), d_.end(), 0.0f); w_ = 0; }
    void write (const float* x, int n) noexcept { for (int i = 0; i < n; ++i) { const uint32_t p = w_++ & mask_; d_[p] = settled (x[i]); if (p < (uint32_t) kGrid) d_[p + mask_ + 1] = d_[p]; } }
    // The last n samples, `delay` earlier.
    const float* stretch (int delay, int n) const noexcept { return d_.data() + ((w_ - (uint32_t) (n + delay)) & mask_); }
    // Before the stretch is written: what lies `delay` behind the sample with number i of it.
    float behind (double delay, int i) const noexcept
    {
        const int k = (int) delay; const float f = (float) (delay - k); const auto at = [&] (int s) { return d_[(w_ + (uint32_t) i - (uint32_t) s) & mask_]; }; const float b = at (k); if (f == 0.0f) return b;
        const float a = at (k - 1), c = at (k + 1), e = at (k + 2), c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c); return ((c3 * f + c2) * f + c1) * f + b;
    }
private:
    std::vector<float> d_ = std::vector<float> (64 + kGrid, 0.0f); uint32_t mask_ = 63, w_ = 0;
};

// The tail: five rolls and the needles over them.
class Needles
{
public:
    static constexpr int K = 5, M = 96, H = 48;
    static constexpr double kRoll[K] { 157.0, 181.0, 211.0, 239.0, 263.0 };
    void prepare (double fs) { fs_ = fs; for (int k = 0; k < K; ++k) roll_[k].prepare (0.001 * kRoll[k] * 1.4 * fs + 0.004 * fs); clear(); }
    void clear() noexcept { for (auto& r : roll_) r.clear(); loss_.clear(); for (auto& a : dull_) for (auto& b : a) for (float& s : b) s = 0.0f; for (int k = 0; k < K; ++k) { place_[k] = length_[k]; step_[k] = 0.0; } }
    // Only while nothing sounds: the holes move.
    void lay (double size, double share, uint32_t seed) noexcept
    {
        dsp::Noise dice (seed); held_ = std::clamp ((int) (share * H), 8, H);
        for (int k = 0; k < K; ++k)
        {
            length_[k] = prime (0.001 * kRoll[k] * size * fs_); place_[k] = length_[k]; step_[k] = goal_[k] = 0.0;
            for (int c = 0; c < 2; ++c) for (int h = 0; h < 2; ++h) for (int j = 0; j < H; ++j)
            {
                const double slot = 0.5 * length_[k] / held_, at = (h * held_ + std::min (j, held_ - 1) + 0.5 + 0.5 * dice.next()) * slot; at_[k][c][h][j] = std::clamp ((int) at, 0, length_[k] - 1); sign_[k][c][h][j] = dice.next() < 0.0 ? -1.0f : 1.0f;
            }
        }
    }
    void aim (double decay, double low, double high, double highHz, bool now) noexcept
    {
        loss_.corners (fs_, 190.0, highHz); kh_ = (float) (1.0 - std::exp (-2.0 * kPi * std::min (highHz, 0.45 * fs_) / fs_)); double all = 0.0;
        for (int k = 0; k < K; ++k)
        {
            loss_.set (k, length_[k], decay, low, high); const double turn = toGain (length_[k] / fs_, decay); double once = 0.0, side[2] {};
            for (int c = 0; c < 2; ++c) for (int h = 0; h < 2; ++h) for (int j = 0; j < H; ++j) { const double g = j < held_ ? toGain (at_[k][c][h][j] / fs_, decay) : 0.0; want_[k][c][h][j] = (float) (g * sign_[k][c][h][j]); side[c] += g * g; } once = 0.5 * (side[0] + side[1]);
            for (int c = 0; c < 2; ++c) { const auto e = (float) std::sqrt (once / std::max (side[c], 1.0e-12)); for (auto& h : want_[k][c]) for (float& v : h) v *= e; }
            all += once / std::max (1.0 - turn * turn, 1.0e-3); for (int h = 0; h < 2; ++h) share_[k][h] = (float) std::pow (10.0, -3.0 * (0.25 + 0.5 * h) * length_[k] / fs_ * (1.0 / (decay * high) - 1.0 / decay));
        }
        level_.set (1.0 / std::sqrt (all)); moving_ = true; if (now) { loss_.jump(); level_.snap(); std::memcpy (tall_, want_, sizeof (tall_)); moving_ = false; }
    }
    void start() noexcept { level_.prepare (fs_, 30.0); }
    void sway (int k, double samples) noexcept { goal_[k] = samples; }
    void tick() noexcept
    {
        loss_.tick(); level_.tick(); for (int k = 0; k < K; ++k) { const double d = std::clamp (length_[k] + goal_[k] - place_[k], -0.3 * kGrid, 0.3 * kGrid); step_[k] = std::abs (d) < 1.0e-9 ? 0.0 : d / kGrid; }
        if (! moving_) return;
        float most = 0.0f; float* const t = &tall_[0][0][0][0]; const float* const w = &want_[0][0][0][0]; for (int i = 0; i < K * 4 * H; ++i) { const float d = w[i] - t[i]; t[i] += 0.06f * d; most = std::max (most, std::abs (d)); } if (most < 1.0e-5f) { std::memcpy (tall_, want_, sizeof (tall_)); moving_ = false; }
    }
    double decay (double hz) const noexcept { return loss_.decay (2, length_[2], hz); }
    double turn() const noexcept { return length_[4] / fs_; }
    void process (const float* l, const float* r, float* outL, float* outR, int n) noexcept
    {
        alignas (32) float in[K][kGrid], v[K];
        for (int i = 0; i < n; ++i)
        {
            for (int k = 0; k < K; ++k) { v[k] = roll_[k].behind (place_[k], i); place_[k] += step_[k]; } loss_.process (v);
            const float a = 0.8f * l[i] + 0.2f * r[i], b = 0.2f * l[i] + 0.8f * r[i]; for (int k = 0; k < K; ++k) in[k][i] = v[k] + (k == 2 ? 0.5f * (a + b) : k & 1 ? b : a);
        }
        float sum[2][kGrid] {}; float* const out[2] { outL, outR };
        for (int k = 0; k < K; ++k)
        {
            roll_[k].write (in[k], n);
            for (int c = 0; c < 2; ++c) for (int h = 0; h < 2; ++h)
            {
                alignas (32) float heard[kGrid] {}; for (int j = 0; j < held_; ++j) addScaled (heard, roll_[k].stretch (at_[k][c][h][j], n), tall_[k][c][h][j], n);
                float s = dull_[k][c][h]; const float g = share_[k][h]; for (int i = 0; i < n; ++i) { s += kh_ * (heard[i] - s); sum[c][i] += s + g * (heard[i] - s); } dull_[k][c][h] = settled (s);
            }
        }
        for (int i = 0; i < n; ++i) { const float g = level_.next(); out[0][i] = g * sum[0][i]; out[1][i] = g * sum[1][i]; }
    }
private:
    double fs_ = 48000.0; Roll roll_[K]; Losses<K> loss_; Glide level_; int length_[K] { 100, 100, 100, 100, 100 }, at_[K][2][2][H] {}, held_ = H; float sign_[K][2][2][H] {}, want_[K][2][2][H] {}, tall_[K][2][2][H] {}, dull_[K][2][2] {}, share_[K][2] {}, kh_ = 1.0f;
    double place_[K] { 100.0, 100.0, 100.0, 100.0, 100.0 }, step_[K] {}, goal_[K] {}; bool moving_ = false;
};

// Sixteen bands on their way through two coils.
class Bands
{
public:
    static constexpr int B = 16;
    void prepare (double fs)
    {
        fs_ = fs; const double step = std::pow (4600.0 / 105.0, 1.0 / (B - 1)); double f = 105.0;
        for (int b = 0; b < B; ++b, f *= step)
        {
            hz_[b] = f; for (auto& s : part_[b]) s.set (fs, std::min (f, 0.45 * fs), 4.2); const double late = 1.0 / std::sqrt (1.0 - std::pow (f / 5000.0, 2.0));
            for (int c = 0; c < 2; ++c) { way_[c][b] = prime ((c == 0 ? 0.0296 : 0.0371) * late * fs); line_[c][b].prepare (2.0 * way_[c][b] + 8.0); }
        }
    }
    void clear() noexcept { for (auto& p : part_) for (auto& s : p) s.reset(); for (auto& c : line_) for (auto& l : c) l.clear(); }
    void aim (double decay, bool now) noexcept { lasts_ = decay; for (int c = 0; c < 2; ++c) for (int b = 0; b < B; ++b) { want_[c][b] = (float) -toGain (2.0 * way_[c][b] / fs_, lasts (hz_[b])); if (now) keep_[c][b] = want_[c][b]; } }
    void tick() noexcept { for (int c = 0; c < 2; ++c) for (int b = 0; b < B; ++b) keep_[c][b] += 0.05f * (want_[c][b] - keep_[c][b]); }
    double lasts (double hz) const noexcept { return lasts_ / (1.0 + std::pow (hz / 4200.0, 2.0)); }
    void process (float x, float y, float& a, float& b) noexcept
    {
        const float in[2] { 0.7f * x + 0.3f * y, 0.3f * x + 0.7f * y }; float out[2] {}; const double m = 0.5 * (in[0] + in[1]);
        for (int k = 0; k < B; ++k)
        {
            const auto p = (float) (part_[k][1].process (part_[k][0].process (m).band / 4.2).band / 4.2), turned = k & 1 ? -p : p;
            for (int c = 0; c < 2; ++c) { auto& l = line_[c][k]; out[c] += l.at (way_[c][k]); l.write (turned + keep_[c][k] * l.at (2 * way_[c][k])); }
        }
        a = 1.5f * (0.9f * out[0] + 0.35f * out[1]); b = 1.5f * (0.35f * out[0] + 0.9f * out[1]);
    }
private:
    double fs_ = 48000.0, hz_[B] {}, lasts_ = 2.0; std::array<dsp::Svf, 2> part_[B]; Line line_[2][B]; int way_[2][B] {}; float keep_[2][B] {}, want_[2][B] {};
};

class GrandFoyer : public ReverbBlock
{
public:
    enum Param { levelP, decayP, toneP, waitP, typeP, dryP, trailsP, directP };
    enum Type { room, hall, spring, plate, church, mod, lofi, tile, ambient, gate, print, shimmer };
    using ReverbBlock::ReverbBlock;
    int   numReadouts() const noexcept override             { return kBands + 1; }
    const char* readoutName (int i) const noexcept override { return i == kBands ? "Gain" : ReverbBlock::readoutName (i); }
    float readout (int i) const noexcept override           { return i == kBands ? door_.load (std::memory_order_relaxed) : ReverbBlock::readout (i); }

protected:
    enum class Shape { none, square, curved, round };
    struct Kind { Shape shape; double wide, deep, tall, hard, early, earlyHz, size, share, tail, low, high, highHz, from, to, rise, sway, colour; };
    static constexpr Kind kKinds[12]
    {
        { Shape::square,  5.2,  4.1,  2.7, 0.62, 0.90,  4200.0, 0.34, 0.9, 0.70, 0.85, 0.38,  3200.0, 0.22,  2.4,  7.0, 0.00, -1.0 },
        { Shape::curved, 27.0, 18.5, 12.0, 0.80, 0.42,  6800.0, 1.00, 1.0, 1.00, 1.15, 0.44,  4200.0, 0.80,  9.0, 34.0, 0.06,  0.0 },
        { Shape::none,    1.0,  1.0,  1.0, 0.50, 0.00,  6000.0, 1.00, 1.0, 0.00, 1.00, 0.50,  4000.0, 0.80,  4.6,  0.0, 0.00,  0.0 },
        { Shape::none,    1.0,  1.0,  1.0, 0.50, 0.00,  9000.0, 0.62, 1.0, 1.00, 0.90, 0.62,  7600.0, 0.40,  7.0,  9.0, 0.04,  2.5 },
        { Shape::round,  12.5, 31.0, 17.0, 0.90, 0.38,  7600.0, 1.30, 1.0, 1.00, 1.30, 0.36,  3400.0, 1.40, 14.0, 95.0, 0.05,  0.0 },
        { Shape::curved, 24.0, 17.0, 11.0, 0.78, 0.30,  6400.0, 1.08, 1.0, 1.00, 1.10, 0.46,  4400.0, 0.80, 10.0, 20.0, 0.80,  0.0 },
        { Shape::square,  8.0,  6.0,  3.2, 0.74, 0.60,  3000.0, 0.60, 0.5, 0.95, 0.70, 0.50,  2600.0, 0.40,  5.0,  0.0, 0.10,  0.0 },
        { Shape::square,  3.4,  2.6,  2.5, 0.93, 1.00, 12000.0, 0.27, 0.45, 0.80, 0.55, 0.80,  9000.0, 0.28,  2.8,  0.0, 0.00,  3.0 },
        { Shape::square,  6.1,  4.9,  3.0, 0.72, 1.15,  7600.0, 0.24, 1.0, 0.34, 0.80, 0.50,  5200.0, 0.10,  0.9,  6.0, 0.00,  0.0 },
        { Shape::curved,  9.0,  7.0,  4.0, 0.85, 0.50,  9000.0, 0.46, 1.0, 1.10, 0.90, 0.72,  7000.0, 2.40,  2.4, 12.0, 0.00,  1.5 },
        { Shape::none,    1.0,  1.0,  1.0, 0.50, 0.00,  6000.0, 1.00, 1.0, 0.00, 1.00, 0.50,  4000.0, 0.80,  4.6,  0.0, 0.00,  0.0 },
        { Shape::curved, 34.0, 21.0, 15.0, 0.80, 0.15,  5600.0, 1.24, 1.0, 1.00, 0.95, 0.40,  4000.0, 2.00, 20.0, 60.0, 0.12,  0.0 },
    };
    static constexpr int kFirst = 24, kRow = 40;
    void build() override
    {
        tail_.prepare (fs_); tail_.start(); bands_.prepare (fs_); for (auto& f : front_) f.prepare (0.26 * fs_); wait_.prepare (fs_, 70.0); tilt_.prepare (fs_); change_.prepare (fs_); drift_.prepare (fs_, 0x510E527Fu); drift_.pace (0.8); slow_.prepare (fs_, 11025.0, 4600.0);
        octave_.prepare (fs_, 12.0, 0x71u); keeper_.prepare (fs_, 0.5); ear_.prepare (fs_, 5.0, 260.0); follow_.prepare (fs_, 40.0); for (auto& v : voice_) v.prepare (0.030 * fs_); turn_.prepare (fs_); turn_.rate (0.62);
        for (auto& t : thin_) t.set (fs_, 24.0); for (auto& b : box_) b.highpass (fs_, 230.0, 0.7); near_ = (float) (1.0 - std::exp (-1.0 / (0.004 * fs_))); fall_ = (float) std::exp (-1.0 / (0.030 * fs_));
    }
    void clear() noexcept override
    {
        tail_.clear(); bands_.clear(); for (auto& f : front_) f.clear(); wait_.clear(); tilt_.clear(); drift_.reset(); slow_.clear(); octave_.clear(); keeper_.clear(); back_.clear(); ear_.clear(); for (auto& v : voice_) v.clear(); turn_.reset(); for (auto& t : thin_) t.reset(); for (auto& b : box_) b.reset();
        soft_[0] = soft_[1] = 0.0f; peak_ = 0.0f; open_ = 0; gate_ = 0.0f; door_.store (0.0f, std::memory_order_relaxed); follow_.set (-14.0); follow_.snap(); for (int v = 0; v < 6; ++v) { moved_[v] = 0.013 * fs_; movedStep_[v] = 0.0; }
    }
    void settings (bool now) noexcept override
    {
        const double x = 0.01 * value (levelP); levels (isOn (dryP) ? 0.0 : 0.01 * value (directP), 1.45 * std::pow (x, 1.5)); change_.ask (choice (typeP), now); if (now) furnish(); aim (now);
    }
    double seconds() const noexcept { const Kind& k = kKinds[change_.program()]; return k.from * std::pow (k.to / k.from, 0.1 * value (decayP)); }
    // The place itself: only while nothing sounds.
    void furnish() noexcept
    {
        const int type = change_.program(); const Kind& k = kKinds[type]; dsp::Noise dice (0x1F83D9ABu + 977u * (uint32_t) type); tail_.lay (k.size, k.share, 0x5BE0CD19u + 7919u * (uint32_t) type); first_ = 0; double power[2] {};
        if (k.shape == Shape::square || k.shape == Shape::curved)
        {
            struct Mirror { double far; int hits; double side; }; Mirror found[2][kFirst]; int have[2] {};
            for (int a = -2; a <= 2; ++a) for (int b = -2; b <= 2; ++b) for (int h = -1; h <= 1; ++h) for (int c = 0; c < 2; ++c)
            {
                const int hits = std::abs (a) + std::abs (b) + std::abs (h); if (hits == 0) continue; const auto image = [] (double size, double at, int n) { return n % 2 == 0 ? n * size + at : (n + 1) * size - at; };
                const double dx = image (k.wide, 0.37 * k.wide, a) - (0.58 * k.wide + (c == 0 ? -0.09 : 0.09)), dy = image (k.deep, 0.29 * k.deep, b) - 0.66 * k.deep, dz = image (k.tall, 0.42 * k.tall, h) - 0.45 * k.tall; double far = std::sqrt (dx * dx + dy * dy + dz * dz);
                if (k.shape == Shape::curved) far *= 1.0 + 0.045 * std::sin (2.1 * hits + 1.3 * a - 0.7 * b);          // not a worked-out shape: up to 4.5 % sooner or later, as from walls that bulge
                int at = have[c]; if (at == kFirst && far >= found[c][kFirst - 1].far) continue; if (at < kFirst) ++have[c]; else --at; while (at > 0 && found[c][at - 1].far > far) { found[c][at] = found[c][at - 1]; --at; } found[c][at] = { far, hits, 0.0 };
            }
            first_ = have[0]; const double near = std::hypot (0.21 * k.wide, 0.37 * k.deep);
            for (int c = 0; c < 2; ++c) for (int j = 0; j < first_; ++j) { const auto& m = found[c][j]; at_[c][j] = std::max (1, (int) (std::max (0.0, m.far - near) / 343.0 * fs_)); tall_[c][j] = (float) (near / m.far * std::pow (k.hard, m.hits) * (m.hits & 1 ? -1.0 : 1.0)); power[c] += tall_[c][j] * tall_[c][j]; }
        }
        else if (k.shape == Shape::round)
        {
            // Under a dome sound runs along polygons: n walls in m times round. The late ones gather at the diameter and its multiples.
            for (int m = 1; m <= 2; ++m) for (int walls = 2 * m; walls <= 2 * m + 11 && first_ < kFirst; ++walls, ++first_)
                for (int c = 0; c < 2; ++c) { const double far = 2.0 * k.wide * walls * std::sin (kPi * m / walls) * (1.0 + (c == 0 ? 0.013 : -0.017) * (walls % 3 - 1)) * (1.0 + 0.03 * dice.next()); at_[c][first_] = std::max (1, (int) (0.55 * far / 343.0 * fs_)); tall_[c][first_] = (float) (std::pow (k.hard, walls) * (walls & 1 ? -1.0 : 1.0)); power[c] += tall_[c][first_] * tall_[c][first_]; }
        }
        for (int c = 0; c < 2; ++c) for (int j = 0; j < first_; ++j) tall_[c][j] = (float) (tall_[c][j] * k.early / std::sqrt (std::max (power[c], 1.0e-9)));
        soak_ = (float) (1.0 - std::exp (-2.0 * kPi * std::min (k.earlyHz, 0.45 * fs_) / fs_)); double sum[2] {};
        for (int c = 0; c < 2; ++c) for (int j = 0; j < kRow; ++j) { const double t = (j + 0.5 + 0.45 * dice.next()) / kRow; row_[c][j] = (int) (0.001 * k.rise * t * fs_); high_[c][j] = (float) (std::sqrt (t) * (dice.next() < 0.0 ? -1.0 : 1.0)); sum[c] += high_[c][j] * high_[c][j]; }
        for (int c = 0; c < 2; ++c) for (float& h : high_[c]) h /= (float) std::sqrt (sum[c]);
    }
    void aim (bool now) noexcept
    {
        const int type = change_.program(); const Kind& k = kKinds[type]; const double t = seconds(); wait_.set (choice (waitP) == 1 ? 52.0 : 6.0, now); tilt_.set (1.5 * (value (toneP) - 5.0) + k.colour, now); tail_.aim (t, k.low, k.high, k.highHz, now); bands_.aim (t, now); octave_.set (12.0, 12.0, now);
        holds_ = (int) ((0.060 * std::pow (14.0, 0.1 * value (decayP))) * fs_); static constexpr double even[12] { 0.78, 0.97, 0.33, 1.25, 1.10, 1.32, 0.78, 0.57, 1.07, 0.98, 0.52, 1.00 }; trim (even[type]);
        trails (isOn (trailsP), type == gate ? 1.2 : type == ambient ? 0.5 + t : (type == shimmer ? 2.6 : 1.1) * t + 0.4);
        for (int b = 0; b < kBands; ++b) show (b, type == spring || type == print ? bands_.lasts (kBandHz[b]) : tail_.decay (kBandHz[b]));
    }
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); clear(); furnish(); aim (true); }
        const int type = change_.program(); const Kind& k = kKinds[type]; tail_.tick(); bands_.tick(); tilt_.tick(); drift_.tick(); octave_.tick(); turn_.tick();
        for (int j = 0; j < Needles::K; ++j) tail_.sway (j, 0.001 * k.sway * fs_ * drift_.at (j)); follow_.set (std::clamp (-13.0 + 0.45 * (ear_.db() + 44.0), -13.0, 3.0)); follow_.tick();
        if (type == mod) for (int v = 0; v < 6; ++v) movedStep_[v] = (fs_ * (0.0125 + 0.0023 * turn_.at (v / 3.0 + (v > 2 ? 0.17 : 0.0))) - moved_[v]) / kGrid;
        door_.store (type == gate ? (float) std::max (-60.0, dsp::gainToDb (gate_)) : 0.0f, std::memory_order_relaxed);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int type = change_.program(); const Kind& k = kKinds[type]; float x[2][kGrid], y[2][kGrid] {}, z[2][kGrid]; ear_.listen (l, r, n);
        for (int i = 0; i < n; ++i) { x[0][i] = (float) thin_[0].high (l[i]); x[1][i] = (float) thin_[1].high (r[i]); } wait_.process (x[0], x[1], n);
        if (type == spring || type == print) for (int i = 0; i < n; ++i) { bands_.process (x[0][i], x[1][i], outL[i], outR[i]); }
        else
        {
            for (int c = 0; c < 2; ++c) { front_[c].write (x[c], n); for (int j = 0; j < first_; ++j) addScaled (y[c], front_[c].stretch (at_[c][j], n), tall_[c][j], n); for (int i = 0; i < n; ++i) { soft_[c] = settled (soft_[c] + soak_ * (y[c][i] - soft_[c])); y[c][i] = soft_[c]; } }
            for (int c = 0; c < 2; ++c) { if (k.rise > 0.0) { for (int i = 0; i < n; ++i) z[c][i] = 0.0f; for (int j = 0; j < kRow; ++j) addScaled (z[c], front_[c].stretch (row_[c][j], n), high_[c][j], n); } else std::copy (x[c], x[c] + n, z[c]); }
            if (type == shimmer) { float u[2][kGrid]; back_.read (u[0], u[1], n); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) z[c][i] = 0.75f * z[c][i] + 0.62f * u[c][i]; }
            tail_.process (z[0], z[1], outL, outR, n);
            if (type == shimmer) { float u[2][kGrid]; std::copy (outL, outL + n, u[0]); std::copy (outR, outR + n, u[1]); octave_.process (u[0], u[1], n); keeper_.process (u[0], u[1], n); back_.write (u[1], u[0], n); }
            const auto late = (float) k.tail; for (int i = 0; i < n; ++i) { outL[i] = late * outL[i] + y[0][i]; outR[i] = late * outR[i] + y[1][i]; }
            if (type == mod) for (int i = 0; i < n; ++i)
            {
                float* const side[2] { &outL[i], &outR[i] }; for (int c = 0; c < 2; ++c) { voice_[c].write (*side[c]); float s = 0.0f; for (int v = 0; v < 3; ++v) { double& at = moved_[3 * c + v]; s += voice_[c].read (at); at += movedStep_[3 * c + v]; } *side[c] = 0.62f * *side[c] + 0.48f * s; }
            }
            if (type == lofi)
            {
                // Eight bits on a curve that gives soft sounds more of them, as a telephone does.
                const auto word = [] (float v) { const float a = std::min (std::abs (v), 1.0f), c = std::log1p (60.0f * a) / 4.1108739f, q = std::floor (127.0f * c + 0.5f) / 127.0f; return std::copysign ((std::exp (4.1108739f * q) - 1.0f) / 60.0f, v); };
                float a[kGrid], b[kGrid]; std::copy (outL, outL + n, a); std::copy (outR, outR + n, b); slow_.process (a, b, outL, outR, n, [&] (float p, float q, float& u, float& v) { u = word (1.6f * p); v = word (1.6f * q); });
                for (int i = 0; i < n; ++i) { outL[i] = (float) box_[0].process (outL[i]); outR[i] = (float) box_[1].process (outR[i]); }
            }
            if (type == gate) for (int i = 0; i < n; ++i)
            {
                peak_ = std::max (peak_ * fall_, std::max (std::abs (x[0][i]), std::abs (x[1][i]))); if (peak_ > 0.0080f) open_ = holds_; else if (open_ > 0) --open_;
                const float to = open_ > 0 ? 1.0f : 0.0f; gate_ = settled (gate_ + (to > gate_ ? 4.0f : 1.0f) * near_ * (to - gate_)); outL[i] *= gate_; outR[i] *= gate_;
            }
        }
        if (type == print) for (int i = 0; i < n; ++i) { const float g = (float) std::exp2 (follow_.next() / 6.0206f); outL[i] *= g; outR[i] *= g; }
        tilt_.process (outL, outR, n); change_.process (outL, outR, n);
    }

private:
    Needles tail_; Bands bands_; Roll front_[2]; PreDelay wait_; Tilt tilt_; Change change_; Drift<Needles::K> drift_; SlowClock slow_; boutique::Shifter octave_; boutique::Keeper keeper_; boutique::Behind back_; boutique::Ear ear_; Glide follow_; Line voice_[2]; Turn turn_;
    dsp::OnePole thin_[2]; dsp::Biquad box_[2]; int at_[2][kFirst] {}, row_[2][kRow] {}, first_ = 0, holds_ = 0, open_ = 0; float tall_[2][kFirst] {}, high_[2][kRow] {}, soft_[2] {}, soak_ = 1.0f, peak_ = 0.0f, gate_ = 0.0f, near_ = 0.01f, fall_ = 0.99f; double moved_[6] {}, movedStep_[6] {};
    std::atomic<float> door_ { 0.0f };
};
} // namespace

void addGrandFoyer (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.grand-foyer"; i.name = "Grand Foyer"; i.reference = "TC Electronic Hall of Fame Reverb";
    i.note = "FX Level, Decay, Tone, the two places of Pre-Delay and all ten types of the selector, each after its description in the manual. The dry sound always passes at its full level, as printed, unless Kill Dry takes it out; Direct Level is added for the one Mix. TonePrint is what the pedal comes with, "
             "a spring that follows the playing; Shimmer is the type of the second version. How the maker works it out is not public: first reflections from a shape and a size and a field beside them follow its racks, the field itself, the seconds and the 6 and 52 ms of Pre-Delay are ours.";
    i.params = { icon::percent ("level", "FX Level", 45.0f), icon::knob ("decay", "Decay", 4.5f), icon::knob ("tone", "Tone", 5.0f), choices ("predelay", "Pre-Delay", { "Short", "Long" }, 0),
                 choices ("type", "Reverb Type", { "Room", "Hall", "Spring", "Plate", "Church", "Mod", "LoFi", "Tile", "Ambient", "Gate", "TonePrint", "Shimmer (version 2)" }, 1), icon::toggle ("killdry", "Kill Dry", false), icon::tailSwitch(), icon::percent ("direct", "Direct Level", 100.0f) };
    addBlock<GrandFoyer> (r, i);
}
} // namespace mr::reverb
