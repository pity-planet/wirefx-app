// Two fuzzes that follow the published panels of closed digital effects: one with an
// octave and one for bass.
#include "Panel.h"

namespace mr::fuzz
{
namespace
{
using namespace panel;

// --- octave ------------------------------------------------------------------------------
class WispVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.2;

    void prepare (double rate, double fs) noexcept { fs_ = fs; panel_.prepare (fs); block_.set (rate, 25.0); out_.set (fs, 12.0); rectify_.curve = { 1.0, 0.86 }; }
    void reset() noexcept { shelf_.reset(); block_.reset(); out_.reset(); panel_.reset(); rectify_.reset(); limit_.reset (kLean); }
    void control (int role, double value) noexcept
    {
        if (panel_.control (role, value)) return;
        if (role == drive) gain_ = driveGain (value);
        if (role == bottom) shelf_.lowShelf (fs_, 150.0, 0.707, value * 12.0 / 50.0);
    }
    double before (double x) noexcept { return gain_ * shelf_.process (x); }
    double tick (double x) noexcept
    {
        // The rectified copy carries the octave. It is limited together with the direct
        // one, so the fundamental never disappears.
        const double both = 0.55 * x + 1.25 * block_.high (rectify_ (x));
        return limit_ (both + kLean) - SoftLimit::value (kLean); // a little uneven, and zero at rest
    }
    double after (double y) noexcept { return kLevel * panel_.process (out_.high (y)); }

private:
    static constexpr double kLevel = 0.15, kLean = 0.12;
    double fs_ = 48000.0, gain_ = 1.0;
    dsp::Biquad shelf_;
    dsp::OnePole block_, out_;
    Averaged<Rectifier> rectify_;
    SoftLimit limit_;
    Panel panel_;
};

// --- bass ----------------------------------------------------------------------------------
class TrenchVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.2;

    void prepare (double rate, double fs) noexcept
    {
        panel_.prepare (fs);
        lowIn_.lowpass (rate, 120.0, 0.5); highIn_.highpass (rate, 120.0, 0.5); highOut_.highpass (rate, 120.0, 0.5);
        envelope_.prepare (rate); envelope_.set (8.0, 160.0);
    }
    void reset() noexcept { lowIn_.reset(); highIn_.reset(); highOut_.reset(); envelope_.reset(); limit_.reset(); warm_.reset(); panel_.reset(); }
    void control (int role, double value) noexcept
    {
        if (panel_.control (role, value)) return;
        if (role == drive) gain_ = driveGain (value);
        if (role == bottom) weight_ = dsp::dbToGain (value * 12.0 / 50.0);
    }
    double before (double x) const noexcept { return x; }
    double tick (double x) noexcept
    {
        // The lowest octave keeps its wave: two to one above -16 dBFS, then a soft limiter
        // it hardly touches. Everything above goes through the fuzz, and what the fuzz
        // makes below the split is taken away again.
        const double low = lowIn_.process (x), e = envelope_.process (std::abs (low) * 1.5);
        const double steady = low * (e > kKnee ? std::sqrt (kKnee / e) : 1.0);
        const double clean = warm_ (steady * 2.0) * 0.5;
        const double dirty = highOut_.process (limit_ (gain_ * highIn_.process (x)));
        return kLow * weight_ * clean - kFuzz * dirty; // a second-order split adds up with one side turned round
    }
    double after (double y) noexcept { return panel_.process (y); }

private:
    static constexpr double kKnee = 0.16, kFuzz = 0.16, kLow = 1.15;
    double gain_ = 1.0, weight_ = 1.0;
    dsp::Biquad lowIn_, highIn_, highOut_;
    dsp::Envelope envelope_;
    SoftLimit limit_, warm_;
    Panel panel_;
};
} // namespace

void addWisp (Registry& r)
{
    addPedal<WispVoice> (r, Method::behavioural, "fuzz.wisp", "Wisp Octave Fuzz", "BOSS OCT FUZZ (GT-1000, GX-100), a closed digital effect",
        "Follows the published panel and the descriptions in the guides: fuzz with an added octave above. The rectifier, "
        "the limiter and all ranges in decibels are ours.",
        { upTo (drive, "drive", "Drive", 120.0f, 60.0f), centred (tone, "tone", "Tone"), upTo (level, "level", "Level", 100.0f, 50.0f), centred (bottom, "bottom", "Bottom"),
          directMix(), onOff (solo, "solo", "Solo", 0.0f), upTo (soloLevel, "soloLevel", "Solo Level", 100.0f, 60.0f) });
}
void addTrench (Registry& r)
{
    addPedal<TrenchVoice> (r, Method::behavioural, "fuzz.trench", "Trench Bass Fuzz", "BOSS BASS FUZZ (GT-1000, GX-100), a closed digital effect",
        "Follows the published panel; the only published description is that it is voiced for bass. The split at 120 Hz "
        "that keeps the lowest octave clean, and all ranges in decibels, are ours.",
        { upTo (drive, "drive", "Drive", 120.0f, 50.0f), centred (tone, "tone", "Tone"), upTo (level, "level", "Level", 100.0f, 50.0f), centred (bottom, "bottom", "Bottom"),
          directMix(), onOff (solo, "solo", "Solo", 0.0f), upTo (soloLevel, "soloLevel", "Solo Level", 100.0f, 60.0f) });
}
} // namespace mr::fuzz
