// A neck without frets: notes slide into each other, the pick is soft, the string growls on
// the wood.
#include "BlockTools.h"

namespace mr::pitch
{
namespace fretless
{
enum Param : int
{
    pDepth, pAttack, pBlur, pResonance, pSens, pEffect, pDirect, pVoicing, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.fretless";
    i.name = "Smooth Neck";
    i.category = "Pitch";
    i.reference = "BOSS GT-1000 / GX-100 DEFRETTER";
    i.method = Method::behavioural;
    i.note = "Control names, ranges and roles follow the guides. What exactly the original does to the signal is "
             "not published; here notes slide into each other, the pick is soft, and the string growls on the wood.";
    i.params = {
        knob ("depth", "Depth", Unit::percent, 0.0f, 100.0f, 80.0f),
        knob ("attack", "Attack", Unit::percent, 0.0f, 100.0f, 70.0f),
        knob ("blur", "Blur", Unit::percent, -50.0f, 50.0f, 20.0f),
        knob ("resonance", "Resonance", Unit::percent, 0.0f, 100.0f, 75.0f),
        knob ("sens", "Sensitivity", Unit::percent, 0.0f, 100.0f, 60.0f),
        knob ("effect", "Effect", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("direct", "Direct", Unit::percent, 0.0f, 100.0f, 0.0f),
        pick ("voicing", "Voicing", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class SmoothNeck : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        tracker_.reset(); voice_.reset(); soft_.reset(); body_.reset(); low_.reset(); over_.reset(); throat_.reset(); wood_.snap();
        effect_.snap(); direct_.snap(); attack_.snap(); peak_.snap();
        offset_ = from_ = 0.0; time_ = 1.0; heard_ = 0.0; waiting_ = -1; strange_ = 0.0; steady_ = 0.01 * fs();
        since_ = 1.0e9; light_ = 0.0; hertz_ = 110.0; power_ = level_ = 0.0;
        voice_.setSpeed (1.0);
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            tracker_.push (x);
            follow();
            const double y = effect_.next() * sing (voice_.next (tracker_)), d = direct_.next();
            b.left[i]  = (float) (d * b.left[i]  + y);
            b.right[i] = (float) (d * b.right[i] + y);
        }
        showVoiceDelay (voice_.baseDelay());
    }
    // As in the pedal bends: undelayed direct sound, if there is any, comes first.
    int latencySamples() const noexcept override { return value (pDirect) > 0.0 ? 0 : voice_.baseDelay(); }
    double tailSeconds() const noexcept override { return 0.1; }

private:
    // Slides from note to note. When the string leaves its period, by a pick or without
    // one, the old note is repeated until the new pitch is known; then the reading
    // position moves to the new note, tuned to the old one, and lets go.
    void follow() noexcept
    {
        const double period = tracker_.period();
        const bool sounding = heard_ > 0.0 && tracker_.picks().level() > 0.002;

        // Does the wave still repeat? Error over two milliseconds against its power.
        bool left = false;
        if (tracker_.locked() && waiting_ < 0 && tracker_.clarity() > 0.93)
        {
            const float* s = tracker_.smooth().newest();
            const int whole = (int) period;
            const double part = period - whole, then = s[-whole] + part * ((double) s[-whole - 1] - s[-whole]), e = s[0] - then;
            strange_ += short_ * (e * e - strange_);
            power_ += long_ * ((double) s[0] * s[0] - power_);
            // Vibrato and bends stay below a hundredth.
            left = strange_ > 0.035 * power_ && power_ > 1.0e-7 && tracker_.age() > (int) (0.04 * fs());
        }
        else strange_ = 0.0;
        // The period of the note as it was before anything happened to it.
        if (strange_ < 0.004 * power_ && tracker_.locked()) steady_ = period;

        if (waiting_ < 0 && sounding && (tracker_.picked() || left))
        {
            waiting_ = 0;
            slurred_ = ! tracker_.picked();
            voice_.hold (slurred_ ? (int) (0.0055 * fs()) : (int) (0.002 * fs()), steady_);
            if (! slurred_) since_ = 0.0;
        }
        else if (tracker_.picked()) since_ = 0.0;

        if (waiting_ >= 0)
        {
            ++waiting_;
            // Without a pick the detector still has the old note in its window for the
            // first two periods of the new one.
            const bool settled = tracker_.fresh() && tracker_.sure() && std::abs (tracker_.hertz() / last_ - 1.0) < 0.012
                              && waiting_ > (slurred_ ? 2.0 * tracker_.period() : 0.008 * fs());
            if (tracker_.fresh()) last_ = tracker_.hertz();
            if (settled || waiting_ > (int) (0.12 * fs()))
            {
                voice_.release();
                voice_.home (tracker_, (int) (0.005 * fs()));
                waiting_ = -1; strange_ = 0.0;
                if (settled)
                {
                    from_ = std::clamp (std::log2 (heard_ / tracker_.hertz()), -1.5, 1.5);
                    if (std::abs (from_) < 0.015) from_ = 0.0;
                    time_ = from_ == 0.0 ? 1.0 : 0.0;
                    hertz_ = tracker_.hertz();
                }
                else { from_ = 0.0; time_ = 1.0; }
            }
        }
        else if (tracker_.fresh() && tracker_.sure()) hertz_ = tracker_.hertz();

        if (time_ < 1.0) time_ = std::min (1.0, time_ + step_);
        if (waiting_ < 0) { offset_ = from_ * (0.5 + 0.5 * std::cos (kPi * time_)); voice_.setSpeed (time_ >= 1.0 ? 1.0 : std::exp2 (offset_)); }
        if (waiting_ < 0 && hertz_ > 0.0 && tracker_.locked()) heard_ = hertz_ * std::exp2 (time_ >= 1.0 ? 0.0 : offset_);
    }

    // The string lies down on the wood instead of on a wire: while it still swings wide it is
    // laid flat on one side, a moment after the pick and only for a moment. That is the growl
    // which a neck with frets does not have.
    double growl (double y) noexcept
    {
        const double wide = low_.low (y), size = std::sqrt (2.0 * level_), unit = 1.0 / std::max (size, 1.0e-4);
        const double when = since_ < 1.0e8 ? std::exp (-since_ / (0.35 * fs())) * (1.0 - std::exp (-since_ / (0.03 * fs()))) : 0.0;
        const double loud = size * size / (size * size + 4.0e-4), lies = over_.process (wide * unit, [] (double v) noexcept { const double c = std::clamp (v - 0.15, 0.0, 1.3); return c * c; });
        return y + 1.5 * wood_.next() * when * loud * size * throat_.process (lies).band;
    }
    // The sound: a soft start and a resonant low-pass that opens and closes with the note.
    double sing (double y) noexcept
    {
        const double a = attack_.next(), early = std::exp (-since_ / (0.016 * fs())), dull = std::exp (-since_ / (0.040 * fs()));
        since_ += 1.0;
        level_ += long_ * (y * y - level_);
        const double db = dsp::gainToDb (std::sqrt (2.0 * level_));
        const double goal = std::clamp ((db + 34.0 + 0.36 * value (pSens)) / 42.0, 0.0, 1.0);
        light_ += (goal > light_ ? rise_ : close_) * (goal - light_);
        const double q = 0.7071 + 2.6 * peak_.next();
        body_.set (fs(), std::clamp (hertz_ * (1.6 + 13.0 * light_ * light_), 60.0, 14000.0), q);
        soft_.set (fs(), 16000.0 * std::pow (0.03, a * dull), 0.7071);
        y = soft_.process (body_.process (growl (y)).low).low;
        return y * (1.0 - 0.75 * a * early) * 1.12;
    }

    void setUp (int) override
    {
        tracker_.prepare (fs()); voice_.prepare (fs());
        short_ = 1.0 - std::exp (-1.0 / (0.0015 * fs())); long_ = 1.0 - std::exp (-1.0 / (0.012 * fs())); close_ = 1.0 - std::exp (-1.0 / (0.2 * fs()));
        low_.set (fs(), 420.0); throat_.set (fs(), 750.0, 0.9); over_.setFactor (2);
        for (auto* g : { &effect_, &direct_, &attack_, &peak_, &wood_ }) g->prepare (fs(), 6.0);
    }
    void changed (int) noexcept override
    {
        const bool bass = whole (pVoicing) == 1;
        tracker_.setRange (bass ? NoteRange::bass() : NoteRange::guitar());
        effect_.set (share (pEffect)); direct_.set (share (pDirect)); attack_.set (share (pAttack)); wood_.set (share (pDepth));
        peak_.set (bass ? 0.35 : share (pResonance));
        // 5 to 150 ms between 10 and 90 % of the way; a cosine spends 0.59 of its time there.
        const double slide = 5.0 * std::pow (30.0, (value (pBlur) + 50.0) / 100.0) / 0.5903;
        step_ = 1000.0 / (slide * fs());
        const double opening = 5.0 * std::pow (24.0, bass ? 0.6 : 1.0 - share (pDepth));                   // faster with more Depth
        rise_ = 1.0 - std::exp (-1000.0 / (opening * fs()));
    }

    Tracker tracker_;
    MonoVoice voice_;
    dsp::Svf soft_, body_, throat_;
    dsp::OnePole low_;
    dsp::Oversampler over_;
    Glide effect_, direct_, attack_, peak_, wood_;
    double offset_ = 0.0, from_ = 0.0, time_ = 1.0, step_ = 0.001, heard_ = 0.0, last_ = 0.0, strange_ = 0.0, power_ = 0.0, level_ = 0.0;
    double since_ = 1.0e9, light_ = 0.0, hertz_ = 110.0, short_ = 0.0, long_ = 0.0, close_ = 0.0, rise_ = 0.0, steady_ = 480.0;
    int waiting_ = -1;
    bool slurred_ = false;
};
} // namespace fretless

void addSmoothNeck (Registry& r) { addBlock<fretless::SmoothNeck> (r, fretless::info()); }
} // namespace mr::pitch
