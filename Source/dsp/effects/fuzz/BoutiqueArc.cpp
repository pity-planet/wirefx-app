// A fuzz that is an electric arc: the signal has to break down a gap before anything
// passes, burns while it is strong enough and goes out between the half waves.
#include "Pedal.h"
#include "Shapers.h"

namespace mr::fuzz
{
namespace
{
class ArcVoice
{
public:
    enum Role { voltage, blend, volume, low, high, cleanBands };
    static constexpr int kOversampling = 4;
    static constexpr double kTail = 0.1;

    void prepare (double rate, double) noexcept
    {
        rate_ = rate;
        thin_.set (rate, 85.0); smooth_.set (rate, 5200.0); block_.set (rate, 45.0); hiss_.set (rate, 6000.0);
        warm_ = 1.0 - std::exp (-1.0 / (0.0006 * rate)); cool_ = 1.0 - std::exp (-1.0 / (0.0045 * rate));
        glide_ = 1.0 - std::exp (-1.0 / (0.004 * rate));
        bands (0, lowDb_); bands (1, highDb_);
    }
    void reset() noexcept
    {
        thin_.reset(); smooth_.reset(); block_.reset(); hiss_.reset(); rounder_.reset(); noise_ = dsp::Noise (0x2545F491u);
        for (auto& pair : band_) for (auto& f : pair) f.reset();
        lit_ = false; ions_ = 0.0; last_ = 0.0; wave_ = 0.0; spread_ = 1.0; clean_ = cleanGoal_;
    }
    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case voltage:    gain_ = dsp::dbToGain (4.0 + 5.4 * value); break;
            case blend:      wet_ = std::sin (0.005 * dsp::kPi * value); dry_ = value >= 100.0 ? 0.0 : std::cos (0.005 * dsp::kPi * value); break;
            case volume:     level_ = panelGain (value, 5.0); break;
            case low:        bands (0, lowDb_ = value); break;
            case high:       bands (1, highDb_ = value); break;
            case cleanBands: cleanGoal_ = value > 0.5 ? 1.0 : 0.0; break;
        }
    }
    double before (double x) const noexcept { return x; }
    double tick (double x) noexcept
    {
        // The step-up transformer; 1 is what it takes to strike an arc through cold gas.
        const double v = gain_ * smooth_.low (thin_.high (x)), size = std::abs (v), before = std::abs (last_);
        const bool turned = (v < 0.0) != (last_ < 0.0);
        last_ = v;
        // Gas that has just burned lights again at less, and never at quite the same voltage.
        const double strike = spread_ * (1.0 - 0.5 * ions_), rest = 0.22;
        double since = 0.0; bool snapped = false;
        if (lit_ && (size < rest || turned))
        {
            lit_ = false; snapped = true; spread_ = 1.0 + 0.16 * noise_.next();
            since = turned || before <= size ? 0.5 : (rest - size) / (before - size);
        }
        else if (! lit_ && size > strike)
        {
            lit_ = true; snapped = true;
            since = size > before ? std::min ((size - strike) / (size - before), 1.0) : 0.5;
        }
        ions_ += lit_ ? warm_ * (1.0 - ions_) : -cool_ * ions_;
        const double over = lit_ ? size - rest : 0.0, hiss = hiss_.low (noise_.next());
        const double current = lit_ ? std::copysign ((0.62 + 0.38 * over / (2.5 + over)) * (1.0 + 0.25 * hiss), v) : 0.0;
        const double arc = block_.high (rounder_ (current, snapped ? current - wave_ : 0.0, snapped ? since : 0.0));
        wave_ = current;

        clean_ += glide_ * (cleanGoal_ - clean_);
        const double shaped = band_[1][0].process (band_[0][0].process (kArc * wet_ * arc)), plain = band_[1][1].process (band_[0][1].process (dry_ * x));
        return shaped + dry_ * x + clean_ * (plain - dry_ * x);
    }
    double after (double y) const noexcept { return level_ * y; }

private:
    static constexpr double kArc = 0.15;
    void bands (int which, double db) noexcept
    {
        for (auto& f : band_[(size_t) which]) if (which == 0) f.lowShelf (rate_, 160.0, 0.707, db); else f.highShelf (rate_, 2600.0, 0.707, db);
    }
    double rate_ = 192000.0, gain_ = 1.0, wet_ = 1.0, dry_ = 0.0, level_ = 1.0, lowDb_ = 0.0, highDb_ = 0.0, warm_ = 0.0, cool_ = 0.0, glide_ = 1.0;
    double ions_ = 0.0, last_ = 0.0, wave_ = 0.0, spread_ = 1.0, clean_ = 0.0, cleanGoal_ = 0.0;
    bool lit_ = false;
    dsp::OnePole thin_, smooth_, block_, hiss_;
    dsp::Noise noise_;
    JumpRounder rounder_;
    std::array<std::array<dsp::Biquad, 2>, 2> band_; // low and high, each for the arc and for the dry signal
};
} // namespace

void addArc (Registry& r)
{
    addPedal<ArcVoice> (r, Method::behavioural, "fuzz.arc", "Arc Fuzz", "Gamechanger Audio Plasma Pedal",
        "Follows the published principle: the signal is stepped up until it strikes an arc in a gas tube, so nothing passes below a threshold, everything above it has the hardest of edges, and the sound stops dead with the note. "
        "Voltage sets how little it takes to strike. How the gas warms, cools and flickers is our own design.",
        { percent (ArcVoice::blend, "blend", "Blend", 100.0f), dial (ArcVoice::voltage, "voltage", "Voltage", 5.5f), inDb (ArcVoice::low, "low", "Low", -15.0f, 15.0f, 3.0f),
          inDb (ArcVoice::high, "high", "High", -15.0f, 15.0f, 0.0f), dial (ArcVoice::volume, "volume", "Volume", 5.0f), onOff (ArcVoice::cleanBands, "clean-eq", "Clean EQ", 0.0f) });
}
} // namespace mr::fuzz
