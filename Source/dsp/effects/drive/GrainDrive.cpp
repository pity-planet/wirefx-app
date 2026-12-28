// An overdrive like an amplifier that breaks up: two stages that turn the wave over, as
// triodes do. Below, the current of a cathode runs out along a power law; above, the grid
// starts to hold the signal.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
class Grain final : public Voice
{
public:
    Grain() : Voice ({ 4, 60.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.grain"; i.name = "Grain Drive"; i.category = "Drive"; i.reference = "BOSS CRUNCH (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: "
                 "the maker calls it bright and like an amplifier breaking up. Two uneven stages with a high-pass at 120 Hz between them, 6 to 42 dB of gain and a lift of 5 dB at 2.8 kHz are our way there.";
        i.params = commonParams ("drive", "Drive", 50);
        return i;
    }

private:
    static constexpr double kSecond = 10.0;                             // dB of gain in the second stage
    struct Side { Curve::Memory first, second; Ramp in, out; dsp::OnePole coupling, offset; dsp::Biquad presence; };
    static double triode (double x) noexcept
    {
        const double u = x > 0.0 ? 1.2 * shapes::rounded (x / 1.2, 3.0) : std::max (x, -1.0);
        return (std::pow (1.0 + u, 1.5) - 1.0) / 1.5;
    }
    void prepareVoice() override
    {
        curve_.set (triode, 25.0);
        second_ = dsp::dbToGain (kSecond);
        for (auto& s : side_) { s.coupling.set (coreRate(), 120.0); s.offset.set (rate(), 20.0); s.presence.peak (rate(), 2800.0, 0.8, 5.0); }
    }
    void resetVoice (int c) noexcept override
    {
        auto& s = side_[c];
        s.first = s.second = curve_.rest(); s.coupling.reset(); s.offset.reset(); s.presence.reset();
        aim (s, true);
    }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override { amount_ = amount; for (auto& s : side_) aim (s, false); }
    void aim (Side& s, bool now) noexcept
    {
        // The clipper's ceiling comes down as Drive goes up: the lowest settings stay clean and the highest do not get louder and louder.
        const double rest = 1.0 - amount_, ceiling = 0.078 + (0.5 - 0.078) * rest * rest * rest;
        s.in.to (dsp::dbToGain (6.0 + 36.0 * amount_ - kSecond) / ceiling, 32, now);
        s.out.to (ceiling, 32, now);
    }
    double before (int c, double x) noexcept override { side_[c].in.next(); side_[c].out.next(); return x; }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const double first = -curve_.process (s.first, s.in.value() * x);
        return -s.out.value() * curve_.process (s.second, second_ * s.coupling.high (first));
    }
    double after (int c, double x) noexcept override { return side_[c].presence.process (side_[c].offset.high (x)); }

    Curve curve_;
    Side side_[2];
    double amount_ = 0.5, second_ = 1.0;
};
} // namespace

void addGrainDrive (Registry& r) { r.add ({ Grain::describe(), [] { return std::make_unique<Grain>(); } }); }
} // namespace mr::drive
