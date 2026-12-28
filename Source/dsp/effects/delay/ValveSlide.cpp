// Tape cartridge machine with tubes and a record head on a slider.
//
//   in -> input tube (twice the rate) -+-------------------------------------> mixer -> out
//                                      |                                         ^
//        22 to 24 kHz                  +-> record tube -> tape -> head -> two tubes
//                                              ^                             |
//                                              +---------- Repeats ----------+
//
// Nothing above 10 kHz ever came back from such a tape, so the whole loop runs at the lowest
// rate that holds that much. The grid of the last tube has no resistor to its cathode: loud
// repeats charge it, and the loop breathes with them.
#include "Slider.h"
#include "ValveCircuit.h"
#include "../reverb/Wires.h"

namespace mr::delay
{
namespace
{
class ValveSlidingHead : public EchoBlock
{
public:
    enum Param { time, repeats, balance, record, note, wow, trim, age, drythru, mix };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), value (repeats) / C::kOnset); }

private:
    using C = ValveCircuit;
    static constexpr double kTapeSpeed = 203.2;              // mm/s

    struct Channel
    {
        Net input, writer, reader, mixer;
        C::Pots pots {}; C::Record recordPots {}; int volume = 0;
        dsp::HalfBand<12> up { 0.02 }, down { 0.02 };
        reverb::wire::LowRate<1> loop;
        Track track;
        Slider slider;
        Head head;
        Hiss hiss;
        Contact contact;
        HeadTone tone;
        double echo = 0.0;

        bool prepare (double fs, const HeadShape& shape)
        {
            loop.prepare (fs, 22000.0);
            const double slow = loop.rate();
            for (auto* n : { &input, &writer, &reader, &mixer }) *n = Net();
            pots = C::preamp (input); recordPots = C::record (writer); C::playback (reader); volume = C::output (mixer);
            track.prepare (1.1 * slow); slider.prepare (slow); head.prepare (shape); hiss.prepare (slow, HeadShape::Out::voltage); contact.prepare (slow);
            tone.prepare (slow, { 145.0, 7.4, 700.0, 3.0, 6400.0, 0.36 });
            return input.prepare (2 * fs) && writer.prepare (slow) && reader.prepare (slow) && mixer.prepare (fs);
        }
        void clear() noexcept
        {
            for (auto* n : { &input, &writer, &reader, &mixer }) n->reset();
            up.reset(); down.reset(); loop.clear(); track.clear(); head.clear(); hiss.clear(); contact.clear(); tone.clear(); echo = 0.0;
        }
        void turn (double level, double again, double wet) noexcept
        {
            input.setPot (pots.record, level); input.setPot (pots.volume, wet); mixer.setPot (volume, wet);
            writer.setPot (recordPots.level, level); writer.setPot (recordPots.repeats, again);
        }
    };

    void setup() override
    {
        const double fs = sampleRate();
        { reverb::wire::LowRate<1> probe; probe.prepare (fs, 22000.0); slow_ = probe.rate(); late_ = probe.lag() / fs; }
        shape_.prepare (slow_, HeadShape::Out::voltage);
        for (auto& c : ch_) { [[maybe_unused]] const bool ok = c.prepare (fs, shape_); assert (ok); }
        // The rubber wheel, the flywheel behind it and the capstan of an older transport.
        wow_.prepare (fs, 1.0, { { 0.8, 0.45 }, { 5.9, 0.35 }, { 21.0, 0.12 } });
        for (auto* g : { &repeats_, &balance_, &record_ }) g->prepare (fs / kFilterStep, 12.0);
        for (auto* g : { &dry_, &wet_, &flat_ }) g->prepare (fs, 12.0);
    }
    void clear() noexcept override { for (auto& c : ch_) c.clear(); wow_.clear(); gate_.reset(); count_ = 0; }
    void turn() noexcept { for (auto& c : ch_) c.turn (record_.value(), repeats_.value(), balance_.value()); }
    void update (bool now) noexcept override
    {
        for (auto& c : ch_)
        {
            c.slider.to (0.001 * timeMs (time, note), now);
            c.contact.set (share (age), 0.0); c.hiss.set (-50.0 * (1.0 - share (age)));
        }
        repeats_.to (0.1 * value (repeats), now); balance_.to (0.1 * value (balance), now); record_.to (0.1 * value (record), now); turn();
        wow_.set (Unsteady::dial (share (wow)), now);
        shape_.set (5.0 + 15.0 * share (age), 10.0, 3.0, kTapeSpeed);
        const double g = dsp::dbToGain (value (trim));
        dry_.to (g * dryGain (share (mix)), now); wet_.to (g * wetGain (share (mix)), now); flat_.to (on (drythru) ? 1.0 : 0.0, now);
    }
    double machine (Channel& c, double x, double error) noexcept
    {
        double a[2], n[2];
        c.up.up (C::kGrid * kFullScaleVolts * x, a[0], a[1]);
        for (int k : { 0, 1 }) n[k] = c.input.process (a[k]);
        const double live = c.down.down (n[0], n[1]), echo = c.loop.next (0);
        float in;
        if (c.loop.feed ((float) live, in))
        {
            const double step = (1.0 + error) / slow_;
            c.track.advance (step, c.slider.next());         // the pen runs ahead of the playback head
            const double early = step * (shape_.lag() + 1.0) + late_ + 0.5 * Pen::kLag / sampleRate();
            c.contact.step (0.0, 0.0);
            const double heard = c.reader.process (C::kHeadVolts * (c.tone.process (c.head.process (shape_, c.track.play (0, -early))) * c.contact.gain() + c.hiss.next()));
            const double both[] { (double) in, heard };
            c.writer.process (both);
            c.track.record (magnetise (C::kFluxPerVolt * c.writer.out()));
            c.loop.give (0, (float) heard);
        }
        const double flat = flat_.value(), dry = dry_.value(), last[] { dry * (1.0 - flat) * live, C::kWet * wet_.value() * echo };
        c.mixer.process (last);
        return C::kBack * c.mixer.out() / kFullScaleVolts + flat * dry * x;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        if (gate_.step (l, r, n, false, tailSeconds() * sampleRate())) ch_[1] = ch_[0];
        const bool two = gate_.stereo();
        for (int i = 0; i < n; ++i)
        {
            if ((repeats_.moving() || balance_.moving() || record_.moving()) && --count_ <= 0) { count_ = kFilterStep; repeats_.next(); balance_.next(); record_.next(); turn(); }
            for (auto* g : { &dry_, &wet_, &flat_ }) g->next();
            const double error = wow_.next (1.0), a = machine (ch_[0], l[i], error), b = two ? machine (ch_[1], r[i], error) : a;
            l[i] = (float) a; r[i] = (float) b;
        }
    }

    std::array<Channel, 2> ch_;
    HeadShape shape_;
    Unsteady wow_ { 0x2545F491u };
    Glide repeats_, balance_, record_, dry_, wet_, flat_;
    StereoGate gate_;
    double slow_ = 24000.0, late_ = 0.0;                     // rate of the loop; what the way there and back takes, seconds
    int count_ = 0;
};
} // namespace

void addValveSlidingHead (Registry& r)
{
    EffectInfo i;
    i.id = "delay.valveslide"; i.name = "Valve Sliding Head";
    i.reference = "Maestro Echoplex, tube version (EP-1 / EP-2)"; i.method = Method::circuit;
    i.note = "Triode stages solved from factory schematics of the later tube version; no drawing of the first version was found. The first playback triode is linear. The loop runs at half the rate, which is all its tape can hold. "
             "Heads and tape are modelled, not solved; the onset of grid current is estimated.";
    i.params = {
        timeParam ("time", "Echo Delay", 60.0, 800.0, 330.0), knobParam ("repeats", "Echo Repeats", 3.5), knobParam ("balance", "Echo Balance", 4.5), knobParam ("record", "Record Level", 5.0),
        noteParam(), percentParam ("wow", "Wow and Flutter", 45.0), decibelParam ("trim", "Output Trim", -24.0, 12.0, -9.0), percentParam ("age", "Tape Age", 30.0),
        switchParam ("drythru", "Flat Dry Path", false), mixParam (50.0),
    };
    addBlock<ValveSlidingHead> (r, i);
}
} // namespace mr::delay
