// Compressor pedals that came after the first ones: two sustainers, two lamps and a valve pair, a studio limiter in a box.
#include "DynamicsDsp.h"
#include "ThreadPedals.h"
#include "TiltLight.h"

namespace mr::dynamics
{
namespace
{
class MiddleThread final : public PedalBlock<BufferedModel>
{
public:
    enum Param { level, attack, sustain, tone, mix };
    explicit MiddleThread (const EffectInfo& info) : PedalBlock (info, { 4, mix, tone, 1500.0, 5.0 }) {}
protected:
    void control (BufferedModel& m, int index, double x) noexcept override
    {
        if (index == level) m.setLevel (BufferedModel::slope (0.1 * x)); else if (index == attack) m.setAttack (0.1 * x); else if (index == sustain) m.setSustain (0.1 * x);
    }
};

class OpenClamp final : public PedalBlock<TrimmedModel>
{
public:
    enum Param { sustain, level, attack, clip, tone, mix };
    explicit OpenClamp (const EffectInfo& info) : PedalBlock (info, { 4, mix, tone, 1500.0, 10.0 }) {}
protected:
    void control (TrimmedModel& m, int index, double x) noexcept override
    {
        if (index == level) m.setLevel (0.1 * x); else if (index == attack) m.setAttack (0.1 * x); else if (index == sustain) m.setSustain (0.1 * x); else if (index == clip) m.setClip (0.1 * x);
    }
};

class LevelLight final : public PedalBlock<TiltLight>
{
public:
    enum Param { volume, comp, eq, mix };
    explicit LevelLight (const EffectInfo& info) : PedalBlock (info, { 2, mix, -1, 1500.0, 0.0 }) {}
protected:
    void control (TiltLight& m, int index, double x) noexcept override
    {
        if (index == volume) m.setVolume (BufferedModel::slope (0.1 * x)); else if (index == comp) m.setComp (0.1 * x); else if (index == eq) m.setTilt (1.0 - 0.1 * x);
    }
};

// --- Two Lights ---------------------------------------------------------------------------
// Two valve stages with a photocell between them, and a choice of what shines on it. A light-emitting diode is there at
// once; the filament of a lamp has to get warm, gives little light until it is, and then a lot.
class ValveLight
{
public:
    void prepare (double rate) noexcept
    {
        rate_ = rate; first_.set (rate, 12.0); second_.set (rate, 18.0); warm_.set (rate, 26000.0); cell_ = top_ = heat_ = slow_ = 0.0;
        catch_ = pole (0.0008); drop_ = pole (0.030); times();
    }
    void reset() noexcept { first_.reset(); second_.reset(); warm_.reset(); cell_ = top_ = heat_ = slow_ = 0.0; }
    void setPre (double gain) noexcept    { pre_ = gain; }
    void setPost (double gain) noexcept   { post_ = gain; }
    void setCompress (double c) noexcept  { sense_ = c; }
    void setLamp (bool lamp) noexcept     { lamp_ = lamp; times(); }
    void setSquash (bool squash) noexcept { squash_ = squash; times(); }
    double tick (double volts) noexcept
    {
        const double a = first_.high (valve (pre_ * volts, 1.9, 0.10)), b = a / (1.0 + cell_), y = second_.high (valve (1.6 * b, 2.6, 0.07));
        const double level = std::abs (y); top_ += (level > top_ ? catch_ : drop_) * (level - top_);
        // The first volt of the driver goes into the junction or into cold wire.
        const double drive = std::max (sense_ * top_ - 0.35, 0.0);
        double light;
        if (lamp_) { heat_ += (drive > heat_ ? heatUp_ : coolDown_) * (drive - heat_); const double h = std::min (heat_, 3.0); light = 0.9 * h * h * h / (0.6 + h * h) * 1.5; }
        else       { slow_ += (drive > slow_ ? rise_ : fall_) * (drive - slow_); light = std::min (slow_, 4.0); }
        const double goal = 4.5 * light;
        cell_ += (goal > cell_ ? open_ : close_ * (0.3 + cell_) / (1.3 + cell_)) * (goal - cell_);
        return post_ * warm_.low (y);
    }
    double reduction() const noexcept { return 8.685889638 * std::log1p (cell_); }
private:
    double pole (double seconds) const noexcept { return 1.0 - std::exp (-1.0 / (seconds * rate_)); }
    void times() noexcept
    {
        rise_ = pole (squash_ ? 0.0012 : 0.012); fall_ = pole (squash_ ? 0.050 : 0.120); heatUp_ = pole (squash_ ? 0.018 : 0.060); coolDown_ = pole (squash_ ? 0.110 : 0.200);
        open_ = pole (0.003); close_ = pole (0.060);
    }
    // One half of a 12AX7 with its own current as a brake: it runs out of current on one side long before the grid draws some on the other.
    static double valve (double x, double room, double lean) noexcept { const double t = std::tanh (x / room + lean); return room * (t - std::tanh (lean)) * (1.0 + lean * lean); }
    dsp::OnePole first_, second_, warm_;
    double rate_ = 96000.0, pre_ = 1.0, post_ = 1.0, sense_ = 1.0, catch_ = 1.0, drop_ = 1.0, rise_ = 1.0, fall_ = 1.0, heatUp_ = 1.0, coolDown_ = 1.0, open_ = 1.0, close_ = 1.0;
    double cell_ = 0.0, top_ = 0.0, heat_ = 0.0, slow_ = 0.0;
    bool lamp_ = false, squash_ = false;
};

class TwoLights final : public PedalBlock<ValveLight>
{
public:
    enum Param { pre, compress, post, attack, light, mix };
    explicit TwoLights (const EffectInfo& info) : PedalBlock (info, { 4, mix, -1, 1500.0, 0.0 }) {}
protected:
    void control (ValveLight& m, int index, double x) noexcept override
    {
        if (index == pre) m.setPre (dsp::dbToGain (-12.0 + 3.0 * x)); else if (index == post) m.setPost (x < 0.01 ? 0.0 : dsp::dbToGain (-24.0 + 3.6 * x));
        else if (index == compress) m.setCompress (x < 0.01 ? 0.0 : 0.35 * std::pow (26.0, 0.1 * x)); else if (index == attack) m.setSquash (x > 0.5); else if (index == light) m.setLamp (x > 0.5);
    }
};

// --- Twin River -------------------------------------------------------------------------------
// The studio limiter's loop with the knobs of a pedal. A transistor shorts the signal; what comes out beyond a
// threshold opens it further. With x = k (out - T) as the short, the output is in / (1 + x). At ten dB of reduction
// that is a ratio of 1 + (k T + 2.16) / 3.16, so the two numbers of the maker's manual (19 % and 3.5 % more
// output for twice the input) fix k T at both ends of the Ratio knob.
class TwinRiverModel
{
public:
    void prepare (double rate) noexcept { rate_ = rate; in_.set (rate, 5.0); out_.set (rate, 5.0); reset(); }
    void reset() noexcept { in_.reset(); out_.reset(); hold_ = 0.0; }
    void setDry (double gain) noexcept    { dry_ = gain; }
    void setOut (double gain) noexcept    { level_ = gain; }
    void setIn (double gain) noexcept     { drive_ = gain; }
    void setRatio (double p) noexcept
    {
        const double ratio = 4.0 * std::pow (5.0, p); loop_ = (ratio - 1.0) * 3.1623 - 2.1623; start_ = 0.155 / (1.0 + 2.1623 / loop_); slope_ = loop_ / start_;
    }
    void setAttack (double p) noexcept    { fill_ = 1.0 - std::exp (-1.0 / (2.0e-3 * std::pow (0.01, p) * rate_)); }
    void setRelease (double p) noexcept   { empty_ = std::exp (-1.0 / (1.2 * std::pow (0.04, p) * rate_)); }
    void setSupply (double volts) noexcept { room_ = 0.42 * volts - 0.6; }
    double tick (double volts) noexcept
    {
        const double pre = drive_ * in_.high (volts), a = room (pre);
        // The loop is faster than a step with the quickest attack: output and charge are found together.
        hold_ *= empty_;
        double y = a / (1.0 + hold_); const double e = std::abs (a);
        if (slope_ * (std::abs (y) - start_) > hold_)
        {
            // x = hold + fill (k (e / (1 + x) - T) - hold), a parabola in 1 + x
            const double b = 1.0 + hold_ * (1.0 - fill_) - fill_ * slope_ * start_, c = fill_ * slope_ * e;
            hold_ = std::max (hold_, std::min (0.5 * (b + std::sqrt (b * b + 4.0 * c)) - 1.0, 79.0)); y = a / (1.0 + hold_);
        }
        // Little is left across the short, and what is there bends it.
        y *= 1.0 - 0.32 * y * y * hold_ / (1.0 + hold_);
        return dry_ * volts + level_ * out_.high (y);
    }
    double reduction() const noexcept { return 8.685889638 * std::log1p (hold_); }
private:
    // Transistors in class A: the lower half-wave runs out a little earlier.
    double room (double x) const noexcept { const double r = x > 0.0 ? room_ : 0.88 * room_, a = std::abs (x) / r; return a < 0.5 ? x : std::copysign (r * (0.5 + 0.5 * std::tanh ((a - 0.5) / 0.5)), x); }
    dsp::OnePole in_, out_;
    double rate_ = 192000.0, dry_ = 0.0, level_ = 1.0, drive_ = 1.0, loop_ = 7.3, start_ = 0.5, slope_ = 14.0, fill_ = 1.0, empty_ = 1.0, room_ = 7.0, hold_ = 0.0;
};

class TwinRiver final : public PedalBlock<TwinRiverModel>
{
public:
    enum Param { dry, out, in, ratio, attack, release, supply, mix };
    explicit TwinRiver (const EffectInfo& info) : PedalBlock (info, { 4, mix, -1, 1500.0, 0.0 }) {}
protected:
    void control (TwinRiverModel& m, int index, double x) noexcept override
    {
        switch (index)
        {
            case dry:     m.setDry (x < 0.01 ? 0.0 : dsp::dbToGain (-30.0 + 3.6 * x)); break;
            case out:     m.setOut (x < 0.01 ? 0.0 : dsp::dbToGain (-12.0 + 4.2 * x)); break;
            case in:      m.setIn (dsp::dbToGain (-20.0 + 4.2 * x)); break;
            case ratio:   m.setRatio (0.1 * x); break;
            case attack:  m.setAttack (0.1 * x); break;
            case release: m.setRelease (0.1 * x); break;
            default:      m.setSupply (x > 0.5 ? 18.0 : 9.0); break;
        }
    }
};
} // namespace

void addLaterPedals (Registry& r)
{
    const auto tone = [] { return linear ("tone", "Tone", Unit::decibel, -6.0f, 6.0f, 0.0f); };
    {
        EffectInfo i;
        i.id = "dynamics.buffered-sustain"; i.name = "Middle Thread"; i.reference = "BOSS CS-2 Compression Sustainer"; i.method = Method::circuit;
        i.note = "Solved from the maker's drawing: the pad in front of the transconductance amplifier, the treble taken back behind its buffer, both detector transistors, the 10 uF and all three pots. "
                 "The followers are ideal, the amplifier is a tanh cell without the chip's spread, the room of the splitter is worked out from the bias, and the electronic bypass is left out. Tone and Mix are additions; a fixed 5 dB follows the circuit.";
        i.params = { knob ("level", "Level", 8.0f), knob ("attack", "Attack", 5.0f), knob ("sustain", "Sustain", 5.0f), tone(), mixParam() };
        addBlock<MiddleThread> (r, i);
    }
    {
        EffectInfo i;
        i.id = "dynamics.trimmed-squash"; i.name = "Open Clamp"; i.reference = "Keeley 4-Knob Compressor"; i.method = Method::circuit;
        i.note = "Solved from the values of a published redrawing: the network that Clip opens in front of the transconductance amplifier, both detector transistors, the 10 uF and the way back that Attack sets. "
                 "The followers are ideal, the amplifier is a tanh cell with matched inputs. Clip lets less in the further it is turned, for loud pickups. Tone and Mix are additions; a fixed 10 dB follows the circuit.";
        i.params = { knob ("sustain", "Sustain", 5.0f), knob ("level", "Level", 6.5f), knob ("attack", "Attack", 2.0f), knob ("clip", "Clipping", 2.0f), tone(), mixParam() };
        addBlock<OpenClamp> (r, i);
    }
    {
        EffectInfo i;
        i.id = "dynamics.photo-tilt"; i.name = "Level Light"; i.reference = "Diamond Compressor CPR-1"; i.method = Method::circuit;
        i.note = "Solved from the values of a published redrawing: the divider with the photocell, the amplifier whose gain Comp sets, both detector transistors, the lamp's capacitor and the tilt round 900 Hz. "
                 "The photocell has the curve and the speeds of its data sheet; no two are alike. The followers are ideal. Mix is an addition.";
        i.params = { knob ("volume", "Volume", 7.5f), knob ("comp", "Comp", 5.0f), knob ("eq", "EQ", 5.0f), mixParam() };
        addBlock<LevelLight> (r, i);
    }
    {
        EffectInfo i;
        i.id = "dynamics.valve-lights"; i.name = "Two Lights"; i.reference = "Electro-Harmonix Black Finger"; i.method = Method::behavioural;
        i.note = "The later one with two valves, after its data sheet: Pre-Gain, Compress and Post-Gain, a switch between a light-emitting diode and a lamp in front of the photocell, and one for the attack. "
                 "No circuit is published: how fast each light is, how the filament gathers heat, and how the valves bend are ours. The sustainer of the seventies, without valves, is not in here. Mix is an addition.";
        i.params = { knob ("pre", "Pre-Gain", 5.0f), knob ("compress", "Compress", 5.0f), knob ("post", "Post-Gain", 8.5f), choices ("attack", "Attack", { "Normal", "Squash" }, 0), choices ("light", "Light", { "LED", "Lamp" }, 0), mixParam() };
        addBlock<TwoLights> (r, i);
    }
    {
        EffectInfo i;
        i.id = "dynamics.fet-parallel"; i.name = "Twin River"; i.reference = "Origin Effects Cali76 Compact Deluxe"; i.method = Method::behavioural;
        i.note = "A feedback limiter with a transistor as the short, set to the maker's own figures: 19 % more output for twice the input at the lowest ratio, 3.5 % at the highest, a threshold that moves along, and a preamp that clips on 9 or 18 volts. "
                 "Attack and Release get faster clockwise, as on the pedal. The circuit is not published: attack of 2 ms to 20 us, release of 1.2 s to 50 ms and the colour of the parts are ours. A strong guitar gets to 25 or 30 dB of reduction here; the manual names 38 as the most. Mix is an addition.";
        i.params = { knob ("dry", "Dry", 0.0f), knob ("out", "Out", 5.0f), knob ("in", "In", 5.0f), knob ("ratio", "Ratio", 3.0f), knob ("attack", "Attack", 4.0f), knob ("release", "Release", 6.0f), choices ("supply", "Supply", { "9 V", "18 V" }, 1), mixParam() };
        addBlock<TwinRiver> (r, i);
    }
}
} // namespace mr::dynamics
