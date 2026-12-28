#include "PathShapes.h"

#include "Tubes.h"

namespace mr::amp::path
{
void Curve::build (const std::function<double (double)>& f, double scale)
{
    scale_ = scale; inverse_ = 1.0 / scale;
    cells_.assign (2 * kCells, {});
    for (int side = 0; side < 2; ++side)
    {
        const double sign = side == 0 ? 1.0 : -1.0;
        const auto slopeAt = [&] (double u) { const double d = 1.0e-5 * std::max (u, kFirst); return (f (sign * (u + d) * scale) - f (sign * (u - d) * scale)) / (2.0 * d); };
        double sum = 0.0;
        for (int i = 0; i < kInner; ++i)
        {
            const auto edge = [] (int n) { return n <= 0 ? 0.0 : std::ldexp (1.0 + ((n - 1) % kPerOctave) / (double) kPerOctave, (n - 1) / kPerOctave - kDown); };
            const double u = edge (i), w = edge (i + 1) - u, y = f (sign * u * scale), z = f (sign * (u + w) * scale), s = slopeAt (u) * w, e = slopeAt (u + w) * w;
            Cell& c = cells_[(size_t) (side * kCells + i)];
            c.y = y; c.a = s; c.b = 3.0 * (z - y) - 2.0 * s - e; c.c = 2.0 * (y - z) + s + e;
            const double width = w * scale;
            c.steep = 1.0 / width;
            c.area[0] = sum; c.area[1] = width * c.y; c.area[2] = width * c.a / 2.0; c.area[3] = width * c.b / 3.0; c.area[4] = width * c.c / 4.0;
            sum += c.area[1] + c.area[2] + c.area[3] + c.area[4];
        }
        Cell& last = cells_[(size_t) (side * kCells + kInner)];
        last = {};
        last.y = f (sign * kEnd * scale); last.area[0] = sum; last.area[1] = last.y * scale;
    }
}

double ceilingCurve (double x, double up, double down, double knee, double bend) noexcept
{
    const double limit = x < 0.0 ? down : up, a = std::abs (x), straight = knee * limit, rest = limit - straight;
    if (a <= straight) return x;
    const double t = std::min (1.0, (a - straight) / (bend * rest));
    return std::copysign (limit - rest * std::pow (1.0 - t, bend), x);
}

double diodeCurve (double x, double volts, double at) noexcept
{
    constexpr double thermal = 0.0453;                                  // 1N4148: 1.752 times 25.85 mV
    const double k = (at - volts) / std::sinh (volts / thermal), u = std::abs (x) * (1.0 + k / thermal);
    double y = std::min (u, thermal * std::asinh (u / k));
    for (int i = 0; i < 30; ++i)
    {
        const double e = std::exp (y / thermal), step = (y + 0.5 * k * (e - 1.0 / e) - u) / (1.0 + 0.5 * k / thermal * (e + 1.0 / e));
        y -= step;
        if (std::abs (step) < 1.0e-14) break;
    }
    return std::copysign (y, x);
}

double bipolarCurve (double x, double volts, double ratio, double degeneration) noexcept
{
    // Current i against its value at rest: ln (1 + i) + r i = v / 25.85 mV, r the voltage across the emitter resistor.
    const double unit = volts / ratio, v = x / unit * (1.0 + degeneration);
    double z = v < 0.0 ? v + degeneration * (1.0 - std::exp (std::min (0.0, v + degeneration))) : std::log1p (v / (1.0 + degeneration));
    for (int i = 0; i < 40; ++i)
    {
        const double e = std::exp (z), step = (z + degeneration * (e - 1.0) - v) / (1.0 + degeneration * e);
        z -= step;
        if (std::abs (step) < 1.0e-14) break;
    }
    return unit * ceilingCurve (std::expm1 (z), ratio, 2.0, 0.6, 2.0);
}

// --- tube stage --------------------------------------------------------------------------------
namespace
{
constexpr double kPlateOhm = 100000.0, kGridKnee = 0.12;
double softplus (double x) noexcept { return x > 40.0 ? x : std::log1p (std::exp (x)); }

// The published equation, see Tubes.h.
double plateCurrent (const TubeConstants& t, double grid, double plate) noexcept
{
    if (plate <= 0.0) return 0.0;
    return 2.0 / t.kg1 * std::pow (plate / t.kp * softplus (t.kp * (1.0 / t.mu + grid / std::sqrt (t.kvb + plate * plate))), t.ex);
}
// Root of a rising function between a and b.
template <typename Fn>
double root (Fn&& f, double a, double b) noexcept
{
    double fa = f (a), fb = f (b);
    if (fa >= 0.0) return a;
    if (fb <= 0.0) return b;
    int side = 0;
    for (int i = 0; i < 200 && b - a > 1.0e-13 * (1.0 + std::abs (a) + std::abs (b)); ++i)
    {
        double x = (fa * b - fb * a) / (fa - fb);
        if (! (x > a && x < b) || i % 8 == 7) x = 0.5 * (a + b);
        const double y = f (x);
        if (y == 0.0) return x;
        if (y < 0.0) { a = x; fa = y; if (side == -1) fb *= 0.5; side = -1; }
        else         { b = x; fb = y; if (side == 1) fa *= 0.5; side = 1; }
    }
    return 0.5 * (a + b);
}
} // namespace

PlateStage::PlateStage (double up, double down, double bias, double feedbackDb) : tube_ (*findTube ("12AX7")), bias_ (bias), loop_ (dsp::dbToGain (feedbackDb))
{
    rest_ = root ([&] (double v) { return plateCurrent (tube_, bias, v) - up / kPlateOhm; }, 1.0, 900.0);
    supply_ = rest_ + up;
    const double lowest = rest_ - down;
    possible_ = lowest > 5.0 && rest_ < 899.0;
    top_ = root ([&] (double g) { return lowest - plate (g); }, bias, 30.0);
    slope_ = (plate (bias - 1.0e-4) - plate (bias + 1.0e-4)) / 2.0e-4;
    clamp_ = (top_ - bias) * slope_;
    offset_ = 0.0; offset_ = open (0.0);
}
double PlateStage::plate (double grid) const noexcept { return root ([&] (double v) { return v + kPlateOhm * plateCurrent (tube_, grid, v) - supply_; }, 0.0, supply_); }
double PlateStage::open (double x) const noexcept
{
    const double grid = top_ - kGridKnee * softplus ((top_ - bias_ - x / slope_) / kGridKnee);
    return rest_ - plate (grid) - offset_;
}
double PlateStage::curve (double x) const noexcept
{
    if (loop_ <= 1.0) return open (x);
    // The feedback subtracts so much of the output from the input that the gain falls by `loop_`.
    const double limit = std::abs (x) * loop_ + 1.0;
    return open (root ([&] (double u) { return (u + (loop_ - 1.0) * open (u)) / loop_ - x; }, -limit, limit));
}

// --- filters ------------------------------------------------------------------------------------
namespace
{
struct Analogue { double n2, n1, n0, d2, d1, d0; };         // in units of the corner frequency
double power (const Analogue& p, double w) noexcept
{
    const double s = w * w, n = p.n0 - p.n2 * s, d = p.d0 - p.d2 * s;
    return (n * n + p.n1 * p.n1 * s) / (d * d + p.d1 * p.d1 * s);
}
struct Digital { double b0, b1, b2, a1, a2; };

// The poles where they belong: exp (s T).
void poles (const Analogue& p, double w0, double& a1, double& a2) noexcept
{
    if (p.d2 == 0.0) { a1 = -std::exp (-w0 * p.d0 / p.d1); a2 = 0.0; return; }
    const double b = 0.5 * w0 * p.d1 / p.d2, c = w0 * w0 * p.d0 / p.d2, r = b * b - c;
    a2 = std::exp (-2.0 * b);
    a1 = r < 0.0 ? -2.0 * std::exp (-b) * std::cos (std::sqrt (-r)) : -std::exp (-b + std::sqrt (r)) - std::exp (-b - std::sqrt (r));
}

Digital match (const Analogue& p, double w0) noexcept
{
    double a1, a2;
    poles (p, w0, a1, a2);
    // |H|^2 = (B0 p0 + B1 p1 + B2 p2) / (A0 p0 + A1 p1 + A2 p2) with p1 = sin^2 (w/2), p0 = 1 - p1, p2 = 4 p0 p1.
    const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2), A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2), A2 = -4.0 * a2, B0 = A0 * power (p, 0.0);
    double f[2][3], r[2];
    const double w[2] { std::min (w0, 0.5 * dsp::kPi), 0.65 * dsp::kPi };
    for (int i = 0; i < 2; ++i)
    {
        const double s = std::sin (0.5 * w[i]);
        f[i][1] = s * s; f[i][0] = 1.0 - f[i][1]; f[i][2] = 4.0 * f[i][0] * f[i][1];
        r[i] = (A0 * f[i][0] + A1 * f[i][1] + A2 * f[i][2]) * power (p, w[i] / w0) - B0 * f[i][0];
    }
    const double det = f[0][1] * f[1][2] - f[0][2] * f[1][1];
    const double B1 = std::max (0.0, (r[0] * f[1][2] - r[1] * f[0][2]) / det), B2 = (f[0][1] * r[1] - f[1][1] * r[0]) / det;
    const double s0 = std::sqrt (B0), s1 = std::sqrt (B1), m = 0.5 * (s0 + s1), b0 = 0.5 * (m + std::sqrt (std::max (0.0, m * m + B2)));
    return { b0, 0.5 * (s0 - s1), b0 > 0.0 ? -B2 / (4.0 * b0) : 0.0, a1, a2 };
}

Section section (const Digital& d) noexcept
{
    const double atZero = 1.0 + d.a1 + d.a2, atTop = 1.0 - d.a1 + d.a2;
    Section s;
    s.g = std::sqrt (atZero / atTop);
    const double scale = 2.0 / (atTop * s.g);
    s.k = (1.0 - d.a2) * scale;
    s.low = (d.b0 + d.b1 + d.b2) / atZero;
    s.high = (d.b0 - d.b1 + d.b2) / atTop;
    s.band = (d.b0 - d.b2) * scale;
    return s;
}
} // namespace

Section design (Kind kind, double rate, double hz, double q, double db) noexcept
{
    const double w0 = 2.0 * dsp::kPi * std::clamp (hz, 0.1, 0.49 * rate) / rate;
    if (kind == Kind::lowpass)
    {
        const Analogue p { 0.0, 0.0, 1.0, 1.0, 1.0 / q, 1.0 };
        if (rate < 150000.0) return section (match (p, w0));
        // Matched in size alone it would run a sample ahead of the analogue one, which is heard
        // where a clean path joins again. The poles by themselves lift the treble by w^2 / 12;
        // 1 + 10 / z + 1 / z^2 takes just that away and has no phase but its delay of a sample.
        // Left are 0.001 dB up to 10 kHz and 0.04 samples in a fourth order.
        Digital d {};
        poles (p, w0, d.a1, d.a2);
        d.b0 = d.b2 = (1.0 + d.a1 + d.a2) / 12.0; d.b1 = 10.0 * d.b0;
        return section (d);
    }
    if (kind == Kind::highpass) return section (match ({ 1.0, 0.0, 0.0, 1.0, 1.0 / q, 1.0 }, w0));
    // A cut is the boost with poles and zeros exchanged.
    const double a = std::pow (10.0, std::abs (db) / 40.0), r = std::sqrt (a) / q;
    Digital d;
    if (kind == Kind::peak)          d = match ({ 1.0, a / q, 1.0, 1.0, 1.0 / (a * q), 1.0 }, w0);
    else if (kind == Kind::lowShelf) d = match ({ a, a * r, a * a, a, r, 1.0 }, w0);
    else                             d = match ({ a * a, a * r, a, 1.0, r, a }, w0);
    if (db < 0.0) d = { 1.0 / d.b0, d.a1 / d.b0, d.a2 / d.b0, d.b1 / d.b0, d.b2 / d.b0 };
    return section (d);
}
Section designFirst (bool lowpass, double rate, double hz) noexcept
{
    const double w0 = 2.0 * dsp::kPi * std::clamp (hz, 0.1, 0.49 * rate) / rate;
    return section (match ({ 0.0, lowpass ? 0.0 : 1.0, lowpass ? 1.0 : 0.0, 0.0, 1.0, 1.0 }, w0));
}

// --- resampling ------------------------------------------------------------------------------------
void Resampler::up (const double* in, int count, double* out) noexcept
{
    // The filters need the samples in order, so these first move to the end of the buffer.
    double* const x = out + (factor() - 1) * count;
    for (int i = count - 1; i >= 0; --i) x[i] = in[i];
    for (int i = 0; i < count; ++i) rise (x[i], out + factor() * i);
}
void Resampler::down (const double* in, int count, double* out) noexcept { for (int i = 0; i < count; ++i) out[i] = fall (in + factor() * i); }
void Resampler::up (Resampler& a, Resampler& b, double* x, double* y, int count) noexcept
{
    const int f = a.factor(), end = (f - 1) * count;
    for (int i = count - 1; i >= 0; --i) { x[end + i] = x[i]; y[end + i] = y[i]; }
    for (int i = 0; i < count; ++i) { a.rise (x[end + i], x + f * i); b.rise (y[end + i], y + f * i); }
}
void Resampler::down (Resampler& a, Resampler& b, double* x, double* y, int count) noexcept
{
    const int f = a.factor();
    for (int i = 0; i < count; ++i) { x[i] = a.fall (x + f * i); y[i] = b.fall (y + f * i); }
}
double Resampler::delay (int factor)
{
    Resampler r;
    r.setFactor (factor);
    double sum = 0.0, moment = 0.0, x[8];
    for (int i = 0; i < 8192; ++i)
    {
        x[0] = i == 0 ? 1.0 : 0.0;
        r.up (x, 1, x); r.down (x, 1, x);
        sum += x[0]; moment += i * x[0];
    }
    return moment / sum;
}
} // namespace mr::amp::path
