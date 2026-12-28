// Resonant filters with a cycle of their own or none at all: a chopper that reaches
// 100 Hz, seven resonances on their way through the spectrum, and one that stands still.
#include "FilterBlock.h"
#include "MotionDsp.h"

namespace mr::filter
{
namespace
{
// --- Pulse Filter --------------------------------------------------------------------
class PulseFilter : public FilterBlock
{
public:
    enum Param { frequency, q, speed, shape, mix, poles, type, level };
    explicit PulseFilter (const EffectInfo& i) : FilterBlock (i, 2) { glide (speed, 0.0); }
    // Sings by itself at the end of the knob: ten seconds stand for "without end".
    double tailSeconds() const noexcept override { return target (q) > 9.4 ? 10.0 : 0.05 + ringSeconds (20.0 * std::exp2 (std::max (kSpan * target (frequency) / 10.0 - 2.0, 0.0)), 1.0 / dampingOf (target (q))); }

    // Up to 9.5 the Q rises to 30 dB; from there the damping goes on below nothing.
    static double dampingOf (double knob) noexcept
    {
        constexpr double least = 0.0316, below = -0.04;
        return knob < 9.5 ? blendLog (1.6, least, knob / 9.5) : least + (below - least) * (knob - 9.5) / 0.5;
    }

protected:
    static constexpr double kSpan = 9.965784284662087;      // octaves from 20 Hz to 20 kHz
    static constexpr double kLimit = 0.9;       // of the regeneration, full scale: the filter sings at a quarter of full scale

    void start() override
    {
        for (auto& s : side_) s.over.setFactor (2);
        edge_ = 1.0 - std::exp (-1.0 / (0.0005 * rate()));
        lfo_.prepare (rate());
    }
    void clear() noexcept override { for (auto& s : side_) { s.over.reset(); s.first.reset(); s.second.reset(); } lfo_.reset(); sent_ = 0.0; started_ = false; }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }

    void control() noexcept override
    {
        static constexpr dsp::Lfo::Shape shapes[] { dsp::Lfo::Shape::rampUp, dsp::Lfo::Shape::rampDown, dsp::Lfo::Shape::triangle, dsp::Lfo::Shape::square };
        lfo_.setShape (shapes[selected (shape)]);
        lfo_.setRate (value (speed));
        for (int k = 0; k < kCount; ++k) from_[k] = to_[k];
        to_[centre] = value (frequency) / 10.0;
        to_[damping] = dampingOf (value (q));
        const int t = selected (type);
        to_[low]  = low_.toward (t == 0 || t == 3 ? 1.0 : 0.0, 4.0, tickRate(), fresh());
        to_[band] = band_.toward (t == 2 ? 1.0 : 0.0, 4.0, tickRate(), fresh());
        to_[high] = high_.toward (t == 1 || t == 3 ? 1.0 : 0.0, 4.0, tickRate(), fresh());
        to_[four] = four_.toward (selected (poles) == 1 ? 1.0 : 0.0, 4.0, tickRate(), fresh());
        if (fresh()) for (int k = 0; k < kCount; ++k) from_[k] = to_[k];
    }
    // The oscillator and its edges, once for both sides: tan (pi hz / fs) for every sample.
    void listen (const double*, const double*, int n) noexcept override
    {
        const double toAngle = kPi * 20.0 / (2.0 * rate());
        for (int i = 0; i < n; ++i)
        {
            const double wanted = lfo_.next();
            sent_ = started_ ? sent_ + edge_ * (wanted - sent_) : wanted;
            // Two octaves to each side of the set frequency, inside 20 Hz to 20 kHz.
            const double octaves = std::clamp (kSpan * at (centre, i) + 2.0 * sent_, 0.0, kSpan);
            const double g = std::tan (toAngle * std::exp2 (octaves));
            before_[i] = started_ ? g_ : g; angle_[i] = g_ = g;
            started_ = true;
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            const double d = at (damping, i), l = at (low, i), b = at (band, i), h = at (high, i), f = at (four, i);
            double g = before_[i];
            const double step = 0.5 * (angle_[i] - before_[i]);
            out[i] = s.over.process (in[i], [&] (double x)
            {
                g += step;
                const auto one = s.first.process (x, g, d, kLimit);
                const double two = l * one.low + b * one.band + h * one.high;
                if (f == 0.0) { s.second.reset(); return two; }
                // The second pair is maximally flat and has no regeneration to limit.
                const auto more = s.second.process (two, g);
                return two + f * (l * more.low + b * std::sqrt (2.0) * more.band + h * more.high - two);
            });
        }
    }

private:
    enum { centre, damping, low, band, high, four, kCount };
    double at (int k, int i) const noexcept { return from_[k] + (to_[k] - from_[k]) * (place() + i + 1) / kTick; }

    // Two poles without resonance, trapezoidal rule.
    struct FlatPair
    {
        double a = 0.0, b = 0.0;
        void reset() noexcept { a = b = 0.0; }
        SingingFilter::Out process (double x, double g) noexcept
        {
            constexpr double k = 1.4142135623730951;
            const double hp = (x - (g + k) * a - b) / (1.0 + g * (g + k)), bp = g * hp + a, lp = g * bp + b;
            a = g * hp + bp; b = g * bp + lp;
            return { lp, bp, hp };
        }
    };
    struct Side { dsp::Oversampler over; SingingFilter first; FlatPair second; };
    std::array<Side, 2> side_;
    dsp::Lfo lfo_;
    Ease low_, band_, high_, four_;
    double from_[kCount] {}, to_[kCount] {};
    double before_[kTick] {}, angle_[kTick] {};
    double edge_ = 1.0, sent_ = 0.0, g_ = 0.1;
    bool started_ = false;
};

// --- Seven Orbits ------------------------------------------------------------------------
class SevenOrbits : public FilterBlock
{
public:
    enum Param { frequency, q, speed, gain, mix, level };
    explicit SevenOrbits (const EffectInfo& i) : FilterBlock (i, 2) { glide (speed, 0.0); }
    double tailSeconds() const noexcept override { return 0.02 + ringSeconds (200.0 * shiftOf (target (frequency)), sharpness (target (q))); }

protected:
    static double shiftOf (double knob) noexcept { return std::exp2 (0.3 * (knob - 5.0)); }         // an octave and a half either way
    static double sharpness (double knob) noexcept { return blendLog (1.5, 25.0, knob / 10.0); }
    static constexpr int kFilters = 7, kLanes = 8;      // the eighth lane stays empty and rounds off the vectors
    void start() override { for (auto& s : side_) s.over.setFactor (2); }
    void clear() noexcept override
    {
        for (auto& s : side_) { s.a.fill (0.0); s.b.fill (0.0); s.over.reset(); }
        sweep_ = 0.5 / kFilters; pan_ = 0.0;        // all seven can be heard from the start
    }
    void follow() noexcept override {}
    bool paired() const noexcept override { return false; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }
    void control() noexcept override
    {
        if (! fresh())
        {
            const double step = value (speed) / tickRate();
            sweep_ += step; sweep_ -= std::floor (sweep_);
            pan_ += 0.618 * step; pan_ -= std::floor (pan_);
        }
        from_ = to_;
        // 200 Hz to 5 kHz in the middle of the Frequency control.
        const double shift = shiftOf (value (frequency)), sharp = sharpness (value (q));
        // Narrow filters let less through; 1.4142 makes up for the middle of the field.
        const double lift = 1.4142 * std::sqrt (sharp / 6.0) * dsp::dbToGain (value (gain));
        for (size_t k = 0; k < kFilters; ++k)
        {
            double p = sweep_ + (double) k / kFilters; p -= std::floor (p);
            const double angle = 0.25 * kPi * (1.0 + std::sin (2.0 * kPi * (pan_ + (double) k / kFilters)));
            const double weight = lift * (0.5 - 0.5 * std::cos (2.0 * kPi * p)) / sharp;
            to_.g[k] = std::tan (kPi * std::min (shift * blendLog (200.0, 5000.0, p) / rate(), 0.45));
            to_.weight[0][k] = weight * std::cos (angle);
            to_.weight[1][k] = weight * std::sin (angle);
            // A filter that starts over does so in silence, from the bottom at once.
            if (p < last_[k]) from_.g[k] = to_.g[k];
            last_[k] = p;
        }
        to_.damping = 1.0 / sharp;
        if (fresh()) from_ = to_;
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        const Row &w0 = from_.weight[(size_t) side], &w1 = to_.weight[(size_t) side];
        constexpr Rail limiter { 1.0, 0.7 };
        for (int i = 0; i < n; ++i)
        {
            const double t = (double) (place() + i + 1) / kTick, k = from_.damping + (to_.damping - from_.damping) * t, x = in[i];
            Row part;
            // Seven band-passes side by side: state-variable filters, trapezoidal rule.
            for (size_t f = 0; f < kLanes; ++f)
            {
                const double g = from_.g[f] + (to_.g[f] - from_.g[f]) * t;
                const double hp = (x - (g + k) * s.a[f] - s.b[f]) / (1.0 + g * (g + k)), bp = g * hp + s.a[f], lp = g * bp + s.b[f];
                s.a[f] = g * hp + bp; s.b[f] = g * bp + lp;
                part[f] = (w0[f] + (w1[f] - w0[f]) * t) * bp;
            }
            double sum = 0.0;
            for (double v : part) sum += v;
            out[i] = s.over.process (sum, [&limiter] (double v) { return limiter (v); });
        }
    }

private:
    using Row = std::array<double, kLanes>;
    struct Set { Row g {}; std::array<Row, 2> weight {}; double damping = 1.0; };
    struct Side { Row a {}, b {}; dsp::Oversampler over; };
    Set from_, to_;
    std::array<Side, 2> side_;
    double sweep_ = 0.0, pan_ = 0.0;
    Row last_ {};
};

// --- Parked Filter ---------------------------------------------------------------------------
class ParkedFilter : public FilterBlock
{
public:
    enum Param { frequency, q, gain, type, mix, level };
    explicit ParkedFilter (const EffectInfo& i) : FilterBlock (i) { glide (frequency, 20.0); }
    double tailSeconds() const noexcept override { return 0.02 + ringSeconds (centre (target (frequency)), sharpness (target (q))); }

protected:
    static double centre (double knob) noexcept { return blendLog (80.0, 6000.0, knob / 10.0); }
    static double sharpness (double knob) noexcept { return blendLog (0.7, 20.0, knob / 10.0); }
    void start() override { for (auto& f : side_) f.prepare (rate()); }
    void clear() noexcept override { for (auto& f : side_) f.reset(); }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }
    void control() noexcept override
    {
        outputs_.choose (selected (type), tickRate(), fresh());
        // Gain is the height of the resonance in all three positions, up to 24 dB. In LP and
        // HP the pass band lies below it by the Q.
        const double sharp = sharpness (value (q)), top = dsp::dbToGain (2.4 * value (gain)), pass = top / std::max (sharp, 1.0);
        const Shape s { centre (value (frequency)), sharp, pass * outputs_.low.value, top * outputs_.band.value, pass * outputs_.high.value, 0.0 };
        for (auto& f : side_) f.aim (s, fresh() ? 0 : kTick);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        SweptFilter& f = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = f.process (in[i]);
    }

private:
    std::array<SweptFilter, 2> side_;
    Outputs outputs_;
};
} // namespace

void addPulseFilter (Registry& r)
{
    EffectInfo i;
    i.id = "filter.lfo-pulse"; i.name = "Pulse Filter"; i.category = "Filter"; i.reference = "Electrix Filter Factory (LFO section)";
    i.method = Method::behavioural;
    i.note = "The rate up to 100 Hz, the four shapes, filter types, slopes and the self-oscillation are published; no drawing was found. The sweep of 4 octaves, the edges of half a millisecond "
             "and the limiter in the resonance are our own. Four poles stay stereo here, in the original they are mono.";
    i.params = { knob ("frequency", "Frequency", 5.0f), knob ("q", "Q", 5.0f), logDial ("speed", "Speed", Unit::hertz, 0.1f, 100.0f, 4.0f, true), choice ("shape", "Shape", { "Ramp Up", "Ramp Down", "Triangle", "Square" }, 1),
                 percent ("mix", "Mix", 100.0f), choice ("poles", "Poles", { "2", "4" }, 0), choice ("type", "Type", { "LP", "HP", "BP", "Notch" }, 0), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) };
    addBlock<PulseFilter> (r, i);
}

void addSevenOrbits (Registry& r)
{
    EffectInfo i;
    i.id = "filter.seven-orbits"; i.name = "Seven Orbits"; i.category = "Filter"; i.reference = "Line 6 Comet Trails";
    i.method = Method::behavioural;
    i.note = "Seven moving filters, their controls and the stereo field are published. Paths, fades, the range from 200 Hz to 5 kHz and the limiter are our own.";
    i.params = { knob ("frequency", "Frequency", 5.0f), knob ("q", "Q", 5.0f), logDial ("speed", "Speed", Unit::hertz, 0.02f, 8.0f, 0.3f, true), decibels ("gain", "Gain", 0.0f, 24.0f, 9.0f),
                 percent ("mix", "Mix", 80.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) };
    addBlock<SevenOrbits> (r, i);
}

void addParkedFilter (Registry& r)
{
    EffectInfo i;
    i.id = "filter.parked"; i.name = "Parked Filter"; i.category = "Filter"; i.reference = "Line 6 Q Filter";
    i.method = Method::behavioural;
    i.note = "Controls and filter types are published, ranges are our own: 80 Hz to 6 kHz, Q 0.7 to 20, up to 24 dB at the resonance. Mix below 100 % cuts notches beside the peak.";
    i.params = { knob ("frequency", "Frequency", 6.0f), knob ("q", "Q", 5.0f), knob ("gain", "Gain", 3.0f), choice ("filter", "Filter", { "LP", "BP", "HP" }, 1), percent ("mix", "Mix", 70.0f), decibels ("level", "Level", -24.0f, 12.0f, 4.0f) };
    addBlock<ParkedFilter> (r, i);
}
} // namespace mr::filter
