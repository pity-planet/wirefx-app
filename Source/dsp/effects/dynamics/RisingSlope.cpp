// One fixed, low threshold and a knob that makes the slope steeper. It listens to single
// peaks, lets go in two steps, and its cell bends the wave the more it holds it down.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class RisingSlope final : public DynBlock
{
public:
    enum Param { amount, level };
    explicit RisingSlope (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const int factor = factorFor (fs, 8);
        for (auto& s : sides_) { s.over.setFactor (factor); s.edge.set (fs, 1600.0); }
        follower_.prepare (fs); follower_.setTimes (0.6, 55.0);
        for (auto* g : { &level_, &slope_ }) g->prepare (fs, 12.0);
        const auto per = [fs] (double ms) { return 1.0 - std::exp (-1000.0 / (ms * fs)); };
        fill_ = per (60.0); drain_ = per (420.0); ease_ = per (2.0);
        // A sine of 1 keeps its fundamental at full bend.
        double sum = 0.0;
        for (int n = 0; n < 512; ++n) { const double u = std::sin (2.0 * kPi * (n + 0.5) / 512.0); sum += bent (u) * u / 256.0; }
        even_ = 1.0 / sum;
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &level_, &slope_ }) g->snap();
        for (auto& s : sides_) { s.over.reset(); s.edge.reset(); }
        follower_.reset(); slowly_ = bend_ = 0.0; tall_ = 1.0;
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x[2] { b.left[i], b.right[i] }, db = follower_.levelDb (std::max (std::abs (x[0]), std::abs (x[1])));
            const double wanted = kneeReduction (db, kThreshold, slope_.next(), 0.0), quick = follower_.follow (wanted);
            // A second memory holds two thirds of it for longer.
            slowly_ += (quick > slowly_ ? fill_ : drain_) * (std::max (0.66 * quick, wanted > slowly_ ? 0.0 : std::min (wanted, slowly_)) - slowly_);
            const double gr = std::max (quick, std::min (slowly_, std::max (wanted, 0.0) + 6.0)), g = fromDb (-gr), o = level_.next();
            bend_ += ease_ * (std::min (1.0, gr / 12.0) - bend_);
            tall_ += ease_ * (fromDb (std::max (db, kThreshold) - gr) - tall_);     // the height the wave has behind the cell
            const double k = bend_, height = std::max (tall_, 1.0e-3);
            float* const out[2] { b.left + i, b.right + i };
            for (int c = 0; c < 2; ++c)
            {
                double y = g * x[c];
                y = sides_[c].over.process (y / height, [this, k] (double u) { return u + k * (even_ * bent (u) - u); }) * height;
                y = (1.0 - 0.198 * k) * (y + 0.70 * k * sides_[c].edge.high (y)); // the same at 1 kHz
                *out[c] = toFloat (o * y);
            }
        }
        show (follower_.value());
    }

protected:
    void update (int index) noexcept override
    {
        constexpr double gentle = 1.0 - 1.0 / 1.5, hard = 1.0 - 1.0 / 20.0;
        if (index == amount) slope_.set (gentle + (hard - gentle) * 0.1 * value (amount));
        if (index == level)  level_.set (dsp::dbToGain (value (level)));
    }

private:
    static constexpr double kThreshold = -40.0;
    // Tops and bottoms are flattened, the tops a little earlier.
    static double bent (double u) noexcept { const double v = 1.12 * (u + 0.09), q = v * v; return v / std::sqrt (std::sqrt (1.0 + q * q)) - 0.1008; }
    struct Side { dsp::Oversampler over; dsp::OnePole edge; };
    double fs_ = 48000.0, fill_ = 1.0, drain_ = 1.0, ease_ = 1.0, slowly_ = 0.0, bend_ = 0.0, tall_ = 1.0, even_ = 1.0;
    DbFollower follower_;
    Side sides_[2];
    Glide level_, slope_;
};
} // namespace

void addRisingSlope (Registry& r)
{
    EffectInfo s;
    s.id = "dynamics.rising-slope";
    s.name = "Rising Slope";
    s.reference = "Line 6 Vetta Juice";
    s.method = Method::behavioural;
    s.note = "Closed effect. Its fixed threshold of -40 dB, the ratio range of 1.5:1 to 20:1 and up to 30 dB of make-up are published. "
             "The way the knob moves the ratio, an attack below a millisecond, a release in two steps, and a cell that bends the wave and brightens it the more it takes away are ours.";
    s.params = { knob ("amount", "Amount", 3.0f), linear ("level", "Level", Unit::decibel, 0.0f, 30.0f, 16.0f) };
    addBlock<RisingSlope> (r, s);
}
} // namespace mr::dynamics
