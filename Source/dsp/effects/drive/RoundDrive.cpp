// A warm overdrive: a stage that cannot follow fast waves. Played softly it is open; the
// harder it is played, the more the edges are drawn into slopes.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
class Round final : public Voice
{
public:
    Round() : Voice ({ 4, 50.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.round"; i.name = "Round Drive"; i.category = "Drive"; i.reference = "BOSS WARM OD (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: "
                 "a stage whose output can only move at a limited speed, so that loud notes get darker and soft ones stay open, a bias that shifts while the signal is loud, the lift of 6.5 dB at 200 Hz and 4 to 40 dB of gain are our idea of a warm overdrive.";
        i.params = commonParams ("drive", "Drive", 50);
        return i;
    }

private:
    static constexpr double kSpeed = 4200.0;                            // of the full swing, per second
    struct Side { Curve::Memory memory; Ramp in, out; dsp::Biquad lift; dsp::OnePole offset; double level = 0.0, bias = 0.0, at = 0.0; };
    void prepareVoice() override
    {
        curve_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.65, [] (double v) { return std::tanh (v); }); }, 14.0);
        rise_ = 1.0 - std::exp (-1.0 / (0.010 * rate())); fall_ = 1.0 - std::exp (-1.0 / (0.120 * rate()));
        step_ = kSpeed / coreRate();
        for (auto& s : side_) { s.lift.peak (rate(), 200.0, 0.6, 6.5); s.offset.set (rate(), 12.0); }
    }
    void resetVoice (int c) noexcept override
    {
        auto& s = side_[c];
        s.memory = curve_.rest(); s.lift.reset(); s.offset.reset(); s.level = s.bias = s.at = 0.0;
        aim (s, true);
    }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override { amount_ = amount; for (auto& s : side_) aim (s, false); }
    void aim (Side& s, bool now) noexcept
    {
        const double rest = 1.0 - amount_, ceiling = 0.125 + 0.5 * rest * rest * rest;
        s.in.to (dsp::dbToGain (4.0 + 36.0 * amount_) / ceiling, 32, now);
        s.out.to (ceiling, 32, now);
    }
    double before (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const double y = s.lift.process (x), loud = std::min (std::abs (y) * s.in.next(), 2.0);
        s.out.next();
        s.level += (loud > s.level ? rise_ : fall_) * (loud - s.level);
        s.bias = -0.3 * s.level;
        return y;
    }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const double wanted = curve_.process (s.memory, s.in.value() * x + s.bias) - curve_.at (s.bias), way = wanted - s.at;
        // As fast as it can and no faster; near the limit it gives way gradually.
        s.at += way / std::sqrt (1.0 + (way * way) / (step_ * step_));
        return s.out.value() * s.at;
    }
    double after (int c, double x) noexcept override { return side_[c].offset.high (x); }

    Curve curve_;
    Side side_[2];
    double amount_ = 0.5, rise_ = 0.01, fall_ = 0.001, step_ = 0.03;
};
} // namespace

void addRoundDrive (Registry& r) { r.add ({ Round::describe(), [] { return std::make_unique<Round>(); } }); }
} // namespace mr::drive
