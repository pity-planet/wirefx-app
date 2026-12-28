#include "BrownTank.h"
#include "../../core/CircuitEffect.h"
#include "Sections.h"
#include "Springs.h"
#include "Wires.h"

namespace mr::reverb
{
namespace brown
{
using circuit::Circuit;
using circuit::Taper;

void buildFirstStage (Circuit& c)
{
    c.input ("grid");
    c.supply ("supply", "0", 250.0);
    c.R ("grid", "0", 1.0e6);
    c.triode ("plate", "grid", "cathode", driverTriode());
    c.R ("cathode", "0", 1500.0);     c.C ("cathode", "0", 25.0e-6);
    c.R ("plate", "joint", 100.0e3);  c.R ("joint", "supply", 10.0e3);
    // What hangs on the joint; the next piece has it again and is fed by the voltage here.
    c.C ("joint", "dwell", 0.01e-6);  c.R ("dwell", "0", 250.0e3);
    c.output ("joint");
}

namespace
{
// Koren's triode with its slopes.
struct Plate { double at, grid, plate; };
Plate plateOf (const circuit::TriodeModel& m, double g, double p) noexcept
{
    if (p <= 0.0) return { 1.0e-9 * p, 0.0, 1.0e-9 };
    const double q = 1.0 / std::sqrt (m.kvb + p * p), a = m.kp * (1.0 / m.mu + g * q);
    if (a < -40.0) return { 1.0e-9 * p, 0.0, 1.0e-9 };
    const double x = std::exp (std::min (a, 40.0)), soft = a > 40.0 ? a : std::log1p (x), rise = x / (1.0 + x);
    const double e = p / m.kp * soft, i = 2.0 * (m.ex == 1.0 ? e : std::pow (e, m.ex)) / m.kg1, d = m.ex * i / e;
    return { i + 1.0e-9 * p, d * p * rise * q, d * (soft / m.kp - p * p * g * rise * q * q * q) + 1.0e-9 };
}
// Grid current with its slope, the law of the shared solver.
struct Contact { double at, slope; };
Contact contactOf (const circuit::TriodeModel& m, double g) noexcept
{
    if (g < -2.5) return { 0.0, 0.0 };
    const double x = std::exp (std::min (12.0 * g, 40.0)), soft = (12.0 * g > 40.0 ? 12.0 * g : std::log1p (x)) / 12.0, root = std::sqrt (soft);
    return { m.gridG * soft * root, 1.5 * m.gridG * root * x / (1.0 + x) };
}
constexpr double kRest = 24.9, kContact = 1.0e3, kDiodeCurrent = 1.0e-9, kLeak = 220.0e3;
constexpr double kStageSupply = 250.0, kStageCathode = 1500.0, kStagePlate = 100.0e3, kStageJoint = 10.0e3, kStageLoad = 250.0e3;
} // namespace

bool FirstStage::prepare (double fs)
{
    gCathode_ = 2.0 * fs * 25.0e-6; gCoupling_ = 2.0 * fs * 0.01e-6; gBranch_ = 1.0 / (kStageLoad + 1.0 / gCoupling_);
    double lo = 0.0, hi = kStageSupply / kStagePlate;
    for (int i = 0; i < 80; ++i)
    {
        const double x = 0.5 * (lo + hi), k = kStageCathode * x;
        (plateOf (driverTriode(), -k, kStageSupply - (kStagePlate + kStageJoint) * x - k).at > x ? lo : hi) = x;
    }
    idleCurrent_ = 0.5 * (lo + hi); idleCathode_ = kStageCathode * idleCurrent_;
    idleJoint_ = kStageSupply - kStageJoint * idleCurrent_; idlePlate_ = idleJoint_ - kStagePlate * idleCurrent_;
    failures_ = 0;
    reset();
    return idleCurrent_ > 1.0e-6;
}
void FirstStage::reset() noexcept { cathode_ = gCathode_ * idleCathode_; coupling_ = gCoupling_ * idleJoint_; current_ = before_ = idleCurrent_; }

double FirstStage::process (double grid) noexcept
{
    // With the capacitors as conductances and known currents, for a cathode voltage k:
    //   plate current  i = (1 / Rk + gCathode) k - cathode - grid current
    //   joint          j = (supply / Rj + gBranch e - i) / (1 / Rj + gBranch),  e the charge of the coupling
    //   plate          p = j - Rp i
    // and the valve has to agree. The source is stiff, so a grid above the cathode costs
    // it nothing, but the current of that grid lifts the cathode.
    const double gK = 1.0 / kStageCathode + gCathode_, e = coupling_ / gCoupling_, rJ = 1.0 / (1.0 / kStageJoint + gBranch_);
    const double j0 = (kStageSupply / kStageJoint + gBranch_ * e) * rJ, down = rJ + kStagePlate;
    // The difference falls steadily with k: every try shuts one side of the answer out.
    // Newton starts where the last two currents point to; a step of a microampere
    // leaves an error far below that, for it closes in quadratically.
    double k = (2.0 * current_ - before_ + cathode_) / gK, i = current_, lo = -50.0, hi = 300.0; bool done = false;
    for (int it = 0; it < 80 && ! done; ++it)
    {
        const Contact g = contactOf (driverTriode(), grid - k);
        i = gK * k - cathode_ - g.at;
        const Plate v = plateOf (driverTriode(), grid - k, j0 - down * i - k);
        (v.at > i ? lo : hi) = k;
        const double step = (v.at - i) / (v.grid + v.plate + (gK + g.slope) * (1.0 + down * v.plate)), next = k + step;
        done = std::abs (step) * gK < 1.0e-6;
        k = next > lo && next < hi ? next : (done ? k : 0.5 * (lo + hi));
    }
    if (! done) ++failures_;
    if (! std::isfinite (k)) { ++failures_; reset(); return 0.0; }
    i = gK * k - cathode_ - contactOf (driverTriode(), grid - k).at;
    before_ = current_; current_ = i;
    const double j = j0 - rJ * i, through = gBranch_ * (j - e), held = (through + coupling_) / gCoupling_;
    cathode_ = 2.0 * gCathode_ * k - cathode_;
    coupling_ = 2.0 * gCoupling_ * held - coupling_;
    return j - idleJoint_;
}

int buildSecondStage (Circuit& c)
{
    c.input ("joint");
    c.supply ("supply", "0", 250.0);
    c.C ("joint", "top", 0.01e-6);
    const int dwell = c.pot ("0", "grid", "top", 250.0e3, Taper::linear);
    c.triode ("plate", "grid", "cathode", driverTriode());
    c.R ("cathode", "0", 1500.0);
    c.R ("plate", "supply", 100.0e3);
    c.C ("plate", "out", 0.002e-6);   c.R ("out", "0", 220.0e3);
    // Grid current of the output valve: it starts where the grid meets the cathode,
    // which stands at 25.6 V. A diode needs 0.7 V for a milliampere.
    c.supply ("rest", "0", kRest);
    c.R ("out", "contact", kContact); c.diode ("contact", "rest", { kDiodeCurrent, 2.0 });
    c.output ("out");
    return dwell;
}

bool SecondStage::prepare (double fs)
{
    gFirst_ = 2.0 * fs * 0.01e-6; gSecond_ = 2.0 * fs * 0.002e-6;
    gOut_ = 1.0 / (kStagePlate + 1.0 / gSecond_);
    double lo = 0.0, hi = kStageSupply / kStagePlate;
    for (int i = 0; i < 80; ++i)
    {
        const double x = 0.5 * (lo + hi), k = kStageCathode * x;
        (plateOf (driverTriode(), -k, kStageSupply - kStagePlate * x - k).at > x ? lo : hi) = x;
    }
    idleCathode_ = kStageCathode * lo; idleBias_ = -idleCathode_; idlePlate_ = kStageSupply - kStagePlate * lo;
    failures_ = 0;
    dwell (position_);
    reset();
    return lo > 1.0e-6;
}
void SecondStage::reset() noexcept { first_ = 0.0; second_ = gSecond_ * idlePlate_; bias_ = before_ = idleBias_; diode_ = 0.0; }
void SecondStage::dwell (double position) noexcept
{
    position_ = std::clamp (position, 0.0, 1.0);
    const double upper = kStageLoad * (1.0 - position_) + 1.0, lower = kStageLoad * position_ + 1.0; // an ohm is left at the ends of the track
    gIn_ = 1.0 / (upper + 1.0 / gFirst_);
    rGrid_ = 1.0 / (gIn_ + 1.0 / lower);
}

double SecondStage::process (double joint) noexcept
{
    // For a voltage w between grid and cathode:
    //   grid      g = g0 - rGrid * grid current (w),   g0 from the joint through 0.01 uF and Dwell
    //   cathode   k = g - w, and through 1500 ohm flows  i + grid current = k / Rk
    //   plate     (supply - p) / Rp = i + what 0.002 uF passes on to the output valve
    // and the valve has to agree with i.
    constexpr double vt = 2.0 * circuit::kVt;
    const double e1 = first_ / gFirst_, e2 = second_ / gSecond_, g0 = gIn_ * (joint - e1) * rGrid_;
    double w = 2.0 * bias_ - before_, lo = -400.0, hi = 400.0, i = 0.0, g = 0.0, o = 0.0, passed = 0.0;
    double d = diode_;
    bool done = false;
    const auto follow = [&] (double x, Contact& c, double& slope) noexcept
    {
        c = contactOf (driverTriode(), x);
        g = g0 - rGrid_ * c.at;
        i = (g - x) / kStageCathode - c.at;
        // Everything between the plate's supply and the next grid, seen from that grid.
        const double open = kStageSupply - e2 - kStagePlate * i;
        o = gOut_ * open / (gOut_ + 1.0 / kLeak);
        double load = 1.0 / kLeak;
        if (o > kRest - 0.2) // that grid begins to draw current through its contact
        {
            for (int n = 0; n < 40; ++n)
            {
                const double x2 = std::exp (std::min (d / vt, 40.0)), a = kDiodeCurrent * (x2 - 1.0), s = kDiodeCurrent * x2 / vt;
                o = kRest + d + kContact * a;
                const double off = gOut_ * (open - o) - o / kLeak - a, step = off / ((gOut_ + 1.0 / kLeak) * (1.0 + kContact * s) + s);
                load = 1.0 / kLeak + s / (1.0 + kContact * s);
                d += step > 2.0 * vt && d + step > 0.4 ? vt * std::log1p (step / vt) : step; // no leap up the steep side
                if (std::abs (step) < 1.0e-7) break;
            }
        }
        passed = gOut_ * (open - o);
        // Change of the plate voltage with i.
        slope = -1.0 / (1.0 / kStagePlate + 1.0 / (1.0 / gSecond_ + 1.0 / load));
    };
    for (int it = 0; it < 80 && ! done; ++it)
    {
        Contact c {}; double dp = 0.0;
        follow (w, c, dp);
        const double k = g - w, p = kStageSupply - kStagePlate * (i + passed);
        const Plate v = plateOf (driverTriode(), w, p - k);
        (v.at > i ? hi : lo) = w;                            // the valve's current rises with w, the other one falls
        const double dk = -rGrid_ * c.slope - 1.0, di = dk / kStageCathode - c.slope;
        const double step = (i - v.at) / (v.grid + v.plate * (dp * di - dk) - di), next = w + step;
        done = std::abs (step) < 1.0e-4;
        if (done)
        {
            // The last bit of the way is so short that everything is straight along it:
            // what is left of the error grows with its square.
            const double more = di * step, less = (-dp / kStagePlate - 1.0) * more;   // through the valve, on to the next grid
            w = next; g -= rGrid_ * c.slope * step; i += more; o -= kStagePlate * more + less / gOut_; passed += less;
        }
        else w = next > lo && next < hi ? next : 0.5 * (lo + hi);
    }
    if (! done) { ++failures_; Contact c {}; double dp = 0.0; follow (w, c, dp); }
    if (! std::isfinite (w)) { ++failures_; reset(); return 0.0; }
    before_ = bias_; bias_ = w; diode_ = o > kRest - 0.2 ? d : 0.0;
    const double in = gIn_ * (joint - e1 - g);
    first_ = 2.0 * (in + first_) - first_;                   // twice the conductance times the capacitor's voltage, less the old
    second_ = 2.0 * (passed + second_) - second_;
    return o;
}

RecoveryPots buildRecovery (Circuit& c)
{
    c.input ("coil");
    c.input ("dry");
    c.supply ("supply", "0", 250.0);
    // 200 ohm and 270 mH of the pickup coil lead to the grid; it draws no current.
    c.R ("coil", "grid", 200.0);
    c.triode ("plate", "grid", "cathode", recoveryTriode());
    c.R ("cathode", "0", 1500.0);     c.C ("cathode", "0", 250.0e-6);
    c.R ("plate", "supply", 100.0e3);
    c.C ("plate", "a", 0.1e-6);
    RecoveryPots pots;
    pots.tone = c.pot ("b", "w", "a", 50.0e3, Taper::linear);     c.C ("b", "0", 0.01e-6);
    c.C ("w", "wet", 250.0e-12);
    // Dry side: a follower that swings a few volts out of a hundred.
    c.C ("dry", "g", 0.05e-6);        c.R ("g", "supply", 2.2e6);  c.R ("g", "0", 2.2e6);
    c.triode ("supply", "g", "k", recoveryTriode());
    c.R ("k", "0", 100.0e3);          c.C ("k", "through", 0.1e-6);
    pots.mixer = c.pot ("through", "out", "wet", 250.0e3, Taper::linear);
    c.R ("out", "0", 1.0e6);                                       // the amplifier behind it
    c.output ("out");
    return pots;
}

SmallSignal smallSignal (const circuit::TriodeModel& m, double vg, double vp) noexcept
{
    const auto current = [&m] (double g, double p) { const double s = std::sqrt (m.kvb + p * p), e = p / m.kp * std::log1p (std::exp (m.kp * (1.0 / m.mu + g / s))); return 2.0 * std::pow (e, m.ex) / m.kg1; };
    const double gm = (current (vg + 0.001, vp) - current (vg - 0.001, vp)) / 0.002, gp = (current (vg, vp + 0.1) - current (vg, vp - 0.1)) / 0.2;
    return { gm / gp, 1.0 / gp };
}

bool buildLinearRecovery (Recovery& r, double fs)
{
    Circuit whole;
    buildRecovery (whole);
    if (! whole.prepare (fs)) return false;
    const auto& v = whole.operatingPoint(); // grid and plate against the cathode, first the recovery valve, then the follower
    const SmallSignal first = smallSignal (recoveryTriode(), v[0], v[1]), follower = smallSignal (recoveryTriode(), v[2], v[3]);
    r.wetGain = -first.mu; r.dryGain = follower.mu / (follower.mu + 1.0);

    Circuit& c = r.circuit;
    c = {};
    c.input ("coil");                 c.input ("dry");
    c.R ("coil", "plate", first.rp);  c.R ("plate", "0", 100.0e3);     // the cathode capacitor holds its cathode still above 1 Hz
    c.C ("plate", "a", 0.1e-6);
    r.pots.tone = c.pot ("b", "w", "a", 50.0e3, Taper::linear);        c.C ("b", "0", 0.01e-6);
    c.C ("w", "wet", 250.0e-12);
    c.C ("dry", "g", 0.05e-6);        c.R ("g", "0", 1.1e6);           // two times 2.2 M
    c.opampIdeal ("g", "s", "s");     c.R ("s", "k", follower.rp / (follower.mu + 1.0));
    c.R ("k", "0", 100.0e3);          c.C ("k", "through", 0.1e-6);
    r.pots.mixer = c.pot ("through", "out", "wet", 250.0e3, Taper::linear);
    c.R ("out", "0", 1.0e6);
    c.output ("out");
    return c.prepare (fs);
}

PowerStage::Slopes PowerStage::slopes (double vg, double vp, double vs) noexcept
{
    constexpr double mu = 6.79, ex = 1.35, kg1 = 4711.0, kg2 = 14820.0, kp = 60.0, kvb = 34.0;
    vs = std::max (vs, 1.0);
    const double a = kp * (1.0 / mu + vg / vs), x = std::exp (std::min (a, 40.0));
    const double soft = a > 40.0 ? a : std::log1p (x), rise = x / (1.0 + x);
    const double e = vs / kp * soft + 1.0e-12, eG = rise, eS = soft / kp - vg * rise / vs;
    const double space = 2.0 * std::pow (e, ex) / kg1, spaceE = ex * space / e;
    Slopes s {};
    if (vp > 0.0)
    {
        const double t = std::atan (vp / kvb);
        s.at.plate = space * t; s.plateG = spaceE * eG * t; s.plateS = spaceE * eS * t; s.plateP = space * kvb / (kvb * kvb + vp * vp) + 1.0e-9;
    }
    else { s.at.plate = 1.0e-7 * vp; s.plateP = 1.0e-7; }
    // Without a plate voltage the screen takes over what the plate cannot.
    const double root = std::sqrt (e), over = 0.6 * std::exp (-std::max (vp, 0.0) / kvb);
    s.at.screen = e * root / kg2 * (1.0 + over);
    const double screenE = 1.5 * root / kg2 * (1.0 + over);
    s.screenG = screenE * eG; s.screenS = screenE * eS; s.screenP = vp > 0.0 ? -e * root / kg2 * over / kvb : 0.0;
    return s;
}
PowerStage::Currents PowerStage::pentode (double vg, double vp, double vs) noexcept { return slopes (vg, vp, vs).at; }

void PowerStage::prepare (double fs) noexcept
{
    fs_ = fs;
    // Everything on the secondary side seen from the primary.
    const double n2 = kTurns * kTurns, henries = kLeakage + kCoilHenries * n2;
    rLoad_ = kCoilOhms * n2;
    gMain_ = 1.0 / (2.0 * fs * kPrimary);
    gLoad_ = 1.0 / (2.0 * fs * henries + rLoad_);
    gCap_ = 2.0 * fs * kCathodeCap;

    // Rest: no voltage across the primary, all of the plate current in it.
    double lo = 1.0, hi = 60.0;
    for (int i = 0; i < 60; ++i)
    {
        const double k = 0.5 * (lo + hi);
        double p = kSupply;
        for (int j = 0; j < 30; ++j) p = kSupply - kWinding * pentode (-k, p - k, kSupply - k).plate;
        const Currents c = pentode (-k, p - k, kSupply - k);
        ((c.plate + c.screen) * kCathode > k ? lo : hi) = k;
        idleCathode_ = k; idlePlate_ = p; idleCurrent_ = c.plate;
    }
    idleMain_ = idleCurrent_; idleCap_ = gCap_ * idleCathode_;
    failures_ = 0;
    reset();
}

void PowerStage::reset() noexcept { main_ = idleMain_; load_ = 0.0; cap_ = idleCap_; cathode_ = cathodeBefore_ = idleCathode_; plate_ = plateBefore_ = idlePlate_; }

double PowerStage::process (double grid) noexcept
{
    // Two unknowns, the voltages of cathode and plate. With the trapezoidal rule every
    // coil and capacitor is a conductance and a known current:
    //   primary     i = gMain v + main        coil    i = gLoad v + load
    //   cathode     i = (1 / Rk + gCap) vk - cap
    const double gAll = gMain_ + gLoad_ + 1.0 / kIron, gK = 1.0 / kCathode + gCap_, known = main_ + load_;
    // It starts where the last two answers point to.
    double k = 2.0 * cathode_ - cathodeBefore_, p = 2.0 * plate_ - plateBefore_;
    Slopes c = slopes (grid - k, p - k, kSupply - k);
    const auto f1 = [&] (const Currents& x, double vk) { return (x.plate + x.screen + cap_) / gK - vk; };
    const auto f2 = [&] (const Currents& x, double vp) { return kSupply - kWinding * x.plate - (x.plate - known) / gAll - vp; };
    double r1 = f1 (c.at, k), r2 = f2 (c.at, p);
    bool done = false;
    for (int it = 0; it < 40 && ! done; ++it)
    {
        // A higher cathode lowers all three voltages of the valve at once.
        const double plateK = -(c.plateG + c.plateP + c.plateS), screenK = -(c.screenG + c.screenP + c.screenS), pull = kWinding + 1.0 / gAll;
        const double a = (plateK + screenK) / gK - 1.0, b = (c.plateP + c.screenP) / gK, d = -pull * plateK, e = -pull * c.plateP - 1.0, det = a * e - b * d;
        double dk = -(e * r1 - b * r2) / det, dp = -(a * r2 - d * r1) / det;
        const double was = std::abs (r1) + 1.0e-2 * std::abs (r2);
        if (was < 1.0e-3) // so near that the rest is straight, the current included
        {
            c.at.plate += plateK * dk + c.plateP * dp; k += dk; p += dp; done = true;
            break;
        }
        // Halve the step while it does not help.
        for (int half = 0; half < 12; ++half, dk *= 0.5, dp *= 0.5)
        {
            const Slopes n = slopes (grid - k - dk, p + dp - k - dk, kSupply - k - dk);
            const double n1 = f1 (n.at, k + dk), n2 = f2 (n.at, p + dp), is = std::abs (n1) + 1.0e-2 * std::abs (n2);
            if (is < was || half == 11 || was < 1.0e-9) { c = n; r1 = n1; r2 = n2; k += dk; p += dp; done = is < 1.0e-6; break; }
        }
        done = done || (std::abs (dk) < 1.0e-5 && std::abs (dp) < 1.0e-3);
    }
    if (! done) ++failures_;
    if (! std::isfinite (k) || ! std::isfinite (p)) { ++failures_; reset(); return 0.0; }
    cathodeBefore_ = cathode_; plateBefore_ = plate_; cathode_ = k; plate_ = p;

    const double v = (c.at.plate - known) / gAll;                 // across the primary
    const double main = gMain_ * v + main_, load = gLoad_ * v + load_;
    main_ = main + gMain_ * v;
    // The coil has a resistance in series with its inductance.
    load_ = load * (1.0 - 2.0 * rLoad_ * gLoad_) + gLoad_ * v;
    cap_ = 2.0 * gCap_ * k - cap_;
    return load * kTurns;
}
} // namespace brown

namespace
{
using namespace knob;

// The pan behind the valves: two long springs, there and back. The drive coil does not only
// send a wave through them, it also shakes them, the more the harder it is driven: their
// lengths tremble for as long as the coil is loud. That is the splash of a full Dwell.
class ShakenPan
{
public:
    static constexpr double kShakeMs = 0.16;
    void prepare (double fs, const Coil (&coils)[2])
    {
        rate_.prepare (fs); const double r = rate_.rate();
        for (size_t i = 0; i < 2; ++i)
        {
            coil_[i] = coils[i]; auto& s = part_[i];
            s.fit (coils[i].seconds * r, coils[i].transition, r, Row::kSections, 4); s.plain = std::round (s.plain);
            for (size_t w = 0; w < 2; ++w) line_[2 * i + w].prepare (s.plain + 0.004 * r);
        }
        fall_ = (float) std::exp (-1.0 / (0.05 * r)); soft_ = (float) (1.0 - std::exp (-2.0 * kPi * 11.0 / r)); reach_ = (float) (kShakeMs * 0.001 * r);
    }
    void clear() noexcept
    {
        rate_.clear(); row_.clear(); for (auto& l : line_) l.clear(); for (auto& e : end_) e.reset();
        noise_ = dsp::Noise (0x6F15u); loud_ = 0.0f; for (float& t : tremble_) t = 0.0f;
    }
    void decay (double seconds, double high) noexcept
    {
        const double r = rate_.rate(), d = seconds * r; seconds_ = seconds;
        for (size_t i = 0; i < 2; ++i)
        {
            auto& s = part_[i]; s.last (d);
            const double hz = std::min (0.88 * coil_[i].transition, 0.44 * r), lost = 48.0 * s.delay (2.0 * kPi * hz / r) / d * std::max (0.0, 1.0 / high - 1.0);
            for (size_t w = 0; w < 2; ++w) { row_.set ((int) (2 * i + w), s.angle, s.radius, s.keep); end_[2 * i + w].highShelf (r, hz, 0.7, -2.0 * lost); }
        }
    }
    double shown (double hz) const noexcept
    {
        const double r = rate_.rate(), there = part_[0].delay (2.0 * kPi * hz / r), lost = 60.0 * there / (seconds_ * r);
        return 60.0 * there / r / (lost - dsp::gainToDb (end_[0].magnitude (r, hz)));
    }
    // Amperes in the drive coil; `full` is where the coil gives out.
    void process (float drive, float full, float* pickup) noexcept
    {
        pickup[0] = rate_.next (0); pickup[1] = rate_.next (1);
        float x; if (! rate_.feed (drive, x)) return;
        loud_ = std::max (std::abs (x) / full, loud_ * fall_);
        float in[4], out[4];
        for (size_t i = 0; i < 2; ++i)
        {
            tremble_[i] += soft_ * ((float) noise_.next() - tremble_[i]);
            const float off = reach_ * std::min (1.0f, 1.5f * loud_ * loud_) * std::clamp (24.0f * tremble_[i], -3.0f, 3.0f);
            for (size_t w = 0; w < 2; ++w) in[2 * i + w] = (float) part_[i].held * line_[2 * i + w].read (part_[i].plain - 1.0 + (std::abs (off) < 1.0e-3f ? 0.0 : (double) off));
        }
        row_.run (in, out);
        for (size_t i = 0; i < 2; ++i)
        {
            const float there = settled ((float) end_[2 * i].process (out[2 * i])), home = settled ((float) end_[2 * i + 1].process (out[2 * i + 1]));
            line_[2 * i].push (x - home); line_[2 * i + 1].push (-there);
            rate_.give ((int) i, there);
        }
    }
private:
    using Row = wire::Chirps<4, 4, 12>;
    wire::LowRate<2> rate_;
    Row row_;
    std::array<wire::Stretch, 2> part_;
    std::array<wire::Wire, 4> line_;
    std::array<dsp::Biquad, 4> end_;
    std::array<Coil, 2> coil_;
    dsp::Noise noise_ { 0x6F15u };
    double seconds_ = 3.4;
    float loud_ = 0.0f, fall_ = 0.99f, soft_ = 0.01f, reach_ = 2.0f, tremble_[2] {};
};

// --- Brown Tank ---------------------------------------------------------------------------
class BrownTank : public ReverbBlock
{
public:
    enum { dwellP, mixerP, toneP, decayP, predelayP, levelP, lowcutP, highcutP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr Coil kCoils[2] { { 0.033, 4100.0 }, { 0.041, 4500.0 } };

    int numReadouts() const noexcept override { return kBands + 1; }
    const char* readoutName (int i) const noexcept override { return i == kBands ? "Solver failures" : ReverbBlock::readoutName (i); }
    float readout (int i) const noexcept override { return i == kBands ? failures_.load (std::memory_order_relaxed) : ReverbBlock::readout (i); }

protected:
    void build() override
    {
        slow_.prepare (fs_, 22000.0);
        const double rate = slow_.rate();
        ready_ = first_.prepare (rate) && second_.prepare (rate);
        lead_.lowpass (rate, 7500.0, 0.70710678);
        for (auto& c : recovery_) ready_ = brown::buildLinearRecovery (c, fs_) && ready_;
        power_.prepare (rate);
        delay_.prepare (fs_, 200.0); low_.prepare (fs_); high_.prepare (fs_);
        pan_.prepare (rate, kCoils);
        for (auto& h : above_) h.prepare (rate, 0.045);
        for (auto* g : { &dwell_, &mixer_, &tone_ }) g->prepare (fs_, 25.0);
    }
    void clear() noexcept override
    {
        slow_.clear(); lead_.reset(); first_.reset(); second_.reset(); power_.reset();
        for (auto& c : recovery_) c.circuit.reset();
        delay_.clear(); low_.clear(); high_.clear(); pan_.clear(); for (auto& f : top_) f.reset(); for (auto& h : above_) h.clear();
    }
    void settings (bool now) noexcept override
    {
        levels (0.0, dsp::dbToGain (value (levelP)));
        dwell_.set (0.1 * value (dwellP)); mixer_.set (0.1 * value (mixerP)); tone_.set (0.1 * value (toneP));
        delay_.set (value (predelayP), now);
        low_.set (value (lowcutP), ! atMin (lowcutP), now); high_.set (value (highcutP), ! atMax (highcutP), now);
        trails (isOn (trailsP), value (decayP) + 0.001 * value (predelayP) + 0.3);
        if (due_ == 0 && decay_ != value (decayP)) due_ = 1;
        decay_ = value (decayP);
        if (now) { for (auto* g : { &dwell_, &mixer_, &tone_ }) g->snap(); turn(); design(); for (auto& f : top_) f.lowpass (slow_.rate(), 5000.0, 0.70710678); }
    }
    void tick() noexcept override
    {
        const bool moving = ! (dwell_.resting() && mixer_.resting() && tone_.resting());
        for (auto* g : { &dwell_, &mixer_, &tone_ }) g->tick();
        if (moving) turn();
        low_.tick(); high_.tick();
        if (due_ > 0 && ++due_ > 30) design();
        failures_.store ((float) (first_.failures() + second_.failures() + power_.failures() + (ready_ ? 0 : 1000000)), std::memory_order_relaxed);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        if (! ready_) return;
        float xl[kGrid], xr[kGrid];
        for (int i = 0; i < n; ++i) xl[i] = xr[i] = 0.5f * (l[i] + r[i]);
        delay_.process (xl, xr, n);
        for (int i = 0; i < n; ++i)
        {
            // Valves and springs run at 22 to 24 kHz. The springs pass nothing above 5.7 kHz, and what
            // the valves add could only fold down there from above 17 kHz: with the top of the input
            // kept out of them there is nothing.
            const float in = xl[i];
            xl[i] = slow_.next (0); xr[i] = slow_.next (1);
            float now;
            if (! slow_.feed (in, now)) continue;
            const double amps = power_.process (second_.process (first_.process (lead_.process (now) * kIntoTank))), u = amps / kSaturation;
            const double drive = amps / std::sqrt (1.0 + u * u);
            float pickup[2] {};
            pan_.process ((float) drive, (float) kSaturation, pickup);
            // One pickup coil hears both springs; for the right side the second one is turned round.
            const float a = pickup[0] + kAbove * above_[0].process ((float) drive), b = pickup[1] + kAbove * above_[1].process ((float) drive);
            slow_.give (0, (float) top_[0].process (kMakesUp * kPickup * (a + b)));
            slow_.give (1, (float) top_[1].process (kMakesUp * kPickup * (a - b)));
        }
        low_.process (xl, xr, n); high_.process (xl, xr, n);
        for (int i = 0; i < n; ++i)
        {
            auto& one = recovery_[0]; auto& two = recovery_[1];
            const double dry = one.dryGain * kFullScaleVolts, left[2] { one.wetGain * xl[i], dry * l[i] }, right[2] { one.wetGain * xr[i], dry * r[i] };
            one.circuit.processMulti (left);
            outL[i] = (float) (one.circuit.out (0) / kFullScaleVolts);
            two.circuit.processMulti (right);
            outR[i] = (float) (two.circuit.out (0) / kFullScaleVolts);
        }
    }

private:
    static constexpr double kSaturation = 0.25;             // amperes, from a test coil
    // The unit stands in front of an amplifier and gets a guitar. In a rig it mostly stands behind one, where the signal is eight times as strong: at that its valves would
    // break up at every note. So it hears less, and its springs are as loud as they were for a string that is played firmly.
    static constexpr double kIntoTank = 0.125 * kFullScaleVolts; static constexpr float kMakesUp = 2.84f;
    static constexpr float kPickup = 0.232f, kAbove = 0.063f; // volts at the pickup per ampere in the drive coil
    void turn() noexcept
    {
        second_.dwell (dwell_.end());
        for (auto& c : recovery_) { c.circuit.setPot (c.pots.tone, tone_.end()); c.circuit.setPot (c.pots.mixer, mixer_.end()); }
    }
    void design() noexcept
    {
        due_ = 0;
        const double t = decay_;
        pan_.decay (t, 0.5);
        for (size_t i = 0; i < 2; ++i) above_[i].set (kCoils[i], 0.25 * t);
        for (int b = 0; b < kBands; ++b) show (b, kBandHz[b] < kCoils[0].transition ? pan_.shown (kBandHz[b]) : 0.25 * t);
    }
    wire::LowRate<2> slow_;
    dsp::Biquad lead_;
    brown::FirstStage first_;
    brown::SecondStage second_;
    std::array<brown::Recovery, 2> recovery_;
    brown::PowerStage power_;
    ShakenPan pan_;
    std::array<HighPath, 2> above_;
    PreDelay delay_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    std::array<dsp::Biquad, 2> top_;
    Glide dwell_, mixer_, tone_;
    std::atomic<float> failures_ { 0.0f };
    double decay_ = 3.4;
    int due_ = 0;
    bool ready_ = false;
};
} // namespace

void addBrownTank (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.brown-tank"; i.name = "Brown Tank"; i.reference = "Fender 6G15 Reverb Unit, 1963 (Line 6 M9/M13 and Helix Legacy '63 Spring)";
    i.method = Method::circuit;
    i.note = "All resistors, capacitors and pots of the factory schematic are solved from their values. The three valves of the driver are nonlinear and fitted to data sheets; the recovery valve and the dry follower, which never leave their straight range, are linear at their operating points. Not published and therefore chosen by us: inductance, leakage and losses of the driver transformer, "
             "the transition frequencies of the two springs and the pickup's sensitivity. The pan itself is a model of its own, not a circuit: two long springs that the drive coil also shakes when it is driven hard. Supply sag and hum are left out. The original is mono; here the second spring reaches the right side the other way round, which makes the tail wide. Decay, Predelay, Level and the cut filters are not on the hardware.";
    i.params = { ten ("dwell", "Dwell", 5), ten ("mixer", "Mixer", 4), ten ("tone", "Tone", 6), logParam ("decay", "Decay", Unit::seconds, 1.2f, 4, 3.4f), predelay (0, 200, 0), linear ("level", "Level", Unit::decibel, -24, 12, 0),
                 outLowCut(), outHighCut(), knob::trails() };
    addBlock<BrownTank> (r, i);
}
} // namespace mr::reverb
