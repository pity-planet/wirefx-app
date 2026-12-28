// Bends for single notes: the treadle with its list of settings, the treadle between
// two free pitches, and the momentary dive.
#include "BlockTools.h"

namespace mr::pitch
{
// ---------------------------------------------------------------------------------------
namespace treadle
{
enum Param : int
{
    pPosition, pMode, pHeel, pToe, pMix, pLevel, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.treadle";
    i.name = "Treadle Pitch";
    i.category = "Pitch";
    i.reference = "DigiTech Whammy (5th generation, Classic mode)";
    i.method = Method::behavioural;
    i.note = "All 21 settings and their intervals follow the manual, which also gives 44.1 kHz sampling and 20 Hz "
             "to 20 kHz. Shallow and Deep lie 4 and 30 cents flat, the two ends the manual of the generation before "
             "gives. The pedal law is ours. The 1989 original has other settings and is not copied.";
    i.params = {
        knob ("position", "Pedal", Unit::percent, 0.0f, 100.0f, 0.0f),
        pick ("mode", "Setting", { "Bend +2 oct", "Bend +1 oct", "Bend +5th", "Bend +4th", "Bend -2nd", "Bend -4th", "Bend -5th", "Bend -1 oct", "Bend -2 oct", "Dive -3 oct", "Harmony -1 oct to +1 oct", "Harmony -5th to -4th", "Harmony -4th to -3rd", "Harmony +5th to +7th", "Harmony +5th to +6th", "Harmony +4th to +5th", "Harmony +3rd to +4th", "Harmony +min 3rd to +3rd", "Harmony +2nd to +3rd", "Detune shallow", "Detune deep", "Custom" }, 1),
        knob ("heel", "Heel Pitch", Unit::semitones, -36.0f, 24.0f, 0.0f),
        knob ("toe", "Toe Pitch", Unit::semitones, -36.0f, 24.0f, 12.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
    };
    return i;
}

struct Setting { int heel, toe; bool dry; };
// In the order of the parameter's choices.
constexpr Setting kSettings[19] {
    { 0, 24, false }, { 0, 12, false }, { 0, 7, false }, { 0, 5, false }, { 0, -2, false }, { 0, -5, false }, { 0, -7, false },
    { 0, -12, false }, { 0, -24, false }, { 0, -36, false },
    { -12, 12, true }, { -7, -5, true }, { -5, -3, true }, { 7, 10, true }, { 7, 9, true }, { 5, 7, true }, { 4, 5, true }, { 3, 4, true }, { 2, 4, true },
};
constexpr int kShallow = 19, kDeep = 20;
// The data sheet of the generation before: "Detune -4 to -30 cents".
constexpr double kShallowCents = -4.0, kDeepCents = -30.0;

class TreadlePitch : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        tracker_.reset(); voice_.reset(); dryLine_.reset();
        pitch_.snap(); wet_.snap(); dry_.snap(); level_.snap();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            tracker_.push (x);
            dryLine_.push (x);
            const double p = pitch_.next();
            if (p != last_) { last_ = p; voice_.setSpeed (ratioOf (p)); }
            const double y = level_.next() * (wet_.next() * voice_.next (tracker_) + dry_.next() * dryLine_.tap (voice_.baseDelay()));
            b.left[i] = b.right[i] = (float) y;
        }
        showVoiceDelay (voice_.baseDelay());
    }
    int latencySamples() const noexcept override { return voice_.baseDelay(); }
    double tailSeconds() const noexcept override { return 0.06; }

private:
    void setUp (int) override
    {
        tracker_.prepare (fs()); tracker_.setRange (NoteRange::full()); voice_.prepare (fs());
        dryLine_.prepare (voice_.baseDelay() + 8);
        pitch_.prepare (fs(), 2.0);
        for (auto* g : { &wet_, &dry_, &level_ }) g->prepare (fs(), 5.0);
    }
    void changed (int) noexcept override
    {
        const int mode = whole (pMode);
        const double p = share (pPosition);
        level_.set (gain (pLevel));
        if (mode < 19)
        {
            const Setting& s = kSettings[mode];
            pitch_.set (dsp::lerp (s.heel, s.toe, p));
            wet_.set (s.dry ? 0.7071 : 1.0); dry_.set (s.dry ? 0.7071 : 0.0);
        }
        else if (mode == kShallow || mode == kDeep)
        {
            pitch_.set (0.01 * (mode == kShallow ? kShallowCents : kDeepCents));
            const double g = 1.0 / std::sqrt (1.0 + p * p);         // the pedal adds the second voice
            wet_.set (p * g); dry_.set (g);
        }
        else
        {
            pitch_.set (dsp::lerp (whole (pHeel), whole (pToe), p));
            wet_.set (share (pMix)); dry_.set (1.0 - share (pMix));
        }
    }

    Tracker tracker_;
    MonoVoice voice_;
    dsp::DelayLine dryLine_;
    Glide pitch_, wet_, dry_, level_;
    double last_ = 0.0;
};
} // namespace treadle

// ---------------------------------------------------------------------------------------
namespace heeltoe
{
enum Param : int
{
    pPosition, pPitchMin, pPitchMax, pEffect, pDirect, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.heel-toe";
    i.name = "Heel to Toe";
    i.category = "Pitch";
    i.reference = "BOSS GT-1000 / GX-100 PEDAL BEND";
    i.method = Method::behavioural;
    i.note = "Controls and ranges follow the parameter guides; the GT guide wants single notes. Pedal law is ours.";
    i.params = {
        knob ("position", "Pedal", Unit::percent, 0.0f, 100.0f, 0.0f),
        knob ("pitchMin", "Heel Pitch", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("pitchMax", "Toe Pitch", Unit::semitones, -24.0f, 24.0f, 12.0f),
        knob ("effect", "Effect", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("direct", "Direct", Unit::percent, 0.0f, 100.0f, 0.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class HeelToe : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override { tracker_.reset(); voice_.reset(); pitch_.snap(); effect_.snap(); direct_.snap(); }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            tracker_.push (mono (b, i));
            const double p = pitch_.next();
            if (p != last_) { last_ = p; voice_.setSpeed (ratioOf (p)); }
            const double y = effect_.next() * voice_.next (tracker_), d = direct_.next();
            b.left[i]  = (float) (d * b.left[i]  + y);
            b.right[i] = (float) (d * b.right[i] + y);
        }
        showVoiceDelay (voice_.baseDelay());
    }
    // With the direct sound up, that is the path the player hears first, and it is not delayed.
    int latencySamples() const noexcept override { return value (pDirect) > 0.0 ? 0 : voice_.baseDelay(); }
    double tailSeconds() const noexcept override { return 0.06; }

private:
    void setUp (int) override
    {
        tracker_.prepare (fs()); voice_.prepare (fs());
        pitch_.prepare (fs(), 2.0); effect_.prepare (fs(), 5.0); direct_.prepare (fs(), 5.0);
    }
    void changed (int index) noexcept override
    {
        if (index == pInstrument) tracker_.setRange (rangeFor (whole (pInstrument)));
        pitch_.set (dsp::lerp (whole (pPitchMin), whole (pPitchMax), share (pPosition)));
        effect_.set (share (pEffect)); direct_.set (share (pDirect));
    }

    Tracker tracker_;
    MonoVoice voice_;
    Glide pitch_, effect_, direct_;
    double last_ = 0.0;
};
} // namespace heeltoe

// ---------------------------------------------------------------------------------------
namespace plunge
{
enum Param : int
{
    pTrigger, pPitch, pRise, pFall, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.plunge";
    i.name = "Plunge and Soar";
    i.category = "Pitch";
    i.reference = "BOSS GT-1000 / GX-100 S-BEND";
    i.method = Method::behavioural;
    i.note = "Targets and controls follow the parameter guides. Times are real units because the original scale is "
             "unitless; glide shape is ours.";
    i.params = {
        toggle ("trigger", "Trigger", false),
        pick ("pitch", "Target", { "-3 oct", "-2 oct", "-1 oct", "+1 oct", "+2 oct", "+3 oct", "+4 oct" }, 2),
        knob ("rise", "Rise Time", Unit::milliseconds, 10.0f, 5000.0f, 300.0f, 0.3f, true),
        knob ("fall", "Fall Time", Unit::milliseconds, 10.0f, 5000.0f, 300.0f, 0.3f, true),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class PlungeSoar : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        tracker_.reset(); voice_.reset();
        now_ = from_ = to_ = isOn (pTrigger) ? target() : 0.0; time_ = 1.0;
        voice_.setSpeed (ratioOf (now_));
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            tracker_.push (mono (b, i));
            if (time_ < 1.0)
            {
                time_ = std::min (1.0, time_ + step_);
                now_ = time_ >= 1.0 ? to_ : dsp::lerp (from_, to_, 0.5 - 0.5 * std::cos (kPi * time_));
                voice_.setSpeed (ratioOf (now_));
            }
            b.left[i] = b.right[i] = (float) voice_.next (tracker_);
        }
        showVoiceDelay (voice_.baseDelay());
    }
    int latencySamples() const noexcept override { return voice_.baseDelay(); }
    double tailSeconds() const noexcept override { return 0.06; }

private:
    double target() const noexcept { constexpr int octaves[7] { -3, -2, -1, 1, 2, 3, 4 }; return 12.0 * octaves[whole (pPitch)]; }
    void go (double goal, double ms) noexcept { from_ = now_; to_ = goal; time_ = 0.0; step_ = 1.0 / std::max (1.0, 0.001 * ms * fs()); }
    void setUp (int) override { tracker_.prepare (fs()); voice_.prepare (fs()); }
    void changed (int index) noexcept override
    {
        if (index == pInstrument) tracker_.setRange (rangeFor (whole (pInstrument)));
        if (index == pTrigger) go (isOn (pTrigger) ? target() : 0.0, value (isOn (pTrigger) ? pRise : pFall));
        if (index == pPitch && isOn (pTrigger)) go (target(), value (pRise));
    }

    Tracker tracker_;
    MonoVoice voice_;
    double now_ = 0.0, from_ = 0.0, to_ = 0.0, time_ = 1.0, step_ = 1.0;
};
} // namespace plunge

void addNoteBends (Registry& r)
{
    addBlock<treadle::TreadlePitch> (r, treadle::info());
    addBlock<heeltoe::HeelToe> (r, heeltoe::info());
    addBlock<plunge::PlungeSoar> (r, plunge::info());
}
} // namespace mr::pitch
