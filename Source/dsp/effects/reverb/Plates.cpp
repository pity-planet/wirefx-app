// Five sheets of steel. What tells them apart: one shows how treble outruns bass, one
// is neutral and changes its tension, one is two tanks that feed each other, one is a
// plain ring that is thick at once, one has short lines full of all-passes.
#include "HallSets.h"
#include "Sections.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

double longestDecay (const Curve& c) noexcept { return c.mid * std::max ({ 1.0, c.low, c.high }); }

// The way from the driver to the two pickups of a plate, 0.55 and 0.93 m of steel
// half a millimetre thick. First-order all-passes with corners an octave apart, their
// numbers fitted to the arrival time d / (2 sqrt (kappa w)) between 90 Hz and 11 kHz.
// The chains are cut into pieces that run side by side, each a sample behind the last.
class SheetPath
{
public:
    void prepare (double fs)
    {
        static constexpr int left[8] { 1, 3, 1, 1, 7, 4, 12, 8 }, right[8] { 1, 6, 0, 5, 8, 9, 19, 19 }; // at 63 Hz to 8 kHz
        for (int k = 0; k < kSteps; ++k) for (int i = 0; i < kLanes; ++i) { b_[k][i] = 1.0f; c_[k][i] = a_[k][i] = 0.0f; }
        const auto fill = [&] (const int* count, int lane)
        {
            int at = 0;
            for (int o = 0; o < 8; ++o) for (int n = 0; n < count[o]; ++n, ++at)
            {
                const double t = std::tan (kPi * 62.5 * (1 << o) / fs), a = (1.0 - t) / (1.0 + t);
                const int k = at % kSteps, i = lane + at / kSteps;
                b_[k][i] = (float) -a; c_[k][i] = 1.0f; a_[k][i] = (float) a;
            }
        };
        fill (left, 0); fill (right, kLeftLanes);
        for (auto& d : plain_) d.prepare ((int) (0.002 * fs) + 4);
        wait_[0] = std::max (0, (int) std::lround (0.00090 * fs) - (kLeftLanes - 1));
        wait_[1] = std::max (0, (int) std::lround (0.00141 * fs) - (kLanes - kLeftLanes - 1));
        clear();
    }
    void clear() noexcept { for (auto& z : z_) for (float& v : z) v = 0.0f; for (float& v : hand_) v = 0.0f; for (auto& d : plain_) d.reset(); }
    void process (float& l, float& r) noexcept
    {
        plain_[0].push (l); plain_[1].push (r);
        alignas (32) float x[kLanes];
        for (int i = 0; i < kLanes; ++i) x[i] = hand_[i];
        x[0] = (float) plain_[0].tap (wait_[0]); x[kLeftLanes] = (float) plain_[1].tap (wait_[1]);
        for (int k = 0; k < kSteps; ++k)
        {
            const float* const __restrict a = a_[k]; const float* const __restrict b = b_[k]; const float* const __restrict c = c_[k];
            float* const __restrict z = z_[k];
            for (int i = 0; i < kLanes; ++i) { const float y = b[i] * x[i] + z[i]; z[i] = settled (c[i] * x[i] + a[i] * y); x[i] = y; }
        }
        l = x[kLeftLanes - 1]; r = x[kLanes - 1];
        for (int i = kLanes - 1; i > 0; --i) hand_[i] = x[i - 1];
    }
private:
    static constexpr int kSteps = 14, kLanes = 8, kLeftLanes = 3;
    alignas (32) float a_[kSteps][kLanes] {};
    alignas (32) float b_[kSteps][kLanes] {};
    alignas (32) float c_[kSteps][kLanes] {};
    alignas (32) float z_[kSteps][kLanes] {};
    alignas (32) float hand_[kLanes] {};
    std::array<dsp::DelayLine, 2> plain_;
    int wait_[2] {};
};

// --- Twin Loop ---------------------------------------------------------------------------------
// Two tanks in a figure of eight. Each side listens mostly to the tank opposite.
class TwinLoop : public ReverbBlock
{
public:
    enum { decayP, modulationP, rateP, mixP, predelayP, dampingP, lowcutP, highcutP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr DiffuserSet<4> kEntry { { 211, 149, 571, 419 }, { 0.75, 0.75, 0.625, 0.625 } };
    static constexpr TankSet kTanks
    {
        { { { 1013, 1249 }, { 467, 587 } } }, { { { 2267, 2549 }, { 929, 809 } } }, { 4373, 4657 }, { 3793, 3413 }, 0.65, 0.5,
        { { { 418, 3408, 1584, 2448, 2064, 542, 1296 }, { 571, 3984, 1392, 1776, 2736, 821, 446 } } }
    };
    static constexpr Curve kCurve { 2.5, 1.0, 250.0, 0.45, 4500.0 };

protected:
    void build() override
    {
        section_.prepare (fs_); mellow_.set (fs_, 9000.0);
        diffuser_.prepare (fs_, kEntry);
        tanks_.prepare (fs_, kTanks, 1.1, kSwayMs);
        for (auto& t : turn_) t.prepare (fs_);
        depth_.prepare (fs_, 60.0);
    }
    void clear() noexcept override { section_.clear(); mellow_.clear(); diffuser_.reset(); tanks_.reset(); for (auto& t : turn_) t.reset(); }
    void settings (bool now) noexcept override
    {
        section_.set (*this, { predelayP, lowcutP, highcutP }, now);
        mix (value (mixP), LineSection::gain (value (levelP)));
        diffuser_.density (kEntry, 1.0, now);
        turn_[0].rate (value (rateP)); turn_[1].rate (1.13 * value (rateP));
        depth_.set (0.01 * value (modulationP) * kSwayMs * 0.001 * fs_); if (now) depth_.snap();
        curve_ = kCurve; curve_.mid = value (decayP); curve_.highHz = value (dampingP);
        trails (isOn (trailsP), longestDecay (curve_) + 0.001 * value (predelayP) + 0.08);
        due_ = true;
        if (now) design (true);
    }
    void tick() noexcept override
    {
        section_.tick(); diffuser_.tick(); tanks_.tick(); depth_.tick();
        for (auto& t : turn_) t.tick();
        for (int k = 0; k < 2; ++k) for (int t = 0; t < 2; ++t) tanks_.early (k).delay.sway (t, depth_.end() * (float) turn_[(size_t) t].at (0.25 * t + 0.5 * k));
        if (due_ && ! tanks_.busy() && ! diffuser_.busy()) design (false);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float xl[kGrid], xr[kGrid];
        section_.in (l, r, xl, xr, n);
        for (int i = 0; i < n; ++i)
        {
            float a = mellow_.low (0, xl[i]), b = mellow_.low (1, xr[i]);
            diffuser_.process (a, b);
            tanks_.process (a, b, tanks_.handover (1), tanks_.handover (0), a, b);
            outL[i] = a; outR[i] = b;
        }
        section_.out (outL, outR, n);
    }

private:
    static constexpr double kSwayMs = 0.6, kGain = 0.408;
    void design (bool now) noexcept
    {
        due_ = false;
        const Plan plan (curve_, fs_, kTanks.size (curve_.mid, kCurve.mid));
        Primes primes;
        diffuser_.design (kEntry, plan, primes, now);
        tanks_.design (kTanks, plan, primes, now, 2, depth_.goal());
        for (int b = 0; b < kBands; ++b) show (b, tanks_.balance().decay (b));
        trim (kGain * evened (curve_.mid, kCurve.mid));
    }
    LineSection section_;
    Corner mellow_;
    Diffuser<4> diffuser_;
    TankPair tanks_;
    std::array<Turn, 2> turn_;
    Glide depth_;
    Curve curve_;
    bool due_ = false;
};

} // namespace

void addTwinLoop (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.twin-loop"; i.name = "Twin Loop"; i.reference = "Line 6 Helix Double Tank";
    i.note = "The original algorithm is closed and its ranges are unpublished. Follows its controls and the published idea of two tanks in a figure of eight. All delays, gains and taps are our own; Damping is an addition.";
    i.params = { decay (0.5f, 20, 3.2f), percent ("modulation", "Modulation", 35), logParam ("rate", "Rate", Unit::hertz, 0.05f, 4, 0.9f, true), knob::mix (35), predelay (0, 250, 0), damping (4500),
                 outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<TwinLoop> (r, i);
}
} // namespace mr::reverb
