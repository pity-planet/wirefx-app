// Wide chorus: two voices against each other, two slower and darker ones behind them.
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class SweetChorus : public ModEffect
{
public:
    enum Param { speed, depth, effect, sweet, bell, pre, wave, lowCut, highCut, output, direct, level, notes };
    explicit SweetChorus (const EffectInfo& i) : ModEffect (i, 1) {}
    double tailSeconds() const noexcept override { return 0.1; }

private:
    static constexpr double kSlow = 0.41, kLate = 7.5;  // of the rate; milliseconds behind the main voices

    void build() override
    {
        main_.prepare (fs()); slow_.prepare (fs()); early_.prepare (fs()); late_.prepare (fs()); wave_.prepare (fs()); over_.prepare (fs());
        for (auto& s : side_) { s.band.prepare (fs()); s.line.prepare ((int) (0.08 * fs())); s.dark.set (fs(), 4500.0); }
    }
    void clear() noexcept override
    {
        main_.reset(); slow_.reset(); early_.snap(); late_.snap(); wave_.snap (picked (wave)); over_.snap (picked (output));
        for (auto& s : side_) { s.band.reset(); s.shelf.reset(); s.line.reset(); s.dark.reset(); }
    }
    void dials() noexcept override
    {
        const double hz = sweepHz (notes, value (speed), 0.05, 20.0);
        main_.setHz (hz); slow_.setHz (kSlow * hz);
        early_.set (value (pre), chorusWidthMs (hz, value (depth) / 100.0));
        late_.set (value (pre) + kLate, chorusWidthMs (kSlow * hz, value (depth) / 100.0));
        for (auto& s : side_)
        {
            s.band.set (value (lowCut), value (highCut));
            s.shelf.set (fs(), 4500.0, kBell * value (bell) / 100.0);
        }
        // More voices, the same power.
        const double more = 0.9 * value (sweet) / 100.0, wet = value (effect) / 100.0 / std::hypot (1.0, more);
        to (wet_, wet); to (more_, wet * more); to (direct_, value (direct) / 100.0); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (main_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        over_.step (picked (output));
        early_.step(); late_.step(); wave_.step (picked (wave));
        const double wet = wet_.next(), more = more_.next(), in[2] { l, r };
        double voice[2];
        for (size_t s = 0; s < 2; ++s) { Side& d = side_[s]; d.line.push (d.shelf.process (d.band.process (in[s]))); }
        for (size_t s = 0; s < 2; ++s)
        {
            Side& d = side_[s];
            const double turn = s == 0 ? 0.0 : 0.5, ms = 0.001 * fs();
            voice[s] = wet * d.line.read (ms * early_.at (wave_ (main_.at (turn))));
            // Behind them the sides trade places. They rest 7.5 and 11 ms later.
            voice[s] += more * d.dark.low (side_[1 - s].line.read (ms * (late_.at (wave_ (slow_.at (0.25 + turn))) + 3.5 * (double) s)));
        }
        main_.advance(); slow_.advance();
        if (over_.now() == 0) voice[0] = voice[1] = 0.70710678 * (voice[0] + voice[1]);
        const double out = level_.next() * over_.gain(), dry = direct_.next();
        l = out * (dry * l + voice[0]);
        r = out * (dry * r + voice[1]);
    }

    static constexpr double kBell = 9.0; // dB far above the corner, 8 dB at 8 kHz
    struct Side { WetBand band; TrebleShelf shelf; dsp::DelayLine line; dsp::OnePole dark; };
    std::array<Side, 2> side_;
    Phase main_, slow_;
    Sway early_, late_;
    Waver wave_;
    Changeover over_;
    Ramp wet_, more_, direct_, level_;
};
} // namespace

void addSweetChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.sweet-chorus";
    i.name = "Velvet Chorus";
    i.method = Method::behavioural;
    i.note = "Follows the published description of the two special controls; what they do inside the original is not published. Here Sweetness fades in two slower, darker voices and Bell is a treble shelf on the chorus alone. "
             "Voice count, delays and sweep width are choices. In Mono both sides carry all voices. Level and Note are additions.";
    i.params = {
        hertz ("rate", "Rate", 0.05f, 10.0f, 0.6f, 0.255f, true),
        percent ("depth", "Depth", 45.0f),
        percent ("effect", "Effect Level", 80.0f),
        percent ("sweet", "Sweetness", 30.0f),
        percent ("bell", "Bell", 20.0f),
        timeMs ("predelay", "Pre-delay", 40.0f, 5.0f),
        waveform ("wave", "Waveform", 1),
        hertz ("lowcut", "Low Cut", 20.0f, 800.0f, 20.0f, 0.348f, false),
        hertz ("highcut", "High Cut", 500.0f, 20000.0f, 20000.0f, 0.348f, false),
        choice ("output", "Output", { "Mono", "Stereo" }, 1),
        percent ("direct", "Direct Level", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, -2.0f),
        note(),
    };
    addBlock<SweetChorus> (r, i);
}
} // namespace mr::modulation
