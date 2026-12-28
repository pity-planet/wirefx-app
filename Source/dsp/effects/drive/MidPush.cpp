// A mid boost with a coil: only the band it lifts goes through the core, which fills up.
// The more it is driven, the flatter the peak gets; lows and highs pass beside it.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
constexpr float kLevel = 27.0f;                                         // a boost is louder than bypass: Level takes that back

class MidPush final : public Voice
{
public:
    MidPush() : Voice ({ 4, 90.0, false, 0, true }) { setParameter (drive, 40.0f); setParameter (level, kLevel); }
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.mid-push"; i.name = "Mid Push"; i.category = "Drive"; i.reference = "BOSS MID BOOST (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: "
                 "a resonance of 9 dB at 750 Hz whose coil saturates beside the clean signal, up to 30 dB of gain and a soft bend of the sum from -6 dBFS on are our idea of a mid boost in front of an amplifier.";
        i.params = commonParams ("boost", "Boost", 40);
        i.params[level].def = kLevel;
        return i;
    }

private:
    static constexpr double kCore = 0.20;                               // the coil holds no more than this
    struct Side { Curve::Memory coil, sum; dsp::Svf ring; Ramp gain; };
    void prepareVoice() override
    {
        coil_.set ([] (double x) { return shapes::rounded (x, 2.5); }, 40.0);
        // Straight up to -6 dBFS, then a cubic bend into a ceiling of 0 dBFS.
        sum_.set ([] (double x) { const double over = std::min (std::abs (x) - 0.5, 0.75); return over <= 0.0 ? x : std::copysign (0.5 + over - over * over * over / 1.6875, x); }, 12.0);
        for (auto& s : side_) s.ring.set (coreRate(), 750.0, 1.1);
    }
    void resetVoice (int c) noexcept override { auto& s = side_[c]; s.coil = coil_.rest(); s.sum = sum_.rest(); s.ring.reset(); s.gain.to (gain_, 1, true); }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override { gain_ = dsp::dbToGain (30.0 * amount); for (auto& s : side_) s.gain.to (gain_, 32, false); }
    double before (int c, double x) noexcept override { return side_[c].gain.next() * x; }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const double band = s.ring.process (x).band / 1.1;              // 1 at the resonance
        return sum_.process (s.sum, x + 1.75 * kCore * coil_.process (s.coil, band / kCore));
    }

    Curve coil_, sum_;
    Side side_[2];
    double gain_ = 1.0;
};
} // namespace

void addMidPush (Registry& r) { r.add ({ MidPush::describe(), [] { return std::make_unique<MidPush>(); } }); }
} // namespace mr::drive
