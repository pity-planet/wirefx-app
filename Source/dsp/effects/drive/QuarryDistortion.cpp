// More gain than any other block here, spread over three stages.
#include "Desk.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
struct QuarrySide
{
    dsp::Oversampler over;
    dsp::OnePole input, high1, high2, low1, low2, rest;
    dsp::Biquad bass, mid, treble;
    Curve::Memory stage[3];
    Ramp first, later, level, open;
    double listen = 0.0;
};

class Quarry : public Desk<QuarrySide>
{
    enum { drive, bass, mid, treble, level };
public:
    Quarry() : Desk (describe()) {}
    static EffectInfo describe()
    {
        const auto percent = mr::Unit::percent;
        return behaves ("drive.quarry", "Quarry Distortion", "Line 6 L6 Distortion",
                        "Of the original only the five controls and \"very high gain\" are known. Ours: 35 to 78 dB in three stages, none of which is pushed more than 25 dB over its limit by the one before, high-passes at 90 and 250 Hz and low-passes at 7 kHz between them, "
                        "an EQ of 15 dB at 100 Hz, 700 Hz and 3.2 kHz, and an expander below -62 dBFS that keeps the hiss of a pickup down.",
                        { dial ("drive", "Drive", 0, 100, 50, percent), dial ("bass", "Bass", 0, 100, 50, percent), dial ("mid", "Mid", 0, 100, 50, percent), dial ("treble", "Treble", 0, 100, 50, percent), dial ("level", "Output", 0, 100, 50, percent) });
    }

private:
    static constexpr double kCeiling = 0.135;
    void setUp() override
    {
        stage_[0].set ([] (double x) { return shapes::rounded (x, 2.0); }, 60.0);
        stage_[1].set ([] (double x) { return shapes::lopsided (x, 1.0, 0.85, [] (double v) { return shapes::rounded (v, 2.5); }); }, 30.0);
        stage_[2].set ([] (double x) { return shapes::hard (x, 0.3); }, 1.35);
        fall_ = std::exp (-1.0 / (0.050 * rate()));
        both ([this] (QuarrySide& s)
        {
            const double core = 8.0 * rate();
            s.over.setFactor (8); s.input.set (rate(), 70.0);
            s.high1.set (core, 90.0); s.high2.set (core, 250.0); s.low1.set (core, 7000.0); s.low2.set (core, 7000.0); s.rest.set (rate(), 10.0);
        });
    }
    void tune (bool now) noexcept override
    {
        const double d = value (drive) / 100.0, later = 15.0 + 10.0 * d, first = 35.0 + 43.0 * d - dsp::gainToDb (kCeiling) - 2.0 * later;
        both ([&] (QuarrySide& s)
        {
            if (now) s.listen = 0.0;
            s.bass.peak (rate(), 100.0, 0.7, 0.3 * (value (bass) - 50.0)); s.mid.peak (rate(), 700.0, 0.7, 0.3 * (value (mid) - 50.0)); s.treble.peak (rate(), 3200.0, 0.7, 0.3 * (value (treble) - 50.0));
            s.first.to (dsp::dbToGain (first), kInterval, now); s.later.to (dsp::dbToGain (later), kInterval, now); s.level.to (kCeiling * levelGain (value (level), 50.0), kInterval, now);
            // 12 dB less out for every 6 dB less in.
            s.open.to (dsp::dbToGain (std::min (0.0, dsp::gainToDb (std::max (s.listen, 1.0e-8)) + 62.0)), kInterval, now);
        });
    }
    void clear (QuarrySide& s) noexcept override
    {
        s.over.reset(); s.input.reset(); s.high1.reset(); s.high2.reset(); s.low1.reset(); s.low2.reset(); s.rest.reset(); s.bass.reset(); s.mid.reset(); s.treble.reset();
        for (int i = 0; i < 3; ++i) s.stage[i] = stage_[i].rest();
        s.listen = 0.0;
    }
    double run (QuarrySide& s, double x) noexcept override
    {
        s.listen = std::max (std::abs (x), s.listen * fall_);
        const double first = s.first.next(), later = s.later.next();
        double y = s.over.process (s.input.high (x), [&] (double v)
        {
            v = s.low1.low (s.high1.high (stage_[0].process (s.stage[0], first * v)));
            v = s.low2.low (s.high2.high (stage_[1].process (s.stage[1], later * v)));
            return stage_[2].process (s.stage[2], later * v);
        });
        y = s.treble.process (s.mid.process (s.bass.process (s.rest.high (y))));
        return s.level.next() * s.open.next() * y;
    }
    Curve stage_[3];
    double fall_ = 0.0;
};
} // namespace

void addQuarryDistortion (Registry& r) { enter<Quarry> (r); }
} // namespace mr::drive
