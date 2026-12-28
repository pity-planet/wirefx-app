// Warm Room: a room of six walls, and every wall hears every other one.
//
// On each wall sits a node, at the place where the first reflection between player and
// listener happens. Thirty delays join the nodes, as long as the ways between them; a node
// scatters what comes in from five sides back to the same five, without loss. So the first
// reflections are right, the second ones nearly, and the rest turns into the tail.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class SixWalls : public own::Engine
{
public:
    static constexpr const char* kOwn[4] { "size" };
    static constexpr Curve kCurve { 0.45, 1.15, 200.0, 0.55, 3500.0 };
    static constexpr double kDepth = 0.1, kRate = 0.5, kLonger = 1.0, kLate = 0.06;
    using Point = std::array<double, 3>;

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, l = 0.0f, r = 0.0f, came[6][6];
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], dense_);
            for (int c = 0; c < 2; ++c) source_[c].push (x[c]);
            for (int a = 0; a < 6; ++a) for (int b = 0; b < 6; ++b) if (a != b) came[b][a] = loss_[a][b].run (way_[a][b].read());
            for (int b = 0; b < 6; ++b)
            {
                float from = is_.reach[b] * (float) source_[b & 1].tap (is_.sent[b]); if (age_ < 1.0f) from = (1.0f - age_) * was_.reach[b] * (float) source_[b & 1].tap (was_.sent[b]) + age_ * from;
                float sum = 0.0f;
                for (int a = 0; a < 6; ++a) if (a != b) { came[b][a] += 0.5f * from; sum += came[b][a]; }
                sum *= 0.4f;
                for (int a = 0; a < 6; ++a) if (a != b) way_[b][a].push (sum - came[b][a]);
                node_[b].push (sum);
                for (int c = 0; c < 2; ++c) { float h = is_.near[c][b] * (float) node_[b].tap (is_.heard[c][b]); if (age_ < 1.0f) h = (1.0f - age_) * was_.near[c][b] * (float) node_[b].tap (was_.heard[c][b]) + age_ * h; (c == 0 ? l : r) += h; }
            }
            if (age_ < 1.0f) age_ = std::min (1.0f, age_ + (float) (1.0 / (0.030 * fs_)));
            for (int c = 0; c < 2; ++c) { float& y = c == 0 ? l : r; y = after_[c].pass (y, 0.6f); }
            outL[i] = l; outR[i] = r;
        }
    }

protected:
    void build() override
    {
        for (int s = 0; s < 2; ++s) survey (s);
        for (int a = 0; a < 6; ++a) for (int b = 0; b < 6; ++b) if (a != b) add (way_[a][b], ways_[0][a][b], (a + 2 * b) % 3 == 0 ? 0.12 : 0.0, ways_[1][a][b] / ways_[0][a][b]);
        for (int c = 0; c < 2; ++c) { add (entry_[c][0], c ? 2.3 : 2.1); add (entry_[c][1], c ? 3.1 : 3.7); add (after_[c], c ? 4.3 : 5.9); source_[c].prepare ((int) (0.05 * fs_)); }
        for (auto& d : node_) d.prepare ((int) (0.05 * fs_));
    }
    void empty() noexcept override { for (auto& a : loss_) for (auto& f : a) f.clear(); for (auto& d : source_) d.reset(); for (auto& d : node_) d.reset(); room_ = -1; }
    void design() noexcept override
    {
        // The other room comes up beside the first.
        const int s = now_.own[0] >= 0.5 ? 1 : 0; if (room_ != s) { was_ = is_; age_ = room_ < 0 ? 1.0f : 0.0f; room_ = s; }
        size_t slot = 0; double mean = 0.0;
        for (int a = 0; a < 6; ++a) for (int b = 0; b < 6; ++b) if (a != b) { length (slot++, ways_[s][a][b]); mean += ways_[s][a][b] / 30.0; }
        fit (4.0 * mean);
        for (int a = 0; a < 6; ++a) for (int b = 0; b < 6; ++b) if (a != b) lose (loss_[a][b], ways_[s][a][b]);
        for (int b = 0; b < 6; ++b)
        {
            is_.sent[b] = (int) (0.001 * from_[s][b] * fs_); is_.reach[b] = (float) (6.0 / (3.0 + from_[s][b]));
            for (int c = 0; c < 2; ++c) { is_.heard[c][b] = (int) (0.001 * to_[s][c][b] * fs_); is_.near[c][b] = (b % 3 == 1 + c ? -1.0f : 1.0f) * (float) (2.6 / (2.0 + to_[s][c][b])); }
        }
        dense_ = (float) denser (0.0, 0.62, now_.density); even (2.95, mean);
    }

private:
    static double apart (const Point& a, const Point& b) noexcept { return 1000.0 / 343.0 * std::sqrt ((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
    // Where the first reflections fall, and all ways in ms, for a small and a large room.
    void survey (int s) noexcept
    {
        static constexpr Point size[2] { { 4.7, 3.6, 2.5 }, { 8.3, 6.1, 3.3 } }, player[2] { { 1.4, 1.1, 1.2 }, { 2.3, 1.9, 1.2 } }, ear[2] { { 3.2, 2.2, 1.5 }, { 5.7, 3.8, 1.6 } };
        std::array<Point, 6> at {};
        for (int w = 0; w < 6; ++w)
        {
            const auto axis = (size_t) (w / 2); const double plane = w % 2 ? size[s][axis] : 0.0;
            Point image = player[s]; image[axis] = 2.0 * plane - image[axis];
            const double t = (plane - image[axis]) / (ear[s][axis] - image[axis]);
            for (size_t k = 0; k < 3; ++k) at[(size_t) w][k] = image[k] + t * (ear[s][k] - image[k]);
        }
        const Point ears[2] { { ear[s][0], ear[s][1] - 0.35, ear[s][2] }, { ear[s][0] + 0.2, ear[s][1] + 0.35, ear[s][2] } };
        for (size_t a = 0; a < 6; ++a)
        {
            from_[s][a] = apart (player[s], at[a]); for (int c = 0; c < 2; ++c) to_[s][c][a] = apart (ears[c], at[a]);
            // A way back that is a little longer than the way there keeps the two from ringing as one.
            for (size_t b = 0; b < 6; ++b) if (a != b) ways_[s][a][b] = std::max (1.2, apart (at[a], at[b]) * (a < b ? 1.31 : 1.47) + 0.83 * (double) ((a * 5 + b * 3) % 7));
        }
    }
    own::Line way_[6][6], entry_[2][2], after_[2];
    own::Loss loss_[6][6];
    std::array<dsp::DelayLine, 2> source_;
    std::array<dsp::DelayLine, 6> node_;
    double ways_[2][6][6] {}, from_[2][6] {}, to_[2][2][6] {};
    struct Seats { int sent[6] {}, heard[2][6] {}; float reach[6] {}, near[2][6] {}; };
    Seats is_, was_; float age_ = 1.0f, dense_ = 0.5f; int room_ = -1;
};
} // namespace

void addWarmRoom (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.warm-room"; i.name = "Warm Room"; i.reference = "BOSS GT-1000 ROOM1 and ROOM2, GX-100 ROOM, ROOM S and ROOM L";
    i.note = "Follows the published controls, ranges and description. Six walls scatter the sound to each other over the true distances of a small and a large room of our choice.";
    i.params = { knob::time (0.8f), effectLevel (36), tone(), density (6), preDelay (200, 0), modDepth (10), choices ("size", "Size", { "Small", "Large" }, 0), modRate() };
    studioRest (i.params);
    addBlock<own::Panel<SixWalls>> (r, i);
}
} // namespace mr::reverb
