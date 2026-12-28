// Two uses of a product: a carrier set by hand, and one that stays with the note.
#include "Movement.h"
#include "NoteFinder.h"

#include <atomic>

namespace mr::modulation
{
namespace
{
using namespace movement;

// Oscillator of a carrier, run at the rate of the audio path. Its frequency holds for
// one host sample.
struct Carrier
{
    void reset() noexcept { phase = 0.0; }
    void advance() noexcept { phase += step; phase -= std::floor (phase); }
    double phase = 0.0, step = 0.0;
};

// --- carrier ring -------------------------------------------------------------------------
class CarrierRing : public ModEffect
{
public:
    enum Param { freq, depth, shape, amfm, mix, lfoRate, lfoDepth, lfoShape, amFreq, am, level, notes };
    explicit CarrierRing (const EffectInfo& i) : ModEffect (i, 4) {}

private:
    static constexpr double kSwing = 1.0;      // octaves either way at full LFO depth
    static constexpr double kBend = 0.55;      // largest change of delay per second of time: pitch down to 0.45 and up to 1.55
    static constexpr double kLongest = 1.0e-3; // seconds either way

    void build() override
    {
        for (auto& s : side_) { s.over.setFactor (factor()); s.line.prepare ((int) (2.0 * kLongest * rate()) + 8); }
        sweep_.prepare (fs()); beat_.prepare (fs());
        square_.seconds (fs(), 0.003); sway_.seconds (fs(), 0.004);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { s.over.reset(); s.line.reset(); }
        carrier_.reset(); sweep_.reset(); beat_.reset();
        square_.snap (picked (shape)); sway_.snap (0.0);
    }
    void unlink() noexcept override { side_[1] = side_[0]; }
    void dials() noexcept override
    {
        to (pitch_, std::log2 (value (freq)));
        swing_ = kSwing * value (lfoDepth) / 100.0;
        sweep_.setHz (sweepHz (notes, value (lfoRate), 0.02, 20.0));
        beat_.setHz (value (amFreq));
        const EvenBlend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet); to (ring_, value (depth) / 100.0); to (bend_, value (amfm) / 100.0);
        to (beats_, value (am) / 100.0); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (sweep_, notes, n); }
    double lfo() const noexcept
    {
        const double p = sweep_.at();
        switch (picked (lfoShape)) { case 0: return sine (p); case 1: return triangle (p); case 2: return p < 0.5 ? 1.0 : -1.0; default: return 2.0 * p - 1.0; }
    }
    void frame (double& l, double& r) noexcept override
    {
        const double hz = std::clamp (std::exp2 (pitch_.next() + (swing_ > 0.0 ? swing_ * lfo() : 0.0)), 0.5, 10.0e3);
        carrier_.step = hz / rate();
        const double square = square_.next (picked (shape)), depthNow = ring_.next(), bend = bend_.next();
        const double beats = beats_.next(), level = level_.next();
        const double dry = level * dry_.next(), wet = level * wet_.next() * (beats > 0.0 ? 1.0 - beats * (0.5 - 0.5 * sine (beat_.at())) : 1.0);
        sweep_.advance(); beat_.advance();

        // The delay of the FM part may change by kBend at most, or it would read backwards.
        // The way to a new depth is smooth, also when the LFO jumps.
        const double sway = sway_.next (std::min (kLongest, kBend / (2.0 * kPi * hz)) * depthNow * rate());
        std::array<double, 4> gain {}, delay {};
        for (int k = 0; k < factor(); ++k)
        {
            const double s = sine (carrier_.phase);
            double c = s, m = s;
            if (square > 1.0e-6)
            {
                c += square * (softSquare (carrier_.phase, carrier_.step) - c);
                m += square * (0.5 * soft (3.0 * s) - m); // round shoulders, half the size for twice the slope
            }
            gain[(size_t) k] = (1.0 - bend) * (1.0 - depthNow + depthNow * c);
            delay[(size_t) k] = 1.0 + sway * (1.0 + m);
            carrier_.advance();
        }
        const auto run = [&] (Side& s, double x) noexcept
        {
            size_t k = 0;
            return s.over.process (x, [&] (double v) noexcept
            {
                s.line.push (v);
                double y = gain[k] * v;
                if (bend > 0.0) y += bend * s.line.read (delay[k]);
                ++k;
                return dry * v + wet * y;
            });
        };
        l = run (side_[0], l);
        r = linked() ? l : run (side_[1], r);
    }

    struct Side { dsp::Oversampler over; dsp::DelayLine line; };
    std::array<Side, 2> side_;
    Carrier carrier_;
    Phase sweep_, beat_;
    Lag square_, sway_;
    Ramp dry_, wet_, ring_, bend_, beats_, level_, pitch_;
    double swing_ = 0.0;
};

// --- tracking ring ---------------------------------------------------------------------------
class TrackingRing : public ModEffect
{
public:
    enum Param { freq, intelligent, modRate, modDepth, effect, direct, level, notes };
    explicit TrackingRing (const EffectInfo& i) : ModEffect (i, 2) {}
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Carrier, Hz"; }
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

private:
    void build() override
    {
        finder_.prepare (fs()); sweep_.prepare (fs());
        pitch_.seconds (fs(), 0.0015);
        for (auto& s : side_) { s.over.setFactor (factor()); s.block.prepare (fs()); }
    }
    void clear() noexcept override
    {
        finder_.reset(); sweep_.reset(); carrier_.reset();
        for (auto& s : side_) { s.over.reset(); s.block.reset(); }
        heard_ = std::log2 (110.0);
        pitch_.snap (goal());
    }
    void unlink() noexcept override { side_[1] = side_[0]; }
    // The ratio runs from a quarter of the note over 1.41 in the middle, which sounds
    // like a bell, to eight times the note.
    double goal() const noexcept { return picked (intelligent) == 1 ? heard_ + ratio_ : fixed_; }
    void dials() noexcept override
    {
        const double x = value (freq) / 100.0;
        ratio_ = 5.0 * x - 2.0;                              // octaves above the note
        fixed_ = std::log2 (50.0) + x * std::log2 (100.0);   // 50 Hz to 5 kHz
        swing_ = value (modDepth) / 100.0;                   // octaves either way
        sweep_.setHz (sweepHz (notes, value (modRate), 0.05, 15.0));
        to (wet_, value (effect) / 100.0); to (dry_, value (direct) / 100.0); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (sweep_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        if (finder_.push (0.5 * (l + r) / kFullScaleVolts)) heard_ = std::log2 (finder_.hertz());
        const double hz = std::clamp (std::exp2 (pitch_.next (goal()) + (swing_ > 0.0 ? swing_ * sine (sweep_.at()) : 0.0)), 5.0, 10.0e3);
        sweep_.advance();
        shown_.store ((float) hz, std::memory_order_relaxed);
        carrier_.step = hz / rate();
        std::array<double, 2> c {};
        for (int k = 0; k < factor(); ++k) { c[(size_t) k] = sine (carrier_.phase); carrier_.advance(); }
        const double level = level_.next(), dry = level * dry_.next(), wet = level * wet_.next();
        const auto run = [&] (Side& s, double x) noexcept
        {
            size_t k = 0;
            // A carrier in unison leaves a difference tone of almost zero hertz.
            return dry * x + wet * s.block.process (s.over.process (x, [&] (double v) noexcept { return v * c[k++]; }));
        };
        l = run (side_[0], l);
        r = linked() ? l : run (side_[1], r);
    }

    struct Side { dsp::Oversampler over; Blocker block; };
    std::array<Side, 2> side_;
    NoteFinder finder_;
    Carrier carrier_;
    Phase sweep_;
    Lag pitch_;
    Ramp wet_, dry_, level_;
    std::atomic<float> shown_ { 0.0f };
    double heard_ = 6.78, ratio_ = 0.5, fixed_ = 9.0, swing_ = 0.0;
};

} // namespace

void addCarrierRing (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.carrier-ring";
    i.name = "Carrier Ring";
    i.method = Method::behavioural;
    i.note = "The product and its sidebands are exact, and the square carrier has no partials that fold. Depth goes from no modulation over a tremolo with the carrier's speed to the balanced product. "
             "How the FM part works (the carrier moves a short delay, by less the faster it is), the octave of LFO reach and all ranges are our choice. Level and Note are additions.";
    i.params = {
        hertz ("freq", "Frequency", 1.0f, 5000.0f, 220.0f, 0.162f, false),
        percent ("depth", "Depth", 100.0f),
        choice ("shape", "Shape", { "Sine", "Square" }, 0),
        percent ("amfm", "AM / FM", 0.0f),
        percent ("mix", "Mix", 50.0f),
        hertz ("lforate", "LFO Rate", 0.02f, 20.0f, 1.0f, 0.199f, true),
        percent ("lfo", "LFO Depth", 0.0f),
        choice ("lfoshape", "LFO Shape", { "Sine", "Triangle", "Square", "Ramp" }, 0),
        hertz ("amfreq", "AM Freq", 0.1f, 50.0f, 5.0f, 0.22f, false),
        percent ("am", "AM", 0.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<CarrierRing> (r, i);
}

void addTrackingRing (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.tracking-ring";
    i.name = "Tracking Ring";
    i.method = Method::behavioural;
    i.note = "Follows the published behaviour: with Intelligent on the carrier keeps its interval to the played note, off it stays where Frequency puts it. "
             "The pitch detector is our own, for single notes from 30 Hz to 1.2 kHz, and holds the last one in between. The ratio from 1/4 to 8, the fixed carrier from 50 Hz to 5 kHz and one octave of modulation either way are our choice. Level and Note are additions.";
    i.params = {
        percent ("freq", "Frequency", 50.0f),
        toggle ("intelligent", "Intelligent", true),
        hertz ("modrate", "Mod Rate", 0.05f, 15.0f, 1.0f, 0.238f, true),
        percent ("moddepth", "Mod Depth", 0.0f),
        percent ("effect", "Effect Level", 100.0f),
        percent ("direct", "Direct Mix", 50.0f),
        decibels ("level", "Level", -12.0f, 12.0f, -1.0f),
        note(),
    };
    addBlock<TrackingRing> (r, i);
}

} // namespace mr::modulation
