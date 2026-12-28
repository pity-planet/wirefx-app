// A square-wave fuzz with two more square waves beside it, made by an oscillator that has
// to chase the string: a phase-locked loop whose reflexes are on the panel.
#include "Pedal.h"
#include "Shapers.h"

namespace mr::fuzz
{
namespace
{
class CicadaVoice
{
public:
    enum Role { fuzz, high, low, harmony, follow, sway, level, gate };
    static constexpr int kOversampling = 4;
    static constexpr double kTail = 0.2;
    static constexpr double kRatios[9][2] { { 2.0, 0.5 }, { 2.25, 0.5625 }, { 2.5, 0.625 }, { 8.0 / 3.0, 2.0 / 3.0 }, { 3.0, 0.75 }, { 3.5, 0.875 }, { 4.0, 0.25 }, { 1.0, 0.5 }, { 1.5, 0.75 } };

    void prepare (double rate, double fs) noexcept
    {
        rate_ = rate;
        finder_.prepare (rate); peak_.prepare (rate); peak_.set (0.3, 30.0);
        thin_.set (rate, 60.0); block_.set (fs, 18.0); top_.lowpass (fs, 7500.0, 0.6);
        move_ = 1.0 - std::exp (-1.0 / (0.0015 * rate));
        tune();
    }
    void reset() noexcept
    {
        finder_.reset(); peak_.reset(); thin_.reset(); block_.reset(); top_.reset(); limit_.reset();
        noise_ = dsp::Noise (0x6D2B79F5u);
        aim_ = pitch_ = std::log2 (150.0); speed_ = 0.0; pull_ = 0.0; beat_ = 0.0; phase_ = 0.0; from_ = to_ = 0.0; door_ = 0.0; passing_ = false; first_ = true;
        for (auto& v : voices_) { v.phase = 0.0; v.jump.reset(); }
    }
    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case fuzz:    fuzz_ = panelGain (value, 6.0); break;
            case high:    voices_[0].gain = panelGain (value, 6.0); break;
            case low:     voices_[1].gain = panelGain (value, 6.0); break;
            case harmony: for (size_t v = 0; v < 2; ++v) voices_[v].ratio = kRatios[std::clamp ((int) value, 0, 8)][v]; break;
            case follow:  follow_ = value / 10.0; tune(); break;
            case sway:    sway_ = value / 10.0; tune(); break;
            case level:   level_ = dsp::dbToGain (value); break;
            case gate:    threshold_ = dsp::dbToGain (value); break;
        }
    }
    double before (double x) const noexcept { return x; }
    double tick (double x) noexcept
    {
        const double loud = peak_.process (std::abs (x));
        const bool was = passing_;
        passing_ = loud > (passing_ ? 0.4 : 1.0) * threshold_;
        door_ += move_ * ((passing_ ? 1.0 : 0.0) - door_);
        if (passing_ && ! was) first_ = true;

        if (finder_.process (x) && passing_)
        {
            const double length = finder_.period();
            if (length > rate_ / 1800.0 && length < rate_ / 30.0)
            {
                aim_ = std::log2 (rate_ / length);
                if (first_ && follow_ >= 0.999) { pitch_ = aim_; speed_ = 0.0; }
                first_ = false;
                // The phase detector: how far the oscillator is beside the string at this moment.
                double beside = phase_; beside -= std::floor (beside + 0.5);
                pull_ = -hold_ * beside / length;
            }
        }
        // The loop filter. Damped it glides to the new note, undamped it overshoots and circles it.
        speed_ += step_ * (stiff_ * (aim_ - pitch_) - damp_ * speed_);
        pitch_ += step_ * speed_;
        beat_ += beatStep_;
        if (beat_ >= 1.0) { beat_ -= 1.0; from_ = to_; to_ = noise_.next(); }
        double lean = 0.0;
        if (depth_ > 0.0) lean = depth_ * (0.75 * std::sin (2.0 * dsp::kPi * beat_) + 0.9 * (from_ + (to_ - from_) * beat_));
        if (--count_ <= 0) { count_ = 16; base_ = std::exp2 (std::clamp (pitch_ + lean, 4.0, 12.0)) / rate_; } // every sixteenth sample is enough
        const double advance = std::max (base_ + pull_, 0.0);
        phase_ += advance; phase_ -= std::floor (phase_);

        double sum = fuzz_ * limit_ (250.0 * thin_.high (x));
        for (auto& v : voices_) sum += v.gain * v.next (advance);
        return door_ * sum;
    }
    double after (double y) noexcept { return level_ * 0.062 * top_.process (block_.high (y)); }

private:
    struct Square
    {
        double phase = 0.0, ratio = 1.0, gain = 1.0;
        JumpRounder jump;
        double next (double base) noexcept
        {
            const double inc = std::min (base * ratio, 0.4), before = phase;
            phase += inc;
            double height = 0.0, since = 0.0;
            if (phase >= 1.0) { phase -= 1.0; height = 2.0; since = inc > 0.0 ? std::min (phase / inc, 1.0) : 0.0; }
            else if (before < 0.5 && phase >= 0.5) { height = -2.0; since = inc > 0.0 ? std::min ((phase - 0.5) / inc, 1.0) : 0.0; }
            return jump (phase < 0.5 ? 1.0 : -1.0, height, since);
        }
    };
    void tune() noexcept
    {
        const double quick = 1.0 / between (0.22, 0.0035, follow_);
        step_ = 1.0 / rate_; stiff_ = quick * quick; damp_ = 2.0 * quick * dsp::lerp (1.0, 0.1, sway_);
        hold_ = 0.35 * (1.0 - sway_) * (1.0 - sway_);
        depth_ = 0.45 * sway_ * sway_;                       // octaves
        beatStep_ = between (0.8, 11.0, follow_) / rate_;
    }

    double rate_ = 192000.0, fuzz_ = 1.0, level_ = 1.0, threshold_ = 0.003, follow_ = 0.7, sway_ = 0.2, move_ = 0.01, door_ = 0.0;
    double step_ = 0.0, stiff_ = 0.0, damp_ = 0.0, hold_ = 0.0, depth_ = 0.0, beatStep_ = 0.0;
    double aim_ = 7.0, pitch_ = 7.0, speed_ = 0.0, pull_ = 0.0, beat_ = 0.0, phase_ = 0.0, from_ = 0.0, to_ = 0.0, base_ = 0.0;
    int count_ = 0;
    bool passing_ = false, first_ = true;
    std::array<Square, 2> voices_;
    PeriodFinder finder_;
    dsp::Envelope peak_;
    dsp::OnePole thin_, block_;
    dsp::Biquad top_;
    dsp::Noise noise_;
    SoftLimit limit_;
};
} // namespace

void addCicada (Registry& r)
{
    addPedal<CicadaVoice> (r, Method::behavioural, "fuzz.cicada", "Cicada Harmonizer", "Beetronics Swarm",
        "Follows what is published: the note becomes a square wave, its frequency is multiplied and divided, nine harmonies have a high and a low voice each, and two controls set how fast and how steadily those follow the playing. One note at a time. "
        "Which intervals there are and the loop that chases the string are our own design.",
        { dial (CicadaVoice::fuzz, "fuzz", "Fuzz", 6.0f), dial (CicadaVoice::high, "high", "High Voice", 5.5f), dial (CicadaVoice::low, "low", "Low Voice", 6.5f),
          choice (CicadaVoice::harmony, "harmony", "Harmony", { "Octaves", "Major 2nd", "Major 3rd", "4th", "5th", "Minor 7th", "Two octaves", "Unison", "Close 5th" }, 4.0f),
          dial (CicadaVoice::follow, "follow", "Follow", 7.0f), dial (CicadaVoice::sway, "sway", "Sway", 2.0f),
          inDb (CicadaVoice::level, "level", "Level", -24.0f, 12.0f, 0.0f), inDb (CicadaVoice::gate, "gate", "Gate", -70.0f, -20.0f, -50.0f) });
}
} // namespace mr::fuzz
