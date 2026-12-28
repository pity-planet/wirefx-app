// Tape without a transport: the equalisation before and after, a magnetisation curve that
// remembers which way it came, and the head's lift and loss for three speeds.
#include "Desk.h"

namespace mr::drive
{
namespace
{
// First-order section and its exact inverse.
struct Corner
{
    double b0 = 1.0, b1 = 0.0, a1 = 0.0, x = 0.0, y = 0.0, back = 0.0, out = 0.0;
    void reset() noexcept { x = y = back = out = 0.0; }
    // (1 + s zero) / (1 + s pole), times in seconds.
    void set (double fs, double zero, double pole) noexcept
    {
        const double z = 2.0 * fs * zero, p = 2.0 * fs * pole, n = 1.0 / (1.0 + p);
        b0 = (1.0 + z) * n; b1 = (1.0 - z) * n; a1 = (1.0 - p) * n;
    }
    double forth (double in) noexcept { const double v = b0 * in + b1 * x - a1 * y; x = in; y = v; return v; }
    double undo (double in) noexcept  { const double v = (in + a1 * back - b1 * out) / b0; back = in; out = v; return v; }
};

struct FerricSide
{
    dsp::Oversampler over;
    Corner bottom, top;
    double lift = 1.0;                  // of the lowest frequencies, by the first corner
    double field = 0.0, curve = 0.0, stuck = 0.0;
    dsp::Biquad bump, loss;
    dsp::OnePole rest;
    dsp::Svf low, high;
    Ramp push, make, share, level, erase;
    dsp::OnePole gap;
    double loud = 0.0;
};

class Ferric : public Desk<FerricSide>
{
    enum { saturation, speed, texture, lowCut, highCut, level };
public:
    Ferric() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.ferric", "Ferric Drive", "Line 6 Reel Distorted",
                        "Published and followed: tape saturation without movement of the pitch, a Tape Speed that changes the filtering, and Texture as the amount of NAB equalisation around the saturation, which does nothing while Saturation is 0. "
                        "The NAB corners are the standard's: 50 Hz and 3180 Hz, 1770 Hz at 3.75 inches per second. The magnetisation follows a curve and sticks to it, after Jiles and Atherton without coupling between the domains. Head bump, treble loss, the highs that a loud passage erases again and 0 to 40 dB of drive with make-up are ours.",
                        { dial ("saturation", "Saturation", 0, 100, 40, mr::Unit::percent), picker ("speed", "Tape Speed", 1, { "3.75 ips", "7.5 ips", "15 ips" }), dial ("texture", "Texture", 0, 100, 50, mr::Unit::percent),
                          sweep ("low-cut", "Low Cut", 20, 500, 20), sweep ("high-cut", "High Cut", 1000, 20000, 20000), dial ("level", "Level", -24, 12, 0, mr::Unit::decibel) });
    }

private:
    static constexpr double kShape = 0.33, kHold = 0.22, kLoose = 0.72; // width of the curve, coercive field, share that does not stick

    // Slope one at rest, limit 3 kShape: Langevin's function of the field.
    static double langevin (double h) noexcept
    {
        const double x = h / kShape, xx = x * x;
        if (xx < 0.04) return h * (1.0 - xx * (1.0 / 15.0 - xx * (2.0 / 315.0)));
        return 3.0 * kShape * (1.0 / std::tanh (x) - 1.0 / x);
    }
    // One step of the field. What sticks runs after the curve, over a distance of kHold, and
    // only on the way towards it; the solution is exact for a curve that is straight within a step.
    static double magnetise (FerricSide& s, double field) noexcept
    {
        const double way = field - s.field, curve = langevin (field), last = s.curve;
        s.field = field; s.curve = curve;
        if ((0.5 * (curve + last) - s.stuck) * way > 0.0)
        {
            const double u = std::abs (way) / kHold, keep = std::exp (-u), mean = u > 1.0e-4 ? (1.0 - keep) / u : 1.0 - 0.5 * u;
            s.stuck = s.stuck * keep + curve - last * keep - (curve - last) * mean;
        }
        return kLoose * curve + (1.0 - kLoose) * s.stuck;
    }
    static double pushFor (double part) noexcept { return dsp::dbToGain (40.0 * part); }

    void setUp() override
    {
        // Make-up: keeps the fundamental of a tone at -18 dBFS where it is, at every Saturation.
        for (int i = 0; i <= kSteps; ++i)
        {
            FerricSide s;
            const double push = pushFor ((double) i / kSteps), peak = std::sqrt (2.0) * dsp::dbToGain (-18.0);
            double sum = 0.0;
            for (int n = 0; n < 3 * 256; ++n) { const double w = 2.0 * dsp::kPi * n / 256.0, m = magnetise (s, push * peak * std::sin (w)); if (n >= 512) sum += m * std::sin (w) / 128.0; }
            makeUp_[i] = peak / sum;
        }
        both ([this] (FerricSide& s) { s.over.setFactor (4); s.rest.set (rate(), 3.0); s.gap.set (rate(), 2600.0); });
        rise_ = 1.0 - std::exp (-1.0 / (0.004 * rate())); fall_ = 1.0 - std::exp (-1.0 / (0.060 * rate()));
    }
    void tune (bool now) noexcept override
    {
        const double part = value (saturation) / 100.0, at = part * kSteps, t = value (texture) / 100.0;
        const int i = std::min ((int) at, kSteps - 1), v = picked (speed);
        const double make = std::exp (dsp::lerp (std::log (makeUp_[i]), std::log (makeUp_[i + 1]), at - i));
        constexpr double time[3] { 90.0e-6, 50.0e-6, 50.0e-6 }, bump[3] { 40.0, 60.0, 100.0 }, loss[3] { 7000.0, 13000.0, 20000.0 };
        // Texture brings the corners in: the rise above 3180 Hz ends at 20 kHz, the one below 50 Hz at 10.
        constexpr double end = 1.0 / (2.0 * dsp::kPi * 20000.0), slow = 3180.0e-6, slower = 5.0 * slow;
        const double core = 4.0 * rate();
        both ([&] (FerricSide& s)
        {
            s.top.set (core, dsp::lerp (end, time[v], t), end);
            s.bottom.set (core, slow, dsp::lerp (slow, slower, t)); s.lift = dsp::lerp (1.0, slower / slow, t);
            s.push.to (pushFor (part), kInterval, now); s.make.to (make, kInterval, now); s.share.to (std::min (1.0, 20.0 * part), kInterval, now); s.level.to (dsp::dbToGain (value (level)), kInterval, now);
            s.bump.peak (rate(), bump[v], 0.9, 4.5); s.loss.lowpass (rate(), loss[v], 0.7071);
            // Self-erasure: a loud passage takes its own highs away again, the more the slower the tape.
            constexpr double weak[3] { 1.6, 1.1, 0.6 };
            if (now) s.loud = 0.0;
            const double field = s.push.value() * s.loud * weak[v];
            s.erase.to (field / (1.0 + field), kInterval, now);
            s.low.set (rate(), value (lowCut), 0.7071); s.high.set (rate(), value (highCut), 0.7071);
        });
        cutLow_ = std::clamp ((value (lowCut) - 20.0) / 2.0, 0.0, 1.0); cutHigh_ = std::clamp ((20000.0 - value (highCut)) / 500.0, 0.0, 1.0); // out of the way at their ends
    }
    void clear (FerricSide& s) noexcept override
    {
        s.over.reset(); s.bottom.reset(); s.top.reset(); s.field = s.curve = s.stuck = 0.0;
        s.bump.reset(); s.loss.reset(); s.gap.reset(); s.loud = 0.0; s.rest.reset(); s.low.reset(); s.high.reset();
    }
    double run (FerricSide& s, double x) noexcept override
    {
        const double push = s.push.next(), make = s.make.next(), share = s.share.next();
        double y = s.over.process (x, [&] (double v)
        {
            v = s.lift * s.bottom.forth (s.top.forth (v));
            const double m = make * magnetise (s, push * v);
            return s.top.undo (s.bottom.undo ((v + share * (m - v)) / s.lift));
        });
        const double now = std::abs (x);
        s.loud += (now > s.loud ? rise_ : fall_) * (now - s.loud);
        y = s.loss.process (s.bump.process (s.rest.high (y)));
        y -= s.erase.next() * s.gap.high (y);
        y += cutLow_ * (s.low.process (y).high - y);
        y += cutHigh_ * (s.high.process (y).low - y);
        return s.level.next() * y;
    }

    static constexpr int kSteps = 24;
    double makeUp_[kSteps + 1] {}, cutLow_ = 0.0, cutHigh_ = 0.0, rise_ = 0.01, fall_ = 0.001;
};
} // namespace

void addFerricDrive (Registry& r) { enter<Ferric> (r); }
} // namespace mr::drive
