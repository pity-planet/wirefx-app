// Tape cartridge machine with transistors, a constant motor and a record head on a slider.
// The older one with tubes stands in ValveSlide.cpp and is built in another way.
#include "SlideCircuit.h"
#include "Slider.h"

namespace mr::delay
{
namespace
{
constexpr double kTapeSpeed = 203.2; // mm/s

// --- electronics ----------------------------------------------------------------------
// The preamp, which the dry sound passes, runs at twice the rate. The record amplifier gets by
// with the host's: what it bends goes through the head, which hears little above 10 kHz.
struct Transistors
{
    using C = SlideCircuit;
    static constexpr double kHead = C::kHeadVolts, kOnset = C::kOnset;
    Net preamp, record, playback, output;
    C::Pots pots {}; C::Record recordPots {}; int volume = 0;
    Rails rail;

    bool prepare (double fs)
    {
        for (auto* n : { &preamp, &record, &playback, &output }) *n = Net();
        pots = C::preamp (preamp); recordPots = C::record (record); C::playback (playback); volume = C::output (output);
        rail.set (C::kPlaybackLow, C::kPlaybackHigh);
        return preamp.prepare (2 * fs) && record.prepare (fs) && playback.prepare (fs) && output.prepare (fs);
    }
    void clear() noexcept { for (auto* n : { &preamp, &record, &playback, &output }) n->reset(); rail.reset(); }
    void turn (double level, double repeats, double balance) noexcept
    {
        preamp.setPot (pots.record, level); preamp.setPot (pots.volume, balance); output.setPot (volume, balance);
        record.setPot (recordPots.level, level); record.setPot (recordPots.sustain, repeats);
    }
    double first (double volts) noexcept                  { return preamp.process (volts); }
    double second (double n, double echo) noexcept        { const double in[] { n, echo }; record.process (in); return magnetise (C::kFluxPerVolt * record.out()); }
    double play (double emf) noexcept                     { return rail.process (playback.process (emf)); }
    double mix (double n, double echo) noexcept           { const double in[] { n, echo }; output.process (in); return output.out(); }
};
class SlidingHead : public EchoBlock
{
public:
    enum Param { time, sustain, volume, record, note, wow, bass, treble, age, highcut, drythru, scale, mix, modrate, moddepth, ducksens, duckpre, duckpost, spread };
    using EchoBlock::EchoBlock;

private:
    using Machine = Transistors;
    struct Settings
    {
        double seconds = 0.38, repeats = 0.35, balance = 0.4, record = 0.5, wow = 0.25, age = 0.2, mix = 0.5, level = 0;
        double bass = 0, treble = 0, highcut = 0, scale = 1, spread = 0;
        double modRate = 1, modDepth = 0, duckSens = 0.5, duckPre = 0, duckPost = 0;
        bool flatDry = false;
    };

    Settings read() const noexcept
    {
        Settings s;
        s.seconds = 0.001 * timeMs (time, note);
        s.repeats = 0.1 * value (sustain); s.balance = 0.1 * value (volume); s.record = 0.1 * value (record);
        s.wow = share (wow); s.age = share (age); s.mix = share (mix); s.bass = value (bass); s.treble = value (treble);
        s.highcut = atMax (highcut) ? 0.0 : value (highcut); s.scale = share (scale); s.spread = share (spread); s.flatDry = on (drythru);
        s.modRate = value (modrate); s.modDepth = share (moddepth); s.duckSens = share (ducksens); s.duckPre = share (duckpre); s.duckPost = share (duckpost);
        return s;
    }

public:
    double tailSeconds() const noexcept override { const auto s = read(); return loopTail (s.seconds, 10.0 * s.repeats / Machine::kOnset); }

private:
    static constexpr double kDepth = 0.004;

    struct Channel
    {
        Machine parts;
        dsp::HalfBand<12> upIn { 0.02 }, downDry { 0.02 }; // together Pen::kLag samples
        Track track;
        Slider slider;
        Head head;
        Hiss hiss;
        Contact contact;
        HeadTone tone;
        Shelf bass { Shelf::Kind::low, 150.0 }, treble { Shelf::Kind::high, 2500.0 };
        Cut high { Cut::Kind::high };
    };

    void setup() override
    {
        const double fs = sampleRate();
        shape_.prepare (fs, HeadShape::Out::voltage);
        for (auto& c : ch_)
        {
            [[maybe_unused]] const bool ok = c.parts.prepare (fs); assert (ok);
            c.track.prepare (1.1 * fs); c.slider.prepare (fs); c.head.prepare (shape_); c.hiss.prepare (fs, HeadShape::Out::voltage); c.contact.prepare (fs);
            c.tone.prepare (fs, { 290.0, 1.5, 700.0, 1.5, 2850.0, 0.65 });
            c.bass.prepare (fs); c.treble.prepare (fs); c.high.prepare (fs);
        }
        wow_.prepare (fs, 0.8, { { 1.1, 0.35 }, { 8.6, 0.3 }, { 27.0, 0.15 } }); // drift, pinch roller, capstan
        for (auto* g : { &repeats_, &balance_, &record_ }) g->prepare (fs / kFilterStep, 12.0);
        for (auto* g : { &dry_, &wet_, &flat_ }) g->prepare (fs, 12.0);
        sweep_.prepare (fs); duck_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_)
        {
            c.parts.clear(); c.track.clear(); c.head.clear(); c.hiss.clear(); c.contact.clear(); c.tone.clear(); c.bass.clear(); c.treble.clear(); c.high.clear();
            for (auto* h : { &c.upIn, &c.downDry }) h->reset();
        }
        wow_.clear(); sweep_.clear(); duck_.reset(); gate_.reset(); count_ = 0;
    }
    void turn() noexcept { for (auto& c : ch_) c.parts.turn (record_.value(), repeats_.value(), balance_.value()); }
    void update (bool now) noexcept override
    {
        const Settings s = read();
        ch_[0].slider.to (s.seconds, now); ch_[1].slider.to (std::max (0.030, s.seconds * s.scale), now);
        repeats_.to (s.repeats, now); balance_.to (s.balance, now); record_.to (s.record, now); turn();
        wow_.set (Unsteady::dial (s.wow), now);
        for (auto& c : ch_)
        {
            c.contact.set (s.age, 0.0); c.hiss.set (-50.0 * (1.0 - s.age)); // 60 dB below 0 VU on a worn tape, much less on a fresh one
            c.bass.set (s.bass, now); c.treble.set (s.treble, now);
            c.high.set (s.highcut > 0.0 ? s.highcut : 20000.0, s.highcut > 0.0, now);
        }
        shape_.set (5.0 + 15.0 * s.age, 10.0, 3.0, kTapeSpeed);
        const double g = dsp::dbToGain (s.level);
        dry_.to (g * dryGain (s.mix), now); wet_.to (g * wetGain (s.mix), now); flat_.to (s.flatDry ? 1.0 : 0.0, now);
        sweep_.set (s.modRate, std::min (s.modDepth * kDepth, 0.1 * s.seconds), now);
        duck_.set (s.duckSens, s.duckPre, s.duckPost);
        apart_ = s.scale < 0.9999 || (s.spread > 0.0 && s.wow > 0.0);
        mirror_ = 1.0 - 2.0 * s.spread;                      // wow of the right side: opposite at 100 %
    }
    double machine (Channel& c, double x, double error, double pre, double post) noexcept
    {
        const double step = (1.0 + error) / sampleRate();
        c.track.advance (step, c.slider.next());             // the pen runs ahead of the playback head
        const double early = step * (shape_.lag() + Pen::kLag + 1.0) + sweep_.sine();
        c.contact.step (0.0, 0.0);
        const double echo = c.parts.play (Machine::kHead * (c.tone.process (c.head.process (shape_, c.track.play (0, -early))) * c.contact.gain() + c.hiss.next()));

        double a[2], n[2];
        c.upIn.up (kFullScaleVolts * x, a[0], a[1]);
        for (int k : { 0, 1 }) n[k] = c.parts.first (a[k]);
        const double live = c.downDry.down (n[0], n[1]);
        c.track.record (c.parts.second (Machine::C::kTrim * pre * live, echo));

        const double heard = c.high.process (c.treble.process (c.bass.process (echo)));
        const double flat = flat_.value(), dry = dry_.value();
        return c.parts.mix (dry * (1.0 - flat) * live, Machine::C::kWet * wet_.value() * post * heard) / kFullScaleVolts + flat * dry * x;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        if (gate_.step (l, r, n, apart_, tailSeconds() * sampleRate()))
        {
            const Slider own = ch_[1].slider;                // its place may differ by Time Scale
            ch_[1] = ch_[0]; ch_[1].slider = own;
        }
        const bool two = gate_.stereo();
        for (int i = 0; i < n; ++i)
        {
            if ((repeats_.moving() || balance_.moving() || record_.moving()) && --count_ <= 0) { count_ = kFilterStep; repeats_.next(); balance_.next(); record_.next(); turn(); }
            for (auto* g : { &dry_, &wet_, &flat_ }) g->next();
            sweep_.next();
            duck_.step (l[i], r[i]);
            const double pre = duck_.pre(), post = duck_.post(), error = wow_.next (1.0);
            const double a = machine (ch_[0], l[i], error, pre, post), b = two ? machine (ch_[1], r[i], error * mirror_, pre, post) : a;
            l[i] = (float) a; r[i] = (float) b;
        }
    }

    std::array<Channel, 2> ch_;
    HeadShape shape_;
    Unsteady wow_ { 0x41C64E6Du };
    Glide repeats_, balance_, record_, dry_, wet_, flat_;
    Sweep sweep_;
    Ducker duck_;
    StereoGate gate_;
    bool apart_ = false;
    double mirror_ = 1.0;
    int count_ = 0;
};

} // namespace

void addSlidingHead (Registry& r)
{
    EffectInfo i;
    i.id = "delay.slide"; i.name = "Sliding Head";
    i.reference = "Maestro Echoplex EP-3"; i.method = Method::circuit;
    i.note = "Preamp, record and playback amplifiers solved from the factory schematic; the playback amplifier is linear up to its rails. The FET is fitted to the printed voltages. "
             "The record amplifier loads the dry signal, which rounds its treble a little. Heads and tape are modelled, not solved: the first echo is as full as the sound itself, and each one after it is darker and thinner.";
    i.params = {
        timeParam ("time", "Echo Delay", 60.0, 800.0, 380.0), knobParam ("sustain", "Echo Sustain", 3.5), knobParam ("volume", "Echo Volume", 2.0), knobParam ("record", "Record Level", 5.0),
        noteParam(), percentParam ("wow", "Wow and Flutter", 40.0), decibelParam ("bass", "Bass", -12.0, 12.0, 0.0), decibelParam ("treble", "Treble", -12.0, 12.0, 0.0),
        percentParam ("age", "Tape Age", 20.0), highCutParam(), switchParam ("drythru", "Flat Dry Path", false), scaleParam(), mixParam (55.0),
        modRateParam(), modDepthParam (0.0), duckSensParam(), duckPreParam(), duckPostParam(), percentParam ("spread", "Spread", 0.0),
    };
    addBlock<SlidingHead> (r, i);
}
} // namespace mr::delay
