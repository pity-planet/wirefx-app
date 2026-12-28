// A bass drive that measures the string and distorts it in proportion: soft playing growls as well
// as hard playing, and the hard stroke is still louder, because the level is taken off in front of the
// curve and put back behind it.
#include "Desk.h"
#include "Listening.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
struct EstuarySide
{
    Listening ear;
    dsp::Oversampler wet, dry;
    dsp::OnePole rumble, rest, warm;
    dsp::Biquad lowBand, highBand, growl, low, high, top, box[3];
    Curve::Memory bottom, grit;
    Ramp gainLow, backLow, gainHigh, backHigh, pick, clean, dirt, out;
};

class Estuary final : public Desk<EstuarySide>
{
    enum { drive, blend, low, high, level, output };
public:
    Estuary() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.estuary", "Estuary Bass Drive", "BOSS BB-1X Bass Driver",
                        "Published and followed: Drive, Low, High, Level and a Blend of the direct and the distorted sound; a processor that takes dynamics and register apart, so that the touch survives much drive and the core of the bass stays; "
                        "and a second output for the mixer that keeps the character of a bass amp (Output, Line). How the original does it, and all its figures, are not public. "
                        "Ours: two paths that meet at 260 Hz, each with a level that is taken off before its curve and mostly put back behind it; the lower one only thickens, the upper one growls around 700 Hz; the pick's click passes for 20 ms. "
                        "Line rolls off above 4.5 kHz with a lift at 80 Hz and at 2.4 kHz.",
                        { dial ("drive", "Drive", 0, 10, 4), dial ("blend", "Blend", 0, 10, 7), dial ("low", "Low", 0, 10, 5), dial ("high", "High", 0, 10, 5), dial ("level", "Level", 0, 10, 5),
                          picker ("output", "Output", 0, { "Amp", "Line" }) });
    }

private:
    static constexpr double kPlayed = 0.12;            // the level that counts as normal playing
    void setUp() override
    {
        thick_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.8, [] (double v) { return std::tanh (v); }); }, 14.0);
        grit_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.7, [] (double v) { return shapes::rounded (v, 3.0); }); }, 14.0);
        both ([this] (EstuarySide& s)
        {
            s.wet.setFactor (4); s.dry.setFactor (4); s.ear.prepare (rate()); s.rumble.set (rate(), 22.0); s.rest.set (4.0 * rate(), 20.0); s.warm.set (4.0 * rate(), 5000.0);
            s.lowBand.lowpass (4.0 * rate(), 260.0, 0.7071); s.highBand.highpass (4.0 * rate(), 260.0, 0.7071); s.growl.peak (4.0 * rate(), 700.0, 0.7, 6.0);
        });
    }
    void tune (bool now) noexcept override
    {
        const double turned = value (drive) / 10.0, bass = value (low) / 5.0 - 1.0, air = value (high) / 5.0 - 1.0, mixed = value (blend) / 10.0;
        const bool line = picked (output) == 1;
        both ([&] (EstuarySide& s)
        {
            if (now) s.ear.reset(); else s.ear.think (kInterval);
            // How far the string is from normal playing. Seven tenths of it are hidden from the curve.
            const double off = std::clamp (s.ear.levelDb() - dsp::gainToDb (kPlayed), -30.0, 12.0), hidden = -0.7 * off, chord = s.ear.chord();
            const double deep = 4.0 + 16.0 * turned + 3.0 * bass - 4.0 * chord, sharp = 6.0 + 40.0 * std::pow (turned, 0.85) + 2.0 * air - 5.0 * chord;
            s.gainLow.to (dsp::dbToGain (deep + hidden) / 0.2, kInterval, now);
            s.gainHigh.to (dsp::dbToGain (sharp + hidden) / 0.1, kInterval, now);
            // Put back what was hidden, and what the gain of a sound that does not clip yet would add.
            const auto kept = [] (double gain, double ceiling) { return dsp::dbToGain (-std::max (0.0, gain - dsp::gainToDb (ceiling / kPlayed))); };
            s.backLow.to (0.2 * dsp::dbToGain (-hidden) * kept (deep, 0.2) * 1.05, kInterval, now);
            s.backHigh.to (0.1 * dsp::dbToGain (-hidden + 1.5 + 3.0 * turned) * kept (sharp, 0.1), kInterval, now);
            s.pick.to (0.35 * s.ear.stroke() * (1.0 + 0.5 * air), kInterval, now);
            s.low.lowShelf (rate(), 95.0, 0.7, 10.0 * bass); s.high.highShelf (rate(), 1900.0, 0.6, 11.0 * air);
            s.top.lowpass (rate(), 5200.0 * std::pow (2.0, 0.8 * air), 0.65);
            if (line) { s.box[0].peak (rate(), 80.0, 0.9, 3.0); s.box[1].peak (rate(), 2400.0, 1.0, 3.0); s.box[2].lowpass (rate(), 4500.0, 0.8); }
            s.dirt.to (mixed, kInterval, now); s.clean.to (1.0 - mixed, kInterval, now); s.out.to (levelGain (value (level), 5.0), kInterval, now);
        });
        line_ = line;
    }
    void clear (EstuarySide& s) noexcept override
    {
        s.ear.reset(); s.wet.reset(); s.dry.reset(); for (auto* f : { &s.rumble, &s.rest, &s.warm }) f->reset();
        for (auto* f : { &s.lowBand, &s.highBand, &s.growl, &s.low, &s.high, &s.top, &s.box[0], &s.box[1], &s.box[2] }) f->reset();
        s.bottom = thick_.rest(); s.grit = grit_.rest();
    }
    double run (EstuarySide& s, double x) noexcept override
    {
        s.ear.hear (x);
        const double in = s.rumble.high (x), gainLow = s.gainLow.next(), backLow = s.backLow.next(), gainHigh = s.gainHigh.next(), backHigh = s.backHigh.next(), pick = s.pick.next();
        double y = s.wet.process (in, [&] (double v)
        {
            const double deep = s.lowBand.process (v), sharp = s.highBand.process (v), grit = grit_.process (s.grit, gainHigh * s.growl.process (sharp));
            // The two bands are half a period apart where they meet: the upper one is turned over.
            return backLow * thick_.process (s.bottom, gainLow * deep) - backHigh * s.warm.low (s.rest.high (grit)) - pick * sharp;
        });
        y = s.top.process (s.high.process (s.low.process (y)));
        y = s.clean.next() * s.dry.process (in, [] (double v) { return v; }) + s.dirt.next() * y;
        if (line_) y = s.box[2].process (s.box[1].process (s.box[0].process (y)));
        return s.out.next() * y;
    }
    Curve thick_, grit_;
    bool line_ = false;
};
} // namespace

void addEstuaryBass (Registry& r) { enter<Estuary> (r); }
} // namespace mr::drive
