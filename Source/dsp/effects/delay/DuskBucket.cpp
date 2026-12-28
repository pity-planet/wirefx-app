// Single 4096-stage bucket brigade with 2:1 companding, matched treble lift and cut,
// and staggered filters around emitter followers.
#include "DuskCircuit.h"
#include "Lines.h"

namespace mr::delay
{
namespace
{
class DuskBucket : public EchoBlock
{
public:
    enum Param { time, intensity, echo, note, drive, bass, treble, modrate, moddepth, stages, noise, scale, mix, spread };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        return loopTail (seconds(), DuskCircuit::repeatGain (0.1 * value (intensity)) / DuskCircuit::repeatGain (0.1 * DuskCircuit::kOnset));
    }
    int numReadouts() const noexcept override              { return 1; }
    const char* readoutName (int) const noexcept override  { return "Clock Hz"; }
    float readout (int) const noexcept override            { return clock_.load (std::memory_order_relaxed); }

private:
    static constexpr double kSwing = 0.06;           // share of the time at Mod Depth 100
    // A pulse needs this long through filters and compander, measured at its energy
    // centre at three sample rates; the chain is run shorter by as much.
    double lag() const noexcept { return 0.49e-3 + 9.8 / sampleRate(); }

    struct Channel
    {
        Net front, before, after, mixer;
        DuskCircuit::Pots pots {};
        Compander press, open;
        Bucket chain;
        Rails lift, cell, last;
        Shelf bass { Shelf::Kind::low, 200.0 }, treble { Shelf::Kind::high, 1500.0 };
        double filtered = 0.0;
    };

    int stagesNow() const noexcept { return 4096 << choice (stages); }
    double seconds() const noexcept
    {
        constexpr double longest[] { 600.0, 1200.0, 1800.0 };
        return 0.001 * timeMs (time, note, 20.0, longest[choice (stages)]);
    }
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            c.front = Net(); c.before = Net(); c.after = Net(); c.mixer = Net();
            DuskCircuit::front (c.front); DuskCircuit::before (c.before); DuskCircuit::after (c.after); c.pots = DuskCircuit::mixer (c.mixer);
            for (auto* n : { &c.front, &c.before, &c.after, &c.mixer }) { [[maybe_unused]] const bool ok = n->prepare (fs); assert (ok); }
            c.press.prepare (fs, DuskCircuit::kRectifier); c.open.prepare (fs, DuskCircuit::kRectifier);
            c.chain.prepare (fs, 16384);
            c.lift.set (DuskCircuit::kOpampLow, DuskCircuit::kOpampHigh); c.last.set (DuskCircuit::kOpampLow, DuskCircuit::kOpampHigh);
            c.cell.set (DuskCircuit::kCellLow, DuskCircuit::kCellHigh);
            c.bass.prepare (fs); c.treble.prepare (fs);
        }
        for (auto* g : { &time_, &side_ }) g->prepare (fs, 5.0);
        for (auto* g : { &intensity_, &echo_ }) g->prepare (fs / kFilterStep, 12.0);
        for (auto* g : { &dry_, &wet_, &into_ }) g->prepare (fs, 10.0);
        hush_.prepare (fs, 2.0); sweep_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_)
        {
            for (auto* n : { &c.front, &c.before, &c.after, &c.mixer }) n->reset();
            c.press.clear(); c.open.clear(); c.chain.clear(); c.lift.reset(); c.cell.reset(); c.last.reset(); c.bass.clear(); c.treble.clear();
            c.filtered = 0.0;
        }
        gate_.reset(); sweep_.clear(); count_ = 0;
    }
    void fit() noexcept // chips and their noise
    {
        used_ = stagesNow();
        for (auto& c : ch_) c.chain.setChip (used_, DuskCircuit::kChainLimit, Bucket::noise (share (noise)));
    }
    void turn() noexcept
    {
        for (auto& c : ch_) { c.mixer.setPot (c.pots.intensity, 0.1 * intensity_.value()); c.mixer.setPot (c.pots.echo, 0.1 * echo_.value()); }
    }
    void update (bool now) noexcept override
    {
        if (now || used_ == stagesNow()) fit(); // another chip waits until the echo is quiet
        time_.to (seconds(), now); side_.to (std::max (0.020, seconds() * share (scale)), now);
        intensity_.to (value (intensity), now); echo_.to (value (echo), now); turn();
        dry_.to (dryGain (share (mix)), now); wet_.to (wetGain (share (mix)), now);
        into_.to (dsp::dbToGain (value (drive)), now);
        hush_.to (1.0, now);
        sweep_.set (value (modrate), kSwing * share (moddepth), now);
        for (auto& c : ch_) { c.bass.set (value (bass), now); c.treble.set (value (treble), now); }
        apart_ = share (scale) < 0.9999 || (share (spread) > 0.0 && share (moddepth) > 0.0);
    }
    double run (Channel& c, double x, double seconds) noexcept
    {
        const double clock = c.chain.clockFor (seconds - lag());
        const double e = c.after.process (c.chain.process (c.filtered, clock));
        const double wet = c.cell.process (c.open.expand (e, 20.0e3));
        const double lift = c.lift.process (c.front.process (x));
        const double in[] { lift, dry_.value() * lift, wet, wet_.value() * hush_.value() * c.treble.process (c.bass.process (wet)) };
        c.mixer.process (in);
        const double pressed = c.press.compress (c.mixer.out (1) / 20.0e3 + c.mixer.out (2) / 22.0e3);
        c.filtered = c.before.process (std::clamp (pressed, DuskCircuit::kCellLow, DuskCircuit::kCellHigh));
        if (&c == &ch_[0]) lastClock_ = clock;
        return c.last.process (c.mixer.out (0));
    }
    void run (float* l, float* r, int n) noexcept override
    {
        if (gate_.step (l, r, n, apart_, tailSeconds() * sampleRate())) ch_[1] = ch_[0];
        const bool two = gate_.stereo();
        const double half = 0.5 * share (spread);
        for (int i = 0; i < n; ++i)
        {
            if ((intensity_.moving() || echo_.moving()) && --count_ <= 0) { count_ = kFilterStep; intensity_.next(); echo_.next(); turn(); }
            dry_.next(); wet_.next(); sweep_.next(); hush_.next();
            if (used_ != stagesNow())
            {
                hush_.set (0.0);
                if (! hush_.moving()) { fit(); for (auto& c : ch_) c.chain.clear(); hush_.set (1.0); }
            }
            const double g = into_.next() * kFullScaleVolts, back = 1.0 / g;
            const double left = time_.next(), right = side_.next();
            const double a = run (ch_[0], g * l[i], left * (1.0 + sweep_.triangle()));
            const double b = two ? run (ch_[1], g * r[i], right * (1.0 + sweep_.triangle (half))) : a;
            l[i] = (float) (a * back); r[i] = (float) (b * back);
        }
        clock_.store ((float) lastClock_, std::memory_order_relaxed);
    }

    std::array<Channel, 2> ch_;
    Glide time_, side_, intensity_, echo_, dry_, wet_, into_, hush_;
    Sweep sweep_;
    StereoGate gate_;
    bool apart_ = false;
    int used_ = 4096, count_ = 0;
    double lastClock_ = 0.0;
    std::atomic<float> clock_ { 0.0f };
};
} // namespace

void addDuskBucket (Registry& r)
{
    EffectInfo i;
    i.id = "delay.dusk"; i.name = "Dusk Bucket";
    i.reference = "BOSS DM-2"; i.method = Method::circuit;
    i.note = "Filters, companding and mixer solved from component values of a reproduction; the followers inside the filters are transistors. "
             "The clock is set from the delay time, and clock noise is left out. The 9 V headroom of the chip is scaled from 15 V data. "
             "The input follower is linear, op-amps clip at their rails. Modulation, tone shelves and larger chips are additions.";
    i.params = {
        timeParam ("time", "Repeat Rate", 20.0, 1800.0, 360.0), knobParam ("intensity", "Intensity", 5.5), knobParam ("echo", "Echo", 10.0), noteParam(),
        decibelParam ("drive", "Input Level", -12.0, 18.0, 0.0), decibelParam ("bass", "Bass", -12.0, 12.0, 0.0), decibelParam ("treble", "Treble", -12.0, 12.0, 0.0),
        modRateParam(), modDepthParam (0.0), choiceParam ("stages", "Chip Size", { "4096", "8192", "16384" }, 0), percentParam ("noise", "Noise", 50.0),
        scaleParam(), mixParam (57.0), percentParam ("spread", "Modulation Spread", 0.0),
    };
    addBlock<DuskBucket> (r, i);
}
} // namespace mr::delay
