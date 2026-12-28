// A treble boost of the old kind: a small coupling capacitor, one transistor that gives
// way softly on one side and hits a wall on the other, and a working point that the
// playing moves.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
constexpr float kLevel = 30.0f;                                         // a boost is louder than bypass: Level takes that back

class TopPush final : public Voice
{
public:
    TopPush() : Voice ({ 4, 120.0, false, 0, true }) { setParameter (drive, 40.0f); setParameter (level, kLevel); }
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.top-push"; i.name = "Top Push"; i.category = "Drive"; i.reference = "BOSS TREBLE BOOST (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: "
                 "a coupling capacitor that lets the highs through first, 12 dB above the lows, one stage with a soft and a hard side whose working point drifts while the signal is loud, and up to 30 dB of gain are our idea of a treble boost.";
        i.params = commonParams ("boost", "Boost", 40);
        i.params[level].def = kLevel;
        return i;
    }

private:
    struct Side { Curve::Memory curve; dsp::OnePole capacitor, rest; Ramp gain; double shift = 0.0; };
    void prepareVoice() override
    {
        curve_.set ([] (double x) { return x >= 0.0 ? 1.4 * std::tanh (x / 1.4) : 0.55 * shapes::hard (x / 0.55, 0.7); }, 12.0);
        fill_ = 1.0 - std::exp (-1.0 / (0.006 * coreRate())); leak_ = std::exp (-1.0 / (0.060 * coreRate()));
        for (auto& s : side_) { s.capacitor.set (rate(), 2400.0); s.rest.set (rate(), 15.0); }
    }
    void resetVoice (int c) noexcept override { auto& s = side_[c]; s.curve = curve_.rest(); s.capacitor.reset(); s.rest.reset(); s.shift = 0.0; s.gain.to (gain_, 1, true); }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override { gain_ = dsp::dbToGain (30.0 * amount); for (auto& s : side_) s.gain.to (gain_, 32, false); }
    double before (int c, double x) noexcept override { auto& s = side_[c]; return s.gain.next() * (x + 2.98 * s.capacitor.high (x)); }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const double in = x - s.shift, over = in - 0.35;
        s.shift = over > 0.0 ? s.shift + fill_ * 0.5 * std::min (over, 1.5) : s.shift * leak_;
        return curve_.process (s.curve, in);
    }
    double after (int c, double x) noexcept override { return 0.87 * side_[c].rest.high (x); }

    Curve curve_;
    Side side_[2];
    double gain_ = 1.0, fill_ = 0.001, leak_ = 0.999;
};
} // namespace

void addTopPush (Registry& r) { r.add ({ TopPush::describe(), [] { return std::make_unique<TopPush>(); } }); }
} // namespace mr::drive
