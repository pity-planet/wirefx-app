// Clean phaser: a chain of equal all-pass stages, as many as wanted, swept in octaves.
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
constexpr std::array<int, 7> kStages { 2, 4, 6, 8, 12, 16, 24 };

// First-order all-pass stages with feedback around all of them, solved without a delay
// in the loop. A stage passes the bass as it is and turns the treble upside down.
class Chain
{
public:
    void prepare (double sampleRate) noexcept { damp_.prepare (sampleRate, 250.0, 4000.0); const double g = std::tan (kPi * 30.0 / sampleRate); rumble_ = g / (1.0 + g); reset(); }
    void reset() noexcept { state_.fill (0.0); damp_.reset(); slow_ = 0.0; }
    void damp (double low, double high) noexcept { damp_.set (low, high); }
    // `k` is g / (1 + g) with g = tan (pi corner / rate).
    double run (double x, double k, int count, double back) noexcept
    {
        // Each stage gives a * input + b * state. The loop leaves out what does not move,
        // or feedback would lift the lowest bass.
        const double a = 2.0 * k - 1.0, b = 2.0 * (1.0 - k), pass = 1.0 - rumble_;
        double slope = 1.0, offset = 0.0;
        for (int i = 0; i < count; ++i) { offset = a * offset + b * state_[(size_t) i]; slope *= a; }
        const double loopSlope = back * damp_.slope() * pass * slope, loopOffset = back * (damp_.slope() * pass * (offset - slow_) + damp_.offset());
        double y = (x + loopOffset) / (1.0 - loopSlope);
        for (int i = 0; i < count; ++i)
        {
            double& s = state_[(size_t) i];
            const double v = (y - s) * k, low = v + s;
            s = low + v + 1.0e-30;
            y = 2.0 * low - y;
        }
        const double v = (y - slow_) * rumble_, low = v + slow_;
        slow_ = low + v;
        damp_.process (y - low);
        return y;
    }
private:
    std::array<double, 24> state_ {};
    Damping damp_;
    double rumble_ = 0.0, slow_ = 0.0;
};

class StudioPhaser : public ModEffect
{
public:
    enum Param { speed, depth, stages, resonance, centre, mix, separation, wave, step, biphase, voicing, lowDamp, highDamp, lowCut, highCut, level, notes };
    explicit StudioPhaser (const EffectInfo& i) : ModEffect (i, 1) {}
    double tailSeconds() const noexcept override { return 1.8; } // two chains of 24 stages at 100 Hz, full Resonance

private:
    void build() override
    {
        turn_.prepare (fs()); hold_.prepare (fs()); change_.prepare (fs()); wave_.prepare (fs());
        for (auto& s : side_)
        {
            for (auto& c : s.chain) c.prepare (fs());
            s.band.prepare (fs()); s.split.prepare (fs()); s.split.set (110.0);
            s.hop.rise (fs(), 0.004);
        }
    }
    int shape() const noexcept { return picked (stages) + 7 * picked (biphase) + 14 * picked (voicing); }
    void clear() noexcept override
    {
        turn_.reset(); hold_.reset(); change_.snap (shape()); wave_.snap (picked (wave));
        wire();
        for (size_t s = 0; s < 2; ++s) { side_[s].held = motion (s); side_[s].hop.snap (side_[s].held); }
    }
    void unlink() noexcept override { side_[1] = side_[0]; }
    bool mayLink() const noexcept override { return target (separation) == 0.0f; }
    void wire() noexcept
    {
        count_ = kStages[(size_t) (change_.now() % 7)]; two_ = (change_.now() / 7) % 2 == 1; bass_ = change_.now() >= 14;
        for (auto& s : side_) { for (auto& c : s.chain) c.reset(); s.band.reset(); s.split.reset(); }
        // The bass voicing sits an octave and a half lower.
        middle_ = value (centre) * (bass_ ? 0.35 : 1.0);
    }
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, value (speed), 0.01, 20.0));
        stepping_ = value (step) >= 0.02;
        hold_.setHz (value (step));
        offset_ = value (separation) / 360.0;
        middle_ = value (centre) * (bass_ ? 0.35 : 1.0);
        reach_ = value (depth) / 2400.0;                           // octaves to either side
        const double low = dsp::dbToGain (value (lowDamp)), high = dsp::dbToGain (value (highDamp));
        for (auto& s : side_) { for (auto& c : s.chain) c.damp (low, high); s.band.set (value (lowCut), value (highCut)); }
        const EvenBlend b (value (mix));
        const double fed = 0.93 * value (resonance) / 100.0;
        to (back_, fed); to (feed_, std::sqrt (1.0 - fed * fed));
        to (dry_, b.dry); to (wet_, b.wet); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    double motion (size_t s) const noexcept { return wave_ (turn_.at (s == 0 ? 0.0 : offset_)); }
    void frame (double& l, double& r) noexcept override
    {
        if (change_.step (shape())) wire();
        wave_.step (picked (wave));
        const double before = hold_.at();
        hold_.advance();
        const bool next = ! stepping_ || hold_.at() < before;
        const double back = back_.next(), feed = feed_.next() * std::sqrt (change_.gain()), dry = dry_.next(), wet = wet_.next(), out = level_.next() * change_.gain();
        const auto side = [&] (size_t n, double x) noexcept
        {
            Side& s = side_[n];
            if (next) s.held = motion (n);
            const double hz = std::clamp (middle_ * std::exp2 (reach_ * s.hop.next (s.held)), 5.0, 0.45 * fs()), g = std::tan (kPi * hz / fs()), k = g / (1.0 + g);
            double kept = 0.0;
            if (bass_) { const auto b = s.split.process (x); kept = b.low; x = b.high; }
            double y = s.chain[0].run (feed * x, k, count_, back);
            if (two_) y = s.chain[1].run (feed * y, k, count_, back);
            return out * (kept + dry * x + wet * s.band.process (y));
        };
        l = side (0, l);
        r = linked() ? l : side (1, r);
        turn_.advance();
    }

    struct Side { std::array<Chain, 2> chain; WetBand band; BandSplit split; Edge hop; double held = 0.0; };
    std::array<Side, 2> side_;
    Phase turn_, hold_;
    Changeover change_;
    Waver wave_;
    Ramp back_, feed_, dry_, wet_, level_;
    double middle_ = 750.0, reach_ = 1.5, offset_ = 0.0;
    int count_ = 4;
    bool two_ = false, bass_ = false, stepping_ = false;
};
} // namespace

void addStudioPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.studio-phaser";
    i.name = "Studio Phaser";
    i.method = Method::behavioural;
    i.note = "Follows the published control lists of several digital phasers. All stages share one corner, which gives half as many notches as stages. "
             "The amount of feedback, up to 0.93, the damping corners at 250 Hz and 4 kHz and the Bass voicing, an octave and a half lower with everything below 110 Hz left dry, are choices. "
             "Bi-Phase runs a second chain with feedback of its own behind the first. Level and Note are additions.";
    i.params = {
        hertz ("rate", "Rate", 0.01f, 20.0f, 0.4f, 0.181f, true),
        { "depth", "Depth", Unit::cents, 0.0f, 10800.0f, 3600.0f },
        choice ("stages", "Stages", { "2", "4", "6", "8", "12", "16", "24" }, 1),
        percent ("resonance", "Resonance", 30.0f),
        hertz ("centre", "Centre", 100.0f, 4000.0f, 750.0f, 0.348f, false),
        percent ("mix", "Effect Mix", 50.0f),
        degrees ("separation", "Separation", 0.0f),
        waveform ("wave", "Waveform", 0),
        hertz ("step", "Step Rate", 0.0f, 20.0f, 0.0f, 0.35f, true),
        onOff ("biphase", "Bi-Phase", false),
        choice ("voicing", "Voicing", { "Guitar", "Bass" }, 0),
        decibels ("lowdamp", "Low Damp", -24.0f, 0.0f, 0.0f),
        decibels ("highdamp", "High Damp", -24.0f, 0.0f, 0.0f),
        hertz ("lowcut", "Low Cut", 20.0f, 800.0f, 20.0f, 0.348f, false),
        hertz ("highcut", "High Cut", 500.0f, 20000.0f, 20000.0f, 0.348f, false),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<StudioPhaser> (r, i);
}
} // namespace mr::modulation
