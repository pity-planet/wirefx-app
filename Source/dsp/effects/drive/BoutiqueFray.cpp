// An overdrive whose supply gives way under the player's hand: hard notes choke, tear and
// crackle, and come back while they fade.
#include "Desk.h"
#include "Rails.h"

#include "../fuzz/Shapers.h"

namespace mr::drive
{
namespace
{
struct FraySide
{
    dsp::Oversampler over;
    fuzz::Averaged<Rails> first, second;
    dsp::OnePole input, middle, out, cable;
    dsp::Envelope loud, sink;
    dsp::Noise noise;
    Ramp gain, volume, starve, sense, cold;
    double contact = 1.0, reach = 1.0;
    bool open = true;
};

class Fray : public Desk<FraySide>
{
    enum { gain, volume, starve, sensitivity, blown, bias, recovery, bass };
public:
    Fray() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.fray", "Fray Drive", "Smallsound/Bigsound Fuck Overdrive",
                        "Follows what is published: a JFET overdrive whose Gain works on two stages at once, and a second footswitch, here Blown, that lets the playing pull down the supply, so that hard notes choke and crackle and come back while they fade. "
                        "The circuit is not public; the stages, the contact that breaks, the soft top above 2.1 kHz, Bias and Bass Cut are our own design.",
                        { dial ("gain", "Gain", 0, 10, 6), dial ("volume", "Volume", 0, 10, 5), dial ("starve", "Starve", 0, 10, 7), dial ("sensitivity", "Sensitivity", 0, 10, 5),
                          toggle ("blown", "Blown", true), dial ("bias", "Bias", 0, 10, 2), picker ("recovery", "Recovery", 1, { "Fast", "Slow" }), sweep ("bass", "Bass Cut", 20, 500, 60) });
    }
    double tailSeconds() const noexcept override { return 0.3; }

private:
    static constexpr int kFactor = 4;

    void setUp() override
    {
        const double fast = kFactor * rate();
        door_ = 1.0 - std::exp (-1.0 / (0.00006 * fast));
        both ([&] (FraySide& s)
        {
            s.over.setFactor (kFactor);
            s.loud.prepare (fast); s.loud.set (0.4, 14.0); s.sink.prepare (fast);
            s.middle.set (fast, 45.0); s.out.set (rate(), 15.0); s.cable.set (rate(), 2100.0);
        });
    }
    void tune (bool now) noexcept override
    {
        const double g = value (gain) / 10.0;
        both ([&] (FraySide& s)
        {
            s.gain.to (dsp::dbToGain (2.0 + 24.0 * g), kInterval, now);
            s.volume.to (0.325 * levelGain (value (volume), 5.0), kInterval, now);
            s.starve.to (value (blown) * value (starve) / 10.0, kInterval, now);
            s.sense.to (dsp::dbToGain (3.0 * value (sensitivity) - 6.0), kInterval, now);
            s.cold.to (value (bias) / 10.0, kInterval, now);
            s.sink.set (1.2, picked (recovery) == 0 ? 45.0 : 210.0);
            s.input.set (rate(), value (bass));
        });
    }
    void clear (FraySide& s) noexcept override
    {
        s.over.reset(); s.first.reset(); s.second.reset(); s.input.reset(); s.middle.reset(); s.out.reset(); s.cable.reset(); s.loud.reset(); s.sink.reset();
        s.noise = dsp::Noise (0x51F15EEDu); s.contact = 1.0; s.reach = 1.0; s.open = true;
    }
    double run (FraySide& s, double x) noexcept override
    {
        const double g = s.gain.next(), starved = s.starve.next(), sense = s.sense.next(), cold = s.cold.next();
        const double y = s.over.process (s.input.high (x), [&] (double v)
        {
            // The playing opens a transistor that takes the supply away, fast enough to feel
            // the single cycles of a low note.
            const double pull = sense * s.loud.process (std::abs (v));
            const double taken = s.sink.process (pull / (0.35 + pull));
            const double supply = std::max (1.0 - 1.5 * starved * taken, 0.05);

            // Both stages have what is left of the supply; the cold side of each is the smaller.
            s.first.curve.up = supply; s.first.curve.down = supply * (1.0 - 0.6 * cold);
            double w = 0.45 * g * s.middle.high (s.first (g * v));
            // Without voltage the second stage falls below its threshold. It then needs a real
            // push to open, stays open until the wave comes back, and never opens twice alike:
            // some of the peaks always get through, others do not.
            const double hole = std::max (0.55 - supply, 0.0) / 0.5 + 0.55 * cold * cold;
            const double need = std::min (4.0 * hole * hole, 0.36 * g * supply) * s.reach, size = std::abs (w);
            if (s.open) { if (size < 0.35 * need) { s.open = false; s.reach = 1.0 + 0.45 * s.noise.next(); } }
            else if (size >= need) s.open = true;
            s.contact += door_ * ((s.open ? 1.0 : 0.0) - s.contact);
            s.second.curve.up = 0.35 + 0.65 * supply; s.second.curve.down = (0.35 + 0.65 * supply) * (1.0 - 0.35 * cold);
            return s.contact * s.second (w);
        });
        return s.volume.next() * s.out.high (s.cable.low (y));
    }

    double door_ = 1.0;
};
} // namespace

void addFrayDrive (Registry& r) { enter<Fray> (r); }
} // namespace mr::drive
