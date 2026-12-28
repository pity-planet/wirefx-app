// Two boxes that multiply the string with an oscillator.
//
// Walnut Ring    a transistor multiplier and what is around it: a preamp that is meant to be driven, an oscillator
//                bent from a triangle into something close to a sine, and a slow one that pushes it over three octaves.
//                Both inputs of the multiplier bend, so a hot string gives sums and differences of its own partials as well.
// Bell Machine   arithmetic: the full product with five carriers, either half of it with the other half on the second
//                output, or no product at all but a shifter; and an ear that sets the carrier to the note.
#include "Movement.h"
#include "NoteFinder.h"
#include "../pitch/SpliceReader.h"

#include <atomic>

namespace mr::modulation
{
namespace
{
using namespace movement;

struct Turn { double phase = 0.0, step = 0.0; void reset() noexcept { phase = 0.0; } void advance() noexcept { phase += step; phase -= std::floor (phase); } };

class WalnutRing : public ModEffect
{
public:
    enum Param { amount, rate_, wave, mix, frequency, range, drive, level };
    explicit WalnutRing (const EffectInfo& i) : ModEffect (i, 4) {}
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Carrier, Hz"; }
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }
private:
    struct Side { dsp::Oversampler over; dsp::OnePole in, out; };
    void build() override { for (auto& s : side_) { s.over.setFactor (factor()); s.in.set (rate(), 14.0); s.out.set (rate(), 9.0); } slow_.prepare (fs()); edge_.seconds (fs(), 0.0012); pitch_.seconds (fs(), 0.006); }
    void clear() noexcept override { for (auto& s : side_) { s.over.reset(); s.in.reset(); s.out.reset(); } slow_.reset(); carrier_.reset(); edge_.snap (0.0); pitch_.snap (goal()); }
    void unlink() noexcept override { side_[1] = side_[0]; }
    // Seven octaves on the dial; the switch moves it from 0.6 - 80 Hz to 30 - 4000.
    double goal() const noexcept { const double x = target (frequency) / 10.0; return picked (range) == 0 ? std::log2 (0.6) + x * std::log2 (80.0 / 0.6) : std::log2 (30.0) + x * std::log2 (4000.0 / 30.0); }
    void dials() noexcept override
    {
        slow_.setHz (0.1 * std::pow (250.0, value (rate_) / 10.0)); reach_ = 1.5 * value (amount) / 10.0;                      // octaves either way
        const double m = value (mix) / 10.0; to (dry_, 1.0 - m); to (wet_, m); to (push_, dsp::dbToGain (-14.0 + 3.2 * value (drive))); to (level_, dsp::dbToGain (value (level)));
        back_ = 1.4 * dsp::dbToGain (10.0 - 2.2 * value (drive));
    }
    void frame (double& l, double& r) noexcept override
    {
        const double p = slow_.at(), swing = edge_.next (picked (wave) == 0 ? (p < 0.5 ? 1.0 : -1.0) : sine (p)); slow_.advance();
        const double hz = std::exp2 (pitch_.next (goal()) + reach_ * swing); shown_.store ((float) hz, std::memory_order_relaxed); carrier_.step = std::min (hz, 11000.0) / rate();
        const double dry = dry_.next(), wet = wet_.next(), push = push_.next(), level = level_.next();
        std::array<double, 4> c {}; for (int k = 0; k < factor(); ++k) { const double t = triangle (carrier_.phase); c[(size_t) k] = 1.055 * std::tanh (1.55 * t + 0.02); carrier_.advance(); }
        const auto run = [&] (Side& s, double x) noexcept
        {
            size_t k = 0;
            return level * s.over.process (x, [&] (double v) noexcept
            {
                // The preamp leans to one side when it is driven; what comes through dry has gone through it as well.
                const double in = s.in.high (v) * push, pre = std::tanh (in + 0.12) - 0.119427, tail = c[k++];
                return s.out.high (back_ * (dry * pre + wet * (1.35 * std::tanh (1.1 * pre) * tail + 0.004 * pre)));             // the balance is never perfect
            });
        };
        l = run (side_[0], l); r = linked() ? l : run (side_[1], r);
    }
    std::array<Side, 2> side_; Phase slow_; Turn carrier_; Lag edge_, pitch_; Ramp dry_, wet_, push_, level_; std::atomic<float> shown_ { 0.0f }; double reach_ = 0.0, back_ = 1.0;
};

class BellMachine : public ModEffect
{
public:
    enum Param { blend, filter, wave, fine, coarse, mode, tune, outputs, level };
    enum Mode { ring, upper, lower, pitchShift };
    explicit BellMachine (const EffectInfo& i) : ModEffect (i, 2) {}
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Carrier, Hz"; }
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }
    bool mayLink() const noexcept override { return false; }
private:
    void build() override
    {
        for (auto& o : over_) o.setFactor (factor()); finder_.prepare (fs()); memory_.prepare ((int) (0.2 * fs()) + 1024); voice_.prepare (fs()); voice_.setSeam (pitch::SpliceReader::Seam::smart); voice_.setSegment (0.022);
        slow_.prepare (fs()); pitch_.seconds (fs(), 0.004); turn_.seconds (fs(), 0.004); edge_.seconds (fs(), 0.002); fade_ = 1.0 - std::exp (-1.0 / (0.004 * fs())); swap_ = 1.0; for (auto& c : cut_) c.reset(); for (auto& d : block_) d.prepare (fs());
    }
    void clear() noexcept override
    {
        for (auto& o : over_) o.reset(); for (auto& q : pair_) q.reset(); for (auto& c : cut_) c.reset(); for (auto& d : block_) d.reset(); finder_.reset(); memory_.reset(); voice_.setBase (0.0); voice_.reset(); slow_.reset(); carrier_.reset();
        heard_ = 0.0; now_ = picked (mode); swap_ = 1.0; settled_ = true; shape_ = shapeTo_; apart_ = apartTo_; pitch_.snap (goal()); turn_.snap (0.0); edge_.snap (0.0); count_ = 0;
    }
    // Coarse: half a hertz to 4 kHz, Fine a tone either way. With Tune the note itself, and Coarse in octaves round it.
    double goal() const noexcept
    {
        const double c = target (coarse) / 10.0, f = (target (fine) - 5.0) / 5.0;
        return (picked (tune) == 1 && heard_ > 0.0 ? std::log2 (heard_) + std::round (4.0 * c - 2.0) : -1.0 + 13.0 * c) + f / 6.0;
    }
    void dials() noexcept override
    {
        const double m = value (blend) / 10.0; to (dry_, m < 0.5 ? 1.0 : 2.0 - 2.0 * m); to (wet_, m > 0.5 ? 1.0 : 2.0 * m); to (level_, dsp::dbToGain (value (level)));
        const double hz = 160.0 * std::pow (110.0, value (filter) / 10.0); for (auto& c : cut_) c.lowpass (fs(), std::min (hz, 0.45 * fs()), 0.7071);
        slow_.setHz (0.1 * std::pow (150.0, value (filter) / 10.0)); shapeTo_ = target (wave); apartTo_ = picked (outputs) == 1 ? 1.0 : 0.0;
    }
    // Square, sine, falling ramp run into each other; behind them the rising ramp and the triangle.
    double shaped (double p, double step) const noexcept
    {
        const double x = shape_ / 2.5; const auto ramp = [&] (double q) { double v = 2.0 * q - 1.0; if (q < step) { const double t = q / step; v -= t + t - t * t - 1.0; } else if (q > 1.0 - step) { const double t = (q - 1.0) / step; v -= t * t + t + t + 1.0; } return v; };
        if (x < 1.0) return dsp::lerp (0.8 * softSquare (p, std::min (step, 0.12)), sine (p), x);
        if (x < 2.0) return dsp::lerp (sine (p), -1.1 * ramp (p), x - 1.0);
        return x < 3.4 ? 1.1 * ramp (p) : 1.1 * triangle (p);
    }
    void frame (double& l, double& r) noexcept override
    {
        if (picked (mode) == now_) { shape_ += 0.4 * fade_ * (shapeTo_ - shape_); apart_ += fade_ * (apartTo_ - apart_); }
        const double x = 0.5 * (l + r); if (finder_.push (x / kFullScaleVolts) && picked (tune) == 1) heard_ = finder_.hertz();
        memory_.push ((float) (x / kFullScaleVolts));
        if (picked (mode) != now_) { swap_ -= fade_ * (swap_ + 0.1); if (swap_ <= 0.0) { swap_ = 0.0; now_ = picked (mode); shape_ = shapeTo_; apart_ = apartTo_; for (auto& q : pair_) q.reset(); still_ = waited_ = 0; settled_ = false; } }
        else if (! settled_)
        {
            // A scene moves Wave on its way as well: the new mode is heard once it has arrived, and not all the carriers in between.
            if (target (wave) != wave_) { wave_ = target (wave); still_ = 0; } else ++still_;
            if (still_ > (int) (0.004 * fs()) || ++waited_ > (int) (0.060 * fs())) { settled_ = true; shape_ = shapeTo_; }
        }
        else swap_ += fade_ * (1.0 - swap_);
        const double hz = std::exp2 (pitch_.next (goal())); shown_.store ((float) hz, std::memory_order_relaxed); carrier_.step = std::min (hz, 0.24 * fs()) / rate();
        double a = 0.0, b = 0.0;
        if (now_ == ring)
        {
            std::array<double, 2> c {}; for (int k = 0; k < factor(); ++k) { c[(size_t) k] = shaped (carrier_.phase, carrier_.step); carrier_.advance(); }
            size_t k = 0; a = b = cut_[0].process (block_[0].process (over_[0].process (x, [&] (double v) noexcept { return 1.25 * v * c[k++]; })));
        }
        else if (now_ == pitchShift)
        {
            const bool moves = value (filter) > 0.05; const double p = slow_.at(), step = slow_.hz() / fs(), swing = moves ? edge_.next (shaped (p, std::max (step, 1.0e-6))) : edge_.next (0.0); slow_.advance();
            const double semis = std::round (48.0 * target (coarse) / 10.0 - 24.0) + (moves ? 0.12 * value (fine) * value (fine) * swing : (target (fine) - 5.0) / 5.0); const double s = turn_.next (semis);
            if (--count_ <= 0) { count_ = 4; voice_.setSpeed (std::exp2 (s / 12.0)); }
            a = b = kFullScaleVolts * voice_.next (memory_.newest());
        }
        else
        {
            // One side of the product each way. Second or third partials in the carrier shift by twice or three times as much.
            const double p = carrier_.phase, bend = (shape_ - 5.0) / 5.0, second = std::max (0.0, -bend), third = std::max (0.0, bend); for (int k = 0; k < factor(); ++k) carrier_.advance();
            const double c = sine (p + 0.25) + 0.7 * second * sine (2.0 * p + 0.25) + 0.7 * third * sine (3.0 * p + 0.25), s = sine (p) + 0.7 * second * sine (2.0 * p) + 0.7 * third * sine (3.0 * p);
            const auto q = pair_[0].process (x); const double up = q.i * c - q.q * s, down = q.i * c + q.q * s; a = cut_[0].process (block_[0].process (now_ == upper ? up : down)); b = cut_[1].process (block_[1].process (now_ == upper ? down : up));
        }
        const double dry = dry_.next(), wet = wet_.next() * swap_, g = level_.next();
        l = g * (dry * l + wet * a); r = g * (dry * r + wet * (now_ == upper || now_ == lower ? a + apart_ * (b - a) : b));
    }
    std::array<dsp::Oversampler, 2> over_; std::array<Quadrature, 2> pair_; std::array<dsp::Biquad, 2> cut_; std::array<Blocker, 2> block_; NoteFinder finder_; pitch::History memory_; pitch::SpliceReader voice_; Phase slow_; Turn carrier_; Lag pitch_, turn_, edge_; Ramp dry_, wet_, level_;
    std::atomic<float> shown_ { 0.0f }; double heard_ = 0.0, shape_ = 5.0, shapeTo_ = 5.0, apart_ = 1.0, apartTo_ = 1.0, fade_ = 1.0, swap_ = 1.0; double wave_ = 0.0; int now_ = 0, count_ = 0, still_ = 0, waited_ = 0; bool settled_ = true;
};
} // namespace

void addBellRings (Registry& r)
{
    {
        EffectInfo i;
        i.id = "modulation.walnut-ring"; i.name = "Walnut Ring"; i.method = Method::behavioural; i.reference = "Moog MF-102 Moogerfooger Ring Modulator";
        i.note = "Ranges after the published figures: a carrier of 0.6 to 80 or 30 to 4000 Hz, a slow oscillator of 0.1 to 25 Hz with sine and square that moves it over three octaves, Mix and Drive. "
                 "The circuit was not at hand: how the preamp leans, how far the carrier is from a sine and how both inputs of the multiplier bend are ours; the carrier does not leak when nothing is played. The control inputs are left out; Level is an addition.";
        i.params = { knob ("amount", "LFO Amount", 0.0f), speedKnob ("rate", "LFO Rate", 4.0f), choice ("wave", "LFO Wave", { "Square", "Sine" }, 1), knob ("mix", "Mix", 6.0f), knob ("frequency", "Frequency", 5.5f), choice ("range", "Range", { "Lo", "Hi" }, 1), knob ("drive", "Drive", 4.0f), decibels ("level", "Level", -12.0f, 12.0f, 0.0f) };
        addBlock<WalnutRing> (r, i);
    }
    {
        EffectInfo i;
        i.id = "modulation.bell-machine"; i.name = "Bell Machine"; i.method = Method::behavioural; i.reference = "Electro-Harmonix Ring Thing";
        i.note = "After the maker's manual: ring modulation with five carriers, upper or lower sideband with the other one at the second output, pitch shift of two octaves either way with a modulator, Filter / Rate and Fine / Depth that change their meaning, and tuning to the played note. "
                 "The carrier of half a hertz to 4 kHz, the corner of the filter and the shifter are ours. Tune follows single notes, and Coarse then moves in octaves. The outside carrier, the pedal input and the presets are left out. Outputs and Level are additions.";
        i.params = { knob ("blend", "Blend", 5.0f), knob ("filter", "Filter / Rate", 8.0f), knob ("wave", "Wave", 2.5f), knob ("fine", "Fine / Depth", 5.0f), knob ("coarse", "Coarse", 6.6f), choice ("mode", "Mode", { "Ring", "Upper Band", "Lower Band", "Pitch Shift" }, 0),
                     toggle ("tune", "Tune", false), choice ("outputs", "Outputs", { "Mono", "Both bands" }, 0), decibels ("level", "Level", -12.0f, 12.0f, 0.0f) };
        addBlock<BellMachine> (r, i);
    }
}
} // namespace mr::modulation
