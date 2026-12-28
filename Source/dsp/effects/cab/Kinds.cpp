#include "Kinds.h"

#include "Model.h"

#include <algorithm>
#include <cmath>

namespace mr::cab
{
namespace
{
double inside (const Geometry& g) noexcept { return std::max (0.08, g.inside[2]); }
double nearest (const Geometry& g) noexcept { return std::min ({ g.edges[0], g.edges[1], g.edges[2], g.edges[3] }); }
} // namespace

// Sections of the analogue world with their phase, x = f / hz.
Complex Construction::value (const Section& s, double hz) noexcept
{
    const double x = hz / s.hz, r = 1.0 - x * x;
    switch (s.type)
    {
        case Section::peak:      return Complex (r, x * s.a / s.q) / Complex (r, x / (s.a * s.q));
        case Section::lowShelf:  return Complex (s.a, x) / Complex (1.0, x);
        case Section::highShelf: return Complex (1.0, x * s.a) / Complex (1.0, x);
        case Section::highPass1: return Complex (0.0, x) / Complex (1.0, x);
        case Section::highPass2: return -x * x / Complex (r, x / s.q);
        case Section::lowPass2:  return 1.0 / Complex (r, x / s.q);
    }
    return 1.0;
}
void Construction::peak (double hz, double q, double db) noexcept { if (db != 0.0 && numDirect_ < 16) direct_[numDirect_++] = { Section::peak, hz, q, std::pow (10.0, db / 40.0) }; }
void Construction::shelf (bool low, double hz, double db) noexcept { if (db != 0.0 && numDirect_ < 16) direct_[numDirect_++] = { low ? Section::lowShelf : Section::highShelf, hz, 1.0, std::pow (10.0, db / 20.0) }; }

Complex Construction::direct (double hz) const noexcept { Complex h = 1.0; for (int i = 0; i < numDirect_; ++i) h *= value (direct_[i], hz); return h; }
Complex Construction::behind (double hz) const noexcept { Complex h = 1.0; for (int i = 0; i < numBehind_; ++i) h *= value (behind_[i], hz); return h; }

Construction::Construction (const Cabinet& c, const Geometry& g)
{
    std::visit ([&] (const auto& b) { build (b, c, g); }, c.body->build);
    peak (c.body->wood.hz, c.body->wood.q, c.body->wood.db);
    peak (c.body->lip.hz, c.body->lip.q, c.body->lip.db);
    shelf (false, 5000.0, -c.body->cloth);
}

void Construction::build (const Tray& t, const Cabinet& c, const Geometry& g) noexcept
{
    // Nothing holds the lows back: the tray is less than a tenth of a wave deep, so what the
    // back gives off is as strong as the front, late by the way round the edge.
    direct_[numDirect_++] = { Section::highPass2, t.lowsHz, 0.85, 1.0 };
    peak (t.honkHz, 2.0, t.honkDb);
    peak (t.buzzHz, 5.0, t.buzzDb); peak (1.58 * t.buzzHz, 6.0, -0.6 * t.buzzDb); // two bends of the thin front
    behind_[numBehind_++] = { Section::lowPass2, 1.3 * kSound / (4.0 * (inside (g) + 0.1)), 0.9, 1.0 };
    add (c.depth / 1000.0 + nearest (g), -t.rear);
    add (2.0 * c.depth / 1000.0 + g.edges[3], -0.4 * t.rear);
}

void Construction::build (const OpenBack& o, const Cabinet& c, const Geometry& g) noexcept
{
    // The cavity is a pipe that is open at the back and rings at a quarter wave; the rear
    // wave leaves through it, passes the edge of the box, and comes back from the wall.
    const double pipe = kSound / (4.0 * (inside (g) + 0.12));
    peak (o.boxyHz, 1.8, o.boxyDb);
    behind_[numBehind_++] = { Section::lowPass2, pipe, o.cavityQ, 1.0 };
    add (2.0 * c.depth / 1000.0 + nearest (g), -o.rear);
    add (2.0 * o.wallAt + 2.0 * c.depth / 1000.0, -o.wallShare);
}

void Construction::build (const Closed& b, const Cabinet&, const Geometry& g) noexcept
{
    // Cones closer together than a sixth of a wave load each other and push as one.
    const double apart = g.numOthers > 0 ? g.others[0] : 0.3;
    shelf (true, kSound / (6.283 * apart), b.couple);
    const double column = kSound / (2.0 * g.inside[1]); // the longest wave of the inside takes from the cone and gives back above
    peak (column, 3.5, -b.column); peak (1.2 * column, 4.0, 0.8 * b.column); peak (2.0 * column, 5.0, -0.5 * b.column);
    peak (b.panelHz, 4.0, b.panelDb);
    if (b.leakHz > 0.0) direct_[numDirect_++] = { Section::highPass1, b.leakHz, 1.0, 1.0 };
    behind_[numBehind_++] = { Section::highPass1, 90.0, 1.0, 1.0 };
    behind_[numBehind_++] = { Section::lowPass2, 900.0, 0.8, 1.0 };
    add (2.0 * inside (g), -b.back); add (4.0 * inside (g), 0.5 * b.back);
}

void Construction::build (const Vented& v, const Cabinet& c, const Geometry& g) noexcept
{
    peak (1.25 * c.tuning, 1.1, v.humpDb);
    peak (v.pipeHz, 4.0, v.pipeDb); peak (2.0 * v.pipeHz, 5.0, 0.6 * v.pipeDb); peak (1.4 * v.pipeHz, 4.0, -0.6 * v.pipeDb); // the port as a pipe, and the gap between its notes
    peak (v.panelHz, 4.0, v.panelDb);
    behind_[numBehind_++] = { Section::lowPass2, 700.0, 0.8, 1.0 };
    add (2.0 * inside (g), -v.back); add (0.8 * g.driverHeight + 0.15, 0.6 * v.back); // through the cone, and out of the port in front
}

void Construction::build (const Sealed& b, const Cabinet& c, const Geometry& g) noexcept
{
    const double apart = g.numOthers > 0 ? g.others[0] : 0.35;
    shelf (true, kSound / (6.283 * apart), b.couple);
    peak (b.chestHz, 1.3, b.chestDb);
    if (c.hornFrom > 0.0) peak (0.75 * c.hornFrom, 2.0, -b.crossDb); else shelf (false, 1800.0, -b.crossDb);
    shelf (false, 4000.0, b.topDb);
    behind_[numBehind_++] = { Section::lowPass2, 450.0, 0.6, 1.0 }; // wadding
    add (2.0 * inside (g), -b.back);
}

void Construction::build (const Ported& p, const Cabinet& c, const Geometry& g) noexcept
{
    peak (1.6 * c.tuning, 1.2, p.humpDb);
    peak (p.pipeHz, 3.0, p.pipeDb); peak (1.45 * p.pipeHz, 3.0, -0.7 * p.pipeDb);
    if (c.hornFrom > 0.0) peak (0.75 * c.hornFrom, 2.0, -p.crossDb); else shelf (false, 1800.0, -p.crossDb);
    shelf (false, 4000.0, p.topDb);
    behind_[numBehind_++] = { Section::lowPass2, 380.0, 0.7, 1.0 };
    add (c.rearPort ? 2.0 * c.depth / 1000.0 + g.driverHeight : 2.0 * inside (g), -p.back);
}

void Construction::build (const Tower& t, const Cabinet& c, const Geometry& g) noexcept
{
    const double apart = g.numOthers > 0 ? g.others[0] : 0.27;
    shelf (true, kSound / (6.283 * 1.6 * apart), t.couple);
    peak (t.chestHz, 1.2, t.chestDb);
    if (c.hornFrom > 0.0) peak (0.75 * c.hornFrom, 2.0, -t.crossDb); else shelf (false, 1800.0, -t.crossDb);
    shelf (false, 4000.0, t.topDb);
    behind_[numBehind_++] = { Section::lowPass2, 1600.0, 0.6, 1.0 };
    for (int row = 1; row < c.rows && row < 5; ++row) add (row * apart, t.array / row, true);
}

void Construction::build (const Folded& f, const Cabinet& c, const Geometry&) noexcept
{
    const double pipe = kSound / (4.0 * std::max (0.5, c.pathLength));
    for (int n = 1; n < 6; ++n) { peak ((2 * n + 1) * pipe, 5.0 + n, f.pipeDb / std::sqrt ((double) n)); peak ((2 * n + 2) * pipe, 5.0 + n, -0.8 * f.pipeDb / std::sqrt ((double) n)); }
    peak (f.throatHz, 1.5, f.throatDb); peak (f.buzzHz, 4.0, f.buzzDb);
    shelf (false, 2500.0, f.topDb);
    behind_[numBehind_++] = { Section::lowPass2, 300.0, 0.7, 1.0 };
}
} // namespace mr::cab
