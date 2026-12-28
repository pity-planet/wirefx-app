#include "Model.h"

#include "../../core/Dsp.h"

#include <algorithm>

namespace mr::cab
{
namespace
{
constexpr double kShrink = 2.6;             // k times radius at which the outer cone lets go
constexpr double kConeFloor = 3.981072e-4;  // -34 dB, as power
constexpr double kPortLoss = 7.0;           // Q of the box, the usual value for a normal vented cabinet
constexpr double kFrameWood = 0.018;        // walls around the inside, metres

double fourthRoot (double db) noexcept { return std::pow (10.0, db / 40.0); }
} // namespace

// --- disc -----------------------------------------------------------------------
DiscTable::DiscTable()
{
    // Bessel's integral. The trapezoid rule converges as soon as there are a few more
    // points than x, because the integrand is periodic.
    value_.resize ((size_t) kSize + 2);
    value_[0] = 1.0f;
    for (int i = 1; i < kSize + 2; ++i)
    {
        const double x = (double) i / kPerUnit;
        const int n = 16 + (int) (0.6 * x);
        double sum = 0.0; // the two ends, cos (0) and cos (pi), cancel
        for (int k = 1; k < n; ++k) { const double t = dsp::kPi * k / n; sum += std::cos (t - x * std::sin (t)); }
        const double d = 2.0 * sum / n / x;
        value_[(size_t) i] = (float) (d * d);
    }
}
const DiscTable& DiscTable::get() { static const DiscTable table; return table; }

// --- grid -----------------------------------------------------------------------
void Grid::prepare (double fs)
{
    sampleRate = fs;
    length = 8192;
    while (length < 8192.0 * fs / 50000.0) length *= 2;
    bins = length / 2 + 1; step = fs / length;
    hz.resize ((size_t) bins); logHz.resize ((size_t) bins);
    for (int i = 0; i < bins; ++i)
    {
        hz[(size_t) i] = std::max ((double) i, 0.35) * step;
        logHz[(size_t) i] = std::log (hz[(size_t) i]);
    }
}

// --- one driver in one box ---------------------------------------------------------
Source::Source (const Cabinet& c, bool otherDriver) : box (c), unit (cab::driver (otherDriver ? c.otherDriver : c.driver))
{
    if (! otherDriver)
    {
        if (c.resonance > 0.0)  unit.resonance = c.resonance;
        if (c.upper > 0.0)      unit.upper = c.upper;
        if (c.compliance > 0.0) unit.compliance = c.compliance;
    }
    radius = std::sqrt (unit.area * 1.0e-4 / dsp::kPi);
    count = c.columns * c.rows;
    load = unit.compliance / (c.litres / count);
    measure();
    if (c.body != nullptr) { construction.emplace (box, geometry); character = cone (unit.key); }
}

Source Source::point (double height)
{
    Source s;
    s.isPoint = true;
    s.geometry.driverHeight = height;
    return s;
}

// The microphone stands in front of the driver at the top left. Drivers are spread
// evenly, but no wider apart than 1.15 of their frame. Where the box has several
// chambers one above the other, the drivers of each sit around the middle of theirs.
void Source::measure()
{
    Geometry& g = geometry;
    const double w = box.width / 1000.0, h = box.height / 1000.0, frame = box.frame / 1000.0;
    const double wi = w - 2.0 * kFrameWood, hi = h - 2.0 * kFrameWood - box.chassis / 1000.0, di = box.depth / 1000.0 - 0.061;
    const int each = box.rows / box.sections;   // rows of drivers in one chamber
    const double tall = (hi - (box.sections - 1) * kFrameWood) / box.sections, floor = kFrameWood + hi - tall; // of the top one
    g.inside[0] = wi; g.inside[1] = tall; g.inside[2] = di;
    const double across = std::min (wi / box.columns, 1.15 * frame), up = std::min (tall / each, 1.15 * frame);
    const double x = w / 2.0 - 0.5 * (box.columns - 1) * across, y = floor + tall / 2.0 + 0.5 * (each - 1) * up;
    g.edges[0] = x; g.edges[1] = w - x; g.edges[2] = y; g.edges[3] = h - y;
    g.driverHeight = y;
    for (int i = 0; i < box.columns; ++i)
        for (int j = 0; j < box.rows; ++j)
        {
            const int chamber = j / each, row = j % each; // counted downwards
            if ((i > 0 || j > 0) && g.numOthers < 7) g.others[g.numOthers++] = std::hypot (i * across, chamber * (tall + kFrameWood) + row * up);
        }
    std::sort (g.others, g.others + g.numOthers);

    // Standing waves of the chamber: strongest where the driver sits in a pressure maximum.
    const bool open = box.box == Box::open;
    if (! open)
    {
        const double full = box.lined ? 1.5 : 5.0;
        const auto pressure = [] (int n, double at, double size) { const double c = std::cos (n * dsp::kPi * at / size); return c * c; };
        static constexpr int kinds[9][3] { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 2, 0, 0 }, { 0, 2, 0 }, { 1, 1, 0 }, { 1, 0, 1 }, { 0, 1, 1 }, { 0, 0, 2 } };
        for (const auto& k : kinds)
        {
            const double hz = kSound / 2.0 * std::hypot (k[0] / wi, k[1] / tall, k[2] / di);
            const double db = full * pressure (k[0], x - kFrameWood, wi) * pressure (k[1], y - floor, tall) * (k[0] + k[1] + k[2] > 1 ? 0.7 : 1.0);
            if (db > 0.15 && hz < 1500.0) g.waves[g.numWaves++] = { hz, db };
        }
    }
    // First bending mode of the back panel, simply supported.
    const double speed = box.particleBoard ? 2300.0 : 3400.0, panel = open ? 0.3 * hi : tall;
    g.panelHz = 0.453 * speed * box.panel / 1000.0 * (1.0 / (wi * wi) + 1.0 / (panel * panel)) * (box.brace ? 1.6 : 1.0);
    g.panelDb = box.lined ? 0.8 : 1.6;
}

double Source::qTotal (double damping) const noexcept
{
    const double electrical = unit.qElectrical * (1.0 + unit.impedance / damping / unit.resistance);
    return electrical * unit.qMechanical / (electrical + unit.qMechanical);
}

LowEnd Source::lowEnd (double damping) const noexcept
{
    LowEnd l;
    if (isPoint) return l;
    l.resonance = unit.resonance; l.q = qTotal (damping);
    if (box.box == Box::vented) { l.kind = LowEnd::Kind::vented; l.tuning = box.tuning; l.load = load; return l; }
    l.kind = LowEnd::Kind::closed;
    if (box.box != Box::open) { const double stiffer = std::sqrt (1.0 + load); l.resonance *= stiffer; l.q *= stiffer; }
    return l;
}

// With s = j f:  closed  s^2 / (s^2 + s f0 / Q + f0^2)
//                vented  cone s^2 P / D, port -s^2 (s fb / 7 + fb^2) / D,
//                        P = s^2 + s fb / 7 + fb^2,  D = (s^2 + s fs / Q + fs^2) P + load fs^2 s^2
LowEnd::Flow LowEnd::at (double hz) const noexcept
{
    const double f2 = hz * hz;
    if (kind == Kind::flat) return { 1.0, 0.0, 0.0, 0.0 };
    const double ar = resonance * resonance - f2, ai = hz * resonance / q;
    if (kind == Kind::closed)
    {
        const double k = -f2 / (ar * ar + ai * ai);
        return { k * ar, -k * ai, 0.0, 0.0 };
    }
    const double leak = hz * tuning / kPortLoss, pr = tuning * tuning - f2;
    const double dr = ar * pr - ai * leak - load * resonance * resonance * f2, di = ar * leak + ai * pr;
    const double k = f2 / (dr * dr + di * di), t2 = tuning * tuning;
    return { -k * (pr * dr + leak * di), -k * (leak * dr - pr * di), k * (t2 * dr + leak * di), k * (leak * dr - t2 * di) };
}

double Source::coneDb (double hz) const noexcept
{
    double power = 1.0 / (1.0 + std::pow (hz / unit.upper, 2.0 * unit.order));
    for (const auto& m : unit.modes) power *= peakPower (hz, m.hz, m.q, fourthRoot (m.db));
    return 10.0 * std::log10 (power + kConeFloor);
}

double Source::boxDb (double hz) const noexcept
{
    double power = peakPower (hz, geometry.panelHz, 5.0, fourthRoot (geometry.panelDb));
    if (box.box == Box::open) power *= peakPower (hz, kSound / (4.0 * (geometry.inside[2] + 0.1)), 2.5, fourthRoot (2.0 * box.openness));
    for (int i = 0; i < geometry.numWaves; ++i)
    {
        const auto& w = geometry.waves[i];
        power *= peakPower (hz, w.hz, 7.0, fourthRoot (-w.db)) * peakPower (hz, 1.12 * w.hz, 7.0, fourthRoot (0.5 * w.db));
    }
    return 10.0 * std::log10 (power);
}

double Source::radiatingRadius (double hz) const noexcept
{
    if (isPoint) return radius;
    const double x = hz * kTau * radius / (kShrink * kSound);
    return std::max (radius / std::sqrt (1.0 + x * x), std::min (unit.coil / 2000.0, radius));
}

void Source::prepare (const Grid& grid)
{
    const DiscTable& table = DiscTable::get();
    fixedLog.assign ((size_t) grid.bins, 0.0f); active.assign ((size_t) grid.bins, (float) radius); disc.assign ((size_t) grid.bins, 1.0f);
    if (isPoint) return;

    // As coneDb() and boxDb(), but with the powers of ten taken once.
    struct Peak { double hz, q, a; };
    std::vector<Peak> cone, inside;
    const double shift = box.body != nullptr ? box.body->shift : 1.0, vigour = box.body != nullptr ? box.body->vigour : 1.0;
    for (const auto& m : unit.modes) cone.push_back ({ m.hz * shift, m.q, fourthRoot (m.db * vigour) });
    double slope = 1.0;
    if (character != nullptr)
    {
        const LowEnd low = lowEnd (10.0);
        cone.push_back ({ 1.15 * low.resonance, 1.2, fourthRoot (character->thump) });
        cone.push_back ({ character->dip.hz, character->dip.q, fourthRoot (character->dip.db) }); // the cone still moves as one: the box does not shift it
        for (const Mode* m : { &character->crest, &character->second, &character->top }) cone.push_back ({ m->hz * shift, m->q, fourthRoot (m->db * vigour) });
        slope = std::pow (10.0, character->slope / 10.0);
    }
    inside.push_back ({ geometry.panelHz, 5.0, fourthRoot (geometry.panelDb) });
    if (box.box == Box::open) inside.push_back ({ kSound / (4.0 * (geometry.inside[2] + 0.1)), 2.5, fourthRoot (2.0 * box.openness) });
    for (int i = 0; i < geometry.numWaves; ++i)
    {
        inside.push_back ({ geometry.waves[i].hz, 7.0, fourthRoot (-geometry.waves[i].db) });
        inside.push_back ({ 1.12 * geometry.waves[i].hz, 7.0, fourthRoot (0.5 * geometry.waves[i].db) });
    }
    for (size_t i = 0; i < (size_t) grid.bins; ++i)
    {
        const double hz = grid.hz[i];
        double a = 1.0 / (1.0 + std::pow (hz / unit.upper, 2.0 * unit.order)), b = 1.0;
        for (const auto& p : cone)   a *= peakPower (hz, p.hz, p.q, p.a);
        for (const auto& p : inside) b *= peakPower (hz, p.hz, p.q, p.a);
        if (slope != 1.0) { const double x = hz / 4500.0; a *= (1.0 + slope * x * x) / (1.0 + x * x); }
        fixedLog[i] = (float) (0.5 * std::log ((a + kConeFloor) * b));
        const double r = radiatingRadius (hz);
        active[i] = (float) r;
        disc[i] = (float) std::sqrt (table.squared (kTau * hz / kSound * r));
    }
    if (! construction) return;
    for (auto* v : { &directRe, &directIm, &behindRe, &behindIm }) v->resize ((size_t) grid.bins);
    for (size_t i = 0; i < (size_t) grid.bins; ++i)
    {
        const Complex d = construction->direct (grid.hz[i]), b = construction->behind (grid.hz[i]) * d;
        directRe[i] = (float) d.real(); directIm[i] = (float) d.imag(); behindRe[i] = (float) b.real(); behindIm[i] = (float) b.imag();
    }
}

double curveDb (const Microphone& m, double hz) noexcept
{
    const auto c = m.curve;
    if (c.empty()) return 0.0;
    const auto octaves = [] (double a, double b) { return std::log2 (a / b); };
    if (hz <= c.front().hz)
    {
        const double slope = (c[1].db - c[0].db) / octaves (c[1].hz, c[0].hz);
        return c[0].db + std::clamp (slope, 6.0, 18.0) * octaves (hz, c[0].hz);
    }
    if (hz >= c.back().hz) return c.back().db - 24.0 * octaves (hz, c.back().hz);
    size_t i = 1;
    while (c[i].hz < hz) ++i;
    return c[i - 1].db + (c[i].db - c[i - 1].db) * octaves (hz, c[i - 1].hz) / octaves (c[i].hz, c[i - 1].hz);
}
} // namespace mr::cab
