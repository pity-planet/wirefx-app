// A digital bass drive with three characters behind one switch and the clean bass beside them. The maker's guide
// describes each character in a sentence and names the pedals it stands near; what is in here is our way there.
#include "Desk.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
constexpr int kOver = 4;

struct DriftSide
{
    dsp::Oversampler over, beside;                 // the clean bass takes the same way round
    dsp::OnePole lowCut, tubeIn, tubeMid, tubeOut, heavyIn, heavyMid, heavyLow, heavyHigh, heavyOut, fuzzIn, fuzzOut, rest;
    dsp::Biquad voice, bass, treble;
    Curve::Memory one, two;
    Ramp push, clean, level;
    double lean = 0.0, loud = 0.0, open = 0.0;     // how far the tube's bias has moved; the level a fuzz hears; its gate, 0..1
};

class Driftwood : public Desk<DriftSide>
{
    enum { character, drive, clean, tone, level, voice, gate, lowCut };
    enum { tube, heavy, fuzz };
public:
    Driftwood() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.driftwood", "Driftwood Bass Drive", "Source Audio AfterShock Bass Distortion",
            "Controls, routing and the sentence about each character are the maker's: a smooth overdriven amp, a heavy one between a Big Muff and a Swollen Pickle, a wild fuzz held by a gate, near a Woolly Mammoth. "
            "Tone lifts one shelf and lowers the other, as the guide says; the clean bass passes beside it. The program inside is not public: every curve, corner and gain is ours. "
            "Voice, Gate and Low Cut stand in the original's editor. Two characters at a time are not here: put two of these in the rig.",
            { picker ("character", "Character", tube, { "Tube", "Heavy", "Fuzz" }), dial ("drive", "Drive", 0, 10, 2), dial ("clean", "Clean", 0, 10, 4), dial ("tone", "Tone", 0, 10, 5), dial ("level", "Level", 0, 10, 6),
              dial ("voice", "Voice", 0, 10, 5), dial ("gate", "Gate", 0, 10, 3), sweep ("low-cut", "Low Cut", 10, 200, 10) });
    }
    double tailSeconds() const noexcept override { return 0.1; }

private:
    void setUp() override
    {
        // One half of the wave meets its end sooner; the knee is wide.
        warm_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.72, [] (double v) { return std::tanh (v); }); }, 12.0);
        // Four diodes in a loop.
        knee_.set ([] (double x) { return shapes::rounded (x, 2.4); }, 40.0);
        // A starved transistor: nothing below its threshold, and far less room above than below.
        starved_.set ([] (double x) { const double a = std::abs (x) - 0.05, y = a <= 0.0 ? 0.0 : std::copysign (a, x); return shapes::lopsided (y, 0.62, 1.0, [] (double v) { return shapes::hard (v, 0.25); }); }, 1.4);
        const double fs = rate(), high = fs * kOver;
        both ([&] (DriftSide& c)
        {
            c.over.setFactor (kOver); c.beside.setFactor (kOver);
            c.tubeIn.set (high, 45.0); c.tubeMid.set (high, 5200.0); c.tubeOut.set (high, 6500.0);
            c.heavyIn.set (high, 55.0); c.heavyMid.set (high, 2600.0); c.heavyLow.set (high, 260.0); c.heavyHigh.set (high, 1500.0); c.heavyOut.set (high, 6000.0);
            c.fuzzIn.set (high, 32.0); c.fuzzOut.set (high, 3800.0); c.rest.set (high, 12.0);
        });
        follow_ = 1.0 - std::exp (-1.0 / (0.012 * high)); fall_ = 1.0 - std::exp (-1.0 / (0.09 * high));
    }
    void tune (bool now) noexcept override
    {
        const double fs = rate(), d = value (drive) / 10.0; const int kind = picked (character);
        // dB in front of the curve; the ceilings behind it keep the three about as loud as each other.
        const double push = dsp::dbToGain (kind == tube ? 3.0 + 39.0 * d : kind == heavy ? 12.0 + 40.0 * d : 20.0 + 38.0 * d) / kCeiling;
        const double t = (value (tone) - 5.0) / 5.0, v = (value (voice) - 5.0) / 5.0;
        shut_ = value (gate) <= 0.01 ? 0.0 : dsp::dbToGain (-72.0 + 3.6 * value (gate));
        const bool turned = now || t != tone_ || v != voice_ || value (lowCut) != cut_;
        both ([&] (DriftSide& c)
        {
            c.push.to (push, kInterval, now); c.clean.to (levelGain (value (clean), 10.0), kInterval, now); c.level.to (levelGain (value (level), 6.0), kInterval, now);
            if (! turned) return;
            c.bass.lowShelf (fs, 110.0, 0.7071, t > 0.0 ? -7.0 * t : -5.0 * t);
            c.treble.highShelf (fs, 2200.0, 0.7071, t > 0.0 ? 9.0 * t : 15.0 * t);
            c.voice.peak (fs, 550.0, 0.8, 7.0 * v);
            c.lowCut.set (fs, value (lowCut));
        });
        tone_ = t; voice_ = v; cut_ = value (lowCut);
    }
    void clear (DriftSide& c) noexcept override
    {
        c.over.reset(); c.beside.reset(); c.voice.reset(); c.bass.reset(); c.treble.reset();
        for (auto* f : { &c.lowCut, &c.tubeIn, &c.tubeMid, &c.tubeOut, &c.heavyIn, &c.heavyMid, &c.heavyLow, &c.heavyHigh, &c.heavyOut, &c.fuzzIn, &c.fuzzOut, &c.rest }) f->reset();
        const int kind = picked (character);
        c.one = (kind == tube ? warm_ : kind == heavy ? knee_ : starved_).rest(); c.two = knee_.rest();
        c.lean = c.loud = c.open = 0.0;
    }
    double run (DriftSide& c, double x) noexcept override
    {
        const double in = c.lowCut.high (x), push = c.push.next(), dry = c.clean.next(), out = c.level.next(); const int kind = picked (character);
        const double wet = c.over.process (in, [&] (double u) { return kind == tube ? tubed (c, u, push) : kind == heavy ? heaped (c, u, push) : starved (c, u, push); });
        return out * (dry * c.beside.process (in, [] (double u) { return u; }) + c.voice.process (c.treble.process (c.bass.process (wet))));
    }

    // An amp: the bass is held back a little in front, the bias follows what is played, the top is soft.
    double tubed (DriftSide& c, double u, double push) noexcept
    {
        const double x = push * (u - 0.45 * c.tubeIn.low (u)), size = std::min (std::abs (x), 3.0);
        c.lean += (size > c.lean ? follow_ : fall_) * (size - c.lean);
        const double y = warm_.process (c.one, x + 0.3 * c.lean);
        return kCeiling * c.rest.high (c.tubeOut.low (c.tubeMid.low (y)));
    }
    // Two rows of diodes with a treble cut between them, then lows and highs without what lies between.
    double heaped (DriftSide& c, double u, double push) noexcept
    {
        const double a = c.heavyMid.low (knee_.process (c.one, push * c.heavyIn.high (u))), b = knee_.process (c.two, 4.0 * a);
        return kCeiling * 0.85 * c.heavyOut.low (1.25 * c.heavyLow.low (b) + 0.75 * c.heavyHigh.high (b));
    }
    // Everything square, uneven, and gone when the note is.
    double starved (DriftSide& c, double u, double push) noexcept
    {
        const double x = c.fuzzIn.high (u), size = std::abs (x);
        c.loud += (size > c.loud ? 8.0 * follow_ : fall_) * (size - c.loud);
        const double wanted = shut_ <= 0.0 || c.loud > shut_ ? 1.0 : c.loud < 0.7 * shut_ ? 0.0 : c.open;
        c.open += (wanted > c.open ? 6.0 : 2.0) * follow_ * (wanted - c.open);
        return kCeiling * 1.1 * c.open * c.rest.high (c.fuzzOut.low (starved_.process (c.one, 0.35 * push * x)));
    }

    static constexpr double kCeiling = 0.16;       // of full scale: what a curve ends at
    Curve warm_, knee_, starved_;
    double follow_ = 0.001, fall_ = 0.0001, shut_ = 0.0, tone_ = 9.0, voice_ = 9.0, cut_ = 0.0;
};
} // namespace

void addDriftwoodDrive (Registry& r) { enter<Driftwood> (r); }
} // namespace mr::drive
