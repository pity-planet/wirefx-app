// Fully wet shifters for chords: a glide that is switched, and a treadle.
#include "BlockTools.h"

namespace mr::pitch
{
// ---------------------------------------------------------------------------------------
namespace glide
{
enum Param : int
{
    pInterval, pCents, pMix, pShiftTime, pReturnTime, pEngage, pShiftCurve, pReturnCurve, pTracking, pAutoEq,
    pLevel, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.chord-glide";
    i.name = "Chord Glide";
    i.category = "Pitch";
    i.reference = "Line 6 HX Poly Pitch";
    i.method = Method::behavioural;
    i.note = "Controls, curves, overshoot and tracking order follow the release notes. Times, window lengths and "
             "the equaliser are our design.";
    i.params = {
        knob ("interval", "Interval", Unit::semitones, -24.0f, 24.0f, -12.0f),
        knob ("cents", "Cents", Unit::cents, -50.0f, 50.0f, 0.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("shiftTime", "Shift Time", Unit::milliseconds, 0.0f, 8000.0f, 0.0f, 0.3f, true),
        knob ("returnTime", "Return Time", Unit::milliseconds, 0.0f, 8000.0f, 0.0f, 0.3f, true),
        toggle ("engage", "Engage", true),
        knob ("shiftCurve", "Shift Curve", Unit::none, -5.0f, 5.0f, 0.0f),
        knob ("returnCurve", "Return Curve", Unit::none, -5.0f, 5.0f, 0.0f),
        pick ("tracking", "Tracking", { "X Fast", "Fast", "Stable", "X Stable" }, 3),
        knob ("autoEq", "Auto EQ", Unit::none, 0.0f, 10.0f, 5.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
    };
    return i;
}

// Way from 0 to 1 in the time 0 to 1. -5 starts slowly, 5 starts fast, 0 is straight.
// The two ends go a little too far and come back.
double curve (double u, int bend) noexcept
{
    u = std::clamp (u, 0.0, 1.0);
    if (bend == 0) return u;
    const double power = 1.0 + 0.5 * std::abs (bend);
    const bool over = std::abs (bend) == 5;
    const double arrive = over ? (bend > 0 ? 0.6 : 0.85) : 1.0, x = std::min (1.0, u / arrive);
    const double way = bend > 0 ? 1.0 - std::pow (1.0 - x, power) : std::pow (x, power);
    return over && u > arrive ? 1.0 + 0.03 * std::sin (kPi * (u - arrive) / (1.0 - arrive)) : way;
}

class ChordGlide : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        way_ = from_ = to_ = isOn (pEngage) ? 1.0 : 0.0; time_ = 1.0;
        interval_.snap();
        path_.reset (way_ * interval_.value());
        std::fill (planned_.begin(), planned_.end(), way_ * interval_.value());
    }
    void process (Block& b) noexcept override
    {
        const bool stereo = ChordPath::differs (b);
        const size_t mask = planned_.size() - 1;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (time_ < 1.0)
            {
                time_ = std::min (1.0, time_ + step_);
                way_ = from_ + (to_ - from_) * curve (time_, bend_);
            }
            // The glide belongs to the sound that goes in now. That sound passes the
            // middle of the analysis half a latency later, so the order waits for it.
            at_ = (at_ + 1) & mask;
            planned_[at_] = way_ * interval_.next();
            path_.process (b.left[i], b.right[i], planned_[(at_ - (size_t) path_.delay() / 2) & mask], stereo);
        }
        showVoiceDelay (path_.latency());
    }
    int latencySamples() const noexcept override { return path_.latency(); }
    double tailSeconds() const noexcept override { return path_.latency() / fs() + 0.01; }

private:
    void setUp (int) override
    {
        path_.prepare (fs());
        interval_.prepare (fs(), 8.0);
        size_t n = 1; while ((double) n < 0.03 * fs()) n <<= 1;
        planned_.assign (n, 0.0);
    }
    void changed (int index) noexcept override
    {
        switch (index)
        {
            case pInterval: case pCents: interval_.set (whole (pInterval) + 0.01 * value (pCents)); break;
            case pEngage:
            {
                const double goal = isOn (pEngage) ? 1.0 : 0.0;
                if (goal == to_) break;
                from_ = way_; to_ = goal; time_ = 0.0;
                bend_ = whole (goal > 0.5 ? pShiftCurve : pReturnCurve);
                // Less than the whole way takes less than the whole time.
                const double ms = value (goal > 0.5 ? pShiftTime : pReturnTime) * std::min (1.0, std::abs (to_ - from_));
                step_ = 1.0 / std::max (1.0, 0.001 * ms * fs());
                break;
            }
            case pTracking: path_.setTracking (whole (pTracking)); break;
            case pAutoEq:   path_.setAutoEq (value (pAutoEq)); break;
            case pMix:      path_.setMix (share (pMix)); break;
            case pLevel:    path_.setLevel (gain (pLevel)); break;
            default: break;
        }
    }

    ChordPath path_;
    Glide interval_;
    std::vector<double> planned_;
    size_t at_ = 0;
    double way_ = 1.0, from_ = 1.0, to_ = 1.0, time_ = 1.0, step_ = 1.0;
    int bend_ = 0;
};
} // namespace glide

// ---------------------------------------------------------------------------------------
namespace chordtreadle
{
enum Param : int
{
    pPosition, pHeel, pToe, pMix, pLevel, pTracking, pAutoEq, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.chord-treadle";
    i.name = "Chord Treadle";
    i.category = "Pitch";
    i.reference = "Line 6 HX Poly Wham";
    i.method = Method::behavioural;
    i.note = "Pedal-driven version of the polyphonic engine with the control names of the original; ranges, "
             "latencies and pedal law are ours.";
    i.params = {
        knob ("position", "Pedal", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("heel", "Heel Pitch", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("toe", "Toe Pitch", Unit::semitones, -24.0f, 24.0f, 12.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        pick ("tracking", "Tracking", { "X Fast", "Fast", "Stable", "X Stable" }, 1),
        knob ("autoEq", "Auto EQ", Unit::none, 0.0f, 10.0f, 5.0f),
    };
    return i;
}

class ChordTreadle : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override { pitch_.snap(); path_.reset (pitch_.value()); }
    void process (Block& b) noexcept override
    {
        const bool stereo = ChordPath::differs (b);
        for (int i = 0; i < b.numSamples; ++i) path_.process (b.left[i], b.right[i], pitch_.next(), stereo);
        showVoiceDelay (path_.latency());
    }
    int latencySamples() const noexcept override { return path_.latency(); }
    double tailSeconds() const noexcept override { return path_.latency() / fs() + 0.01; }

private:
    void setUp (int) override { path_.prepare (fs()); pitch_.prepare (fs(), 4.0); }
    void changed (int index) noexcept override
    {
        switch (index)
        {
            case pPosition: case pHeel: case pToe: pitch_.set (dsp::lerp (whole (pHeel), whole (pToe), share (pPosition))); break;
            case pTracking: path_.setTracking (whole (pTracking)); break;
            case pAutoEq:   path_.setAutoEq (value (pAutoEq)); break;
            case pMix:      path_.setMix (share (pMix)); break;
            case pLevel:    path_.setLevel (gain (pLevel)); break;
            default: break;
        }
    }

    ChordPath path_;
    Glide pitch_;
};
} // namespace chordtreadle

void addSlidingCapo (Registry&);

void addChordShifters (Registry& r)
{
    addBlock<glide::ChordGlide> (r, glide::info());
    addSlidingCapo (r);
    addBlock<chordtreadle::ChordTreadle> (r, chordtreadle::info());
}
} // namespace mr::pitch
