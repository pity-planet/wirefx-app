#include "Network.h"

#include "Constants.h"
#include "Simd.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace mr::amp
{
// Square law, the same in both directions.
void jfetCurrent (double vgs, double vds, double beta, double pinch, double& i, double& gm, double& gd) noexcept
{
    if (beta < 0.0) { jfetCurrent (-vgs, -vds, -beta, pinch, i, gm, gd); i = -i; return; }      // the other polarity: listed with a negative current
    constexpr double lambda = 0.01;
    const bool turned = vds < 0.0;
    const double vg = turned ? vgs - vds : vgs, vd = std::abs (vds), over = vg - pinch;
    double id = 0.0, m = 0.0, g = 0.0;
    if (over > 0.0)
    {
        const double f = 1.0 + lambda * vd;
        if (vd < over) { const double q = (2.0 * over - vd) * vd; id = beta * q * f; m = 2.0 * beta * vd * f; g = beta * (2.0 * (over - vd) * f + q * lambda); }
        else           { id = beta * over * over * f; m = 2.0 * beta * over * f; g = beta * over * over * lambda; }
    }
    if (turned) { i = -id; gm = -m; gd = m + g; } else { i = id; gm = m; gd = g; }
}

// --- parts ---------------------------------------------------------------------
bool Network::active (const When (&when)[3]) const noexcept
{
    for (const auto& w : when) if (w.param >= 0 && ((w.mask >> choices_[(size_t) w.param]) & 1u) == 0) return false;
    return true;
}

const Network::Linear* Network::chosen (const Linear& first) const noexcept
{
    for (const Linear* l = &first;; l = &plan_->otherLinear[(size_t) l->next]) { if (active (l->when)) return l; if (l->next < 0) return nullptr; }
}
const Network::Device* Network::chosen (const Device& first) const noexcept
{
    for (const Device* d = &first;; d = &plan_->otherDevices[(size_t) d->next]) { if (active (d->when)) return d; if (d->next < 0) return nullptr; }
}

double Network::conductance (const Linear& l) const noexcept
{
    if (! active (l.when)) return 0.0;
    double ohms = l.value;
    if (l.potLow || l.potHigh)
    {
        const double x = l.control >= 0 ? positions_[(size_t) l.control] : 0.5;
        const double f = lawFraction (l.law, l.inverse ? 1.0 - x : x);
        ohms = l.value * (l.potLow ? f : 1.0 - f) + kEndStop;
    }
    if (l.sets) ohms *= cathodeScale_;
    return 1.0 / ohms;
}

// Current a -> b of a capacitor or coil: g * v - state, and the next state a * v + b * state.
void Network::companion (const Linear& first, double& g, double& a, double& b) const noexcept
{
    g = a = b = 0.0;
    const Linear* now = chosen (first);
    if (now == nullptr) return;
    const Linear& l = *now;
    const double rate = plan_->rate;
    if (l.reactive == Reactive::capacitor)
    {
        g = l.value * rate / kTheta; b = -kRest / kTheta; a = g * (1.0 - b);
    }
    else
    {
        const double x = l.value * rate, d = 1.0 / (x + l.series * kTheta), keep = x - l.series * kRest;
        g = kTheta * d; a = -(kRest + keep * g) * d; b = keep * d;
    }
}

// --- set-up --------------------------------------------------------------------
void Network::prepare (const BlockData& data, double rate, const Options& options)
{
    const int params = std::max (data.numKnobs, options.speakerParameter + 1);
    choices_.assign ((size_t) params, 0);
    positions_.assign ((size_t) params, 0.5);
    for (int i = 0; i < data.numKnobs; ++i)
    {
        const auto& k = data.knobs[i];
        if (k.choices != nullptr || k.unit == Unit::onOff) choices_[(size_t) i] = (int) k.def;
        else positions_[(size_t) i] = k.def / 10.0;
    }
    buildPlan (data, rate, options);
    allocate();
    refresh();
}

void Network::allocate()
{
    const Plan& p = *plan_;
    v_.assign (p.names.size() + 2, 0.0); dc_.assign (p.names.size(), 0.0);
    v_[p.names.size()] = 1.0;
    fixedNow_ = p.fixedVolts;
    drawn_.assign (p.supplyNodes.size() + 1, 0.0);
    clusters_.assign (p.clusters.size(), {}); links_.clear();
    for (size_t i = 0; i < p.clusters.size(); ++i)
    {
        const auto& q = p.clusters[i];
        auto& c = clusters_[i];
        c.ports = q.numPorts(); c.inputs = (int) q.inputs.size(); c.states = (int) q.states.size(); c.knowns = (int) q.knowns.size(); c.probes = (int) q.probes.size();
        c.given = c.knowns + c.inputs + c.states;
        c.firstLink = (int) links_.size();
        for (const auto& in : q.inputs) { Link x; x.source = in.source; x.node = in.node; x.scaled = in.scaled; links_.push_back (x); }
        // Two numbers behind the voltages of the nodes: one, and the current of a saturated core.
        for (const auto& u : q.knowns) c.knownNodes.push_back (u.kind == Column::supply ? u.node : (int) p.names.size() + (u.kind == Column::one ? 0 : 1));

        int port = 0;
        for (int d : q.triodes)  { const auto& t = p.devices[(size_t) d]; c.triodes.push_back ({ t.tube, t.parallel, port, d, true }); port += 2; }
        for (int d : q.pentodes) { const auto& t = p.devices[(size_t) d]; c.pentodes.push_back ({ t.tube, t.parallel, port, d, true }); port += 3; }
        for (int d : q.others)
        {
            const auto& t = p.devices[(size_t) d];
            OtherSlot s { t.kind, port, d, true, { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 } };
            switch (t.kind)
            {
                case DeviceKind::jfet:  s.p[0] = t.extra[0] / (t.extra[1] * t.extra[1]); s.p[1] = -std::abs (t.extra[1]); break;
                case DeviceKind::diode:
                    for (int k = 0; k < 4; k += 2)
                    {
                        const double is = t.extra[k], vt = t.extra[k + 1] * kThermal;
                        s.p[k] = is; s.p[k + 1] = vt; s.p[4 + k / 2] = is > 0.0 ? vt * std::log (vt / (std::sqrt (2.0) * is)) : 1.0e9;
                    }
                    break;
                case DeviceKind::clamp: s.p[0] = t.parallel + kZenerDrop; break;
                default:                s.p[0] = t.extra[0]; s.p[1] = t.extra[1]; break;
            }
            c.others.push_back (s);
            port += t.kind == DeviceKind::jfet ? 2 : 1;
        }
        for (const auto& l : q.loads) { LoadSlot x; x.port = l.port; x.link = -1; x.cluster = l.cluster; x.input = l.input; c.loads.push_back (x); }
        layOut (c, q);
    }
    for (size_t i = 0; i < clusters_.size(); ++i)
    {
        auto& c = clusters_[i];
        for (auto& l : c.loads) l.link = clusters_[(size_t) l.cluster].firstLink + l.input;
        size_t ties = 0; // see connect()
        for (const auto& l : p.clusters[i].loads) ties += (size_t) std::count_if (l.others.begin(), l.others.end(), [] (int where) { return where <= -2; });
        c.back.assign (ties, {});
    }
    used_ = (int) clusters_.size();
    size_t work = (size_t) p.maxNodes * (size_t) (p.maxNodes + p.maxColumns) + p.names.size() + 64;
    for (const auto& c : clusters_) work = std::max (work, 2 * (size_t) c.ports * (size_t) c.ports + (size_t) c.slopeCount);
    scratch_.assign (work, 0.0);
    saturationNode_ = -1;
    for (const auto& d : p.devices) if (d.kind == DeviceKind::transformer && p.fluxLimit > 0.0) saturationNode_ = d.nodes[3];
    layOutWhole();
}

int Network::node (const std::string& name) const
{
    const auto& all = plan_->names;
    const auto it = std::find (all.begin(), all.end(), name);
    return it == all.end() ? -1 : (int) (it - all.begin());
}

// --- controls --------------------------------------------------------------------
void Network::setSwitch (int param, int choice) noexcept
{
    if (choices_[(size_t) param] == choice) return;
    choices_[(size_t) param] = choice;
    const auto uses = [param] (const When (&when)[3]) { for (const auto& w : when) if (w.param == param) return true; return false; };
    for (size_t i = 0; i < clusters_.size(); ++i)
    {
        const auto& q = plan_->clusters[i];
        bool touched = false;
        for (int index : q.parts) for (const Linear* l = &plan_->linear[(size_t) index];; l = &plan_->otherLinear[(size_t) l->next]) { touched = touched || uses (l->when); if (l->next < 0) break; }
        for (const auto* list : { &q.triodes, &q.pentodes, &q.others, &q.gains })
            for (int index : *list) for (const Device* d = &plan_->devices[(size_t) index];; d = &plan_->otherDevices[(size_t) d->next]) { touched = touched || uses (d->when); if (d->next < 0) break; }
        if (touched) clusters_[i].dirty = true;
    }
}

void Network::setPosition (int param, double position) noexcept
{
    if (positions_[(size_t) param] == position) return;
    positions_[(size_t) param] = position;
    for (size_t i = 0; i < clusters_.size(); ++i)
        for (int l : plan_->clusters[i].parts) if (plan_->linear[(size_t) l].control == param) clusters_[i].dirty = true;
}

void Network::setMaster (double ratio) noexcept
{
    if (ratio == master_) return;
    master_ = ratio;
    updateOffsets();
}

void Network::updateOffsets() noexcept
{
    const Plan& p = *plan_;
    if (p.masterFrom < 0) return;
    const double offset = (1.0 - master_) * dc_[(size_t) p.masterFrom];
    for (auto& x : links_) if (x.scaled) { x.scale = master_; x.offset = offset; }
    whole_.attention = true;
    for (size_t i = 0; i < clusters_.size(); ++i) if (p.clusters[i].scaledPart >= 0) clusters_[i].dirty = true;
}

bool Network::movesOperatingPoint (int param) const
{
    const auto uses = [param] (const When (&when)[3]) { return std::any_of (std::begin (when), std::end (when), [param] (const When& w) { return w.param == param; }); };
    const Plan& p = *plan_;
    for (const auto* list : { &p.linear, &p.otherLinear, &p.chain }) for (const auto& l : *list)
        if (uses (l.when) && l.reactive != Reactive::capacitor && std::strncmp (l.ref, "SP.", 3) != 0 && std::strcmp (l.ref, "RL") != 0) return true;
    for (const auto* list : { &p.devices, &p.otherDevices }) for (const auto& d : *list) if (uses (d.when)) return true;
    return std::any_of (p.fixedWhen.begin(), p.fixedWhen.end(), [param] (const When& w) { return w.param == param; });
}

void Network::playUpTo (int node) noexcept
{
    if (whole_.up) handOver (false);
    const int before = used_;
    used_ = (int) clusters_.size();
    if (node >= 0)
        for (size_t i = 0; i < plan_->clusters.size(); ++i)
            for (int n : plan_->clusters[i].nodes) if (n == node) used_ = (int) i + 1;
    corePlays_ = true;
    for (size_t i = (size_t) used_; i < plan_->clusters.size(); ++i) if (plan_->clusters[i].transformer >= 0) corePlays_ = false;
    connect();
    // What stood still comes back in its steady state.
    if (used_ > before) startStates (dc_, before);
}

void Network::setIdleCurrent (double ratio) noexcept
{
    if (ratio == idle_) return;
    idle_ = ratio;
    applyIdleCurrent();
}

// The grid voltage, or the cathode resistor, that gives the output tubes their share of
// the listed current. dc_ holds the operating point with the listed one.
void Network::applyIdleCurrent() noexcept
{
    const Plan& p = *plan_;
    fixedNow_ = p.fixedVolts;
    const double oldScale = cathodeScale_;
    cathodeScale_ = 1.0;
    const bool supply = std::any_of (p.fixedSets.begin(), p.fixedSets.end(), [] (char c) { return c != 0; });
    if (idle_ != 1.0) for (const auto& first : p.devices)
    {
        const Device* now = chosen (first);
        if (now == nullptr || first.kind != DeviceKind::pentode || std::strncmp (first.ref, "OUT.", 4) != 0) continue;
        const Device& d = *now;
        const double vk = dc_[(size_t) d.nodes[2]], vg = dc_[(size_t) d.nodes[1]] - vk, vp = dc_[(size_t) d.nodes[0]] - vk, vs = dc_[(size_t) d.nodes[3]] - vk;
        const double wanted = idle_ * d.tube->pentode (vg, vp, vs).i;
        double lo = vg - 60.0, hi = vg + 60.0;
        for (int i = 0; i < 50; ++i) { const double x = 0.5 * (lo + hi); (d.tube->pentode (x, vp, vs).i < wanted ? lo : hi) = x; }
        const double move = 0.5 * (lo + hi) - vg;
        if (supply) { for (size_t i = 0; i < p.fixedNode.size(); ++i) if (p.fixedSets[i]) fixedNow_[i] = p.fixedVolts[i] + move; }
        else if (vk > 0.1) cathodeScale_ = std::max (0.05, (vk - move) / vk / idle_);
        break;
    }
    if (cathodeScale_ != oldScale)
        for (size_t i = 0; i < clusters_.size(); ++i) for (int l : p.clusters[i].parts) if (p.linear[(size_t) l].sets) clusters_[i].dirty = true;
}

void Network::refresh() noexcept
{
    const Plan& p = *plan_;
    bool changed = false;
    for (size_t i = 0; i < clusters_.size(); ++i) if (clusters_[i].dirty) { rebuild ((int) i); changed = true; }
    if (changed) connect();
    for (size_t i = 0; i < p.fixedNode.size(); ++i)
    {
        const auto& w = p.fixedWhen[i];
        if (std::find (p.supplyNodes.begin(), p.supplyNodes.end(), p.fixedNode[i]) != p.supplyNodes.end()) continue;
        if (w.param < 0 || ((w.mask >> choices_[(size_t) w.param]) & 1u)) v_[(size_t) p.fixedNode[i]] = fixedNow_[i];
    }
}

// Works the linear side of a cluster out: every control, input current, probe and state
// as a sum over the states, supplies, inputs and tube currents.
void Network::rebuild (int ci) noexcept
{
    const Plan& p = *plan_;
    const auto& q = p.clusters[(size_t) ci];
    auto& c = clusters_[(size_t) ci];
    c.dirty = false; c.on = false;
    const int n = (int) q.nodes.size(), columns = c.given + c.ports, width = n + columns;
    const int firstKnown = c.states, firstInput = firstKnown + c.knowns, firstPort = firstInput + c.inputs;
    double* w = scratch_.data();
    std::fill (w, w + n * width, 0.0);
    double* place = w + n * width;                           // node -> row, or -1
    for (size_t i = 0; i < p.names.size(); ++i) place[i] = -1.0;
    for (int i = 0; i < n; ++i) place[q.nodes[(size_t) i]] = i;
    const auto rowOf = [&] (int node) { return (int) place[node]; };
    const bool scaledHere = q.scaledPart >= 0;
    const double steady = scaledHere ? (1.0 - master_) * dc_[(size_t) p.masterFrom] : 0.0;
    const auto columnOf = [&] (int node) -> int              // of a voltage that is given from outside
    {
        for (int k = 0; k < c.inputs; ++k) if (q.inputs[(size_t) k].node == node) return firstInput + k;
        for (int k = 0; k < c.knowns; ++k) if (q.knowns[(size_t) k].kind == Column::supply && q.knowns[(size_t) k].node == node) return firstKnown + k;
        return -1;
    };
    const auto one = [&] { for (int k = 0; k < c.knowns; ++k) if (q.knowns[(size_t) k].kind == Column::one) return firstKnown + k; return -1; };

    const auto isIdeal = [&] (int node)
    {
        for (int d : q.others) if (p.devices[(size_t) d].kind == DeviceKind::opamp && p.devices[(size_t) d].nodes[2] == node) return true;
        for (int d : q.gains) if (p.devices[(size_t) d].nodes[1] == node) return true;
        return false;
    };
    // Equation of `row` contains g * v (node). Given voltages go to the right-hand side.
    const auto term = [&] (int row, int node, double g)
    {
        if (row < 0 || node == 0 || g == 0.0) return;
        if (scaledHere && node == p.masterTo) { w[row * width + rowOf (p.masterFrom)] += g * master_; w[row * width + n + one()] -= g * steady; return; }
        const int r = rowOf (node);
        if (r >= 0) w[row * width + r] += g; else { const int k = columnOf (node); if (k >= 0) w[row * width + n + k] -= g; }
    };
    const auto equation = [&] (int node, double& factor)     // sum of currents at this node; behind the master control it counts at the node before it
    {
        factor = 1.0;
        if (scaledHere && node == p.masterTo) { factor = master_; return rowOf (p.masterFrom); }
        const int r = node > 0 ? rowOf (node) : -1;
        return r >= 0 && ! isIdeal (node) ? r : -1;
    };
    const auto tie = [&] (int a, int b, double g)
    {
        double f = 1.0;
        const int ra = equation (a, f); term (ra, a, f * g); term (ra, b, -f * g);
        const int rb = equation (b, f); term (rb, b, f * g); term (rb, a, -f * g);
    };
    // A current given by column `column` leaves node a and enters node b.
    const auto flow = [&] (int a, int b, int column, double sign)
    {
        double f = 1.0;
        const int ra = a > 0 ? equation (a, f) : -1; if (ra >= 0) w[ra * width + n + column] -= sign * f;
        const int rb = b > 0 ? equation (b, f) : -1; if (rb >= 0) w[rb * width + n + column] += sign * f;
    };

    for (int i = 0; i < n; ++i) if (! isIdeal (q.nodes[(size_t) i])) w[i * width + i] = kLeak;
    for (int i : q.parts)
    {
        const auto& l = p.linear[(size_t) i];
        if (l.reactive != Reactive::none) continue;
        const double g = conductance (l);
        if (g != 0.0) { tie (l.a, l.b, g); c.on = true; }
    }
    const Device* core = q.transformer >= 0 ? &p.devices[(size_t) q.transformer] : nullptr;
    double windingG = 0.0, windingA = 0.0, windingB = 0.0;
    if (core != nullptr)
    {
        const double half = 0.5 * core->extra[1] * p.rate, ohm = core->extra[2], den = 1.0 / (half + ohm * kTheta), keep = half - ohm * kRest;
        windingG = kTheta * den; windingA = (kRest + keep * windingG) * den; windingB = keep * den; // next state = A * v + B * state
        c.on = true;
    }
    for (int s = 0; s < c.states; ++s)
    {
        const auto& info = q.states[(size_t) s];
        if (info.kind == State::part)
        {
            const auto& l = p.linear[(size_t) info.index];
            double g, a, b; companion (l, g, a, b);
            c.gone[(size_t) s] = g == 0.0;
            if (g == 0.0) { c.state()[s] = 0.0; continue; }
            tie (l.a, l.b, g); flow (l.b, l.a, s, 1.0); c.on = true;
        }
        else if (info.kind == State::node) flow (0, info.index, s, 1.0);
        else if (info.kind != State::output)
        {
            // Current from the plate into its half of the primary: g * (plate - centre - turns * secondary) + state.
            const bool first = info.kind == State::windingOne;
            const int plate = core->nodes[first ? 0 : 2], centre = core->nodes[1], spk = core->nodes[3];
            const double turns = first ? core->parallel : -core->parallel;
            double f = 1.0;
            const int rp = equation (plate, f), rs = equation (spk, f);
            term (rp, plate, windingG); term (rp, centre, -windingG); term (rp, spk, -turns * windingG);
            term (rs, plate, -turns * windingG); term (rs, centre, turns * windingG); term (rs, spk, turns * turns * windingG);
            if (rp >= 0) w[rp * width + n + s] -= 1.0;
            if (rs >= 0) w[rs * width + n + s] += turns;
        }
    }
    for (const auto& i : q.implied) flow (0, i.node, i.state, -1.0);
    for (int i : q.shared) { double g, a, b; const auto& l = p.linear[(size_t) i]; companion (l, g, a, b); tie (l.a, l.b, g); c.on = true; }
    for (int k = 0; k < c.knowns; ++k)
        if (q.knowns[(size_t) k].kind == Column::saturation) { double f = 1.0; const int r = equation (core->nodes[3], f); if (r >= 0) w[r * width + n + firstKnown + k] -= 1.0; }

    // Devices of another switch position carry no current.
    const auto turn = [&] (auto& s) { s.on = chosen (p.devices[(size_t) s.device]) != nullptr; c.on = c.on || s.on; return s.on; };
    const auto plug = [&] (auto& s) { const Device* d = chosen (p.devices[(size_t) s.device]); s.tube = d->tube; s.parallel = d->parallel; };
    for (auto& s : c.triodes)  if (turn (s)) plug (s); else s.parallel = 0.0;
    for (auto& s : c.pentodes) if (turn (s)) plug (s); else s.parallel = 0.0;
    for (auto& s : c.others)   turn (s);
    for (int k = 0; k < c.ports; ++k)
    {
        const auto& x = q.ports[(size_t) k];
        if (x.out >= 0) flow (x.out, x.in, firstPort + k, 1.0);
    }

    // Outputs without source resistance: an equation of their own instead of a sum of currents.
    for (const auto& s : c.others)
    {
        if (s.kind != DeviceKind::opamp) continue;
        const auto& d = p.devices[(size_t) s.device];
        const int r = rowOf (d.nodes[2]);
        if (! s.on) { term (r, d.nodes[2], 1.0); continue; }
        // plus - minus = out / gain + change of out / bandwidth + what the rails push back
        const double inertia = p.rate / kBandwidth;
        term (r, d.nodes[0], 1.0); term (r, d.nodes[1], -1.0); term (r, d.nodes[2], -1.0 / kOpenLoop - inertia);
        for (int k = 0; k < c.states; ++k) if (q.states[(size_t) k].kind == State::output && q.states[(size_t) k].index == s.device) w[r * width + n + k] -= inertia;
        w[r * width + n + firstPort + s.port] += 1.0;
    }
    for (int i : q.gains)
    {
        const auto& d = p.devices[(size_t) i];
        const int r = rowOf (d.nodes[1]);
        term (r, d.nodes[1], 1.0);
        if (active (d.when)) { term (r, d.nodes[0], -d.parallel); c.on = true; }
    }

    // Gauss-Jordan with row exchange: afterwards row i holds the voltage of node i.
    for (int k = 0; k < n; ++k)
    {
        int best = k;
        for (int r = k + 1; r < n; ++r) if (std::abs (w[r * width + k]) > std::abs (w[best * width + k])) best = r;
        if (best != k) for (int j = k; j < width; ++j) std::swap (w[best * width + j], w[k * width + j]);
        double* row = w + k * width;
        const double inverse = 1.0 / row[k];
        for (int j = k; j < width; ++j) row[j] *= inverse;
        for (int r = 0; r < n; ++r)
        {
            const double f = w[r * width + k];
            if (r == k || f == 0.0) continue;
            double* other = w + r * width;
            const int whole = k + ((width - k) & ~(simd::kWidth - 1));
            simd::subtract (other, row, f, k, whole);
            for (int j = whole; j < width; ++j) other[j] -= f * row[j];
        }
    }
    const auto voltageOf = [&] (int node, int column) -> double
    {
        if (node <= 0) return 0.0;
        if (scaledHere && node == p.masterTo) return master_ * w[rowOf (p.masterFrom) * width + n + column] + (column == one() ? steady : 0.0);
        const int r = rowOf (node);
        if (r >= 0) return w[r * width + n + column];
        return columnOf (node) == column ? 1.0 : 0.0;
    };

    // The rows this cluster needs. The running network has the knowns and inputs before the states.
    std::fill (c.at (c.controlAt), c.at (c.controlAt) + c.controlRows * columns, 0.0);
    std::fill (c.at (c.memoryAt), c.at (c.memoryAt) + c.memoryRows * columns, 0.0);
    std::fill (c.at (c.supplyAt), c.at (c.supplyAt) + c.supplyRows * columns, 0.0);
    const int supplies = (int) q.supplies.size();
    const auto supplyRow = [&] (int node) { for (int k = 0; k < supplies; ++k) if (p.supplyNodes[(size_t) q.supplies[(size_t) k]] == node) return k; return -1; };
    for (int col = 0; col < columns; ++col)
    {
        const int to = col < firstKnown ? c.knowns + c.inputs + col : (col < firstPort ? col - firstKnown : col);
        double* control = c.at (c.controlAt) + to * c.controlRows;
        double* next = c.at (c.memoryAt) + to * c.memoryRows;
        double* probe = next + c.states;
        double* drawn = c.at (c.supplyAt) + to * c.supplyRows;
        for (int k = 0; k < c.ports; ++k) control[k] = voltageOf (q.ports[(size_t) k].plus, col) - voltageOf (q.ports[(size_t) k].minus, col);
        for (int k = 0; k < c.probes; ++k) probe[k] = voltageOf (q.probes[(size_t) k], col);
        // What a part draws from an input or a supply.
        const auto account = [&] (int a, int b, double current)
        {
            for (int k = 0; k < c.inputs; ++k) { if (q.inputs[(size_t) k].node == a) control[c.ports + k] += current; if (q.inputs[(size_t) k].node == b) control[c.ports + k] -= current; }
            const int sa = supplyRow (a), sb = supplyRow (b);
            if (sa >= 0) drawn[sa] += current;
            if (sb >= 0) drawn[sb] -= current;
        };
        for (int i : q.parts)
        {
            const auto& l = p.linear[(size_t) i];
            if (l.reactive == Reactive::none) account (l.a, l.b, conductance (l) * (voltageOf (l.a, col) - voltageOf (l.b, col)));
        }
        // Capacitors with shared memory: their currents and what they leave in the memory of a node.
        const auto feed = [&] (int node, double amount)
        {
            for (int s = 0; s < c.states; ++s) if (q.states[(size_t) s].kind == State::node && q.states[(size_t) s].index == node) next[s] += amount;
        };
        for (int i : q.shared)
        {
            const auto& l = p.linear[(size_t) i];
            double g, a, b; companion (l, g, a, b);
            const double across = voltageOf (l.a, col) - voltageOf (l.b, col);
            account (l.a, l.b, g * across);
            feed (l.a, a * across); feed (l.b, -a * across);
        }
        for (const auto& i : q.implied) if (i.state == col) account (0, i.node, -1.0);
        for (int s = 0; s < c.states; ++s)
        {
            const auto& info = q.states[(size_t) s];
            if (info.kind == State::node) { if (s == col) { account (0, info.index, 1.0); next[s] -= kRest / kTheta; } }
            else if (info.kind == State::part)
            {
                const auto& l = p.linear[(size_t) info.index];
                double g, a, b; companion (l, g, a, b);
                const double across = voltageOf (l.a, col) - voltageOf (l.b, col);
                account (l.a, l.b, g * across - (s == col && g != 0.0 ? 1.0 : 0.0));
                next[s] = a * across + (s == col ? b : 0.0);
            }
            else if (info.kind == State::output) next[s] = voltageOf (p.devices[(size_t) info.index].nodes[2], col);
            else
            {
                const bool first = info.kind == State::windingOne;
                const double across = voltageOf (core->nodes[first ? 0 : 2], col) - voltageOf (core->nodes[1], col) - (first ? 1.0 : -1.0) * core->parallel * voltageOf (core->nodes[3], col);
                account (core->nodes[1], 0, -(windingG * across + (s == col ? 1.0 : 0.0)));
                next[s] = windingA * across + (s == col ? windingB : 0.0);
            }
        }
        if (col >= firstPort)
        {
            const auto& x = q.ports[(size_t) (col - firstPort)];
            const int s = x.out > 0 ? supplyRow (x.out) : -1;
            if (s >= 0) drawn[s] += 1.0;
        }
    }
    updateOffsets();
    c.dirty = false; c.stale = c.resync = true;
    whole_.stages[(size_t) ci].fresh = false; whole_.attention = true;

    // How far a slope may move before it is worked in again: in proportion to itself and to
    // the conductance it works against.
    double* const floor = c.at (c.floorAt);
    const auto against = [&] (int port) { return 1.0 / std::max (-c.at (c.controlAt)[(c.given + port) * c.controlRows + port], 1.0); };
    int at = 0;
    for (const auto& s : c.triodes)  { const double plate = against (s.port); floor[at] = plate; floor[at + 1] = kGainFloor * plate; floor[at + 2] = against (s.port + 1); floor[at + 3] = 1.0; at += 4; }
    for (const auto& s : c.pentodes)
    {
        const double plate = against (s.port), screen = against (s.port + 1);
        floor[at] = plate; floor[at + 1] = floor[at + 2] = kGainFloor * plate; floor[at + 3] = against (s.port + 2);
        floor[at + 4] = floor[at + 6] = kGainFloor * screen; floor[at + 5] = screen; floor[at + 7] = 1.0;
        at += 8;
    }
    for (const auto& s : c.others) { const double plate = against (s.port); floor[at] = floor[at + 1] = plate; floor[at + 2] = floor[at + 3] = 1.0; at += 4; }
    for (int k = 0; at < c.slopeCount; ++k, ++at) floor[at] = k < q.loadPorts ? against (c.ports - q.loadPorts + k) : 1.0;
    if (c.on) return;
    // Nothing here plays any more: no currents, and nothing drawn.
    std::fill_n (c.at (0), c.portRows + c.controlRows, 0.0);
    std::fill_n (c.at (c.inverseAt), (c.ports + c.inputs + 1) * (c.portRows + c.controlRows), 0.0);
    for (int j = 0; j < c.inputs; ++j) { auto& x = links_[(size_t) (c.firstLink + j)]; x.current = x.admittance = x.carry = 0.0; std::fill (std::begin (x.with), std::end (x.with), 0.0); }
}

} // namespace mr::amp
