// A distortion for everything, built like the classic orange kind: an uneven booster that
// overloads by itself, a pair of diodes behind it, and a tone network with a hollow middle.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
class Workhorse final : public Voice
{
public:
    Workhorse() : Voice ({ 8, 75.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.workhorse"; i.name = "Workhorse Distortion"; i.category = "Drive"; i.reference = "BOSS DIST (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: "
                 "an uneven booster that charges its coupling capacitor, a pair of diodes that clips behind it, 16 to 50 dB of gain, and a low and a high path that leave a dip near 600 Hz between them are our idea of a distortion for everything.";
        i.params = commonParams ("drive", "Drive", 50);
        return i;
    }

private:
    static constexpr double kCeiling = 0.395, kDiodes = 3.2;             // the diodes get 10 dB more than they let pass
    struct Side { Curve::Memory boost, diodes; Ramp gain; dsp::OnePole input, round, low, high, rest; double charge = 0.0; };
    void prepareVoice() override
    {
        boost_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.45, [] (double v) { return shapes::rounded (v, 2.0); }); }, 40.0);
        diodes_.set ([] (double x) { return shapes::rounded (x, 3.5); }, 8.0);
        fill_ = 1.0 - std::exp (-1.0 / (0.004 * coreRate())); leak_ = std::exp (-1.0 / (0.045 * coreRate()));
        for (auto& s : side_) { s.input.set (rate(), 150.0); s.round.set (coreRate(), 7200.0); s.low.set (rate(), 270.0); s.high.set (rate(), 1300.0); s.rest.set (rate(), 15.0); }
    }
    void resetVoice (int c) noexcept override
    {
        auto& s = side_[c];
        s.boost = boost_.rest(); s.diodes = diodes_.rest(); s.gain.to (gain_, 1, true); s.charge = 0.0;
        for (auto* f : { &s.input, &s.round, &s.low, &s.high, &s.rest }) f->reset();
    }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override
    {
        gain_ = dsp::dbToGain (16.0 + 34.0 * amount) / (kCeiling * kDiodes);
        for (auto& s : side_) s.gain.to (gain_, 32, false);
    }
    double before (int c, double x) noexcept override { return side_[c].gain.next() * side_[c].input.high (x); }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        // What pushes the booster beyond its upper limit stays in the capacitor and moves the wave down.
        const double in = x - s.charge, over = in - 1.0;
        s.charge = over > 0.0 ? s.charge + fill_ * std::min (over, 6.0) : s.charge * leak_;
        return kCeiling * diodes_.process (s.diodes, s.round.low (kDiodes * boost_.process (s.boost, in)));
    }
    double after (int c, double x) noexcept override
    {
        auto& s = side_[c];
        x = s.rest.high (x);
        return 0.62 * s.low.low (x) + 0.95 * s.high.high (x);
    }

    Curve boost_, diodes_;
    Side side_[2];
    double gain_ = 1.0, fill_ = 0.001, leak_ = 0.999;
};
} // namespace

void addWorkhorseDistortion (Registry& r) { r.add ({ Workhorse::describe(), [] { return std::make_unique<Workhorse>(); } }); }
} // namespace mr::drive
