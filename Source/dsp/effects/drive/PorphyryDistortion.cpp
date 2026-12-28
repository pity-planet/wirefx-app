// A distortion that works on the note and on what is above it separately, with a split that walks
// along with the register, and that turns itself up as a note dies away.
#include "Desk.h"
#include "Listening.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
struct PorphyrySide
{
    Listening ear;
    dsp::Oversampler over;
    dsp::OnePole rumble, rest[2], smooth;
    Split split;
    dsp::Biquad front, floor, dip, low, high, top;
    Curve::Memory core, edge, sum;
    Ramp gainCore, gainEdge, shareCore, shareEdge, out;
    double corner = 500.0;
};

class Porphyry final : public Desk<PorphyrySide>
{
    enum { dist, low, high, level };
public:
    Porphyry() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.porphyry", "Porphyry Distortion", "BOSS DS-1X Distortion",
                        "Published and followed: four knobs, of which Dist, Low and High each move several things at once; tight low strings, full high notes that last, chords whose notes stay apart, a crunch at one end and saturation for low tunings at the other. "
                        "How the original does it is not public. Ours: a steep split that walks between 260 and 900 Hz with the register and into the middle of a chord, a hard clipper below and one above it, more gain for a note the longer it rings, more edge for the stroke of the pick, "
                        "and a limit to how far several notes at once are pushed into the clippers. The dip near 500 Hz is that of the old DS-1's tone control, half as deep.",
                        { dial ("dist", "Distortion", 0, 10, 4), dial ("low", "Low", 0, 10, 5), dial ("high", "High", 0, 10, 5), dial ("level", "Level", 0, 10, 5) });
    }

private:
    static constexpr double kCeiling = 0.11;
    void setUp() override
    {
        hard_.set ([] (double x) { return shapes::hard (x, 0.28); }, 1.4);
        edge_.set ([] (double x) { return shapes::hard (x, 0.14); }, 1.2);
        sum_.set ([] (double x) { return 2.0 * shapes::rounded (0.5 * x, 5.0); }, 12.0);
        both ([this] (PorphyrySide& s)
        {
            s.over.setFactor (8); s.ear.prepare (rate()); s.rumble.set (rate(), 80.0); s.rest[0].set (8.0 * rate(), 30.0); s.rest[1].set (8.0 * rate(), 60.0); s.smooth.set (8.0 * rate(), 9000.0);
            s.dip.peak (rate(), 520.0, 0.65, -5.0);
        });
    }
    void tune (bool now) noexcept override
    {
        const double turned = value (dist) / 10.0, bass = value (low) / 5.0 - 1.0, air = value (high) / 5.0 - 1.0;
        both ([&] (PorphyrySide& s)
        {
            if (now) { s.ear.reset(); s.corner = 500.0; } else s.ear.think (kInterval);
            const double height = s.ear.height(), chord = s.ear.chord(), hard = s.ear.stroke();
            // Above the note; with several of them in between, so that they do not meet in one clipper.
            const double wanted = 260.0 * std::pow (900.0 / 260.0, height) * (1.0 - chord) + std::clamp (1.05 * s.ear.registerHz(), 120.0, 700.0) * chord;
            s.corner += (now ? 1.0 : 0.08) * (wanted - s.corner);
            s.split.set (8.0 * rate(), s.corner);
            s.front.highShelf (rate(), 1400.0, 0.6, 5.0 + 4.0 * hard + 2.5 * air);
            // A note that rings out is lifted by half of what it has lost, up to 10 dB; more of it high up.
            const double lost = std::clamp (-20.0 - s.ear.levelDb(), 0.0, 24.0), hold = std::min (10.0, lost * (0.25 + 0.2 * height)) * turned;
            const double gain = 9.0 + 45.0 * std::pow (turned, 0.9) + hold;
            // Several notes are never pushed further than so many dB into a clipper, however loud and whatever Dist says.
            const double over = -dsp::gainToDb (kCeiling) + std::max (-50.0, s.ear.levelDb());
            const auto spared = [&] (double push, double most) { return push - chord * std::max (0.0, push + over - most); };
            s.gainCore.to (dsp::dbToGain (spared (gain - 3.0 + 4.0 * height + 3.0 * bass, 3.0 + 8.0 * turned)) / kCeiling, kInterval, now);
            s.gainEdge.to (dsp::dbToGain (spared (gain + 2.0, 8.0 + 18.0 * turned)) / kCeiling, kInterval, now);
            // Nothing of a chord lies below its lowest note but what the clipper made of it.
            s.floor.highpass (rate(), std::clamp (0.42 * s.ear.registerHz(), 40.0, 160.0), 0.7071);
            s.shareCore.to (dsp::dbToGain (0.5 + 1.5 * bass + 1.5 * height), kInterval, now);
            s.shareEdge.to (dsp::dbToGain (-2.0 + 1.5 * air + 1.5 * hard), kInterval, now);
            s.low.lowShelf (rate(), 130.0, 0.7, 7.0 * bass + 2.0);
            s.high.highShelf (rate(), 2600.0, 0.6, 7.5 * air);
            s.top.lowpass (rate(), 6200.0 * std::pow (2.0, 0.7 * air), 0.65);
            s.out.to (kCeiling * 0.27 * levelGain (value (level), 5.0), kInterval, now);
        });
    }
    void clear (PorphyrySide& s) noexcept override
    {
        s.ear.reset(); s.over.reset(); s.split.reset(); for (auto* f : { &s.rumble, &s.rest[0], &s.rest[1], &s.smooth }) f->reset();
        for (auto* f : { &s.front, &s.floor, &s.dip, &s.low, &s.high, &s.top }) f->reset();
        s.core = hard_.rest(); s.edge = edge_.rest(); s.sum = sum_.rest();
    }
    double run (PorphyrySide& s, double x) noexcept override
    {
        s.ear.hear (x);
        const double gainCore = s.gainCore.next(), gainEdge = s.gainEdge.next(), shareCore = s.shareCore.next(), shareEdge = s.shareEdge.next();
        const double y = s.over.process (s.front.process (s.rumble.high (x)), [&] (double v)
        {
            const auto part = s.split.process (v);
            const double core = hard_.process (s.core, gainCore * part.low), edge = edge_.process (s.edge, gainEdge * part.high);
            return sum_.process (s.sum, s.smooth.low (shareCore * core + shareEdge * edge));
        });
        return s.out.next() * s.top.process (s.high.process (s.low.process (s.dip.process (s.floor.process (y)))));
    }
    Curve hard_, edge_, sum_;
};
} // namespace

void addPorphyryDistortion (Registry& r) { enter<Porphyry> (r); }
} // namespace mr::drive
