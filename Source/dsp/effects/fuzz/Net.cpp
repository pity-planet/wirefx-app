#include "Net.h"
#include "Wide.h"

#include <algorithm>
#include <cmath>

namespace mr::fuzz
{
namespace
{
constexpr int kGround = -1;
constexpr double kGmin = 1.0e-12;
constexpr double kVt = circuit::kVt;

int padded (int n) noexcept { return (n + 3) & ~3; }

// Keeps a junction from jumping over its knee: beyond the critical voltage the
// step is taken in the logarithm of the current instead of the voltage.
inline double limitJunction (double next, double old, double vt, double vcrit) noexcept
{
    if (next <= vcrit || std::abs (next - old) <= 2.0 * vt) return next;
    if (old <= 0.0) return vt * std::log (std::max (next / vt, 1.0e-12));
    const double arg = 1.0 + (next - old) / vt;
    return arg > 0.0 ? old + vt * std::log (arg) : vcrit;
}
inline bool finite (double x) noexcept { return std::abs (x) < 1.0e300; } // false for NaN as well
} // namespace

Net& Net::operator= (const Net& o)
{
    if (this == &o) return *this;
    if (names_.size() != o.names_.size()) names_ = o.names_;
    resistors_ = o.resistors_; variables_ = o.variables_; pots_ = o.pots_; reactive_ = o.reactive_; sources_ = o.sources_;
    gains_ = o.gains_; coupled_ = o.coupled_; outputs_ = o.outputs_; ports_ = o.ports_; devices_ = o.devices_; inputs_ = o.inputs_; activeCount_ = o.activeCount_; restingCount_ = o.restingCount_;
    fs_ = o.fs_; ready_ = o.ready_; dirty_ = o.dirty_; moved_ = o.moved_;
    nz_ = o.nz_; np_ = o.np_; nx_ = o.nx_; nu_ = o.nu_; ny_ = o.ny_;
    portRows_ = o.portRows_; stateRow_ = o.stateRow_; outRow_ = o.outRow_; stride_ = o.stride_;
    work_ = o.work_; reduced_ = o.reduced_; set_ = o.set_; rows_ = o.rows_;
    x_ = o.x_; u_ = o.u_; v_ = o.v_; vOld_ = o.vOld_; i_ = o.i_; jd_ = o.jd_; jo_ = o.jo_; r_ = o.r_; lhs_ = o.lhs_; unit_ = o.unit_; vTry_ = o.vTry_; vBefore_ = o.vBefore_; from_ = o.from_; target_ = o.target_; vWalk_ = o.vWalk_; guess_ = o.guess_; ahead_ = o.ahead_;
    edge_ = o.edge_; xBefore_ = o.xBefore_; branchBefore_ = o.branchBefore_; uBefore_ = o.uBefore_; last_ = o.last_; slope_ = o.slope_; average_ = o.average_; pair_ = o.pair_; soon_ = o.soon_; later_ = o.later_; pairs_ = o.pairs_; watch_ = o.watch_; xPart_ = o.xPart_; branchPart_ = o.branchPart_; vPart_ = o.vPart_; lastPart_ = o.lastPart_; sag_ = o.sag_; outDc_ = o.outDc_;
    sign_ = o.sign_; xDc_ = o.xDc_; vDc_ = o.vDc_; iDc_ = o.iDc_; branchDc_ = o.branchDc_;
    active_ = o.active_; resting_ = o.resting_; perTolerance_ = o.perTolerance_; perEasy_ = o.perEasy_; place_ = o.place_; from2_ = o.from2_; by_ = o.by_; stats_ = o.stats_;
    return *this;
}

// --- netlist -----------------------------------------------------------------
int Net::node (const std::string& name)
{
    if (name == "0" || name == "gnd") return kGround;
    return names_.try_emplace (name, (int) names_.size()).first->second;
}

void Net::R (const char* a, const char* b, double ohms) { const int na = node (a), nb = node (b); resistors_.push_back ({ na, nb, 1.0 / ohms }); }
int  Net::variable (const char* a, const char* b, double ohms) { const int na = node (a), nb = node (b); variables_.push_back ({ na, nb, ohms }); return (int) variables_.size() - 1; }
int  Net::pot (const char* low, const char* wiper, const char* high, double ohms, Taper taper, double position)
{
    const int l = node (low), w = node (wiper), h = node (high);
    pots_.push_back ({ l, w, h, ohms, taper, position });
    return (int) pots_.size() - 1;
}
int Net::C (const char* a, const char* b, double value) { const int na = node (a), nb = node (b); reactive_.push_back ({ na, nb, value, false, 0.0 }); return (int) reactive_.size() - 1; }
int Net::L (const char* a, const char* b, double value) { const int na = node (a), nb = node (b); reactive_.push_back ({ na, nb, value, true, 0.0 }); return (int) reactive_.size() - 1; }
int Net::supply (const char* p, const char* n, double volts) { const int a = node (p), b = node (n); sources_.push_back ({ a, b, volts, -1 }); return (int) sources_.size() - 1; }
int Net::input (const char* p, const char* n) { const int a = node (p), b = node (n); sources_.push_back ({ a, b, 0.0, inputs_ }); return inputs_++; }
int Net::output (const char* p, const char* n) { const int a = node (p), b = node (n); outputs_.push_back ({ a, b }); return (int) outputs_.size() - 1; }
void Net::follower (const char* in, const char* out) { const int a = node (in), o = node (out); gains_.push_back ({ a, o, o, 0.0 }); }
void Net::transformer (const char* p1, const char* p2, const char* s1, const char* s2, double ratio)
{
    const int a = node (p1), b = node (p2), c = node (s1), d = node (s2);
    coupled_.push_back ({ a, b, c, d, ratio });
}

int Net::addPort (int sa, int sb, int ia, int ib, Limit limit, double vt, double is, double tolerance, double polarity)
{
    Port p { 1.0 / tolerance, 1.0e300, 0.0, polarity, 0.0, 0.0, vt, 0.0, limit, -1, sa, sb, ia, ib, kNone, 1.0 };
    if (vt > 0.0)
    {
        p.easy = 2.0 * vt; // a step this small needs no limit
        p.vcrit = vt * std::log (vt / (std::sqrt (2.0) * is));
        p.off = vt * std::log (kGmin * vt / is); // below this the junction conducts less than kGmin
    }
    ports_.push_back (p);
    return (int) ports_.size() - 1;
}

int Net::diode (const char* anode, const char* cathode, const DiodeModel& m)
{
    const int a = node (anode), c = node (cathode);
    const double vt = m.n * kVt;
    devices_.push_back ({ Kind::diode, addPort (a, c, a, c, Limit::junction, vt, m.is, 3.0e-5), { m.is, 1.0 / vt, 1.0, 1.0 } });
    return (int) devices_.size() - 1;
}

int Net::diodePair (const char* na, const char* nb, const DiodeModel& f, const DiodeModel& r)
{
    const int a = node (na), b = node (nb);
    const double vf = f.n * kVt, vr = r.n * kVt;
    const int port = addPort (a, b, a, b, Limit::pair, std::min (vf, vr), std::max (f.is, r.is), 3.0e-5);
    devices_.push_back ({ Kind::pair, port, { f.is, 1.0 / vf, 1.0, r.is, 1.0 / vr } });
    return (int) devices_.size() - 1;
}

int Net::bjt (const char* c, const char* b, const char* e, const BjtModel& m)
{
    const int nc = node (c), nb = node (b), ne = node (e);
    const double pol = m.pnp ? -1.0 : 1.0;
    const int first = addPort (nb, ne, nb, ne, Limit::junction, kVt, m.is, 2.0e-5, pol);
    const int second = addPort (nb, nc, nb, nc, Limit::junction, kVt, m.is, 2.0e-5, pol);
    ports_[(size_t) first].partner = second; ports_[(size_t) second].partner = first;
    devices_.push_back ({ Kind::bjt, first, { m.is, 1.0 / m.bf, 1.0, 1.0 / m.br, pol } });
    return (int) devices_.size() - 1;
}

int Net::bjtForward (const char* c, const char* b, const char* e, const BjtModel& m)
{
    const int nc = node (c), nb = node (b), ne = node (e);
    const double pol = m.pnp ? -1.0 : 1.0;
    const int port = addPort (nb, ne, nb, ne, Limit::junction, kVt, m.is, 2.0e-5, pol);
    auto& p = ports_[(size_t) port];
    p.share = 1.0 / m.bf; p.third = nc; // the port carries the collector current, 1/bf of it enters at the base
    devices_.push_back ({ Kind::diode, port, { m.is, 1.0 / kVt, 1.0, pol } });
    return (int) devices_.size() - 1;
}

int Net::jfet (const char* d, const char* g, const char* s, const JfetModel& m)
{
    const int nd = node (d), ng = node (g), ns = node (s);
    const double pol = m.pChannel ? -1.0 : 1.0, vp = -std::abs (m.vp);
    const int first = addPort (ng, ns, ng, ns, Limit::junction, kVt, 1.0e-14, 2.0e-5, pol);
    const int second = addPort (nd, ns, nd, ns, Limit::none, 0.0, 1.0, 1.0e-4, pol);
    ports_[(size_t) first].partner = second; ports_[(size_t) second].partner = first;
    devices_.push_back ({ Kind::jfet, first, { m.idss / (vp * vp), vp, m.lambda, pol } });
    return (int) devices_.size() - 1;
}

// Supply rails: two steep junctions that reach the rail at `current`.
void Net::addClamp (int nodeIndex, double hi, double lo, double current)
{
    if (hi > 1.0e6) return;
    constexpr double is = 1.0e-14, vt = 0.02;
    const double drop = vt * std::log (current / is);
    const int port = addPort (nodeIndex, kGround, nodeIndex, kGround, Limit::clamp, vt, is, 3.0e-5);
    ports_[(size_t) port].hi = hi - drop; ports_[(size_t) port].lo = lo + drop;
    devices_.push_back ({ Kind::clamp, port, { is, 1.0 / vt, hi - drop, lo + drop } });
}

int Net::opamp (const char* plus, const char* minus, const char* out, const OpAmpModel& m)
{
    const int a = node (plus), b = node (minus), o = node (out), x = node ("_op" + std::to_string (gains_.size()));
    gains_.push_back ({ a, b, x, 1.0 / m.gain });
    resistors_.push_back ({ x, o, 1.0 / 100.0 });
    addClamp (o, m.hi, m.lo, 1.0);
    return (int) gains_.size() - 1;
}

int Net::opampSlew (const char* plus, const char* minus, const char* out, const SlewOpAmpModel& m)
{
    // Saturating input pair into the compensation capacitor, which sets bandwidth
    // and slew rate; the rails hold that node, a buffer drives the output.
    const int a = node (plus), b = node (minus), o = node (out), x = node ("_op" + std::to_string (gains_.size()));
    constexpr double cc = 30.0e-12;
    const double gm = 6.283185307179586 * m.gbw * cc, top = m.slew * cc;
    reactive_.push_back ({ x, kGround, cc, false, 0.0 });
    resistors_.push_back ({ x, kGround, gm / m.dcGain });
    const int port = addPort (a, b, kGround, x, Limit::none, 0.0, 1.0, 2.0e-5); // the pair saturates at some 80 mV
    devices_.push_back ({ Kind::transconductor, port, { gm, top } });
    addClamp (x, m.hi, m.lo, top);
    gains_.push_back ({ x, o, o, 0.0 });
    return (int) gains_.size() - 1;
}

// --- running -------------------------------------------------------------------
bool Net::prepare (double sampleRate)
{
    fs_ = sampleRate;
    np_ = (int) ports_.size(); nx_ = (int) reactive_.size(); nu_ = (int) sources_.size(); ny_ = (int) outputs_.size();
    nz_ = numNodes() + nu_ + (int) gains_.size() + (int) coupled_.size();
    portRows_ = padded (np_); stateRow_ = portRows_; outRow_ = stateRow_ + padded (nx_); stride_ = outRow_ + padded (ny_);

    const auto cells = [] (int a, int b) { return (size_t) a * (size_t) b; };
    work_.assign (cells (nz_, nz_ + nx_ + nu_ + np_), 0.0);
    for (auto& r : reduced_)
    {
        r.x.assign (cells (stride_, nx_), 0.0); r.u.assign (cells (stride_, nu_), 0.0); r.i.assign (cells (stride_, np_), 0.0);
        r.constant.assign ((size_t) stride_, 0.0); r.g2.assign ((size_t) padded (nx_), 0.0);
    }
    rows_.assign ((size_t) stride_, 0.0);
    for (auto* v : { &last_, &slope_, &average_, &outDc_, &soon_, &later_, &lastPart_ }) v->assign ((size_t) ny_, 0.0);
    watch_.resize ((size_t) ny_, 0.0);
    for (auto& w : watch_) if (w <= 0.0) w = edge_;
    pair_.assign ((size_t) (2 * ny_), 0.0);
    for (auto* s : { &x_, &sign_, &xDc_, &branchDc_, &xBefore_, &branchBefore_, &xPart_, &branchPart_ }) s->assign ((size_t) padded (nx_), 0.0);
    for (auto* s : { &v_, &vOld_, &i_, &jd_, &jo_, &r_, &vDc_, &iDc_, &vTry_, &vBefore_, &vPart_, &guess_, &from_, &target_, &vWalk_ }) s->assign ((size_t) portRows_, 0.0);
    u_.assign ((size_t) nu_, 0.0); uBefore_.assign ((size_t) nu_, 0.0);
    if (portRows_ > kMaxPorts || inputs_ > kMaxInputs) return ready_ = false;
    lhs_.assign (cells (portRows_, np_), 0.0);
    unit_.assign (cells (portRows_, portRows_), 0.0);
    for (int a = 0; a < portRows_; ++a) unit_[(size_t) (a * portRows_ + a)] = 1.0;
    active_.assign ((size_t) np_ + 1, 0); resting_.assign ((size_t) np_ + 1, 0);
    perTolerance_.assign ((size_t) portRows_, 0.0); perEasy_.assign ((size_t) portRows_, 0.0);
    for (int a = 0; a < np_; ++a) { perTolerance_[(size_t) a] = ports_[(size_t) a].perTolerance; perEasy_[(size_t) a] = 1.0 / ports_[(size_t) a].easy; }
    place_.assign ((size_t) padded (2 * (int) devices_.size()), 0); from2_.assign (place_.size(), 0.0); by_.assign (place_.size(), 0.0);
    for (size_t n = 0; n < devices_.size(); ++n)
    {
        const Device& d = devices_[n]; const double* p = d.p;
        const auto set = [&] (size_t which, int port, double from, double by) { place_[2 * n + which] = port; from2_[2 * n + which] = from; by_[2 * n + which] = by; };
        switch (d.kind)
        {
            case Kind::diode: set (0, d.port, 0.0, p[3] * p[1]); break;
            case Kind::pair:  set (0, d.port, 0.0, p[1]); set (1, d.port, 0.0, -p[4]); break;
            case Kind::bjt:   set (0, d.port, 0.0, p[4] * (1.0 / kVt)); set (1, d.port + 1, 0.0, p[4] * (1.0 / kVt)); break;
            case Kind::jfet:  set (0, d.port, 0.0, p[3] * (1.0 / kVt)); break;
            case Kind::clamp: set (0, d.port, p[2], p[1]); set (1, d.port, p[3], -p[1]); break;
            case Kind::transconductor: set (0, d.port, 0.0, 2.0 * p[0] / p[1]); break;
        }
    }
    moved_ = true;
    ready_ = true;
    ready_ = settle();
    if (ready_) reset();
    stats_ = {};
    return ready_;
}

void Net::reset() noexcept
{
    if (! ready_) return;
    if (moved_) settle();
    std::copy (xDc_.begin(), xDc_.end(), x_.begin());
    std::copy (vDc_.begin(), vDc_.end(), v_.begin());
    std::copy (vDc_.begin(), vDc_.end(), vOld_.begin());
    std::copy (iDc_.begin(), iDc_.end(), i_.begin());
    std::copy (branchDc_.begin(), branchDc_.end(), rows_.begin() + stateRow_);
    std::fill (u_.begin(), u_.end(), 0.0);
    for (int k = 0; k < ny_; ++k) { const size_t n = (size_t) k; rows_[n + (size_t) outRow_] = last_[n] = average_[n] = pair_[2 * n] = pair_[2 * n + 1] = outDc_[n]; soon_[n] = outDc_[n] * (5.0 / 6.0); later_[n] = outDc_[n] * (1.0 / 6.0); slope_[n] = 0.0; }
    sag_ = {};
    ahead_ = true;
}

void Net::setPot (int id, double position) noexcept
{
    auto& p = pots_[(size_t) id];
    if (p.position != position) { p.position = position; dirty_ = moved_ = true; }
}
void Net::setOhms (int id, double ohms) noexcept
{
    auto& r = variables_[(size_t) id];
    if (r.ohms != ohms) { r.ohms = ohms; dirty_ = moved_ = true; }
}
void Net::setVolts (int id, double volts) noexcept
{
    auto& s = sources_[(size_t) id];
    if (s.volts != volts) { s.volts = volts; moved_ = true; if (ready_ && ! dirty_) sumAll(); }
}
void Net::setReactive (int id, double value) noexcept
{
    auto& e = reactive_[(size_t) id];
    if (e.value == value) return;
    const double before = e.g;
    e.value = value;
    if (ready_)
    {
        // The voltage of a capacitor and the current of a coil stay what they are.
        const double after = e.coil ? 1.0 / (2.0 * fs_ * value) : 2.0 * fs_ * value;
        x_[(size_t) id] += (e.coil ? -1.0 : 1.0) * (after - before) * rows_[(size_t) (stateRow_ + id)];
        e.g = after;
    }
    dirty_ = moved_ = true;
}
void Net::setDiodeScale (int id, double scale) noexcept
{
    auto& d = devices_[(size_t) id];
    if (d.p[2] == scale) return;
    // While it was out, nothing kept its voltage in the range of a junction.
    if (d.p[2] == 0.0 && ready_) { const size_t a = (size_t) d.port; v_[a] = std::min (v_[a], 0.0); vOld_[a] = std::min (vOld_[a], 0.0); }
    d.p[2] = scale;
    moved_ = true;
    // Without current it counts as off at any voltage.
    ports_[(size_t) d.port].off = scale > 0.0 ? std::log (kGmin / (d.p[1] * d.p[0])) / d.p[1] : 1.0e300;
}
void Net::setLeakage (int id, double factor) noexcept   { auto& d = devices_[(size_t) id]; if (d.p[2] != factor) { d.p[2] = factor; moved_ = true; } }

void Net::sumSupplies (Reduced& r, double scale) noexcept
{
    std::fill (r.constant.begin(), r.constant.end(), 0.0);
    for (int j = 0; j < nu_; ++j)
        if (sources_[(size_t) j].input < 0) addScaled (r.constant.data(), r.u.data() + j * stride_, sources_[(size_t) j].volts * scale, stride_);
}
void Net::sumAll() noexcept
{
    sumSupplies (reduced_[kCoarse], 1.0);
    if (edge_ > 0.0) sumSupplies (reduced_[kFine], 1.0);
    if (pairs_) sumSupplies (reduced_[kFinest], 1.0);
}
bool Net::buildAll() noexcept
{
    // The coarse one last: its full solution stays behind for voltage().
    const bool fine = edge_ <= 0.0 || build (reduced_[kFine], fs_ * kParts, false);
    const bool finest = ! pairs_ || build (reduced_[kFinest], fs_ * kParts * kParts, false);
    const bool ok = build (reduced_[kCoarse], fs_, false) && fine && finest;
    sumAll();
    return ok;
}

// Reduces the linear part of the netlist to what the ports, the branches of
// capacitors and coils and the outputs see.
bool Net::build (Reduced& to, double fs, bool dc) noexcept
{
    const int width = nz_ + nx_ + nu_ + np_;
    std::fill (work_.begin(), work_.end(), 0.0);
    const auto row = [&] (int r) { return work_.data() + (size_t) r * (size_t) width; };
    const auto conduct = [&] (int a, int b, double g)
    {
        if (a >= 0) row (a)[a] += g;
        if (b >= 0) row (b)[b] += g;
        if (a >= 0 && b >= 0) { row (a)[b] -= g; row (b)[a] -= g; }
    };
    const int firstX = nz_, firstU = firstX + nx_, firstI = firstU + nu_;

    for (int n = 0; n < numNodes(); ++n) row (n)[n] += kGmin;
    for (const auto& r : resistors_) conduct (r.a, r.b, r.g);
    for (const auto& r : variables_) conduct (r.a, r.b, 1.0 / std::max (r.ohms, 1.0e-3));
    for (const auto& p : pots_)
    {
        // One ohm of track end, as in the shared solver.
        const double f = circuit::taperFraction (p.taper, p.position);
        conduct (p.low, p.wiper, 1.0 / (p.ohms * f + 1.0));
        conduct (p.wiper, p.high, 1.0 / (p.ohms * (1.0 - f) + 1.0));
    }
    for (int j = 0; j < nx_; ++j)
    {
        auto& e = reactive_[(size_t) j];
        const double running = e.coil ? 1.0 / (2.0 * fs * e.value) : 2.0 * fs * e.value; // trapezoidal rule
        if (&to == &reduced_[kCoarse]) e.g = running;
        to.g2[(size_t) j] = 2.0 * running; sign_[(size_t) j] = e.coil ? -1.0 : 1.0;
        conduct (e.a, e.b, dc ? (e.coil ? 1.0e6 : kGmin) : running);
        if (e.a >= 0) row (e.a)[firstX + j] += 1.0;
        if (e.b >= 0) row (e.b)[firstX + j] -= 1.0;
    }
    int k = numNodes();
    for (int j = 0; j < nu_; ++j, ++k)
    {
        const auto& s = sources_[(size_t) j];
        if (s.p >= 0) { row (k)[s.p] += 1.0; row (s.p)[k] += 1.0; }
        if (s.n >= 0) { row (k)[s.n] -= 1.0; row (s.n)[k] -= 1.0; }
        row (k)[firstU + j] = 1.0;
    }
    for (const auto& g : gains_)
    {
        if (g.plus  >= 0) row (k)[g.plus]  += 1.0;
        if (g.minus >= 0) row (k)[g.minus] -= 1.0;
        if (g.out   >= 0) { row (k)[g.out] -= g.inverse; row (g.out)[k] += 1.0; }
        ++k;
    }
    for (const auto& t : coupled_)
    {
        // Row k: ideal voltage ratio, with the secondary's current as unknown k.
        // The primary draws `ratio` times that current.
        const auto at = [&] (int r, int c, double value) { if (r >= 0 && c >= 0) row (r)[c] += value; };
        at (k, t.s1, 1.0); at (k, t.s2, -1.0); at (k, t.p1, -t.ratio); at (k, t.p2, t.ratio);
        at (t.s1, k, 1.0); at (t.s2, k, -1.0); at (t.p1, k, -t.ratio); at (t.p2, k, t.ratio);
        ++k;
    }
    for (int j = 0; j < np_; ++j)
    {
        const auto& p = ports_[(size_t) j];
        if (p.ia >= 0) row (p.ia)[firstI + j] -= p.share;
        if (p.ib >= 0) row (p.ib)[firstI + j] += p.third == kNone ? p.share : 1.0 + p.share;
        if (p.third >= 0) row (p.third)[firstI + j] -= 1.0;
    }

    for (int c = 0; c < nz_; ++c)
    {
        int best = c;
        for (int r = c + 1; r < nz_; ++r) if (std::abs (row (r)[c]) > std::abs (row (best)[c])) best = r;
        if (std::abs (row (best)[c]) < 1.0e-18) return false;
        if (best != c) std::swap_ranges (row (best) + c, row (best) + width, row (c) + c);
        double* top = row (c);
        const double inverse = 1.0 / top[c];
        for (int q = c; q < width; ++q) top[q] *= inverse;
        for (int r = 0; r < nz_; ++r)
        {
            double* line = row (r);
            const double f = r == c ? 0.0 : line[c];
            if (f == 0.0) continue;
            for (int q = c; q < width; ++q) line[q] -= f * top[q];
        }
    }

    const auto fill = [&] (int target, int a, int b)
    {
        const double *pa = a >= 0 ? row (a) : nullptr, *pb = b >= 0 ? row (b) : nullptr;
        const auto difference = [&] (int c) { return (pa != nullptr ? pa[c] : 0.0) - (pb != nullptr ? pb[c] : 0.0); };
        for (int j = 0; j < nx_; ++j) to.x[(size_t) (j * stride_ + target)] = difference (firstX + j);
        for (int j = 0; j < nu_; ++j) to.u[(size_t) (j * stride_ + target)] = difference (firstU + j);
        for (int j = 0; j < np_; ++j) to.i[(size_t) (j * stride_ + target)] = difference (firstI + j);
    };
    for (int j = 0; j < np_; ++j) fill (j, ports_[(size_t) j].sa, ports_[(size_t) j].sb);
    for (int j = 0; j < nx_; ++j) fill (stateRow_ + j, reactive_[(size_t) j].a, reactive_[(size_t) j].b);
    for (int j = 0; j < ny_; ++j) fill (outRow_ + j, outputs_[(size_t) j].first, outputs_[(size_t) j].second);
    return true;
}

double Net::limited (const Port& p, double next, double old) noexcept
{
    switch (p.limit)
    {
        case Limit::junction: return p.polarity * limitJunction (p.polarity * next, p.polarity * old, p.vt, p.vcrit);
        case Limit::pair:     return next >= 0.0 ? limitJunction (next, old, p.vt, p.vcrit) : -limitJunction (-next, -old, p.vt, p.vcrit);
        case Limit::clamp:
            if (next > p.hi) return p.hi + limitJunction (next - p.hi, old - p.hi, p.vt, p.vcrit);
            if (next < p.lo) return p.lo - limitJunction (p.lo - next, p.lo - old, p.vt, p.vcrit);
            return next;
        case Limit::none: break;
    }
    return next;
}

// Currents and slopes at v_. jd: dI/dV of a port, jo: what its voltage does to the
// current of the partner port of the same device. All exponentials are taken together.
MR_FUZZ_INLINE void Net::evaluate() noexcept
{
    const int devices = (int) devices_.size();
    const double* const v = v_.data();
    double ex[2 * kMaxPorts], dx[2 * kMaxPorts];
    exponentials (v, place_.data(), from2_.data(), by_.data(), ex, dx, padded (2 * devices));

    int count = 0, resting = 0;
    const auto rest = [&] (size_t port) { resting_[(size_t) resting++] = (int) port; };
    for (int n = 0; n < devices; ++n)
    {
        const Device& d = devices_[(size_t) n];
        const size_t a = (size_t) d.port, b = a + 1;
        const double* p = d.p;
        const double e = ex[2 * n], de = dx[2 * n], f = ex[2 * n + 1], df = dx[2 * n + 1];
        switch (d.kind)
        {
            case Kind::diode:
            {
                const double is = p[0] * p[2];
                if (p[3] * v[a] < ports_[a].off) { i_[a] = -p[3] * is; jd_[a] = 0.0; rest (a); break; }
                i_[a] = p[3] * is * (e - 1.0); jd_[a] = is * de * p[1];
                active_[(size_t) count++] = (int) a;
                break;
            }
            case Kind::pair:
                i_[a] = p[2] * (p[0] * (e - 1.0) - p[3] * (f - 1.0));
                jd_[a] = p[2] * (p[0] * de * p[1] + p[3] * df * p[4]);
                active_[(size_t) count++] = (int) a;
                break;
            case Kind::bjt: // Ebers-Moll in transport form; p[2] scales the reverse diode only
            {
                const double is = p[0], pol = p[4], reverse = p[3] * p[2];
                const bool forward = pol * v[a] > ports_[a].off, backward = pol * v[b] > ports_[b].off;
                const double ef = forward ? e : 0.0, er = backward ? f : 0.0, transport = is * (ef - er);
                const double gf = forward ? is * de * (1.0 / kVt) : 0.0, gr = backward ? is * df * (1.0 / kVt) : 0.0;
                i_[a] = pol * (is * p[1] * (ef - 1.0) + transport);
                i_[b] = pol * (is * reverse * (er - 1.0) - transport);
                jd_[a] = gf * (1.0 + p[1]); jo_[a] = -gf;
                jd_[b] = gr * (1.0 + reverse); jo_[b] = -gr;
                if (forward) active_[(size_t) count++] = (int) a; else rest (a);
                if (backward) active_[(size_t) count++] = (int) b; else rest (b);
                break;
            }
            case Kind::jfet: // square law, drain and source may swap, with the gate junction
            {
                const double beta = p[0], vp = p[1], lambda = p[2], pol = p[3];
                const double vgs = pol * v[a], vds = pol * v[b];
                const auto channel = [&] (double vg, double vd, double& id, double& gm, double& gds)
                {
                    const double over = vg - vp;
                    if (over <= 0.0) { id = gm = gds = 0.0; return; }
                    const double m = 1.0 + lambda * vd;
                    if (vd < over) { const double q = (2.0 * over - vd) * vd; id = beta * q * m; gm = 2.0 * beta * vd * m; gds = beta * (2.0 * (over - vd) * m + q * lambda); }
                    else           { const double q = over * over;            id = beta * q * m; gm = 2.0 * beta * over * m; gds = beta * q * lambda; }
                };
                double id, gm, gds;
                if (vds >= 0.0) channel (vgs, vds, id, gm, gds);
                else { double g, h; channel (vgs - vds, -vds, id, g, h); id = -id; gm = -g; gds = g + h; }
                i_[a] = pol * 1.0e-14 * (e - 1.0); jd_[a] = 1.0e-14 * de * (1.0 / kVt); jo_[a] = gm;
                i_[b] = pol * id + 1.0e-9 * v[b]; jd_[b] = gds + 1.0e-9; jo_[b] = 0.0;
                active_[(size_t) count++] = (int) a; active_[(size_t) count++] = (int) b;
                break;
            }
            case Kind::clamp:
                if (v[a] - p[2] < ports_[a].off && p[3] - v[a] < ports_[a].off) { i_[a] = 0.0; jd_[a] = 0.0; rest (a); break; }
                i_[a] = p[0] * (e - f); jd_[a] = p[0] * (de + df) * p[1];
                active_[(size_t) count++] = (int) a;
                break;
            case Kind::transconductor:
            {
                // tanh (x) from exp (2 x), which stops growing at exp (60)
                const double t = unsaturated_ ? 0.0 : (de - 1.0) / (de + 1.0);
                i_[a] = unsaturated_ ? p[0] * v[a] : p[1] * t; jd_[a] = p[0] * (1.0 - t * t);
                active_[(size_t) count++] = (int) a;
                break;
            }
        }
    }
    activeCount_ = count; restingCount_ = resting;
}

// Newton step: turns the residual in r_ into the change of every port voltage by
// solving (1 - K dI/dV) dv = r. A junction that is off has a zero column: its row
// then follows from the others, so only the active ports cost anything.
//
// Gauss-Jordan on columns, all rows at once. Everything a column needs is written
// with whole vectors, because a vector read right after a scalar write is slow.
template <int N>
MR_FUZZ_INLINE bool Net::solveStep() noexcept
{
    const int m = activeCount_;
    double* const lhs = lhs_.data(), * const rhs = r_.data();
    const double* const unit = unit_.data();
    const int* const active = active_.data();
    const double* const k = now().i.data();
    int open[kMaxPorts], pivotRow[kMaxPorts];
    for (int q = 0; q < m; ++q)
    {
        const int b = active[q], partner = ports_[(size_t) b].partner;
        double* c = lhs + q * N;
        const double* kb = k + b * stride_;
        const double* kp = partner >= 0 ? k + partner * stride_ : kb;
        addTwo (c, unit + b * N, kb, -jd_[(size_t) b], kp, partner >= 0 ? -jo_[(size_t) b] : 0.0, N);
        open[q] = b; // rows still without a pivot
    }
    for (int j = 0; j < m; ++j)
    {
        double* pivotColumn = lhs + j * N;
        // The row of the port itself nearly always is a good pivot. Look for the largest
        // one only when it is not.
        int best = j; double size = std::abs (pivotColumn[open[j]]);
        if (size < 0.05)
        {
            for (int q = j + 1; q < m; ++q) { const double x = std::abs (pivotColumn[open[q]]); if (x > size) { size = x; best = q; } }
            if (! (size > 1.0e-30)) return false;
        }
        const int r = open[best];
        open[best] = open[j];
        pivotRow[j] = r;
        const double inverse = 1.0 / pivotColumn[r];
        // With the pivot lowered by one, the same subtraction that clears the other
        // rows leaves the quotient in this one.
        addScaled (pivotColumn, unit + r * N, -1.0, N);
        for (int q = j + 1; q < m; ++q) { double* c = lhs + q * N; addScaled (c, pivotColumn, -c[r] * inverse, N); }
        addScaled (rhs, pivotColumn, -rhs[r] * inverse, N);
    }
    double sorted[kMaxPorts];
    for (int j = 0; j < m; ++j) sorted[j] = rhs[pivotRow[j]];
    for (int j = 0; j < m; ++j) rhs[active[j]] = sorted[j];
    return true;
}

// Residual p + K i - v into r_; returns the largest one in units of its tolerance.
template <int N>
MR_FUZZ_INLINE double Net::residual() noexcept
{
    combine (r_.data(), rows_.data(), now().i.data(), stride_, i_.data(), np_, N);
    addScaled (r_.data(), v_.data(), -1.0, N);
    return largest (r_.data(), perTolerance_.data(), N);
}

// Applies the step in r_ and says whether it was small enough to be the last one.
template <int N>
MR_FUZZ_INLINE bool Net::advance() noexcept
{
    if (largest (r_.data(), perEasy_.data(), N) <= 1.0) addScaled (v_.data(), r_.data(), 1.0, N);
    else
        for (int a = 0; a < np_; ++a)
        {
            const size_t n = (size_t) a;
            const double old = v_[n], full = old + r_[n];
            v_[n] = std::abs (r_[n]) <= ports_[n].easy ? full : limited (ports_[n], full, old);
        }
    double most = 0.0;
    for (int q = 0; q < activeCount_; ++q) { const size_t n = (size_t) active_[(size_t) q]; most = std::max (most, std::abs (r_[n]) * perTolerance_[n]); }
    if (! (most < 1.0)) return false;
    // The current of a junction that is off does not depend on its voltage for as long as
    // it stays off.
    for (int q = 0; q < restingCount_; ++q)
    {
        const auto& p = ports_[(size_t) resting_[(size_t) q]];
        const double now = v_[(size_t) resting_[(size_t) q]];
        if (p.limit == Limit::clamp ? (now - p.hi >= p.off || p.lo - now >= p.off) : p.polarity * now >= p.off) return false;
    }
    return true;
}

template <int N>
bool Net::newtonOf (int maxIterations) noexcept
{
    double merit = 1.0e300;
    int retreats = 0;
    for (int it = 1; it <= maxIterations; ++it)
    {
        stats_.iterations++;
        stats_.maxIterations = std::max (stats_.maxIterations, it);
        evaluate();
        const double worst = residual<N>();
        if (! finite (worst)) return false;
        if (it > kPlainSteps + 1 && worst > merit && retreats < 8)
        {
            // The last step made it worse: go back and take half of it.
            ++retreats;
            for (int a = 0; a < np_; ++a) { const size_t n = (size_t) a; v_[n] = 0.5 * (v_[n] + vTry_[n]); }
            continue;
        }
        retreats = 0; merit = worst;
        if (! solveStep<N>()) return false;
        // First plain Newton steps with limited junctions, which may raise the residual
        // on their way down. Where that runs in circles, insist on a falling residual.
        if (it >= kPlainSteps) std::copy (v_.begin(), v_.end(), vTry_.begin());
        if (! advance<N>()) continue;

        // Convergence is quadratic: with steps this small the straight line through the
        // last point is as good as another evaluation.
        for (int q = 0; q < activeCount_; ++q)
        {
            const size_t a = (size_t) active_[(size_t) q];
            i_[a] += jd_[a] * r_[a];
            if (const int partner = ports_[a].partner; partner >= 0) i_[(size_t) partner] += jo_[a] * r_[a];
        }
        return true;
    }
    return false;
}

bool Net::newton (int maxIterations) noexcept { return portRows_ == 4 ? newtonOf<4> (maxIterations) : (portRows_ == 8 ? newtonOf<8> (maxIterations) : newtonOf<12> (maxIterations)); }

// The slow but safe way for a sample where Newton does not converge from the last one.
// The port voltages of the last sample are the exact solution for some open-circuit
// voltages p; move p from there to where it has to be in steps that are small enough.
// Zero everywhere is a solution too, and the way from there leads around a fold.
bool Net::walk (bool fromRest) noexcept
{
    std::copy (rows_.begin(), rows_.begin() + portRows_, target_.begin());
    if (fromRest)
    {
        std::fill (vWalk_.begin(), vWalk_.end(), 0.0);
        std::fill (from_.begin(), from_.end(), 0.0);
    }
    else
    {
        std::copy (vOld_.begin(), vOld_.end(), vWalk_.begin());
        std::copy (vOld_.begin(), vOld_.end(), v_.begin());
        evaluate();
        combine (from_.data(), v_.data(), now().i.data(), stride_, i_.data(), np_, portRows_);
        for (int a = 0; a < np_; ++a) { const size_t n = (size_t) a; from_[n] = 2.0 * v_[n] - from_[n]; }
    }
    double done = 0.0, stride = 0.25;
    bool ok = true;
    for (int round = 0; round < 400 && ok && done < 1.0; ++round)
    {
        const double next = std::min (1.0, done + stride);
        for (int a = 0; a < np_; ++a) { const size_t n = (size_t) a; rows_[n] = from_[n] + (target_[n] - from_[n]) * next; }
        std::copy (vWalk_.begin(), vWalk_.end(), v_.begin());
        if (newton (20)) { done = next; stride *= 2.0; std::copy (v_.begin(), v_.end(), vWalk_.begin()); }
        else { stride *= 0.25; ok = stride > 1.0e-7; }
    }
    std::copy (target_.begin(), target_.end(), rows_.begin());
    if (done < 1.0) { std::copy (vWalk_.begin(), vWalk_.end(), v_.begin()); evaluate(); }
    return done >= 1.0;
}

// Finds the operating point for the present control positions.
bool Net::settle() noexcept
{
    const auto counted = stats_;
    set_ = kCoarse;
    if (! build (now(), fs_, true)) return false;
    bool ok = false;
    if (np_ > 0)
    {
        // From the last operating point first, which is close after a small change.
        std::copy (vDc_.begin(), vDc_.end(), v_.begin());
        sumSupplies (now(), 1.0);
        std::copy (now().constant.begin(), now().constant.end(), rows_.begin());
        // Op-amp inputs count as linear at first: a saturated one gives Newton no
        // direction, and at rest there is hardly a voltage across them anyway.
        unsaturated_ = true;
        ok = newton (60);
        for (int a = 0; a < np_; ++a) ok = ok && finite (v_[(size_t) a]);
        if (! ok)
        {
            // Raise the supplies in steps so that every solve starts near its answer.
            std::fill (v_.begin(), v_.end(), 0.0);
            constexpr int steps = 40;
            for (int s = 1; s <= steps; ++s)
            {
                sumSupplies (now(), (double) s / steps);
                std::copy (now().constant.begin(), now().constant.end(), rows_.begin());
                ok = newton (300);
            }
        }
        unsaturated_ = false;
        ok = ok && newton (100);
    }
    else { sumSupplies (now(), 1.0); ok = true; }

    if (ok)
    {
        combine (rows_.data(), now().constant.data(), now().i.data(), stride_, i_.data(), np_, stride_);
        for (int j = 0; j < nx_; ++j)
        {
            const double branch = rows_[(size_t) (stateRow_ + j)];
            // No current through a capacitor, no voltage across a coil.
            branchDc_[(size_t) j] = reactive_[(size_t) j].coil ? 0.0 : branch;
            xDc_[(size_t) j] = reactive_[(size_t) j].coil ? -1.0e6 * branch : reactive_[(size_t) j].g * branch;
        }
        for (int k = 0; k < ny_; ++k) outDc_[(size_t) k] = rows_[(size_t) (outRow_ + k)];
        vDc_ = v_; iDc_ = i_;
    }
    ok = buildAll() && ok;
    dirty_ = moved_ = false;
    stats_ = counted;
    return ok;
}

// One step with the matrices in use. False when no solution was found.
bool Net::step (const double* in) noexcept
{
    bool solved = true;
    const Reduced& m = now();
    double* rows = rows_.data();
    combine (rows, m.constant.data(), m.x.data(), stride_, x_.data(), nx_, stride_);
    for (int j = 0; j < nu_; ++j)
        if (const int k = sources_[(size_t) j].input; k >= 0) { u_[(size_t) j] = in[k]; addScaled (rows, m.u.data() + j * stride_, in[k], stride_); }

    stats_.samples++;
    if (np_ > 0)
    {
        // Start where the last two samples point to, as long as that is the better guess.
        const int n = portRows_;
        addTwo (guess_.data(), v_.data(), v_.data(), 1.0, vOld_.data(), -1.0, n);
        std::copy (v_.begin(), v_.begin() + n, vOld_.begin());
        if (ahead_)
        {
            addTwo (r_.data(), guess_.data(), vOld_.data(), -1.0, vOld_.data(), 0.0, n);
            if (largest (r_.data(), perEasy_.data(), n) <= 1.0) std::copy (guess_.begin(), guess_.begin() + n, v_.begin());
            else for (int a = 0; a < np_; ++a) v_[(size_t) a] = limited (ports_[(size_t) a], guess_[(size_t) a], vOld_[(size_t) a]);
        }
        solved = newton (30) || walk (false) || walk (true);
        ahead_ = apart (v_.data(), guess_.data(), n) < apart (v_.data(), vOld_.data(), n);
        combine (rows + stateRow_, rows + stateRow_, m.i.data() + stateRow_, stride_, i_.data(), np_, stride_ - stateRow_);
    }

    const double sum = renew (x_.data(), sign_.data(), m.g2.data(), rows + stateRow_, padded (nx_));
    if (! finite (sum)) { stats_.nonFinite++; moved_ = true; reset(); }
    return solved;
}

// The memory of capacitors and coils depends on the step: this keeps their voltages
// and currents while going from one set of matrices to the other.
void Net::changeStep (int to) noexcept
{
    const double *from = now().g2.data(), *next = reduced_[(size_t) to].g2.data();
    for (int j = 0; j < nx_; ++j) x_[(size_t) j] += 0.5 * sign_[(size_t) j] * (next[j] - from[j]) * rows_[(size_t) (stateRow_ + j)];
    set_ = to;
}

void Net::processMulti (const double* in) noexcept
{
    if (! ready_) return;
    if (dirty_) { dirty_ = false; buildAll(); }
    if (edge_ <= 0.0) { if (! step (in)) stats_.failures++; return; }

    std::copy (x_.begin(), x_.end(), xBefore_.begin());
    std::copy (rows_.begin() + stateRow_, rows_.begin() + outRow_, branchBefore_.begin());
    std::copy (v_.begin(), v_.end(), vBefore_.begin());
    std::copy (u_.begin(), u_.end(), uBefore_.begin());
    // Where a circuit snaps over, a whole step may have no solution; small ones do.
    bool edge = ! step (in);
    const double* y = rows_.data() + outRow_;
    for (int k = 0; k < ny_; ++k) { const size_t n = (size_t) k; edge = edge || std::abs (y[k] - last_[n] - slope_[n]) > edge_; }
    if (! edge)
    {
        for (int k = 0; k < ny_; ++k)
        {
            // Mean over the step of the parabola through the last three points.
            const size_t n = (size_t) k;
            const double change = y[k] - last_[n];
            average_[n] = last_[n] + 0.5 * change - (change - slope_[n]) * (1.0 / 12.0);
            slope_[n] = change; last_[n] = y[k];
        }
        return;
    }

    // Something switched between the last sample and this one. Go back and take the
    // way in small steps, so that the average knows when it happened.
    std::copy (xBefore_.begin(), xBefore_.end(), x_.begin());
    std::copy (branchBefore_.begin(), branchBefore_.end(), rows_.begin() + stateRow_);
    std::copy (vBefore_.begin(), vBefore_.end(), v_.begin());
    std::copy (vBefore_.begin(), vBefore_.end(), vOld_.begin());
    changeStep (kFine);
    double part[kMaxInputs];
    for (int k = 0; k < ny_; ++k) average_[(size_t) k] = 0.5 * last_[(size_t) k];
    for (int p = 1; p <= kParts; ++p)
    {
        for (int j = 0; j < nu_; ++j)
            if (const int k = sources_[(size_t) j].input; k >= 0) part[k] = uBefore_[(size_t) j] + (in[k] - uBefore_[(size_t) j]) * p / kParts;
        if (! step (part)) stats_.failures++;
        for (int k = 0; k < ny_; ++k)
        {
            const size_t n = (size_t) k;
            average_[n] += (p == kParts ? 0.5 : 1.0) * y[k];
            slope_[n] = (y[k] - last_[n]) * kParts;
            last_[n] = y[k];
        }
    }
    for (int k = 0; k < ny_; ++k) average_[(size_t) k] *= 1.0 / kParts;
    changeStep (kCoarse);
    std::copy (v_.begin(), v_.end(), vOld_.begin());
}

// Adds half a step, given by its mean and its first two moments in time, to the bell-shaped
// means over three halves (a quadratic spline), and returns the one that is complete.
double Net::bell (size_t n, double mean, double first, double second) noexcept
{
    const double done = soon_[n] + 0.5 * (mean + second) - first;
    soon_[n] = later_[n] + 0.5 * mean + first - second;
    later_[n] = 0.5 * second;
    return done;
}

void Net::processPair (const double* first, const double* second) noexcept
{
    if (! ready_) return;
    if (dirty_) { dirty_ = false; buildAll(); }
    std::copy (x_.begin(), x_.end(), xBefore_.begin());
    std::copy (rows_.begin() + stateRow_, rows_.begin() + outRow_, branchBefore_.begin());
    std::copy (v_.begin(), v_.end(), vBefore_.begin());
    std::copy (u_.begin(), u_.end(), uBefore_.begin());
    bool edge = ! step (second);
    const double* y = rows_.data() + outRow_;
    for (int k = 0; k < ny_; ++k) { const size_t n = (size_t) k; edge = edge || std::abs (y[k] - last_[n] - slope_[n]) > watch_[n]; }
    // An input that bends within the step otherwise than in the last one is an edge as well.
    for (int j = 0; j < nu_; ++j)
        if (const int k = sources_[(size_t) j].input; k >= 0)
        {
            const double sag = first[k] - 0.5 * (uBefore_[(size_t) j] + second[k]);
            edge = edge || std::abs (sag - sag_[(size_t) k]) > 0.25 * edge_;
            sag_[(size_t) k] = sag;
        }
    if (! edge)
    {
        for (int k = 0; k < ny_; ++k)
        {
            // The parabola through the last three points, a + b t + c t^2 in each half.
            const size_t n = (size_t) k;
            const double change = y[k] - last_[n], bend = change - slope_[n], c = 0.125 * bend;
            double a = last_[n], b = 0.5 * change - 0.25 * bend;
            for (size_t h = 0; h < 2; ++h)
            {
                pair_[2 * n + h] = bell (n, a + b * (1.0 / 2.0) + c * (1.0 / 3.0), a * (1.0 / 2.0) + b * (1.0 / 3.0) + c * (1.0 / 4.0), a * (1.0 / 3.0) + b * (1.0 / 4.0) + c * (1.0 / 5.0));
                a += b + c; b = 0.5 * change;
            }
            slope_[n] = change; last_[n] = y[k];
        }
        return;
    }

    // Once more in eight parts, and the part that holds a jump in eight again.
    std::copy (xBefore_.begin(), xBefore_.end(), x_.begin());
    std::copy (branchBefore_.begin(), branchBefore_.end(), rows_.begin() + stateRow_);
    std::copy (vBefore_.begin(), vBefore_.end(), v_.begin());
    std::copy (vBefore_.begin(), vBefore_.end(), vOld_.begin());
    changeStep (kFine);
    constexpr int half = kParts / 2;
    double part[kMaxInputs], from[kMaxInputs];
    for (int j = 0; j < nu_; ++j) if (const int k = sources_[(size_t) j].input; k >= 0) from[k] = uBefore_[(size_t) j];
    for (int k = 0; k < ny_; ++k) slope_[(size_t) k] *= 1.0 / kParts;
    for (size_t h = 0; h < 2; ++h)
    {
        const double* to = h == 0 ? first : second;
        const auto take = [&] (double at)
        {
            for (int j = 0; j < nu_; ++j) if (const int k = sources_[(size_t) j].input; k >= 0) part[k] = from[k] + (to[k] - from[k]) * at;
            return step (part);
        };
        // The trapezoid between two points in time, and its moments.
        const auto add = [&] (double start, double end)
        {
            const double width = 0.5 * (end - start);
            for (int k = 0; k < ny_; ++k)
            {
                const size_t n = (size_t) k;
                const double a = width * last_[n], b = width * y[k];
                moment_[n][0] += a + b; moment_[n][1] += a * start + b * end; moment_[n][2] += a * start * start + b * end * end;
                last_[n] = y[k];
            }
        };
        for (int k = 0; k < ny_; ++k) moment_[(size_t) k] = {};
        for (int p = 0; p < half; ++p)
        {
            const double start = (double) p / half, end = (double) (p + 1) / half;
            std::copy (x_.begin(), x_.end(), xPart_.begin());
            std::copy (rows_.begin() + stateRow_, rows_.begin() + outRow_, branchPart_.begin());
            std::copy (v_.begin(), v_.end(), vPart_.begin());
            std::copy (last_.begin(), last_.end(), lastPart_.begin());
            bool jump = ! take (end);
            for (int k = 0; k < ny_; ++k) { const size_t n = (size_t) k; jump = jump || std::abs (y[k] - last_[n] - slope_[n]) > kJump * watch_[n]; }
            if (jump)
            {
                std::copy (xPart_.begin(), xPart_.end(), x_.begin());
                std::copy (branchPart_.begin(), branchPart_.end(), rows_.begin() + stateRow_);
                std::copy (vPart_.begin(), vPart_.end(), v_.begin());
                std::copy (vPart_.begin(), vPart_.end(), vOld_.begin());
                changeStep (kFinest);
                for (int q = 0; q < kParts; ++q)
                {
                    const double now = start + (double) (q + 1) / (half * kParts);
                    if (! take (now)) stats_.failures++;
                    add (start + (double) q / (half * kParts), now);
                }
                changeStep (kFine);
                std::copy (v_.begin(), v_.end(), vOld_.begin());
            }
            else add (start, end);
            for (int k = 0; k < ny_; ++k) { const size_t n = (size_t) k; slope_[n] = last_[n] - lastPart_[n]; }
        }
        for (int k = 0; k < ny_; ++k) { const size_t n = (size_t) k; pair_[2 * n + h] = bell (n, moment_[n][0], moment_[n][1], moment_[n][2]); }
        for (int j = 0; j < nu_; ++j) if (const int k = sources_[(size_t) j].input; k >= 0) from[k] = first[k];
    }
    for (int k = 0; k < ny_; ++k) slope_[(size_t) k] *= kParts;
    changeStep (kCoarse);
    std::copy (v_.begin(), v_.end(), vOld_.begin());
}

double Net::voltage (const std::string& name) const
{
    if (name == "0" || name == "gnd") return 0.0;
    const auto it = names_.find (name);
    if (it == names_.end()) return std::nan ("");
    const double* row = work_.data() + (size_t) it->second * (size_t) (nz_ + nx_ + nu_ + np_);
    double sum = 0.0;
    for (int j = 0; j < nx_; ++j)
    {
        // The state before the last step.
        const double before = now().g2[(size_t) j] * rows_[(size_t) (stateRow_ + j)] - sign_[(size_t) j] * x_[(size_t) j];
        sum += row[nz_ + j] * before;
    }
    for (int j = 0; j < nu_; ++j) sum += row[nz_ + nx_ + j] * (sources_[(size_t) j].input < 0 ? sources_[(size_t) j].volts : u_[(size_t) j]);
    for (int j = 0; j < np_; ++j) sum += row[nz_ + nx_ + nu_ + j] * i_[(size_t) j];
    return sum;
}
} // namespace mr::fuzz
