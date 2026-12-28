// A fuzz that follows the published panel of a closed digital effect with every shaping
// step on it. Two stages in a row, the second starved, and a hollow middle behind them.
#include "Panel.h"

namespace mr::fuzz
{
namespace
{
using namespace panel;

class WorkbenchVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.2;

    void prepare (double rate, double fs) noexcept { fs_ = fs; panel_.prepare (fs); block_.set (rate, 25.0); couple_.set (rate, 140.0); hollow_.peak (fs, 620.0, 0.6, -9.0); out_.set (fs, 12.0); rectify_.curve = { 1.0, 0.9 }; }
    void reset() noexcept
    {
        for (auto* f : { &bottom_, &preLow_, &preHigh_, &postLow_, &postHigh_ }) f->reset();
        block_.reset(); couple_.reset(); hollow_.reset(); front_.reset(); out_.reset(); rectify_.reset(); limit_.reset (lean_); panel_.reset();
    }
    void control (int role, double value) noexcept
    {
        if (panel_.control (role, value)) return;
        const double turn = value / 50.0;
        switch (role)
        {
            case drive:     gain_ = driveGain (value); break;
            case bottom:    bottom_.lowShelf (fs_, 150.0, 0.707, 12.0 * turn); break;
            case preBottom: preLow_.lowShelf (fs_, 200.0, 0.707, 15.0 * turn); break;
            case preTop:    preHigh_.highShelf (fs_, 2000.0, 0.707, 15.0 * turn); break;
            case postLow:   postLow_.lowShelf (fs_, 150.0, 0.707, 12.0 * turn); break;
            case postHigh:  postHigh_.highShelf (fs_, 3000.0, 0.707, 12.0 * turn); break;
            case character:
            {
                // From a soft and even limiter to a hard one that is off centre and has a gap.
                const double part = 0.5 + 0.5 * turn;
                limit_.curve.hard = part;
                lean_ = 0.25 * std::max (turn, 0.0);
                own_ = 0.12 * std::max (turn, 0.0);
                limit_.curve.gap = own_ + cut_;
                rest_ = limit_.curve.value (lean_);
                break;
            }
            case octave:    octave_ = value * 0.01; break;
            case gate:      cut_ = 0.25 * value * value * 0.1; limit_.curve.gap = own_ + cut_; rest_ = limit_.curve.value (lean_); break;
        }
    }
    double before (double x) noexcept { return gain_ * preHigh_.process (preLow_.process (bottom_.process (x))); }
    double tick (double x) noexcept
    {
        const double doubled = block_.high (rectify_ (x));
        const double mix = (1.0 - octave_) * x + octave_ * 1.6 * doubled;
        // The first stage is round and full early; what it hands on meets the second one without its bottom.
        return limit_ (kSecond * couple_.high (front_ (mix / kSecond)) + lean_) - rest_;
    }
    double after (double y) noexcept { return kLevel * panel_.process (postHigh_.process (postLow_.process (hollow_.process (out_.high (y))))); }

private:
    static constexpr double kLevel = 0.17, kSecond = 5.0;
    double fs_ = 48000.0, gain_ = 1.0, lean_ = 0.0, own_ = 0.0, cut_ = 0.0, octave_ = 0.0, rest_ = 0.0;
    dsp::Biquad bottom_, preLow_, preHigh_, postLow_, postHigh_, hollow_;
    dsp::OnePole block_, couple_, out_;
    SoftLimit front_;
    Averaged<Rectifier> rectify_;
    Averaged<GapLimit> limit_;
    Panel panel_;
};
} // namespace

void addWorkbench (Registry& r)
{
    addPedal<WorkbenchVoice> (r, Method::behavioural, "fuzz.workbench", "Workbench Fuzz", "BOSS GT-100 CUSTOM OD/DS with FUZZ as base type, a closed digital effect",
        "Carries the complete published control set. What each control is said to do is followed; the two stages in a row, the dip of 9 dB at 620 Hz, curves, "
        "frequencies and ranges in decibels are ours. Octave and Gate are additions.",
        { upTo (drive, "drive", "Drive", 120.0f, 60.0f), centred (character, "character", "Character"), centred (preBottom, "preBottom", "Custom Bottom"),
          centred (preTop, "preTop", "Custom Top"), centred (tone, "tone", "Tone"), upTo (level, "level", "Effect Level", 100.0f, 50.0f),
          centred (postLow, "postLow", "Custom Low"), centred (postHigh, "postHigh", "Custom High"), centred (bottom, "bottom", "Bottom"), directMix(),
          onOff (solo, "solo", "Solo", 0.0f), upTo (soloLevel, "soloLevel", "Solo Level", 100.0f, 60.0f),
          percent (octave, "octave", "Octave", 0.0f), dial (gate, "gate", "Gate", 0.0f) });
}
} // namespace mr::fuzz
