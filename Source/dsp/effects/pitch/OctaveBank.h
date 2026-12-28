#pragma once
// Octaves for chords, without a window and without a detector.
//
// The input runs through about a hundred narrow complex band-pass filters. In a
// narrow band there is hardly ever more than one partial, and for a single partial
// an octave is exact arithmetic: doubling the phase of the complex sample gives the
// octave above, halving it the octave below, and the size stays what it was.
//
// Every band also knows where its partial really lies, from the phase the last pole
// adds, averaged over the beats with its neighbours. That gives three things: the band's
// own error in size and phase can be taken back exactly; neighbours share a partial in
// parts that add up to one; and a band that only sees a partial from afar keeps quiet,
// which is what holds the notes of a chord apart.
//
// Half a phase has two signs. Each band keeps the one that turns least, and bands
// that share a partial are brought to the same one.
//
// The lower bands run at a quarter of the sample rate and the upper ones at the full
// rate; both arrive with the same small delay.
//
// Nothing here is claimed to be how a commercial octave pedal works.

#include "PitchBlock.h"
#include "Simd.h"

#include <array>

namespace mr::pitch
{
class OctaveBank
{
public:
    static constexpr int kPoles = 3, kTierSize = 128, kMost = 2 * kTierSize;
    enum Voice { down1 = 1, down2 = 2, up1 = 4, up2 = 8, plain = 16 };
    enum { numVoices = 5 };
    using Out = std::array<double, numVoices>;          // in the order of Voice
    struct Partial { double hertz; double level; int band; };

    void prepare (double sampleRate, double highest = 5000.0);   // no bands above `highest`
    void reset() noexcept;
    // A voice that is switched on fades in once its delay lines hold nothing but itself.
    void setVoices (int mask) noexcept
    {
        for (size_t v = 0; v < numVoices; ++v) if ((mask & ~voices_ & (1 << v)) != 0) { wait_[v] = kUpTaps + extra_; open_[v] = 0.0; }
        voices_ = mask;
    }
    Out  process (double x) noexcept;

    int    bands() const noexcept                { return tiers_[0].count + tiers_[1].count; }
    double centre (int band) const noexcept      { const auto [t, i] = at (band); return t->centre[i]; }
    // Share of a band in all voices, reached within a few milliseconds.
    void   setGate (int band, double g) noexcept { tiers_[(size_t) (band >= tiers_[0].count ? 1 : 0)].gateGoal[at (band).second] = (float) g; }
    void   snapGates() noexcept                  { for (auto& t : tiers_) t.gate = t.gateGoal; }
    // The partials that sound now, from low to high. Meant for a call every few milliseconds.
    int    partials (Partial* out, int most, double floorDb) const noexcept;
    // Delay of a voice at a frequency, in samples.
    double delayAt (double hertz) const noexcept { return kPoles * fs_ / (2.0 * kPi * halfWidth (hertz)) + extra_; }
    // The part of it that does not come from the bands: `plain` is the input this many
    // samples late, less what the gates hold back.
    int    extraDelay() const noexcept           { return extra_; }
    static double halfWidth (double hertz) noexcept { return 17.0 * std::pow (1.0 + std::pow (hertz / 500.0, 2.5), 0.4); }

private:
    using Lane = std::array<float, kTierSize>;
    struct alignas (32) Tier
    {
        Lane poleR {}, poleI {}, feed {}, toOffset {}, toLeft {}, toRight {}, calm {};
        Lane re[kPoles] {}, im[kPoles] {}, means[8] {};  // averages: two poles each of four products
        Lane half1R {}, half1I {}, half2R {}, half2I {}, share {}, size {}, offset {}, gate {}, gateGoal {};
        std::array<double, kTierSize> centre {};
        int count = 0, tick = 0, interval = 16;
        float glide = 0.01f;
    };
    std::pair<const Tier*, size_t> at (int band) const noexcept
    {
        return band < tiers_[0].count ? std::pair { &tiers_[0], (size_t) band } : std::pair { &tiers_[1], (size_t) (band - tiers_[0].count) };
    }
    static void build (Tier& t, double rate, double first, double last);
    Out  run (Tier& t, double x) noexcept;
    static void align (Tier& t, Lane& re, Lane& im) noexcept;
    static bool opposed (const Tier& a, size_t i, const Lane& ar, const Lane& ai, const Tier& b, size_t j, const Lane& br, const Lane& bi) noexcept;
    void alignTiers() noexcept;

    static constexpr int kDivide = 4, kDownTaps = 16, kUpTaps = 48;
    double fs_ = 48000.0;
    int voices_ = down1, count_ = 0, extra_ = 0, place_ = 0;
    std::array<Tier, 2> tiers_;
    std::array<float, kDownTaps> downKernel_ {}, downLine_ {};
    std::array<float, kUpTaps> upKernel_ {};
    std::array<std::array<float, kUpTaps / kDivide>, numVoices> slow_ {};
    std::array<std::array<float, 64>, numVoices> late_ {};
    std::array<int, numVoices> wait_ {};
    std::array<double, numVoices> open_ {};
    double fade_ = 0.007;
};
} // namespace mr::pitch
