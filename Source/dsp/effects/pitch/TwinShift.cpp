// Two free intervals beside the direct sound, for chords as well: the spectrum is taken apart
// and every partial moved on its own, unless a mode for single notes is asked for.
#include "BlockTools.h"

namespace mr::pitch
{
namespace twinshift
{
enum Param : int
{
    pPitch1, pLevel1, pDirect, pPitch2, pLevel2, pVoices, pFine1, pMode1, pDelay1, pFeedback, pFine2, pMode2,
    pDelay2, pTone, pPan1, pPan2, pDirectPan, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.twin-shift";
    i.name = "Twin Shift";
    i.category = "Pitch";
    i.reference = "BOSS GT-1000 / GX-100 PITCH SHIFTER";
    i.method = Method::behavioural;
    i.note = "Controls, ranges and the order of the modes follow the parameter guides. The shifter itself is our "
             "own; neither algorithm nor latency of the original is published.";
    i.params = {
        knob ("pitch1", "Pitch 1", Unit::semitones, -24.0f, 24.0f, 12.0f),
        knob ("level1", "Level 1", Unit::percent, 0.0f, 100.0f, 80.0f),
        knob ("direct", "Direct", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("pitch2", "Pitch 2", Unit::semitones, -24.0f, 24.0f, 7.0f),
        knob ("level2", "Level 2", Unit::percent, 0.0f, 100.0f, 100.0f),
        pick ("voices", "Voices", { "1 Voice", "2 Mono", "2 Stereo" }, 2),
        knob ("fine1", "Fine 1", Unit::cents, -50.0f, 50.0f, 0.0f),
        pick ("mode1", "Mode 1", { "Fast", "Medium", "Slow", "Mono" }, 1),
        knob ("delay1", "Pre-delay 1", Unit::milliseconds, 0.0f, 300.0f, 0.0f, 1.0f, true),
        knob ("feedback", "Feedback", Unit::percent, 0.0f, 100.0f, 0.0f),
        knob ("fine2", "Fine 2", Unit::cents, -50.0f, 50.0f, 0.0f),
        pick ("mode2", "Mode 2", { "Fast", "Medium", "Slow", "Mono" }, 1),
        knob ("delay2", "Pre-delay 2", Unit::milliseconds, 0.0f, 300.0f, 0.0f, 1.0f, true),
        knob ("tone", "Voice Tone", Unit::hertz, 200.0f, 16000.0f, 16000.0f, 0.3f),
        knob ("pan1", "Pan 1", Unit::percent, -100.0f, 100.0f, 0.0f),
        knob ("pan2", "Pan 2", Unit::percent, -100.0f, 100.0f, 0.0f),
        knob ("directPan", "Direct Pan", Unit::percent, -100.0f, 100.0f, 0.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class TwinShift : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        for (auto& v : voices_)
        {
            v.pitch.snap(); v.level.snap(); v.on.snap();
            v.mode = v.wanted; v.swap = v.feed = 1.0;
            v.chord.setTracking ((PolyShifter::Tracking) std::min (v.mode, 2));
            clear (v); v.tone.reset();
        }
        feedback_.snap(); direct_.snap(); directLeft_.snap(); directRight_.snap();
        for (auto& p : pans_) p.snap();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            double y[2] {};
            for (int k = 0; k < 2; ++k)
            {
                Voice& v = voices_[(size_t) k];
                const double on = v.on.next(), p = v.pitch.next();
                if (on <= 0.0) { v.idle = true; continue; }
                // A voice that comes back, or an engine that takes over, starts with nothing:
                // its string fades in, so there is neither old sound nor an edge.
                if (v.idle) { v.idle = false; v.mode = v.wanted; v.swap = 1.0; start (v); }
                if (v.mode != v.wanted)
                {
                    if ((v.mode == 3) == (v.wanted == 3)) { v.mode = v.wanted; v.chord.setTracking ((PolyShifter::Tracking) v.mode); }
                    else
                    {
                        v.swap -= swapStep_;
                        if (v.swap <= 0.0) { v.mode = v.wanted; v.swap = 1.0; startEngine (v); }
                    }
                }
                v.feed = std::min (1.0, v.feed + swapStep_);
                if (p != v.last) { v.last = p; const double r = ratioOf (p); v.note.setSpeed (r); v.chord.setSpeed (r); }
                const double in = v.feed * (k == 0 ? x + feedback_.next() * v.back : x);
                double s;
                if (v.mode == 3) { v.tracker.push (in); s = v.note.next (v.tracker); }
                else { double l = in, r = in; v.chord.process (l, r, false); s = l; }
                s = v.delay.process (s * v.swap);
                v.back = s;
                y[k] = on * v.level.next() * v.tone.process (s);
            }
            const double d = direct_.next();
            const double l = y[0] * pans_[0].next() + y[1] * pans_[2].next(), r = y[0] * pans_[1].next() + y[1] * pans_[3].next();
            b.left[i]  = (float) (d * directLeft_.next()  * b.left[i]  + l);
            b.right[i] = (float) (d * directRight_.next() * b.right[i] + r);
        }
        showVoiceDelay (latencyOf (voices_[0]));
    }
    double tailSeconds() const noexcept override
    {
        const double once = 0.05 + 0.001 * std::max (value (pDelay1), value (pDelay2)), loop = 0.95 * share (pFeedback);
        return once * (loop > 0.01 ? 1.0 + 6.91 / -std::log (loop) : 1.0);
    }

private:
    struct Voice
    {
        Tracker tracker;
        MonoVoice note;
        PolyShifter chord;
        FadeDelay delay;
        ToneCut tone;
        Glide pitch, level, on;
        double last = 0.0, back = 0.0, swap = 1.0, feed = 1.0;
        int mode = 1, wanted = 1;
        bool idle = false;
    };
    static int latencyOf (const Voice& v) noexcept { return v.mode == 3 ? v.note.baseDelay() : v.chord.latency(); }
    static void clear (Voice& v) noexcept
    {
        v.chord.setSpeed (ratioOf (v.pitch.value())); v.note.setSpeed (ratioOf (v.pitch.value())); v.last = v.pitch.value();
        v.tracker.reset(); v.note.reset(); v.chord.reset(); v.delay.reset(); v.back = 0.0;
    }
    static void startEngine (Voice& v) noexcept
    {
        if (v.mode == 3) { v.tracker.reset(); v.note.reset(); } else { v.chord.setTracking ((PolyShifter::Tracking) v.mode); v.chord.reset(); }
        v.feed = 0.0;
    }
    static void start (Voice& v) noexcept { v.delay.reset(); v.tone.reset(); v.back = 0.0; startEngine (v); }

    void setUp (int) override
    {
        for (auto& v : voices_)
        {
            v.tracker.prepare (fs()); v.note.prepare (fs()); v.chord.prepare (fs(), false); v.delay.prepare (fs(), 300.0); v.tone.prepare (fs(), 16000.0);
            v.pitch.prepare (fs(), 5.0); v.level.prepare (fs(), 5.0); v.on.prepare (fs(), 5.0);
        }
        for (auto* g : { &feedback_, &direct_, &directLeft_, &directRight_, &pans_[0], &pans_[1], &pans_[2], &pans_[3] }) g->prepare (fs(), 10.0);
        swapStep_ = 1.0 / (0.01 * fs());
    }
    void changed (int) noexcept override
    {
        constexpr int pitch[2] { pPitch1, pPitch2 }, fine[2] { pFine1, pFine2 }, mode[2] { pMode1, pMode2 }, late[2] { pDelay1, pDelay2 }, level[2] { pLevel1, pLevel2 };
        for (int k = 0; k < 2; ++k)
        {
            Voice& v = voices_[(size_t) k];
            v.pitch.set (whole (pitch[k]) + 0.01 * value (fine[k]));
            v.level.set (share (level[k]));
            v.delay.setSamples (0.001 * value (late[k]) * fs());
            v.tone.set (value (pTone));
            v.on.set (k == 0 || whole (pVoices) > 0 ? 1.0 : 0.0);
            v.tracker.setRange (rangeFor (whole (pInstrument)));
            v.chord.setBass (whole (pInstrument) == 1);
            v.wanted = whole (mode[k]);
        }
        feedback_.set (0.95 * share (pFeedback));
        direct_.set (share (pDirect));
        const bool split = whole (pVoices) == 2;
        const Pan one = Pan::at (split ? -1.0 : share (pPan1)), two = Pan::at (split ? 1.0 : share (pPan2)), dry = Pan::at (share (pDirectPan));
        pans_[0].set (one.left); pans_[1].set (one.right); pans_[2].set (two.left); pans_[3].set (two.right);
        directLeft_.set (dry.left); directRight_.set (dry.right);
    }

    std::array<Voice, 2> voices_;
    std::array<Glide, 4> pans_;
    Glide feedback_, direct_, directLeft_, directRight_;
    double swapStep_ = 0.01;
};
} // namespace twinshift

void addTwinShift (Registry& r) { addBlock<twinshift::TwinShift> (r, twinshift::info()); }
} // namespace mr::pitch
