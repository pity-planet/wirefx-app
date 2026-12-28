// A bass drive that knows which note is played: it follows the fundamental and lays its one
// split above it, so that every string keeps its own bottom and is driven from the same
// place upwards.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
// Frequency of the lowest strong partial, from the way between two rises through zero of
// a wave that has only its bottom left.
class Fundamental
{
public:
    void prepare (double fs) noexcept { fs_ = fs; for (auto& f : low_) f.lowpass (fs, 130.0, 0.7071); fall_ = std::exp (-1.0 / (0.080 * fs)); }
    void reset() noexcept { for (auto& f : low_) f.reset(); last_ = peak_ = 0.0; count_ = 0; hz_ = 80.0; armed_ = false; }
    void listen (double x) noexcept
    {
        const double y = low_[1].process (low_[0].process (x));
        peak_ = std::max (std::abs (y), peak_ * fall_);
        if (y < -0.3 * peak_) armed_ = true;                            // only after a real way down
        ++count_;
        if (armed_ && last_ <= 0.0 && y > 0.0)
        {
            const double hz = fs_ / count_;
            if (peak_ > 1.0e-4 && hz > 25.0 && hz < 500.0) hz_ += 0.5 * (hz - hz_);
            count_ = 0; armed_ = false;
        }
        last_ = y;
    }
    double hz() const noexcept { return hz_; }
private:
    dsp::Biquad low_[2];
    double fs_ = 48000.0, last_ = 0.0, peak_ = 0.0, fall_ = 0.999, hz_ = 80.0;
    int count_ = 0;
    bool armed_ = false;
};

class RegisterBass final : public Voice
{
public:
    RegisterBass() : Voice ({ 4, 25.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.register-bass"; i.name = "Register Bass Drive"; i.category = "Drive"; i.reference = "BOSS X BASS OVERDRIVE / X-BASS OD (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's; how the original looks at the register is not public. Our way to an even drive from the lowest string to the highest: the block finds the fundamental and keeps its split 1.6 times above it. "
                 "What is below stays clean and is held level, what is above goes through an uneven, soft curve with 4 to 48 dB of gain and loses its treble above 1.2 kHz, with 7 dB of grip at 2 kHz.";
        i.params = commonParams ("drive", "Drive", 50);
        return i;
    }

private:
    struct Side { Split split; Fundamental note; Quadrature sense; Curve::Memory curve; dsp::OnePole rest, round; dsp::Biquad grip; Ramp gain, out, hold; double low = 0.0, level = 0.0, corner = 130.0; };
    void prepareVoice() override
    {
        curve_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.45, [] (double v) { return std::tanh (v); }); }, 14.0);
        rise_ = 1.0 - std::exp (-1.0 / (0.008 * rate())); fall_ = 1.0 - std::exp (-1.0 / (0.160 * rate()));
        for (auto& s : side_) { s.note.prepare (rate()); s.sense.prepare (rate()); s.rest.set (coreRate(), 30.0); s.round.set (coreRate(), 1200.0); s.grip.peak (rate(), 2000.0, 0.9, 7.0); }
    }
    void resetVoice (int c) noexcept override
    {
        auto& s = side_[c];
        s.note.reset(); s.sense.reset(); s.split.reset(); s.split.set (coreRate(), s.corner = 130.0); s.curve = curve_.rest(); s.rest.reset(); s.grip.reset();
        s.low = s.level = 0.0; s.round.reset(); s.gain.to (gain_, 1, true); s.out.to (ceiling_, 1, true); s.hold.to (1.0, 1, true);
    }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override
    {
        ceiling_ = 0.085 + 0.09 * amount;
        gain_ = dsp::dbToGain (4.0 + 44.0 * amount) / ceiling_;
        for (auto& s : side_)
        {
            const double wanted = std::clamp (1.6 * s.note.hz(), 60.0, 420.0);
            s.corner += 0.12 * (wanted - s.corner);                     // glides within a few milliseconds
            s.split.set (coreRate(), s.corner);
            s.gain.to (gain_, 32, false); s.out.to (ceiling_, 32, false);
            s.hold.to (dsp::dbToGain (compressed (dsp::gainToDb (s.level), -24.0, 2.5, 8.0) - compressed (-15.0, -24.0, 2.5, 8.0)), 32, false);
        }
    }
    double before (int c, double x) noexcept override
    {
        auto& s = side_[c];
        s.note.listen (x);
        const double now = s.sense.process (s.low);
        s.level += (now > s.level ? rise_ : fall_) * (now - s.level);
        s.gain.next(); s.out.next(); s.hold.next();
        return x;
    }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const auto part = s.split.process (x);
        s.low = part.low;
        return s.hold.value() * part.low + s.round.low (s.rest.high (s.out.value() * curve_.process (s.curve, s.gain.value() * part.high)));
    }
    double after (int c, double x) noexcept override { return side_[c].grip.process (x); }

    Curve curve_;
    Side side_[2];
    double gain_ = 1.0, ceiling_ = 0.1, rise_ = 0.01, fall_ = 0.001;
};
} // namespace

void addRegisterBass (Registry& r) { r.add ({ RegisterBass::describe(), [] { return std::make_unique<RegisterBass>(); } }); }
} // namespace mr::drive
