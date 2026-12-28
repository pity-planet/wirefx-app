// A lead distortion that holds its notes: in front of two soft stages a gain that rises
// while the string dies away, and between them a resonance that sings.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
class Singing final : public Voice
{
public:
    Singing() : Voice ({ 8, 170.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.singing"; i.name = "Singing Distortion"; i.category = "Drive"; i.reference = "BOSS LEAD DS (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: "
                 "a gain that rises by up to 18 dB while a note fades, two soft stages with a resonance of 9 dB at 1.1 kHz between them, and 20 to 58 dB of gain are our idea of an overdrive that sustains like a distortion.";
        i.params = commonParams ("drive", "Drive", 50);
        return i;
    }

private:
    static constexpr double kCeiling = 0.156, kSecond = 0.55, kHeld = 0.16;     // kHeld: from this level down the gain rises
    struct Side { Curve::Memory first, second; dsp::Biquad sing; dsp::OnePole coupling, top; Ramp gain; double level = 0.0; };

    void prepareVoice() override
    {
        first_.set ([] (double x) { return std::asinh (x); }, 400.0);   // like diodes in a feedback loop
        second_.set ([] (double x) { return std::tanh (x); }, 14.0);
        rise_ = 1.0 - std::exp (-1.0 / (0.003 * rate())); fall_ = 1.0 - std::exp (-1.0 / (0.080 * rate()));
        for (auto& s : side_) { s.sing.peak (coreRate(), 1100.0, 1.4, 9.0); s.coupling.set (coreRate(), 120.0); s.top.set (rate(), 3200.0); }
    }
    void resetVoice (int c) noexcept override
    {
        auto& s = side_[c];
        s.first = first_.rest(); s.second = second_.rest(); s.sing.reset(); s.coupling.reset(); s.top.reset(); s.level = kHeld;
        s.gain.to (gain_, 1, true);
    }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override
    {
        gain_ = dsp::dbToGain (20.0 + 38.0 * amount) / (kSecond * kCeiling);
        for (auto& s : side_) s.gain.to (gain_ * std::clamp (kHeld / std::max (s.level, 1.0e-6), 1.0, 8.0), 32, false);
    }
    double before (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const double now = std::abs (x);
        // Below -54 dBFS it stops following, so that a pause does not bring the noise up.
        if (now > s.level) s.level += rise_ * (now - s.level); else s.level += fall_ * (std::max (now, s.level < 0.002 ? kHeld : 0.0) - s.level);
        return x * s.gain.next();
    }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        return kCeiling * second_.process (s.second, kSecond * s.sing.process (s.coupling.high (first_.process (s.first, x))));
    }
    double after (int c, double x) noexcept override { return side_[c].top.low (x); }

    Curve first_, second_;
    Side side_[2];
    double gain_ = 1.0, rise_ = 0.01, fall_ = 0.001;
};
} // namespace

void addSingingDistortion (Registry& r) { r.add ({ Singing::describe(), [] { return std::make_unique<Singing>(); } }); }
} // namespace mr::drive
