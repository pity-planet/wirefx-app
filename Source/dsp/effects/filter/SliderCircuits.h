#pragma once
// Two graphic equalisers of the same idea: one amplifier, sliders between its two
// inputs, and from every wiper a series resonance to ground. At the feedback side the
// resonance raises the gain, at the source side it takes from the signal.
//
//   in - R - p            p, m: the amplifier's inputs, o: its output
//   m - R - o             every slider: p - a - wiper - b - m, wiper - resonance - ground
//
// A resonance has two memories and, after the trapezoidal rule, looks like a conductance G
// towards a voltage e that comes from the past. That leaves two unknowns for the whole
// circuit, p and m, however many bands there are. While the amplifier works they are
// equal; when its output stands at a rail, two linear equations give them.

#include "FilterDsp.h"

#include <array>

namespace mr::filter
{
constexpr double kSliderOhms = 50.0e3;

template <int Bands>
class SliderStage
{
public:
    // Coil, capacitor and resistor in series.
    void setCoil (int k, double ohms, double henries, double farads, double sampleRate) noexcept
    {
        const double l = 2.0 * sampleRate * henries, c = 0.5 / (sampleRate * farads);
        g_[(size_t) k] = 1.0 / (ohms + l + c); reach_[(size_t) k] = -1.0;
        x1_[(size_t) k] = 2.0 * c; y0_[(size_t) k] = -1.0; y1_[(size_t) k] = 2.0 * l;
    }
    // The coil made from a follower: capacitor from the wiper to a, a second one from a to
    // b, b through `ohms` to ground, the follower drives a from b through `loss`. Without
    // the second capacitor: just the first one and the loss.
    void setGyrator (int k, double loss, double ohms, double first, double second, double sampleRate) noexcept
    {
        const double z1 = 0.5 / (sampleRate * first), z2 = second > 0.0 ? 0.5 / (sampleRate * second) : 0.0;
        const double part = second > 0.0 ? 1.0 / (loss + z2) : 0.0, share = 2.0 * z2 * part;
        g_[(size_t) k] = 1.0 / (z1 + (second > 0.0 ? (z2 + ohms) * loss * part : loss));
        reach_[(size_t) k] = (loss - ohms) * part;
        x1_[(size_t) k] = 2.0 * z1; y0_[(size_t) k] = 1.0 - share; y1_[(size_t) k] = share * loss;
    }
    // Source and feedback resistor, and the limits of the output around its place at rest.
    void setAmplifier (double ohms, double low, double high) noexcept { r_ = ohms; middle_ = 0.5 * (low + high); rail_ = { 0.5 * (high - low), 0.6 }; }
    // Position 0: wiper at the source side, full cut. 1: at the feedback side, full boost.
    void setSlider (int k, double position) noexcept
    {
        const double p = std::clamp (position, 0.0, 1.0);
        a_[(size_t) k] = 1.0 / (kSliderOhms * p + 1.0); b_[(size_t) k] = 1.0 / (kSliderOhms * (1.0 - p) + 1.0);
        stale_ = true;
    }
    void reset() noexcept { x_.fill (0.0); y_.fill (0.0); }

    double process (double in) noexcept
    {
        if (stale_) gather();
        double fromP = 0.0, fromM = 0.0;
        std::array<double, Bands> e;
        for (size_t k = 0; k < Bands; ++k)
        {
            e[k] = x_[k] + reach_[k] * y_[k];
            fromP += ap_[k] * e[k]; fromM += bp_[k] * e[k];
        }
        const double source = in / r_ + fromP;
        double p = source * alone_, m = p;
        const double free = m + r_ * (m * (mm_ - pm_) - fromM);
        double out = middle_ + rail_ (free - middle_);
        if (out != free)
        {
            // At the rail the two inputs come apart.
            const double feedback = out / r_ + fromM;
            p = (source * mmr_ + feedback * pm_) * both_; m = (feedback * ppr_ + source * pm_) * both_;
        }
        else out = free;
        for (size_t k = 0; k < Bands; ++k)
        {
            const double i = g_[k] * (d_[k] * (a_[k] * p + b_[k] * m + g_[k] * e[k]) - e[k]);
            x_[k] += x1_[k] * i; y_[k] = y0_[k] * y_[k] + y1_[k] * i;
        }
        return out;
    }

private:
    void gather() noexcept
    {
        double pp = 0.0; pm_ = mm_ = 0.0;
        for (size_t k = 0; k < Bands; ++k)
        {
            d_[k] = 1.0 / (a_[k] + b_[k] + g_[k]);
            pp += a_[k] * (1.0 - a_[k] * d_[k]); pm_ += a_[k] * b_[k] * d_[k]; mm_ += b_[k] * (1.0 - b_[k] * d_[k]);
            ap_[k] = a_[k] * d_[k] * g_[k]; bp_[k] = b_[k] * d_[k] * g_[k];
        }
        ppr_ = 1.0 / r_ + pp; mmr_ = 1.0 / r_ + mm_;
        alone_ = 1.0 / (ppr_ - pm_); both_ = 1.0 / (ppr_ * mmr_ - pm_ * pm_);
        stale_ = false;
    }
    using Row = std::array<double, Bands>;
    Row a_ {}, b_ {}, d_ {}, ap_ {}, bp_ {};            // conductances of the sliders and what follows from them
    Row g_ {}, reach_ {}, x1_ {}, y0_ {}, y1_ {};       // the resonances
    Row x_ {}, y_ {};                                   // their memories
    Rail rail_;
    double r_ = 1.0, middle_ = 0.0, pm_ = 0.0, mm_ = 0.0, ppr_ = 1.0, mmr_ = 1.0, alone_ = 1.0, both_ = 1.0;
    bool stale_ = true;
};

// --- ten bands with coils made from followers --------------------------------------------
struct GyratorParts { double first, second, ohms; };
constexpr int kGyratorBands = 10;
constexpr GyratorParts kGyrators[kGyratorBands] {
    { 4.7e-6, 100.0e-9, 100.0e3 }, { 2.2e-6, 47.0e-9, 120.0e3 }, { 1.0e-6, 33.0e-9, 100.0e3 }, { 680.0e-9, 15.0e-9, 91.0e3 }, { 330.0e-9, 10.0e-9, 68.0e3 },
    { 150.0e-9, 6.8e-9, 51.0e3 }, { 68.0e-9, 4.7e-9, 43.0e3 }, { 33.0e-9, 3.3e-9, 33.0e3 }, { 22.0e-9, 1.5e-9, 27.0e3 }, { 22.0e-9, 0.0, 0.0 } };

inline void buildGyratorTen (SliderStage<kGyratorBands>& s, double sampleRate) noexcept
{
    for (int k = 0; k < kGyratorBands; ++k) s.setGyrator (k, 470.0, kGyrators[k].ohms, kGyrators[k].first, kGyrators[k].second, sampleRate);
    s.setAmplifier (2.4e3, -13.5, 13.5);                // 15 V supplies
}

// --- five bands with real coils ------------------------------------------------------------
struct CoilParts { double ohms, henries, farads, winding; };
constexpr int kCoilBands = 5;
constexpr CoilParts kCoils[kCoilBands] { { 470.0, 1.0, 3.3e-6, 15.0 }, { 470.0, 0.39, 0.47e-6, 5.0 }, { 470.0, 0.22, 0.22e-6, 4.0 }, { 1000.0, 0.068, 0.15e-6, 2.0 }, { 1000.0, 0.033, 33.0e-9, 1.0 } };
// The drawing does not give the winding resistances; these are a parts dealer's for the original coils.
constexpr double kCoilSupply = -23.0;
constexpr double kCoilBase = kCoilSupply * 1.0e6 / (1.0e6 + 470.0e3), kCoilRest = kCoilBase + 1.2; // follower's base; two junctions above it, the amplifier

inline void buildCoilFive (SliderStage<kCoilBands>& s, double sampleRate) noexcept
{
    for (int k = 0; k < kCoilBands; ++k) s.setCoil (k, kCoils[k].ohms + kCoils[k].winding, kCoils[k].henries, kCoils[k].farads, sampleRate);
    // Three transistors between 0 and -23 V, resting near -14 V.
    s.setAmplifier (3.3e3, kCoilSupply + 0.5 - kCoilRest, -0.2 - kCoilRest);
}
} // namespace mr::filter
