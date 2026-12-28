// Elastic Bucket: a bucket echo whose time can be pulled like rubber while a foot is down, and snaps back
// when it is lifted. What is inside the chain bends with it. A second foot swaps the repeats for a second setting.
// Gain and Tone stand inside the loop, so every repeat is a little rougher and duller, or thinner, than the last.
//   in + feedback > gain stage > two poles > levelled chain > two poles > tone > out, feedback
#include "Bucket.h"
#include "IconParts.h"

namespace mr::delay
{
namespace
{
using namespace boutique;

class ElasticBucket : public EchoBlock
{
public:
    enum Param { time, repeats, level, rate, depth, gain, tone, stretch, regen, pull, push, ratio, note, noise, direct };
    static constexpr int kStages = 16384;                                     // 1.5 s at a clock of 5.5 kHz
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return loopTail (seconds() * (on (pull) ? 4.0 : 1.0), law (value (on (push) ? regen : repeats))); }

private:
    static double law (double knob) noexcept { const double x = 0.1 * knob; return 1.25 * x * (0.5 + 0.5 * x); }
    double seconds() const noexcept
    {
        constexpr double part[3] { 1.0, 0.75, 0.5 };
        if (choice (note) == 0) return 0.001 * std::clamp (value (time) * part[choice (ratio)], 30.0, 1500.0);
        return 0.001 * std::clamp (noteMs (choice (note), bpm(), 30.0, 1500.0) * part[choice (ratio)], 30.0, 1500.0);
    }
    void setup() override
    {
        const double fs = sampleRate();
        chain_.prepare (fs, kStages); hold_.prepare (fs, 60.0); tone_.prepare (fs, 750.0); low_.set (fs, 55.0);
        for (int k = 0; k < 2; ++k) { before_[(size_t) k].lowpass (fs, 3600.0, k == 0 ? 0.541196 : 1.306563); after_[(size_t) k].lowpass (fs, 3100.0, k == 0 ? 0.541196 : 1.306563); }
        body_.peak (fs, 280.0, 0.7, 2.0); level_.prepare (fs); level_.set (4.0, 160.0);
        for (auto* g : { &fb_, &wet_, &gain_, &swing_, &direct_ }) g->prepare (fs, 14.0);
        lag_ = 2.61312593 / (2.0 * kPi) * (1.0 / 3600.0 + 1.0 / 3100.0) + 1.0 / fs;
    }
    void clear() noexcept override
    {
        chain_.clear(); tone_.clear(); low_.reset(); body_.reset(); level_.reset(); curve_.clear(); for (auto* f : { &before_, &after_ }) for (auto& b : *f) b.reset(); phase_ = 0.0; pulled_ = 0.0; back_ = 0.0; press_ = 1.0;
    }
    void update (bool now) noexcept override
    {
        hold_.to (std::log (seconds()), now); fb_.to (law (value (on (push) ? regen : repeats)), now); wet_.to (0.13 * value (level), now); direct_.to (share (direct), now); gain_.to (dsp::dbToGain (2.4 * value (gain)), now);
        swing_.to (0.03 * std::pow (0.1 * value (depth), 1.6), now); tone_.set (1.0 * (value (tone) - 5.0), now);
        chain_.setChip (kStages, 1.9, 0.6 * Bucket::noise (share (noise)), 2);
        // Left half of the dial: longer, the middle at once, the end slowly. Right half: shorter.
        const double d = value (stretch) - 5.0; goal_ = on (pull) ? (d <= 0.0 ? 1.386 : -1.386) : 0.0;
        const double slow = 0.12 * std::pow (28.0, 1.0 - std::abs (d) / 5.0);     // seconds
        ease_ = 1.0 - std::exp (-1.0 / (slow * 0.45 * sampleRate()));
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double turn = value (rate) / sampleRate();
        for (int i = 0; i < n; ++i)
        {
            phase_ += turn; if (phase_ >= 1.0) phase_ -= 1.0;
            pulled_ += ease_ * (goal_ - pulled_);
            const double swing = swing_.next() * std::sin (2.0 * kPi * phase_), seconds = std::clamp (std::exp (hold_.next() + pulled_) * (1.0 + swing), 0.012, 3.0);
            const double x = 0.5 * ((double) l[i] + r[i]), g = gain_.next(), fb = fb_.next(), wet = wet_.next(), dry = direct_.next();
            // A gain stage of diodes against a transistor: the more it is driven, the more the second harmonic comes up. Loud repeats lower it.
            const double u = curve_.process (1.5 * g * (x + fb * back_), 0.20) / (1.5 * std::pow (g, 0.75));
            const double e = level_.process (std::abs (u)); press_ += 0.01 * (std::min (1.0, std::sqrt (0.16 / (e + 1.0e-6))) - press_);
            const double held = 0.55 * press_ + 0.45, y = chain_.process (before_[1].process (before_[0].process (kFullScaleVolts * 0.7 * held * u)), chain_.clockFor (seconds - lag_)) / (0.7 * kFullScaleVolts);
            back_ = quiet (tone_.process (body_.process (low_.high (after_[1].process (after_[0].process (y))))) * 0.86);
            const double w = wet * back_;
            l[i] = (float) (dry * l[i] + w); r[i] = (float) (dry * r[i] + w);
        }
    }

    Bucket chain_;
    LeanRound curve_;
    Tilt tone_;
    dsp::OnePole low_;
    dsp::Biquad body_;
    std::array<dsp::Biquad, 2> before_, after_;
    dsp::Envelope level_;
    Glide hold_, fb_, wet_, gain_, swing_, direct_;
    double phase_ = 0.0, pulled_ = 0.0, goal_ = 0.0, ease_ = 0.0, back_ = 0.0, press_ = 1.0, lag_ = 0.0;
};
} // namespace

void addElasticBucket (Registry& r)
{
    EffectInfo i;
    i.id = "delay.elastic-bucket"; i.name = "Elastic Bucket";
    i.reference = "DOD Rubberneck";
    i.note = "All controls, their jobs and the times are published: up to 1.5 s, the stretch while the switch is held, the second setting of the repeats, gain and tone. How far the time is pulled (four times), how fast, and everything inside the chain is our own. "
             "Rubberneck Rate: left half longer, right half shorter, quicker towards the ends. Rubberneck and Regen are the two footswitches when they are held. Note, Noise and Direct Level are added.";
    i.params = {
        timeParam ("time", "Time", 30.0, 1500.0, 560.0), knobParam ("repeats", "Repeats", 4.6), knobParam ("level", "Level", 2.8), hertzParam ("rate", "Mod Rate", 0.05, 8.0, 0.7, 0.35, true), knobParam ("depth", "Mod Depth", 2.0),
        knobParam ("gain", "Gain", 5.0), knobParam ("tone", "Tone", 4.0), knobParam ("stretch", "Rubberneck Rate", 2.5), knobParam ("regen", "Regen Adjust", 9.0),
        switchParam ("pull", "Rubberneck", false), switchParam ("push", "Regen", false), choiceParam ("ratio", "Tap Ratio", { "Quarter", "Dotted Eighth", "Eighth" }, 0), noteParam(), percentParam ("noise", "Noise", 35.0), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<ElasticBucket> (r, i);
}
} // namespace mr::delay
