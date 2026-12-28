// A handheld megaphone: a carbon microphone, a narrow amplifier that runs out of battery,
// and a horn with three resonances.
#include "Desk.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
struct HornSide
{
    dsp::Oversampler over, dry;
    dsp::Biquad band[4], peak[3];
    dsp::OnePole rest, out, lean;
    Curve::Memory carbon, amp;
    Ramp press, gain, level, mix;
};

class PaperHorn : public Desk<HornSide>
{
    enum { drive, center, width, level, mix };
public:
    PaperHorn() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.paper-horn", "Paper Horn", "Handheld megaphone (generic)",
                        "Not after one device. The microphone is a carbon button in series with a resistor: its grains touch better under pressure and lose contact when the pressure goes, which bends the wave to one side, more so the louder it is. "
                        "Behind it a band-pass with fourth-order slopes, a clipping amplifier whose bias climbs with the level, and three horn resonances at 0.9, 1.7 and 3.1 kHz. Width is in octaves. All values are ours.",
                        { dial ("drive", "Drive", 0, 100, 50, mr::Unit::percent), sweep ("center", "Center", 500, 3000, 1400), dial ("width", "Width", 0.5, 3.0, 1.6), dial ("level", "Level", -24, 12, 0, mr::Unit::decibel), dial ("mix", "Mix", 0, 100, 100, mr::Unit::percent) });
    }

private:
    static constexpr double kCeiling = 0.12;
    void setUp() override
    {
        // Resistance R / (1 + x) against a load of R; contact is lost at x = -1.
        carbon_.set ([] (double x) { const double p = std::max (x, -1.0); return p / (1.0 + 0.5 * p); }, 60.0);
        amp_.set ([] (double x) { return shapes::hard (x, 0.35); }, 1.4);
        both ([this] (HornSide& s)
        {
            s.over.setFactor (4); s.dry.setFactor (4); s.rest.set (4.0 * rate(), 40.0); s.lean.set (4.0 * rate(), 8.0); s.out.set (rate(), 100.0);
            constexpr double hz[3] { 900.0, 1700.0, 3100.0 };
            for (int i = 0; i < 3; ++i) s.peak[i].peak (rate(), hz[i], 5.0, 6.0);
        });
    }
    void tune (bool now) noexcept override
    {
        const double d = value (drive) / 100.0, press = 0.4 * std::pow (12.0, d), gain = dsp::dbToGain (30.0 * d) / kCeiling;
        const double half = std::pow (2.0, 0.5 * value (width)), low = value (center) / half, high = value (center) * half;
        both ([&] (HornSide& s)
        {
            s.press.to (press, kInterval, now); s.gain.to (gain / press, kInterval, now);
            s.band[0].highpass (4.0 * rate(), low, 0.5412); s.band[1].highpass (4.0 * rate(), low, 1.3066);
            s.band[2].lowpass (4.0 * rate(), high, 0.5412); s.band[3].lowpass (4.0 * rate(), high, 1.3066);
            s.level.to (1.1 * kCeiling * dsp::dbToGain (value (level)), kInterval, now); s.mix.to (value (mix) / 100.0, kInterval, now);
        });
    }
    void clear (HornSide& s) noexcept override
    {
        s.over.reset(); s.dry.reset(); s.rest.reset(); s.out.reset(); s.lean.reset(); s.carbon = carbon_.rest(); s.amp = amp_.rest();
        for (auto& f : s.band) f.reset();
        for (auto& f : s.peak) f.reset();
    }
    double run (HornSide& s, double x) noexcept override
    {
        const double press = s.press.next(), gain = s.gain.next(), mix = s.mix.next();
        double y = s.over.process (x, [&] (double v)
        {
            v = s.rest.high (carbon_.process (s.carbon, press * v));
            for (auto& f : s.band) v = f.process (v);
            // A single transistor whose bias climbs with the level: one half of the wave gets longer.
            return amp_.process (s.amp, gain * (v + 0.7 * s.lean.low (std::abs (v))));
        });
        y = s.out.high (y);
        for (auto& f : s.peak) y = f.process (y);
        y *= s.level.next();
        const double dry = s.dry.process (x, [] (double v) { return v; });
        return dry + mix * (y - dry);
    }
    Curve carbon_, amp_;
};
} // namespace

void addPaperHorn (Registry& r) { enter<PaperHorn> (r); }
} // namespace mr::drive
