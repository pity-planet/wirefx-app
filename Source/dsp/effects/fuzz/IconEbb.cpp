// The flocked octave fuzz with a foot switch that makes every note swell from nothing,
// like a tape that runs backwards.
#include "IconSplitter.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { volume, tone, sustain, swell, octave, swelling };

// Listens to the string. A new note takes the sound away within a few milliseconds
// and lets it rise again, slowly at first and steeply at the end.
class Rise
{
public:
    void prepare (double rate) noexcept
    {
        rate_ = rate;
        fall_ = std::exp (-1.0 / (0.045 * rate)); follow_ = 1.0 - std::exp (-1.0 / (0.030 * rate));
        shut_ = 1.0 - std::exp (-1.0 / (0.004 * rate)); close_ = 1.0 - std::exp (-1.0 / (0.050 * rate));
        reset();
    }
    void reset() noexcept { top_ = slow_ = 0.0; part_ = 0.0; gain_ = 0.0; mix_ = on_ ? 1.0 : 0.0; wait_ = 0.0; }
    void setOn (bool on) noexcept { on_ = on; }
    void setSeconds (double s) noexcept { step_ = 1.0 / (s * rate_); seconds_ = s; }
    double rate() const noexcept { return rate_; }

    double operator() (double volts) noexcept
    {
        top_ = std::max (std::abs (volts), top_ * fall_);
        const double before = slow_;
        slow_ += follow_ * (top_ - slow_);
        wait_ = std::max (0.0, wait_ - 1.0);
        if (top_ > 1.5 * before + 0.004 && wait_ <= 0.0) { part_ = -0.012 * rate_ * step_; wait_ = 0.060 * rate_; }
        if (top_ < 0.0015) { gain_ += close_ * (0.0 - gain_); part_ = 0.0; }
        else
        {
            part_ = std::min (1.0, part_ + step_);
            const double goal = part_ <= 0.0 ? 0.0 : (std::exp (kBend * part_) - 1.0) * kScale;
            gain_ += shut_ * (goal - gain_);
        }
        mix_ += shut_ * ((on_ ? 1.0 : 0.0) - mix_);
        return 1.0 + mix_ * (gain_ - 1.0);
    }

private:
    static constexpr double kBend = 3.2;
    static inline const double kScale = 1.0 / (std::exp (3.2) - 1.0);
    double rate_ = 384000.0, fall_ = 1.0, follow_ = 1.0, shut_ = 1.0, close_ = 1.0, step_ = 1.0e-5, seconds_ = 0.5;
    double top_ = 0.0, slow_ = 0.0, part_ = 0.0, gain_ = 0.0, mix_ = 1.0, wait_ = 0.0;
    bool on_ = true;
};

class EbbVoice : public Chain<2>
{
public:
    static constexpr double kTail = 0.5;

    void prepare (double rate)
    {
        begin();
        first_.build (nets_[0], front_); nets_[0].prepare (rate);
        second_.build (nets_[1]); nets_[1].prepare (0.5 * rate);
        block_.set (rate, 10.0);
        rise_.prepare (rate); rise_.setSeconds (seconds_);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        switch (role)
        {
            case volume:   nets_[1].setPot (second_.volume, fraction (value)); break;
            case tone:     nets_[1].setPot (second_.tone, fraction (value)); break;
            case sustain:  nets_[0].setPot (first_.sustain, fraction (value)); break;
            case octave:   nets_[0].setDiodeScale (first_.octave, value > 0.5 ? 1.0 : 0.0); break;
            case swell:    seconds_ = 0.08 * std::pow (30.0, fraction (value)); rise_.setSeconds (seconds_); break;
            case swelling: rise_.setOn (value > 0.5); break;
        }
    }
    void   reset() noexcept             { settle(); rise_.reset(); }
    double tick (double volts) noexcept
    {
        const double x = volts * front_.share();
        return rise_ (x) * block_.high (solve (x));
    }

private:
    Splitter first_;
    SplitterClipper second_;
    Rise rise_;
    double seconds_ = 0.5;
};
} // namespace

void addEbb (Registry& r)
{
    addPedal<EbbVoice> (r, Method::behavioural, "fuzz.ebb", "Ebb Octave Fuzz", "Prescription Electronics Experience",
        "Described by its sellers and users as the flocked octave fuzz of 1971 with a swell added, so the fuzz is the solved circuit of that one. "
        "No drawing of the swell was found: how it hears a new note, how long it takes and the shape of the rise are ours. "
        "Swell is a foot switch and a knob, as on the original. Pickup, equaliser and Direct are additions.",
        { dial (volume, "volume", "Volume", 7.0f), dial (tone, "tone", "Tone", 5.0f), dial (sustain, "sustain", "Sustain", 8.0f), dial (swell, "swell", "Swell", 5.0f),
          onOff (octave, "octave", "Octave", 1.0f), onOff (swelling, "swellOn", "Swell On", 1.0f), icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (7.0f) });
}
} // namespace mr::fuzz
