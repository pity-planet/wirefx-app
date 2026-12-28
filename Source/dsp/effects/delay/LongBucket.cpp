// Two bucket-brigade chips in series behind a preamp that can overdrive, with a
// triangle oscillator on their clock.
#include "Lines.h"
#include "LongCircuit.h"

namespace mr::delay
{
namespace
{
class LongBucket : public EchoBlock
{
public:
    enum Param { time, feedback, blend, preamp, mod, modmode, note, rate, gain, noise, scale, spread };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        const auto track = [] (double turn) { return circuit::taperFraction (circuit::Taper::audio, 0.1 * turn); };
        return loopTail (0.001 * timeMs (time, note), track (value (feedback)) / track (LongCircuit::kOnset));
    }
    int numReadouts() const noexcept override              { return 1; }
    const char* readoutName (int) const noexcept override  { return "Clock Hz"; }
    float readout (int) const noexcept override            { return clock_.load (std::memory_order_relaxed); }

private:
    static constexpr double kSwing = 0.04;           // change of the clock's capacitance at full MOD; estimated
    double lag() const noexcept { return 0.643e-3 + 4.9 / sampleRate(); } // energy centre of a pulse behind filters and compander, measured

    struct Channel
    {
        Net preamp, lift, before, after, mixer;
        int level = 0, feedback = 0, blend = 0;
        dsp::Oversampler over;
        Compander press, open;
        Bucket chain;
        Rails stage, cell;
        double filtered = 0.0, slow = 0.0;           // slow: capacitor at the modulation pot
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            for (auto* n : { &c.preamp, &c.lift, &c.before, &c.after, &c.mixer }) *n = Net();
            c.level = LongCircuit::preamp (c.preamp); c.feedback = LongCircuit::lift (c.lift);
            LongCircuit::before (c.before); LongCircuit::after (c.after); c.blend = LongCircuit::mixer (c.mixer);
            for (auto* n : { &c.preamp, &c.lift, &c.before, &c.after, &c.mixer }) { [[maybe_unused]] const bool ok = n->prepare (fs); assert (ok); }
            c.over.setFactor (4);
            c.press.prepare (fs, LongCircuit::kRectifier); c.open.prepare (fs, LongCircuit::kRectifier);
            c.chain.prepare (fs, 8192);
            c.stage.set (-LongCircuit::kRail, LongCircuit::kRail); c.cell.set (-LongCircuit::kRail, LongCircuit::kRail);
        }
        for (auto* g : { &time_, &side_ }) g->prepare (fs, 5.0);
        for (auto* g : { &level_, &feedback_, &blend_ }) g->prepare (fs / kFilterStep, 12.0);
        out_.prepare (fs, 10.0); sweep_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_)
        {
            for (auto* n : { &c.preamp, &c.lift, &c.before, &c.after, &c.mixer }) n->reset();
            c.over.reset(); c.press.clear(); c.open.clear(); c.chain.clear(); c.stage.reset(); c.cell.reset();
            c.filtered = c.slow = 0.0;
        }
        gate_.reset(); sweep_.clear(); count_ = 0;
    }
    void turn() noexcept
    {
        for (auto& c : ch_)
        {
            c.preamp.setPot (c.level, 0.1 * level_.value()); c.lift.setPot (c.feedback, 0.1 * feedback_.value()); c.mixer.setPot (c.blend, 0.1 * blend_.value());
        }
    }
    void update (bool now) noexcept override
    {
        const double seconds = 0.001 * timeMs (time, note), m = 0.1 * value (mod);
        time_.to (seconds, now); side_.to (std::max (0.010, seconds * share (scale)), now);
        level_.to (value (preamp), now); feedback_.to (value (feedback), now); blend_.to (value (blend), now); turn();
        out_.to (dsp::dbToGain (value (gain)), now);
        // The pot's wiper sees 7.5k and 2.2 uF: the faster vibrato is rounded and smaller than the chorus.
        const double hz = value (rate) * LongCircuit::rate (choice (modmode) == 0 ? 2.2e-6 : 0.47e-6);
        sweep_.set (hz, kSwing * m, now);
        slow_ = 1.0 - std::exp (-1.0 / (sampleRate() * (7.5e3 + 100.0e3 * m * (1.0 - m)) * 2.2e-6));
        for (auto& c : ch_) c.chain.setChip (8192, LongCircuit::kChainLimit, Bucket::noise (share (noise)), 2);
        apart_ = share (scale) < 0.9999 || (share (spread) > 0.0 && m > 0.0);
    }
    double run (Channel& c, double x, double seconds, double swing) noexcept
    {
        c.slow += slow_ * (swing - c.slow);
        const double clock = c.chain.clockFor (seconds * (1.0 + c.slow) - lag());
        // The first gain stage inverts, the second does so in its netlist.
        const double e = c.after.process (-c.chain.process (c.filtered, clock));
        const double echo = c.cell.process (c.open.expand (e, LongCircuit::kOpenLoad * LongCircuit::kLeak));
        const double pre = c.over.process (c.preamp.process (x), [] (double v) { return std::clamp (v, -LongCircuit::kRail, LongCircuit::kRail); });
        const double in[] { pre, echo };
        c.lift.process (in);
        const double pressed = c.press.compress (c.stage.process (c.lift.out()) / LongCircuit::kPressLoad);
        c.filtered = c.before.process (std::clamp (pressed, -LongCircuit::kRail, LongCircuit::kRail));
        c.mixer.process (in);
        if (&c == &ch_[0]) lastClock_ = clock;
        return c.mixer.out();
    }
    void run (float* l, float* r, int n) noexcept override
    {
        if (gate_.step (l, r, n, apart_, tailSeconds() * sampleRate())) ch_[1] = ch_[0];
        const bool two = gate_.stereo();
        const double half = 0.5 * share (spread);
        for (int i = 0; i < n; ++i)
        {
            if ((level_.moving() || feedback_.moving() || blend_.moving()) && --count_ <= 0)
            {
                count_ = kFilterStep; level_.next(); feedback_.next(); blend_.next(); turn();
            }
            sweep_.next();
            const double back = out_.next() / kFullScaleVolts, left = time_.next(), right = side_.next();
            const double a = run (ch_[0], kFullScaleVolts * l[i], left, sweep_.triangle());
            const double b = two ? run (ch_[1], kFullScaleVolts * r[i], right, sweep_.triangle (half)) : a;
            l[i] = (float) (a * back); r[i] = (float) (b * back);
        }
        clock_.store ((float) lastClock_, std::memory_order_relaxed);
    }

    std::array<Channel, 2> ch_;
    Glide time_, side_, level_, feedback_, blend_, out_;
    Sweep sweep_;
    StereoGate gate_;
    bool apart_ = false;
    int count_ = 0;
    double slow_ = 1.0, lastClock_ = 0.0;
    std::atomic<float> clock_ { 0.0f };
};
} // namespace

void addLongBucket (Registry& r)
{
    EffectInfo i;
    i.id = "delay.longbucket"; i.name = "Long Bucket";
    i.reference = "Electro-Harmonix Deluxe Memory Man (MN3005 version)"; i.method = Method::circuit;
    i.note = "Preamp, filters, companding and mixer solved from component values of a reproduction; op-amps are ideal up to their rails. "
             "The rates of the modulation follow from its parts, its depth is estimated. Clock noise and the overload lamp are left out.";
    i.params = {
        timeParam ("time", "Delay", 53.0, 490.0, 380.0, 1.0), knobParam ("feedback", "Feedback", 4.3), knobParam ("blend", "Blend", 5.0), knobParam ("level", "Level", 3.3),
        knobParam ("mod", "Modulation", 3.0), choiceParam ("modmode", "Chorus / Vibrato", { "Chorus", "Vibrato" }, 0), noteParam(),
        { "rate", "Rate Trim", Unit::ratio, 0.25f, 4.0f, 1.0f, 0.5f, {}, true }, decibelParam ("gain", "Output Trim", -24.0, 12.0, 0.0),
        percentParam ("noise", "Noise", 50.0), scaleParam(), percentParam ("spread", "Modulation Spread", 0.0),
    };
    addBlock<LongBucket> (r, i);
}
} // namespace mr::delay
