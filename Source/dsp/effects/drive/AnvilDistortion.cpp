// After a compact pedal that is itself digital. Its two tone controls have been measured,
// so they follow those measurements; the clipping in between is ours.
#include "Desk.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
struct AnvilSide
{
    dsp::Oversampler over;
    dsp::Biquad tight, fall, first, second, lift, high;
    dsp::OnePole between;
    Curve::Memory round, edge;
    Ramp gain, level;
};

class Anvil : public Desk<AnvilSide>
{
    enum { dist, low, high, level };
public:
    Anvil() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.anvil", "Anvil Distortion", "BOSS ML-2 Metal Core",
                        "The original clips in software. Followed from measurements: 35 dB between the ends of Distortion, symmetric clipping, the two overlapping peaks of Low at 105 Hz and up to 250 Hz, the peak of High at 3.2 kHz and the lows it brings along. "
                        "The high-pass at 180 Hz, 32 to 67 dB of gain and the height of the peaks are ours.",
                        { dial ("dist", "Distortion", 0, 100, 50), dial ("low", "Low", 0, 100, 50), dial ("high", "High", 0, 100, 50), dial ("level", "Level", 0, 100, 50) });
    }

private:
    static constexpr double kCeiling = 0.175, kSecond = 5.0;
    void setUp() override
    {
        round_.set ([] (double x) { return shapes::rounded (x, 2.5); }, 20.0);
        edge_.set ([] (double x) { return shapes::hard (x, 0.1); }, 1.15);
        both ([this] (AnvilSide& s) { s.over.setFactor (8); s.tight.highpass (rate(), 180.0, 0.7071); });
    }
    void tune (bool now) noexcept override
    {
        const double d = value (dist) / 100.0, l = value (low), h = (value (high) - 50.0) / 50.0;
        const double gain = dsp::dbToGain (32.0 + 35.0 * d) / (kSecond * kCeiling), out = kCeiling * levelGain (value (level), 50.0);
        // Below the middle the whole low end goes. Up to 75 one peak rises; from there a second
        // one joins it and the first gives way, until the lift is flat up to 250 Hz.
        const double less = 15.0 * std::min (0.0, (l - 50.0) / 50.0), one = std::clamp ((l - 50.0) / 25.0, 0.0, 1.0), two = std::clamp ((l - 75.0) / 25.0, 0.0, 1.0);
        both ([&] (AnvilSide& s)
        {
            s.gain.to (gain, kInterval, now); s.level.to (out, kInterval, now);
            s.fall.lowShelf (rate(), 260.0, 0.6, less);
            s.first.peak (rate(), 105.0, 1.0, 12.0 * one - 3.5 * two);
            s.second.peak (rate(), 240.0, 0.8, 9.5 * two);
            s.high.peak (rate(), 3200.0, 0.8, 12.0 * h);
            s.lift.lowShelf (rate(), 160.0, 0.6, 2.0 * std::max (0.0, h));
            s.between.set (8.0 * rate(), 11000.0 * std::pow (0.5, d)); // much gain costs a little treble
        });
    }
    void clear (AnvilSide& s) noexcept override
    {
        s.over.reset(); s.between.reset(); s.round = round_.rest(); s.edge = edge_.rest();
        for (auto* f : { &s.tight, &s.fall, &s.first, &s.second, &s.lift, &s.high }) f->reset();
    }
    double run (AnvilSide& s, double x) noexcept override
    {
        const double gain = s.gain.next();
        double y = s.over.process (s.tight.process (x), [&] (double v) { return edge_.process (s.edge, kSecond * s.between.low (round_.process (s.round, gain * v))); });
        for (auto* f : { &s.fall, &s.first, &s.second, &s.lift, &s.high }) y = f->process (y);
        return s.level.next() * y;
    }
    Curve round_, edge_;
};
} // namespace

void addAnvilDistortion (Registry& r) { enter<Anvil> (r); }
} // namespace mr::drive
