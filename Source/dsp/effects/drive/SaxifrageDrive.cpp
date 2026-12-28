// An overdrive in one path whose filters, curve and gain follow the playing. The many-band
// types of this family (Registers.h) keep notes apart by cutting the sound in pieces; this one stays
// whole, as an uneven overdrive is, and changes what stands in front of the curve instead.
#include "Desk.h"
#include "Listening.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
struct SaxifrageSide
{
    Listening ear;
    dsp::Oversampler over;
    dsp::OnePole tight[2], under, rest, between;
    dsp::Biquad mids, low, high, top;
    Curve::Memory even, uneven, last;
    Ramp gain, mix, share, out;
};

class Saxifrage final : public Desk<SaxifrageSide>
{
    enum { drive, low, high, level };
public:
    Saxifrage() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.saxifrage", "Saxifrage Drive", "BOSS OD-1X OverDrive",
                        "Published and followed: four knobs, of which Drive, Low and High each move several things at once; a processor that listens to the register, to single notes and chords and to the touch, and treats them differently; "
                        "a bold but smooth sound with a natural squeeze that keeps the guitar's own character. How the original does it is not public. Ours: one path with an uneven curve like that of the old OD-1. "
                        "Low notes meet a higher cut in front of the curve and get their weight back behind it, high notes meet more body, chords get an evener curve and are only pushed so far into it, and a hard stroke is held for a moment.",
                        { dial ("drive", "Drive", 0, 10, 4), dial ("low", "Low", 0, 10, 5), dial ("high", "High", 0, 10, 5), dial ("level", "Level", 0, 10, 5) });
    }

private:
    static constexpr double kCeiling = 0.16, kSecond = 2.2;
    void setUp() override
    {
        uneven_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.62, [] (double v) { return shapes::rounded (v, 2.2); }); }, 24.0);
        even_.set ([] (double x) { return shapes::rounded (x, 2.6); }, 24.0);
        last_.set ([] (double x) { return shapes::rounded (x, 3.0); }, 12.0);
        both ([this] (SaxifrageSide& s) { s.over.setFactor (8); s.ear.prepare (rate()); s.rest.set (8.0 * rate(), 30.0); s.between.set (8.0 * rate(), 5200.0); s.mids.peak (rate(), 800.0, 0.55, 7.0); });
    }
    void tune (bool now) noexcept override
    {
        const double turned = value (drive) / 10.0, bass = value (low) / 5.0 - 1.0, air = value (high) / 5.0 - 1.0;
        both ([&] (SaxifrageSide& s)
        {
            if (now) s.ear.reset(); else s.ear.think (kInterval);
            const double height = s.ear.height(), chord = s.ear.chord(), hard = s.ear.stroke();
            // In front: tighter for low notes and for much gain, opened by Low.
            const double cut = (380.0 - 240.0 * height + 160.0 * turned) * std::pow (2.0, -0.9 * bass);
            s.tight[0].set (rate(), cut); s.tight[1].set (rate(), 45.0);
            // Behind: what was held back comes home, less of it the higher the note.
            s.under.set (rate(), 0.8 * cut);
            const double home = dsp::dbToGain (-3.0 - 5.0 * height + 5.0 * bass - 4.0 * chord);
            s.share.to (home, kInterval, now);
            s.low.lowShelf (rate(), 170.0, 0.6, 6.5 * bass);
            s.high.highShelf (rate(), 2300.0, 0.6, 7.0 * air - 1.5 * hard);
            s.top.lowpass (rate(), 5200.0 * std::pow (2.0, 0.75 * air - 0.35 * turned) * (1.0 + 0.25 * height), 0.62);
            const double push = 3.0 + 40.0 * std::pow (turned, 0.85) - 3.0 * hard + 3.0 * height * turned;
            // Several notes are not pushed further than so many dB into the curve.
            const double over = -dsp::gainToDb (kCeiling) + std::max (-50.0, s.ear.levelDb()), gain = push - chord * std::max (0.0, push + over - 9.0 * turned);
            s.gain.to (dsp::dbToGain (gain) / kCeiling, kInterval, now);
            s.mix.to (chord * 0.8, kInterval, now);
            s.out.to (kCeiling * 0.40 * levelGain (value (level), 5.0) * dsp::dbToGain (-5.0 * turned), kInterval, now);
        });
    }
    void clear (SaxifrageSide& s) noexcept override
    {
        s.ear.reset(); s.over.reset(); for (auto* f : { &s.tight[0], &s.tight[1], &s.under, &s.rest, &s.between }) f->reset();
        for (auto* f : { &s.mids, &s.low, &s.high, &s.top }) f->reset();
        s.even = even_.rest(); s.uneven = uneven_.rest(); s.last = last_.rest();
    }
    double run (SaxifrageSide& s, double x) noexcept override
    {
        s.ear.hear (x);
        const double clean = s.tight[1].high (x), gain = s.gain.next(), mix = s.mix.next(), body = s.under.low (clean) * s.share.next();
        const double y = s.over.process (s.mids.process (s.tight[0].high (clean)), [&] (double v)
        {
            const double in = gain * v, a = uneven_.process (s.uneven, in), b = even_.process (s.even, in);
            return last_.process (s.last, kSecond * s.between.low (s.rest.high (a + mix * (b - a)))) / kSecond * 1.7;
        });
        return s.out.next() * s.top.process (s.high.process (s.low.process (y + body / kCeiling)));
    }
    Curve uneven_, even_, last_;
};
} // namespace

void addSaxifrageDrive (Registry& r) { enter<Saxifrage> (r); }
} // namespace mr::drive
