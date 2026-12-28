// Clean flanger: a sweep in octaves, damped feedback, a stepped motion and a voicing
// for the bass.
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class StudioFlanger : public ModEffect
{
public:
    enum Param { speed, depth, resonance, manual, effect, direct, voicing, wave, separation, step, turbo, lowDamp, highDamp, lowCut, highCut, level, notes };
    explicit StudioFlanger (const EffectInfo& i) : ModEffect (i, 2) {}
    double tailSeconds() const noexcept override { return 3.2; } // Turbo, full Resonance and 20 ms

private:
    // Milliseconds at both ends of MANUAL.
    static constexpr double kShort[2] { 0.1, 0.5 }, kLong[2] { 10.0, 20.0 };
    static constexpr double kKeep = 160.0;                        // hertz: below it the bass voicing leaves everything alone

    void build() override
    {
        turn_.prepare (fs()); hold_.prepare (fs()); change_.prepare (fs()); wave_.prepare (fs());
        for (Lag* g : { &place_, &size_ }) g->seconds (fs(), 0.03);
        for (auto& s : side_) s.line.prepare ((int) (0.022 * fs() * factor()));
    }
    int shape() const noexcept { return picked (voicing) + 2 * picked (turbo); }
    void clear() noexcept override
    {
        turn_.reset(); hold_.reset(); change_.snap (shape()); wave_.snap (picked (wave));
        wire();
        for (size_t s = 0; s < 2; ++s) { side_[s].held = motion (s); side_[s].hop.snap (side_[s].held); }
    }
    // Everything that depends on the rate of the loop. Only Turbo bends the signal, so only
    // Turbo runs at twice the rate.
    void wire() noexcept
    {
        bass_ = (change_.now() & 1) != 0; hot_ = change_.now() >= 2;
        const bool twice = hot_ && factor() > 1;
        over_.enable (twice); over_.reset();
        loopRate_ = twice ? rate() : fs();
        for (auto& s : side_)
        {
            s.line.reset(); s.damp.prepare (loopRate_, 250.0, 4000.0); s.band.prepare (loopRate_);
            s.split.prepare (loopRate_); s.split.set (kKeep);
            s.hop.rise (fs(), 0.004);
        }
        tune();
        for (auto& s : side_) s.band.reset();
        place_.snap (middle_); size_.snap (reach_);         // in silence, so they may jump
    }
    void tune() noexcept
    {
        const double low = dsp::dbToGain (value (lowDamp)), high = dsp::dbToGain (value (highDamp));
        for (auto& s : side_) { s.damp.set (low, high); s.band.set (value (lowCut), value (highCut)); }
        // Up to 0.9 around the loop, 0.96 with Turbo. Louder resonances get less to begin with.
        const double fed = (hot_ ? 0.96 : 0.9) * value (resonance) / 100.0;
        to (back_, fed); to (feed_, std::sqrt (1.0 - fed * fed));
        // The sweep in shares of the range of MANUAL, 6.6 octaves for the guitar. Near its ends the middle gives way.
        const double span = (hot_ ? 0.8 : 0.5) * value (depth) / 100.0, middle = std::clamp (value (manual) / 100.0, 0.5 * span, 1.0 - 0.5 * span);
        shortest_ = kShort[bass_ ? 1 : 0]; octaves_ = std::log2 (kLong[bass_ ? 1 : 0] / shortest_);
        middle_ = middle * octaves_; reach_ = 0.5 * span * octaves_;
    }
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, value (speed), 0.02, 20.0));
        stepping_ = value (step) >= 0.02;
        hold_.setHz (value (step));
        offset_ = value (separation) / 360.0;
        to (effect_, value (effect) / 100.0); to (direct_, value (direct) / 100.0); to (level_, dsp::dbToGain (value (level)));
        tune();
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    double motion (size_t s) const noexcept { return wave_ (turn_.at (s == 0 ? 0.0 : offset_)); }
    void frame (double& l, double& r) noexcept override
    {
        if (change_.step (shape())) wire();
        const double before = hold_.at();
        hold_.advance();
        const bool next = ! stepping_ || hold_.at() < before;
        wave_.step (picked (wave));
        const double middle = place_.next (middle_), reach = size_.next (reach_);
        double delay[2];
        for (size_t s = 0; s < 2; ++s)
        {
            if (next) side_[s].held = motion (s);
            delay[s] = 0.001 * loopRate_ * shortest_ * std::exp2 (middle + reach * side_[s].hop.next (side_[s].held));
        }
        turn_.advance();
        const double back = back_.next(), feed = feed_.next() * change_.gain(), effect = effect_.next(), direct = direct_.next(), out = level_.next() * change_.gain();
        over_.process (l, r, [&] (double& a, double& b) noexcept
        {
            a = side (side_[0], a, delay[0], back, feed, effect, direct);
            b = side (side_[1], b, delay[1], back, feed, effect, direct);
        });
        l *= out; r *= out;
    }

    struct Side { dsp::DelayLine line; Damping damp; WetBand band; BandSplit split; Edge hop; double held = 0.0; };
    double side (Side& s, double x, double delay, double back, double feed, double effect, double direct) noexcept
    {
        double kept = 0.0;
        if (bass_) { const auto b = s.split.process (x); kept = b.low; x = b.high; }
        // What comes out now went in `delay` samples before the sample that goes in now.
        const double y = s.line.read (delay - 1.0);
        double in = feed * x + back * s.damp.process (y);
        if (hot_) in = kBend * soft (in / kBend);
        s.line.push (in);
        return kept + direct * x + effect * s.band.process (y);
    }

    static constexpr double kBend = 9.0;                          // volts: keeps the strong resonances of Turbo in bounds
    std::array<Side, 2> side_;
    StereoOversampler over_;
    Phase turn_, hold_;
    Changeover change_;                                           // also fades what goes into the empty lines
    Waver wave_;
    Lag place_, size_;
    Ramp back_, feed_, effect_, direct_, level_;
    double loopRate_ = 48000.0, shortest_ = 0.1, octaves_ = 6.6, middle_ = 3.3, reach_ = 1.0, offset_ = 0.0;
    bool bass_ = false, hot_ = false, stepping_ = false;
};
} // namespace

void addStudioFlanger (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.studio-flanger";
    i.name = "Studio Flanger";
    i.method = Method::behavioural;
    i.note = "Follows the published control lists of two digital units, which give their dials as 0 to 100. All physical ranges are choices: Manual covers 0.1 to 10 ms, in the Bass voicing 0.5 to 20 ms with everything below 160 Hz left dry; "
             "Depth moves up to 3.3 octaves, with Turbo 5.3. Resonance reaches 0.9 around the loop, with Turbo 0.96 and a soft limit. Level and Note are additions.";
    i.params = {
        hertz ("rate", "Rate", 0.02f, 10.0f, 0.25f, 0.22f, true),
        percent ("depth", "Depth", 60.0f),
        percent ("resonance", "Resonance", 40.0f),
        percent ("manual", "Manual", 50.0f),
        percent ("effect", "Effect Level", 100.0f),
        percent ("direct", "Direct Mix", 100.0f),
        choice ("voicing", "Voicing", { "Guitar", "Bass" }, 0),
        waveform ("wave", "Waveform", 0),
        degrees ("separation", "Separation", 0.0f),
        hertz ("step", "Step Rate", 0.0f, 20.0f, 0.0f, 0.35f, true),
        onOff ("turbo", "Turbo", false),
        decibels ("lowdamp", "Low Damp", -24.0f, 0.0f, 0.0f),
        decibels ("highdamp", "High Damp", -24.0f, 0.0f, 0.0f),
        hertz ("lowcut", "Low Cut", 20.0f, 800.0f, 20.0f, 0.348f, false),
        hertz ("highcut", "High Cut", 500.0f, 20000.0f, 20000.0f, 0.348f, false),
        decibels ("level", "Level", -12.0f, 12.0f, -2.0f),
        note(),
    };
    addBlock<StudioFlanger> (r, i);
}
} // namespace mr::modulation
