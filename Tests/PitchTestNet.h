#pragma once
// For the tests of the analog dividers: a nodal analysis in complex numbers that knows
// nothing of the family's solver, and the levels of the maker's bench table.

#include "PitchTestTools.h"

#include "../Source/dsp/core/CircuitEffect.h"
#include "../Source/dsp/effects/pitch/DividerParts.h"

#include <functional>
#include <map>

namespace pitchtest
{
namespace parts = mr::pitch::parts;

// Small-signal answer of a network of resistors, capacitors and ideal op-amps.
class Net
{
public:
    Net& R (const char* a, const char* b, double ohms)   { items_.push_back ({ 'R', a, b, "", ohms }); return *this; }
    Net& C (const char* a, const char* b, double farads) { items_.push_back ({ 'C', a, b, "", farads }); return *this; }
    Net& V (const char* a, double volts)                 { items_.push_back ({ 'V', a, "", "", volts }); return *this; }
    Net& O (const char* plus, const char* minus, const char* out) { items_.push_back ({ 'O', plus, minus, out, 0 }); return *this; }
    Complex at (const char* node, double hz) const
    {
        std::map<std::string, int> names;
        const auto id = [&] (const std::string& n) { if (n == "0") return -1; const auto it = names.find (n); return it != names.end() ? it->second : names[n] = (int) names.size(); };
        int extra = 0;
        for (const auto& i : items_) { id (i.a); if (i.kind != 'V') id (i.b); if (i.kind == 'O') id (i.c); if (i.kind == 'V' || i.kind == 'O') ++extra; }
        const int n = (int) names.size(), size = n + extra;
        std::vector<std::vector<Complex>> m ((size_t) size, std::vector<Complex> ((size_t) size + 1));
        int row = n;
        for (const auto& i : items_)
        {
            if (i.kind == 'R' || i.kind == 'C')
            {
                const Complex y = i.kind == 'R' ? Complex (1.0 / i.value) : Complex (0.0, 2.0 * kPi * hz * i.value);
                const int a = id (i.a), b = id (i.b);
                if (a >= 0) m[(size_t) a][(size_t) a] += y;
                if (b >= 0) m[(size_t) b][(size_t) b] += y;
                if (a >= 0 && b >= 0) { m[(size_t) a][(size_t) b] -= y; m[(size_t) b][(size_t) a] -= y; }
            }
            else if (i.kind == 'V') { const int a = id (i.a); m[(size_t) a][(size_t) row] = m[(size_t) row][(size_t) a] = 1.0; m[(size_t) row][(size_t) size] = i.value; ++row; }
            else
            {
                const int p = id (i.a), q = id (i.b), o = id (i.c);
                if (p >= 0) m[(size_t) row][(size_t) p] += 1.0;
                if (q >= 0) m[(size_t) row][(size_t) q] -= 1.0;
                m[(size_t) o][(size_t) row] = 1.0; ++row;
            }
        }
        for (int c = 0; c < size; ++c)
        {
            int best = c;
            for (int r = c; r < size; ++r) if (std::abs (m[(size_t) r][(size_t) c]) > std::abs (m[(size_t) best][(size_t) c])) best = r;
            std::swap (m[(size_t) c], m[(size_t) best]);
            for (int r = 0; r < size; ++r)
            {
                if (r == c) continue;
                const Complex f = m[(size_t) r][(size_t) c] / m[(size_t) c][(size_t) c];
                if (f != 0.0) for (int k = c; k <= size; ++k) m[(size_t) r][(size_t) k] -= f * m[(size_t) c][(size_t) k];
            }
        }
        const int k = id (node);
        return m[(size_t) k][(size_t) size] / m[(size_t) k][(size_t) k];
    }
private:
    struct Item { char kind; std::string a, b, c; double value; };
    std::vector<Item> items_;
};

// Largest difference between the family's own solver and the project's, in volts, for
// the same netlist, half a second of a loud, uneven signal and a switch that is thrown
// between three resistances.
template <typename Build>
double solversApart (int, double volts, int turn, Build&& build)
{
    mr::pitch::SmallNet a;
    mr::circuit::Circuit b;
    build (a); build (b);
    if (! a.prepare (192000.0) || ! b.prepare (192000.0)) return 1.0e9;
    double worst = 0.0;
    for (int i = 0; i < 96000; ++i)
    {
        double u[4];
        for (int k = 0; k < 4; ++k) u[k] = volts * (std::sin (i * 0.0072 * (1 + k)) + 0.5 * std::sin (i * 0.0186 + k)) * (0.2 + 0.8 * ((i / 12000) & 1));
        if (turn >= 0 && i % 317 == 0) { constexpr double ohms[4] { 600.0, 9.0e3, 1.0e9, 2.0e4 }; const double r = ohms[(i / 317) & 3]; a.setVariable (turn, r); b.setVariable (turn, r); }
        a.processMulti (u); b.processMulti (u);
        worst = std::max (worst, std::abs (a.out (0) - b.out (0)));
    }
    return a.stats().failures + b.stats().failures == 0 ? worst : 1.0e9;
}

// Gain in dB of a solved part for a small sine, output k, input j of m.
template <typename Solver>
double solved (Solver& c, double hz, int k = 0, int j = 0, int m = 1, double amp = 1.0e-3)
{
    const double fs = 192000.0;
    c.reset();
    const int settle = 96000, n = (int) (fs * std::max (8.0 / hz, 0.05));
    double re = 0, im = 0, weight = 0;
    std::vector<double> u ((size_t) m, 0.0);
    for (int i = 0; i < settle + n; ++i)
    {
        u[(size_t) j] = amp * std::sin (2.0 * kPi * hz * i / fs);
        c.processMulti (u.data());
        if (i < settle) continue;
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (i - settle + 0.5) / n), y = c.out (k);
        re += w * y * std::cos (2.0 * kPi * hz * i / fs); im += w * y * std::sin (2.0 * kPi * hz * i / fs); weight += w;
    }
    return db (2.0 * std::hypot (re, im) / weight / amp);
}
inline Net lowpass (Net n, const char* in, double c1, double c2, double c3, double r1 = 22.0e3)
{
    return n.R (in, "f1", r1).C ("f1", "0", c1).R ("f1", "f2", 330.0e3).R ("f2", "f3", 330.0e3).C ("f2", "o", c2).C ("f3", "0", c3).O ("f3", "o", "o");
}
constexpr double kVolts = 4.3629;                                          // digital full scale
inline double dbm (double level) { return db (level * kVolts / std::sqrt (2.0) / 0.775); }
inline double fromDbm (double d) { return fromDb (d) * 0.775 * std::sqrt (2.0) / kVolts; }

inline void compare (const std::string& name, const std::function<double (double)>& got, const std::function<double (double)>& want, std::initializer_list<double> hz)
{
    double worst = 0.0;
    for (double f : hz) { const double e = got (f) - want (f); if (std::abs (e) > 0.25) std::printf ("      %.0f Hz: %.2f dB, by hand %.2f dB\n", f, got (f), want (f)); worst = std::max (worst, std::abs (e)); }
    between (name + ": largest error, dB", worst, 0, 0.25);
}
} // namespace pitchtest
