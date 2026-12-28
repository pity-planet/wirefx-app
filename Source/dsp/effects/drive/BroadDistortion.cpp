// A thick distortion from two paths side by side: the body of the note through a round
// stage whose supply gives in, everything above it through a hard one that is kept dark.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
class Broad final : public Voice
{
public:
    Broad() : Voice ({ 8, 40.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.broad"; i.name = "Broad Distortion"; i.category = "Drive"; i.reference = "BOSS FAT DS (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: "
                 "two stages side by side, a round one for what lies below 330 Hz whose supply gives in and recovers within 150 ms, a hard one for the rest, 16 to 52 dB of gain and the loss above 2.6 kHz are our idea of a thick, dense distortion.";
        i.params = commonParams ("drive", "Drive", 50);
        return i;
    }

private:
    static constexpr double kBody = 0.173, kEdge = 0.095;
    struct Side { Curve::Memory soft, hard; dsp::OnePole split, rest; dsp::Biquad top; Ramp gain, supply; double load = 0.0, pulled = 0.0; };

    void prepareVoice() override
    {
        soft_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.8, [] (double v) { return std::tanh (v); }); }, 14.0);
        hard_.set ([] (double x) { return shapes::hard (x, 0.25); }, 1.3);
        rise_ = 1.0 - std::exp (-1.0 / (0.012 * rate())); fall_ = 1.0 - std::exp (-1.0 / (0.150 * rate()));
        for (auto& s : side_) { s.split.set (coreRate(), 330.0); s.top.lowpass (rate(), 2600.0, 0.8); s.rest.set (rate(), 15.0); }
    }
    void resetVoice (int c) noexcept override
    {
        auto& s = side_[c];
        s.soft = soft_.rest(); s.hard = hard_.rest(); s.split.reset(); s.top.reset(); s.rest.reset(); s.load = s.pulled = 0.0;
        s.gain.to (gain_, 1, true); s.supply.to (1.0, 1, true);
    }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override
    {
        gain_ = dsp::dbToGain (16.0 + 36.0 * amount);
        for (auto& s : side_) { s.gain.to (gain_, 32, false); s.supply.to (1.0 / (1.0 + 0.35 * s.pulled), 32, false); }
    }
    double before (int c, double x) noexcept override
    {
        auto& s = side_[c];
        s.pulled += (s.load > s.pulled ? rise_ : fall_) * (s.load - s.pulled);
        s.supply.next();
        return x * s.gain.next();
    }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const double low = s.split.low (x), body = s.supply.value() * kBody;
        const double round = soft_.process (s.soft, low / body), edge = hard_.process (s.hard, (x - low) / kEdge);
        s.load = std::abs (round);
        return body * round + kEdge * edge;
    }
    double after (int c, double x) noexcept override { return side_[c].top.process (side_[c].rest.high (x)); }

    Curve soft_, hard_;
    Side side_[2];
    double gain_ = 1.0, rise_ = 0.01, fall_ = 0.001;
};
} // namespace

void addBroadDistortion (Registry& r) { r.add ({ Broad::describe(), [] { return std::make_unique<Broad>(); } }); }
} // namespace mr::drive
