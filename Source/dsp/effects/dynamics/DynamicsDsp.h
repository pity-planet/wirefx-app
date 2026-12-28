#pragma once
// What the blocks of this family share: parameters kept inside their ranges,
// level detectors, gain computers, band splits and the frame around a circuit.

#include "../../core/CircuitEffect.h"
#include "Kernel.h"

#include <atomic>
#include <cassert>
#include <utility>

namespace mr::dynamics
{
using dsp::kPi;
constexpr double kButterworth = 0.70710678118654752;
constexpr double kSilence = 1.0e-9;         // -180 dBFS, the bottom of every level in dB
constexpr double kDbPerNeper = 8.685889638065036;

inline double toDb (double gain) noexcept   { return kDbPerNeper * std::log (std::max (gain, kSilence)); }
inline double fromDb (double db) noexcept   { return steadyExp (db / kDbPerNeper); }
// A float too small to be a normal number costs time in everything that follows.
// The supply of a pedal: a pick that comes through before the gain has fallen is rounded, not passed on at any height.
inline float toRails (double x) noexcept    { const double a = std::abs (x); return a < 0.8 ? (float) (a < 1.0e-20 ? 0.0 : x) : (float) std::copysign (0.8 + 0.25 * std::tanh ((a - 0.8) / 0.25), x); }
inline float toFloat (double x) noexcept    { return std::abs (x) < 1.0e-20 ? 0.0f : (float) x; }
// Oversampling asked for at 48 kHz. At 96 and 192 kHz the host already does part of it.
inline int factorFor (double fs, int at48) noexcept { return std::max (1, fs > 150000.0 ? at48 / 4 : (fs > 75000.0 ? at48 / 2 : at48)); }

// Exponential glide that comes to rest exactly on its target.
class Glide
{
public:
    void prepare (double fs, double ms) noexcept { k_ = 1.0 - std::exp (-1000.0 / (ms * fs)); }
    void set (double target) noexcept  { t_ = target; }
    void snap() noexcept               { v_ = t_; }
    bool moving() const noexcept       { return v_ != t_; }
    double value() const noexcept      { return v_; }
    double target() const noexcept     { return t_; }
    double next() noexcept
    {
        if (v_ != t_) { v_ += k_ * (t_ - v_); if (std::abs (t_ - v_) < 1.0e-6 * (1.0 + std::abs (t_))) v_ = t_; }
        return v_;
    }
private:
    double k_ = 1.0, v_ = 0.0, t_ = 0.0;
};

// Holds the values of all parameters and what the display shows. A new block has
// its defaults, so it works before anybody has called setParameter().
class DynBlock : public Effect
{
public:
    explicit DynBlock (const EffectInfo& info, const char* readoutText = "Gain reduction") : readoutName_ (readoutText)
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

    int numReadouts() const noexcept override                 { return 1 + shownBands_; }
    const char* readoutName (int i) const noexcept override
    {
        static constexpr const char* names[] { "Gain reduction, low", "Gain reduction, middle", "Gain reduction, high" };
        return i <= 0 ? readoutName_ : names[shownBands_ == 2 && i == 2 ? 2 : std::min (i, 3) - 1];
    }
    float readout (int i) const noexcept override             { return (i <= 0 ? shown_ : band_[(size_t) std::min (i, 3) - 1]).load (std::memory_order_relaxed); }

protected:
    virtual void update (int index) noexcept = 0;   // value (index) has changed

    void updateAll() noexcept { for (int i = 0; i < (int) params_.size(); ++i) update (i); }
    int    count() const noexcept            { return (int) params_.size(); }
    double value (int index) const noexcept  { return params_[(size_t) index].value; }
    int    choice (int index) const noexcept { return (int) std::lround (params_[(size_t) index].value); }
    bool   isOn (int index) const noexcept   { return params_[(size_t) index].value >= 0.5f; }
    bool   atMin (int index) const noexcept  { const Param& p = params_[(size_t) index]; return p.value <= p.min + 1.0e-5f * (p.max - p.min); }
    // Decibels, with the end of the travel as silence.
    double gainOrOff (int index) const noexcept { return atMin (index) ? 0.0 : dsp::dbToGain (value (index)); }
    void show (double x) noexcept            { shown_.store ((float) x, std::memory_order_relaxed); }
    // Several bands: said once in prepare(), then the most of them and each of its own.
    void hasBands (int n) noexcept           { shownBands_ = std::clamp (n, 0, 3); for (auto& b : band_) b.store (0.0f, std::memory_order_relaxed); }
    void show (double most, double low, double middle, double high = 0.0) noexcept
    {
        show (most); const double all[3] { low, middle, high };
        for (size_t i = 0; i < 3; ++i) band_[i].store ((float) all[i], std::memory_order_relaxed);
    }

private:
    struct Param { float min, max, value; };
    std::vector<Param> params_;
    const char* readoutName_;
    std::atomic<float> shown_ { 0.0f }, band_[3] {};
    int shownBands_ = 0;
};

template <typename T>
void addBlock (Registry& r, EffectInfo info)
{
    info.category = "Dynamics";
    [[maybe_unused]] const bool added = r.add ({ info, [info] { return std::make_unique<T> (info); } });
    assert (added); // the id is taken
}

// --- parameter descriptions -------------------------------------------------------
// The skew puts `centre` at the middle of the knob.
inline ParamSpec logParam (const char* id, const char* name, Unit unit, float min, float max, float def, float centre)
{
    ParamSpec p { id, name, unit, min, max, def };
    p.skew = (float) (std::log (0.5) / std::log ((centre - min) / (max - min)));
    if (unit == Unit::milliseconds) p.tempoSync = true;
    return p;
}
inline ParamSpec knob (const char* id, const char* name, float def)                                { return { id, name, Unit::none, 0.0f, 10.0f, def }; }
inline ParamSpec linear (const char* id, const char* name, Unit unit, float min, float max, float def)
{
    ParamSpec p { id, name, unit, min, max, def };
    p.tempoSync = unit == Unit::milliseconds;
    return p;
}
inline ParamSpec toggle (const char* id, const char* name, bool on)                                { return { id, name, Unit::onOff, 0.0f, 1.0f, on ? 1.0f : 0.0f }; }
inline ParamSpec choices (const char* id, const char* name, std::vector<std::string> list, int def)
{
    ParamSpec p { id, name, Unit::choice, 0.0f, (float) list.size() - 1.0f, (float) def };
    p.choices = std::move (list);
    return p;
}
inline ParamSpec mixParam()                                                                        { return linear ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f); }
inline ParamSpec sideLowCut()                                                                      { return logParam ("scHp", "Side chain low cut", Unit::hertz, 20.0f, 500.0f, 20.0f, 100.0f); }

// The eighteen ratio steps of the pedal-board effects, as the share that is taken away.
inline std::vector<std::string> ratioSteps() { return { "1:1", "1.2:1", "1.4:1", "1.6:1", "1.8:1", "2:1", "2.3:1", "2.6:1", "3:1", "3.5:1", "4:1", "5:1", "6:1", "8:1", "10:1", "12:1", "20:1", "INF:1" }; }
inline double ratioSlope (int step) noexcept
{
    constexpr double r[] { 1.0, 1.2, 1.4, 1.6, 1.8, 2.0, 2.3, 2.6, 3.0, 3.5, 4.0, 5.0, 6.0, 8.0, 10.0, 12.0, 20.0 };
    return step >= 17 ? 1.0 : 1.0 - 1.0 / r[(size_t) std::clamp (step, 0, 16)];
}

// --- detectors ----------------------------------------------------------------------
// Largest value of the last `window` samples, without looking at each of them again.
class SlidingMax
{
public:
    void prepare (int longest) { size_t n = 4; while ((int) n < longest + 2) n <<= 1; data_.assign (n, {}); mask_ = n - 1; setWindow (longest); reset(); }
    void setWindow (int samples) noexcept { window_ = std::clamp (samples, 1, (int) mask_); }
    void reset() noexcept                 { head_ = tail_ = 0; now_ = 0; }
    double process (double x) noexcept
    {
        ++now_;
        while (tail_ != head_ && data_[(tail_ - 1) & mask_].v <= x) --tail_;
        data_[tail_++ & mask_] = { x, now_ };
        while (now_ - data_[head_ & mask_].at >= (uint64_t) window_) ++head_;
        return data_[head_ & mask_].v;
    }
private:
    struct Item { double v = 0.0; uint64_t at = 0; };
    std::vector<Item> data_ = std::vector<Item> (4);
    size_t mask_ = 3, head_ = 0, tail_ = 0;
    uint64_t now_ = 0;
    int window_ = 1;
};

// Peak level in dB that does not ripple with the waveform, then a gain in dB that
// covers 63 % of a change in the attack or release time. The peak is held for a
// fifth of the release, at most `longestHold` ms, and the hold counts as part of
// the release: the knob gives the whole time.
class DbFollower
{
public:
    void prepare (double fs, double longestHoldMs = 12.0)
    {
        fs_ = fs; longest_ = longestHoldMs;
        hold_.prepare ((int) std::ceil (0.001 * longestHoldMs * fs) + 1);
        setTimes (5.0, 200.0); reset();
    }
    void setTimes (double attackMs, double releaseMs) noexcept
    {
        const double held = std::min (0.2 * releaseMs, longest_);
        hold_.setWindow ((int) std::lround (0.001 * held * fs_));
        up_ = 1.0 - std::exp (-1000.0 / (std::max (attackMs, 0.001) * fs_));
        down_ = 1.0 - std::exp (-1000.0 / (std::max (releaseMs - held, 0.001) * fs_));
    }
    void reset() noexcept { hold_.reset(); last_ = -1.0; db_ = -180.0; value_ = 0.0; }
    double levelDb (double magnitude) noexcept
    {
        const double peak = hold_.process (magnitude);
        if (peak != last_) { last_ = peak; db_ = toDb (peak); }
        return db_;
    }
    double follow (double reductionDb) noexcept
    {
        value_ += (reductionDb > value_ ? up_ : down_) * (reductionDb - value_);
        if (value_ < 1.0e-9) value_ = 0.0;
        return value_;
    }
    double value() const noexcept { return value_; }
    void nudge (double reductionDb) noexcept { value_ = reductionDb; }

private:
    double fs_ = 48000.0, longest_ = 12.0, up_ = 1.0, down_ = 1.0, last_ = -1.0, db_ = -180.0, value_ = 0.0;
    SlidingMax hold_;
};

// Plans a reduction ahead of time: see CleanCompressors.cpp. What goes in as a need
// in dB comes out `length` samples later at the latest, never smaller.
class PeakPlanner
{
public:
    void prepare (int longest);
    void setLength (int samples) noexcept;
    void setRelease (double fs, double ms) noexcept { release_ = 1.0 - std::exp (-1000.0 / (std::max (ms, 0.1) * fs)); }
    void reset() noexcept;
    double process (double need) noexcept;
private:
    struct Mean { std::vector<int64_t> data; int64_t sum = 0; int n = 1, at = 0; };
    SlidingMax hold_;
    std::array<Mean, 3> means_;
    double falling_ = 0.0, release_ = 0.01;
    int length_ = 0;
};

// Reduction in dB of a downward compressor. `slope` is 1 - 1/ratio.
inline double kneeReduction (double levelDb, double thresholdDb, double slope, double kneeDb) noexcept
{
    const double x = levelDb - thresholdDb;
    if (2.0 * x <= -kneeDb) return 0.0;
    if (2.0 * x < kneeDb) { const double y = x + 0.5 * kneeDb; return slope * y * y / std::max (2.0 * kneeDb, 1.0e-9); }
    return slope * x;
}

// --- band splits -----------------------------------------------------------------------
// Fourth-order Linkwitz-Riley filters: two equal Butterworth sections in a row.
// Low and high add up to a second-order all-pass with the same corner.
class SplitPole
{
public:
    void set (double fs, double hz) noexcept
    {
        for (auto& f : low_)  f.lowpass (fs, hz, kButterworth);
        for (auto& f : high_) f.highpass (fs, hz, kButterworth);
    }
    void reset() noexcept { for (auto* f : { &low_[0], &low_[1], &high_[0], &high_[1] }) f->reset(); }
    void process (double x, double& low, double& high) noexcept
    {
        low = low_[1].process (low_[0].process (x));
        high = high_[1].process (high_[0].process (x));
    }
private:
    dsp::Biquad low_[2], high_[2];
};

class ThreeBands
{
public:
    void set (double fs, double lowHz, double highHz) noexcept { first_.set (fs, lowHz); second_.set (fs, highHz); align_.allpass (fs, highHz, kButterworth); }
    void reset() noexcept { first_.reset(); second_.reset(); align_.reset(); }
    void process (double x, double* band) noexcept
    {
        double low, rest;
        first_.process (x, low, rest);
        band[0] = align_.process (low);
        second_.process (rest, band[1], band[2]);
    }
private:
    SplitPole first_, second_;
    dsp::Biquad align_;
};

class FourBands
{
public:
    void set (double fs, double a, double b, double c) noexcept
    {
        middle_.set (fs, b); lower_.set (fs, a); upper_.set (fs, c);
        alignLow_.allpass (fs, c, kButterworth); alignHigh_.allpass (fs, a, kButterworth);
    }
    void reset() noexcept { for (auto* s : { &middle_, &lower_, &upper_ }) s->reset(); alignLow_.reset(); alignHigh_.reset(); }
    void process (double x, double* band) noexcept
    {
        double low, high;
        middle_.process (x, low, high);
        lower_.process (alignLow_.process (low), band[0], band[1]);
        upper_.process (alignHigh_.process (high), band[2], band[3]);
    }
private:
    SplitPole middle_, lower_, upper_;
    dsp::Biquad alignLow_, alignHigh_;
};

// Second-order low cut for a side chain; at the bottom of its range it is out of the way.
class SideCut
{
public:
    void set (double fs, double hz) noexcept { on_ = hz > 20.5; if (on_) f_.highpass (fs, hz, kButterworth); }
    void reset() noexcept                    { f_.reset(); }
    double process (double x) noexcept       { return on_ ? f_.process (x) : x; }
private:
    dsp::Biquad f_;
    bool on_ = false;
};

// --- one side or two --------------------------------------------------------------------
// Tells a block whether the right side has to be computed as well. Equal inputs alone
// are no reason to stop: after different signals the two sides still remember different
// things, and both are silent between two notes. The second side therefore runs on until
// the inputs have been equal for longer than any memory in this family lasts.
class SideWatch
{
public:
    static constexpr double kSeconds = 120.0;
    void prepare (double fs) noexcept { enough_ = (int64_t) (kSeconds * fs); reset(); }
    void reset() noexcept             { two_ = false; equal_ = 0; }
    bool two() const noexcept         { return two_; }
    // True when the second side starts with this block and has to take over the first one's state.
    bool starts (const Block& b) noexcept
    {
        if (b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0)
        {
            if (two_ && (equal_ += b.numSamples) >= enough_) two_ = false;
            return false;
        }
        equal_ = 0;
        return ! std::exchange (two_, true);
    }
private:
    int64_t enough_ = 0, equal_ = 0;
    bool two_ = false;
};

// Gain for the moment in which a switch changes the way of the signal: down to nothing,
// the change, up again.
class SwitchDip
{
public:
    void prepare (double fs) noexcept { step_ = 1.0 / (0.003 * fs); reset(); }
    void reset() noexcept             { gain_ = 1.0; }
    // `waiting` while the switch has not been carried out; do it when this returns true.
    bool next (bool waiting) noexcept
    {
        gain_ = waiting ? std::max (0.0, gain_ - step_) : std::min (1.0, gain_ + step_);
        return waiting && gain_ <= 0.0;
    }
    double gain() const noexcept { return gain_; }
private:
    double step_ = 1.0, gain_ = 1.0;
};

// --- resampling several channels in step --------------------------------------------------
// The same half-band filters as dsp::Oversampler, for circuits whose channels meet
// at the high rate.
class Resampler
{
public:
    static constexpr int kMost = 8;
    void setFactor (int factor) noexcept { stages_ = factor >= 8 ? 3 : (factor >= 4 ? 2 : (factor >= 2 ? 1 : 0)); }
    int factor() const noexcept          { return 1 << stages_; }
    void reset() noexcept                { u1_.reset(); d1_.reset(); u2_.reset(); d2_.reset(); u3_.reset(); d3_.reset(); }
    void up (double x, double* y) noexcept
    {
        y[0] = x;
        if (stages_ >= 1) { double a, b; u1_.up (x, a, b); y[0] = a; y[1] = b; }
        if (stages_ >= 2) { const double a = y[0], b = y[1]; u2_.up (a, y[0], y[1]); u2_.up (b, y[2], y[3]); }
        if (stages_ >= 3) { const double c[4] { y[0], y[1], y[2], y[3] }; for (int i = 0; i < 4; ++i) u3_.up (c[i], y[2 * i], y[2 * i + 1]); }
    }
    double down (double* y) noexcept
    {
        if (stages_ >= 3) for (int i = 0; i < 4; ++i) y[i] = d3_.down (y[2 * i], y[2 * i + 1]);
        if (stages_ >= 2) { y[0] = d2_.down (y[0], y[1]); y[1] = d2_.down (y[2], y[3]); }
        return stages_ >= 1 ? d1_.down (y[0], y[1]) : y[0];
    }
private:
    int stages_ = 1;
    dsp::HalfBand<12> u1_ { 0.02 }, d1_ { 0.02 };
    dsp::HalfBand<5>  u2_ { 0.13 }, d2_ { 0.13 };
    dsp::HalfBand<4>  u3_ { 0.18 }, d3_ { 0.18 };
};

// --- frame around a circuit --------------------------------------------------------------
// The dry signal of a Mix control. It takes the same way through the resampler as
// the circuit's, so the two add up without a comb. Rests while Mix is at 100 %.
class DryPath
{
public:
    void prepare (int factor) noexcept { over_.setFactor (factor); reset(); }
    void reset() noexcept              { over_.reset(); }
    double process (double x) noexcept { return over_.process (x, [] (double v) { return v; }); }
private:
    dsp::Oversampler over_;
};

// A pedal: one circuit model per side, the second one only while left and right
// really differ. Model has prepare (rate), reset(), tick (volts) and reduction().
template <typename Model>
class PedalBlock : public DynBlock
{
public:
    struct Setup { int oversampling = 2; int mix = -1, tone = -1; double toneHz = 1500.0, trimDb = 0.0; };

    PedalBlock (const EffectInfo& info, Setup setup, const char* readoutText = "Gain reduction")
        : DynBlock (info, readoutText), setup_ (setup), glide_ (info.params.size())
    {
        for (const auto& p : info.params) stepped_.push_back (p.unit == Unit::choice || p.unit == Unit::onOff);
    }

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const int factor = factorFor (fs, setup_.oversampling);
        for (auto& s : sides_) { s.over.setFactor (factor); s.dry.prepare (factor); s.model.prepare (fs * factor); fit (s.model); }
        for (auto& g : glide_) g.prepare (fs / kControlStep, 12.0);
        mix_.prepare (fs, 12.0);
        if (setup_.mix < 0) mix_.set (1.0);                    // a pedal without a Mix, such as one that has a blend of its own
        watch_.prepare (fs); dip_.prepare (fs);
        updateAll();
        reset();
    }

    void reset() noexcept override
    {
        for (int i = 0; i < count(); ++i) { glide_[(size_t) i].snap(); send (i); }
        for (auto& s : sides_) { s.over.reset(); s.dry.reset(); s.tone.reset(); s.model.reset(); }
        mix_.snap();
        watch_.reset(); dip_.reset();
        dryRuns_ = switching_ = false;
        counter_ = 0;
        show (shownReduction());
    }

    void process (Block& b) noexcept override
    {
        if (watch_.starts (b)) sides_[1] = sides_[0];         // no allocation: everything is held by value
        const bool stereo = watch_.two();
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0)
            {
                counter_ = kControlStep;
                for (int p = 0; p < count(); ++p)
                {
                    auto& g = glide_[(size_t) p];
                    if (! g.moving()) continue;
                    if (stepped_[(size_t) p]) { switching_ = true; continue; } // nothing in between: see below
                    g.next();
                    send (p);
                }
            }
            if (dip_.next (switching_))
            {
                for (int p = 0; p < count(); ++p) if (stepped_[(size_t) p]) { glide_[(size_t) p].snap(); send (p); }
                switching_ = false;
            }
            const double wet = mix_.next();
            if (wet < 1.0 && ! dryRuns_) for (auto& s : sides_) s.dry.reset();
            dryRuns_ = wet < 1.0;
            const float l = run (sides_[0], b.left[i], wet);
            b.right[i] = stereo ? run (sides_[1], b.right[i], wet) : l;
            b.left[i] = l;
        }
        show (shownReduction());
    }

    const Model& model (int side = 0) const noexcept { return sides_[(size_t) side].model; }

protected:
    static constexpr int kControlStep = 8;    // short enough that a turned knob makes no steps to hear
    // Adds to a freshly prepared circuit what its drawing does not show: uneven parts, iron, a cable.
    // The circuit alone stays what it is compared with.
    virtual void fit (Model&) noexcept {}
    // Hands a control in the units of its ParamSpec to one side's circuit.
    virtual void control (Model& m, int index, double x) noexcept = 0;

    void update (int index) noexcept override
    {
        glide_[(size_t) index].set (value (index));
        if (index == setup_.mix) mix_.set (0.01 * value (index));
    }

private:
    struct Side { dsp::Oversampler over; DryPath dry; dsp::Biquad tone; Model model; };

    void send (int index) noexcept
    {
        const double x = glide_[(size_t) index].value();
        if (index == setup_.mix) return;
        for (auto& s : sides_)
            if (index == setup_.tone) s.tone.highShelf (fs_, setup_.toneHz, kButterworth, x); else control (s.model, index, x);
        if (index == setup_.tone) toneOn_ = x != 0.0;
    }

    float run (Side& s, float x, double wet) noexcept
    {
        double y = trim_ * dip_.gain() * s.over.process (x * kFullScaleVolts, [&s] (double v) { return s.model.tick (v); });
        if (toneOn_) y = s.tone.process (y);
        if (dryRuns_) y = wet * y + (1.0 - wet) * s.dry.process (x);
        return toFloat (y);
    }

    double shownReduction() const noexcept { return watch_.two() ? std::max (sides_[0].model.reduction(), sides_[1].model.reduction()) : sides_[0].model.reduction(); }

    Setup setup_;
    double fs_ = 48000.0, trim_ = dsp::dbToGain (setup_.trimDb) / kFullScaleVolts;
    std::vector<Glide> glide_;
    std::vector<char> stepped_;
    Glide mix_;
    std::array<Side, 2> sides_;
    SideWatch watch_;
    SwitchDip dip_;
    int counter_ = 0;
    bool dryRuns_ = false, toneOn_ = false, switching_ = false;
};
} // namespace mr::dynamics
