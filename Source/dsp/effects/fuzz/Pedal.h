#pragma once
// What all blocks of the family share: the guitar in front of the pedal, smoothed
// controls, oversampling, and the extras behind it (equaliser, dry signal, trim).

#include "Net.h"
#include "../../core/CircuitEffect.h" // kFullScaleVolts
#include "../../core/Dsp.h"
#include "../../core/Effect.h"

#include <cstring>

namespace mr::fuzz
{
inline double fraction (double knob) noexcept { return std::clamp (knob * 0.1, 0.0, 1.0); }

// --- the guitar -----------------------------------------------------------------
// Low-impedance fuzzes draw their tone from the pickup. A recording made through a
// normal input already contains the pickup's own resonance, so this adds only the
// source impedance: with nothing connected behind it the signal passes unchanged.
//
//   in --[ k Rv ]------------------------------- jack       k: guitar volume
//   in --[ (1-k) Rv ]-- L -- R -- jack
//   the winding capacitance from the far side of L, and the cable from in, go to jack through Rd.
//
// Where the recorded resonance lies is not known: another pickup, cable or input puts it
// anywhere from 2.5 to 7 kHz. Taken out at one fixed place it left a hole of 20 dB there and lifted
// all above it, hiss first. Rd is the square root of L over C: the source then keeps the
// size it has at its resonance, and a low input takes the treble away and does not give it back. Behind a
// recording a coil of 2 to 3.2 H on 250 to 850 pF gives 4 to 8 kohm -15, -14 and -11 dB at 4, 5.6 and 8 kHz against 250 Hz (calculated,
// the middle of 96 cases); this gives -18, -18 and -17. Above that it is darker than a coil: 9 dB at 11 kHz, where a fuzz makes its own top.
class Guitar
{
public:
    enum Kind { singleCoil, wideCoil, buffered };

    // `undamped` leaves Rd out: for the blocks whose sound the player has approved as it is.
    void addTo (Net& n, bool undamped = false)
    {
        undamped_ = undamped;
        n.input ("in");
        track_ = n.variable ("in", "jack", 250.0e3);
        rest_  = n.variable ("in", "pt", 1.0);
        coil_  = n.L ("pt", "pr", 2.2);
        wire_  = n.variable ("pr", "jack", 6.5e3);
        const char* leg = undamped ? "jack" : "leg";
        self_  = n.C ("pt", leg, 110.0e-12);
        n.C ("in", leg, 500.0e-12);
        if (! undamped) damping_ = n.variable ("leg", "jack", 60.0e3);
        set (n, 10.0, singleCoil);
    }

    void set (Net& n, double volume, int kind) noexcept
    {
        struct Coil { double henries, ohms, farads, pot, damping; };
        static constexpr Coil coils[2] { { 2.2, 6.5e3, 110.0e-12, 250.0e3, 60.0e3 }, { 4.1, 12.0e3, 130.0e-12, 500.0e3, 80.0e3 } };
        share_ = circuit::taperFraction (Taper::audio, fraction (volume));
        if (kind == buffered)
        {
            n.setOhms (track_, 1.0e3);
            n.setOhms (rest_, 1.0e9);
            return;
        }
        const Coil& c = coils[std::clamp (kind, 0, 1)];
        n.setOhms (track_, std::max (share_ * c.pot, 1.0));
        n.setOhms (rest_, std::max ((1.0 - share_) * c.pot, 1.0));
        n.setHenries (coil_, c.henries);
        n.setOhms (wire_, c.ohms);
        n.setFarads (self_, c.farads);
        if (! undamped_) n.setOhms (damping_, c.damping);
    }

    // The part of the signal the volume control lets through.
    double share() const noexcept { return share_; }

private:
    int track_ = 0, rest_ = 0, coil_ = 0, wire_ = 0, self_ = 0, damping_ = 0;
    bool undamped_ = false;
    double share_ = 1.0;
};

// --- parameters -------------------------------------------------------------------
// `role` says who takes a control: the pedal itself for 0 and up, the wrapper below
// for the extras.
enum Extra { kLow = -1, kMid = -2, kHigh = -3, kDirect = -4, kBlend = -5, kTrim = -6 };

struct Knob
{
    int role = 0;
    ParamSpec spec;
};

inline Knob knob (int role, const char* id, const char* name, Unit unit, float low, float high, float def, float skew = 1.0f)
{
    Knob k;
    k.role = role;
    k.spec.id = id; k.spec.name = name; k.spec.unit = unit;
    k.spec.min = low; k.spec.max = high; k.spec.def = def; k.spec.skew = skew;
    return k;
}
inline Knob dial (int role, const char* id, const char* name, float def)    { return knob (role, id, name, Unit::none, 0.0f, 10.0f, def); }
inline Knob percent (int role, const char* id, const char* name, float def) { return knob (role, id, name, Unit::percent, 0.0f, 100.0f, def); }
inline Knob onOff (int role, const char* id, const char* name, float def)   { return knob (role, id, name, Unit::onOff, 0.0f, 1.0f, def); }
inline Knob inDb (int role, const char* id, const char* name, float low, float high, float def) { return knob (role, id, name, Unit::decibel, low, high, def); }
inline Knob choice (int role, const char* id, const char* name, std::vector<std::string> names, float def = 0.0f)
{
    Knob k = knob (role, id, name, Unit::choice, 0.0f, (float) names.size() - 1.0f, def);
    k.spec.choices = std::move (names);
    return k;
}
inline Knob lowBand()  { return inDb (kLow,  "low",  "Low",  -12.0f, 12.0f, 0.0f); }
inline Knob midBand()  { return inDb (kMid,  "mid",  "Mid",  -12.0f, 12.0f, 0.0f); }
inline Knob highBand() { return inDb (kHigh, "high", "High", -12.0f, 12.0f, 0.0f); }
inline Knob direct()   { return percent (kDirect, "direct", "Direct", 0.0f); }
inline Knob trim (float def)        { return inDb (kTrim, "trim", "Output Trim", -12.0f, 24.0f, def); }
inline Knob guitarVolume (int role) { return dial (role, "guitar", "Guitar Volume", 10.0f); }
inline Knob pickup (int role)       { return choice (role, "pickup", "Pickup", { "Single coil", "Wide coil", "Buffered" }); }

// Lets the tests look at voltages inside a circuit.
struct Inspect
{
    virtual ~Inspect() = default;
    virtual int  numNets() noexcept = 0;
    virtual Net& net (int index) noexcept = 0;
    virtual long long failures() noexcept = 0;
};

// Oversampling that brings every host rate to about the same internal rate.
inline int factorFor (double sampleRate, int at48k) noexcept
{
    return std::max (2, sampleRate > 150.0e3 ? at48k / 4 : (sampleRate > 70.0e3 ? at48k / 2 : at48k));
}

// --- the wrapper --------------------------------------------------------------------
// A Voice is one channel of the pedal in volts:
//     void   prepare (double rate);              may allocate
//     void   control (int role, double value);   in the units of the ParamSpec
//     void   reset();                            operating point for the present controls
//     double tick (double volts);
//     int numNets(); Net& net (int);
//     static constexpr int kOversampling;        at 44.1 and 48 kHz
//     static constexpr double kTail;             seconds
// A voice without a circuit works in full-scale units instead of volts and splits its
// work: before() and after() run at the host rate, tick() oversampled. It is prepared
// with prepare (rate, hostRate).
template <class Voice>
concept Digital = requires (Voice& v) { v.before (0.0); v.after (0.0); };

// A voice with
//     static constexpr bool kSilentSwitches = true;
// throws its switches in silence, as the drives do: fade out, all dials at their new places, the
// circuit at its new resting point, fade in.
template <class Voice>
concept SilentSwitches = requires { Voice::kSilentSwitches; };

template <class Voice>
class Pedal : public Effect, public Inspect
{
public:
    explicit Pedal (const std::vector<Knob>& knobs)
    {
        for (const auto& k : knobs)
        {
            roles_.push_back (k.role);
            steps_.push_back (k.spec.unit == Unit::choice || k.spec.unit == Unit::onOff);
            smooth_.emplace_back().snap (k.spec.def);
        }
    }

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        const int factor = factorFor (sampleRate, Voice::kOversampling);
        for (auto& c : channels_) { c.over.setFactor (factor); c.dry.setFactor (factor); }
        if constexpr (Digital<Voice>) channels_[0].voice.prepare (sampleRate * factor, sampleRate);
        else channels_[0].voice.prepare (sampleRate * factor);
        for (auto& s : smooth_) s.prepare (sampleRate / kInterval, 12.0);
        for (auto* g : { &trim_, &wet_, &direct_ }) g->prepare (sampleRate, 5.0);
        prepared_ = true;
        applyAll();
        channels_[0].voice.reset();
        channels_[1] = channels_[0];
        reset();
    }

    void reset() noexcept override
    {
        if (! prepared_) return;
        for (auto& s : smooth_) s.snap (s.target());
        applyAll();
        for (auto* g : { &trim_, &wet_, &direct_ }) g->snap (g->target());
        channels_[0].reset();
        counter_ = kInterval; alike_ = 0;
        split_ = false; switching_ = false; fade_ = 1.0; still_ = 0;
    }

    void setParameter (int index, float value) noexcept override
    {
        auto& s = smooth_[(size_t) index];
        if constexpr (SilentSwitches<Voice>)
            if (prepared_ && steps_[(size_t) index]) { if (s.target() != (double) value) { s.set (value); switching_ = true; } return; }
        if (steps_[(size_t) index]) { if (s.target() != (double) value) { s.snap (value); if (prepared_) apply (index, value); } }
        else s.set (value);
    }

    void process (Block& b) noexcept override
    {
        if (! prepared_) return;
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        if (! same && ! split_) { channels_[1] = channels_[0]; split_ = true; }

        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0) { counter_ = kInterval; glide(); }
            double wet = wet_.next() * trim_.next();
            const double dry = direct_.next();
            if constexpr (SilentSwitches<Voice>) if (switching_ || fade_ < 1.0) wet *= silence();
            const float l = run (channels_[0], b.left[i], wet, dry);
            b.right[i] = split_ ? run (channels_[1], b.right[i], wet, dry) : l;
            b.left[i] = l;
        }
        if (split_)
        {
            // Back to one circuit once both sides have been the same for a while and
            // their memories have run together.
            const float apart = b.numSamples > 0 ? std::abs (b.left[b.numSamples - 1] - b.right[b.numSamples - 1]) : 1.0f;
            alike_ = same && apart < 1.0e-7f ? alike_ + b.numSamples : 0;
            if (alike_ > (int) fs_) { split_ = false; alike_ = 0; }
        }
    }

    double tailSeconds() const noexcept override { return Voice::kTail; }

    int numNets() noexcept override { if constexpr (Digital<Voice>) return 0; else return channels_[0].voice.numNets(); }
    Net& net (int index) noexcept override
    {
        if constexpr (Digital<Voice>) { (void) index; return none_; }
        else return channels_[0].voice.net (index);
    }
    long long failures() noexcept override
    {
        long long sum = 0;
        if constexpr (! Digital<Voice>)
            for (auto& c : channels_) for (int n = 0; n < c.voice.numNets(); ++n) sum += c.voice.net (n).stats().failures + c.voice.net (n).stats().nonFinite;
        return sum;
    }

private:
    static constexpr int kInterval = 32;

    struct Channel
    {
        Voice voice;
        dsp::Oversampler over, dry;
        std::array<dsp::Biquad, 3> bands;
        void reset() noexcept { voice.reset(); over.reset(); dry.reset(); for (auto& b : bands) b.reset(); }
    };

    float run (Channel& c, float x, double wet, double dry) noexcept
    {
        double y;
        if constexpr (Digital<Voice>) y = c.voice.after (c.over.process (c.voice.before (x), [&c] (double v) { return c.voice.tick (v); }));
        else y = c.over.process (x * kFullScaleVolts, [&c] (double v) { return c.voice.tick (v); }) * (1.0 / kFullScaleVolts);
        for (size_t n = 0; n < 3; ++n) if (bandDb_[n] != 0.0) y = c.bands[n].process (y);
        y *= wet;
        // The dry signal takes the same filters, so that it stays in step with the rest.
        if (dry > 1.0e-9) y += dry * c.dry.process (x, [] (double v) { return v; });
        // The resampler leaves something like 1e-25 behind, and what a high-pass makes of
        // that is too small for a float.
        return std::abs (y) < 1.0e-30 ? 0.0f : (float) y;
    }

    void apply (int index, double value) noexcept
    {
        const int role = roles_[(size_t) index];
        switch (role)
        {
            case kLow: case kMid: case kHigh: setBand (-1 - role, value); break;
            case kDirect: direct_.set (value * 0.01); break;
            case kBlend:  wet_.set (std::sin (0.5 * dsp::kPi * value * 0.01)); direct_.set (value >= 100.0 ? 0.0 : std::cos (0.5 * dsp::kPi * value * 0.01)); break;
            case kTrim:   trim_.set (dsp::dbToGain (value)); break;
            default:
                channels_[0].voice.control (role, value);
                if (split_) channels_[1].voice.control (role, value);
        }
    }
    void applyAll() noexcept { for (size_t i = 0; i < smooth_.size(); ++i) apply ((int) i, smooth_[i].target()); }
    double silence() noexcept
    {
        if (switching_ && fade_ > 0.0) { fade_ = std::max (0.0, fade_ - 1.0 / (0.004 * fs_)); still_ = (int) (0.004 * fs_); }
        else if (switching_)
        {
            switching_ = false;
            for (auto& s : smooth_) s.snap (s.target());
            applyAll();
            for (auto& c : channels_) c.voice.reset();
        }
        else if (still_ > 0) --still_;                       // the string comes in at any point of its wave: let that pass
        else fade_ = std::min (1.0, fade_ + 1.0 / (0.008 * fs_));
        return fade_ * fade_ * (3.0 - 2.0 * fade_);
    }
    void glide() noexcept    { if (switching_) return; for (size_t i = 0; i < smooth_.size(); ++i) if (smooth_[i].moving()) apply ((int) i, smooth_[i].next()); }

    void setBand (int band, double db) noexcept
    {
        bandDb_[(size_t) band] = std::abs (db) < 1.0e-3 ? 0.0 : db;
        for (auto& c : channels_)
        {
            auto& f = c.bands[(size_t) band];
            if (band == 0) f.lowShelf (fs_, 120.0, 0.707, db);
            else if (band == 1) f.peak (fs_, 700.0, 0.7, db);
            else f.highShelf (fs_, 3200.0, 0.707, db);
        }
    }

    double fs_ = 48000.0;
    int counter_ = 0, alike_ = 0, still_ = 0;
    double fade_ = 1.0;
    bool split_ = false, prepared_ = false, switching_ = false;
    std::array<Channel, 2> channels_;
    Net none_;
    std::array<double, 3> bandDb_ {};
    std::vector<int> roles_;
    std::vector<bool> steps_;
    std::vector<dsp::Smoother> smooth_;
    dsp::Smoother trim_ = one(), wet_ = one(), direct_;

    static dsp::Smoother one() noexcept { dsp::Smoother s; s.snap (1.0); return s; }
};

// Adds a block made of `Voice` to the registry.
template <class Voice>
void addPedal (Registry& r, Method method, const char* id, const char* name, const char* reference, const char* note, std::vector<Knob> knobs)
{
    EffectInfo i;
    i.id = id; i.name = name; i.category = "Fuzz"; i.reference = reference; i.note = note; i.method = method;
    for (const auto& k : knobs) i.params.push_back (k.spec);
    r.add ({ std::move (i), [knobs = std::move (knobs)] { return std::make_unique<Pedal<Voice>> (knobs); } });
}
} // namespace mr::fuzz
