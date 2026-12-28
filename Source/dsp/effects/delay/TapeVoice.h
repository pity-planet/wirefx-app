#pragma once
// Sound of a tape echo without a netlist: amplifier and tape curve, losses at the head,
// and a few equaliser sections fitted to what our own solved machine does.

#include "Tape.h"

namespace mr::delay
{
struct TapeTone
{
    double speed, spacing;              // mm/s, micrometres between head and tape
    double bias;                        // where the curve rests, in units of flux; makes even harmonics
    double liftHz, liftDb;              // shelf in front of the tape
    double bassHz;                      // two coupling capacitors, 0: none
    double bodyHz, bodyQ, bodyDb;       // broad peak behind the head
    double topHz, topQ;                 // low-pass behind the head
    double gainDb;                      // sets 1 kHz to 0 dB
    double peak;                        // largest gain at any frequency
};
// Fitted to the repeats of delay.valveslide, 40 Hz to 12 kHz within 0.4 dB: the bass of
// its small capacitors, the lift of its equaliser at 2 to 3 kHz, 1 % third and 3 %
// second harmonic at -18 dBFS.
constexpr TapeTone kTubeTone { 203.2, 5.0, 0.186, 1132.0, 1.71, 123.5, 5681.0, 0.303, 12.41, 14923.0, 0.543, -1.30, 1.357 };
// One plain head at 190 mm/s with the usual treble lift behind it.
constexpr TapeTone kPlainTone { 190.0, 5.0, 0.0, 4000.0, 3.0, 0.0, 6000.0, 0.5, 6.0, 0.0, 0.0, 0.0, 1.0 };

// The curve of the tape from a table: value and slope every 1/32, a cubic in between. It
// is four times as fast as the function and off by less than 1e-7.
class TapeCurve
{
public:
    TapeCurve() { for (size_t i = 0; i < knot_.size(); ++i) { const double x = (double) i / kSteps, k = 0.88622692545 * x; knot_[i] = { magnetise (x), std::exp (-k * k) / kSteps }; } }
    double operator() (double x) const noexcept
    {
        const double a = std::min (std::abs (x), kEnd - 1.0e-9) * kSteps;
        const auto i = (size_t) a;
        const double t = a - (double) i, u = 1.0 - t;
        const auto& p = knot_[i]; const auto& q = knot_[i + 1];
        return std::copysign (u * u * ((1.0 + 2.0 * t) * p.value + t * p.slope) + t * t * ((3.0 - 2.0 * t) * q.value - u * q.slope), x);
    }

private:
    static constexpr double kEnd = 6.0, kSteps = 32.0;
    struct Knot { double value = 0.0, slope = 0.0; };
    std::array<Knot, (size_t) (kEnd * kSteps) + 2> knot_ {};
};
inline const TapeCurve kTapeCurve;                   // built while the program loads

// The curve at twice the rate, about a resting point of its own. Only what the curve
// changes loses its mean value; the sound itself passes whole.
class Bender
{
public:
    Bender() { over_.setFactor (2); }
    void prepare (double fs, double bias) noexcept
    {
        bias_ = bias;
        rest_ = magnetise (bias); slope_ = std::exp (0.7853981634 * bias * bias); // the slope at rest becomes one
        block_ = 1.0 - std::exp (-2.0 * kPi * 15.0 / (2.0 * fs));
        clear();
    }
    void clear() noexcept { over_.reset(); drift_ = 0.0; wait_.fill (0.0); at_ = 0; }
    // At share 0 the sound only waits, without the resampler's phase at the top of the band.
    static double lag (double share) noexcept { return share == 0.0 ? 4.0 : Pen::kLag; }
    double process (double x, double share) noexcept
    {
        const double plain = wait_[at_];
        wait_[at_] = x; at_ = (at_ + 1) % wait_.size();
        if (share == 0.0) { over_.reset(); drift_ = 0.0; return plain; }
        return over_.process (x, [this, share] (double v) noexcept
        {
            const double e = (kTapeCurve (v + bias_) - rest_) * slope_ - v;
            drift_ += block_ * (e - drift_);
            return v + share * (e - drift_);
        });
    }

private:
    dsp::Oversampler over_;
    std::array<double, 4> wait_ {};
    size_t at_ = 0;
    double bias_ = 0.0, rest_ = 0.0, slope_ = 1.0, block_ = 0.0, drift_ = 0.0;
};

// Runs the filter of a HeadShape that never changes. Same result as Head; written so that
// both compilers turn it into vector code, which takes a third of the time.
class FixedHead
{
public:
    void prepare (const HeadShape& s)
    {
        taps_ = s.taps();
        h_.assign (s.coefficients(), s.coefficients() + taps_);
        x_.assign ((size_t) (2 * taps_), 0.0f); w_ = 0;
    }
    void clear() noexcept { std::fill (x_.begin(), x_.end(), 0.0f); w_ = 0; }
    double process (double flux) noexcept
    {
        x_[(size_t) w_] = x_[(size_t) (w_ + taps_)] = (float) flux;
        if (++w_ == taps_) w_ = 0;
        const float* x = x_.data() + w_; const float* h = h_.data();
        const int n = taps_;
        alignas (32) float sum[8] {}, part[8];
        for (int i = 0; i < n; i += 8)
        {
            for (int k = 0; k < 8; ++k) part[k] = x[i + k] * h[i + k];
            for (int k = 0; k < 8; ++k) sum[k] += part[k];
        }
        return (double) ((sum[0] + sum[1]) + (sum[2] + sum[3])) + (double) ((sum[4] + sum[5]) + (sum[6] + sum[7]));
    }

private:
    std::vector<float> x_ = std::vector<float> (16, 0.0f), h_ = std::vector<float> (8, 0.0f);
    int taps_ = 8, w_ = 0;
};

class TapeVoice
{
public:
    // `seconds`: the longest delay on this tape.
    void prepare (double fs, double seconds, const TapeTone& tone)
    {
        fs_ = fs; tone_ = tone;
        HeadShape shape;
        shape.prepare (fs, HeadShape::Out::flux);
        shape.set (tone.spacing, 10.0, 3.0, tone.speed);
        head_.prepare (shape);
        lag_ = shape.lag();
        plain_.assign ((size_t) lag_, 0.0f);
        track_.prepare (seconds * fs);
        pen_.prepare (fs, tone.bias);
        for (auto& b : bass_) b.set (fs, std::max (tone.bassHz, 1.0));
        if (tone.topHz > 0.0) top_.lowpass (fs, tone.topHz, tone.topQ);
        colour_.prepare (fs / kFilterStep, 15.0); gain_.prepare (fs, 15.0);
        clear();
    }
    void clear() noexcept
    {
        track_.clear(); head_.clear(); pen_.clear(); lift_.reset(); body_.reset(); top_.reset();
        for (auto& b : bass_) b.reset();
        std::fill (plain_.begin(), plain_.end(), 0.0f);
        at_ = 0; count_ = 0;
    }
    // `colour` 0: a clean echo, 1: the whole machine. `gainDb`: 10 puts 0 VU at -18 dBFS.
    void set (double colour, double gainDb, bool now) noexcept
    {
        colour_.to (colour, now); gain_.to (dsp::dbToGain (gainDb), now);
        tune();
    }
    // Samples by which a sound leaves later than its distance says.
    double lagSamples() const noexcept { return lag_ + Bender::lag (colour_.value()); }
    // What the curve takes from a sine of -18 dBFS, given back behind the loop.
    double makeUp() const noexcept     { const double a = 0.107 * gain_.target(); return 1.0 + colour_.target() * (a / magnetise (a) - 1.0); }
    double peak() const noexcept       { return 1.0 + (tone_.peak - 1.0) * colour_.target(); }

    void advance (double step, double ahead = 0.0) noexcept { track_.advance (step, ahead); }
    double play (double distance) noexcept
    {
        if (colour_.moving() && --count_ <= 0) { count_ = kFilterStep; colour_.next(); tune(); }
        const double c = colour_.value(), flux = track_.play (0, distance), g = 1.0 / gain_.next();
        const double plain = plain_[at_];
        plain_[at_] = (float) flux;
        if (++at_ == plain_.size()) at_ = 0;
        const double heard = head_.process (flux);
        if (c == 0.0) return g * plain;
        double y = body_.process (plain + c * (heard - plain)) * level_;
        if (tone_.bassHz > 0.0) for (auto& b : bass_) y -= c * b.low (y);
        if (tone_.topHz > 0.0) y += c * (top_.process (y) - y);
        return g * y;
    }
    void record (double x) noexcept
    {
        const double c = colour_.value();
        track_.record (pen_.process (gain_.value() * (c == 0.0 ? x : lift_.process (x)), c));
    }

private:
    void tune() noexcept
    {
        const double c = colour_.value();
        lift_.highShelf (fs_, tone_.liftHz, kButterworth, c * tone_.liftDb);
        body_.peak (fs_, tone_.bodyHz, tone_.bodyQ, c * tone_.bodyDb);
        level_ = dsp::dbToGain (c * tone_.gainDb);
    }
    TapeTone tone_ = kPlainTone;
    FixedHead head_;
    Track track_;
    Bender pen_;
    dsp::Biquad lift_, body_, top_;
    std::array<dsp::OnePole, 2> bass_;
    std::vector<float> plain_ = std::vector<float> (1, 0.0f); // the head's delay without its losses
    size_t at_ = 0;
    int count_ = 0, lag_ = 0;
    Glide colour_, gain_;
    double fs_ = 48000.0, level_ = 1.0;
};

// Something heavy that is pushed to a new place: it follows with a time constant, but no
// faster than `up` and `down` seconds per second, so nothing is read or written backwards.
class Carriage
{
public:
    void prepare (double fs, double ms, double up, double down) noexcept { ease_ = 1.0 - std::exp (-1000.0 / (ms * fs)); up_ = up / fs; down_ = -down / fs; }
    void to (double seconds, bool now) noexcept { target_ = seconds; if (now) at_ = seconds; }
    double next() noexcept
    {
        const double d = target_ - at_;
        if (std::abs (d) < 1.0e-9) at_ = target_; else at_ += std::clamp (ease_ * d, down_, up_);
        return at_;
    }

private:
    double at_ = 0.3, target_ = 0.3, ease_ = 1.0, up_ = 0.0, down_ = 0.0;
};
} // namespace mr::delay
