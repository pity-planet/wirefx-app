// Bright Sheet: two faces of a thin steel plate.
//
//   in -> four short all-passes -> face A: 4 delays -> stretch -> loss -> mix -> 4 all-passes -+
//                                    ^                                                          |
//                                    +-- 4 all-passes <- mix <- loss <- stretch <- 4 delays: face B
//
// Stretch: eight first-order all-passes in every way, which let low frequencies arrive
// later than high ones, as bending waves in steel do. Each pass smears a hit further.
#include "Panel.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class TwoFaces : public own::Engine
{
public:
    static constexpr const char* kOwn[4] {};
    static constexpr Curve kCurve { 2.1, 0.85, 250.0, 0.6, 7000.0 };
    static constexpr double kDepth = 0.2, kRate = 0.5, kLonger = 1.0, kLate = 0.1;
    static constexpr double kFace[8] { 33.7, 41.9, 49.3, 58.1, 37.3, 45.7, 53.9, 62.3 }, kBetween[8] { 7.9, 11.3, 15.1, 18.7, 9.7, 13.3, 16.9, 20.3 }, kEntry[2][4] { { 1.3, 2.9, 4.7, 7.3 }, { 1.7, 2.5, 5.3, 6.7 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }; alignas (32) float v[8];
            for (int c = 0; c < 2; ++c) for (auto& e : entry_[c]) x[c] = e.pass (x[c], dense_);
            for (int k = 0; k < 8; ++k) v[k] = face_[k].read();
            for (auto& z : z_) for (int k = 0; k < 8; ++k) { const float y = z[k] - stretch_ * v[k]; z[k] = settled (v[k] + stretch_ * y); v[k] = y; }
            const float l = v[0] - v[2] + v[5] - v[7] + 0.6f * (face_[1].tap (0.53f) - face_[6].tap (0.37f)), r = v[1] - v[3] + v[4] - v[6] + 0.6f * (face_[7].tap (0.47f) - face_[2].tap (0.41f));
            for (int k = 0; k < 8; ++k) v[k] = loss_[k].run (v[k]);
            hadamard<4> (v); hadamard<4> (v + 4);
            for (int k = 0; k < 8; ++k) face_[(k + 4) & 7].push (between_[k].pass (v[k], 0.5f) + 0.35355339f * (k & 2 ? -1.0f : 1.0f) * x[k & 1]);
            outL[i] = 0.5f * l; outR[i] = 0.5f * r;
        }
    }

protected:
    void build() override
    {
        for (int k = 0; k < 8; ++k) add (face_[k], kFace[k], 0.3);
        for (int k = 0; k < 8; ++k) add (between_[k], kBetween[k], k % 2 ? 0.0 : 0.15);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) add (entry_[c][k], kEntry[c][k]);
        const double t = std::tan (kPi * 1500.0 / fs_); stretch_ = (float) ((1.0 - t) / (1.0 + t));
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); for (auto& z : z_) for (float& v : z) v = 0.0f; }
    void design() noexcept override
    {
        fit (80.0); for (int k = 0; k < 8; ++k) lose (loss_[k], kFace[k] + kBetween[k] + 1.5);
        dense_ = (float) denser (0.1, 0.62, now_.density); even (3.5, 62.0);
    }

private:
    own::Line face_[8], between_[8], entry_[2][4];
    own::Loss loss_[8];
    alignas (32) float z_[8][8] {};
    float stretch_ = 0.7f, dense_ = 0.6f;
};
} // namespace

void addBrightSheet (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.bright-sheet"; i.name = "Bright Sheet"; i.reference = "BOSS GT-1000 and GX-100 PLATE";
    i.note = "Follows the published controls, ranges and description. Low notes travel more slowly than high ones, as in a steel plate; the structure is our own.";
    i.params = { knob::time (2.8f), effectLevel (35), tone(), density (8), preDelay (200, 0), modDepth (20), modRate() };
    studioRest (i.params);
    addBlock<own::Panel<TwoFaces>> (r, i);
}
} // namespace mr::reverb
