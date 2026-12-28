// A tube DI without a drive control: two triodes that hardly bend the wave, shelves that
// only lift, and an output transformer whose core fills up on low notes.
#include "Desk.h"
#include "Parts.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
struct VelvetSide
{
    dsp::Oversampler front, back;
    dsp::OnePole cut, rest;
    dsp::Biquad bass, treble;
    Curve::Memory first, second;
    double flux = 0.0, last = 0.0;
    Ramp cutting, volume;
};

// Half a 12AX7 with 350 V, 100 k and a bypassed 1.8 k at the cathode, from Koren's formula
// and the load line: plate voltage against grid voltage.
class TubeStage
{
public:
    TubeStage() noexcept
    {
        double lo = -6.0, hi = 0.0;
        for (int i = 0; i < 60; ++i)
        {
            bias_ = 0.5 * (lo + hi);
            if ((kSupply - plate (bias_)) / kLoad * kCathode > -bias_) hi = bias_; else lo = bias_; // the cathode lifts itself this far
        }
        rest_ = plate (bias_);
        slope_ = (plate (bias_ + 0.001) - plate (bias_ - 0.001)) / 0.002;
    }
    // Gain one at rest; that a stage turns the wave over is left to the caller.
    double operator() (double grid) const noexcept { return (plate (bias_ + grid) - rest_) / slope_; }

private:
    static constexpr double kSupply = 350.0, kLoad = 1.0e5, kCathode = 1800.0;
    static double plate (double grid) noexcept
    {
        const auto& t = *parts::find (parts::kTriodes, "12AX7");
        double lo = 0.0, hi = kSupply;
        for (int i = 0; i < 50; ++i)
        {
            const double v = 0.5 * (lo + hi), e = v / t.kp * std::log1p (std::exp (t.kp * (1.0 / t.mu + grid / std::sqrt (t.kvb + v * v))));
            if (2.0 * std::pow (e, t.ex) / t.kg1 > (kSupply - v) / kLoad) hi = v; else lo = v;
        }
        return 0.5 * (lo + hi);
    }
    double bias_ = 0.0, rest_ = 0.0, slope_ = -1.0;
};

class Velvet : public Desk<VelvetSide>
{
    enum { bass, treble, volume, lowCut };
public:
    Velvet() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.velvet", "Velvet Bass Preamp", "Noble Preamp DI",
                        "Published and followed: Bass lifts around 150 Hz and Treble around 3.5 kHz with 0 as flat, the low cut has 6 dB per octave at 90 Hz, and two tubes on 350 V feed an output transformer. "
                        "The tubes are the curve of a triode with a 100 k load at that voltage. The transformer saturates by flux, so its distortion grows by 12 dB for every octave down. How hard both are driven, and the 15 dB of the shelves, are ours.",
                        { dial ("bass", "Bass", 0, 10, 3), dial ("treble", "Treble", 0, 10, 3), dial ("volume", "Volume", 0, 10, 6), toggle ("low-cut", "Low Cut", false) });
    }

private:
    static constexpr double kFirst = 1.5, kSecond = 1.15;// volts at the two grids for digital full scale
    static constexpr double kCoreHz = 4.0;                // below this the winding carries no voltage
    static constexpr double kCore = 0.38;                 // flux of a 60 Hz tone at full scale, against saturation

    void setUp() override
    {
        const TubeStage stage;
        tube_.set ([&stage] (double v) { return stage (v); }, 4.0);
        leak_ = std::exp (-dsp::kPi * kCoreHz / rate());
        toFlux_ = dsp::kPi * 60.0 / rate() * kCore;
        both ([this] (VelvetSide& s) { s.front.setFactor (2); s.back.setFactor (2); s.cut.set (rate(), 90.0); s.rest.set (rate(), 2.0); });
    }
    void tune (bool now) noexcept override
    {
        both ([&] (VelvetSide& s)
        {
            s.bass.lowShelf (rate(), 150.0, 0.5, 1.5 * value (bass)); s.treble.highShelf (rate(), 3500.0, 0.5, 1.5 * value (treble));
            s.cutting.to (value (lowCut), kInterval, now); s.volume.to (levelGain (value (volume), 6.9), kInterval, now);
        });
    }
    void clear (VelvetSide& s) noexcept override
    {
        s.front.reset(); s.back.reset(); s.cut.reset(); s.rest.reset(); s.bass.reset(); s.treble.reset();
        s.first = s.second = tube_.rest(); s.flux = s.last = 0.0;
    }
    double run (VelvetSide& s, double x) noexcept override
    {
        x -= s.cutting.next() * s.cut.low (x);
        const double y = s.front.process (x, [&] (double v) { return tube_.process (s.first, kFirst * v) / kFirst; });
        return s.volume.next() * s.rest.high (s.back.process (s.treble.process (s.bass.process (y)), [&] (double v)
        {
            v = -tube_.process (s.second, -kSecond * v) / kSecond; // the first plate hands it on upside down
            s.flux = leak_ * s.flux + toFlux_ * v;                 // volts add up to flux, the core gives way,
            const double held = s.flux / std::sqrt (1.0 + s.flux * s.flux);
            const double out = (held - leak_ * s.last) / toFlux_;  // and what it holds becomes volts again
            s.last = held;
            return out;
        }));
    }
    Curve tube_;
    double leak_ = 0.0, toFlux_ = 1.0;
};
} // namespace

void addVelvetPreamp (Registry& r) { enter<Velvet> (r); }
} // namespace mr::drive
