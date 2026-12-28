// A gated fuzz whose oscillators start again with every cycle of the string, with a square
// chopper behind it and a slow or very fast sweep inside.
#include "Pedal.h"
#include "Shapers.h"

namespace mr::fuzz
{
namespace
{
class SawmillVoice
{
public:
    enum Role { overtone, volume, chop, rate, sweep, fast, slowRate, fastRate, strong, depth, gate };
    static constexpr int kOversampling = 4;
    static constexpr double kTail = 0.1;

    void prepare (double rateNow, double fs) noexcept
    {
        rate_ = rateNow;
        finder_.prepare (rate_); peak_.prepare (rate_); peak_.set (0.2, 22.0);
        thin_.set (rate_, 45.0); block_.set (fs, 18.0); top_.lowpass (fs, 11000.0, 0.65);
        edge_ = 1.0 - std::exp (-1.0 / (0.0004 * rate_)); glide_ = 1.0 - std::exp (-1.0 / (0.004 * rate_));
    }
    void reset() noexcept
    {
        finder_.reset(); peak_.reset(); thin_.reset(); block_.reset(); top_.reset(); limit_.reset();
        for (auto& o : tones_) o.reset();
        chopPhase_ = sweepPhase_ = 0.0; door_ = 0.0; cut_ = 1.0; amount_ = sweeping_ ? 1.0 : 0.0; passing_ = false;
    }
    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case overtone: overtone_ = value / 10.0; break;
            case volume:   level_ = panelGain (value, 5.0); break;
            case chop:     chopping_ = value > 0.5; break;
            case rate:     chopRate_ = value; break;
            case sweep:    sweeping_ = value > 0.5; break;
            case fast:     fast_ = value > 0.5; break;
            case slowRate: slow_ = value; break;
            case fastRate: quick_ = value; break;
            case strong:   strong_ = value > 0.5; break;
            case depth:    depth_ = value / 100.0; break;
            case gate:     threshold_ = dsp::dbToGain (value); break;
        }
    }
    double before (double x) const noexcept { return x; }
    double tick (double x) noexcept
    {
        // The gate of the fuzz: nothing hums, nothing fades out.
        const double loud = peak_.process (std::abs (x));
        const bool was = passing_;
        passing_ = loud > (passing_ ? 0.45 : 1.0) * threshold_;
        door_ += edge_ * ((passing_ ? 1.0 : 0.0) - door_);
        if (passing_ && ! was) chopPhase_ = 0.0;              // every phrase starts with sound

        // The sweep is a triangle that may run so fast that it becomes a note of its own.
        sweepPhase_ += (fast_ ? quick_ : slow_) / rate_; sweepPhase_ -= std::floor (sweepPhase_);
        const double triangle = 1.0 - 4.0 * std::abs (sweepPhase_ - 0.5);
        amount_ += glide_ * ((sweeping_ ? 1.0 : 0.0) - amount_);
        chopPhase_ += chopRate_ / rate_; chopPhase_ -= std::floor (chopPhase_);
        cut_ += edge_ * ((chopping_ && chopPhase_ >= 0.5 ? 0.0 : 1.0) - cut_);

        // Two oscillators, both thrown back to their start by the string. The first belongs to
        // Overtone, the second to the sweep.
        if (--count_ <= 0)
        {
            count_ = 8;
            const double top = strong_ ? 6500.0 : 2200.0, bottom = strong_ ? 180.0 : 90.0;
            step_[0] = between (bottom, top, overtone_) / rate_;
            step_[1] = between (130.0, 3800.0, 0.5 + 0.5 * depth_ * triangle) / rate_;
        }
        const bool start = finder_.process (x);
        const double since = finder_.since(), first = tones_[0].next (step_[0], start, since), second = tones_[1].next (step_[1], start, since);
        const double body = limit_ (300.0 * thin_.high (x));
        const double wild = strong_ ? 1.0 : 0.65;
        // Multiplied with the first one the second tears holes into it: less even than Overtone.
        const double wave = (1.0 - 0.45 * wild) * body + wild * first * (1.0 + amount_ * (0.5 * second - 0.5)) + 0.6 * amount_ * second
                          + (fast_ ? 0.45 : 0.0) * amount_ * depth_ * triangle;
        return door_ * cut_ * wave;
    }
    double after (double y) noexcept { return level_ * 0.1 * top_.process (block_.high (y)); }

private:
    // A square wave that can be sent back to its start between two samples.
    struct Hard
    {
        double phase = 0.0, last = 1.0;
        JumpRounder jump;
        void reset() noexcept { phase = 0.0; last = 1.0; jump.reset(); }
        double next (double inc, bool start, double since) noexcept
        {
            double at = 0.0;
            if (start) { phase = inc * since; at = since; }
            else
            {
                const double before = phase;
                phase += inc;
                if (phase >= 1.0) { phase -= 1.0; at = std::min (phase / inc, 1.0); }
                else if (before < 0.5 && phase >= 0.5) at = std::min ((phase - 0.5) / inc, 1.0);
            }
            const double wave = phase < 0.5 ? 1.0 : -1.0, height = wave - last;
            last = wave;
            return jump (wave, height, at);
        }
    };
    double rate_ = 192000.0, overtone_ = 0.5, level_ = 1.0, chopRate_ = 6.0, slow_ = 0.3, quick_ = 60.0, depth_ = 0.7, threshold_ = 0.006;
    double edge_ = 0.1, glide_ = 0.01, door_ = 0.0, cut_ = 1.0, amount_ = 0.0, chopPhase_ = 0.0, sweepPhase_ = 0.0;
    double step_[2] { 0.001, 0.001 };
    int count_ = 0;
    bool chopping_ = true, sweeping_ = false, fast_ = false, strong_ = true, passing_ = false;
    std::array<Hard, 2> tones_;
    PeriodFinder finder_;
    dsp::Envelope peak_;
    dsp::OnePole thin_, block_;
    dsp::Biquad top_;
    SoftLimit limit_;
};
} // namespace

void addSawmill (Registry& r)
{
    const auto synced = [] (Knob k) { k.spec.tempoSync = true; return k; };
    using V = SawmillVoice;
    addPedal<V> (r, Method::behavioural, "fuzz.sawmill", "Sawmill Fuzz", "Rainger FX Dr Freakenstein Chop Fuzzz",
        "Follows the maker's manual: a full gated fuzz with an oscillator that the guitar resets, so that Overtone sounds like an extreme phaser, a hard square chop, and a sweep of a second part of the circuit that is slow or so fast that it adds a drone. "
        "The waves, their ranges and how they are mixed are our own design.",
        { dial (V::overtone, "overtone", "Overtone", 5.5f), dial (V::volume, "volume", "Volume", 5.0f), onOff (V::chop, "chop", "Chop", 1.0f),
          synced (knob (V::rate, "rate", "Chop Rate", Unit::hertz, 0.5f, 30.0f, 6.0f, 0.4f)), onOff (V::sweep, "sweep", "Sweep", 0.0f), onOff (V::fast, "fast", "Fast", 0.0f),
          synced (knob (V::slowRate, "slow-rate", "Slow Rate", Unit::hertz, 0.05f, 12.0f, 0.4f, 0.35f)), knob (V::fastRate, "fast-rate", "Fast Rate", Unit::hertz, 12.0f, 600.0f, 73.4f, 0.4f),
          onOff (V::strong, "high-range", "High Range", 1.0f), percent (V::depth, "depth", "Sweep Depth", 70.0f), inDb (V::gate, "gate", "Gate", -70.0f, -20.0f, -44.0f) });
}
} // namespace mr::fuzz
