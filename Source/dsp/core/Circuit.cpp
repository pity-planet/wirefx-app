#include "Circuit.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace mr::circuit
{
namespace
{
constexpr int kGround = -1;
constexpr double kGmin = 1.0e-12;

// exp() continued as a straight line, so a bad Newton step cannot overflow.
inline void safeExp (double a, double& e, double& de) noexcept
{
    constexpr double lim = 60.0;
    if (a > lim) { const double m = std::exp (lim); e = m * (1.0 + a - lim); de = m; }
    else         { e = std::exp (a); de = e; }
}

inline double softplus (double a) noexcept { return a > 40.0 ? a : std::log1p (std::exp (a)); }
inline double sigmoid  (double a) noexcept { return a > 40.0 ? 1.0 : (a < -700.0 ? 0.0 : 1.0 / (1.0 + std::exp (-a))); }

// Junction voltage limiting as used in SPICE-type simulators.
inline double limitJunction (double vNew, double vOld, double vt, double vcrit) noexcept
{
    if (vNew > vcrit && std::abs (vNew - vOld) > 2.0 * vt)
    {
        if (vOld > 0.0)
        {
            const double arg = 1.0 + (vNew - vOld) / vt;
            return arg > 0.0 ? vOld + vt * std::log (arg) : vcrit;
        }
        return vt * std::log (std::max (vNew / vt, 1.0e-12));
    }
    return vNew;
}
} // namespace

double taperFraction (Taper taper, double position) noexcept
{
    const double x = std::clamp (position, 0.0, 1.0);
    // Two-segment track, 15 % of the resistance at mid travel.
    const auto audio = [] (double t) { return t < 0.5 ? 0.3 * t : 0.15 + 1.7 * (t - 0.5); };
    switch (taper)
    {
        case Taper::audio:        return audio (x);
        case Taper::reverseAudio: return 1.0 - audio (1.0 - x);
        case Taper::linear:       break;
    }
    return x;
}

int Circuit::node (const std::string& name)
{
    if (name == "0" || name == "gnd") return kGround;
    if (nz_ > 0) throw std::logic_error ("Circuit: nothing can be added after prepare()");
    const auto it = names_.find (name);
    if (it != names_.end()) return it->second;
    const int index = (int) names_.size();
    names_.emplace (name, index);
    return index;
}

void Circuit::R (const char* a, const char* b, double ohms) { const int na = node (a), nb = node (b); resistors_.push_back ({ na, nb, 1.0 / ohms }); }
void Circuit::C (const char* a, const char* b, double f)    { const int na = node (a), nb = node (b); reactive_.push_back ({ na, nb, f, false }); }
void Circuit::L (const char* a, const char* b, double h)    { const int na = node (a), nb = node (b); reactive_.push_back ({ na, nb, h, true }); }

int Circuit::pot (const char* low, const char* wiper, const char* high, double ohms, Taper taper, double initial)
{
    const int l = node (low), w = node (wiper), h = node (high);
    pots_.push_back ({ l, w, h, ohms, taper, initial, false });
    return (int) pots_.size() - 1;
}

int Circuit::rheostat (const char* a, const char* b, double ohms, Taper taper, double initial)
{
    const int na = node (a), nb = node (b);
    pots_.push_back ({ na, nb, nb, ohms, taper, initial, true });
    return (int) pots_.size() - 1;
}

int Circuit::variable (const char* a, const char* b, double ohms)
{
    const int na = node (a), nb = node (b);
    vars_.push_back ({ na, nb, ohms });
    return (int) vars_.size() - 1;
}

void Circuit::supply (const char* p, const char* n, double volts) { const int a = node (p), b = node (n); sources_.push_back ({ a, b, volts, -1 }); }
int  Circuit::input  (const char* p, const char* n)               { const int a = node (p), b = node (n); sources_.push_back ({ a, b, 0.0, numInputs_ }); return numInputs_++; }
int  Circuit::output (const char* p, const char* n)               { const int a = node (p), b = node (n); outputs_.push_back ({ a, b }); return (int) outputs_.size() - 1; }

int Circuit::addPort (int sa, int sb, int ia, int ib, double tol, Limit limit, double vt, double is, double polarity)
{
    const double vcrit = vt > 0.0 ? vt * std::log (vt / (std::sqrt (2.0) * is)) : 0.0;
    ports_.push_back ({ sa, sb, ia, ib, tol, limit, vt, vcrit, polarity, 0.0, 0.0 });
    return (int) ports_.size() - 1;
}

// Supply rails as a pair of steep junctions to ground. The slope never becomes
// zero, so the solver can always find its way back from a saturated op-amp.
void Circuit::addClamp (int nodeIndex, double hi, double lo, double referenceCurrent)
{
    if (hi > 1.0e6) return;
    constexpr double is = 1.0e-14, vt = 0.02;
    const double drop = vt * std::log (referenceCurrent / is); // reaches the rail at this current
    const int port = addPort (nodeIndex, kGround, nodeIndex, kGround, 1.0e-6, Limit::clamp, vt, is);
    ports_[(size_t) port].hi = hi - drop;
    ports_[(size_t) port].lo = lo + drop;
    devices_.push_back ({ Kind::clamp, port, { is, vt, hi - drop, lo + drop } });
}

double Circuit::limited (const Port& p, double next, double old) noexcept
{
    switch (p.limit)
    {
        case Limit::junction: return p.polarity * limitJunction (p.polarity * next, p.polarity * old, p.vt, p.vcrit);
        case Limit::pair:     return next >= 0.0 ? limitJunction (next, old, p.vt, p.vcrit) : -limitJunction (-next, -old, p.vt, p.vcrit);
        case Limit::clamp:
            if (next > p.hi) return p.hi + limitJunction (next - p.hi, old - p.hi, p.vt, p.vcrit);
            if (next < p.lo) return p.lo - limitJunction (p.lo - next, p.lo - old, p.vt, p.vcrit);
            return next;
        case Limit::none:     break;
    }
    return next;
}

void Circuit::diode (const char* anode, const char* cathode, const DiodeModel& m)
{
    const int a = node (anode), c = node (cathode);
    const double vt = m.n * kVt;
    devices_.push_back ({ Kind::diode, addPort (a, c, a, c, 1.0e-6, Limit::junction, vt, m.is), { m.is, vt } });
}

void Circuit::diodePair (const char* na, const char* nb, const DiodeModel& f, const DiodeModel& r)
{
    const int a = node (na), b = node (nb);
    const double vf = f.n * kVt, vr = r.n * kVt;
    const int port = addPort (a, b, a, b, 1.0e-6, Limit::pair, std::min (vf, vr), std::max (f.is, r.is));
    devices_.push_back ({ Kind::diodePair, port, { f.is, vf, r.is, vr } });
}

void Circuit::bjt (const char* c, const char* b, const char* e, const BjtModel& m)
{
    const int nc = node (c), nb = node (b), ne = node (e);
    const double pol = m.pnp ? -1.0 : 1.0;
    const int first = addPort (nb, ne, nb, ne, 1.0e-6, Limit::junction, kVt, m.is, pol);
    addPort (nb, nc, nb, nc, 1.0e-6, Limit::junction, kVt, m.is, pol);
    devices_.push_back ({ Kind::bjt, first, { m.is, m.bf, m.br, pol } });
}

void Circuit::jfet (const char* d, const char* g, const char* s, const JfetModel& m)
{
    const int nd = node (d), ng = node (g), ns = node (s);
    const double pol = m.pChannel ? -1.0 : 1.0;
    const double vp = -std::abs (m.vp);
    const int first = addPort (ng, ns, ng, ns, 1.0e-6, Limit::junction, kVt, 1.0e-14, pol);
    addPort (nd, ns, nd, ns, 1.0e-6);
    devices_.push_back ({ Kind::jfet, first, { m.idss / (vp * vp), vp, m.lambda, pol } });
}

void Circuit::triode (const char* p, const char* g, const char* k, const TriodeModel& m)
{
    const int np = node (p), ng = node (g), nk = node (k);
    const int first = addPort (ng, nk, ng, nk, 1.0e-6);
    addPort (np, nk, np, nk, 1.0e-5);
    devices_.push_back ({ Kind::triode, first, { m.mu, m.ex, m.kg1, m.kp, m.kvb, m.gridG } });
}

void Circuit::opampIdeal (const char* plus, const char* minus, const char* out)
{
    const int a = node (plus), b = node (minus), o = node (out);
    ideals_.push_back ({ a, b, o, 0.0 });
}

void Circuit::opamp (const char* plus, const char* minus, const char* out, const OpAmpModel& m)
{
    // Finite linear gain, a small output resistance, then the supply rails.
    const std::string inner = "_oa" + std::to_string (ideals_.size());
    const int a = node (plus), b = node (minus), o = node (out), x = node (inner);
    ideals_.push_back ({ a, b, x, 1.0 / m.gain });
    resistors_.push_back ({ x, o, 1.0 / 100.0 });
    addClamp (o, m.hi, m.lo, 1.0);
}

void Circuit::opampSlew (const char* plus, const char* minus, const char* out, const SlewOpAmpModel& m)
{
    // Input pair as a saturating transconductor charging the compensation
    // capacitor (sets both gain-bandwidth and slew rate). The rails clamp that
    // node, as they do in the real part, and a buffer drives the output.
    const std::string inner = "_oa" + std::to_string (ideals_.size());
    const int a = node (plus), b = node (minus), o = node (out), x = node (inner);
    constexpr double cc = 30.0e-12;
    const double gm = 6.283185307179586 * m.gbw * cc;
    const double imax = m.slew * cc;

    reactive_.push_back ({ x, kGround, cc, false });
    resistors_.push_back ({ x, kGround, gm / m.dcGain });
    const int gmPort = addPort (a, b, kGround, x, 1.0e-7);
    devices_.push_back ({ Kind::transconductor, gmPort, { gm, imax } });
    addClamp (x, m.hi, m.lo, imax);
    ideals_.push_back ({ x, o, o, 0.0 });
}

bool Circuit::prepare (double sampleRate)
{
    // Names are only needed to put the netlist together. Dropping them here makes a
    // prepared circuit a set of plain arrays, so assigning it to another one built the
    // same way allocates nothing: CircuitEffect starts its second channel like that,
    // on the audio thread. A std::map would be copied node by node.
    const int nodes = names_.empty() ? std::max (0, nz_ - nu_ - (int) ideals_.size()) : numNodes();
    names_.clear();
    fs_ = sampleRate;
    nx_ = (int) reactive_.size();
    nu_ = (int) sources_.size();
    nn_ = (int) ports_.size();
    ny_ = (int) outputs_.size();

    nz_ = nodes + nu_ + (int) ideals_.size();
    nr_ = nx_ + nu_ + nn_;

    const auto size = [] (int a, int b) { return (size_t) std::max (a, 0) * (size_t) std::max (b, 0); };
    work_.assign (size (nz_, nz_ + nr_), 0.0);
    bx_.assign (size (nx_, nx_), 0.0); bu_.assign (size (nx_, nu_), 0.0); bn_.assign (size (nx_, nn_), 0.0);
    px_.assign (size (nn_, nx_), 0.0); pu_.assign (size (nn_, nu_), 0.0); k_.assign  (size (nn_, nn_), 0.0);
    yx_.assign (size (ny_, nx_), 0.0); yu_.assign (size (ny_, nu_), 0.0); yn_.assign (size (ny_, nn_), 0.0);

    for (auto* s : { &x_, &xDc_ }) s->assign ((size_t) nx_, 0.0);
    for (auto* s : { &v_, &vDc_, &i_, &p_, &r_, &rTry_, &vTry_, &iTry_, &dv_ }) s->assign ((size_t) nn_, 0.0);
    jac_.assign (size (nn_, nn_), 0.0);
    sys_.assign (size (nn_, nn_ + 1), 0.0);
    u_.assign ((size_t) nu_, 0.0);
    y_.assign ((size_t) std::max (ny_, 1), 0.0);
    stats_ = {};

    prepared_ = solveDc();
    dirty_ = false;
    if (prepared_) reset();
    return prepared_;
}

void Circuit::reset() noexcept
{
    std::copy (xDc_.begin(), xDc_.end(), x_.begin());
    std::copy (vDc_.begin(), vDc_.end(), v_.begin());
}

void Circuit::setPot (int id, double position) noexcept
{
    auto& p = pots_[(size_t) id];
    if (p.pos != position) { p.pos = position; dirty_ = true; }
}

void Circuit::setVariable (int id, double ohms) noexcept
{
    auto& r = vars_[(size_t) id];
    if (r.ohms != ohms) { r.ohms = ohms; dirty_ = true; }
}

bool Circuit::buildReduced (bool dc) noexcept
{
    const int width = nz_ + nr_;
    std::fill (work_.begin(), work_.end(), 0.0);
    const auto at = [&] (int row, int col) -> double& { return work_[(size_t) row * (size_t) width + (size_t) col]; };
    const auto stampG = [&] (int a, int b, double g)
    {
        if (a >= 0) at (a, a) += g;
        if (b >= 0) at (b, b) += g;
        if (a >= 0 && b >= 0) { at (a, b) -= g; at (b, a) -= g; }
    };

    const int colX = nz_, colU = nz_ + nx_, colN = colU + nu_;
    const int nodes = nz_ - nu_ - (int) ideals_.size();

    for (int n = 0; n < nodes; ++n) at (n, n) += kGmin;
    for (const auto& r : resistors_) stampG (r.a, r.b, r.g);
    for (const auto& r : vars_)      stampG (r.a, r.b, 1.0 / std::max (r.ohms, 1.0e-3));
    for (const auto& p : pots_)
    {
        const double f = taperFraction (p.taper, p.pos);
        constexpr double endStop = 1.0; // ohms left at the end of the track
        stampG (p.low, p.wiper, 1.0 / (p.ohms * f + endStop));
        if (! p.two) stampG (p.wiper, p.high, 1.0 / (p.ohms * (1.0 - f) + endStop));
    }

    for (int j = 0; j < nx_; ++j)
    {
        auto& c = reactive_[(size_t) j];
        c.sign = c.inductor ? -1.0 : 1.0;
        if (dc) c.g = c.inductor ? 1.0e6 : kGmin;                                 // short / open
        else    c.g = c.inductor ? 1.0 / (2.0 * fs_ * c.value) : 2.0 * fs_ * c.value; // trapezoidal rule
        stampG (c.a, c.b, c.g);
        if (c.a >= 0) at (c.a, colX + j) += 1.0;
        if (c.b >= 0) at (c.b, colX + j) -= 1.0;
    }

    int row = nodes;
    for (int j = 0; j < nu_; ++j, ++row)
    {
        const auto& s = sources_[(size_t) j];
        if (s.p >= 0) { at (row, s.p) += 1.0; at (s.p, row) += 1.0; }
        if (s.n >= 0) { at (row, s.n) -= 1.0; at (s.n, row) -= 1.0; }
        at (row, colU + j) = 1.0;
    }
    for (const auto& o : ideals_)
    {
        if (o.plus  >= 0) at (row, o.plus)  += 1.0;
        if (o.minus >= 0) at (row, o.minus) -= 1.0;
        if (o.out   >= 0) { at (row, o.out) -= o.inverseGain; at (o.out, row) += 1.0; }
        ++row;
    }
    for (int j = 0; j < nn_; ++j)
    {
        const auto& p = ports_[(size_t) j];
        if (p.ia >= 0) at (p.ia, colN + j) -= 1.0;
        if (p.ib >= 0) at (p.ib, colN + j) += 1.0;
    }

    // Gauss-Jordan with partial pivoting: the right-hand block becomes S^-1 B.
    for (int c = 0; c < nz_; ++c)
    {
        int best = c;
        for (int r = c + 1; r < nz_; ++r)
            if (std::abs (at (r, c)) > std::abs (at (best, c))) best = r;
        if (std::abs (at (best, c)) < 1.0e-18) return false;
        if (best != c)
            for (int q = c; q < width; ++q) std::swap (at (best, q), at (c, q));
        const double inv = 1.0 / at (c, c);
        for (int q = c; q < width; ++q) at (c, q) *= inv;
        for (int r = 0; r < nz_; ++r)
        {
            if (r == c) continue;
            const double f = at (r, c);
            if (f == 0.0) continue;
            for (int q = c; q < width; ++q) at (r, q) -= f * at (c, q);
        }
    }

    const auto diff = [&] (int a, int b, int col) { return (a >= 0 ? at (a, col) : 0.0) - (b >= 0 ? at (b, col) : 0.0); };
    const auto fill = [&] (std::vector<double>& m, int rowIndex, int cols, int a, int b, int firstCol)
    {
        for (int q = 0; q < cols; ++q) m[(size_t) (rowIndex * cols + q)] = diff (a, b, firstCol + q);
    };
    for (int j = 0; j < nx_; ++j) { const auto& c = reactive_[(size_t) j]; fill (bx_, j, nx_, c.a, c.b, colX); fill (bu_, j, nu_, c.a, c.b, colU); fill (bn_, j, nn_, c.a, c.b, colN); }
    for (int j = 0; j < nn_; ++j) { const auto& p = ports_[(size_t) j];    fill (px_, j, nx_, p.sa, p.sb, colX); fill (pu_, j, nu_, p.sa, p.sb, colU); fill (k_, j, nn_, p.sa, p.sb, colN); }
    for (int j = 0; j < ny_; ++j) { const auto& o = outputs_[(size_t) j];  fill (yx_, j, nx_, o.p, o.n, colX); fill (yu_, j, nu_, o.p, o.n, colU); fill (yn_, j, nn_, o.p, o.n, colN); }
    return true;
}

void Circuit::evaluate (const double* v, double* cur, double* jac) const noexcept
{
    std::fill (jac, jac + (size_t) nn_ * (size_t) nn_, 0.0);
    const auto J = [&] (int r, int c) -> double& { return jac[(size_t) r * (size_t) nn_ + (size_t) c]; };

    for (const auto& d : devices_)
    {
        const int a = d.port, b = d.port + 1;
        switch (d.kind)
        {
            case Kind::diode:
            {
                double e, de; safeExp (v[a] / d.p[1], e, de);
                cur[a]   = d.p[0] * (e - 1.0) + kGmin * v[a];
                J (a, a) = d.p[0] * de / d.p[1] + kGmin;
                break;
            }
            case Kind::diodePair:
            {
                double e, de, f, df; safeExp (v[a] / d.p[1], e, de); safeExp (-v[a] / d.p[3], f, df);
                cur[a]   = d.p[0] * (e - 1.0) - d.p[2] * (f - 1.0) + kGmin * v[a];
                J (a, a) = d.p[0] * de / d.p[1] + d.p[2] * df / d.p[3] + kGmin;
                break;
            }
            case Kind::bjt: // Ebers-Moll, transport form
            {
                const double is = d.p[0], bf = d.p[1], br = d.p[2], pol = d.p[3];
                double ef, def, er, der;
                safeExp (pol * v[a] / kVt, ef, def);
                safeExp (pol * v[b] / kVt, er, der);
                const double transport = is * (ef - er);
                cur[a] = pol * (is / bf * (ef - 1.0) + transport) + kGmin * v[a];
                cur[b] = pol * (is / br * (er - 1.0) - transport) + kGmin * v[b];
                const double gf = is * def / kVt, gr = is * der / kVt;
                J (a, a) = gf / bf + gf + kGmin;  J (a, b) = -gr;
                J (b, a) = -gf;                   J (b, b) = gr / br + gr + kGmin;
                break;
            }
            case Kind::jfet: // square law, symmetric in drain and source, with gate junction
            {
                const double beta = d.p[0], vp = d.p[1], lambda = d.p[2], pol = d.p[3];
                const double vgs = pol * v[a], vds = pol * v[b];
                const auto channel = [&] (double vg, double vd, double& id, double& gm, double& gds)
                {
                    const double ov = vg - vp;
                    if (ov <= 0.0) { id = 0.0; gm = 0.0; gds = 0.0; return; }
                    const double m = 1.0 + lambda * vd;
                    if (vd < ov) { const double q = 2.0 * ov * vd - vd * vd; id = beta * q * m; gm = beta * 2.0 * vd * m; gds = beta * ((2.0 * ov - 2.0 * vd) * m + q * lambda); }
                    else         { id = beta * ov * ov * m; gm = 2.0 * beta * ov * m; gds = beta * ov * ov * lambda; }
                };
                double id, gm, gds;
                if (vds >= 0.0) channel (vgs, vds, id, gm, gds);
                else { double f1, f2; channel (vgs - vds, -vds, id, f1, f2); id = -id; gm = -f1; gds = f1 + f2; }
                double e, de; safeExp (vgs / kVt, e, de);
                cur[a] = pol * 1.0e-14 * (e - 1.0) + kGmin * v[a];
                cur[b] = pol * id + 1.0e-9 * v[b];
                J (a, a) = 1.0e-14 * de / kVt + kGmin;
                J (b, a) = gm;
                J (b, b) = gds + 1.0e-9;
                break;
            }
            case Kind::triode: // Koren plate-current equation with a smooth grid-current knee
            {
                const double mu = d.p[0], ex = d.p[1], kg1 = d.p[2], kp = d.p[3], kvb = d.p[4], gg = d.p[5];
                const double vg = v[a], vk = v[b];
                double ip = 0.0, gm = 0.0, gp = 0.0;
                if (vk > 0.0)
                {
                    const double s = std::sqrt (kvb + vk * vk);
                    const double arg = kp * (1.0 / mu + vg / s);
                    const double sp = softplus (arg), sg = sigmoid (arg);
                    const double e1 = vk / kp * sp;
                    if (e1 > 1.0e-12)
                    {
                        ip = 2.0 * std::pow (e1, ex) / kg1;
                        const double dIp = ex * ip / e1;
                        gm = dIp * vk * sg / s;
                        gp = dIp * (sp / kp - vk * vk * vg * sg / (s * s * s));
                    }
                }
                constexpr double knee = 12.0;
                const double g0 = softplus (knee * vg) / knee, root = std::sqrt (g0);
                cur[a] = gg * g0 * root + 1.0e-10 * vg;
                cur[b] = ip + 1.0e-9 * vk;
                J (a, a) = 1.5 * gg * root * sigmoid (knee * vg) + 1.0e-10;
                J (b, a) = gm;
                J (b, b) = gp + 1.0e-9;
                break;
            }
            case Kind::clamp:
            {
                double e, de, f, df; safeExp ((v[a] - d.p[2]) / d.p[1], e, de); safeExp ((d.p[3] - v[a]) / d.p[1], f, df);
                cur[a]   = d.p[0] * (e - f);
                J (a, a) = d.p[0] * (de + df) / d.p[1];
                break;
            }
            case Kind::transconductor:
            {
                const double t = std::tanh (d.p[0] * v[a] / d.p[1]);
                cur[a]   = d.p[1] * t;
                J (a, a) = d.p[0] * (1.0 - t * t);
                break;
            }
        }
    }
}

double Circuit::residual (const double* v, const double* cur, double* r) const noexcept
{
    double worst = 0.0;
    for (int a = 0; a < nn_; ++a)
    {
        double s = p_[(size_t) a] - v[a];
        const double* row = k_.data() + (size_t) a * (size_t) nn_;
        for (int b = 0; b < nn_; ++b) s += row[b] * cur[b];
        r[a] = s;
        worst = std::max (worst, std::abs (s) / ports_[(size_t) a].tol);
    }
    return worst;
}

bool Circuit::newton (int maxIterations) noexcept
{
    evaluate (v_.data(), i_.data(), jac_.data());
    double merit = residual (v_.data(), i_.data(), r_.data());
    const int w = nn_ + 1;

    for (int it = 1; it <= maxIterations; ++it)
    {
        // (I - K dI/dV) dv = r
        for (int a = 0; a < nn_; ++a)
        {
            for (int b = 0; b < nn_; ++b)
            {
                double s = a == b ? 1.0 : 0.0;
                for (int c = 0; c < nn_; ++c) s -= k_[(size_t) (a * nn_ + c)] * jac_[(size_t) (c * nn_ + b)];
                sys_[(size_t) (a * w + b)] = s;
            }
            sys_[(size_t) (a * w + nn_)] = r_[(size_t) a];
        }
        for (int c = 0; c < nn_; ++c)
        {
            int best = c;
            for (int a = c + 1; a < nn_; ++a)
                if (std::abs (sys_[(size_t) (a * w + c)]) > std::abs (sys_[(size_t) (best * w + c)])) best = a;
            const double pivot = sys_[(size_t) (best * w + c)];
            if (! (std::abs (pivot) > 1.0e-30)) return false;
            if (best != c) for (int q = c; q < w; ++q) std::swap (sys_[(size_t) (best * w + q)], sys_[(size_t) (c * w + q)]);
            for (int a = c + 1; a < nn_; ++a)
            {
                const double f = sys_[(size_t) (a * w + c)] / pivot;
                if (f != 0.0) for (int q = c; q < w; ++q) sys_[(size_t) (a * w + q)] -= f * sys_[(size_t) (c * w + q)];
            }
        }
        for (int a = nn_ - 1; a >= 0; --a)
        {
            double s = sys_[(size_t) (a * w + nn_)];
            for (int b = a + 1; b < nn_; ++b) s -= sys_[(size_t) (a * w + b)] * dv_[(size_t) b];
            dv_[(size_t) a] = s / sys_[(size_t) (a * w + a)];
        }

        // First: plain Newton with junction limiting, which may raise the
        // residual for a step or two on its way down. After that: insist on a
        // falling residual, for the rare sample where that cycles.
        const bool lineSearch = it > 12;
        double step = 1.0, meritTry = merit, move = 0.0;
        for (int half = 0; half < (lineSearch ? 10 : 1); ++half, step *= 0.5)
        {
            move = 0.0;
            for (int a = 0; a < nn_; ++a)
            {
                const auto& port = ports_[(size_t) a];
                const double old = v_[(size_t) a], full = old + dv_[(size_t) a];
                vTry_[(size_t) a] = limited (port, old + step * dv_[(size_t) a], old);
                move = std::max (move, (std::abs (dv_[(size_t) a]) + 1.0e3 * std::abs (vTry_[(size_t) a] - full)) / port.tol);
            }
            evaluate (vTry_.data(), iTry_.data(), jac_.data());
            meritTry = residual (vTry_.data(), iTry_.data(), rTry_.data());
            if (meritTry < merit || meritTry < 1.0) break;
        }
        std::swap (v_, vTry_); std::swap (i_, iTry_); std::swap (r_, rTry_);
        merit = meritTry;
        stats_.iterations++;
        stats_.maxIterations = std::max (stats_.maxIterations, it);
        // Convergence is quadratic: a full step this small leaves an error far below it.
        if (merit < 1.0 || move < 10.0) return true;
        if (! std::isfinite (merit)) return false;
    }
    return false;
}

bool Circuit::solveDc() noexcept
{
    if (! buildReduced (true)) return false;
    std::fill (v_.begin(), v_.end(), 0.0);

    // Raise the supplies in steps so that every solve starts close to its answer.
    bool ok = true;
    constexpr int steps = 40;
    for (int s = 1; s <= steps; ++s)
    {
        for (int a = 0; a < nn_; ++a)
        {
            double sum = 0.0;
            for (int j = 0; j < nu_; ++j)
                if (sources_[(size_t) j].inputIndex < 0) sum += pu_[(size_t) (a * nu_ + j)] * sources_[(size_t) j].volts * s / steps;
            p_[(size_t) a] = sum;
        }
        ok = nn_ == 0 || newton (200);
    }
    if (! ok) return false;

    std::vector<double>& branch = xDc_;
    for (int j = 0; j < nx_; ++j)
    {
        double vb = 0.0;
        for (int q = 0; q < nu_; ++q) if (sources_[(size_t) q].inputIndex < 0) vb += bu_[(size_t) (j * nu_ + q)] * sources_[(size_t) q].volts;
        for (int q = 0; q < nn_; ++q) vb += bn_[(size_t) (j * nn_ + q)] * i_[(size_t) q];
        branch[(size_t) j] = vb;
    }
    vDc_ = v_;
    if (! buildReduced (false)) return false;
    // Capacitor: no DC current, so x = G v. Inductor: x = -i.
    for (int j = 0; j < nx_; ++j)
        xDc_[(size_t) j] = reactive_[(size_t) j].inductor ? -1.0e6 * branch[(size_t) j] : reactive_[(size_t) j].g * branch[(size_t) j];
    stats_ = {};
    return true;
}

void Circuit::processMulti (const double* in) noexcept
{
    if (! prepared_) { std::fill (y_.begin(), y_.end(), 0.0); return; }
    if (dirty_) { dirty_ = false; buildReduced (false); }

    for (int j = 0; j < nu_; ++j)
    {
        const auto& s = sources_[(size_t) j];
        u_[(size_t) j] = s.inputIndex < 0 ? s.volts : in[s.inputIndex];
    }
    for (int a = 0; a < nn_; ++a)
    {
        double s = 0.0;
        for (int q = 0; q < nx_; ++q) s += px_[(size_t) (a * nx_ + q)] * x_[(size_t) q];
        for (int q = 0; q < nu_; ++q) s += pu_[(size_t) (a * nu_ + q)] * u_[(size_t) q];
        p_[(size_t) a] = s;
    }

    stats_.samples++;
    if (nn_ > 0 && ! newton (80)) stats_.failures++;

    bool finite = true;
    for (int a = 0; a < ny_; ++a)
    {
        double s = 0.0;
        for (int q = 0; q < nx_; ++q) s += yx_[(size_t) (a * nx_ + q)] * x_[(size_t) q];
        for (int q = 0; q < nu_; ++q) s += yu_[(size_t) (a * nu_ + q)] * u_[(size_t) q];
        for (int q = 0; q < nn_; ++q) s += yn_[(size_t) (a * nn_ + q)] * i_[(size_t) q];
        y_[(size_t) a] = s;
        finite = finite && std::isfinite (s);
    }
    if (! finite)
    {
        stats_.nonFinite++;
        reset();
        std::fill (y_.begin(), y_.end(), 0.0);
        return;
    }

    // Branch voltages use the old state, so collect them before writing it back.
    double* next = work_.data(); // free after buildReduced(); nz * (nz + nr) >= nx
    for (int j = 0; j < nx_; ++j)
    {
        double vb = 0.0;
        for (int q = 0; q < nx_; ++q) vb += bx_[(size_t) (j * nx_ + q)] * x_[(size_t) q];
        for (int q = 0; q < nu_; ++q) vb += bu_[(size_t) (j * nu_ + q)] * u_[(size_t) q];
        for (int q = 0; q < nn_; ++q) vb += bn_[(size_t) (j * nn_ + q)] * i_[(size_t) q];
        const auto& c = reactive_[(size_t) j];
        next[j] = c.sign * (2.0 * c.g * vb - x_[(size_t) j]);
    }
    std::copy (next, next + nx_, x_.begin());
}
} // namespace mr::circuit
