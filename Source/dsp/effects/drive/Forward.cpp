// A lead booster that goes behind or on top of a drive: two shelves, a broad lift of the
// middle and a soft limiter.
#include "Desk.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
struct ForwardSide { dsp::Oversampler over; dsp::Biquad low, high, middle; Curve::Memory limit; Ramp level; };

class Forward : public Desk<ForwardSide>
{
    enum { low, high, level };
public:
    Forward() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.forward", "Forward", "BOSS SOLO (ME-90)",
                        "The three controls and their ranges are published, the rest is ours: shelves at 160 Hz and 2.8 kHz, a broad lift of 8 dB at 1.1 kHz, a soft limiter from -6 dBFS and up to 14 dB of level. "
                        "Level starts near its low end so that switching the block on does not jump.",
                        { dial ("low", "Low", 0, 99, 50), dial ("high", "High", 0, 99, 50), dial ("level", "Level", 0, 99, 8) });
    }

private:
    void setUp() override
    {
        limit_.set ([] (double x) { const double a = std::abs (x); return a <= 0.5 ? x : std::copysign (0.5 + 0.5 * std::tanh (2.0 * a - 1.0), x); }, 7.0);
        both ([this] (ForwardSide& s) { s.over.setFactor (2); s.middle.peak (rate(), 1100.0, 0.7, 8.0); });
    }
    void tune (bool now) noexcept override
    {
        const auto turned = [this] (int p) { const double v = value (p) - 50.0; return v < 0.0 ? v / 50.0 : v / 49.0; };
        both ([&] (ForwardSide& s)
        {
            s.low.lowShelf (rate(), 160.0, 0.7071, 10.0 * turned (low));
            s.high.highShelf (rate(), 2800.0, 0.7071, 10.0 * turned (high));
            s.level.to (dsp::dbToGain (14.0 * value (level) / 99.0), kInterval, now);
        });
    }
    void clear (ForwardSide& s) noexcept override { s.over.reset(); s.low.reset(); s.high.reset(); s.middle.reset(); s.limit = limit_.rest(); }
    double run (ForwardSide& s, double x) noexcept override
    {
        x = s.middle.process (s.high.process (s.low.process (x)));
        return kTrim * s.level.next() * s.over.process (x, [&] (double v) { return limit_.process (s.limit, v); });
    }
    static constexpr double kTrim = 0.9;       // what the lift adds to the loudness
    Curve limit_;
};
} // namespace

void addForward (Registry& r) { enter<Forward> (r); }
} // namespace mr::drive
