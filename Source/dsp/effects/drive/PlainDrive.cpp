// An overdrive that leaves the tone of the instrument alone: the wave is bent like a
// logarithm, never cut, between a loss of the treble and its exact opposite.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
// Treble down in front of the curve and up again behind it. Small signals come out as they
// went in; the body of the note does the bending, and the top stays open over it.
class Lens
{
public:
    void set (double fs, double hz, double db) noexcept
    {
        const double z = fs / (dsp::kPi * hz), p = z * dsp::dbToGain (-db);
        b0_ = (1.0 + z) / (1.0 + p); b1_ = (1.0 - z) / (1.0 + p); a1_ = (1.0 - p) / (1.0 + p);
    }
    void reset() noexcept { x_ = y_ = u_ = v_ = 0.0; }
    double in (double x)  noexcept { const double y = b0_ * x + b1_ * x_ - a1_ * y_; x_ = x; y_ = y; return y; }
    double out (double x) noexcept { const double y = (x + a1_ * u_ - b1_ * v_) / b0_; u_ = x; v_ = y; return y; }
private:
    double b0_ = 1.0, b1_ = 0.0, a1_ = 0.0, x_ = 0.0, y_ = 0.0, u_ = 0.0, v_ = 0.0;
};

class Plain final : public Voice
{
public:
    Plain() : Voice ({ 4, 40.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.plain"; i.name = "Plain Drive"; i.category = "Drive"; i.reference = "BOSS NATURAL OD (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: "
                 "a curve like a logarithm that bends the wave but never cuts it, 10 dB less treble in front of it and as much more behind it, and up to 36 dB of gain are our idea of an overdrive that leaves the instrument's tone alone.";
        i.params = commonParams ("drive", "Drive", 50);
        return i;
    }

private:
    struct Side { Curve::Memory memory; Ramp in, out; Lens lens; };
    void prepareVoice() override
    {
        // Four soft limiters side by side, each 8 dB later than the one before: together a logarithm.
        curve_.set ([] (double x) { double sum = 0.0, reach = 1.0; for (int k = 0; k < 4; ++k, reach *= 2.5) sum += 0.25 * reach * std::tanh (x / reach); return sum; }, 120.0);
        for (auto& s : side_) s.lens.set (coreRate(), 2400.0, -10.0);
    }
    void resetVoice (int c) noexcept override { side_[c].memory = curve_.rest(); side_[c].lens.reset(); aim (side_[c], true); }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override { amount_ = amount; for (auto& s : side_) aim (s, false); }
    void aim (Side& s, bool now) noexcept
    {
        // The place where it begins to bend comes down as Drive goes up, so that it does not get louder and louder.
        const double rest = 1.0 - amount_, start = 0.0085 + 0.30 * rest * rest * rest * rest * rest;
        s.in.to (dsp::dbToGain (36.0 * amount_) / start, 32, now);
        s.out.to (start, 32, now);
    }
    double before (int c, double x) noexcept override { side_[c].in.next(); side_[c].out.next(); return x; }
    double core (int c, double x) noexcept override { auto& s = side_[c]; return s.lens.out (s.out.value() * curve_.process (s.memory, s.in.value() * s.lens.in (x))); }

    Curve curve_;
    Side side_[2];
    double amount_ = 0.5;
};
} // namespace

void addPlainDrive (Registry& r) { r.add ({ Plain::describe(), [] { return std::make_unique<Plain>(); } }); }
} // namespace mr::drive
