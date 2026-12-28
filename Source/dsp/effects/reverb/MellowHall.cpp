// Mellow Hall: a hall that moves without ever bending a pitch.
//
//   in -> four long all-passes -> 6 delays, two heads each -> loss -> 2 all-passes -+
//                                   ^                                                |
//                                   +------ conference matrix <----------------------+
//
// Of the two heads of a delay only one is heard. The other one jumps to a new place near by
// and is then faded in, over and over, every delay in its own time. The matrix has an empty
// diagonal: nothing returns straight to where it came from, so no delay rings by itself.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class Conference : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 2.4, 1.3, 250.0, 0.3, 2800.0 };
    static constexpr double kDepth = 0.2, kRate = 0.5, kLonger = 1.0, kLate = 0.25;
    static constexpr double kLong[6] { 79.3, 92.9, 104.7, 117.1, 129.7, 143.9 }, kInner[6][2] { { 17.3, 31.9 }, { 23.7, 38.3 }, { 19.1, 41.3 }, { 27.1, 34.7 }, { 21.7, 44.9 }, { 25.3, 36.1 } },
                            kEntry[2][5] { { 7.1, 12.7, 21.9, 36.7, 49.1 }, { 7.7, 11.9, 23.3, 35.1, 51.7 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        static constexpr float matrix[6][6] { { 0, 1, 1, 1, 1, 1 }, { 1, 0, 1, -1, -1, 1 }, { 1, 1, 0, 1, -1, -1 }, { 1, -1, 1, 0, 1, -1 }, { 1, -1, -1, 1, 0, 1 }, { 1, 1, -1, -1, 1, 0 } };
        for (int i = 0; i < n; ++i)
        {
            float x[2] { soft_.low (0, xl[i]), soft_.low (1, xr[i]) }, v[6];
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], 0.6f);
            for (int k = 0; k < 6; ++k)
            {
                Heads& h = heads_[k]; h.share = std::clamp (h.share + h.step, 0.0f, 1.0f);
                const float a = (float) h.line.tap (h.at[0]), b = (float) h.line.tap (h.at[1]);
                v[k] = inner_[k][1].pass (inner_[k][0].pass (loss_[k].run (a + h.share * (b - a)), mesh_[0]), mesh_[1]);
            }
            outL[i] = 0.6f * (v[0] - v[2] + v[4]) + 0.35f * (inner_[1][1].tap (0.45f) - inner_[3][1].tap (0.6f));
            outR[i] = 0.6f * (v[1] - v[3] + v[5]) + 0.35f * (inner_[2][1].tap (0.55f) - inner_[4][1].tap (0.4f));
            for (int k = 0; k < 6; ++k)
            {
                float s = 0.0f; for (int j = 0; j < 6; ++j) s += matrix[k][j] * v[j];
                heads_[k].line.push (settled (0.4472136f * s + 0.57735f * (k % 4 < 2 ? 1.0f : -1.0f) * x[k & 1]));
            }
        }
    }

protected:
    void build() override
    {
        for (int k = 0; k < 6; ++k) { heads_[k].line.prepare ((int) (0.001 * (kLong[k] + 6.0) * fs_)); for (int j = 0; j < 2; ++j) add (inner_[k][j], kInner[k][j]); }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 5; ++k) add (entry_[c][k], kEntry[c][k]);
        soft_.set (fs_, 5500.0);
    }
    void empty() noexcept override
    {
        noise_ = dsp::Noise (0x3A11u); placed_ = false; soft_.clear(); for (auto& f : loss_) f.clear();
        for (int k = 0; k < 6; ++k) { Heads& h = heads_[k]; h.line.reset(); h.share = 0.0f; h.step = 0.0f; h.left = 20 + 90 * k; }
    }
    void design() noexcept override
    {
        fit (150.0); if (! placed_) for (int k = 0; k < 6; ++k) heads_[k].at[0] = heads_[k].at[1] = place (k, 0.0);
        for (int k = 0; k < 6; ++k) lose (loss_[k], kLong[k] + kInner[k][0] + kInner[k][1]);
        mesh_[0] = (float) denser (0.2, 0.6, now_.density); mesh_[1] = (float) denser (0.15, 0.5, now_.density); even (2.4, 170.0);
    }
    void move() noexcept override
    {
        placed_ = true;
        for (int k = 0; k < 6; ++k)
        {
            Heads& h = heads_[k];
            if (--h.left > 0) continue;
            const int silent = h.share <= 0.0f ? 1 : 0;
            const int to = place (k, now_.hold ? 0.0 : 1.9 * now_.depth * noise_.next());
            if (to == h.at[1 - silent]) { h.left = 200; continue; }
            // The fade takes a third of the time between two jumps.
            const double seconds = (0.75 + 0.3 * noise_.next()) / std::max (now_.rate, 0.05);
            h.at[silent] = to; h.step = (float) ((silent ? 1.0 : -1.0) / (std::max (0.02, 0.33 * seconds) * fs_)); h.left = (int) (seconds * fs_ / kGrid);
        }
    }

private:
    struct Heads { dsp::DelayLine line; int at[2] { 1, 1 }, left = 0; float share = 0.0f, step = 0.0f; };
    int place (int k, double ms) const noexcept { return std::max (1, (int) std::lround (0.001 * (kLong[k] * scale_ + ms) * fs_)); }
    Heads heads_[6];
    own::Line inner_[6][2], entry_[2][5];
    own::Loss loss_[6];
    Corner soft_;
    dsp::Noise noise_;
    float mesh_[2] { 0.6f, 0.5f };
    bool placed_ = false;
};
} // namespace

void addMellowHall (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.mellow-hall"; i.name = "Mellow Hall"; i.reference = "BOSS GT-1000 HALL2, GX-100 HALL M";
    i.note = "Follows the published controls, ranges and description of a mild hall. Its delays change places without a sound instead of bending the pitch; the structure is our own.";
    i.params = { knob::time (3.4f), effectLevel (40), tone(), density (6), preDelay (200, 10), modDepth (20), modRate() };
    studioRest (i.params);
    addBlock<own::Panel<Conference>> (r, i);
}
} // namespace mr::reverb
