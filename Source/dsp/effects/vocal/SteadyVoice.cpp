// Two compressors in one: a fast one for single loud syllables and a slow one for
// phrases, with one dial each and a level that stays where it is.
#include "VocalDsp.h"

namespace mr::vocal
{
namespace
{
class SteadyVoice : public ParamBlock
{
public:
    enum Param { amount, peakAmount, speed, output, autoGain, detectorCut };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        drop_ = std::exp (-1000.0 / (peaks::fall * fs)); mean_ = onePole (phrase::window, fs);
        attack1_ = onePole (peaks::attack, fs); attack2_ = onePole (phrase::attack, fs);
        for (Ease* e : { &amount_, &peakAmount_, &trim_ }) e->prepare (fs, 12.0);
        makeup_.prepare (fs, 40.0);                           // not before the reduction it makes up for
        pitch_.prepare (fs / kControlStep, 15.0);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        for (Ease* e : { &amount_, &peakAmount_, &trim_, &makeup_, &pitch_ }) e->snap();
        twin_.reset(); tune();
        for (auto& f : ears_) f.reset();
        peak_ = power_ = first_ = quick_ = slow_ = 0.0; clock_ = 0;
        shownPeaks_.show (0.0); shownPhrase_.show (0.0);
    }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { ears_[1] = ears_[0]; });
        float* const io[2] { b.left, b.right };
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (clock_ == 0 && pitch_.moving()) { pitch_.next(); tune(); }
            clock_ = (clock_ + 1) % kControlStep;
            const double more = amount_.next(), peaky = peakAmount_.next();

            double top = 0.0, p = 0.0;
            for (int s = 0; s < sides; ++s) { const double v = ears_[(size_t) s].process (io[s][i]); top = std::max (top, std::abs (v)); p += v * v; }

            peak_ = std::max (top, peak_ * drop_);
            const double loud = 20.0 * std::log10 (peak_ + 1.0e-9);
            follow (first_, strength (peaky) * squeeze (loud - peaks::threshold (peaky), peaks::ratio, peaks::knee), attack1_, release1_);

            // The second stage hears what the first one leaves.
            power_ += mean_ * (p / sides * gainOf (-2.0 * first_) - power_);
            const double wanted = strength (more) * squeeze (levelOf (power_) - phrase::threshold (more), phrase::ratio, phrase::knee);
            follow (quick_, wanted, attack2_, releaseQuick_);
            follow (slow_, wanted, attack2_, releaseSlow_);

            const double g = gainOf (makeup_.next() + trim_.next() - first_ - 0.5 * (quick_ + slow_));
            for (int s = 0; s < sides; ++s) io[s][i] = (float) (g * io[s][i]);
            if (sides == 1) io[1][i] = io[0][i];
        }
        shownPeaks_.show (first_); shownPhrase_.show (0.5 * (quick_ + slow_));
    }

    int numReadouts() const noexcept override                 { return 2; }
    const char* readoutName (int i) const noexcept override   { return i == 0 ? "Peak stage, dB" : "Phrase stage, dB"; }
    float readout (int i) const noexcept override             { return i == 0 ? shownPeaks_.read() : shownPhrase_.read(); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case speed:
            {
                const double faster = 0.01 * value (speed);
                release1_ = onePole (peaks::release / faster, fs_);
                releaseQuick_ = onePole (phrase::quick / faster, fs_); releaseSlow_ = onePole (phrase::slow / faster, fs_);
                break;
            }
            case output:      trim_.set (value (output)); break;
            case detectorCut: pitch_.set (std::log (value (detectorCut))); break;
            default:
                amount_.set (value (amount)); peakAmount_.set (value (peakAmount));
                makeup_.set (isOn (autoGain) ? levellerMakeup (value (amount), value (peakAmount)) : 0.0);
        }
    }

private:
    static void follow (double& now, double wanted, double attack, double release) noexcept
    {
        now += (wanted > now ? attack : release) * (wanted - now);
        if (wanted == 0.0 && now < 1.0e-6) now = 0.0;
    }
    void tune() noexcept { for (auto& f : ears_) f.highpass (fs_, std::exp (pitch_.value()), kButterworth); }

    double fs_ = 48000.0;
    std::array<dsp::Biquad, 2> ears_;
    Twin twin_;
    Ease amount_, peakAmount_, trim_, makeup_, pitch_;        // percent, percent, dB, dB, logarithm of the frequency
    double drop_ = 1.0, mean_ = 1.0, attack1_ = 1.0, attack2_ = 1.0, release1_ = 1.0, releaseQuick_ = 1.0, releaseSlow_ = 1.0;
    double peak_ = 0.0, power_ = 0.0;                         // amplitude, mean square
    double first_ = 0.0, quick_ = 0.0, slow_ = 0.0;           // reductions in dB
    int clock_ = 0;
    Readout shownPeaks_, shownPhrase_;
};
} // namespace

void addSteadyVoice (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.leveller";
    i.name = "Steady Voice";
    i.method = Method::utility;
    i.note = "Auto Gain keeps a -18 dBFS sine at its level and brings quieter sound up, room noise included: put Breath Keeper in front. "
             "The first millisecond of a peak passes. For a bass set Detector Low Cut to 20 Hz.";
    i.params = {
        dial ("amount", "Amount", Unit::percent, 0.0f, 100.0f, 50.0f),
        dial ("peaks", "Peaks", Unit::percent, 0.0f, 100.0f, 40.0f),
        dial ("speed", "Speed", Unit::percent, 25.0f, 400.0f, 100.0f, 0.5f),
        dial ("output", "Output", Unit::decibel, -24.0f, 12.0f, 0.0f),
        switchParam ("autoGain", "Auto Gain", true),
        dial ("scLow", "Detector Low Cut", Unit::hertz, 20.0f, 300.0f, 100.0f, 0.5f),
    };
    addBlock<SteadyVoice> (r, i);
}
} // namespace mr::vocal
