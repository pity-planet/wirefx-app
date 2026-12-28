#pragma once
// What the vocal blocks share: parameters kept inside their ranges, glides that
// come to rest, the gain curves, the detector for hiss and a few filters.
//
// A microphone is one channel, copied to both sides. Blocks compute it once and
// copy the result (class Twin). Detectors listen to both sides together, so one
// gain serves both and the stereo picture stays where it is.

#include "../../core/Dsp.h"
#include "../../core/Effect.h"

#include <atomic>
#include <cassert>
#include <utility>

namespace mr::vocal
{
using dsp::kPi;
constexpr double kButterworth = 0.70710678118654752;
constexpr double kButterworth4[2] { 0.54119610014619698, 1.30656296487637653 };
constexpr double kButterworth8[4] { 0.50979557910415917, 0.60134488693504528, 0.89997622313641570, 2.56291544774150618 };
constexpr int kControlStep = 16;            // samples between two sets of filter coefficients

// Decibels. exp() is quicker than pow(), and exp (0) is exactly 1.
inline double gainOf (double db) noexcept   { return std::exp (0.11512925464970228 * db); }
inline double levelOf (double power) noexcept { return 10.0 * std::log10 (power + 1.0e-12); } // power as a mean square
inline double onePole (double ms, double rate) noexcept { return 1.0 - std::exp (-1000.0 / (std::max (ms, 1.0e-3) * rate)); }

// --- parameters -------------------------------------------------------------------
// Holds the values of all parameters. A new block has its defaults, so it works
// before anybody has called setParameter().
class ParamBlock : public Effect
{
public:
    explicit ParamBlock (const EffectInfo& info)
    {
        for (const auto& p : info.params) params_.push_back ({ p.min, p.max, p.def });
    }

    void setParameter (int index, float wanted) noexcept final
    {
        if (index < 0 || index >= (int) params_.size()) return;
        Param& p = params_[(size_t) index];
        const float v = wanted > p.min ? (wanted < p.max ? wanted : p.max) : p.min; // NaN ends at the minimum
        if (v == p.value) return;
        p.value = v;
        update (index);
    }

protected:
    virtual void update (int index) noexcept = 0;   // value (index) has changed

    void updateAll() noexcept { for (int i = 0; i < (int) params_.size(); ++i) update (i); }
    double value (int index) const noexcept  { return params_[(size_t) index].value; }
    int    choice (int index) const noexcept { return (int) std::lround (params_[(size_t) index].value); }
    bool   isOn (int index) const noexcept   { return params_[(size_t) index].value >= 0.5f; }
    bool   atMin (int index) const noexcept  { const Param& p = params_[(size_t) index]; return p.value <= p.min + 1.0e-5f * (p.max - p.min); }

private:
    struct Param { float min, max, value; };
    std::vector<Param> params_;
};

template <typename T>
void addBlock (Registry& r, EffectInfo info)
{
    info.category = "Vocal";
    [[maybe_unused]] const bool added = r.add ({ info, [info] { return std::make_unique<T> (info); } });
    assert (added); // the id is taken
}

inline ParamSpec dial (std::string id, std::string name, Unit unit, float min, float max, float def, float skew = 1.0f)
{
    return { std::move (id), std::move (name), unit, min, max, def, skew, {}, false };
}
inline ParamSpec choiceParam (std::string id, std::string name, std::vector<std::string> choices, int def)
{
    const float last = (float) choices.size() - 1.0f;
    return { std::move (id), std::move (name), Unit::choice, 0.0f, last, (float) def, 1.0f, std::move (choices), false };
}
inline ParamSpec switchParam (std::string id, std::string name, bool on)
{
    return { std::move (id), std::move (name), Unit::onOff, 0.0f, 1.0f, on ? 1.0f : 0.0f, 1.0f, {}, false };
}

// --- movement ---------------------------------------------------------------------
// Exponential glide that rests exactly on its target once it is close enough.
class Ease
{
public:
    void prepare (double rate, double ms) noexcept { coef_ = onePole (ms, rate); }
    void set (double target) noexcept { if (target != target_) { target_ = target; moving_ = true; } }
    void snap() noexcept              { value_ = target_; moving_ = false; }
    void snap (double v) noexcept     { target_ = v; snap(); }
    bool moving() const noexcept      { return moving_; }
    double value() const noexcept     { return value_; }
    double target() const noexcept    { return target_; }
    double next() noexcept
    {
        if (moving_)
        {
            value_ += coef_ * (target_ - value_);
            if (std::abs (target_ - value_) <= 1.0e-6 * (1.0 + std::abs (target_))) snap();
        }
        return value_;
    }

private:
    double coef_ = 1.0, value_ = 0.0, target_ = 0.0;
    bool moving_ = false;
};

// Straight line from one control step to the next.
class Ramp
{
public:
    void snap (double v) noexcept          { value_ = target_ = v; left_ = 0; }
    void to (double target, int steps) noexcept
    {
        if (target == target_ && left_ == 0) return;
        target_ = target; left_ = steps; step_ = (target - value_) / steps;
    }
    bool moving() const noexcept           { return left_ > 0; }
    double value() const noexcept          { return value_; }
    double next() noexcept
    {
        if (left_ > 0) { value_ += step_; if (--left_ == 0) value_ = target_; }
        return value_;
    }

private:
    double value_ = 0.0, target_ = 0.0, step_ = 0.0;
    int left_ = 0;
};

// Weights of a set of choices, always 1 together. A new choice fades in while the
// others fade out, also when it comes in the middle of the last change.
template <int N>
class Fade
{
public:
    void prepare (double rate, double ms) noexcept { step_ = 1000.0 / (ms * rate); }
    // True when the choice was silent until now and may be started afresh.
    bool set (int choice) noexcept
    {
        if (choice == target_) return false;
        const bool silent = now_[(size_t) choice] == 0.0;
        from_ = now_; target_ = choice; place_ = 0.0; moving_ = true;
        return silent;
    }
    void snap() noexcept { now_.fill (0.0); now_[(size_t) target_] = 1.0; moving_ = false; }
    bool moving() const noexcept               { return moving_; }
    double operator[] (int i) const noexcept   { return now_[(size_t) i]; }
    void tick() noexcept
    {
        if (! moving_) return;
        place_ += step_;
        if (place_ >= 1.0) { snap(); return; }
        for (int i = 0; i < N; ++i) { const double f = from_[(size_t) i]; now_[(size_t) i] = f + ((i == target_ ? 1.0 : 0.0) - f) * place_; }
    }

private:
    std::array<double, (size_t) N> now_ = first(), from_ = first();
    static constexpr std::array<double, (size_t) N> first() noexcept { std::array<double, (size_t) N> a {}; a[0] = 1.0; return a; }
    double step_ = 1.0, place_ = 0.0;
    int target_ = 0;
    bool moving_ = false;
};

// One NaN from a block before this one would stay in a filter or a mean until reset().
// It becomes silence, and nothing above +36 dBFS gets in.
inline float sane (float x) noexcept
{
    constexpr float most = 64.0f;
    return std::abs (x) <= most ? x : (x > most ? most : (x < -most ? -most : 0.0f));
}
inline void makeSane (float* x, int n) noexcept { std::transform (x, x + n, x, sane); }

// Says how many sides have to be computed. As long as both inputs have been the
// same since reset(), side 0 stands for both. `part` copies its state to side 1.
// Every block asks this first, so the input is made sane here.
class Twin
{
public:
    void reset() noexcept { one_ = true; }
    template <typename Fn>
    int sides (const Block& b, Fn&& part) noexcept
    {
        makeSane (b.left, b.numSamples); makeSane (b.right, b.numSamples);
        if (one_ && ! std::equal (b.left, b.left + b.numSamples, b.right)) { one_ = false; part(); }
        return one_ ? 1 : 2;
    }

private:
    bool one_ = true;
};

// --- curves -------------------------------------------------------------------------
// All of them give a reduction in dB, 0 or more.

// Above the threshold only 1 / ratio of the excess is left. `over` is level minus threshold.
inline double squeeze (double over, double ratio, double knee) noexcept
{
    const double slope = 1.0 - 1.0 / ratio, u = over + 0.5 * knee;
    if (u <= 0.0) return 0.0;
    return over < 0.5 * knee ? slope * u * u / (2.0 * knee) : slope * over;
}
// Below the threshold every dB becomes `ratio` dB. `under` is threshold minus level.
inline double expand (double under, double ratio, double knee) noexcept
{
    const double u = under + 0.5 * knee;
    if (u <= 0.0) return 0.0;
    return under < 0.5 * knee ? (ratio - 1.0) * u * u / (2.0 * knee) : (ratio - 1.0) * under;
}

namespace gate      { constexpr double knee = 6.0; }                 // Breath Keeper
namespace sibilance { constexpr double cornerRatio = 0.8, quiet = 1.0e-6, rise = 0.7; } // Sibilance Tamer: shelf corner / detector corner, -60 dBFS, ms
namespace peaks                                                     // Steady Voice, stage 1
{
constexpr double ratio = 5.0, knee = 4.0, fall = 10.0, attack = 0.8, release = 60.0;
inline double threshold (double percent) noexcept { return 2.0 - 0.25 * percent; }
}
namespace phrase                                                    // Steady Voice, stage 2
{
constexpr double ratio = 3.0, knee = 10.0, window = 10.0, attack = 15.0, quick = 80.0, slow = 900.0;
inline double threshold (double percent) noexcept { return -10.0 - 0.3 * percent; }
}
// Near the bottom of a dial the whole reduction fades, so that 0 is really off.
inline double strength (double percent) noexcept { return std::min (1.0, 0.1 * percent); }
// What both stages take from a sine of -18 dBFS rms.
inline double levellerMakeup (double amount, double peakPercent) noexcept
{
    constexpr double level = -18.0, crest = 3.0102999566398120;
    const double first = strength (peakPercent) * squeeze (level + crest - peaks::threshold (peakPercent), peaks::ratio, peaks::knee);
    return first + strength (amount) * squeeze (level - first - phrase::threshold (amount), phrase::ratio, phrase::knee);
}

// --- filters --------------------------------------------------------------------------
// State-variable high-pass whose coefficients come from outside: g = tan (pi f / fs),
// k = 1 / Q, d = 1 / (1 + g (g + k)).
struct CutSection
{
    double s1 = 0.0, s2 = 0.0;
    double high (double x, double g, double k, double d) noexcept
    {
        const double hp = (x - (g + k) * s1 - s2) * d, bp = g * hp + s1, lp = g * bp + s2;
        s1 = g * hp + bp; s2 = g * bp + lp;
        return hp;
    }
};

// Low cut of order 2 or 4 for a dial that switches it off at the bottom stop. The
// cutoff runs in straight lines between control steps; off and on fade in 10 ms.
template <int Sections>
class LowCut
{
public:
    void prepare (double fs) noexcept
    {
        fs_ = fs;
        pitch_.prepare (fs / kControlStep, 15.0);
        fade_.prepare (fs, 10.0);
    }
    void set (double hz, bool on) noexcept
    {
        const double p = std::log (hz);
        if (idle()) pitch_.snap (p); else pitch_.set (p);          // unheard: no need to travel
        if (fade_.set (on ? 1 : 0) && on) { for (auto& s : side_) s = {}; g_.snap (corner()); clock_ = 0; tune(); }
        dirty_ = true;
    }
    void reset() noexcept
    {
        pitch_.snap(); fade_.snap(); g_.snap (corner());
        for (auto& s : side_) s = {};
        clock_ = 0; dirty_ = false; tune();
    }
    void part() noexcept { side_[1] = side_[0]; }
    bool idle() const noexcept { return fade_[1] == 0.0 && ! fade_.moving(); }

    // Once per sample, before the sides.
    void tick() noexcept
    {
        if (idle()) return;
        if (clock_ == 0 && (dirty_ || pitch_.moving())) { pitch_.next(); g_.to (corner(), kControlStep); dirty_ = pitch_.moving(); }
        clock_ = (clock_ + 1) % kControlStep;
        fade_.tick();
        if (g_.moving()) { g_.next(); tune(); }
    }
    double process (int side, double x) noexcept
    {
        if (idle()) return x;
        double y = x;
        for (int i = 0; i < Sections; ++i) y = side_[(size_t) side][(size_t) i].high (y, g_.value(), k (i), d_[(size_t) i]);
        return x + fade_[1] * (y - x);
    }

private:
    static constexpr double k (int i) noexcept { return 1.0 / (Sections == 1 ? kButterworth : kButterworth4[i & 1]); }
    double corner() const noexcept { return std::tan (kPi * std::min (std::exp (pitch_.value()) / fs_, 0.49)); }
    void tune() noexcept { const double g = g_.value(); for (int i = 0; i < Sections; ++i) d_[(size_t) i] = 1.0 / (1.0 + g * (g + k (i))); }

    double fs_ = 48000.0;
    Ease pitch_;                            // logarithm of the frequency
    Fade<2> fade_;                          // 0: off, 1: on
    Ramp g_;
    std::array<double, (size_t) Sections> d_ {};
    std::array<std::array<CutSection, (size_t) Sections>, 2> side_ {};
    int clock_ = 0;
    bool dirty_ = false;
};

// High shelf that only takes away, Q 0.7071. Its gain may change every sample. With
// A = 10^(-reduction / 40) and g = tan (pi corner / fs) * sqrt (A); A = 1 is exactly
// the input.
struct SoftShelf
{
    double s1 = 0.0, s2 = 0.0;
    double process (double x, double a, double g) noexcept
    {
        constexpr double k = 1.4142135623730950;
        const double v3 = x - s2, v1 = (s1 + g * v3) / (1.0 + g * (g + k)), v2 = s2 + g * v1;
        s1 = 2.0 * v1 - s1; s2 = 2.0 * v2 - s2;
        return a * a * x + k * (1.0 - a) * a * v1 + (1.0 - a * a) * v2;
    }
};

// First-order high shelf H(s) = (G s + w) / (s + w) that keeps its analogue size near
// half the sample rate. With q(f) = f^2 / (f^2 + fc^2) the squared size is
// 1 + (G^2 - 1) q(f). The digital filter has it at 0, at a middle frequency and at
// fs / 2; that fixes the pole from the corner alone, whatever the gain is. So the
// output is the input plus `lift` times a fixed high-pass (1 - z) / (1 + a1 z), and
// low notes do not notice when the gain moves.
struct AirShelf
{
    struct State { double x = 0.0, high = 0.0; };
    double lift = 0.0, a1 = 0.0;
    void set (double fs, double corner, double db) noexcept
    {
        const double fm = std::min (corner, 0.25 * fs), sine = std::sin (kPi * fm / fs), p = sine * sine;
        const auto q = [corner] (double f) { return f * f / (f * f + corner * corner); };
        const double s = std::sqrt ((1.0 - p) * q (fm) / (p * (q (0.5 * fs) - q (fm))));
        a1 = (1.0 - s) / (1.0 + s);
        lift = 0.5 * (1.0 - a1) * (std::sqrt (1.0 + (gainOf (2.0 * db) - 1.0) * q (0.5 * fs)) - 1.0);
    }
    double process (double x, State& z) const noexcept
    {
        z.high = x - z.x - a1 * z.high;
        z.x = x;
        return x + lift * z.high;
    }
};

// --- hiss ---------------------------------------------------------------------------------
// How much a sound is made of hiss, 0 to 1, from the share of its power above 3 kHz.
// It works on chords as well; a test for periodicity would call every chord a consonant.
class HissDetector
{
public:
    void prepare (double fs) noexcept { for (auto& f : high_) f.highpass (fs, 3000.0, kButterworth); c_ = onePole (3.0, fs); reset(); }
    void reset() noexcept { for (auto& f : high_) f.reset(); part_ = whole_ = 0.0; }
    void part() noexcept  { high_[1] = high_[0]; }
    double process (const double* x, int sides) noexcept
    {
        double h = 0.0, w = 0.0;
        for (int s = 0; s < sides; ++s) { const double v = high_[(size_t) s].process (x[s]); h += v * v; w += x[s] * x[s]; }
        part_ += c_ * (h / sides - part_);
        whole_ += c_ * (w / sides - whole_);
        const double share = 10.0 * std::log10 ((part_ + 1.0e-13) / (whole_ + 1.0e-12));
        return std::clamp (0.2 * (share + 10.0), 0.0, 1.0);
    }

private:
    std::array<dsp::Biquad, 2> high_;
    double c_ = 1.0, part_ = 0.0, whole_ = 0.0;
};

// A number for the display, written by the audio thread and read by any other.
class Readout
{
public:
    void show (double v) noexcept      { v_.store ((float) v, std::memory_order_relaxed); }
    float read() const noexcept        { return v_.load (std::memory_order_relaxed); }

private:
    std::atomic<float> v_ { 0.0f };
};
} // namespace mr::vocal
