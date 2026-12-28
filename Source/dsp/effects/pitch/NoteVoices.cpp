// Clean octaves below single notes, added to the direct sound; and the list of the blocks
// that add voices. Each has a shifter of its own: Undertow and the scale pair splice in
// time, the twin shift works on spectra, the key voices on grains of two periods.
#include "BlockTools.h"

namespace mr::pitch
{
// ---------------------------------------------------------------------------------------
namespace monooctave
{
enum Param : int
{
    pOct1, pOct2, pDirect, pInstrument, pTone, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.mono-octave";
    i.name = "Undertow";
    i.category = "Pitch";
    i.reference = "BOSS GT-1000 OCTAVE (MONO) and GX-100 OCTAVE";
    i.method = Method::behavioural;
    i.note = "Follows the three published levels. The algorithm is not published, so the voices are clean copies "
             "of the string signal and imitate no analog divider.";
    i.params = {
        knob ("oct1", "-1 Octave", Unit::percent, 0.0f, 100.0f, 50.0f),
        knob ("oct2", "-2 Octaves", Unit::percent, 0.0f, 100.0f, 0.0f),
        knob ("direct", "Direct", Unit::percent, 0.0f, 100.0f, 100.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
        knob ("tone", "Voice Tone", Unit::hertz, 100.0f, 8000.0f, 8000.0f, 0.3f),
    };
    return i;
}

class Undertow : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        tracker_.reset(); one_.reset(); two_.reset(); tone_.reset();
        for (auto& g : gains_) g.snap();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            tracker_.push (mono (b, i));
            const double y = tone_.process (gains_[0].next() * one_.next (tracker_) + gains_[1].next() * two_.next (tracker_)), d = gains_[2].next();
            b.left[i]  = (float) (d * b.left[i]  + y);
            b.right[i] = (float) (d * b.right[i] + y);
        }
        showVoiceDelay (one_.baseDelay());
    }
    double tailSeconds() const noexcept override { return 0.06; }

private:
    void setUp (int) override
    {
        tracker_.prepare (fs()); one_.prepare (fs()); two_.prepare (fs()); tone_.prepare (fs(), 8000.0);
        one_.setSpeed (0.5); two_.setSpeed (0.25);
        for (auto& g : gains_) g.prepare (fs(), 5.0);
    }
    void changed (int index) noexcept override
    {
        gains_[0].set (share (pOct1)); gains_[1].set (share (pOct2)); gains_[2].set (share (pDirect));
        if (index == pInstrument) tracker_.setRange (rangeFor (whole (pInstrument)));
        if (index == pTone) tone_.set (value (pTone));
    }

    Tracker tracker_;
    MonoVoice one_, two_;
    ToneCut tone_;
    std::array<Glide, 3> gains_;
};
} // namespace monooctave

void addTwinShift (Registry&);
void addKeyVoices (Registry&);
void addScalePair (Registry&);

void addNoteVoices (Registry& r)
{
    addBlock<monooctave::Undertow> (r, monooctave::info());
    addTwinShift (r);
    addKeyVoices (r);
    addScalePair (r);
}
} // namespace mr::pitch
