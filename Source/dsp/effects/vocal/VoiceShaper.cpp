// Equaliser with its bands where a voice needs them. The air band is a wide rise of
// the first order whose corner may lie above what can be heard.
#include "ToneBands.h"

namespace mr::vocal
{
namespace
{
class VoiceShaper : public ParamBlock
{
public:
    enum Param { lowCut, body, mud, presence, air, airFreq, bodyFreq, mudFreq, presenceFreq, output };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        cut_.prepare (fs);
        for (auto& b : bands_) b.prepare (fs);
        output_.prepare (fs, 12.0);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        cut_.reset(); output_.snap(); twin_.reset(); clock_ = 0;
        for (auto& b : bands_) b.reset();
    }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { cut_.part(); for (auto& band : bands_) band.part(); });
        float* const io[2] { b.left, b.right };
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (clock_ == 0) for (auto& band : bands_) band.control();
            clock_ = (clock_ + 1) % kControlStep;
            cut_.tick(); for (auto& band : bands_) band.tick();
            const double g = output_.next();
            for (int s = 0; s < sides; ++s)
            {
                double x = cut_.process (s, io[s][i]);
                for (auto& band : bands_) x = band.process (s, x);
                io[s][i] = (float) (g * x);
            }
            if (sides == 1) io[1][i] = io[0][i];
        }
    }

    double tailSeconds() const noexcept override { return 0.1; }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case lowCut:       cut_.set (value (lowCut), ! atMin (lowCut)); break;
            case body:         bands_[0].setGain (value (body)); break;
            case mud:          bands_[1].setGain (value (mud)); break;
            case presence:     bands_[2].setGain (value (presence)); break;
            case air:          bands_[3].setGain (value (air)); break;
            case airFreq:      bands_[3].setPitch (value (airFreq)); break;
            case bodyFreq:     bands_[0].setPitch (value (bodyFreq)); break;
            case mudFreq:      bands_[1].setPitch (value (mudFreq)); break;
            case presenceFreq: bands_[2].setPitch (value (presenceFreq)); break;
            default:           output_.set (dsp::dbToGain (value (output)));
        }
    }

private:
    LowCut<2> cut_;
    std::array<ToneBand, 4> bands_ { bodyBand(), mudBand(), presenceBand(), airBand() };
    Ease output_;
    Twin twin_;
    int clock_ = 0;
};
} // namespace

void addVoiceShaper (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.voice-eq";
    i.name = "Voice Shaper";
    i.method = Method::utility;
    i.note = "Starts with what most voices ask for: rumble and mud taken away, body, presence and air added. A band at 0 dB changes nothing. Air stays within 0.5 dB of its analogue curve up to 20 kHz.";
    i.params = {
        dial ("lowCut", "Low Cut", Unit::hertz, 20.0f, 400.0f, 90.0f, 0.5f),
        dial ("body", "Body", Unit::decibel, -12.0f, 12.0f, 2.0f),
        dial ("mud", "Mud", Unit::decibel, -12.0f, 6.0f, -4.0f),
        dial ("presence", "Presence", Unit::decibel, -12.0f, 12.0f, 3.5f),
        dial ("air", "Air", Unit::decibel, -12.0f, 12.0f, 5.0f),
        dial ("airFreq", "Air Frequency", Unit::hertz, 6000.0f, 40000.0f, 12000.0f, 0.5f),
        dial ("bodyFreq", "Body Frequency", Unit::hertz, 60.0f, 400.0f, 160.0f, 0.6f),
        dial ("mudFreq", "Mud Frequency", Unit::hertz, 200.0f, 1000.0f, 350.0f, 0.6f),
        dial ("presenceFreq", "Presence Frequency", Unit::hertz, 1500.0f, 8000.0f, 3500.0f, 0.6f),
        dial ("output", "Output", Unit::decibel, -24.0f, 12.0f, 0.0f),
    };
    addBlock<VoiceShaper> (r, i);
}
} // namespace mr::vocal
