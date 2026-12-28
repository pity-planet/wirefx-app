// Envelope filter with a lamp and two photocells, after the factory drawing.
#include "FilterBlock.h"
#include "OptoCircuit.h"
#include "../../core/CircuitEffect.h"       // kFullScaleVolts

#include <atomic>

namespace mr::filter
{
namespace
{
class LampFilter : public FilterBlock
{
public:
    enum Param { gain, peak, mode, range, drive, offset, attack, release, mix, level };
    explicit LampFilter (const EffectInfo& i) : FilterBlock (i, kOver) {}
    double tailSeconds() const noexcept override { return 0.3; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Lamp"; }
    float readout (int) const noexcept override { return lamp_.load (std::memory_order_relaxed); } // milliampere

protected:
    static constexpr int kOver = 4;

    void start() override
    {
        for (auto& s : side_)
        {
            s.input.prepare (rate() * kOver, 4.7e-6, 120.0e3);
            s.detector.prepare (rate() * kOver); // a rectifier folds harmonics as readily as a clipper
            s.cell.prepare (rate());
            s.over.setFactor (kOver);
        }
    }
    void clear() noexcept override
    {
        for (auto& s : side_)
        {
            s.input.reset(); s.detector.reset(); s.filter.reset(); s.over.reset(); s.g = 0.0;
            s.detector.setDown (selected (drive) == 1);
            s.amps = s.detector.lampAmps();
            s.cell.reset (s.amps + value (offset) * kOffset);
        }
        farads_ = capacitor();
    }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { Blend b = mixAndLevel (mix, level); b.wet *= makeUp_; return b; }

    void control() noexcept override
    {
        const double pot = 1.0e6 * trackFraction (Track::audio, 1.0 - value (gain) / 10.0);   // reverse log, wide open at 0
        const double peakOhms = 12.0e3 + 150.0e3 * trackFraction (Track::audio, value (peak) / 10.0);
        const double charge = 330.0 * value (attack) / 1.5, bleed = 47.0e3 * value (release); // the original at 1.5 ms and 1
        for (auto& s : side_)
        {
            s.input.setInput (3.3e3 + pot);
            s.filter.setPeak (peakOhms);
            s.detector.setTimes (charge, bleed);
            s.detector.setDown (selected (drive) == 1);
        }
        extra_ = value (offset) * kOffset;
        // A hot signal needs Gain near its start, where the input stage takes up to 18 dB away.
        // That loss is given back behind the filter: turning Gain up from there deepens the
        // sweep and does not blow the speakers. Beyond unity it gets louder, like the original.
        makeUp_ = std::max (1.0, (3.3e3 + pot) / 120.0e3);
        // Switches cross over within a few milliseconds instead of clicking.
        const double c = fresh() ? 1.0 : 1.0 - std::exp (-300.0 / tickRate());
        farads_ *= std::pow (capacitor() / farads_, c);
        for (int k = 0; k < 3; ++k)
        {
            from_[k] = fresh() ? (selected (mode) == k ? 1.0 : 0.0) : to_[k];
            to_[k] = from_[k] + c * ((selected (mode) == k ? 1.0 : 0.0) - from_[k]);
        }
    }

    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        const double wire = 0.5 / (farads_ * rate() * kOver);             // w / 2 fs for one siemens
        for (int i = 0; i < n; ++i)
        {
            // The cell, slow as it is, once per sample; its effect in a straight line across the four inner ones.
            const double siemens = s.cell.process (s.amps + extra_) + 1.0 / 220.0e3;
            const double g = std::tan (std::min (siemens * wire, 1.45)), step = (g - s.g) * (1.0 / kOver);
            const double t = (place() + i + 1) * (1.0 / kTick);
            const double lp = from_[0] + (to_[0] - from_[0]) * t, bp = from_[1] + (to_[1] - from_[1]) * t, hp = from_[2] + (to_[2] - from_[2]) * t;
            double light = 0.0;
            out[i] = s.over.process (in[i] * kFullScaleVolts, [&] (double x)
            {
                const double a = s.input.process (x);
                s.detector.process (a);
                light += s.detector.lampAmps();
                s.g += step;
                const auto y = s.filter.process (a, s.g);
                return lp * y.lp + bp * y.bp + hp * y.hp;
            }) / kFullScaleVolts;
            s.amps = light / kOver;
        }
        if (side == 0) lamp_.store ((float) (1000.0 * (s.amps + extra_)), std::memory_order_relaxed);
    }

private:
    static constexpr double kOffset = 0.2e-3; // ampere of constant lamp current per mark of the Frequency knob

    double capacitor() const noexcept { return selected (range) == 0 ? 4.0e-9 : 1.8e-9; }

    struct Side { InvertingStage input; LampDetector detector; Photocell cell; OptoFilter filter; dsp::Oversampler over; double g = 0.0, amps = 0.0; };
    std::array<Side, 2> side_;
    std::atomic<float> lamp_ { 0.0f };
    double extra_ = 0.0, makeUp_ = 1.0, farads_ = 4.0e-9, from_[3] { 0, 1, 0 }, to_[3] { 0, 1, 0 };
};
} // namespace

void addLampFilter (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-opto"; i.name = "Lamp Filter"; i.category = "Filter"; i.reference = "Musitronics Mu-Tron III";
    i.method = Method::circuit;
    i.note = "Input stage, two-integrator filter, detector and lamp driver from the factory drawing, op-amp rails included. The original "
             "photocell has no data and its lamp resistor no printed value: a VTL5C3 curve and 2 kilohm are used, which set how far a "
             "note sweeps, not the filter's shape. The detector is as sensitive as the drawing says: at line level Gain belongs near its start, "
             "and further up the filter stays open for the whole note. What the input stage takes away there is given back at the output. Frequency, Attack, Release, Mix and Level are additions.";
    i.params = { knob ("gain", "Gain", 1.0f), knob ("peak", "Peak", 5.0f), choice ("mode", "Mode", { "LP", "BP", "HP" }, 1), choice ("range", "Range", { "Low", "High" }, 0),
                 choice ("drive", "Drive", { "Up", "Down" }, 0), knob ("offset", "Frequency", 0.0f), logDial ("attack", "Attack", Unit::milliseconds, 1.5f, 100.0f, 1.5f),
                 logDial ("release", "Release", Unit::ratio, 0.25f, 4.0f, 1.0f), percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, 2.0f) };
    addBlock<LampFilter> (r, i);
}
} // namespace mr::filter
