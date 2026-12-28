// A ring modulator with rust on it: from a slow tremolo to bells, with a multiplier that
// gives way when it is hit hard and a filter that only the modulated sound goes through.
#include "Boutique.h"
#include "Movement.h"

#include <atomic>

namespace mr::modulation
{
namespace
{
using namespace movement;

class RustBell : public ModEffect
{
public:
    enum Param { freq, mix, filter, range, wave, volume, resonance, drift, notes };
    explicit RustBell (const EffectInfo& i) : ModEffect (i, 4) {}
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Carrier, Hz"; }
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

private:
    void build() override
    {
        for (auto& s : side_) s.over.setFactor (factor());
        square_.seconds (fs(), 0.004); pitch_.seconds (fs(), 0.008); walk_.prepare (fs(), 0.8, 0x2C19u);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { s.over.reset(); s.low.reset(); }
        phase_ = 0.0; square_.snap (picked (wave)); pitch_.snap (goal_); walk_.reset();
    }
    void unlink() noexcept override { side_[1] = side_[0]; }
    void dials() noexcept override
    {
        // 0.5 to 45 Hz, or 18 Hz to 2.4 kHz.
        const bool slow = picked (range) == 0;
        const double x = value (freq) / 100.0, low = slow ? 0.5 : 18.0, high = slow ? 45.0 : 2400.0, m = value (mix) / 100.0;
        goal_ = std::log2 (sweepHz (notes, low * std::pow (high / low, x), low, high));
        to (cut_, std::log2 (value (filter))); to (sing_, 0.6 + 0.05 * value (resonance)); to (rust_, 0.018 * value (drift) / 100.0);
        // In a tremolo the clean and the turned half are the same wave and add up; two unrelated sounds add their powers.
        const EvenBlend b (value (mix));
        to (dry_, slow ? std::min (1.0, 1.4 - 1.4 * m) : b.dry); to (wet_, slow ? std::min (1.0, 1.4 * m) : 1.25 * b.wet);
        to (level_, dsp::dbToGain (value (volume)));
    }
    void frame (double& l, double& r) noexcept override
    {
        const double hz = std::exp2 (pitch_.next (goal_)) * (1.0 + rust_.next() * std::clamp (walk_.next(), -2.5, 2.5)), step = hz / rate();
        shown_.store ((float) hz, std::memory_order_relaxed);
        const double square = square_.next (picked (wave)), cut = std::min (std::exp2 (cut_.next()), 0.4 * fs()), q = sing_.next();
        const double dry = dry_.next(), wet = wet_.next(), level = level_.next();
        if (cut != lastCut_ || q != lastQ_) { lastCut_ = cut; lastQ_ = q; for (auto& s : side_) s.low.set (rate(), cut, q); }
        std::array<double, 4> c {};
        for (int k = 0; k < factor(); ++k)
        {
            // The sine is not quite clean: a little flat on one side, as from a waveshaping oscillator.
            const double s = square < 0.999999 ? sine (phase_) : 0.0, hard = square > 1.0e-6 ? softSquare (phase_, step) : 0.0;
            c[(size_t) k] = dsp::lerp (1.12 * (s + 0.06 * s * s - 0.03), hard, square);
            phase_ += step; phase_ -= std::floor (phase_);
        }
        const auto run = [&] (Side& s, double x) noexcept
        {
            size_t k = 0;
            return level * s.over.process (x, [&] (double v) noexcept
            {
                return dry * v + wet * s.low.process (1.5 * soft (1.25 * v * c[k++] / 1.5)).low;
            });
        };
        l = run (side_[0], l);
        r = linked() ? l : run (side_[1], r);
    }

    struct Side { dsp::Oversampler over; dsp::Svf low; };
    std::array<Side, 2> side_;
    Lag square_, pitch_;
    SlowNoise walk_;
    Ramp cut_, sing_, rust_, dry_, wet_, level_;
    std::atomic<float> shown_ { 0.0f };
    double phase_ = 0.0, goal_ = 7.0, lastCut_ = 0.0, lastQ_ = 0.0;
};
} // namespace

void addRustBell (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.rust-bell";
    i.name = "Rust Bell";
    i.reference = "Fairfield Circuitry Randy's Revenge";
    i.method = Method::behavioural;
    i.note = "A ring modulator from slow tremolo to bells: two carrier ranges, sine or square, a multiplier that gives way when it is hit hard, and a low-pass on "
             "the modulated sound only. Our own design after the published controls and ranges; Resonance and Drift are additions.";
    i.params = {
        percent ("freq", "Frequency", 52.0f),
        percent ("mix", "Mix", 70.0f),
        hertz ("filter", "Low-pass", 150.0f, 12000.0f, 3200.0f, 0.35f, false),
        choice ("range", "Range", { "Low", "High" }, 1),
        choice ("wave", "Wave", { "Sine", "Square" }, 1),
        decibels ("volume", "Volume", -24.0f, 12.0f, 0.0f),
        percent ("resonance", "Resonance", 25.0f),
        percent ("drift", "Drift", 20.0f),
        note(),
    };
    addBlock<RustBell> (r, i);
}
} // namespace mr::modulation
