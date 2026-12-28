// Two distortions side by side: a soft overdrive with two shelves, and a fuzz with an
// octave in front of it and a tone control that hollows out the middle.
#include "Desk.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
struct BoulderSide
{
    dsp::Oversampler over, fuzzOver;
    dsp::Biquad low, high, fuzzLow, fuzzHigh;
    dsp::OnePole offset, input, octaveRest, coupling, round, fuzzRest;
    Curve::Memory soft, first, second;
    Ramp gain, ceiling, level, push, octave, dark, bright;
};

class Boulder : public Desk<BoulderSide>
{
    enum { drive, level, low, high, sustain, fuzzLevel, fuzzTone, fuzz, octave };
public:
    Boulder() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.boulder", "Boulder Bass Drive", "Wounded Paw Battering Ram",
                        "Published and followed: an overdrive with Drive, Level, Low and High and a fuzz with Sustain, Tone, Level and an octave switch, in parallel, where the fuzz does not touch the overdrive. No drawing was found. "
                        "The uneven soft curve with 0 to 34 dB, the shelves at 100 Hz and 2.5 kHz, the fuzz with 40 to 75 dB in two steps, the rectifier for the octave and the blend of a 400 Hz low-pass with a 1.5 kHz high-pass are ours.",
                        { dial ("drive", "Drive", 0, 10, 5), dial ("level", "Level", 0, 10, 6), dial ("low", "Low", 0, 10, 5), dial ("high", "High", 0, 10, 5), dial ("sustain", "Sustain", 0, 10, 5),
                          dial ("fuzz-level", "Fuzz Level", 0, 10, 4), dial ("fuzz-tone", "Fuzz Tone", 0, 10, 5), toggle ("fuzz", "Fuzz", true), toggle ("octave", "Octave", false) });
    }

private:
    static constexpr double kFuzz = 0.10, kSecond = 6.0;
    // tanh around a point off its middle: the halves differ, but without a corner at rest.
    static double leaning (double x) noexcept { constexpr double b = 0.35; const double t = std::tanh (b); return (std::tanh (x + b) - t) / (1.0 - t * t); }

    void setUp() override
    {
        soft_.set (leaning, 14.0);
        first_.set ([] (double x) { return shapes::rounded (x, 2.0); }, 40.0);
        second_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.8, [] (double v) { return shapes::hard (v, 0.3); }); }, 1.4);
        both ([this] (BoulderSide& s)
        {
            s.over.setFactor (8); s.fuzzOver.setFactor (8);
            s.offset.set (rate(), 12.0); s.fuzzRest.set (rate(), 20.0); s.input.set (rate(), 45.0);
            s.octaveRest.set (8.0 * rate(), 40.0); s.coupling.set (8.0 * rate(), 90.0); s.round.set (8.0 * rate(), 5000.0);
            s.fuzzLow.lowpass (rate(), 400.0, 0.7071); s.fuzzHigh.highpass (rate(), 1500.0, 0.7071);
        });
    }
    void tune (bool now) noexcept override
    {
        const double d = std::pow (value (drive) / 10.0, 0.8), tone = value (fuzzTone) / 10.0;
        const double gain = dsp::dbToGain (34.0 * d), ceiling = 0.15 + 7.5 * std::pow (1.0 - d, 8.0), loud = value (fuzz) * levelGain (value (fuzzLevel), 5.0);
        both ([&] (BoulderSide& s)
        {
            s.low.lowShelf (rate(), 100.0, 0.7071, 2.4 * (value (low) - 5.0)); s.high.highShelf (rate(), 2500.0, 0.7071, 2.4 * (value (high) - 5.0));
            s.gain.to (gain / ceiling, kInterval, now); s.ceiling.to (ceiling, kInterval, now); s.level.to (levelGain (value (level), 6.6), kInterval, now);
            s.push.to (dsp::dbToGain (40.0 + 35.0 * std::pow (value (sustain) / 10.0, 0.8)) / (kFuzz * kSecond), kInterval, now); s.octave.to (value (octave), kInterval, now);
            s.dark.to (kFuzz * loud * (1.0 - tone) * 1.3, kInterval, now); s.bright.to (kFuzz * loud * tone * 2.4, kInterval, now);
        });
    }
    void clear (BoulderSide& s) noexcept override
    {
        s.over.reset(); s.fuzzOver.reset();
        for (auto* f : { &s.low, &s.high, &s.fuzzLow, &s.fuzzHigh }) f->reset();
        for (auto* f : { &s.offset, &s.input, &s.octaveRest, &s.coupling, &s.round, &s.fuzzRest }) f->reset();
        s.soft = soft_.rest(); s.first = first_.rest(); s.second = second_.rest();
    }
    double run (BoulderSide& s, double x) noexcept override
    {
        const double gain = s.gain.next(), ceiling = s.ceiling.next();
        double y = s.over.process (x, [&] (double v) { return ceiling * soft_.process (s.soft, gain * v); });
        y = s.level.next() * s.high.process (s.low.process (s.offset.high (y)));

        const double push = s.push.next(), up = s.octave.next(), dark = s.dark.next(), bright = s.bright.next();
        if (dark + bright <= 1.0e-7) { s.first = first_.rest(); s.second = second_.rest(); return y; }
        const double f = s.fuzzRest.high (s.fuzzOver.process (s.input.high (x), [&] (double v)
        {
            v += up * (s.octaveRest.high (2.0 * std::abs (v)) - v); // both halves up: twice the frequency
            return second_.process (s.second, kSecond * s.round.low (s.coupling.high (first_.process (s.first, push * v))));
        }));
        return y + dark * s.fuzzLow.process (f) + bright * s.fuzzHigh.process (f);
    }
    Curve soft_, first_, second_;
};
} // namespace

void addBoulderDrive (Registry& r) { enter<Boulder> (r); }
} // namespace mr::drive
