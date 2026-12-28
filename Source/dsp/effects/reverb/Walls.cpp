#include "Walls.h"

namespace mr::reverb
{
std::vector<Reflection> reflectionsOf (const Room& room, int side, int keep)
{
    constexpr int kMost = 3;                 // walls touched
    const Point& mic = room.mic[(size_t) side];
    const double direct = distance (room.source, mic);
    std::array<double, 6> bounce {};
    for (size_t w = 0; w < 6; ++w) bounce[w] = std::sqrt (1.0 - room.absorption[w]);

    std::vector<Reflection> all;
    for (int nx = -kMost; nx <= kMost; ++nx) for (int ny = -kMost; ny <= kMost; ++ny) for (int nz = -kMost; nz <= kMost; ++nz)
        for (int flip = 0; flip < 8; ++flip)
        {
            const int cell[3] { nx, ny, nz };
            Reflection r;
            Point image {};
            r.gain = 1.0;
            std::array<int, 6> touched {};
            for (size_t a = 0; a < 3; ++a)
            {
                const int mirrored = (flip >> a) & 1;
                touched[2 * a] = std::abs (cell[a] - mirrored); touched[2 * a + 1] = std::abs (cell[a]);
                r.order += touched[2 * a] + touched[2 * a + 1];
                r.gain *= std::pow (bounce[2 * a], touched[2 * a]) * std::pow (bounce[2 * a + 1], touched[2 * a + 1]);
                image[a] = (1 - 2 * mirrored) * room.source[a] + 2.0 * cell[a] * room.size[a];
            }
            if (r.order < 1 || r.order > kMost) continue;
            const double length = distance (image, mic);
            r.ms = (length - direct) / kSoundSpeed * 1000.0;
            r.gain *= direct / length;
            // A wall that moves outwards by one metre takes each image it makes two metres with it.
            for (size_t a = 0; a < 3; ++a)
            {
                const double towards = std::abs (image[a] - mic[a]) / length;
                r.travel[2 * a] = 2.0 * touched[2 * a] * towards; r.travel[2 * a + 1] = 2.0 * touched[2 * a + 1] * towards;
            }
            all.push_back (r);
        }
    std::stable_sort (all.begin(), all.end(), [] (const auto& a, const auto& b) { return a.gain > b.gain; });
    // The six walls themselves are always part of it, however far away they are.
    size_t kept = 0;
    for (size_t i = 0; i < all.size(); ++i) if ((int) i < keep || all[i].order == 1) all[kept++] = all[i];
    all.resize (kept);
    std::stable_sort (all.begin(), all.end(), [] (const auto& a, const auto& b) { return a.ms < b.ms; });
    return all;
}

// Where the path source - wall - middle of the receivers touches each wall.
std::array<Point, 6> WallRoom::wallPoints (const Room& room) noexcept
{
    Point middle {};
    for (size_t a = 0; a < 3; ++a) middle[a] = 0.5 * (room.mic[0][a] + room.mic[1][a]);
    std::array<Point, 6> p {};
    for (size_t a = 0; a < 3; ++a) for (size_t far = 0; far < 2; ++far)
    {
        const double wall = far == 1 ? room.size[a] : 0.0;
        Point image = room.source;
        image[a] = 2.0 * wall - image[a];
        const double t = (wall - image[a]) / (middle[a] - image[a]);
        for (size_t i = 0; i < 3; ++i) p[2 * a + far][i] = image[i] + t * (middle[i] - image[i]);
    }
    return p;
}

void WallRoom::prepare (double fs, int longest, double maxScale, double swayMs)
{
    fs_ = fs;
    pairs_.prepare ((int) (longest / 48000.0 * fs * maxScale) + (int) (0.002 * swayMs * fs) + 200);
    pairs_.moving ({ kMoving[0], kMoving[1], kMoving[2] });
    points_.prepare ((int) (0.06 * fs)); source_.prepare ((int) (0.06 * fs));
    morph_.prepare (fs);
    still_.set (fs, 18.0, 0.70710678);        // half of the lowest tone of the smaller room
    reset();
}

void WallRoom::reset() noexcept { pairs_.reset(); loss_.reset(); points_.reset(); source_.reset(); still_.reset(); }

void WallRoom::place (const RoomSet& set) noexcept
{
    const Room& room = set.room;
    const auto wall = wallPoints (room);
    // The dry sound is the direct path, so its travel time is taken off: as much of it
    // as every wall allows on the way there, the rest on the way back.
    double nearest = 1.0e9;
    for (const auto& w : wall) nearest = std::min (nearest, distance (room.source, w));
    const double off = nearest - 2.0 / fs_ * kSoundSpeed;
    for (size_t i = 0; i < 6; ++i)
    {
        const double there = distance (room.source, wall[i]);
        toWall_[i] = std::max (1, (int) ((there - off) / kSoundSpeed * fs_));
        const double rest = (there - off) - toWall_[i] * kSoundSpeed / fs_;
        strength_[i] = (float) (nearest / there);
        late_[i] = (float) ((there + distance (wall[i], room.mic[0]) - distance (room.source, room.mic[0])) / kSoundSpeed);
        for (size_t c = 0; c < 2; ++c)
        {
            const double back = distance (wall[i], room.mic[c]), direct = distance (room.source, room.mic[c]);
            // One more: the points are read after they have been written.
            toMic_[c][i].aim (1.0 + std::max (1.0, (back + rest - (direct - off)) / kSoundSpeed * fs_),
                              std::sqrt (1.0 - room.absorption[i]) * direct / (there + back) / strength_[i]);
        }
    }
}

void WallRoom::design (const RoomSet& set, const Decay& decay, double usual, double scale, bool nextLarger, bool now, double peak) noexcept
{
    Primes primes (nextLarger);
    sum_ = {};
    for (size_t p = 0; p < 15; ++p)
    {
        const int d = primes.take (std::max (0.35e-3, set.pairs[p] / 48000.0 * scale) * fs_);
        for (int way = 0; way < 2; ++way)
        {
            const int lane = 2 * (int) p + way;
            const double lift = lane == kMoving[0] || lane == kMoving[1] || lane == kMoving[2] ? interpolationLoss (peak, fs_) : 0.0;
            pairs_.aim (lane, d);
            const LossGains g = decay.at (d / fs_, lift);
            loss_.set (lane, g);
            sum_.add (decay, d / fs_, g, lift);
        }
    }
    // With a decay shorter than the room's own its walls take more from the first
    // reflections as well.
    for (size_t i = 0; i < 6; ++i) leftGoal_[i] = (float) (decay.curve().mid < usual ? std::pow (10.0, -3.0 * late_[i] * (1.0 / decay.curve().mid - 1.0 / usual)) : 1.0);
    if (now) left_ = leftGoal_;
    if (now) { morph_.reset(); pairs_.arrive(); loss_.go (0); }
    else { morph_.start (pairs_.moves()); loss_.go (morph_.length()); }
}

void WallRoom::process (float plain, float smeared, float& l, float& r) noexcept
{
    // Lane 2p carries pair p from its lower to its higher point, lane 2p + 1 back.
    static constexpr int low[15]  { 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 3, 3, 4 };
    static constexpr int high[15] { 1, 2, 3, 4, 5, 2, 3, 4, 5, 3, 4, 5, 4, 5, 5 };
    alignas (32) float v[DelayBank<kPorts>::P] {};
    pairs_.read (v, morph_.place());
    loss_.process (v);

    alignas (32) float sum[8] {}, half[6], first[6];
    for (size_t i = 0; i < 6; ++i)
    {
        const float s = strength_[i] * source_.tap (1, toWall_[i]);
        half[i] = 0.5f * s; sum[i] = 5.0f * half[i];
        left_[i] += 0.002f * (leftGoal_[i] - left_[i]);
        first[i] = left_[i] * strength_[i] * source_.tap (0, toWall_[i]) - s;
    }
    const float in[2] { plain, (float) still_.process (smeared).high };
    source_.write (in);
    for (int p = 0; p < 15; ++p) { sum[high[p]] += v[2 * p]; sum[low[p]] += v[2 * p + 1]; }
    for (float& s : sum) s *= 0.4f;                       // the pressure at each point
    for (int p = 0; p < 15; ++p)
    {
        const float up = v[2 * p], down = v[2 * p + 1];
        v[2 * p]     = sum[low[p]]  - (down + half[low[p]]);
        v[2 * p + 1] = sum[high[p]] - (up + half[high[p]]);
    }
    pairs_.write (v);
    for (int i = 0; i < 6; ++i) sum[i] += first[i];       // what the receivers hear of the source itself is not smeared
    points_.write (sum);
    if (morph_.advance()) pairs_.arrive();

    float side[2] {};
    for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < 6; ++i)
    {
        const FixedRead& t = toMic_[c][i];
        for (int k = 0; k < 4; ++k) side[c] += t.w[k] * points_.tap ((int) i, t.whole + 2 - k);
    }
    l = side[0]; r = side[1];
}
} // namespace mr::reverb
