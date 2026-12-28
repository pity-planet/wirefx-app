// A distortion that adapts: a tilt in front of the clipper follows the register that is
// played and is undone behind it, and the clipper's ceiling follows the hand, so that a
// soft note is as distorted as a hard one and still comes out softer.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
class EvenHand final : public Voice
{
public:
    EvenHand() : Voice ({ 8, 70.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.even-hand"; i.name = "Even Hand Distortion"; i.category = "Drive"; i.reference = "BOSS A-DIST (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: "
                 "the maker says that it adapts its clipping across the range of the guitar. Ours measures in three bands where the energy lies and leans a filter by up to 9 dB in front of the one clipper, and back again behind it. "
                 "The clipper's ceiling follows the level at a third of the pace, so the distortion stays even while a note fades. 10 to 50 dB of gain are ours as well.";
        i.params = commonParams ("drive", "Drive", 50);
        return i;
    }

private:
    static constexpr double kPlayed = 0.25, kLean = 9.0;                // level that gets the usual ceiling; dB between the two halves
    struct Side
    {
        Curve::Memory memory;
        dsp::OnePole lowBand, midBand, tilt, back;
        double energy[3] {}, place = 0.5, level = 0.0;                  // place: 0 lowest register, 1 highest
        Ramp low, high, out, lowBack, highBack;
        dsp::Biquad open;
    };
    void prepareVoice() override
    {
        curve_.set ([] (double x) { return shapes::hard (x, 0.5); }, 1.55);
        glide_ = 1.0 - std::exp (-1.0 / (0.020 * rate())); rise_ = 1.0 - std::exp (-1.0 / (0.008 * rate())); fall_ = 1.0 - std::exp (-1.0 / (0.140 * rate()));
        for (auto& s : side_) { s.lowBand.set (rate(), 200.0); s.midBand.set (rate(), 600.0); s.tilt.set (rate(), 420.0); s.back.set (rate(), 420.0); s.open.highShelf (rate(), 3000.0, 0.6, 4.0); }
    }
    void resetVoice (int c) noexcept override
    {
        auto& s = side_[c];
        s.memory = curve_.rest(); s.open.reset();
        for (auto* f : { &s.lowBand, &s.midBand, &s.tilt, &s.back }) f->reset();
        for (double& e : s.energy) e = 0.0;
        s.place = 0.5; s.level = 0.0;
        aim (s, true);
    }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override { gain_ = dsp::dbToGain (10.0 + 40.0 * amount); for (auto& s : side_) aim (s, false); }
    void aim (Side& s, bool now) noexcept
    {
        // With only these gentle splits a note of 100 Hz lies at 0.1, one of 1 kHz at 0.8.
        const double sum = s.energy[0] + s.energy[1] + s.energy[2];
        if (sum > 1.0e-10) s.place = std::clamp (((0.5 * s.energy[1] + s.energy[2]) / sum - 0.1) / 0.7, 0.0, 1.0);
        const double ceiling = 0.121 * std::pow (std::clamp (s.level / kPlayed, 0.02, 2.0), 0.3), lows = dsp::dbToGain (kLean * (s.place - 1.0)), highs = dsp::dbToGain (0.5 * kLean * (1.0 - s.place));
        s.low.to (gain_ * lows / ceiling, 32, now); s.high.to (gain_ * highs / ceiling, 32, now);
        s.lowBack.to (std::sqrt (1.0 / lows), 32, now); s.highBack.to (1.0 / highs, 32, now);
        s.out.to (ceiling, 32, now);
    }
    double before (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const double low = s.lowBand.low (x), rest = x - low, mid = s.midBand.low (rest), band[3] { low, mid, rest - mid }, now = std::abs (x);
        for (int b = 0; b < 3; ++b) s.energy[b] += glide_ * (band[b] * band[b] - s.energy[b]);
        s.level += (now > s.level ? rise_ : fall_) * (now - s.level);
        s.out.next();
        const double below = s.tilt.low (x);
        return s.low.next() * below + s.high.next() * (x - below);
    }
    double core (int c, double x) noexcept override { return side_[c].out.value() * curve_.process (side_[c].memory, x); }
    double after (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const double below = s.back.low (x);
        return s.open.process (s.lowBack.next() * below + s.highBack.next() * (x - below));
    }

    Curve curve_;
    Side side_[2];
    double gain_ = 1.0, glide_ = 0.001, rise_ = 0.01, fall_ = 0.001;
};
} // namespace

void addEvenHandDistortion (Registry& r) { r.add ({ EvenHand::describe(), [] { return std::make_unique<EvenHand>(); } }); }
} // namespace mr::drive
