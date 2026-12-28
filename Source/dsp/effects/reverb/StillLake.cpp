// Still Lake: a reverb that is kept going by a summing amplifier. Every delay hears itself, and all of them hear the
// sum of all, turned over: A x (own - two thirds of the sum). It is the network of the maker's patent, US 8204240, with its
// numbers: three delays of 87.5, 66.7 and 50 ms, two poles after Bessel at 13.6 kHz in front of each, one gain A for all of them,
// a triangle of 1 Hz that moves the middle one, the input at the first, a half of it at the second and nothing at the third, the ears at the
// second and the third.
//   in > (+) > two poles > smear > delay -+-> ears            the smear, three all-passes per delay, is ours: the patent lets
//         ^--- A (own - 2/3 sum) <--------+                   the first tenths of a second stay thin, the pedal does not sound so
// Behind it a tone control that is a straight line through 500 Hz, so many decibels for each octave.
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

// A slope without a corner: six pairs of pole and zero, evenly laid out over the range, make a line of any steepness.
class Slope
{
public:
    void prepare (double fs) noexcept { fs_ = fs; steep_.prepare (fs, 40.0); clear(); }
    void clear() noexcept { for (auto& c : z_) for (float& s : c) s = 0.0f; }
    void set (double dbPerOctave, bool now) noexcept { steep_.set (dbPerOctave); if (now) { steep_.snap(); tune(); } }
    void tick() noexcept { const bool moving = ! steep_.resting(); steep_.tick(); if (moving) tune(); }
    void process (float* l, float* r, int n) noexcept
    {
        float* const side[2] { l, r };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i)
        {
            float x = level_ * side[c][i];
            for (int k = 0; k < K; ++k) { const float y = b0_[k] * x + z_[c][k]; z_[c][k] = settled (b1_[k] * x - a1_[k] * y); x = y; }
            side[c][i] = x;
        }
    }
private:
    static constexpr int K = 6;
    void tune() noexcept
    {
        const double apart = std::pow (3.0, -steep_.end() / 6.0206); double at500 = 1.0, pole = 50.0;
        for (int k = 0; k < K; ++k, pole *= 3.0)
        {
            const double p = std::min (pole, 0.46 * fs_), z = std::min (pole * apart, 0.47 * fs_), up = 1.0 / std::tan (kPi * z / fs_), down = 1.0 / std::tan (kPi * p / fs_);
            b0_[k] = (float) ((up + 1.0) / (down + 1.0)); b1_[k] = (float) ((1.0 - up) / (down + 1.0)); a1_[k] = (float) ((1.0 - down) / (down + 1.0));
            at500 *= std::hypot (1.0, 500.0 / z) / std::hypot (1.0, 500.0 / p);
        }
        level_ = (float) (1.0 / at500);
    }
    double fs_ = 48000.0; Glide steep_; float b0_[K] {}, b1_[K] {}, a1_[K] {}, z_[2][K] {}, level_ = 1.0f;
};

class StillLake : public ReverbBlock
{
public:
    enum Param { mixP, toneP, depthP, trailsP };
    using ReverbBlock::ReverbBlock;

protected:
    // kRound: a turn takes longer than its delay, because the smear holds on to a part of it.
    static constexpr double kT1 = 50.0, kThree[3] { 7.0 / 4.0 * kT1, 4.0 / 3.0 * kT1, kT1 }, kMean = (kThree[0] + kThree[1] + kThree[2]) / 3.0, kRound = 1.17;
    static constexpr std::array<double, 3> kSmear[3] { { 14.9, 8.3, 4.1 }, { 12.7, 7.1, 3.7 }, { 10.3, 5.9, 3.1 } };
    void build() override
    {
        for (int k = 0; k < 3; ++k)
        {
            line_[k].prepare (0.001 * kThree[k] * fs_ + 0.002 * fs_); smear_[k].prepare (fs_, kSmear[k]); poles_[k].lowpass (fs_, std::min (13600.0 * 1.2736, 0.45 * fs_), 0.57735);
            double inside = 0.0; for (double ms : kSmear[k]) inside += prime (0.001 * ms * fs_); place_[k] = std::max (24.0, std::round (0.001 * kThree[k] * fs_ - inside));
        }
        for (auto& e : ear_) e.lowpass (fs_, std::min (13250.0, 0.45 * fs_), 0.70710678);
        for (auto& t : thin_) t.set (fs_, 18.0);
        slope_.prepare (fs_); keep_.prepare (fs_, 30.0); dull_.prepare (fs_, 30.0);
    }
    void clear() noexcept override
    {
        for (int k = 0; k < 3; ++k) { line_[k].clear(); smear_[k].clear(); poles_[k].reset(); soft_[k] = 0.0f; } for (auto& e : ear_) e.reset(); for (auto& t : thin_) t.reset();
        slope_.clear(); turn_ = 0.0; sway_ = sweep_ = 0.0; at_ = place_[1];
    }
    void settings (bool now) noexcept override
    {
        // An even mixture stands at three o'clock: five sixths of the way, on a dial that turns 270 degrees.
        // Between its ends it runs like a potentiometer with a load on its wiper, so that the reverb is there at noon as well.
        const double x = 0.01 * value (mixP), m = x / (x + 5.0 * (1.0 - x)); levels (std::cos (0.5 * kPi * m), std::sin (0.5 * kPi * m));
        const double t = 0.02 * value (toneP) - 1.0; slope_.set (t < 0.0 ? 3.2 * t : 2.2 * t, now); aim (now);
    }
    double seconds() const noexcept { return 0.45 * std::pow (24.0, 0.01 * value (depthP)); }
    void aim (bool now) noexcept
    {
        const double t = seconds(), d = 0.01 * value (depthP);
        keep_.set (toGain (0.001 * kMean * kRound, t)); dull_.set (1.0 - std::exp (-2.0 * kPi * std::min (12500.0 * std::pow (0.36, d), 0.45 * fs_) / fs_)); if (now) { keep_.snap(); dull_.snap(); }
        trim (1.50 * evened (0.001 * kMean, t)); trails (isOn (trailsP), 1.15 * t + 0.2);
        for (int b = 0; b < kBands; ++b) { const double k = dull_.goal(), w = 2.0 * kPi * kBandHz[b] / fs_, x = 1.0 - (1.0 - k) * std::cos (w), y = (1.0 - k) * std::sin (w); show (b, decayOf (0.001 * kMean * kRound, keep_.goal() * k / std::hypot (x, y))); }
    }
    void tick() noexcept override
    {
        slope_.tick(); keep_.tick(); dull_.tick();
        at_ = place_[1] + sway_; const double before = sway_; turn_ += kGrid / fs_; turn_ -= std::floor (turn_); sway_ = 0.00042 * fs_ * (turn_ < 0.25 ? 4.0 * turn_ : turn_ < 0.75 ? 2.0 - 4.0 * turn_ : 4.0 * turn_ - 4.0); sweep_ = (sway_ - before) / kGrid;
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float a = keep_.next(), k = dull_.next(), x = (float) thin_[0].high (l[i]), y = (float) thin_[1].high (r[i]), in[3] { 0.7f * x + 0.3f * y, 0.5f * (0.3f * x + 0.7f * y), 0.0f };
            float v[3] { line_[0].at ((int) place_[0]), line_[1].read (std::max (4.0, at_)), line_[2].at ((int) place_[2]) }; at_ += sweep_;
            const float sum = (2.0f / 3.0f) * (v[0] + v[1] + v[2]);
            for (int c = 0; c < 3; ++c) { const float u = in[c] + a * (v[c] - sum), w = (float) poles_[c].process (u); soft_[c] = settled (soft_[c] + k * (w - soft_[c])); line_[c].write (smear_[c].process (soft_[c], 0.58f)); }
            outL[i] = 0.90f * (float) ear_[0].process (v[1]); outR[i] = 1.14f * (float) ear_[1].process (v[2]);
        }
        slope_.process (outL, outR, n);
    }

private:
    Line line_[3]; Chain<3> smear_[3]; dsp::Biquad poles_[3], ear_[2]; dsp::OnePole thin_[2]; Glide keep_, dull_; double place_[3] { 100.0, 100.0, 100.0 }, turn_ = 0.0, sway_ = 0.0, sweep_ = 0.0, at_ = 100.0; float soft_[3] {};
    Slope slope_;
};
} // namespace

void addStillLake (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.still-lake"; i.name = "Still Lake"; i.reference = "Neunaber Wet Reverberator";
    i.note = "Mix, Tone and Depth, and the reverb that the pedal began with, which its fifth version calls Original Wet: the network of the maker's patent, US 8204240, with its delays, filters and gains. The all-passes that make it dense at once are a guess. "
             "An even mixture stands at three o'clock and Tone turns around 500 Hz, as printed. The second reverb of the fifth version, W3T, is not in here: its network is not published. "
             "The seconds behind Depth and the course of Mix between these points are not printed and are ours. The pedal is mono; here left and right come from the two places the patent names for them.";
    i.params = { icon::percent ("mix", "Mix", 26.0f), icon::percent ("tone", "Tone", 50.0f), icon::percent ("depth", "Depth", 45.0f), icon::tailSwitch() };
    addBlock<StillLake> (r, i);
}
} // namespace mr::reverb
