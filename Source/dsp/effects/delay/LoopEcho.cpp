// Free-running tape loop machine with three playback heads and a tone stage, solved from its
// circuit. The plain loop has an engine of its own in PlainLoop.cpp.
#include "LoopCircuit.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
class LoopEcho : public EchoBlock
{
protected:
    using Model = LoopCircuit::Model;
    struct Settings
    {
        double seconds = 0.15, intensity = 4, echo = 6, input = 5, bass = 5, treble = 5; // time of head 1; knobs 0..10
        std::array<double, 4> distance { 1.0, 1.9, 2.75, 3.6 };
        std::array<bool, 4> on { true, false, false, false };
        double wow = 0.3, age = 0.2, splice = 0, ramp = 1, mix = 0.5, spread = 0, tilt = 0, level = 0;
        double highcut = 0;                                                      // 0: none
        double modRate = 1, modDepth = 0, duckSens = 0.5, duckPre = 0, duckPost = 0;
        bool flatDry = false;
    };
    LoopEcho (const EffectInfo& info, Model model) : EchoBlock (info), model_ (model) {}
    virtual Settings read() const noexcept = 0;

public:
    double tailSeconds() const noexcept override
    {
        const Settings s = read();
        double last = 0.0;
        for (size_t h = 0; h < 4; ++h) if (s.on[h]) last = std::max (last, s.distance[h]);
        return loopTail (s.seconds * last, s.intensity / LoopCircuit::kOnset);
    }

private:
    static constexpr double kDepth = 0.004;          // seconds of sweep at 100 %
    static constexpr double kSpliceAt = LoopCircuit::kLoop - 184.0; // mm: the first splice passes a second after the start

    struct Channel
    {
        Net preamp, record, playback, output;        // the machine
        Net sidePlayback, sideEcho, sideOutput;      // a second set behind heads that are spread left and right
        int volume = 0, sidePot = 0;
        LoopCircuit::Pots pots {};
        LoopCircuit::Tone tone {}, sideTone {};
        Track track;
        Pen pen;
        Head head, sideHead;
        Hiss hiss;
        Rails stage, last;
        dsp::OnePole tilt;
        Cut high { Cut::Kind::high }, sideHigh { Cut::Kind::high };
    };

    void setup() override
    {
        const double fs = sampleRate();
        shape_.prepare (fs, HeadShape::Out::voltage);
        for (auto& c : ch_)
        {
            for (auto* n : nets (c)) *n = Net();
            c.volume = LoopCircuit::preamp (c.preamp); c.pots = LoopCircuit::record (c.record, model_);
            LoopCircuit::playback (c.playback); LoopCircuit::playback (c.sidePlayback);
            c.sidePot = LoopCircuit::sideEcho (c.sideEcho, model_);
            c.tone = LoopCircuit::output (c.output, model_); c.sideTone = LoopCircuit::output (c.sideOutput, model_);
            for (auto* n : nets (c)) { [[maybe_unused]] const bool ok = n->prepare (fs); assert (ok); }
            c.track.prepare (2.6 * fs); c.head.prepare (shape_); c.sideHead.prepare (shape_); c.hiss.prepare (fs, HeadShape::Out::voltage);
            c.stage.set (-6.0, 7.0); c.last.set (-7.0, 7.0); // resting voltages on a 17 V supply
            c.tilt.set (fs, 750.0); c.high.prepare (fs); c.sideHigh.prepare (fs);
        }
        motor_.prepare (fs); contact_.prepare (fs);
        wow_.prepare (fs, 0.8, { { 2.3, 0.35 }, { 11.0, 0.3 }, { 17.0, 0.2 } }); // drift, pinch roller, capstan at 184 mm/s
        for (auto* g : { &intensity_, &echo_, &input_, &bass_, &treble_ }) g->prepare (fs / kFilterStep, 12.0);
        for (auto* g : { &dry_, &wet_, &flat_, &spread_, &tiltDb_ }) g->prepare (fs, 12.0);
        for (auto& g : tap_) g.prepare (fs, 10.0);
        for (auto& g : place_) g.prepare (fs, 60.0);
        sweep_.prepare (fs); duck_.prepare (fs);
    }
    static std::array<Net*, 7> nets (Channel& c) noexcept { return { &c.preamp, &c.record, &c.playback, &c.output, &c.sidePlayback, &c.sideEcho, &c.sideOutput }; }
    void clear() noexcept override
    {
        for (auto& c : ch_)
        {
            for (auto* n : nets (c)) n->reset();
            c.track.clear(); c.pen.clear(); c.head.clear(); c.sideHead.clear(); c.hiss.clear(); c.stage.reset(); c.last.reset();
            c.tilt.reset(); c.high.clear(); c.sideHigh.clear();
        }
        contact_.clear(); wow_.clear(); sweep_.clear(); duck_.reset(); gate_.reset(); count_ = 0;
    }
    void turn() noexcept
    {
        for (auto& c : ch_)
        {
            c.preamp.setPot (c.volume, 0.1 * input_.value());
            c.record.setPot (c.pots.intensity, 0.1 * intensity_.value()); c.record.setPot (c.pots.echo, 0.1 * echo_.value());
            c.sideEcho.setPot (c.sidePot, 0.1 * echo_.value());
            if (model_ == Model::tone)
            {
                c.output.setPot (c.tone.bass, 0.1 * bass_.value());         c.output.setPot (c.tone.treble, 0.1 * treble_.value());
                c.sideOutput.setPot (c.sideTone.bass, 0.1 * bass_.value()); c.sideOutput.setPot (c.sideTone.treble, 0.1 * treble_.value());
            }
        }
    }
    void losses() noexcept { shape_.set (away_, 10.0, 3.0, std::max (LoopCircuit::kSlowest, LoopCircuit::kFirstHead * motor_.speed())); }
    void update (bool now) noexcept override
    {
        const Settings s = read();
        // Measured on a machine: 63 % of the way to a shorter time after 1.07 s, to a longer one after 1.89 s.
        motor_.times (1.07 / s.ramp, 1.89 / s.ramp);
        motor_.to (1.0 / s.seconds, now);
        for (size_t h = 0; h < 4; ++h) { tap_[h].to (s.on[h] ? 1.0 : 0.0, now); place_[h].to (s.distance[h], now); }
        intensity_.to (s.intensity, now); echo_.to (s.echo, now); input_.to (s.input, now); bass_.to (s.bass, now); treble_.to (s.treble, now); turn();
        wow_.set (Unsteady::dial (s.wow), now);
        contact_.set (s.age, s.splice);
        away_ = 5.0 + 15.0 * s.age;
        // The 60 dB of the service notes are a limit; a machine in good order is quieter.
        for (auto& c : ch_)
        {
            c.hiss.set (-25.0 * (1.0 - s.age));
            c.high.set (s.highcut > 0.0 ? s.highcut : 20000.0, s.highcut > 0.0, now); c.sideHigh.set (s.highcut > 0.0 ? s.highcut : 20000.0, s.highcut > 0.0, now);
        }
        const double g = dsp::dbToGain (s.level);
        dry_.to (g * dryGain (s.mix), now); wet_.to (g * wetGain (s.mix), now);
        flat_.to (s.flatDry ? 1.0 : 0.0, now);
        spread_.to (s.spread, now); tiltDb_.to (6.0 * s.tilt, now);
        sweep_.set (s.modRate, std::min (s.modDepth * kDepth, 0.1 * s.seconds), now);
        duck_.set (s.duckSens, s.duckPre, s.duckPost);
        losses();
    }

    struct Moment { double speed, step, sweep, early, pre, post; };
    // One sample of one machine. Returns the middle, `side` gets what is spread.
    double machine (Channel& c, double x, const Moment& m, double& side) noexcept
    {
        c.track.advance (m.step);
        double flux = 0.0, apart = 0.0;
        for (int h = 0; h < 4; ++h)
            if (const double g = tap_[(size_t) h].value(); g > 0.0)
            {
                const double v = g * c.track.play (h, place_[(size_t) h].value() - m.early);
                flux += v;
                apart += h == 0 ? v : (h == 1 ? -v : 0.0); // first head left, second right, the others in the middle
            }
        const double touch = contact_.gain();
        double play = c.playback.process (LoopCircuit::kHeadVolts * ((c.head.process (shape_, flux) * touch) + c.hiss.next() + contact_.thump()));
        if (const double t = tiltDb_.value(); t != 0.0)
        {
            const double low = c.tilt.low (play);
            play = low * std::exp (-0.1151292546 * t) + (play - low) * std::exp (0.1151292546 * t);
        }
        const double j = c.stage.process (c.preamp.process (LoopCircuit::kPad * kFullScaleVolts * x));
        const double in[] { j * m.pre, play };
        c.record.process (in);
        c.track.record (c.pen.process (LoopCircuit::kFluxPerVolt * c.record.out (0)));

        const double flat = flat_.value(), dry = dry_.value(), wet = wet_.value() * m.post;
        const double both[] { wet * c.high.process (c.record.out (1)), dry * (1.0 - flat) * j };
        double y = LoopCircuit::kDryGain * c.last.process (drive (c.output, both)) / kFullScaleVolts + flat * dry * x;
        side = 0.0;
        if (const double s = spread_.value(); s > 0.0)
        {
            const double p = c.sidePlayback.process (LoopCircuit::kHeadVolts * c.sideHead.process (shape_, apart) * touch);
            const double only[] { wet * c.sideHigh.process (c.sideEcho.process (p)), 0.0 };
            side = s * LoopCircuit::kDryGain * drive (c.sideOutput, only) / kFullScaleVolts;
        }
        return y;
    }
    static double drive (Net& n, const double (&in)[2]) noexcept { n.process (in); return n.out(); }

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
                for (auto* g : { &intensity_, &echo_, &input_, &bass_, &treble_ }) if (g->moving()) { g->next(); moved = true; }
                if (moved) turn();
                losses();
            }
            for (auto* g : { &dry_, &wet_, &flat_, &spread_, &tiltDb_ }) g->next();
            for (auto& g : tap_) g.next();
            for (auto& g : place_) g.next();
            sweep_.next();
            duck_.step (l[i], r[i]);
            Moment m;
            m.speed = motor_.next() * (1.0 + wow_.next (motor_.speed() * LoopCircuit::kFirstHead / 184.0));
            m.step = m.speed / fs;
            m.early = m.step * (shape_.lag() + Pen::kLag + 1.0) + m.speed * sweep_.sine();
            m.pre = duck_.pre(); m.post = duck_.post();
            contact_.step (ch_[0].track.position() * LoopCircuit::kFirstHead + kSpliceAt, LoopCircuit::kLoop);
            double sideL = 0.0, sideR = 0.0;
            const double a = machine (ch_[0], l[i], m, sideL), b = two ? machine (ch_[1], r[i], m, sideR) : a;
            if (! two) sideR = sideL;
            l[i] = (float) (a + sideL); r[i] = (float) (b - sideR);
        }
    }

    Model model_;
    std::array<Channel, 2> ch_;
    HeadShape shape_;
    Motor motor_;
    Unsteady wow_ { 0x6C078965u };
    Contact contact_;
    std::array<Glide, 4> tap_, place_;
    Glide intensity_, echo_, input_, bass_, treble_, dry_, wet_, flat_, spread_, tiltDb_;
    Sweep sweep_;
    Ducker duck_;
    StereoGate gate_;
    double away_ = 5.0;
    int count_ = 0;
};

class ThreeHeadLoop : public LoopEcho
{
public:
    enum Param { time, intensity, echo, heads, bass, treble, input, note, wow, ramp, spacing, highcut, age, fbtone, splice, drythru, mix, modrate, moddepth, ducksens, duckpre, duckpost, spread };
    explicit ThreeHeadLoop (const EffectInfo& i) : LoopEcho (i, Model::tone) {}

private:
    Settings read() const noexcept override
    {
        constexpr int sets[7] { 0b001, 0b010, 0b100, 0b110, 0b011, 0b101, 0b111 };
        Settings s;
        s.seconds = 0.001 * timeMs (time, note);
        s.intensity = value (intensity); s.echo = value (echo); s.input = value (input); s.bass = value (bass); s.treble = value (treble);
        for (int h = 0; h < 3; ++h) s.on[(size_t) h] = (sets[choice (heads)] >> h & 1) != 0;
        if (choice (spacing) == 1) s.distance = { 1.0, 2.0, 3.0, 4.0 };
        s.wow = share (wow); s.age = share (age); s.splice = share (splice); s.ramp = value (ramp); s.mix = share (mix); s.spread = share (spread); s.tilt = share (fbtone);
        s.highcut = atMax (highcut) ? 0.0 : value (highcut);
        s.modRate = value (modrate); s.modDepth = share (moddepth); s.duckSens = share (ducksens); s.duckPre = share (duckpre); s.duckPost = share (duckpost);
        s.flatDry = on (drythru);
        return s;
    }
};
} // namespace

void addThreeHeadLoop (Registry& r)
{
    EffectInfo i;
    i.id = "delay.orbit"; i.name = "Three-Head Loop";
    i.reference = "Roland RE-201 Space Echo"; i.method = Method::circuit;
    i.note = "Record, playback and tone stages solved from the service notes; the two transistors that can clip are on their full curves, the others are linear around "
             "their operating point. Tape, heads and motor follow measured run-up times and reproduce theory. A pad in front puts -18 dBFS at 0 VU. The spring reverb is left out.";
    i.params = {
        timeParam ("time", "Repeat Rate", 55.0, 600.0, 200.0), knobParam ("intensity", "Intensity", 4.2), knobParam ("echo", "Echo Volume", 9.5),
        choiceParam ("heads", "Heads", { "1", "2", "3", "2+3", "1+2", "1+3", "1+2+3" }, 1), knobParam ("bass", "Bass", 5.0), knobParam ("treble", "Treble", 5.0),
        knobParam ("input", "Input Volume", 5.0), noteParam(), percentParam ("wow", "Wow and Flutter", 30.0), { "ramp", "Ramp", Unit::ratio, 0.1f, 4.0f, 1.0f, 0.5f, {}, false },
        choiceParam ("spacing", "Head Spacing", { "Machine 1 : 1.9 : 2.75", "Even 1 : 2 : 3" }, 0), highCutParam(), percentParam ("age", "Tape Age", 20.0),
        percentParam ("fbtone", "Repeat Tone", 0.0, -100.0, 100.0), percentParam ("splice", "Splice", 0.0), switchParam ("drythru", "Flat Dry Path", false), mixParam (60.0),
        modRateParam(), modDepthParam (0.0), duckSensParam(), duckPreParam(), duckPostParam(), percentParam ("spread", "Head Spread", 0.0),
    };
    addBlock<ThreeHeadLoop> (r, i);
}
} // namespace mr::delay
