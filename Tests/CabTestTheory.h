#pragma once
// The equations of research/specs/cab.json ("responseSteps") written down a second
// time, straight from the text, one frequency at a time and without any shortcut.
// Uses the numbers in CabTestData.h and nothing of Source/dsp/effects/cab.

#include "CabTestTools.h"

namespace cabtest
{
constexpr double kC = 343.0;

// Bessel function of the first kind, order one, by Miller's backward recurrence.
inline double besselJ1 (double x)
{
    if (std::abs (x) < 1.0e-9) return 0.5 * x;
    const int top = 2 * ((int) (0.5 * std::abs (x)) + 20);
    double above = 0.0, here = 1.0e-300, sum = 0.0, one = 0.0;
    for (int n = top; n > 0; --n)
    {
        const double below = 2.0 * n / x * here - above; // J of n - 1
        above = here; here = below;
        if (std::abs (here) > 1.0e200) { here *= 1.0e-200; above *= 1.0e-200; sum *= 1.0e-200; one *= 1.0e-200; }
        if (n - 1 == 1) one = here;
        if ((n - 1) % 2 == 0 && n - 1 > 0) sum += 2.0 * here;
    }
    return one / (here + sum); // J0 + 2 (J2 + J4 + ...) = 1
}
inline double disc (double x) { return x < 1.0e-6 ? 1.0 : std::abs (2.0 * besselJ1 (x) / x); }
inline double softDisc (double x, double e) { return std::sqrt (disc (x) * disc (x) + e * e) / std::sqrt (1.0 + e * e); }
inline double peakDb (double f, double f0, double q, double g)
{
    const double a = std::pow (10.0, g / 40.0), x = f / f0, r = 1.0 - x * x;
    return 10.0 * std::log10 ((r * r + std::pow (x * a / q, 2)) / (r * r + std::pow (x / (a * q), 2)));
}
inline double curveDb (const SpecMic& m, double f)
{
    const auto& c = m.curve; const size_t n = c.size();
    if (std::string (m.key) == "flat") return 0.0; // ideal at every frequency, not only between the points it is given with
    if (f <= c[0].hz) return c[0].db + std::clamp ((c[1].db - c[0].db) / std::log2 (c[1].hz / c[0].hz), 6.0, 18.0) * std::log2 (f / c[0].hz);
    if (f >= c[n - 1].hz) return c[n - 1].db - 24.0 * std::log2 (f / c[n - 1].hz);
    for (size_t i = 1; i < n; ++i)
        if (f <= c[i].hz) return c[i - 1].db + (c[i].db - c[i - 1].db) * std::log (f / c[i - 1].hz) / std::log (c[i].hz / c[i - 1].hz);
    return 0.0;
}
inline double proximity (const SpecMic& m, double f, double r, double angle)
{
    const double a = m.pressure, b = 1.0 - a, k = 2.0 * kPi * f / kC, co = std::cos (angle);
    return std::abs (a + b * co + b * co * m.proximity / (Complex (0.0, 1.0) * k * r)) / std::max (0.05, std::abs (a + b * co));
}
inline double offAxis (const SpecMic& m, double f, double angle)
{
    const double k = 2.0 * kPi * f / kC, s = std::sin (angle);
    if (m.ribbon > 0.0) { const double x = k * m.ribbon / 2000.0 * s; return std::max (0.05, x < 1.0e-9 ? 1.0 : std::abs (std::sin (x) / x)); }
    return softDisc (k * m.diaphragm / 1000.0 * m.body / 2.0 * s, 0.18);
}

struct Stand { const SpecMic* mic; double position = 0.23, distance = 0.05, angle = 0.0, reflections = 0.1, damping = 10.0, horn = 0.0; bool angled = false; };

class Theory
{
public:
    explicit Theory (const SpecCabinet& c, const char* otherDriver = nullptr) : c_ (c), d_ (byKey (kSpecDrivers, otherDriver ? otherDriver : c.driver))
    {
        if (otherDriver == nullptr) { if (c.resonance > 0) d_.resonance = c.resonance; if (c.upper > 0) d_.upper = c.upper; if (c.vas > 0) d_.vas = c.vas; }
        a_ = std::sqrt (d_.area * 1.0e-4 / kPi);
        n_ = c.columns * c.rows;
        wi_ = c.width / 1000 - 0.036; hi_ = c.height / 1000 - 0.036 - c.chassis / 1000; di_ = c.depth / 1000 - 0.061;
        // Chambers one above the other share the inside height, less the walls between them.
        // The microphone is at the uppermost one, whose bottom is at floor_.
        inEach_ = c.rows / c.sections;
        const double top = 0.018 + hi_;
        hi_ = (hi_ - 0.018 * (c.sections - 1)) / c.sections; floor_ = top - hi_;
        dx_ = std::min (wi_ / c.columns, 1.15 * c.frame / 1000); dy_ = std::min (hi_ / inEach_, 1.15 * c.frame / 1000);
        x_ = c.width / 2000 - (c.columns - 1) * dx_ / 2; y_ = top - hi_ / 2 + (inEach_ - 1) * dy_ / 2;
    }
    double radius() const { return a_; }
    double toFloor() const { return y_ + 0.05; }
    std::string type() const { return c_.type; }

    double qts (double damping) const { const double q = d_.qes * (1.0 + d_.impedance / damping / d_.resistance); return q * d_.qms / (q + d_.qms); }
    // Low end: cone, port.
    std::pair<Complex, Complex> low (double f, double damping) const
    {
        const Complex s (0.0, f); const double fs = d_.resonance, q = qts (damping), al = d_.vas / (c_.litres / n_);
        if (type() == "open") return { s * s / (s * s + s * fs / q + fs * fs), 0.0 };
        if (type() != "vented") { const double fc = fs * std::sqrt (1 + al), qc = q * std::sqrt (1 + al); return { s * s / (s * s + s * fc / qc + fc * fc), 0.0 }; }
        const double fb = c_.tuning;
        const Complex p = s * s + s * fb / 7.0 + fb * fb, den = (s * s + s * fs / q + fs * fs) * p + al * fs * fs * s * s;
        return { s * s * p / den, -s * s * (s * fb / 7.0 + fb * fb) / den };
    }
    double farDb (double f, double damping) const { const auto [cone, port] = low (f, damping); return db (std::abs (cone + port)); }

    double coneDb (double f) const
    {
        double v = -10.0 * std::log10 (1.0 + std::pow (f / d_.upper, 2.0 * d_.order));
        for (const auto& m : d_.modes) v += peakDb (f, m.hz, m.q, m.db);
        return 10.0 * std::log10 (std::pow (10.0, v / 10.0) + std::pow (10.0, -3.4));
    }
    double boxDb (double f) const
    {
        const bool open = type() == "open";
        double v = 0.0;
        if (open) v += peakDb (f, kC / (4 * (di_ + 0.1)), 2.5, 2.0 * c_.openness);
        else
        {
            const int modes[9][3] { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 2, 0, 0 }, { 0, 2, 0 }, { 1, 1, 0 }, { 1, 0, 1 }, { 0, 1, 1 }, { 0, 0, 2 } };
            for (const auto& m : modes)
            {
                const double f0 = kC / 2 * std::sqrt (std::pow (m[0] / wi_, 2) + std::pow (m[1] / hi_, 2) + std::pow (m[2] / di_, 2));
                double g = (c_.lined ? 1.5 : 5.0) * std::pow (std::cos (m[0] * kPi * (x_ - 0.018) / wi_), 2) * std::pow (std::cos (m[1] * kPi * (y_ - floor_) / hi_), 2);
                if (m[0] + m[1] + m[2] > 1) g *= 0.7;
                if (g > 0.15 && f0 < 1500) v += peakDb (f, f0, 7, -g) + peakDb (f, 1.12 * f0, 7, g / 2);
            }
        }
        const double hb = open ? 0.3 * hi_ : hi_;
        v += peakDb (f, 0.453 * (c_.particle ? 2300 : 3400) * c_.panel / 1000 * (1 / (wi_ * wi_) + 1 / (hb * hb)) * (c_.brace ? 1.6 : 1.0), 5, c_.lined ? 0.8 : 1.6);
        return v;
    }
    double activeRadius (double f) const { const double fb = 2.6 * kC / (2 * kPi * a_); return std::max (a_ / std::sqrt (1 + std::pow (f / fb, 2)), std::min (d_.coil / 2000, a_)); }

    // Magnitude of the part that has minimum phase, and the arrivals.
    double magnitude (const Stand& s, double f) const
    {
        const double d = s.distance + c_.grille, w = 2 * kPi * f, k = w / kC, as = activeRadius (f);
        const double r = s.position * a_, reach = std::sqrt (d * d + r * r), theta = std::atan2 (r, d), angle = s.angle + (s.angled ? 9.0 * kPi / 180.0 : 0.0);
        const double close = std::abs (2 * std::sin (k * (std::sqrt (d * d + as * as) - d) / 2)) * 2 * d / (k * as * as);
        const double across = std::sqrt ((d * d + as * as) / (reach * reach + as * as)) * softDisc (k * as * std::sin (theta), 0.1);
        const double t2 = a_ / 500, t1 = t2 + (std::sqrt (d * d + (a_ - r) * (a_ - r)) - reach) / kC;
        const double rim = std::abs (1.0 + 0.2 * std::polar (1.0, -w * t1)) / std::abs (1.0 + 0.2 * std::polar (1.0, -w * t2));
        const double mic = fromDb (curveDb (*s.mic, f)) / proximity (*s.mic, f, s.mic->curveAt + s.mic->depth, 0.0)
                         * proximity (*s.mic, f, std::hypot (d + s.mic->depth, a_), angle) * offAxis (*s.mic, f, std::min (1.4, angle + theta / 3));
        return close * across * rim * mic * fromDb (coneDb (f) + boxDb (f));
    }
    Complex arrivals (const Stand& s, double f) const
    {
        const double d = s.distance + c_.grille, w = 2 * kPi * f, k = w / kC, as = activeRadius (f), own = std::hypot (d, a_) - d;
        const Complex j (0.0, 1.0);
        const auto late = [&] (double path) { return std::exp (-j * w * (path - d) / kC); };
        const auto part = [&] (double q) { return a_ * a_ / (2 * q * own); };
        const auto [cone, port] = low (f, s.damping);
        Complex sum = 1.0;
        double edges[4] { x_, c_.width / 1000 - x_, y_, c_.height / 1000 - y_ };
        if (s.angled) edges[3] -= 0.04;
        for (double e : edges) { const double q = std::hypot (e, d); sum += -0.125 * d / q * disc (k * as) * late (e + q); }
        const double hole = std::hypot (1.08 * a_, d);
        sum += (c_.front ? 0.04 : 0.16) * d / hole * disc (k * as) * late (1.08 * a_ + hole);
        for (int i = 0; i < c_.columns; ++i)
            for (int l = 0; l < c_.rows; ++l)
                if (i + l > 0)
                {
                    double down = 0; // from the driver with the microphone, one row after the other
                    for (int row = 1; row <= l; ++row) down += row % inEach_ == 0 ? hi_ + 0.018 - (inEach_ - 1) * dy_ : dy_;
                    const double x = std::hypot (i * dx_, down), q = std::hypot (x, d);
                    // Heard from the side, and with half the difference in proximity effect, in dB.
                    const double p0 = s.mic->pressure, g0 = 1.0 - p0, lean = std::cos (s.angle + (s.angled ? 9.0 * kPi / 180.0 : 0.0));
                    const double heard = std::max (0.1, std::abs (p0 + g0 * d / q)), direct = std::max (0.05, std::abs (p0 + g0 * lean));
                    const double lift = (1.0 + std::pow (g0 * d / q * s.mic->proximity / (k * q) / heard, 2)) / (1.0 + std::pow (g0 * lean * s.mic->proximity / (k * std::hypot (d + s.mic->depth, a_)) / direct, 2));
                    sum += heard * std::pow (lift, 0.25) * part (q) * softDisc (k * as * x / q, 0.1) / (1.0 + j * f / 700.0) * late (q);
                }
        if (type() == "open")
        {
            const double p = 2 * c_.depth / 1000 + std::hypot (*std::min_element (edges, edges + 4), d);
            sum += -c_.openness * part (p) * late (p) / std::pow (1.0 + j * f / 1000.0, 2);
        }
        Complex walls = 0.0;
        const double y = toFloor(), b = s.mic->pressure;
        const double side[4] { 2 * y, 2 * (2.7 - y), 2 * 1.7, 2 * (4.1 - 1.7) }, rho[5] { 0.75, 0.55, 0.55, 0.55, 0.5 }, lp[5] { 8000, 4000, 5000, 5000, 4000 };
        for (int i = 0; i < 5; ++i)
        {
            const double q = i < 4 ? std::hypot (side[i], d) : d + 2 * (5.2 - 0.6 - c_.depth / 1000 - d), co = i < 4 ? d / q : -1.0;
            walls += 2 * s.reflections * rho[i] * std::sqrt ((double) n_) * std::abs (b + (1 - b) * co) * part (q) * late (q) / (1.0 + j * f / lp[i]);
        }
        if (type() == "horn")
        {
            const Complex x = j * f / c_.pathFrom, mouth = x * x / (x * x + x / 0.8 + 1.0) / (1.0 + j * f / c_.pathTo) * std::exp (-j * w * c_.path / kC);
            return cone * (mouth + 0.32 * (j * f / 350.0) / (1.0 + j * f / 350.0)) * (1.0 + walls);
        }
        sum = cone * (sum + walls);
        if (type() == "vented")
        {
            const double q = std::hypot (c_.rearPort ? c_.depth / 1000 + y_ : 0.8 * y_, d);
            sum += (double) n_ * port * part (q) * late (q) / (1.0 + j * f / 400.0);
        }
        return sum;
    }
    // The whole response in time, calculated on a circle of `n` samples (a power of two).
    // What would arrive before the direct sound stands at the end of the circle.
    std::vector<double> circle (const Stand& s, int n = 16384, double fs = 48000.0, double late = 0.0) const
    {
        const size_t half = (size_t) n / 2;
        std::vector<Complex> x ((size_t) n), h ((size_t) n);
        const auto hertz = [&] (size_t i) { return std::max ((double) i, 0.35) * fs / n; };
        for (size_t i = 0; i <= half; ++i) x[i] = std::log (std::max (magnitude (s, hertz (i)), 1.0e-7));
        for (size_t i = 1; i < half; ++i) x[(size_t) n - i] = x[i];
        // Minimum phase: the logarithm of a causal response is causal too.
        x = transform (x, true);
        for (size_t i = 1; i < half; ++i) { x[i] *= 2.0; x[(size_t) n - i] = 0.0; }
        x = transform (x, false);
        for (size_t i = 0; i <= half; ++i) h[i] = std::exp (x[i]) * arrivals (s, hertz (i)) * std::polar (1.0, -2.0 * kPi * hertz (i) * late);
        h[0] = h[0].real(); h[half] = h[half].real();
        for (size_t i = 1; i < half; ++i) h[(size_t) n - i] = std::conj (h[i]);
        h = transform (h, true);
        std::vector<double> out ((size_t) n);
        for (size_t i = 0; i < out.size(); ++i) out[i] = h[i].real();
        return out;
    }
    // The same cut to 2048 samples, with a half cosine over the last quarter, and levelled.
    std::vector<double> impulse (const Stand& s, double late = 0.0) const
    {
        auto h = circle (s, 16384, 48000.0, late);
        h.resize (2048);
        for (size_t i = 1536; i < 2048; ++i) h[i] *= 0.5 + 0.5 * std::cos (kPi * ((double) i - 1536.0) / 512.0);
        Signal copy (h.size());
        for (size_t i = 0; i < h.size(); ++i) copy[i] = (float) h[i];
        const double l = pinkLevel ([&] (double f) { return std::abs (gain (copy, 48000.0, f)); });
        for (auto& x : h) x /= l;
        return h;
    }

    // Without a horn the two parts can be multiplied without knowing any phase.
    double response (const Stand& s, double f) const { return magnitude (s, f) * std::abs (arrivals (s, f)); }
    double level (const Stand& s) const { return pinkLevel ([&] (double f) { return response (s, f); }); }

    // Fourier transform. Textbook radix 2, recursive.
    static std::vector<Complex> transform (const std::vector<Complex>& x, bool inverse)
    {
        auto y = split (x, inverse ? 1.0 : -1.0);
        if (inverse) for (auto& v : y) v /= (double) x.size();
        return y;
    }

private:
    static std::vector<Complex> split (const std::vector<Complex>& x, double sign)
    {
        const size_t n = x.size();
        if (n == 1) return x;
        std::vector<Complex> even (n / 2), odd (n / 2), y (n);
        for (size_t i = 0; i < n / 2; ++i) { even[i] = x[2 * i]; odd[i] = x[2 * i + 1]; }
        even = split (even, sign); odd = split (odd, sign);
        for (size_t i = 0; i < n / 2; ++i)
        {
            const Complex t = odd[i] * std::polar (1.0, sign * 2.0 * kPi * (double) i / (double) n);
            y[i] = even[i] + t; y[i + n / 2] = even[i] - t;
        }
        return y;
    }

    SpecCabinet c_; SpecDriver d_;
    double a_, wi_, hi_, di_, floor_, dx_, dy_, x_, y_;
    int n_, inEach_;
};
} // namespace cabtest
