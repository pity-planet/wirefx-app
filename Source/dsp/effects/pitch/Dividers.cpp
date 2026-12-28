// Two analog octave dividers. The signal path is solved from component values; the
// comparators, latches and flip-flops between the solved parts are logic that looks
// at the solved voltages and throws the JFET switches, which are resistors here.
//
// All voltages are counted from the circuit's reference, which is ground for the
// signal: 4.9 V in the first circuit, true ground in the second.
#include "BlockTools.h"
#include "DividerParts.h"

#include "../../core/CircuitEffect.h"

namespace mr::pitch
{
namespace
{
// Four times the rate, for the op-amps that hit their supply and the rectifier.
constexpr int kOver = 4;
constexpr int kPotSteps = 4;            // samples between two positions of a pot that is being turned

// A JFET that short-circuits one input of a multiplier.
class Turn
{
public:
    Turn (double on, double series, double shunt) noexcept : on_ (on), series_ (series), shunt_ (shunt) {}
    void reset (SmallNet& net, int id) noexcept { net.setVariable (id, parts::kOpen); state_ = between_ = false; }
    // `old` is the part of the last sample interval that had passed.
    void flip (SmallNet& net, int id, double old) noexcept
    {
        const double from = state_ ? on_ : parts::kOpen;
        state_ = ! state_; between_ = true;
        net.setVariable (id, parts::between (from, state_ ? on_ : parts::kOpen, old, series_, shunt_));
    }
    void settle (SmallNet& net, int id) noexcept { if (between_) { between_ = false; net.setVariable (id, state_ ? on_ : parts::kOpen); } }
    bool state() const noexcept { return state_; }
private:
    double on_, series_, shunt_;
    bool state_ = false, between_ = false;
};

// Where between two samples a value came down to zero.
double crossing (double before, double now) noexcept { return before > now ? std::clamp (before / (before - now), 0.0, 1.0) : 1.0; }

// Mono in, mono out, in volts.
class DividerBlock : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;
    double tailSeconds() const noexcept override { return 0.5; }   // coupling capacitors, after an overload
    long long failures() const noexcept          { long long n = 0; for (const auto* c : circuits_) n += c->stats().failures; return n; }

protected:
    void addCircuit (SmallNet& c) { circuits_.push_back (&c); }
    bool prepareCircuits (double rate)
    {
        bool good = true;
        for (auto* c : circuits_) good = c->prepare (rate) && good;
        return good;
    }
    void resetCircuits() noexcept { for (auto* c : circuits_) c->reset(); }
    std::vector<SmallNet*> circuits_;
};
} // namespace

// ---------------------------------------------------------------------------------------
namespace stairsub
{
enum Param : int
{
    pOct1, pOct2, pDirect, pTone, pLevel, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.stair-sub";
    i.name = "Stair Sub";
    i.category = "Pitch";
    i.reference = "BOSS OC-2 Octave";
    i.method = Method::circuit;
    i.note = "Input stage, detector filter, both clamp and inverter stages, both low-passes and the mixer are "
             "solved from the service-note values. Flip-flops, comparators and the two peak holders are logic with "
             "the drawn time constants. Not published are the curve of the germanium diodes, the edge on which the "
             "second divider turns, the margin of the comparators and the headroom of the op-amp: they are set so "
             "that the bench levels, the lowest and the largest input of the service notes come out. Transistor followers are ideal and the electronic bypass is "
             "left out.";
    i.params = {
        knob ("oct1", "Octave 1", Unit::none, 0.0f, 10.0f, 5.0f),
        knob ("oct2", "Octave 2", Unit::none, 0.0f, 10.0f, 3.0f),
        knob ("direct", "Direct", Unit::none, 0.0f, 10.0f, 7.0f),
        knob ("tone", "Octave Tone", Unit::hertz, 60.0f, 1200.0f, 1200.0f, 0.3f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 1.0f),
    };
    return i;
}

constexpr double kJfetGain = 0.93, kEmitterGain = 0.985; // the two followers

// Clamp, multiplier and low-pass of one octave.
struct Octave
{
    SmallNet solved;
    int turn = 0;
    Turn way { parts::kStairSwitch, 47.0e3, 100.0e3 };
    void build (int octave) { solved = SmallNet(); turn = parts::stairOctave (solved, octave); }
    void reset() noexcept   { way.reset (solved, turn); }
    void flip (double old) noexcept { way.flip (solved, turn, old); }
    double process (double v) noexcept { const double y = solved.process (v); way.settle (solved, turn); return y; }
};

class StairSub : public DividerBlock
{
public:
    using DividerBlock::DividerBlock;

    void reset() noexcept override
    {
        resetCircuits(); over_.reset();
        high_ = low_ = above_ = 0.0; latch_ = false;
        one_.reset(); two_.reset();
        for (auto& p : pots_) p.snap();
        level_.snap(); toneOne_.reset(); toneTwo_.reset();
        turnPots();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--count_ <= 0) { count_ = kPotSteps; for (auto& p : pots_) p.next(); turnPots(); }
            const double y = over_.process (mono (b, i) * kFullScaleVolts, [this] (double v) { return solve (v); });
            b.left[i] = b.right[i] = (float) (level_.next() * y / kFullScaleVolts);
        }
    }

private:
    double solve (double in) noexcept
    {
        const double v = front_.process (kJfetGain * in);
        detector_.process (v);
        const double fast = detector_.out (0), slow = detector_.out (1);

        // Two diode followers hold the peaks of the slower wave: up through 1k,
        // towards the wave through 11k.
        high_ += (slow > high_ ? quick_ : slack_) * (slow - high_);
        low_  += (slow < low_  ? quick_ : slack_) * (slow - low_);
        // The faster wave has to pass them. The comparators need a little more than
        // that; the figure puts the lowest working input where the maker prints it.
        const double above = fast - low_ + kOffset;
        if (fast > high_ + kOffset) latch_ = false;
        if (above < 0.0 && ! latch_)
        {
            latch_ = true;
            const double old = crossing (above_, above);
            one_.flip (old);
            if (! one_.way.state()) two_.flip (old);
        }
        above_ = above;
        const double o1 = one_.process (v), o2 = two_.process (o1);
        const double u[3] { v, toneOne_.process (o1), toneTwo_.process (o2) };
        mixer_.processMulti (u);
        return kEmitterGain * mixer_.out (0);
    }
    void turnPots() noexcept { for (int k = 0; k < 3; ++k) mixer_.setPot (pot_[k], pots_[(size_t) k].value()); }

    void setUp (int) override
    {
        front_ = detector_ = mixer_ = SmallNet();
        parts::stairFront (front_);
        parts::stairDetector (detector_);
        one_.build (1); two_.build (2);
        parts::stairMixer (mixer_, pot_);

        circuits_.clear();
        for (auto* c : { &front_, &detector_, &one_.solved, &two_.solved, &mixer_ }) addCircuit (*c);
        const double rate = fs() * kOver;
        [[maybe_unused]] const bool good = prepareCircuits (rate);
        assert (good);
        over_.setFactor (kOver);
        quick_ = 1.0 - std::exp (-1.0 / (1.0e3 * 1.0e-6 * rate));
        slack_ = 1.0 - std::exp (-1.0 / (11.0e3 * 1.0e-6 * rate));
        for (auto& p : pots_) p.prepare (fs() / kPotSteps, 12.0);
        level_.prepare (fs(), 10.0);
        toneOne_.prepare (rate, 1200.0); toneTwo_.prepare (rate, 1200.0);
    }
    void changed (int) noexcept override
    {
        pots_[0].set (value (pDirect) / 10.0); pots_[1].set (value (pOct1) / 10.0); pots_[2].set (value (pOct2) / 10.0);
        toneOne_.set (value (pTone)); toneTwo_.set (value (pTone));
        level_.set (gain (pLevel));
    }

    static constexpr double kOffset = 2.1e-3;           // volts
    SmallNet front_, detector_, mixer_;
    Octave one_, two_;
    dsp::Oversampler over_;
    ToneCut toneOne_, toneTwo_;
    std::array<Glide, 3> pots_;
    Glide level_;
    int pot_[3] {};
    double high_ = 0.0, low_ = 0.0, above_ = 0.0, quick_ = 0.0, slack_ = 0.0;
    bool latch_ = false;
    int count_ = 0;
};
} // namespace stairsub

// ---------------------------------------------------------------------------------------
namespace lockstep
{
enum Param : int
{
    pMix, pTone, pRinger, pStabilize, pBassOnly, pLevel, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.lockstep";
    i.name = "Lockstep Divider";
    i.category = "Pitch";
    i.reference = "Musitronics Mu-Tron Octave Divider";
    i.method = Method::circuit;
    i.note = "Audio path, clamp, multiplier, both filters, ringer and mixer are solved from the values of a kit "
             "that its maker calls true to the original, with two reported drawing errors corrected. In the ringer "
             "the splitter transistor is an ideal follower with hard limits. Peak and period detectors use the "
             "drawn time constants; gates and flip-flops are logic. The take-off point of the bright tone end is "
             "assumed. The factory service manual could not be opened for comparison.";
    i.params = {
        knob ("mix", "Mix", Unit::none, 0.0f, 10.0f, 5.0f),
        knob ("tone", "Tone", Unit::none, 0.0f, 10.0f, 5.0f),
        toggle ("ringer", "Ringer", false),
        toggle ("stabilize", "Stabilize", false),
        toggle ("bassOnly", "Bass Only", false),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
    };
    return i;
}

constexpr double kSupply = parts::kLockSupply;

class Lockstep : public DividerBlock
{
public:
    using DividerBlock::DividerBlock;

    void reset() noexcept override
    {
        resetCircuits(); over_.reset();
        enable_ = average_ = ramp_ = 0.0; counted_ = even_ = asleep_ = false; before_ = 0.0; above_ = false; pulse_ = 0;
        way_.reset (multiplier_, switch_);
        mix_.snap(); tone_.snap(); level_.snap(); ringer_.snap(); bass_.snap();
        turnPots();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--count_ <= 0)
            {
                count_ = kPotSteps;
                mix_.next(); tone_.next();
                turnPots();
            }
            // Switches change over in a few milliseconds.
            ring_ = ringer_.next(); only_ = bass_.next();
            const double y = over_.process (mono (b, i) * kFullScaleVolts, [this] (double v) { return solve (v); });
            b.left[i] = b.right[i] = (float) (level_.next() * y / kFullScaleVolts);
        }
    }

private:
    double solve (double in) noexcept
    {
        const double v = front_.process (in);
        const double a = clamp_.process (v);             // the wave, sitting on ground
        // The held peak moves in milliseconds: half the rate is plenty.
        even_ = ! even_;
        if (even_) holder_.process (a);
        count (a, holder_.out (0), holder_.out (1), holder_.out (2));

        multiplier_.process (a);
        way_.settle (multiplier_, switch_);
        const double u[4] { v, multiplier_.out (0), multiplier_.out (1), ring_ > 0.0 ? ring_ * octaveUp (v) : 0.0 };
        asleep_ = asleep_ || ring_ <= 0.0;
        mixer_.processMulti (u);
        return dsp::lerp (mixer_.out (0), mixer_.out (1), only_);
    }

    double octaveUp (double v) noexcept
    {
        // Not calculated while it is switched off, so it must not wake with old charges.
        if (asleep_) { asleep_ = false; base_.reset(); rectifier_.reset(); }
        const auto wave = parts::lockTransistor (base_.process (v));
        const double u[2] { wave.emitter, wave.collector };
        rectifier_.processMulti (u);
        return rectifier_.out (0);
    }
    // Everything between the clamp and the JFET, step by step as it is drawn.
    void count (double a, double held, double sudden, double usual) noexcept
    {
        const bool stabilize = isOn (pStabilize);
        const bool attack = sudden > usual;
        if (attack || ! stabilize) enable_ = 0.0;
        else enable_ += enableStep_ * (0.5 * kSupply - enable_); // 220k up, 220k down, 4.7 uF
        if (attack) average_ = 0.0;
        const bool predict = enable_ > kSupply * 2.2 / 17.2;

        ramp_ += rampStep_ * (kSupply - ramp_);
        average_ += averageStep_ * (ramp_ - average_);
        const bool late = ramp_ * 5.6 / 8.9 > average_;
        if (late && ! above_) pulse_ = pulseLength_;     // C29 with R53
        above_ = late;
        const bool set = predict ? pulse_ > 0 : a > held;
        if (pulse_ > 0) --pulse_;

        if (a < 0.0 && before_ >= 0.0 && counted_)
        {
            counted_ = false;
            ramp_ = 0.0;
            way_.flip (multiplier_, switch_, crossing (before_, a));
        }
        else if (set) counted_ = true;
        before_ = a;
    }
    void turnPots() noexcept { mixer_.setPot (tonePot_, tone_.value()); mixer_.setPot (mixPot_, mix_.value()); }

    void setUp (int) override
    {
        front_ = clamp_ = holder_ = multiplier_ = base_ = rectifier_ = mixer_ = SmallNet();
        parts::lockFront (front_); parts::lockClamp (clamp_); parts::lockHolder (holder_);
        switch_ = parts::lockMultiplier (multiplier_);
        parts::lockBase (base_); parts::lockRectifier (rectifier_);
        parts::lockMixer (mixer_, tonePot_, mixPot_);

        circuits_.clear();
        for (auto* c : { &front_, &clamp_, &holder_, &multiplier_, &base_, &rectifier_, &mixer_ }) addCircuit (*c);
        const double rate = fs() * kOver;
        [[maybe_unused]] const bool good = prepareCircuits (rate) && holder_.prepare (0.5 * rate);
        assert (good);
        over_.setFactor (kOver);
        const auto step = [rate] (double ohms, double farads) { return 1.0 - std::exp (-1.0 / (ohms * farads * rate)); };
        enableStep_ = step (110.0e3, 4.7e-6); rampStep_ = step (470.0e3, 33.0e-9); averageStep_ = step (100.0e3, 470.0e-9);
        pulseLength_ = std::max (2, (int) (60.0e-6 * rate));
        mix_.prepare (fs() / kPotSteps, 12.0); tone_.prepare (fs() / kPotSteps, 12.0);
        for (auto* g : { &level_, &ringer_, &bass_ }) g->prepare (fs(), 5.0);
    }
    void changed (int) noexcept override
    {
        mix_.set (value (pMix) / 10.0); tone_.set (value (pTone) / 10.0); level_.set (gain (pLevel));
        ringer_.set (isOn (pRinger) ? 1.0 : 0.0); bass_.set (isOn (pBassOnly) ? 1.0 : 0.0);
    }

    SmallNet front_, clamp_, holder_, multiplier_, base_, rectifier_, mixer_;
    dsp::Oversampler over_;
    Glide mix_, tone_, level_, ringer_, bass_;
    int switch_ = 0, tonePot_ = 0, mixPot_ = 0, count_ = 0, pulse_ = 0, pulseLength_ = 12;
    double enable_ = 0.0, average_ = 0.0, ramp_ = 0.0, enableStep_ = 0.0, averageStep_ = 0.0, rampStep_ = 0.0, ring_ = 0.0, only_ = 0.0;
    double before_ = 0.0;
    Turn way_ { parts::kLockSwitch, 22.0e3, 1.0e12 };
    bool counted_ = false, above_ = false, even_ = false, asleep_ = false;
};
} // namespace lockstep

long long parts::failures (const Effect& e) noexcept
{
    const auto* d = dynamic_cast<const DividerBlock*> (&e);
    return d != nullptr ? d->failures() : -1;
}

void addDividers (Registry& r)
{
    addBlock<stairsub::StairSub> (r, stairsub::info());
    addBlock<lockstep::Lockstep> (r, lockstep::info());
}
} // namespace mr::pitch
