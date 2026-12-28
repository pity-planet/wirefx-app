// True Note: brings every sung or played note to the nearest one of a scale and
// leaves the vibrato, the glides and the formants to the singer.
#include "VoiceBlocks.h"
#include "VoiceInsert.h"

namespace mr::vocal
{
namespace
{
constexpr int kScales[] { chromatic, major, minor, harmonicMinor, melodicMinor, dorian, phrygian, lydian, mixolydian, majorPentatonic, minorPentatonic, blues };

class Tune final : public ParamBlock
{
public:
    enum Param { key, scale, speed, amount, vibrato, range, formant, reference };
    using ParamBlock::ParamBlock;

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        voice_.prepare (fs_);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        voice_.reset(); twin_.reset();
        steady_ = shift_ = 0.0;
        for (auto& r : shown_) r.show (0.0);
    }
    int latencySamples() const noexcept override { return voiceDelay (fs_, choice (range)); }
    double tailSeconds() const noexcept override { return latencySamples() / fs_ + 0.05; }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { voice_.part(); });
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x[2] { b.left[i], b.right[i] };
            if (voice_.listen (x)) follow (voice_.in.notes.latest());
            double y[2];
            voice_.speak (y, sides, [this] (double, double) { return GrainVoice::Shape { ratioOfCents (shift_), formant_, 1.0 }; });
            b.left[i] = (float) y[0]; b.right[i] = (float) y[1];
        }
    }

    int numReadouts() const noexcept override { return 3; }
    const char* readoutName (int i) const noexcept override
    {
        static constexpr const char* names[] { "Sung note, semitones", "Target note, semitones", "Correction, cents" };
        return names[std::clamp (i, 0, 2)];
    }
    float readout (int i) const noexcept override { return shown_[(size_t) std::clamp (i, 0, 2)].read(); }

private:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case range:   voice_.in.setRange (choice (range)); setScale(); setSpeed(); break;
            case speed:   setSpeed(); break;
            case formant: formant_ = std::exp2 (value (formant) / 12.0); break;
            case key: case scale: case reference: setScale(); break;
            default: break;
        }
    }
    void setScale() noexcept { voice_.in.notes.setScale (scaleOf (kScales[choice (scale)]), choice (key), value (reference)); }
    void setSpeed() noexcept { step_ = value (speed) > 0.0 ? onePole (value (speed), fs_ / voice_.in.tracker.hop()) : 1.0; }

    // The slow part of the pitch goes to the note, the vibrato on top is scaled by itself.
    void follow (const NoteInfo& n) noexcept
    {
        if (n.note)
        {
            if (n.afterPause) steady_ = 0.0;
            steady_ += step_ * (0.01 * value (amount) * (n.target - n.slow) - steady_);
            shift_ = steady_ + (0.01 * value (vibrato) - 1.0) * (n.pitch - n.slow);
        }
        shown_[0].show (n.note ? 0.01 * n.slow : 0.0);
        shown_[1].show (n.note ? 0.01 * n.target : 0.0);
        shown_[2].show (n.note ? shift_ : 0.0);
    }

    double fs_ = 48000.0, step_ = 1.0, steady_ = 0.0, shift_ = 0.0, formant_ = 1.0;
    InsertVoice voice_;
    Twin twin_;
    std::array<Readout, 3> shown_;
};
} // namespace

void addTune (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.tune";
    i.name = "True Note";
    i.method = Method::utility;
    i.note = "One voice or one string at a time; chords pass unchanged. The delay follows from the lowest note of Range.";
    std::vector<std::string> names;
    for (int s : kScales) names.push_back (scaleOf (s).name);
    i.params = {
        keyParam ("key", "Key", 0),
        choiceParam ("scale", "Scale", names, 0),
        dial ("speed", "Speed", Unit::milliseconds, 0.0f, 400.0f, 40.0f, 0.5f),
        dial ("amount", "Amount", Unit::percent, 0.0f, 100.0f, 100.0f),
        dial ("vibrato", "Vibrato", Unit::percent, 0.0f, 200.0f, 100.0f),
        rangeParam(),
        dial ("formant", "Formant", Unit::semitones, -7.0f, 7.0f, 0.0f),
        dial ("reference", "Reference (A4)", Unit::hertz, 415.0f, 466.0f, 440.0f),
    };
    addBlock<Tune> (r, i);
}
} // namespace mr::vocal
