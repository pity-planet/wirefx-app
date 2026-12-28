// Vibrato by the cent: the depth is the deviation of the pitch, whatever the rate. Behind it a
// body whose resonances stand still, as those of a violin or a throat do: the partials wander
// through them, and each gets louder and softer in a way of its own.
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
struct Body
{
    static constexpr size_t kParts = 6;
    static constexpr std::array<double, kParts> kHertz { 118.0, 205.0, 345.0, 610.0, 1120.0, 2450.0 }, kQ { 5.0, 7.0, 7.0, 6.0, 5.0, 3.5 }, kSize { -0.6, 1.5, -0.72, 1.4, -0.7, 1.7 };
    void prepare (double sampleRate) noexcept { for (size_t i = 0; i < kParts; ++i) part[i].set (sampleRate, kHertz[i], kQ[i]); }
    void reset() noexcept { for (auto& p : part) p.reset(); }
    double process (double x, double share) noexcept
    {
        double y = 0.0;
        for (size_t i = 0; i < kParts; ++i) y += kSize[i] / kQ[i] * part[i].process (x).band;
        return x + share * y;
    }
    std::array<dsp::Svf, kParts> part;
};

class StudioVibrato : public ModEffect
{
public:
    enum Param { speed, depth, wave, rise, trigger, colour, mix, level, notes };
    explicit StudioVibrato (const EffectInfo& i) : ModEffect (i, 1) {}
    double tailSeconds() const noexcept override { return 0.3; }

private:
    static constexpr double kLongest = 0.28;                       // seconds in the line

    void build() override
    {
        for (auto& l : line_) l.prepare ((int) (kLongest * fs()));
        for (auto& b : body_) b.prepare (fs());
        turn_.prepare (fs()); second_.prepare (fs());
        there_.seconds (fs(), 0.02); wave_.prepare (fs()); size_.prepare (fs(), 0xC01u); pace_.prepare (fs(), 0xC02u);
    }
    void clear() noexcept override
    {
        for (auto& l : line_) l.reset();
        for (auto& b : body_) b.reset();
        turn_.reset(); second_.reset(); size_.reset(); pace_.reset();
        wave_.snap (picked (wave));
        delay_ = rest_;
        amount_ = picked (trigger) == 1 && up_ >= 1.0 ? 1.0 : 0.0;
        there_.snap (amount_);
    }
    void unlink() noexcept override { line_[1] = line_[0]; body_[1] = body_[0]; }
    void dials() noexcept override
    {
        const double hz = sweepHz (notes, value (speed), 0.1, 20.0);
        turn_.setHz (hz);
        // A straight fade that passes 90 % after RISE; back down it takes 0.15 s.
        up_ = value (rise) < 0.002 ? 1.0 : 0.9 / (value (rise) * fs()); down_ = 1.0 / (0.15 * fs());
        const double more = value (colour) / 100.0;
        octaves_ = value (depth) / 1200.0; extra_ = 0.6 * std::max (0.0, 2.0 * more - 1.0) * octaves_; faster_ = kFaster * hz;
        // The delay swings by the area under half a turn of the pitch: 1 / (pi f) for a sine,
        // 1 / (4 f) for a triangle of the same height. It rests where there is room for all of it.
        const double swing = (std::exp2 (octaves_) - 1.0) / hz * (picked (wave) == 1 ? 1.0 / kPi : 0.25) + 1.5 * (std::exp2 (extra_) - 1.0) / (kPi * faster_);
        rest_ = std::min (1.1 * swing, 0.9 * kLongest) + 3.0 / fs();
        home_ = 2.0 * kPi * hz / 25.0;
        to (wood_, std::min (1.0, 1.6 * more));
        const EvenBlend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        amount_ = std::clamp (amount_ + (picked (trigger) == 1 ? up_ : -down_), 0.0, 1.0);
        // The pitch follows the wave, so the delay is worked out from its speed. A slow pull
        // keeps it around its resting place.
        wave_.step (picked (wave));
        double octaves = octaves_ * wave_ (turn_.at());
        if (extra_ > 0.0)
        {
            second_.setHz (faster_ * (1.0 + 0.3 * pace_.next (0.5 * turn_.hz())));
            octaves += extra_ * (0.75 + 0.75 * size_.next (0.7 * turn_.hz())) * sine (second_.at());
            second_.advance();
        }
        turn_.advance();
        delay_ += (1.0 - std::exp2 (amount_ * octaves) - home_ * (delay_ - rest_)) / fs();
        delay_ = std::clamp (delay_, 1.0 / fs(), kLongest);

        const double dry = dry_.next(), wet = wet_.next(), out = level_.next(), at = delay_ * fs(), wood = there_.next (amount_) * wood_.next();
        line_[0].push (l);
        l = out * (dry * l + wet * body_[0].process (line_[0].read (at), wood));
        if (linked()) { r = l; return; }
        line_[1].push (r);
        r = out * (dry * r + wet * body_[1].process (line_[1].read (at), wood));
    }

    static constexpr double kFaster = 2.7;                         // of the second movement against the first
    std::array<dsp::DelayLine, 2> line_;
    Phase turn_, second_;
    Waver wave_;
    Wander size_, pace_;
    Lag there_;                                                    // of the body: a filter must not jump
    std::array<Body, 2> body_;
    Ramp dry_, wet_, level_, wood_;
    double delay_ = 0.0, rest_ = 0.0, amount_ = 1.0, up_ = 1.0, down_ = 1.0, octaves_ = 0.0, extra_ = 0.0, faster_ = 10.0, home_ = 1.0;
};
} // namespace

void addStudioVibrato (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.studio-vibrato";
    i.name = "Studio Vibrato";
    i.method = Method::behavioural;
    i.note = "Follows the published control lists of digital vibratos. Depth in cents, the same at every rate, is a choice; so slow and deep settings delay the sound, up to 0.2 s at 0.1 Hz and 100 cents. "
             "The pitch follows the wave. Trigger On fades the vibrato in over Rise Time, Off lets it fade out. What Colour does inside the original is not published: here it puts six fixed resonances behind the pitch, as an instrument's body does, and above 50 % it adds a second movement 2.7 times as fast, uneven in size and speed. Level and Note are additions.";
    i.params = {
        hertz ("rate", "Rate", 0.1f, 20.0f, 4.2f, 0.255f, true),
        { "depth", "Depth", Unit::cents, 0.0f, 100.0f, 38.0f },
        waveform ("wave", "Waveform", 1),
        timeSeconds ("rise", "Rise Time", 0.0f, 5.0f, 0.0f),
        onOff ("trigger", "Trigger", true),
        percent ("colour", "Colour", 50.0f),
        percent ("mix", "Mix", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<StudioVibrato> (r, i);
}
} // namespace mr::modulation
