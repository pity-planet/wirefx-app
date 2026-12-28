// Cheap on purpose: a narrow band, one starved stage that chokes on hard notes, and a
// movable hole in the middle.
#include "Pedal.h"
#include "Shapers.h"

namespace mr::fuzz
{
namespace
{
enum Role { drive, attack, notchFreq, notchGain, thick, level };

class TinderVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.3;

    void prepare (double rate, double fs) noexcept
    {
        rate_ = rate; fs_ = fs;
        charge_ = 1.0 - std::exp (-1.0 / (0.0015 * rate));
        out_.set (fs, 15.0);
        for (auto* f : { &top_, &topAgain_ }) f->lowpass (fs, 6500.0, 0.707); // together 3 dB down at 5.2 kHz
        move();
    }
    void reset() noexcept { for (auto* f : { &bottom_, &top_, &topAgain_, &notch_ }) f->reset(); out_.reset(); main_.reset(); second_.reset(); held_ = 0.0; }
    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case drive:     gain_ = dsp::dbToGain (5.0 * value); break;
            // Slow couplings stay charged after a hard note.
            case attack:    drain_ = 1.0 - std::exp (-1.0 / (0.001 * between (80.0, 1.0, value / 10.0) * rate_)); break;
            case notchFreq: hz_ = value; move(); break;
            case notchGain: db_ = value; move(); break;
            case thick:     body_ = value / 10.0; bottom_.highpass (fs_, between (90.0, 35.0, body_), 0.707); break;
            case level:     level_ = kLevel * circuit::taperFraction (Taper::audio, fraction (value)) / 0.15; break;
        }
    }
    double before (double x) noexcept { return gain_ * top_.process (bottom_.process (x)); }
    double tick (double x) noexcept
    {
        // What the transistor's input diode takes away charges the coupling capacitor and
        // pushes the stage towards cut-off until it has drained.
        const double driven = x - held_;
        held_ += driven > kDiode ? charge_ * (driven - kDiode) : -drain_ * held_;
        if (held_ < 1.0e-12) held_ = 0.0;
        return main_ (driven) + 0.8 * body_ * second_ (0.35 * x);
    }
    double after (double y) noexcept { return level_ * notch_.process (topAgain_.process (out_.high (y))); }

private:
    static constexpr double kLevel = 0.28, kDiode = 0.6;
    void move() noexcept { notch_.peak (fs_, hz_, 1.2, db_); }

    double rate_ = 48000.0, fs_ = 48000.0, gain_ = 1.0, drain_ = 1.0, charge_ = 1.0, hz_ = 700.0, db_ = -9.0, body_ = 0.3, level_ = 1.0, held_ = 0.0;
    dsp::Biquad bottom_, top_, topAgain_, notch_;
    dsp::OnePole out_;
    Averaged<OneSided> main_;
    SoftLimit second_;
};
} // namespace

void addTinder (Registry& r)
{
    addPedal<TinderVoice> (r, Method::behavioural, "fuzz.tinder", "Tinder Fuzz", "Line 6 Thrifter Fuzz, an original digital design",
        "Carries the six published controls. Nothing else about the original is public, so what they do is our reading of "
        "their names: a cheap, narrow fuzz with a sweepable notch.",
        { dial (drive, "drive", "Drive", 5.0f), dial (attack, "attack", "Attack", 7.0f), knob (notchFreq, "notchFreq", "Notch Freq", Unit::hertz, 150.0f, 3000.0f, 700.0f, 0.4f),
          inDb (notchGain, "notchGain", "Notch Gain", -24.0f, 12.0f, -9.0f), dial (thick, "thick", "Thick", 3.0f), dial (level, "level", "Level", 5.0f) });
}
} // namespace mr::fuzz
