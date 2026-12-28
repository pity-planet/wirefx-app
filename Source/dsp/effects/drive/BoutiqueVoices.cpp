// A console channel as a drive: two equal transistor stages with a volume between them, an
// output transformer and an equaliser. Built stage by stage after published figures.
#include "Desk.h"
#include "Rails.h"

#include "../fuzz/Shapers.h"

namespace mr::drive
{
namespace
{
// A stage behind a coupling capacitor: what drives its input into conduction charges the
// capacitor, which moves the wave away from its middle and lets go slowly.
struct Stage
{
    fuzz::Averaged<Rails> clip;
    double shift = 0.0;
    void reset() noexcept { clip.reset(); shift = 0.0; }
    double process (double x, double start, double charge, double leak) noexcept
    {
        const double in = x - shift, over = in - start;
        shift += over > 0.0 ? charge * over : -leak * shift;
        return clip (in);
    }
};

struct LarchSide
{
    dsp::Oversampler over;
    Stage first, second;
    dsp::OnePole input, middle, core, cut, rest;
    fuzz::SoftLimit iron;
    dsp::Biquad bass, mid, treble, ring;
    Ramp gain, pre, master, thin;
};

class Larch : public Desk<LarchSide>
{
    enum { preVol, step, master, treble, middle, bass, hiPass, hiPassOn, range, trebleShift, midShift, bassShift };
public:
    Larch() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.larch", "Larch Channel", "JHS Colour Box V2",
                        "Follows the published figures: two equal gain stages of 18 to 39 dB with the Pre volume between them, a 6 dB per octave high-pass from 60 to 800 Hz, three bands of 17 dB around 120 Hz, 1 kHz and 10 kHz that can be shifted, and a Hi/Lo switch. "
                        "Rails that are hit hard, bias shift, the output transformer with a resonance of 9 dB at 8.5 kHz and the reach of the Shift knobs are our own design.",
                        { dial ("pre", "Pre", 0, 10, 5.5), picker ("step", "Step", 1, { "+18 dB", "+23 dB", "+28 dB", "+33 dB", "+39 dB" }), dial ("master", "Master", 0, 10, 5),
                          dial ("treble", "Treble", -17, 17, 3, mr::Unit::decibel), dial ("middle", "Middle", -17, 17, 2, mr::Unit::decibel), dial ("bass", "Bass", -17, 17, 2, mr::Unit::decibel),
                          sweep ("hi-pass", "Hi-Pass", 60, 800, 120), toggle ("hi-pass-on", "Hi-Pass On", false), picker ("range", "Range", 1, { "Lo", "Hi" }),
                          sweep ("treble-shift", "Treble Shift", 5000, 20000, 10000), sweep ("middle-shift", "Middle Shift", 330, 3000, 1000), sweep ("bass-shift", "Bass Shift", 40, 360, 120) });
    }
    double tailSeconds() const noexcept override { return 0.3; }

private:
    static constexpr int kFactor = 4;
    static constexpr double kUp = 2.4, kDown = 1.9, kStart = 1.6;   // full scale is 4.36 V: rails of a 24 V stage

    void setUp() override
    {
        const double fast = kFactor * rate();
        charge_ = 1.0 - std::exp (-1.0 / (0.0045 * fast)); leak_ = 1.0 - std::exp (-1.0 / (0.040 * fast));
        both ([&] (LarchSide& s)
        {
            s.over.setFactor (kFactor);
            s.first.clip.curve = { kUp, 0.55 * kDown, 0.12 }; s.second.clip.curve = { 0.8 * kDown, kUp, 0.08 }; // each stage turns the wave over
            s.input.set (rate(), 25.0); s.middle.set (fast, 30.0); s.core.set (fast, 95.0); s.rest.set (rate(), 12.0);
            s.ring.peak (rate(), std::min (8500.0, 0.4 * rate()), 0.6, 9.0);   // the unloaded winding
        });
    }
    void tune (bool now) noexcept override
    {
        constexpr double steps[5] { 18.0, 23.0, 28.0, 33.0, 39.0 };
        const double stage = dsp::dbToGain (steps[picked (step)] - (picked (range) == 0 ? 11.0 : 0.0));
        const double p = value (preVol) / 10.0;
        both ([&] (LarchSide& s)
        {
            s.gain.to (stage, kInterval, now);
            s.pre.to (p * p * p, kInterval, now);
            s.master.to (0.34 * levelGain (value (master), 10.0), kInterval, now);
            s.thin.to (value (hiPassOn), kInterval, now);
            s.cut.set (rate(), value (hiPass));
            s.bass.lowShelf (rate(), value (bassShift), 0.6, value (bass));
            s.mid.peak (rate(), value (midShift), 0.6, value (middle));
            s.treble.highShelf (rate(), std::min (value (trebleShift), 0.4 * rate()), 0.6, value (treble));
        });
    }
    void clear (LarchSide& s) noexcept override
    {
        s.over.reset(); s.first.reset(); s.second.reset(); s.input.reset(); s.middle.reset(); s.core.reset(); s.cut.reset();
        s.iron.reset(); s.bass.reset(); s.mid.reset(); s.treble.reset(); s.ring.reset(); s.rest.reset();
    }
    double run (LarchSide& s, double x) noexcept override
    {
        const double gain = s.gain.next(), pre = s.pre.next();
        double y = s.over.process (s.input.high (x), [&] (double v)
        {
            v = s.first.process (gain * v, kStart, charge_, leak_);
            v = s.second.process (-gain * pre * s.middle.high (v), kStart, charge_, leak_);
            // The output transformer: its core gives in to the lows only.
            const double low = s.core.low (v);
            return v - low + 0.85 * s.iron (low / 0.85);
        });
        const double low = s.cut.low (y);
        y -= s.thin.next() * low;
        return s.master.next() * s.rest.high (s.ring.process (s.treble.process (s.mid.process (s.bass.process (y)))));
    }

    double charge_ = 0.0, leak_ = 0.0;
};
} // namespace

void addBeaconPreamp (Registry&);
void addAlderPreamp (Registry&);
void addSedgeDrive (Registry&);
void addFrayDrive (Registry&);

void addBoutiqueDrives (Registry& r)
{
    enter<Larch> (r);
    addBeaconPreamp (r);
    addAlderPreamp (r);
    addSedgeDrive (r);
    addFrayDrive (r);
}
} // namespace mr::drive
