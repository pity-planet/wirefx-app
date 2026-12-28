#pragma once
// Pieces of circuits as formulas, for the DriveTestTheory programs, and the comparison of a
// whole transfer function made of them with a running block.
#include "DriveTestTools.h"

namespace drivetest
{
using circuit::kVt; using circuit::Taper; using circuit::taperFraction;

template <typename... Z> Cx par (Z... z) { return 1.0 / ((1.0 / Cx (z)) + ...); }
inline Cx jw; // 2 pi i f
inline Cx cap (double farads) { return 1.0 / (jw * farads); }
inline double pot (double ohms, double share) { return ohms * share + 1.0; } // one side of a track, with its end stop
inline double audio (double x) { return taperFraction (Taper::audio, x); }
inline double reverse (double x) { return taperFraction (Taper::reverseAudio, x); }
inline double silicon (double inSeries = 1.0) { return 1.752 * inSeries * kVt / 2.52e-9; } // a diode at rest, ohms

// Op-amp gain at this frequency, and what is left of an ideal closed-loop gain with it.
inline Cx open (double dcGain, double gbw) { return 1.0 / (1.0 / dcGain + jw / (2.0 * kPi * gbw)); }
inline Cx plusStage (Cx feedback, Cx leg, Cx a) { const Cx h = 1.0 + feedback / leg; return h / (1.0 + h / a); }
inline Cx minusStage (Cx feedback, Cx in, Cx a) { return -feedback / in / (1.0 + (1.0 + feedback / in) / a); }

inline double jfetFollower (double idss, double vp, double source, Cx load, Cx& gain)
{
    // Bias with the gate at rest at ground, then its slope.
    double lo = 0.0, hi = -vp;
    for (int i = 0; i < 100; ++i) { const double v = 0.5 * (lo + hi); (idss * std::pow (1.0 - v / -vp, 2.0) * (1.0 + 0.01 * (9.0 - v)) > v / source ? lo : hi) = v; }
    const double id = lo / source, gm = 2.0 * id / (-lo - vp), gds = 0.01 * id / (1.0 + 0.01 * (9.0 - lo));
    gain = gm / (gm + gds + 1.0 / par (Cx (source), load));
    return lo;
}

using Knobs = std::vector<double>;

struct Case { const char* id; Cx (*theory) (const Knobs&); std::vector<const char*> knobs; };

// Where a control lifts most, and by how much.
inline double peakHz (Subject& block, const std::function<void (bool)>& turn, double from, double to, double& height)
{
    std::vector<double> hz;
    for (double f = from; f < to; f *= 1.02) hz.push_back (std::round (f));
    std::vector<Cx> with, without;
    // Four at a time, far enough from each other.
    const size_t apart = (hz.size() + 3) / 4;
    const auto sweep = [&] (std::vector<Cx>& out)
    {
        out.assign (hz.size(), 1.0);
        for (size_t i = 0; i < apart; ++i)
        {
            std::vector<double> part;
            for (size_t j = i; j < hz.size(); j += apart) part.push_back (hz[j]);
            const auto g = gains (block, part, kFs, 2.0e-5, 0.3);
            for (size_t j = 0; j < g.size(); ++j) out[i + j * apart] = g[j];
        }
    };
    turn (true); sweep (with); turn (false); sweep (without);
    double at = 0.0; height = -1.0e9;
    for (size_t i = 0; i < hz.size(); ++i) { const double d = db (std::abs (with[i] / without[i])); if (d > height) { height = d; at = hz[i]; } }
    return at;
}

// At low, middle and high control positions, on top of what we add behind the circuit.
inline void checkTheory (const std::vector<Case>& cases)
{
    const std::vector<double> hz { 60.0, 250.0, 700.0, 2000.0, 6000.0 };
    for (const auto& c : cases)
    {
        Subject x (c.id);
        double worst = 0.0;
        const double trim = x.trim();
        for (double p : { 0.1, 0.5, 0.9 })
        {
            // The knobs do not all stand at the same place: the second goes the other way.
            Knobs k; for (size_t i = 0; i < c.knobs.size(); ++i) { k.push_back (i % 2 == 1 && i + 1 < c.knobs.size() ? 1.0 - p : p); x.set (c.knobs[i], 10.0 * k.back()); }
            const auto g = gains (x, hz);
            for (size_t i = 0; i < hz.size(); ++i)
            {
                jw = Cx (0.0, 2.0 * kPi * hz[i]);
                const double got = db (std::abs (g[i])) - trim, want = db (std::abs (c.theory (k)));
                if (std::abs (got - want) > 0.25) std::printf ("      %s at %.0f %%, %.0f Hz: %.2f dB, by hand %.2f dB\n", c.id, 100 * p, hz[i], got, want);
                worst = std::max (worst, std::abs (got - want));
            }
        }
        within (std::string (c.id) + ": largest error, dB", worst, 0.0, 0.25);
    }
}
} // namespace drivetest
