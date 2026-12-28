// Worn Layers: every pass of the loop is a layer, an object with an age. With each further
// pass a layer grows darker, less steady and full of holes on its own account, until it has
// faded out. All layers hang on one transport, and two modifiers bend that transport.
#include "Parts.h"

namespace mr::grain
{
namespace
{
class WornLayers : public EchoBlock
{
public:
    enum Param { volume, layers, repeats, moda, stability, modb, typea, typeb, length, record, additive, erase, dry, level, note };
    enum Kind { off, smoothSpeed, steppedSpeed, trimmer, steppedTrimmer, dropper, scrambler, filter, swapper, stutter };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override
    {
        const double g = share (repeats);
        if (! on (record) && g > 0.99) return kLongestTail;
        return delay::loopTail (0.001 * timeMs (length, note) * 2.0, g);
    }

private:
    static constexpr int kLayers = 8;
    struct Layer
    {
        double from = 0.0, length = 0.0, gain = 0.0, target = 0.0, wow = 0.0, hole = 1.0, holeTo = 1.0, wear = 0.0;
        int age = 0, left = 0;
        std::array<dsp::OnePole, 4> dark;
    };
    struct Modifier
    {
        int kind = off, left = 0; double x = 0.0, gate = 1.0, soft = 0.01;
        std::array<int, 8> pattern {};
        std::array<dsp::Svf, 2> svf;
    };

    void setup() override
    {
        const double fs = sampleRate();
        tape_.prepare (fs, 74.0, true); meter_.prepare (fs); meter_.set (1.0, 90.0);
        for (auto* g : { &speed_, &loud_, &dry_ }) g->prepare (fs, 20.0);
        soft_ = 1.0 - std::exp (-1.0 / (0.012 * fs)); fadeStep_ = 1.0 / (0.004 * fs);
    }
    void clear() noexcept override
    {
        tape_.reset(); meter_.reset(); dice_.reset();
        for (auto& l : layer_) l = {};
        for (auto& m : mod_) { m.gate = 1.0; m.left = 0; for (auto& f : m.svf) f.reset(); }
        clock_ = place_ = old_ = 0.0; fade_ = 1.0; passFrom_ = 0.0; whole_ = true; stuck_ = false; stuckFrom_ = 0.0; stuckTo_ = 1.0; last_ = {};
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), n = std::max (64.0, 0.001 * timeMs (length, note) * fs);
        if (n != length_) { length_ = n; if (! now) { whole_ = false; } }
        writing_ = on (record); if (! writing_) whole_ = false;
        adding_ = on (additive); count_ = (int) std::lround (value (layers)); keep_ = share (repeats); worn_ = share (stability);
        loud_.to (value (volume) <= -59.9 ? 0.0 : 0.65 * dsp::dbToGain (value (volume) + value (level)), now);
        dry_.to (value (dry) <= -59.9 ? 0.0 : dsp::dbToGain (value (dry) + value (level)), now);

        double speed = 1.0; from_ = 0.0; to_ = 1.0;
        const int kinds[] { choice (typea), choice (typeb) };
        const double xs[] { 0.01 * value (moda), 0.01 * value (modb) };
        for (size_t k = 0; k < 2; ++k)
        {
            Modifier& m = mod_[k];
            if (m.kind != kinds[k]) { m.kind = kinds[k]; m.left = 0; for (auto& p : m.pattern) p = dice_.pick (8); if (m.kind != stutter) stuck_ = false; }
            const double x = m.x = xs[k], a = std::abs (x);
            m.soft = 1.0 - std::exp (-1.0 / ((x < 0.0 ? 0.018 : 0.0015) * fs));
            constexpr double steps[] { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0 };
            if (m.kind == smoothSpeed) speed *= 2.0 * x;
            if (m.kind == steppedSpeed) speed *= std::copysign (steps[(size_t) std::clamp ((int) std::lround (8.0 * a) - 1, 0, 7)], x);
            if (m.kind == trimmer || m.kind == steppedTrimmer)
            {
                const double part = std::exp2 (m.kind == trimmer ? -5.5 * a : -std::round (5.0 * a));
                if (x >= 0.0) to_ = std::min (to_, from_ + (to_ - from_) * part); else from_ = std::max (from_, to_ - (to_ - from_) * part);
            }
            if (m.kind == filter) for (auto& f : m.svf) f.set (fs, x < 0.0 ? 18000.0 * std::exp2 (-6.5 * a) : 20.0 * std::exp2 (7.0 * a), 1.3);
        }
        speed_.to (std::clamp (speed, -4.0, 4.0), now);
        if (on (erase)) for (auto& l : layer_) { l.target = 0.0; l.age = 1000; }
        level1();
    }
    void level1() noexcept
    {
        for (int k = 0; k < kLayers; ++k)
        {
            Layer& l = layer_[(size_t) k];
            const bool heard = k < count_ && l.length > 0.0 && l.age < 1000;
            l.target = heard ? std::pow (keep_, l.age) : 0.0;
            if (l.target < 1.0e-4) l.target = 0.0;
            l.wear = 1.0 - std::exp (-worn_ * (0.25 + 0.6 * l.age));
            const double cut = 400.0 + 18000.0 * std::pow (1.0 - l.wear, 1.9);
            for (auto& f : l.dark) f.set (sampleRate(), cut);
        }
    }
    void jump (double to) noexcept { if (fade_ >= 1.0) { old_ = place_; fade_ = 0.0; } place_ = to; }

    // End of a pass: what was just recorded becomes the newest layer, all others grow older.
    void turnOver() noexcept
    {
        const double now = tape_.now();
        if (whole_ && writing_)
        {
            for (size_t k = kLayers - 1; k > 0; --k) layer_[k] = layer_[k - 1];
            for (auto& l : layer_) { if (adding_) l.age = 1000; else if (l.age < 1000) ++l.age; }
            Layer& l = layer_[0]; l = {};
            l.length = now - passFrom_ - tape_.margin(); l.from = passFrom_; l.wow = dice_.unit();
        }
        else if (! writing_) for (auto& l : layer_) if (l.age < 1000) ++l.age;
        passFrom_ = now; whole_ = writing_;
        level1();
    }

    double bend (double in) noexcept     // what the modifiers do at this moment; returns the gate
    {
        double gate = 1.0;
        const int eighth = (int) (clock_ * 8.0);
        const bool step = eighth != eighth_;
        eighth_ = eighth;
        for (auto& m : mod_)
        {
            const double a = std::abs (m.x);
            switch (m.kind)
            {
                case dropper:
                    if (a < 0.01) { m.gate += m.soft * (1.0 - m.gate); break; }
                    if (--m.left <= 0)
                    {
                        const bool open = m.pattern[0] != 0;
                        m.pattern[0] = open ? 0 : 1;
                        const double ms = open ? (m.x < 0.0 ? 60.0 + 300.0 * dice_.unit() : 12.0 + 80.0 * dice_.unit()) : 25.0 + 900.0 * (1.0 - a) * (1.0 - a) * (0.3 + dice_.unit());
                        m.left = (int) (0.001 * ms * sampleRate());
                    }
                    m.gate += m.soft * ((m.pattern[0] != 0 ? 1.0 : 0.0) - m.gate);
                    break;
                case scrambler:
                    if (! step) break;
                    if (a > 0.01 && (m.x < 0.0 ? eighth < a * 8.0 : dice_.chance (a))) { jump ((m.x < 0.0 ? m.pattern[(size_t) (eighth & 7)] : dice_.pick (8)) * 0.125); m.left = 1; }
                    else if (m.left > 0) { m.left = 0; jump (clock_); }
                    break;
                case stutter:
                    if (! step || (eighth & 1)) break;
                    if (a > 0.01 && (m.x < 0.0 ? (eighth & 2) != 0 : dice_.chance (0.3 + 0.6 * a)))
                    {
                        if (stuck_) jump (clock_);
                        const double part = std::exp2 (-3.0 - 3.0 * a);
                        stuckFrom_ = std::min (place_, 1.0 - part); stuckTo_ = stuckFrom_ + part; stuck_ = true;
                    }
                    else if (stuck_) { stuck_ = false; jump (clock_); }
                    break;
                case swapper:
                {
                    const bool plays = in > dsp::dbToGain (-18.0 - 40.0 * a);
                    const double to = a < 0.01 ? 1.0 : (m.x > 0.0 ? (plays ? 0.0 : 1.0) : (plays ? 1.0 : 0.0));
                    m.gate += soft_ * (to - m.gate);
                    break;
                }
                default: m.gate += soft_ * (1.0 - m.gate); break;
            }
            gate *= m.gate;
        }
        return gate;
    }

    Pair readLayer (const Layer& l, double place, double sway) const noexcept
    {
        double p = (place - std::floor (place)) * l.length + sway;
        if (p < 0.0) p += l.length; else if (p >= l.length) p -= l.length;
        const Pair s = tape_.read (l.from + p);
        const double seam = std::min (0.25 * l.length, 0.004 * sampleRate()), over = p - l.length + seam;
        return over > 0.0 ? blend (s, tape_.read (l.from + p - l.length), rise (over / seam)) : s;
    }
    Pair playLayers() noexcept
    {
        Pair sum;
        const double fs = sampleRate();
        for (auto& l : layer_)
        {
            l.gain += soft_ * (l.target - l.gain);
            if (l.target == 0.0 && l.gain < 1.0e-5) { l.gain = 0.0; continue; }
            l.wow += 0.63 / fs; if (l.wow >= 1.0) l.wow -= 1.0;
            const double sway = l.wear < 1.0e-6 ? 0.0 : fs * l.wear * (0.0022 * std::sin (2.0 * kPi * l.wow) + 0.00011 * std::sin (2.0 * kPi * 11.0 * l.wow));
            Pair s = readLayer (l, place_, sway);
            if (fade_ < 1.0) s = blend (readLayer (l, old_, sway), s, rise (fade_));
            if (l.wear > 1.0e-6)
            {
                s = { l.dark[1].low (l.dark[0].low (s.l)), l.dark[3].low (l.dark[2].low (s.r)) };
                if (--l.left <= 0) { l.left = (int) ((0.05 + 0.25 * dice_.unit()) * fs); l.holeTo = dice_.chance (0.55 * l.wear) ? 0.05 + 0.5 * dice_.unit() : 1.0; }
                l.hole += soft_ * (l.holeTo - l.hole);
                const double hiss = 0.0016 * l.wear * l.wear;
                s = s * l.hole + Pair { hiss * dice_.both(), hiss * dice_.both() };
            }
            sum += s * l.gain;
        }
        return sum;
    }

    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const Pair in { l[i], r[i] };
            tape_.record (adding_ ? limit (in + last_ * keep_) : in, writing_);
            const double step = 1.0 / length_, speed = speed_.next() * step;
            clock_ += step;
            if (clock_ >= 1.0) { clock_ -= 1.0; turnOver(); }
            place_ += speed; old_ += speed;

            const double gate = bend (meter_.process (in.peak()));
            const double lo = stuck_ ? stuckFrom_ : from_, hi = stuck_ ? stuckTo_ : to_, span = std::max (1.0e-6, hi - lo);
            if (place_ >= hi || place_ < lo)
            {
                const double to = lo + (place_ - lo) - std::floor ((place_ - lo) / span) * span;
                if (span > 0.9999) { old_ += to - place_; place_ = to; } else jump (to);   // the full circle is seamless by itself
            }
            const Pair played = playLayers();
            if (fade_ < 1.0) fade_ = std::min (1.0, fade_ + fadeStep_);
            Pair wet = played * (gate * std::min (1.0, 12.0 * std::abs (speed * length_)));
            for (auto& m : mod_)
                if (m.kind == filter && std::abs (m.x) > 0.01)
                {
                    const auto a = m.svf[0].process (wet.l), b = m.svf[1].process (wet.r);
                    wet = m.x < 0.0 ? Pair { a.low, b.low } : Pair { a.high, b.high };
                }
            last_ = wet;
            const Pair out = limit (wet * loud_.next());
            const double d = dry_.next();
            l[i] = (float) (d * in.l + out.l); r[i] = (float) (d * in.r + out.r);
        }
    }

    Memory<int16_t> tape_;
    dsp::Envelope meter_;
    Dice dice_ { 0x2545F491u };
    std::array<Layer, kLayers> layer_;
    std::array<Modifier, 2> mod_;
    Glide speed_, loud_, dry_;
    Pair last_;
    double soft_ = 0.01, fadeStep_ = 0.01, length_ = 48000.0, clock_ = 0.0, place_ = 0.0, old_ = 0.0, fade_ = 1.0, passFrom_ = 0.0;
    double from_ = 0.0, to_ = 1.0, stuckFrom_ = 0.0, stuckTo_ = 1.0, keep_ = 0.7, worn_ = 0.3;
    int count_ = 4, eighth_ = -1;
    bool writing_ = true, adding_ = false, whole_ = true, stuck_ = false;
};
} // namespace

void addWornLayers (Registry& r)
{
    EffectInfo i;
    i.id = "grain.wornlayers"; i.name = "Worn Layers";
    i.reference = "Chase Bliss Blooper";
    i.note = "A loop of up to eight layers in which each layer wears out by its own age, with two modifiers at a time that bend its playback. "
             "Our own design after the published controls and modifiers. While Record is on every pass becomes a layer; switch it off to keep what is there.";
    const std::vector<std::string> kinds { "Off", "Smooth Speed", "Stepped Speed", "Trimmer", "Stepped Trimmer", "Dropper", "Scrambler", "Filter", "Swapper", "Stutter" };
    i.params = {
        decibelParam ("volume", "Volume", -60.0, 6.0, 0.0), ParamSpec { "layers", "Layers", Unit::none, 1.0f, 8.0f, 5.0f }, percentParam ("repeats", "Repeats", 75.0),
        percentParam ("moda", "Modifier A", 40.0, -100.0, 100.0), percentParam ("stability", "Wear", 45.0), percentParam ("modb", "Modifier B", 35.0, -100.0, 100.0),
        choiceParam ("typea", "Type A", kinds, WornLayers::scrambler), choiceParam ("typeb", "Type B", kinds, WornLayers::stutter),
        timeParam ("length", "Length", 100.0, 8000.0, 1000.0), switchParam ("record", "Record", true), switchParam ("additive", "Additive", false),
        switchParam ("erase", "Erase", false), decibelParam ("dry", "Dry", -60.0, 6.0, 0.0), levelParam(), noteParam(),
    };
    addGrain<WornLayers> (r, i);
}
} // namespace mr::grain
