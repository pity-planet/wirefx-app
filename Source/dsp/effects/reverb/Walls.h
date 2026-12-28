#pragma once
// Rooms with walls: where first reflections come from, how late and how loud.
//
// Reflection   image sources of a box-shaped room up to third order
// Reflections  a set of them as taps on a delay line, one set per side
// WallRoom     six points on the walls that scatter sound to each other through the
//              true distances between them; first reflections come out exact

#include "Loops.h"
#include "Parts.h"

namespace mr::reverb
{
constexpr double kSoundSpeed = 343.0;        // m/s
using Point = std::array<double, 3>;
inline double distance (const Point& a, const Point& b) noexcept { return std::hypot (a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

struct Room
{
    Point size, source;
    std::array<Point, 2> mic;                // left, right
    std::array<double, 6> absorption;        // energy share taken at 1 kHz by x = 0, x = end, y = 0, y = end, floor, ceiling
};

struct Reflection
{
    double ms = 0.0, gain = 0.0;             // after and against the direct sound
    int order = 0;
    std::array<double, 6> travel {};         // metres longer per metre a wall moves outwards
};

// The strongest `keep` reflections of one receiver and in any case one from every wall,
// in the order of arrival.
std::vector<Reflection> reflectionsOf (const Room&, int side, int keep);

// Absorption at 1 kHz of common surfaces, from published tables.
namespace surface
{
constexpr double concrete = 0.02, plaster = 0.04, wood = 0.07, panel = 0.17, carpet = 0.70, seats = 0.65, tile = 0.02,
                 brick = 0.04, gypsum = 0.04, acousticTile = 0.75, paintedBlock = 0.07, curtain = 0.75;
constexpr double mixed (double a, double b, double shareOfB) { return a + (b - a) * shareOfB; }
}

// A read between samples at a fixed place: x[t - whole - 2 .. t - whole + 1], oldest first.
struct FixedRead
{
    int whole = 1;
    float w[4] { 0.0f, 0.0f, 1.0f, 0.0f };
    void aim (double samples, double gain) noexcept
    {
        const double d = std::max (1.0, samples);
        whole = (int) d;
        const double f = d - whole;          // third-order Lagrange around the place
        w[3] = (float) (gain * -f * (f - 1.0) * (f - 2.0) / 6.0);
        w[2] = (float) (gain * (f + 1.0) * (f - 1.0) * (f - 2.0) / 2.0);
        w[1] = (float) (gain * -(f + 1.0) * f * (f - 2.0) / 2.0);
        w[0] = (float) (gain * (f + 1.0) * f * (f - 1.0) / 6.0);
    }
};

// Taps on the input. Each one is read between the samples and passes a gentle
// low-pass per wall it has touched.
class Reflections
{
public:
    void prepare (double fs, const Room& room, int keep, double wallHz)
    {
        fs_ = fs;
        double longest = 0.0;
        for (int c = 0; c < 2; ++c)
        {
            taps_[c] = reflectionsOf (room, c, keep);
            for (const auto& t : taps_[c]) longest = std::max (longest, t.ms);
        }
        allocate (longest);
        softening_ = wallHz > 0.0;
        for (auto& stage : wall_) stage.set (fs, softening_ ? wallHz : 1000.0);
        still();
    }
    // Reflections that are written down instead of computed, in ms and gain.
    void prepare (double fs, const std::array<std::vector<Reflection>, 2>& taps)
    {
        fs_ = fs;
        double longest = 0.0;
        for (int c = 0; c < 2; ++c) { taps_[c] = taps[(size_t) c]; for (const auto& t : taps_[c]) longest = std::max (longest, t.ms); }
        allocate (longest);
        softening_ = false;
        still();
    }
    void clear() noexcept
    {
        since_ = kGrid;
        for (auto& h : history_) std::fill (h.begin(), h.end(), 0.0f);
        for (auto& stage : wall_) stage.clear();
        at_ = 0;
    }
    // Takes over what `other` has heard. Only the set that sounds is kept up to date; one
    // that comes in would otherwise start with what was played when it was last in use.
    void follow (const Reflections& other) noexcept
    {
        const uint32_t n = std::min (mask_, other.mask_) + 1;
        for (int c = 0; c < 2; ++c)
        {
            auto& h = history_[c]; const auto& from = other.history_[c];
            std::fill (h.begin(), h.end(), 0.0f);
            for (uint32_t k = 1; k <= n; ++k)
            {
                const uint32_t p = (at_ - k) & mask_;
                h[p] = from[(other.at_ - k) & other.mask_];
                if (p < kGrid + 4) h[p + mask_ + 1] = h[p];
            }
        }
        wall_ = other.wall_;
    }
    const std::vector<Reflection>& taps (int side) const noexcept { return taps_[side]; }

    // A decay shorter than the usual one means walls that take more: the later a
    // reflection, the more of it goes, at the same rate as in the tail.
    void fade (const Curve& now, const Curve& listed) noexcept
    {
        // Between the middle and the treble, which is over sooner.
        const double decay = now.mid * std::sqrt (std::min (1.0, now.high)), usual = listed.mid * std::sqrt (std::min (1.0, listed.high));
        for (int c = 0; c < 2; ++c) for (size_t i = 0; i < taps_[c].size(); ++i)
            left_[c][i] = decay < usual ? std::pow (10.0, -0.003 * taps_[c][i].ms * (1.0 / decay - 1.0 / usual)) : 1.0;
        move ({});
    }
    // Moves the walls, in metres. Every tap follows the walls it has touched.
    // Call it once per grid step; the taps get there in small steps.
    void move (const std::array<double, 6>& walls) noexcept
    {
        for (int c = 0; c < 2; ++c) before_[c] = points_[c]; // equal sizes: no allocation
        since_ = 0; moving_ = true;
        for (int c = 0; c < 2; ++c) for (size_t i = 0; i < taps_[c].size(); ++i)
        {
            double metres = 0.0;
            for (size_t w = 0; w < 6; ++w) metres += taps_[c][i].travel[w] * walls[w];
            points_[c][i].aim ((0.001 * taps_[c][i].ms + metres / kSoundSpeed) * fs_, taps_[c][i].gain * left_[c][i]);
        }
    }

    // Adds the taps to `out`. `second` gets those from `from` on once more, without the
    // low-pass: the feed of a tail that belongs to the same room.
    void process (const float* const in[2], float* const out[2], int n, float gain, float* const second[2] = nullptr, size_t from = 0) noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            float* const h = history_[c].data();
            for (int i = 0; i < n; ++i)
            {
                const uint32_t p = (at_ + (uint32_t) i) & mask_;
                h[p] = in[c][i];
                if (p < kGrid + 4) h[p + mask_ + 1] = in[c][i]; // a chunk may run past the end
            }
            float order[3][kGrid] {}, late[kGrid] {};
            for (size_t k = 0; k < points_[c].size(); ++k)
            {
                const FixedRead& p = points_[c][k];
                float* const __restrict to = order[std::clamp (taps_[c][k].order, 1, 3) - 1];
                float y[kGrid] {};
                const float* const d = h + ((at_ - (uint32_t) p.whole - 2) & mask_);
                for (int m = 0; m < 4; ++m) addScaled (y, d + m, p.w[m], n);
                if (moving_ && since_ < kGrid)
                {
                    const FixedRead& q = before_[c][k];
                    const float* const e = h + ((at_ - (uint32_t) q.whole - 2) & mask_);
                    for (int i = 0; i < n; ++i)
                    {
                        const float old = q.w[0] * e[i] + q.w[1] * e[i + 1] + q.w[2] * e[i + 2] + q.w[3] * e[i + 3];
                        y[i] = old + (y[i] - old) * (float) (since_ + i + 1) * (1.0f / kGrid);
                    }
                }
                for (int i = 0; i < n; ++i) to[i] += y[i];
                if (second != nullptr && k >= from) for (int i = 0; i < n; ++i) late[i] += y[i];
            }
            for (int i = 0; i < n; ++i)
            {
                float y = order[2][i];
                if (softening_) { y = wall_[2].low (c, y) + order[1][i]; y = wall_[1].low (c, y) + order[0][i]; y = wall_[0].low (c, y); }
                else y += order[1][i] + order[0][i];
                out[c][i] += gain * y;
                if (second != nullptr) second[c][i] += late[i];
            }
        }
        at_ += (uint32_t) n; since_ = std::min (since_ + n, kGrid);
    }

private:
    void allocate (double longestMs)
    {
        int size = 64;
        while (size < (int) (0.001 * (longestMs + 2.0) * fs_) + 2 * kGrid) size <<= 1;
        mask_ = (uint32_t) size - 1;
        for (auto& h : history_) h.assign ((size_t) size + kGrid + 4, 0.0f);
        for (int c = 0; c < 2; ++c) { points_[c].resize (taps_[c].size()); before_[c].resize (taps_[c].size()); left_[c].assign (taps_[c].size(), 1.0); }
        at_ = 0; since_ = 0; moving_ = false;
    }
    void still() noexcept { for (int c = 0; c < 2; ++c) for (size_t i = 0; i < taps_[c].size(); ++i) points_[c][i].aim (0.001 * taps_[c][i].ms * fs_, taps_[c][i].gain); }

    double fs_ = 48000.0;
    std::vector<Reflection> taps_[2];
    std::vector<FixedRead> points_[2], before_[2];
    std::vector<double> left_[2];            // after `fade`
    std::vector<float> history_[2];
    uint32_t mask_ = 63, at_ = 0;
    std::array<Corner, 3> wall_;
    int since_ = 0;
    bool softening_ = false, moving_ = false;
};

// The scattering room. Between every two of the six wall points run two delays, one
// each way. A point adds up what arrives from the five others and hands back 2/5 of
// the sum minus what came from there, which keeps the energy. Losses sit in the
// delays, so the decay is known, and the first reflections have their computed gain.
struct RoomSet
{
    Room room;
    std::array<int, 15> pairs;               // samples at 48 kHz for 0-1, 0-2 ... 4-5
    int longest() const noexcept { return *std::max_element (pairs.begin(), pairs.end()); }
    double seconds() const noexcept { int s = 0; for (int p : pairs) s += 2 * p; return s / 48000.0; }
    double size (double decay, double usual) const noexcept { return sizeFor (decay, usual, longest() / 48000.0, seconds()); }
};

class WallRoom
{
public:
    static constexpr int kPorts = 30;
    void prepare (double fs, int longest, double maxScale, double swayMs);
    void reset() noexcept;
    void place (const RoomSet&) noexcept;    // source and receivers; only while nothing sounds
    void design (const RoomSet&, const Decay&, double usual, double scale, bool nextLarger, bool now, double peak) noexcept;
    bool busy() const noexcept { return morph_.busy(); }
    void sway (int which, float samples) noexcept { pairs_.sway (kMoving[which], samples); }
    // `plain` makes the first reflections, `smeared` is what the walls go on scattering.
    void process (float plain, float smeared, float& l, float& r) noexcept;
    const Balance& balance() const noexcept { return sum_; }
    static std::array<Point, 6> wallPoints (const Room&) noexcept;
private:
    static constexpr int kMoving[3] { 2, 12, 22 };   // one way of the pairs 1, 6 and 11

    DelayBank<kPorts> pairs_;
    LossBank<kPorts> loss_;
    DelayBank<6> points_;                    // pressure at the wall points, on its way to the receivers
    DelayBank<2> source_;                    // plain and smeared
    dsp::Svf still_;                         // a closed room answers an offset as it answers a tone, only much louder: none gets in
    std::array<int, 6> toWall_ {};
    std::array<float, 6> strength_ {}, late_ {}, left_ {}, leftGoal_ {};
    std::array<std::array<FixedRead, 6>, 2> toMic_ {};
    Balance sum_;
    Morph morph_;
    double fs_ = 48000.0;
};
} // namespace mr::reverb
