// Four transistor phase stages with very different capacitors, swept by one lamp
// that shines on four photocells.
#include "PhaserVoices.h"

namespace mr::modulation
{
namespace
{
// End stop of the speed pot: 4.7k or 2.2k in the drawings, which give 6.0 and 10.3 Hz. An
// original was measured at 7.6 Hz (DAFx-19), which takes this much.
constexpr double kEndStop = 3.35e3;

// Speed of the phase-shift oscillator with 1 uF in each of its three arms and `ohms`
// in the two legs: the ladder's lag has to equal the lead of the last arm into 2.2M.
double ladderHz (double ohms) noexcept
{
    double low = 0.05, high = 50.0;
    for (int k = 0; k < 40; ++k)
    {
        const double f = std::sqrt (low * high), w = 2.0 * kPi * f * ohms * 1.0e-6;
        const double lag = std::atan2 (3.0 * w, 1.0 - w * w) - std::atan (3.0 * w), lead = std::atan (1.0 / (2.0 * kPi * f * 2.2));
        (lag > lead ? high : low) = f;
    }
    return std::sqrt (low * high);
}

class LamplightVibe : public MonoPedal<VibeVoice, VibeControl>
{
public:
    enum Param { speed, intensity, mode, volume, mix, feedback, lampBias, follow, trim, spread, notes };
    using MonoPedal::MonoPedal;

private:
    void build() override
    {
        MonoPedal::build();
        curves_.trace();
        for (auto& v : voice_) v.curves = &curves_;
        speeds_.fill (0.0, 1.0, [] (double x)
        {
            const double r = kEndStop + speedPot (100.0e3, x);
            return ladderHz (r * 220.0e3 / (r + 220.0e3));
        });
        for (auto& l : lamp_) l.prepare (fs());
        turn_.prepare (fs()); level_.prepare (fs());
    }
    void clear() noexcept override
    {
        MonoPedal::clear(); turn_.reset(); level_.reset();
        for (size_t s = 0; s < 2; ++s) lamp_[s].snap (current ((double) s * offset_));
    }
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, speeds_ (value (speed) / 10.0), 0.05, 20.0));
        swing_ = 0.0376 * value (intensity);
        rest_ = 0.566 + 0.006 * (value (lampBias) - 50.0);
        const Blend b (value (mix));
        // Chorus: 100k each into the 100k volume pot. Vibrato: 47k into 220k and the pot.
        const bool chorus = picked (mode) == 0;
        to (dry_, chorus ? b.dry / 3.0 : 0.0); to (wet_, chorus ? b.wet / 3.0 : 68.75 / 115.75);
        to (back_, value (feedback) / 100.0 / 3.75);
        to (in_, 1.0); to (out_, value (volume) / 10.0 * dsp::dbToGain (value (trim)));
        chase_ = value (follow) / 100.0;
        offset_ = value (spread) / 360.0;
    }
    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void unlink() noexcept override { MonoPedal::unlink(); lamp_[1] = lamp_[0]; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    double current (double offset) const noexcept { return rest_ + swing_ * sine (turn_.at (offset)); } // 1 is full brightness
    void frame (double& l, double& r) noexcept override
    {
        faster_ = level_.factor (std::max (std::abs (l), std::abs (r)), chase_);
        MonoPedal::frame (l, r);
    }
    void sweep() noexcept override
    {
        for (size_t s = 0; s < 2; ++s) cell_[s] = lamp_[s].next (std::max (0.0, current ((double) s * offset_)));
        turn_.advance (faster_);
        dryNow_ = dry_.next(); wetNow_ = wet_.next(); backNow_ = back_.next();
    }
    VibeControl control (int s) noexcept override { return { cell_[(size_t) s], dryNow_, wetNow_, backNow_, true }; }

    VibeCurves curves_;
    Curve speeds_;
    std::array<Lamp, 2> lamp_;
    std::array<double, 2> cell_ {};
    LevelFollower level_;
    Phase turn_;
    Ramp dry_, wet_, back_;
    double dryNow_ = 0.0, wetNow_ = 0.0, backNow_ = 0.0, swing_ = 0.4, rest_ = 0.55, chase_ = 0.0, faster_ = 1.0, offset_ = 0.0;
};
} // namespace

void addLamplightVibe (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.lamplight-vibe";
    i.name = "Lamplight Vibe";
    i.reference = "Shin-ei / Univox Uni-Vibe";
    i.method = Method::circuit;
    i.note = "Preamp and phase splitters run on transfer curves solved from their netlists, the four phase networks and the mixer on the factory values, the oscillator on the phase of its ladder. "
             "Lamp, photocells and top speed are a physical model fitted to a published measurement of an original: a hollow that climbs to 6.8 kHz in 0.16 s and takes 0.23 s to come down. "
             "Mix, Feedback, Lamp Bias, Follow, Trim, Spread and Note are additions.";
    i.params = {
        speedKnob ("speed", "Speed", 4.0f),
        knob ("intensity", "Intensity", 9.0f),
        choice ("mode", "Mode", { "Chorus", "Vibrato" }, 0),
        knob ("volume", "Volume", 8.0f),
        percent ("mix", "Mix", 50.0f),
        percent ("feedback", "Feedback", 0.0f, 80.0f),
        percent ("lampbias", "Lamp Bias", 50.0f),
        percent ("follow", "Follow", 0.0f),
        decibels ("trim", "Trim", -12.0f, 18.0f, 2.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<LamplightVibe> (r, i);
}
} // namespace mr::modulation
