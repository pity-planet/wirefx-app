// Acoustic instruments out of electric ones and out of bridge pickups. Bodies come from
// BodyModes.h; corrections, voicings and amounts are our own.
#include "Attack.h"
#include "BodyModes.h"

namespace mr::filter::voicing
{
namespace
{
// Direct sound plus a body: the modes, and the dense field above them.
class BodySound
{
public:
    void prepare (double sampleRate, const Modes& modes) { bank_.prepare (sampleRate, modes, false); field_.prepare (sampleRate); }  // allocates
    void reset() noexcept { bank_.reset(); field_.reset(); }
    double process (double x, double top, double field) noexcept { return x + top * bank_.process (x) + field * field_.process (x); }
    // Power against the input for strings of a guitar, with `before` in front.
    template <typename Before>
    static double power (const Modes& modes, double top, double field, Before&& before)
    {
        const double close = typicalGain ([&] (double hz) { return before (hz) * (1.0 + top * responseOf (modes, hz, false)); }, 80.0, 700.0);
        const double dense = typicalGain ([&] (double hz) { return before (hz) * field * responseOf (highPass (DenseField::kFrom, 0.7071), hz); }, 80.0, 700.0);
        return close * close + dense * dense;
    }
private:
    ModeBank bank_;
    DenseField field_;
};

// --- Acoustic Recast ----------------------------------------------------------------------------
// How much the range of a pickup's resonance stands out against the middle of the
// spectrum, averaged over about half a second of playing.
class ResonanceSense
{
public:
    static constexpr double kMost = 8.0;                    // dB to be taken out
    void prepare (double sampleRate) noexcept
    {
        middle_.bandpass (sampleRate, 700.0, 0.7);
        for (auto& u : upper_) u.bandpass (sampleRate, 3300.0, 1.2);
        follow_ = 1.0 - std::exp (-1.0 / (0.5 * sampleRate));
        reset();
    }
    // Before the first note: as if half of the most had been measured, on a very faint signal.
    void reset() noexcept { middle_.reset(); for (auto& u : upper_) u.reset(); middlePower_ = 1.0e-10; upperPower_ = middlePower_ * std::pow (10.0, 0.1 * (kNone + 0.5 * kMost / kSlope)); }
    void process (double x) noexcept
    {
        const double m = middle_.process (x), u = upper_[1].process (upper_[0].process (x));
        if (m * m + u * u < 1.0e-8 && middlePower_ < 1.0e-6) return;    // silence teaches nothing
        middlePower_ += follow_ * (m * m - middlePower_);
        upperPower_ += follow_ * (u * u - upperPower_);
    }
    double removalDb() const noexcept { return std::clamp (kSlope * (10.0 * std::log10 ((upperPower_ + 1.0e-14) / (middlePower_ + 1.0e-14)) - kNone), 0.0, kMost); }
private:
    // Plucked strings alone show -16.7 dB, through a loaded single coil -13.9, through a
    // humbucker -12.4 and with the tone control closed -29: calculated with PickupModel.h.
    static constexpr double kNone = -17.0, kSlope = 1.6;
    dsp::Biquad middle_;
    std::array<dsp::Biquad, 2> upper_;
    double follow_ = 1.0, middlePower_ = 0.0, upperPower_ = 0.0;
};

class AcousticRecast final : public FilterBlock
{
public:
    enum Param { body, low, high, level };
    static constexpr double kTop = 3.0, kField = 0.5;       // at Body 100, against the direct sound
    explicit AcousticRecast (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.5; }

protected:
    void start() override
    {
        const Modes modes = modesOf (bodies::standard);
        loudness_.measure ([&] (double t) { return BodySound::power (modes, t * kTop, t * kField, [] (double) { return Complex (1.0); }); });
        for (auto& s : side_)
        {
            s.sense.prepare (rate()); s.body.prepare (rate(), modes);
            s.attack.prepare (rate(), 60.0); s.attack.setThreshold (-50.0);
            s.pickup.prepare (rate()); s.low.prepare (rate()); s.high.prepare (rate());
            s.source.highpass (rate(), 2500.0, 0.7071); s.strings.prepare (rate(), 5000.0, -20.0);
        }
    }
    void clear() noexcept override
    {
        for (auto& s : side_)
        {
            s.sense.reset(); s.body.reset(); s.attack.reset(); s.pickup.reset(); s.low.reset(); s.high.reset(); s.source.reset(); s.strings.reset();
        }
    }
    void follow() noexcept override { side_[1] = side_[0]; }        // same sizes: does not allocate
    Blend blend() const noexcept override { return { levelGain (value (level), 50.0) * loudness_.gain (value (body) / 100.0), 0.0 }; }
    void control() noexcept override
    {
        const int n = fresh() ? 0 : kTick;
        for (auto& s : side_)
        {
            s.pickup.aim (fitted (bell (3200.0, 0.9, -s.sense.removalDb()), rate()), n);
            if (! turning()) continue;
            s.low.aim (lowShelf (120.0, 0.7071, toneDb (value (low), 10.0)), n);
            s.high.aim (fitted (highShelf (4000.0, 0.7071, toneDb (value (high), 10.0)), rate()), n);
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            const double x = in[i], share = between (body, (double) (place() + i + 1) / kTick) / 100.0;
            s.sense.process (x);
            const double bright = s.strings.process (s.source.process (x)) * (0.3 + 0.7 * s.attack.process (x));
            out[i] = s.high.process (s.low.process (s.body.process (s.pickup.process (x) + bright, share * kTop, share * kField)));
        }
    }

private:
    struct Side { ResonanceSense sense; BodySound body; AttackSense attack; SweptFilter pickup, low, high; dsp::Biquad source; Exciter strings; };
    std::array<Side, 2> side_;
    EvenLoudness loudness_;
};

// --- Miked Body ------------------------------------------------------------------------------------
// Two parts in the level above -18 dBFS come out as one, over a knee of 8 dB.
class SoftCompressor
{
public:
    void prepare (double sampleRate) noexcept { meter_.prepare (sampleRate); down_ = 1.0 - std::exp (-1000.0 / (4.0 * sampleRate)); up_ = 1.0 - std::exp (-1000.0 / (120.0 * sampleRate)); reset(); }
    void reset() noexcept { meter_.reset(); cut_ = 0.0; }
    double process (double x) noexcept
    {
        const double over = 20.0 * std::log10 (meter_.process (x) + 1.0e-10) + 18.0;
        const double want = over <= -4.0 ? 0.0 : (over >= 4.0 ? 0.5 * over : (over + 4.0) * (over + 4.0) / 32.0);
        cut_ += (want > cut_ ? down_ : up_) * (want - cut_);
        return cut_ < 1.0e-6 ? x : x * std::exp (-0.11512925 * cut_);
    }
private:
    LevelMeter meter_;
    double down_ = 1.0, up_ = 1.0, cut_ = 0.0;              // cut_: dB
};

class MicVoice
{
public:
    enum Type { small, medium, bright, power, kTypes };
    static constexpr double kTop = 2.0, kField = 0.6;
    struct Plan { std::array<Shape, 4> section; int body = 0; bool squeezes = false; double level = 1.0; };
    struct Table { std::array<Modes, 3> body; std::array<Plan, kTypes> plan; };

    static Table table()
    {
        Table t;
        t.body = { modesOf (bodies::small), modesOf (bodies::standard), modesOf (bodies::jumbo) };
        // A bridge pickup glares near 1.8 kHz and lacks the air of a microphone.
        const Shape glare = bell (1800.0, 0.7, -5.0), air = highShelf (8000.0, 0.7071, 3.0);
        t.plan[small]  = { { glare, air, flat(), flat() }, 0, false, 1.0 };
        t.plan[medium] = { { glare, air, flat(), flat() }, 1, false, 1.0 };
        t.plan[bright] = { { glare, air, highShelf (5000.0, 0.7071, 4.0), lowShelf (150.0, 0.7071, -3.0) }, 1, false, 1.0 };
        t.plan[power]  = { { glare, air, lowShelf (150.0, 0.7071, 2.0), flat() }, 2, true, 1.0 };
        for (auto& p : t.plan)
            p.level = 1.0 / std::sqrt (BodySound::power (t.body[(size_t) p.body], kTop, kField, [&p] (double hz) { Complex h = 1.0; for (const auto& s : p.section) h *= responseOf (s, hz); return h; }));
        return t;
    }
    void prepare (double sampleRate, const Table& t)        // allocates
    {
        fs_ = sampleRate; table_ = &t;
        for (auto& f : section_) f.prepare (fs_);
        for (size_t i = 0; i < body_.size(); ++i) body_[i].prepare (fs_, t.body[i]);
        squeeze_.prepare (fs_);
    }
    void reset() noexcept { for (auto& f : section_) f.reset(); for (auto& b : body_) b.reset(); squeeze_.reset(); }
    void become (int type) noexcept
    {
        plan_ = &table_->plan[(size_t) type];
        for (size_t i = 0; i < section_.size(); ++i) section_[i].aim (fitted (plan_->section[i], fs_), 0);
    }
    double process (double x) noexcept
    {
        for (auto& f : section_) x = f.process (x);
        x = plan_->level * body_[(size_t) plan_->body].process (x, kTop, kField);
        return plan_->squeezes ? squeeze_.process (x) : x;
    }
private:
    double fs_ = 48000.0;
    const Table* table_ = nullptr;
    const Plan* plan_ = nullptr;
    std::array<SweptFilter, 4> section_;
    std::array<BodySound, 3> body_;
    SoftCompressor squeeze_;
};

class MikedBody final : public FilterBlock
{
public:
    enum Param { type, bass, middle, middleFreq, treble, presence, level };
    explicit MikedBody (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.5; }

protected:
    void start() override
    {
        table_ = MicVoice::table();
        for (auto& s : side_)
        {
            s.voice.prepare (rate());
            s.voice.both ([this] (MicVoice& v) { v.prepare (rate(), table_); });
            for (auto& f : s.tone) f.prepare (rate());
        }
    }
    void clear() noexcept override { for (auto& s : side_) { s.voice.reset(); for (auto& f : s.tone) f.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }        // same sizes: does not allocate
    Blend blend() const noexcept override { return { levelGain (value (level), 50.0), 0.0 }; }
    void control() noexcept override
    {
        const int n = fresh() ? 0 : kTick;
        for (auto& s : side_) s.voice.choose (selected (type), fresh());
        if (! turning()) return;
        const std::array<Shape, 4> tones {
            lowShelf (120.0, 0.7071, toneDb (value (bass), 12.0)), bell (value (middleFreq), 1.0, toneDb (value (middle), 12.0)),
            highShelf (3000.0, 0.7071, toneDb (value (treble), 12.0)), highShelf (8000.0, 0.7071, toneDb (value (presence), 12.0)) };
        for (size_t i = 0; i < tones.size(); ++i)
        {
            const Shape f = fitted (tones[i], rate());
            for (auto& s : side_) s.tone[i].aim (f, n);
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            double x = s.voice.process (in[i]);
            for (auto& f : s.tone) x = f.process (x);
            out[i] = x;
        }
    }

private:
    struct Side { Switched<MicVoice> voice; std::array<SweptFilter, 4> tone; };
    std::array<Side, 2> side_;
    MicVoice::Table table_;
};

// --- Body Blend ---------------------------------------------------------------------------------------
// The body without any direct sound, as loud as the pickup.
class LoneBody
{
public:
    enum Type { natural, wide, bright, kTypes };
    static constexpr double kField = 0.35;                  // against the top mode
    struct Plan { int body = 0; double modes = 1.0, level = 1.0; bool spreads = false; Shape top; };
    struct Table { std::array<Modes, 2> body; std::array<Plan, kTypes> plan; };

    static Table table()
    {
        Table t;
        t.body = { modesOf (bodies::standard), modesOf (bodies::dreadnought) };
        t.plan[natural] = { 0, 1.0, 1.0, false, flat() };
        t.plan[wide]    = { 1, dsp::dbToGain (3.0), 1.0, true, flat() };
        t.plan[bright]  = { 0, 1.0, 1.0, false, highShelf (6000.0, 0.7, 5.0) };
        for (auto& p : t.plan)
        {
            const Modes& m = t.body[(size_t) p.body];
            const double close = typicalGain ([&] (double hz) { return p.modes * responseOf (m, hz, true); }, 80.0, 700.0);
            const double dense = typicalGain ([&] (double hz) { return kField * responseOf (highPass (DenseField::kFrom, 0.7071), hz); }, 80.0, 700.0);
            p.level = 1.0 / std::hypot (close, dense);
        }
        return t;
    }
    void prepare (double sampleRate, const Table& t, int side)          // allocates
    {
        fs_ = sampleRate; table_ = &t; side_ = side;
        for (size_t i = 0; i < bank_.size(); ++i) bank_[i].prepare (fs_, t.body[i], true);
        field_.prepare (fs_); top_.prepare (fs_);
    }
    void reset() noexcept { for (auto& b : bank_) b.reset(); field_.reset(); top_.reset(); }
    void become (int type) noexcept
    {
        plan_ = &table_->plan[(size_t) type];
        top_.aim (fitted (plan_->top, fs_), 0);
        // Wide: two plate modes lean to each side. The power of the pair stays the same.
        constexpr double near = 1.3, far = 0.5568;          // near^2 + far^2 = 2
        const double a = ! plan_->spreads ? 1.0 : (side_ == 0 ? near : far), b = ! plan_->spreads ? 1.0 : (side_ == 0 ? far : near);
        weight_ = { 1.0, 1.0, a, b, a, b };
    }
    double process (double x) noexcept
    {
        return plan_->level * top_.process (plan_->modes * bank_[(size_t) plan_->body].process (x, weight_) + kField * field_.process (x));
    }
private:
    double fs_ = 48000.0;
    const Table* table_ = nullptr;
    const Plan* plan_ = nullptr;
    int side_ = 0;
    std::array<ModeBank, 2> bank_;
    std::array<double, kModes> weight_ {};
    DenseField field_;
    SweptFilter top_;
};

class BodyBlend final : public FilterBlock
{
public:
    enum Param { type, resonance, tone, level };
    explicit BodyBlend (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.5; }

protected:
    bool paired() const noexcept override { return false; }             // Wide differs between the sides
    void start() override
    {
        table_ = LoneBody::table();
        for (size_t k = 0; k < side_.size(); ++k)
        {
            side_[k].body.prepare (rate());
            side_[k].body.both ([&] (LoneBody& b) { b.prepare (rate(), table_, (int) k); });
            side_[k].low.prepare (rate()); side_[k].high.prepare (rate());
        }
    }
    void clear() noexcept override { for (auto& s : side_) { s.body.reset(); s.low.reset(); s.high.reset(); } }
    void follow() noexcept override {}                                  // both sides always run
    Blend blend() const noexcept override { return { levelGain (value (level), 50.0), 0.0 }; }
    void control() noexcept override
    {
        const int n = fresh() ? 0 : kTick;
        const double turn = 0.5 * kPi * value (resonance) / 100.0, lean = value (tone) / 50.0;
        for (auto& s : side_)
        {
            s.body.choose (selected (type), fresh());
            if (! turning()) continue;
            s.wet.aim (std::sin (turn), n); s.dry.aim (value (resonance) >= 100.0 ? 0.0 : std::cos (turn), n);
            s.low.aim (lowShelf (250.0, 0.7071, -4.0 * lean), n);
            s.high.aim (fitted (highShelf (2500.0, 0.7071, 8.0 * lean), rate()), n);
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.high.process (s.low.process (s.dry.next() * in[i] + s.wet.next() * s.body.process (in[i])));
    }

private:
    struct Side { Switched<LoneBody> body; Ramp wet, dry; SweptFilter low, high; };
    std::array<Side, 2> side_;
    LoneBody::Table table_;
};

// --- Acoustic Shimmer ------------------------------------------------------------------------------------
// The four guitars of the pedal the block follows. Its maker says in words what they are: a
// normal one, a bigger one, one with a more responsive attack, and the bright, direct sound
// of a bridge pickup. Everything beyond the words is ours.
class ShimmerVoice
{
public:
    enum Mode { standard, jumbo, enhanced, piezo, kModesOf };
    static constexpr double kTop = 3.0, kField = 0.5;       // at Body 10
    struct Plan { std::array<Shape, 2> section; int body = 0; double share = 1.0, snapDb = 0.0; EvenLoudness loudness; };
    struct Table { std::array<Modes, 2> body; std::array<Plan, kModesOf> plan; };
    static Shape correction() noexcept { return bell (3500.0, 1.0, -6.0); }     // takes the electric pickup's resonance out

    static Table table()
    {
        Table t;
        t.body = { modesOf (bodies::dreadnought), modesOf (bodies::jumbo) };
        const Shape pickup = correction();
        t.plan[standard] = { { pickup, flat() }, 0, 1.0, 0.0, {} };
        t.plan[jumbo]    = { { pickup, lowShelf (150.0, 0.7071, 3.0) }, 1, 1.0, 0.0, {} };
        t.plan[enhanced] = { { pickup, bell (2500.0, 0.8, 4.0) }, 0, 0.8, 5.0, {} };
        t.plan[piezo]    = { { bell (3500.0, 1.0, -3.0), bell (1800.0, 0.7, 5.0) }, 0, 0.35, 2.0, {} };
        for (auto& p : t.plan) p.loudness.measure ([&] (double at)
        {
            return BodySound::power (t.body[(size_t) p.body], at * p.share * kTop, at * p.share * kField, [&p] (double hz) { return responseOf (p.section[0], hz) * responseOf (p.section[1], hz); });
        });
        return t;
    }
    void prepare (double sampleRate, const Table& t)        // allocates
    {
        fs_ = sampleRate; table_ = &t;
        for (auto& f : section_) f.prepare (fs_);
        for (size_t i = 0; i < body_.size(); ++i) body_[i].prepare (fs_, t.body[i]);
    }
    void reset() noexcept { for (auto& f : section_) f.reset(); for (auto& b : body_) b.reset(); }
    void become (int mode) noexcept
    {
        plan_ = &table_->plan[(size_t) mode];
        for (size_t i = 0; i < section_.size(); ++i) section_[i].aim (fitted (plan_->section[i], fs_), 0);
        fresh_ = true;
    }
    void tune (double body, int samples) noexcept           // 0 to 1
    {
        if (plan_ == nullptr) return;
        const int n = fresh_ ? 0 : samples;
        fresh_ = false;
        share_.aim (body * plan_->share, n); level_.aim (plan_->loudness.gain (body), n);
    }
    double process (double x, double attack) noexcept
    {
        for (auto& f : section_) x = f.process (x);
        if (plan_->snapDb != 0.0) x *= std::exp (plan_->snapDb * 0.11512925 * attack);
        const double share = share_.next();
        return level_.next() * body_[(size_t) plan_->body].process (x, share * kTop, share * kField);
    }
private:
    double fs_ = 48000.0;
    const Table* table_ = nullptr;
    const Plan* plan_ = nullptr;
    std::array<SweptFilter, 2> section_;
    std::array<BodySound, 2> body_;
    Ramp share_, level_;
    bool fresh_ = true;
};

class AcousticShimmer final : public FilterBlock
{
public:
    enum Param { body, top, shimmer, level, mode };
    static constexpr double kSplit = 3000.0;                // only what lies above moves
    static constexpr double kDelayMs[2] { 6.0, 9.0 }, kSwingMs = 0.4, kRate = 0.7;
    explicit AcousticShimmer (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.5; }

protected:
    bool paired() const noexcept override { return false; }             // each side has its own delay
    void start() override
    {
        table_ = ShimmerVoice::table();
        for (auto& s : side_)
        {
            s.voice.prepare (rate());
            s.voice.both ([this] (ShimmerVoice& v) { v.prepare (rate(), table_); });
            s.attack.prepare (rate(), 40.0); s.attack.setThreshold (-50.0);
            s.pickup.prepare (rate()); s.pickup.aim (fitted (ShimmerVoice::correction(), rate()), 0);
            s.top.prepare (rate()); s.source.highpass (rate(), kSplit, 0.7071); s.harmonics.prepare (rate(), kSplit, -20.0);
            for (auto& f : s.below) f.lowpass (rate(), kSplit, 0.7071);
            for (auto& f : s.above) f.highpass (rate(), kSplit, 0.7071);
            s.line.prepare ((int) std::ceil (0.010 * rate()) + 4);
        }
    }
    void clear() noexcept override
    {
        phase_ = 0.0;
        for (auto& s : side_)
        {
            s.voice.reset(); s.attack.reset(); s.pickup.reset(); s.top.reset(); s.source.reset(); s.harmonics.reset(); s.line.reset();
            for (auto& f : s.below) f.reset();
            for (auto& f : s.above) f.reset();
        }
    }
    void follow() noexcept override {}
    Blend blend() const noexcept override { return { dsp::dbToGain (value (level)), 0.0 }; }
    void control() noexcept override
    {
        const int n = fresh() ? 0 : kTick;
        if (! fresh()) phase_ += kRate / tickRate();
        phase_ -= std::floor (phase_);
        const double swing = kSwingMs * std::sin (2.0 * kPi * phase_), share = value (shimmer) / 10.0;
        for (size_t k = 0; k < side_.size(); ++k)
        {
            Side& s = side_[k];
            s.time.aim (0.001 * rate() * (kDelayMs[k] + (k == 0 ? swing : -swing)), n);
            s.voice.choose (selected (mode), fresh());
            s.voice.both ([&] (ShimmerVoice& v) { v.tune (value (body) / 10.0, n); });
            if (! turning()) continue;
            // 10.8 dB far above the corner give 10 dB at 6 kHz.
            s.top.aim (fitted (highShelf (3000.0, 0.7071, 1.0772 * value (top)), rate()), n);
            s.extra.aim (value (top) / 10.0, n);
            s.moving.aim (share, n);
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            const double y = s.top.process (s.voice.process (in[i], s.attack.process (in[i]))) + s.extra.next() * s.harmonics.process (s.source.process (s.pickup.process (in[i])));
            // Fourth-order halves add up to a flat response with one phase for both.
            const double below = s.below[1].process (s.below[0].process (y)), above = s.above[1].process (s.above[0].process (y));
            s.line.push (above);
            const double moved = s.line.read (s.time.next());
            out[i] = below + above + s.moving.next() * (moved - above);
        }
    }

private:
    struct Side
    {
        Switched<ShimmerVoice> voice;
        AttackSense attack;
        SweptFilter pickup, top;                            // pickup: on the way to the harmonics
        dsp::Biquad source;
        Exciter harmonics;
        std::array<dsp::Biquad, 2> below, above;
        dsp::DelayLine line;
        Ramp time, extra, moving;                           // time in samples
    };
    std::array<Side, 2> side_;
    ShimmerVoice::Table table_;
    double phase_ = 0.0;
};

// --- Upright Recast ------------------------------------------------------------------------------------------
class UprightRecast final : public FilterBlock
{
public:
    enum Param { low, high, level, mix };
    static constexpr double kTop = 1.6, kKnock = 2.5, kField = 0.5;     // against the direct sound
    explicit UprightRecast (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.7; }

protected:
    void start() override
    {
        const Modes modes = uprightModes();
        const double all = typicalGain ([&] (double hz)
        {
            // The note's low-pass is on its way from 3 kHz to 900 Hz for most of a bass line.
            return responseOf (lowPass (3000.0, 0.7071), hz) * (responseOf (lowPass (1200.0, 0.6), hz) * (1.0 + kTop * responseOf (modes, hz, false)) + bridge (hz));
        }, 40.0, 400.0);
        makeUp_ = 1.0 / all;
        for (auto& s : side_)
        {
            s.onset.prepare (rate()); s.onset.setThreshold (-45.0);
            s.soft.prepare (rate(), 8.0); s.soft.setThreshold (-50.0);
            s.strings.prepare (rate()); s.strings.aim (fitted (lowPass (3000.0, 0.7071), rate()), 0);
            s.note.prepare (rate()); s.modes.prepare (rate(), modes, false); s.field.prepare (rate());
            for (size_t i = 0; i < 2; ++i) s.bridge[i].bandpass (rate(), kBridge[i].hz, kBridge[i].q);
            s.low.prepare (rate()); s.high.prepare (rate());
        }
    }
    void clear() noexcept override
    {
        for (auto& s : side_)
        {
            s.onset.reset(); s.soft.reset(); s.strings.reset(); s.note.reset(); s.modes.reset(); s.field.reset();
            for (auto& b : s.bridge) b.reset();
            s.low.reset(); s.high.reset(); s.age = kLong;
        }
    }
    void follow() noexcept override { side_[1] = side_[0]; }        // same sizes: does not allocate
    Blend blend() const noexcept override { const double g = levelGain (value (level), 50.0), m = value (mix) / 100.0; return { g * m * makeUp_, g * (1.0 - m) }; }
    void control() noexcept override
    {
        const int n = fresh() ? 0 : kTick;
        for (auto& s : side_)
        {
            // The upper partials of a gut or steel string on a big body die first.
            s.age = std::min (s.age + kTick / rate(), kLong);
            s.note.aim (lowPass (blendLog (3000.0, 900.0, std::min (1.0, s.age / 0.350)), 0.6), n);
            if (! turning()) continue;
            s.low.aim (lowShelf (100.0, 0.7071, (value (low) - 50.0) / 5.0), n);
            s.high.aim (fitted (highShelf (1000.0, 0.7071, (value (high) - 50.0) / 5.0), rate()), n);
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            const double x = in[i];
            if (s.onset.process (x)) s.age = 0.0;
            // The finger lets go slowly: the string itself comes in over 8 ms, while the
            // bridge answers at once with a knock.
            const double a = s.soft.process (x), plain = s.strings.process (x), string = s.note.process (plain * (1.0 - 0.85 * a));
            const double knock = (1.0 + kKnock * a) * (kBridge[0].gain * s.bridge[0].process (plain) + kBridge[1].gain * s.bridge[1].process (plain));
            out[i] = s.high.process (s.low.process (string + kTop * (s.modes.process (string) + knock) + kField * s.field.process (string)));
        }
    }

private:
    static constexpr double kLong = 10.0;                   // seconds; long after the note began
    static constexpr Mode kBridge[2] { { 480.0, 1.6, 0.6310 }, { 950.0, 1.4, 0.3981 } };    // -4 and -8 dB
    static Complex bridge (double hz) noexcept
    {
        Complex sum = 0.0;
        for (const auto& b : kBridge) sum += kTop * b.gain / Complex (1.0, b.q * (hz / b.hz - b.hz / hz));
        return sum;
    }
    struct Side
    {
        NoteWatch onset;
        AttackSense soft;
        SweptFilter strings, note, low, high;
        ModeBank modes;
        DenseField field;
        std::array<dsp::Biquad, 2> bridge;
        double age = kLong;                                 // seconds
    };
    std::array<Side, 2> side_;
    double makeUp_ = 1.0;
};
} // namespace

void addAcousticBodies (Registry& r)
{
    const char* const kBodies = "Bodies are resonances calculated from sizes of our own with a published model of a guitar's air and top; no recorded response is used. ";

    addBlock<AcousticRecast> (r, describe ("filter.acoustic-recast", "Acoustic Recast", "EQ", "BOSS GX-100 AC Guitar Simulator",
        std::string (kBodies) + "Has the published controls. Whether the original adapts to the pickup is not known; this one measures how far 2 to 5 kHz stands out and takes away up to 8 dB.", Method::behavioural,
        { percent ("body", "Body", 50.0f), tone ("low", "Low"), tone ("high", "High"), percent ("level", "Level", 50.0f) }));

    addBlock<MikedBody> (r, describe ("filter.acoustic-mic", "Miked Body", "EQ", "BOSS GT-100 / GT-1 Acoustic Processor",
        std::string (kBodies) + "Has the published controls and the range of Middle Freq. The maker only says small, plain, bright and powerful; sizes, curves and 12 dB either way are our own.", Method::behavioural,
        { choice ("type", "Type", { "Small", "Medium", "Bright", "Power" }, 1), tone ("bass", "Bass"), tone ("middle", "Middle"), logDial ("middleFreq", "Middle Freq", Unit::hertz, 20.0f, 10000.0f, 630.0f),
          tone ("treble", "Treble"), tone ("presence", "Presence"), percent ("level", "Level", 50.0f) }));

    addBlock<BodyBlend> (r, describe ("filter.body-blend", "Body Blend", "EQ", "BOSS GX-100 AC Resonance",
        std::string (kBodies) + "Has the published types and controls; what each type does is our own reading of its name. At Resonance 0 the input passes unchanged.", Method::behavioural,
        { choice ("type", "Type", { "Natural", "Wide", "Bright" }, 0), percent ("resonance", "Resonance", 40.0f), tone ("tone", "Tone"), percent ("level", "Level", 50.0f) }));

    addBlock<AcousticShimmer> (r, describe ("filter.acoustic-shimmer", "Acoustic Shimmer", "EQ", "Line 6 Acoustic Sim (release notes name the BOSS AC-2)",
        std::string (kBodies) + "Published are the control names and, for the pedal, what the four modes are in words: normal, bigger, more attack, direct pickup. Correction, curves and the moving upper range are our own; left and right hear different delays above 3 kHz.", Method::behavioural,
        { knob ("body", "Body", 5.0f), knob ("top", "Top", 5.0f), knob ("shimmer", "Shimmer", 3.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f), choice ("mode", "Mode", { "Standard", "Jumbo", "Enhanced", "Piezo" }, 0) }));

    addBlock<UprightRecast> (r, describe ("filter.upright-bass", "Upright Recast", "EQ", "BOSS GX-1B / ME-90B AC Bass",
        "The two lowest resonances meet the published averages of full-size double basses, the others are spread over the published ranges. Attack, decay and tone "
        "controls are our own; the maker names only Low, High and Level.", Method::behavioural,
        { percent ("low", "Low", 50.0f), percent ("high", "High", 50.0f), percent ("level", "Level", 50.0f), percent ("mix", "Mix", 100.0f) }));
}
} // namespace mr::filter::voicing
