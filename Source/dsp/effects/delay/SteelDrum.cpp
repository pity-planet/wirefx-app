// Steel wire on a heavy drum: one record head, four playback heads at even steps, tubes
// throughout, and a selector that turns single echoes into repeats or a swell.
#include "DrumCircuit.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
class SteelDrum : public EchoBlock
{
public:
    enum Param { time, length, volume, heads, selector, tone, input, note, wow, highcut, drythru, mix, modrate, moddepth, ducksens, duckpre, duckpost };
    enum Mode { echo, repeat, swell };
    using C = DrumCircuit;
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        const double last = 0.001 * timeMs (time, note);
        return choice (selector) == echo ? last : loopTail (last, value (length) / C::kOnset * 1.05);
    }

private:
    static constexpr double kDepth = 0.004;
    static constexpr std::array<int, 12> kSets { 0b0001, 0b0010, 0b0100, 0b1000, 0b0011, 0b0110, 0b1100, 0b0101, 0b1010, 0b0111, 0b1110, 0b1111 };

    struct Channel
    {
        Net input, mixer, record, playback, playAll, output;
        C::Mixer mixerPots {}; C::Output outputPots {};
        dsp::HalfBand<12> upDry { 0.02 }, upLate { 0.02 }, down { 0.02 };  // together Pen::kLag samples
        Track track;
        Head head, headAll;
        Hiss hiss;
        Cut high { Cut::Kind::high };
    };
    static std::array<Net*, 6> nets (Channel& c) noexcept { return { &c.input, &c.mixer, &c.record, &c.playback, &c.playAll, &c.output }; }

    void setup() override
    {
        const double fs = sampleRate();
        shape_.prepare (fs, HeadShape::Out::voltage);
        for (auto& c : ch_)
        {
            for (auto* n : nets (c)) *n = Net();
            C::input (c.input); c.mixerPots = C::mixer (c.mixer); C::record (c.record); C::playback (c.playback, fs); C::playback (c.playAll, fs); c.outputPots = C::output (c.output);
            for (auto* n : nets (c)) { [[maybe_unused]] const bool ok = n->prepare (n == &c.mixer || n == &c.record ? 2 * fs : fs); assert (ok); }
            c.track.prepare (1.5 * fs); c.head.prepare (shape_); c.headAll.prepare (shape_); c.hiss.prepare (fs, HeadShape::Out::voltage); c.high.prepare (fs);
        }
        motor_.prepare (fs); motor_.times (2.5, 2.5);
        wow_.prepare (fs, 0.3, { { 71.0 / 60.0, 1.0 }, { 4.7, 0.3 } });       // the drum at 71 rpm, its idler, a little drift
        for (auto* g : { &length_, &volume_, &tone_, &input_ }) g->prepare (fs / kFilterStep, 12.0);
        for (auto* g : { &dry_, &wet_, &flat_, &loop_, &all_ }) g->prepare (fs, 12.0);
        for (auto& g : tap_) g.prepare (fs, 10.0);
        sweep_.prepare (fs); duck_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_)
        {
            for (auto* n : nets (c)) n->reset();
            for (auto* h : { &c.upDry, &c.upLate, &c.down }) h->reset();
            c.track.clear(); c.head.clear(); c.headAll.clear(); c.hiss.clear(); c.high.clear();
        }
        wow_.clear(); sweep_.clear(); duck_.reset(); gate_.reset(); count_ = 0;
    }
    void turn() noexcept
    {
        for (auto& c : ch_)
        {
            c.mixer.setPot (c.mixerPots.input, 0.1 * input_.value()); c.mixer.setPot (c.mixerPots.length, 0.1 * length_.value());
            c.output.setPot (c.outputPots.tone, 0.1 * tone_.value()); c.output.setPot (c.outputPots.volume, 0.1 * volume_.value());
        }
    }
    void losses() noexcept { shape_.set (C::kAway, 10.0, 5.0, C::kLastHead * motor_.speed()); }
    void update (bool now) noexcept override
    {
        const double seconds = 0.001 * timeMs (time, note);
        motor_.to (1.0 / seconds, now);                                       // the last head is one unit away
        length_.to (value (length), now); volume_.to (value (volume), now); tone_.to (value (tone), now); input_.to (value (input), now); turn();
        const int set = kSets[(size_t) choice (heads)];
        int used = 0; for (int h = 0; h < 4; ++h) used += set >> h & 1;
        for (int h = 0; h < 4; ++h) tap_[(size_t) h].to ((set >> h & 1) != 0 ? 1.0 / used : 0.0, now); // equal resistors: the mean of the heads
        loop_.to (choice (selector) == echo ? 0.0 : 1.0, now); all_.to (choice (selector) == swell ? 1.0 : 0.0, now);
        wow_.set (Unsteady::dial (share (wow)), now);
        for (auto& c : ch_) { c.hiss.set (-30.0); c.high.set (value (highcut), ! atMax (highcut), now); }
        dry_.to (dryGain (share (mix)), now); wet_.to (wetGain (share (mix)), now); flat_.to (on (drythru) ? 1.0 : 0.0, now);
        sweep_.set (value (modrate), std::min (share (moddepth) * kDepth, 0.1 * 0.25 * seconds), now);
        duck_.set (share (ducksens), share (duckpre), share (duckpost));
        losses();
    }
    double machine (Channel& c, double x, double step, double early, double pre, double post) noexcept
    {
        c.track.advance (step);
        double some = 0.0, every = 0.0;
        const double all = all_.value();
        for (int h = 0; h < 4; ++h)
        {
            const double g = tap_[(size_t) h].value();
            if (g == 0.0 && all == 0.0) continue;
            const double v = c.track.play (h, 0.25 * (h + 1) - early);
            some += g * v; every += 0.25 * v;
        }
        const double noise = c.hiss.next();
        const double heard = C::kLevelTrim * c.playback.process (C::kHeadVolts * (c.head.process (shape_, some) + noise));
        double shown = heard;
        if (all > 0.0) shown += all * (C::kLevelTrim * c.playAll.process (C::kHeadVolts * (c.headAll.process (shape_, every) + noise)) - heard);

        const double dry = c.input.process (C::kPad * kFullScaleVolts * x);
        double a[2], b[2], flux[2];
        c.upDry.up (pre * dry, a[0], a[1]);
        c.upLate.up (loop_.value() * heard, b[0], b[1]);
        for (int k : { 0, 1 })
        {
            const double in[] { a[k], b[k] };
            c.mixer.process (in);
            flux[k] = magnetise (C::kFluxPerVolt * c.record.process (c.mixer.out()));
        }
        c.track.record (c.down.down (flux[0], flux[1]));

        const double flat = flat_.value(), direct = dry_.value();
        const double in[] { wet_.value() * post * c.high.process (shown), direct * (1.0 - flat) * dry };
        c.output.process (in);
        return C::kMakeUp * c.output.out() / kFullScaleVolts + flat * direct * x;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        if (gate_.step (l, r, n, false, tailSeconds() * sampleRate())) ch_[1] = ch_[0];
        const bool two = gate_.stereo();
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            if (--count_ <= 0)
            {
                count_ = kFilterStep;
                bool moved = false;
                for (auto* g : { &length_, &volume_, &tone_, &input_ }) if (g->moving()) { g->next(); moved = true; }
                if (moved) turn();
                losses();
            }
            for (auto* g : { &dry_, &wet_, &flat_, &loop_, &all_ }) g->next();
            for (auto& g : tap_) g.next();
            sweep_.next();
            duck_.step (l[i], r[i]);
            const double nominal = motor_.next(), speed = nominal * (1.0 + wow_.next (nominal * 0.3)), step = speed / fs;
            const double early = step * (shape_.lag() + Pen::kLag + 1.0) + speed * sweep_.sine(), pre = duck_.pre(), post = duck_.post();
            const double a = machine (ch_[0], l[i], step, early, pre, post), b = two ? machine (ch_[1], r[i], step, early, pre, post) : a;
            l[i] = (float) a; r[i] = (float) b;
        }
    }

    std::array<Channel, 2> ch_;
    HeadShape shape_;
    Motor motor_;
    Unsteady wow_ { 0x2C1B3C6Du };
    std::array<Glide, 4> tap_;
    Glide length_, volume_, tone_, input_, dry_, wet_, flat_, loop_, all_;
    Sweep sweep_;
    Ducker duck_;
    StereoGate gate_;
    int count_ = 0;
};
} // namespace

void addSteelDrum (Registry& r)
{
    EffectInfo i;
    i.id = "delay.drum"; i.name = "Steel Drum Echo";
    i.reference = "Binson Echorec 2 (T7E)"; i.method = Method::circuit;
    i.note = "Triode stages and head switching solved from a redrawn schematic; input, playback and output stages are linear, mixer and record stage are not. "
             "Supply voltages are fitted to the printed plate voltages, trimmers to a flat response up to the published 10 to 12 kHz. A pad in front puts -18 dBFS at 0 VU. "
             "Drum time is an addition: the machine runs at one speed.";
    i.params = {
        timeParam ("time", "Drum Time", 100.0, 1200.0, 300.0), knobParam ("length", "Length of Swell", 4.0), knobParam ("volume", "Echo Volume", 6.0),
        choiceParam ("heads", "Heads", { "1", "2", "3", "4", "1+2", "2+3", "3+4", "1+3", "2+4", "1+2+3", "2+3+4", "1+2+3+4" }, 3),
        choiceParam ("selector", "Selector", { "Echo", "Repeat", "Swell" }, 1), knobParam ("tone", "Tone", 5.0), knobParam ("input", "Input Volume", 5.0), noteParam(),
        percentParam ("wow", "Wow and Flutter", 15.0), highCutParam(), switchParam ("drythru", "Flat Dry Path", false), mixParam (50.0),
        modRateParam(), modDepthParam (0.0), duckSensParam(), duckPreParam(), duckPostParam(),
    };
    addBlock<SteelDrum> (r, i);
}
} // namespace mr::delay
