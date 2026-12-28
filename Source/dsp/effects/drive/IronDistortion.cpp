// A distortion for heavy riffs: tight lows, two hard stages with a filter between them, and
// the middle taken out.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
constexpr const char* kPublished = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: ";

class Iron : public Voice
{
public:
    Iron() : Voice ({ 8, 220.0, true, 0, true }) {}
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.iron"; i.name = "Iron Distortion"; i.category = "Drive"; i.reference = "BOSS METAL DS (GX-10/GX-100, GT-1000)";
        i.note = std::string (kPublished) + "the high-pass at 220 Hz in front, the two hard stages, 30 to 66 dB of gain and the dip of 8 dB at 550 Hz behind them are our idea of a sound for heavy riffs.";
        i.params = commonParams ("drive", "Drive", 50);
        return i;
    }

private:
    static constexpr double kCeiling = 0.2, kSecond = 6.3;              // 16 dB for the second stage
    struct Side { Curve::Memory first, second; dsp::Biquad between, scoop, presence; Ramp gain; };

    void prepareVoice() override
    {
        first_.set ([] (double x) { return shapes::hard (x, 0.4); }, 1.5);
        second_.set ([] (double x) { return shapes::hard (x, 0.15); }, 1.2);
        for (auto& s : side_)
        {
            s.between.lowpass (coreRate(), 6000.0, 0.7071);
            s.scoop.peak (rate(), 550.0, 0.8, -8.0); s.presence.peak (rate(), 2500.0, 0.9, 4.0);
        }
    }
    void resetVoice (int c) noexcept override
    {
        auto& s = side_[c];
        s.first = first_.rest(); s.second = second_.rest();
        s.between.reset(); s.scoop.reset(); s.presence.reset(); s.gain.to (gain_, 1, true);
    }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override
    {
        gain_ = dsp::dbToGain (30.0 + 36.0 * amount) / (kSecond * kCeiling);
        for (auto& s : side_) s.gain.to (gain_, 32, false);
    }
    double before (int c, double x) noexcept override { return x * side_[c].gain.next(); }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        return kCeiling * second_.process (s.second, kSecond * s.between.process (first_.process (s.first, x)));
    }
    double after (int c, double x) noexcept override { return side_[c].presence.process (side_[c].scoop.process (x)); }

    Curve first_, second_;
    Side side_[2];
    double gain_ = 1.0;
};
} // namespace

void addIronDistortion (Registry& r) { r.add ({ Iron::describe(), [] { return std::make_unique<Iron>(); } }); }
} // namespace mr::drive
