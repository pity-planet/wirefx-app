#pragma once
// A triode stage for the behavioural types: fast enough for three or four in a row at eight
// times the host's rate. What the complete circuit solver finds step by step is worked out
// beforehand here, because the plate always sees the same load:
//
//   - plate current and grid current as tables over the grid voltage; the plate current is
//     handed on as means (see Curve). A cathode resistor without a capacitor is part of
//     the tables, one with a capacitor is a slow voltage beside them;
//   - the coupling capacitor with everything behind it, grid current and Miller capacitance
//     included, as one equation per sample. The grid current charges the capacitor, which is
//     what shifts the bias of a stage that is hit hard.
//
// The stage in front appears as a source with a series resistance. DriveTestValve compares a
// chain of these with the same circuit in Net.

#include "Parts.h"
#include "Voice.h"

namespace mr::drive
{
// Everything that does not depend on the sample rate. Takes some 50 ms to work out.
class ValveTable
{
public:
    // Volts, ohms, farads. `bypass` across the cathode resistor, 0 for none; `bias`: where the grid leak goes.
    struct Parts { double supply = 300.0, plate = 1.0e5, cathode = 1500.0, bypass = 0.0, bias = 0.0; };

    explicit ValveTable (const Parts& p) : parts (p)
    {
        const bool held = p.bypass > 0.0;
        rest = solve (p.bias, 0.0, p.cathode);
        lift = rest * p.cathode;
        Curve alone;                                      // the plate current without any grid current
        const double reach = held ? 12.0 : 12.0 + 1.2 * p.supply * p.cathode / (p.plate + p.cathode), at0 = p.bias - lift;
        alone.set ([&] (double v) { return (held ? solve (p.bias + v, lift, 0.0) : solve (p.bias + v, 0.0, p.cathode)) - rest; }, reach);
        // The grid current lifts an unheld cathode, as if grid and cathode resistor had moved
        // down by `below` times the current: from the lowered voltage z the real one follows.
        const double below = held ? 0.0 : p.cathode;
        const auto between = [&] (double z) { return at0 + z - below * alone.at (z); };
        const auto lowered = [&] (double v)
        {
            if (held || between (v) < -1.5) return v;
            double lo = -reach, hi = v;
            for (int i = 0; i < 48; ++i) { const double z = 0.5 * (lo + hi); if (z + below * gridCurrent (between (z)) > v) hi = z; else lo = z; }
            return 0.5 * (lo + hi);
        };
        plateCurrent.set ([&] (double v) { return alone.at (lowered (v)); }, reach);
        double lo = -reach, hi = reach;                   // the grid begins to matter at -0.8 V from the cathode
        for (int i = 0; i < 48; ++i) { const double v = 0.5 * (lo + hi); if (between (v) > -0.8) hi = v; else lo = v; }
        gridFrom = lo; gridCell = (held ? 8.0 : 30.0) / kGrid;
        for (int i = 0; i <= kGrid; ++i) grid[i] = gridCurrent (between (lowered (gridFrom + i * gridCell)));

        gain = -(plateCurrent.at (0.01) - plateCurrent.at (-0.01)) / 0.02 * p.plate;
        // Seen from outside: the plate resistor beside the tube, whose own resistance a cathode without a capacitor raises.
        const double at = p.supply - rest * p.plate - lift;
        const double inner = 1.0 / (current (at + 0.5, at0) - current (at - 0.5, at0)), mu = inner * (current (at, at0 + 0.005) - current (at, at0 - 0.005)) / 0.01;
        impedance = inner + (held ? 0.0 : (mu + 1.0) * p.cathode);
        impedance = p.plate * impedance / (p.plate + impedance);
    }
    double plateVolts() const noexcept { return parts.supply - rest * parts.plate; }

    static constexpr int kGrid = 1024;
    Parts parts;
    Curve plateCurrent;                                   // against rest, over the grid's distance from its rest
    double grid[kGrid + 1] {}, gridFrom = 0.0, gridCell = 1.0;
    double rest = 0.0, lift = 0.0;                        // plate current and cathode voltage at rest
    double gain = 1.0, impedance = 1.0;                   // unloaded, with its sign; of the plate

private:
    static const parts::Triode& tube() noexcept { return *parts::find (parts::kTriodes, "12AX7"); }
    // Koren's formulas, the grid's with the soft beginning that Net has.
    static double current (double plate, double to) noexcept
    {
        const auto& t = tube();
        if (plate <= 0.0) return 0.0;
        const double e = plate / t.kp * std::log1p (std::exp (std::min (500.0, t.kp * (1.0 / t.mu + to / std::sqrt (t.kvb + plate * plate)))));
        return 2.0 * std::pow (e, t.ex) / t.kg1;
    }
    static double gridCurrent (double v) noexcept { const double s = std::log1p (std::exp (std::min (500.0, 12.0 * v))) / 12.0; return tube().grid * s * std::sqrt (s); }
    // Plate current with the grid at `to`, the cathode at `held` plus the current times `below`.
    double solve (double to, double held, double below) const noexcept
    {
        double lo = 0.0, hi = parts.supply / (parts.plate + below);
        for (int i = 0; i < 50; ++i)
        {
            const double mid = 0.5 * (lo + hi), k = held + mid * below;
            if (current (parts.supply - mid * parts.plate - k, to - k) > mid) lo = mid; else hi = mid;
        }
        return 0.5 * (lo + hi);
    }
};

class Valve
{
public:
    // What leads to the grid: source and series resistance, capacitor, resistance to ground,
    // grid stopper, capacitance at the grid.
    struct Feed { double series = 1.0e5, coupling = 22.0e-9, leak = 1.0e6, stopper = 0.0, miller = 0.0; };
    // The same as the running part wants it.
    struct Path { double share = 0.0, parallel = 0.0, leak = 0.0, hold = 0.0, total = 0.0, miller = 0.0, charge = 0.0; };
    struct State { Curve::Memory current; double charge = 0.0, grid = 0.0, seen = 0.0, cathode = 0.0; };

    void prepare (double sampleRate, const ValveTable& table) noexcept { table_ = &table; step_ = 1.0 / sampleRate; } // the table has to live on
    Path path (const Feed& f) const noexcept
    {
        Path r;
        const double front = f.series + step_ / f.coupling;
        r.leak = 1.0 / f.leak; r.charge = step_ / f.coupling;
        r.share = f.leak / (f.leak + front); r.parallel = f.leak * front / (f.leak + front);
        // The capacitance is a shade smaller than it says: what one step backwards loses too
        // much of the treble is made up for that way.
        const double t = r.parallel + f.stopper, k = t * f.miller / step_;
        r.hold = std::sqrt (0.25 + k * k) - 0.5; r.miller = r.hold / t; r.total = t / (1.0 + r.hold);
        return r;
    }
    State rest() const noexcept { State s; s.current = table_->plateCurrent.rest(); return s; }
    double impedance() const noexcept { return table_->impedance; }

    // `volts`: the unloaded signal of the stage in front. Returns that of this one.
    double process (State& s, const Path& f, double volts) const noexcept
    {
        const auto& t = *table_;
        const double open = (volts - s.charge) * f.share, drive = (open + f.hold * s.grid) / (1.0 + f.hold); // without grid current
        double extra = 0.0, x = drive - s.cathode;
        if (x > t.gridFrom)
        {
            // x + total i(x) = the open voltage: the current rises ever more steeply, so
            // Newton's way comes from above.
            const double d = x;
            x = std::min (d, s.seen);
            for (int i = 0; i < 12; ++i)
            {
                const double p = std::max (0.0, (x - t.gridFrom) / t.gridCell);
                const int n = std::min ((int) p, ValveTable::kGrid - 1);
                const double slope = t.grid[n + 1] - t.grid[n], now = t.grid[n] + (p - n) * slope;
                const double by = (x + f.total * now - d) / (1.0 + f.total * slope / t.gridCell);
                x -= by; extra = now - slope / t.gridCell * by;
                if (std::abs (by) < 1.0e-5) break;
            }
        }
        s.seen = x;
        const double grid = x + s.cathode, into = extra + f.miller * (grid - s.grid);
        s.charge += f.charge * ((open - f.parallel * into) * f.leak + into);
        s.grid = grid;
        const double i = t.plateCurrent.process (s.current, x);
        if (t.parts.bypass > 0.0) s.cathode += step_ / t.parts.bypass * (i + extra - s.cathode / t.parts.cathode);
        return -t.parts.plate * i;
    }

private:
    const ValveTable* table_ = nullptr;
    double step_ = 1.0;
};
} // namespace mr::drive
