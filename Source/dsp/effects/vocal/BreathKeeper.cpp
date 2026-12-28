// Downward expander for the pauses of a singer. It knows a breath from a soft
// syllable by its spectrum and by the level of the voice before it.
#include "VocalDsp.h"

namespace mr::vocal
{
namespace
{
class BreathKeeper : public ParamBlock
{
public:
    enum Param { threshold, range, breath, ratio, release, hold, attack };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        for (auto& e : ears_)
        {
            e.rumble.highpass (fs, 80.0, kButterworth);
            e.body[0].highpass (fs, 100.0, kButterworth); e.body[1].lowpass (fs, 700.0, kButterworth);
            e.air[0].highpass (fs, 1000.0, kButterworth); e.air[1].lowpass (fs, 4000.0, kButterworth);
            e.edge.highpass (fs, 5000.0, kButterworth);
        }
        fast_ = onePole (3.0, fs); slow_ = onePole (10.0, fs);
        sink_ = std::pow (10.0, -0.3 / fs);                  // the voice level falls 3 dB per second
        come_ = onePole (15.0, fs); go_ = onePole (4.0, fs);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        for (auto& e : ears_) e.reset();
        twin_.reset();
        level_ = voice_ = 0.0; band_ = {};
        reduction_ = weight_ = 0.0; held_ = 0;
        shownReduction_.show (0.0); shownBreath_.show (0.0);
    }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { ears_[1] = ears_[0]; });
        float* const io[2] { b.left, b.right };
        double total = 0.0;
        for (int i = 0; i < b.numSamples; ++i)
        {
            listen (io, i, sides);
            total = reduction_ + weight_ * value (breath);
            const double g = total > 0.0 ? gainOf (-total) : 1.0;
            for (int s = 0; s < sides; ++s) io[s][i] = (float) (g * io[s][i]);
            if (sides == 1) io[1][i] = io[0][i];
        }
        shownReduction_.show (total); shownBreath_.show (weight_);
    }

    int numReadouts() const noexcept override                 { return 2; }
    const char* readoutName (int i) const noexcept override   { return i == 0 ? "Reduction, dB" : "Breath"; }
    float readout (int i) const noexcept override             { return i == 0 ? shownReduction_.read() : shownBreath_.read(); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case release: close_ = onePole (value (release), fs_); break;
            case attack:  open_ = onePole (value (attack), fs_); break;
            case hold:    wait_ = (int) std::lround (0.001 * value (hold) * fs_); held_ = std::min (held_, wait_); break;
            default:      break;                              // read where they are used
        }
    }

private:
    void listen (float* const* io, int i, int sides) noexcept
    {
        double p = 0.0, a = 0.0, m = 0.0, c = 0.0;
        for (int s = 0; s < sides; ++s)
        {
            Ear& e = ears_[(size_t) s];
            const double x = io[s][i], v = e.rumble.process (x), low = e.body[1].process (e.body[0].process (x));
            const double mid = e.air[1].process (e.air[0].process (x)), high = e.edge.process (x);
            p += v * v; a += low * low; m += mid * mid; c += high * high;
        }
        const double share = 1.0 / sides;
        level_ += fast_ * (share * p - level_);
        band_[0] += slow_ * (share * a - band_[0]);
        band_[1] += slow_ * (share * m - band_[1]);
        band_[2] += slow_ * (share * c - band_[2]);
        voice_ = std::max (level_, voice_ * sink_);

        // The breath rule in powers: 6 dB, -2 dB and -12 dB. No logarithm is needed.
        const double level = levelOf (level_);
        const bool isBreath = level > value (threshold) && level_ + 1.0e-12 < 0.063095734448 * (voice_ + 1.0e-12)
                              && band_[1] + 1.0e-14 > 3.98107170553 * (band_[0] + 1.0e-14)
                              && band_[2] + 1.0e-14 < 0.63095734448 * (band_[1] + 1.0e-14);
        if (isBreath) weight_ += come_ * (1.0 - weight_);
        else if (weight_ > 0.0) { weight_ -= go_ * weight_; if (weight_ < 1.0e-6) weight_ = 0.0; }

        const double wanted = std::min (value (range), expand (value (threshold) - level, value (ratio), gate::knee));
        if (wanted <= reduction_)
        {
            reduction_ += open_ * (wanted - reduction_);
            if (reduction_ < 1.0e-6) reduction_ = 0.0;
            held_ = wait_;
        }
        else if (held_ > 0) --held_;
        else reduction_ += close_ * (wanted - reduction_);
    }

    struct Ear
    {
        dsp::Biquad rumble, body[2], air[2], edge;
        void reset() noexcept { for (dsp::Biquad* f : { &rumble, &body[0], &body[1], &air[0], &air[1], &edge }) f->reset(); }
    };
    double fs_ = 48000.0;
    std::array<Ear, 2> ears_;
    Twin twin_;
    double fast_ = 1.0, slow_ = 1.0, sink_ = 1.0, come_ = 1.0, go_ = 1.0, open_ = 1.0, close_ = 1.0;
    double level_ = 0.0, voice_ = 0.0;                        // mean squares: now, and the loudest falling slowly
    std::array<double, 3> band_ {};                           // 100 to 700 Hz, 1 to 4 kHz, above 5 kHz
    double reduction_ = 0.0, weight_ = 0.0;                   // dB, 0..1
    int wait_ = 0, held_ = 0;
    Readout shownReduction_, shownBreath_;
};
} // namespace

void addBreathKeeper (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.breath-gate";
    i.name = "Breath Keeper";
    i.method = Method::utility;
    i.note = "A breath louder than 12 dB below the voice is left alone. The breath rule was set with synthetic breath noise, not with recordings.";
    i.params = {
        dial ("threshold", "Threshold", Unit::decibel, -80.0f, -20.0f, -52.0f),
        dial ("range", "Range", Unit::decibel, 0.0f, 60.0f, 20.0f),
        dial ("breath", "Breath", Unit::decibel, 0.0f, 24.0f, 12.0f),
        dial ("ratio", "Ratio", Unit::ratio, 1.5f, 10.0f, 3.0f, 0.6f),
        dial ("release", "Release", Unit::milliseconds, 10.0f, 1000.0f, 120.0f, 0.4f),
        dial ("hold", "Hold", Unit::milliseconds, 0.0f, 500.0f, 40.0f, 0.5f),
        dial ("attack", "Attack", Unit::milliseconds, 0.1f, 20.0f, 1.0f, 0.4f),
    };
    addBlock<BreathKeeper> (r, i);
}
} // namespace mr::vocal
