// Fewer samples and fewer bits. The folded tones are the effect, so nothing is done
// against them; only the moments of holding are placed between the host's samples, so that
// a rate that does not divide the host's adds no beating of its own.
#include "Desk.h"

namespace mr::drive
{
namespace
{
struct GridSide { double before = 0.0, held = 0.0, phase = 0.0; dsp::Biquad low[2]; Ramp mix, level, smooth; };

class Grid : public Desk<GridSide>
{
    enum { bits, holdRate, mix, level, smooth };
public:
    Grid() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.grid", "Grid Crusher", "Line 6 Bitcrusher",
                        "Published and followed: word length and sample rate reduced with their noise and folding, and Mix and Level. Bits may be fractional, the step is 2^(1 - bits) of full scale. "
                        "Smooth is ours: a filter of fourth order that closes down to half the chosen rate. A rate above the host's has no effect.",
                        { dial ("bits", "Bits", 1, 24, 10), sweep ("rate", "Sample Rate", 500, 48000, 16000), dial ("mix", "Mix", 0, 100, 100, mr::Unit::percent),
                          dial ("level", "Level", -24, 12, 0, mr::Unit::decibel), dial ("smooth", "Smooth", 0, 100, 0, mr::Unit::percent) });
    }

private:
    void tune (bool now) noexcept override
    {
        step_ = std::pow (2.0, 1.0 - value (bits)); per_ = 1.0 / step_;
        advance_ = std::min (1.0, value (holdRate) / rate());
        const double s01 = value (smooth) / 100.0, half = 0.5 * advance_ * rate(), hz = std::pow (half, s01) * std::pow (0.49 * rate(), 1.0 - s01);
        both ([&] (GridSide& s)
        {
            s.low[0].lowpass (rate(), hz, 0.5412); s.low[1].lowpass (rate(), hz, 1.3066);
            s.mix.to (value (mix) / 100.0, kInterval, now); s.level.to (dsp::dbToGain (value (level)), kInterval, now);
            s.smooth.to (std::min (1.0, 20.0 * s01), kInterval, now); // out of the way at 0
        });
    }
    void clear (GridSide& s) noexcept override { s.before = s.held = s.phase = 0.0; for (auto& f : s.low) f.reset(); }
    double run (GridSide& s, double x) noexcept override
    {
        // The step falls `late` of a sample before now. The signal is read there, and this
        // sample gets the mean of the old and the new value over its length.
        const auto fewerBits = [this] (double v) { return std::clamp (step_ * std::nearbyint (v * per_), -1.0, 1.0); };
        double y = s.held;
        if (advance_ >= 1.0) y = s.held = fewerBits (x);
        else if ((s.phase += advance_) >= 1.0 - 1.0e-9)
        {
            s.phase = std::max (0.0, s.phase - 1.0);
            const double late = std::min (1.0, s.phase / advance_), next = fewerBits (x + late * (s.before - x));
            y = s.held + late * (next - s.held);
            s.held = next;
        }
        s.before = x;
        const double smooth = s.smooth.next();
        const double low = s.low[1].process (s.low[0].process (y));
        y += smooth * (low - y);
        return s.level.next() * (x + s.mix.next() * (y - x));
    }
    double step_ = 1.0, per_ = 1.0, advance_ = 1.0;
};
} // namespace

void addGridCrusher (Registry& r) { enter<Grid> (r); }
} // namespace mr::drive
