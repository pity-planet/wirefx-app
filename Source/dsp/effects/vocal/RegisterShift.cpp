// Register Shift: pitch and body size of one voice on two separate knobs.
#include "VoiceBlocks.h"
#include "VoiceInsert.h"

namespace mr::vocal
{
namespace
{
class RegisterShift final : public ParamBlock
{
public:
    enum Param { pitch, formant, fine, link, range, level };
    using ParamBlock::ParamBlock;

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        voice_.prepare (fs_);
        level_.prepare (fs_, 15.0);
        updateAll();
        reset();
    }
    void reset() noexcept override { voice_.reset(); twin_.reset(); level_.snap(); note_.show (0.0); }
    int latencySamples() const noexcept override { return voiceDelay (fs_, choice (range)); }
    double tailSeconds() const noexcept override { return latencySamples() / fs_ + 0.05; }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { voice_.part(); });
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x[2] { b.left[i], b.right[i] };
            if (voice_.listen (x)) { const auto& n = voice_.in.notes.latest(); note_.show (n.note ? 0.01 * n.slow : 0.0); }
            double y[2];
            voice_.speak (y, sides, [this] (double, double) { return shape_; });
            const double g = level_.next();
            b.left[i] = (float) (g * y[0]); b.right[i] = (float) (g * y[1]);
        }
    }

    int numReadouts() const noexcept override             { return 1; }
    const char* readoutName (int) const noexcept override { return "Note found, semitones"; }
    float readout (int) const noexcept override           { return note_.read(); }

private:
    void update (int index) noexcept override
    {
        if (index == range) voice_.in.setRange (choice (range));
        else if (index == level) level_.set (gainOf (value (level)));
        else
        {
            const double shift = value (pitch) + 0.01 * value (fine);
            const double body = isOn (link) ? std::clamp (value (formant) + shift, -7.0, 7.0) : value (formant);
            shape_.ratio = std::exp2 (shift / 12.0);
            shape_.formant = std::exp2 (body / 12.0);
            shape_.plain = isOn (link) ? shape_.formant : 1.0; // consonants change their colour like a tape
        }
    }

    double fs_ = 48000.0;
    InsertVoice voice_;
    Twin twin_;
    GrainVoice::Shape shape_;
    Ease level_;
    Readout note_;
};
} // namespace

void addRegisterShift (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.register";
    i.name = "Register Shift";
    i.method = Method::utility;
    i.note = "One voice or one string at a time; chords pass unshifted. The delay follows from the lowest note of Range.";
    i.params = {
        dial ("pitch", "Pitch", Unit::semitones, -12.0f, 12.0f, 0.0f),
        dial ("formant", "Formant", Unit::semitones, -7.0f, 7.0f, -3.0f),
        dial ("fine", "Fine", Unit::cents, -100.0f, 100.0f, 0.0f),
        switchParam ("link", "Link", false),
        rangeParam(),
        dial ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
    };
    addBlock<RegisterShift> (r, i);
}
} // namespace mr::vocal
