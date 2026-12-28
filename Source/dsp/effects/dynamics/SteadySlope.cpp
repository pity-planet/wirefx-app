// One fixed ratio behind one knob. The level is the power of the wave, the lows count for
// less, and the longer it has been held down the slower it lets go; its cell loses treble
// and gains body with every decibel it takes away.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class FixedSlope final : public DynBlock
{
public:
    enum Param { sens, level };
    explicit FixedSlope (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        for (auto* g : { &level_, &threshold_ }) g->prepare (fs, 12.0);
        const auto per = [fs] (double ms) { return 1.0 - std::exp (-1000.0 / (ms * fs)); };
        window_ = per (6.0); on_ = per (2.0); quick_ = per (160.0); slow_ = per (700.0); fill_ = per (350.0); ease_ = per (3.0); fade_ = 1.0 - per (60.0);
        for (auto& s : sides_) { s.heard.set (fs, 120.0); s.air.set (fs, 1700.0); s.body.set (fs, 160.0); }
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &level_, &threshold_ }) g->snap();
        for (auto& s : sides_) { s.heard.reset(); s.air.reset(); s.body.reset(); }
        power_ = peak_ = gr_ = held_ = worn_ = 0.0;
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x[2] { b.left[i], b.right[i] };
            double most = 0.0, tall = 0.0;
            for (int c = 0; c < 2; ++c) { const double h = x[c] - 0.45 * sides_[c].heard.low (x[c]); most = std::max (most, h * h); tall = std::max (tall, std::abs (h)); }
            power_ += window_ * (most - power_);
            peak_ = std::max (tall, peak_ * fade_);
            // Twice the mean square is the squared peak of a sine.
            const double square = std::max (2.0 * power_, 0.95 * peak_ * peak_); // sharp waves count for a little more than their power
            const double db = square > 1.0e-18 ? 0.5 * kDbPerNeper * std::log (square) : -180.0;
            const double wanted = kneeReduction (db, threshold_.next(), kSlope, 4.0);
            held_ += fill_ * (gr_ - held_);                               // what it has got used to
            gr_ += (wanted > gr_ ? on_ : (gr_ > held_ ? quick_ : slow_)) * (wanted - gr_);
            if (gr_ < 1.0e-9) gr_ = 0.0;
            worn_ += ease_ * (gr_ - worn_);
            const double g = fromDb (-gr_) * level_.next(), dull = 0.92 * worn_ / (2.0 + worn_), full = 0.34 * worn_ / (3.0 + worn_);
            float* const out[2] { b.left + i, b.right + i };
            for (int c = 0; c < 2; ++c) *out[c] = toFloat (g * (1.0 + 0.13 * dull) * (x[c] - dull * sides_[c].air.high (x[c]) + full * sides_[c].body.low (x[c])));
        }
        show (gr_);
    }

protected:
    void update (int index) noexcept override
    {
        if (index == sens)  threshold_.set (-9.0 - 4.7 * value (sens));
        if (index == level) level_.set (dsp::dbToGain (value (level)));
    }

private:
    static constexpr double kSlope = 1.0 - 1.0 / 2.35;
    struct Side { dsp::OnePole heard, air, body; };
    double fs_ = 48000.0, window_ = 1.0, on_ = 1.0, quick_ = 1.0, slow_ = 1.0, fill_ = 1.0, ease_ = 1.0, fade_ = 1.0, power_ = 0.0, peak_ = 0.0, gr_ = 0.0, held_ = 0.0, worn_ = 0.0;
    Side sides_[2];
    Glide level_, threshold_;
};
} // namespace

void addSteadySlope (Registry& r)
{
    EffectInfo f;
    f.id = "dynamics.fixed-slope";
    f.name = "Steady Slope";
    f.reference = "Line 6 Vetta Comp";
    f.method = Method::behavioural;
    f.note = "Closed effect. Its fixed ratio of 2.35:1, the threshold range of -9 to -56 dB and up to 12 dB of make-up are published. "
             "The detector that measures power and hears the lows less, a release that gets slower the longer it has worked, and a cell that turns darker and a little fuller with the reduction are ours.";
    f.params = { knob ("sens", "Sensitivity", 3.0f), linear ("level", "Level", Unit::decibel, 0.0f, 12.0f, 8.5f) };
    addBlock<FixedSlope> (r, f);
}
} // namespace mr::dynamics
