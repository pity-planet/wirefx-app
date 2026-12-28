// Operating point, and starting or moving the memory of the network from it.
#include "Network.h"

#include "Constants.h"

#include <algorithm>
#include <cstring>

namespace mr::amp
{
namespace
{
// Gaussian elimination with row exchange; skips zeros, of which there are many. b becomes the solution.
bool solve (std::vector<double>& a, std::vector<double>& b, int n)
{
    const auto at = [&] (int r, int c) -> double& { return a[(size_t) r * (size_t) n + (size_t) c]; };
    std::vector<int> used;
    for (int c = 0; c < n; ++c)
    {
        int best = c;
        for (int r = c + 1; r < n; ++r) if (std::abs (at (r, c)) > std::abs (at (best, c))) best = r;
        if (std::abs (at (best, c)) < 1.0e-30) return false;
        if (best != c) { for (int k = c; k < n; ++k) std::swap (at (best, k), at (c, k)); std::swap (b[(size_t) best], b[(size_t) c]); }
        used.clear();
        for (int k = c; k < n; ++k) if (at (c, k) != 0.0) used.push_back (k);
        for (int r = c + 1; r < n; ++r)
        {
            if (at (r, c) == 0.0) continue;
            const double f = at (r, c) / at (c, c);
            for (int k : used) at (r, k) -= f * at (c, k);
            b[(size_t) r] -= f * b[(size_t) c];
        }
    }
    for (int r = n - 1; r >= 0; --r)
    {
        double s = b[(size_t) r];
        for (int k = r + 1; k < n; ++k) if (at (r, k) != 0.0) s -= at (r, k) * b[(size_t) k];
        b[(size_t) r] = s / at (r, r);
    }
    return true;
}
} // namespace

bool Network::solveDc (std::vector<double>& volts) const
{
    const Plan& p = *plan_;
    const int total = (int) p.names.size();
    std::vector<int> unknown ((size_t) total, -1);
    std::vector<double> given ((size_t) total, 0.0);
    unknown[0] = unknown[(size_t) p.inputNode] = -2;
    for (size_t i = 0; i < p.fixedNode.size(); ++i)
    {
        const auto& w = p.fixedWhen[i];
        unknown[(size_t) p.fixedNode[i]] = -2;
        if (w.param < 0 || ((w.mask >> choices_[(size_t) w.param]) & 1u)) given[(size_t) p.fixedNode[i]] = fixedNow_[i];
    }
    int n = 0;
    for (int i = 0; i < total; ++i) if (unknown[(size_t) i] != -2 && ! (i == p.masterTo && p.masterFrom >= 0)) unknown[(size_t) i] = n++;
    if (p.masterFrom >= 0) unknown[(size_t) p.masterTo] = unknown[(size_t) p.masterFrom];
    std::vector<char> ideal ((size_t) n, 0);
    for (const auto& d : p.devices)
    {
        if (d.kind == DeviceKind::opamp) ideal[(size_t) unknown[(size_t) d.nodes[2]]] = 1;
        if (d.kind == DeviceKind::gain)  ideal[(size_t) unknown[(size_t) d.nodes[1]]] = 1;
    }

    const auto run = [&] (std::vector<double>& v, double supply, int limit) -> bool
    {
        std::vector<double> a, b;
        const auto col = [&] (int node) { return unknown[(size_t) node]; };
        const auto row = [&] (int node) { const int r = unknown[(size_t) node]; return r >= 0 && ideal[(size_t) r] ? -1 : r; };
        for (int i = 0; i < total; ++i) if (col (i) == -2) v[(size_t) i] = supply * given[(size_t) i];
        for (int iteration = 0; iteration < limit; ++iteration)
        {
            a.assign ((size_t) n * (size_t) n, 0.0); b.assign ((size_t) n, 0.0);
            const auto put = [&] (int r, int node, double g)
            {
                if (r < 0) return;
                if (col (node) >= 0) a[(size_t) r * (size_t) n + (size_t) col (node)] += g; else b[(size_t) r] -= g * v[(size_t) node];
            };
            const auto tie = [&] (int x, int y, double g) { put (row (x), x, g); put (row (x), y, -g); put (row (y), y, g); put (row (y), x, -g); };
            const auto draw = [&] (int from, int to, double amps) { if (row (from) >= 0) b[(size_t) row (from)] -= amps; if (row (to) >= 0) b[(size_t) row (to)] += amps; };
            for (int r = 0; r < n; ++r) if (! ideal[(size_t) r]) a[(size_t) r * (size_t) n + (size_t) r] += kLeak;
            for (const auto* list : { &p.linear, &p.chain }) for (const auto& l : *list)
            {
                const Linear* now = chosen (l);
                if (l.reactive == Reactive::capacitor || now == nullptr) continue;
                tie (l.a, l.b, l.reactive == Reactive::coil ? 1.0 / std::max (now->series, 1.0e-3) : conductance (l));
            }
            // Current from `out` to `back` with slopes against up to four nodes.
            const auto device = [&] (int out, int back, double amps, std::initializer_list<std::pair<int, double>> slopes)
            {
                double sum = 0.0;
                for (const auto& [node, g] : slopes)
                {
                    put (row (out), node, g); put (row (back), node, -g); put (row (out), back, -g); put (row (back), back, g);
                    sum += g * (v[(size_t) node] - v[(size_t) back]);
                }
                draw (out, back, amps - sum);
            };
            for (const auto& first : p.devices)
            {
                const Device* now = chosen (first);
                const bool here = now != nullptr;
                const Device& d = here ? *now : first;
                const auto* k = d.nodes;
                const auto u = [&] (int x, int y) { return v[(size_t) k[x]] - v[(size_t) k[y]]; };
                switch (d.kind)
                {
                    case DeviceKind::triode:
                    {
                        if (! here) break;
                        const auto t = d.tube->triode (u (1, 2), u (0, 2)); const auto g = GridCurrent::at (u (1, 2));
                        device (k[0], k[2], d.parallel * t.i, { { k[1], d.parallel * t.gm }, { k[0], d.parallel * t.gp + 1.0e-9 } });
                        device (k[1], k[2], d.parallel * g.i, { { k[1], d.parallel * g.g } });
                        break;
                    }
                    case DeviceKind::pentode:
                    {
                        if (! here) break;
                        const auto t = d.tube->pentode (u (1, 2), u (0, 2), u (3, 2)); const auto g = GridCurrent::at (u (1, 2)); const double m = d.parallel;
                        device (k[0], k[2], m * t.i, { { k[1], m * t.gm }, { k[0], m * t.gp + 1.0e-9 }, { k[3], m * t.gs } });
                        device (k[3], k[2], m * t.is, { { k[1], m * t.sm }, { k[0], m * t.sp }, { k[3], m * t.ss + 1.0e-9 } });
                        device (k[1], k[2], m * g.i, { { k[1], m * g.g } });
                        break;
                    }
                    case DeviceKind::jfet:
                    {
                        if (! here) break;
                        double i, gm, gd; jfetCurrent (u (1, 2), u (0, 2), d.extra[0] / (d.extra[1] * d.extra[1]), -std::abs (d.extra[1]), i, gm, gd);
                        device (k[0], k[2], i, { { k[1], gm }, { k[0], gd + 1.0e-9 } });
                        break;
                    }
                    case DeviceKind::diode:
                    {
                        if (! here) break;
                        const double x = std::clamp (u (0, 1), -0.9, 0.9);
                        double i = kDiodeLeak * x, g = kDiodeLeak;
                        for (int way = 0; way < 4; way += 2)
                        {
                            if (d.extra[way] <= 0.0) continue;
                            const double vt = d.extra[way + 1] * kThermal, sign = way == 0 ? 1.0 : -1.0, y = d.extra[way] * std::exp (sign * x / vt);
                            i += sign * (y - d.extra[way]); g += y / vt;
                        }
                        put (row (k[0]), k[0], g); put (row (k[0]), k[1], -g); put (row (k[1]), k[1], g); put (row (k[1]), k[0], -g);
                        draw (k[0], k[1], i - g * x);
                        break;
                    }
                    case DeviceKind::clamp: break;       // does not conduct at rest
                    case DeviceKind::opamp:
                    {
                        const int r = col (k[2]);
                        if (! here) { put (r, k[2], 1.0); break; }
                        // Outside the rails the output counts as fixed there.
                        const double y = v[(size_t) k[2]];
                        put (r, k[0], 1.0); put (r, k[1], -1.0); put (r, k[2], -1.0 / kOpenLoop);
                        if (y > d.extra[1]) { put (r, k[2], -kRailSlope); b[(size_t) r] -= kRailSlope * d.extra[1]; }
                        if (y < d.extra[0]) { put (r, k[2], -kRailSlope); b[(size_t) r] -= kRailSlope * d.extra[0]; }
                        break;
                    }
                    case DeviceKind::gain: put (col (k[1]), k[1], 1.0); if (here) put (col (k[1]), k[0], -d.parallel); break;
                    case DeviceKind::transformer:
                    {
                        // What the two halves of the primary do not cancel flows through the core, across the secondary.
                        const double g = 1.0 / std::max (d.extra[2], 0.01);
                        tie (k[0], k[1], g); put (row (k[3]), k[0], -d.parallel * g); put (row (k[3]), k[1], d.parallel * g);
                        if (k[2] >= 0) { tie (k[2], k[1], g); put (row (k[3]), k[2], d.parallel * g); put (row (k[3]), k[1], -d.parallel * g); }
                        break;
                    }
                    case DeviceKind::master: break;
                }
            }
            if (! solve (a, b, n)) return false;
            double move = 0.0;
            for (int i = 0; i < total; ++i) if (col (i) >= 0) move = std::max (move, std::abs (b[(size_t) col (i)] - v[(size_t) i]));
            const double part = move > 40.0 ? 40.0 / move : 1.0;
            for (int i = 0; i < total; ++i) if (col (i) >= 0) v[(size_t) i] += part * (b[(size_t) col (i)] - v[(size_t) i]);
            if (move < 1.0e-8) return true;
        }
        return false;
    };

    if (volts.size() == (size_t) total && run (volts, 1.0, 40)) return true;
    volts.assign ((size_t) total, 0.0);
    for (double supply : { 0.02, 0.1, 0.3, 0.6 }) run (volts, supply, 200);
    return run (volts, 1.0, 400);
}

void Network::start (const std::vector<double>& volts) noexcept
{
    std::copy (volts.begin(), volts.end(), v_.begin());
    std::copy (volts.begin(), volts.end(), dc_.begin());
    updateOffsets();
    applyIdleCurrent();
    refresh();
    startStates (volts, 0);
}

// Memory of one part, and of any state, when nothing moves.
double Network::steadyPart (int part, const std::vector<double>& volts) const noexcept
{
    const Plan& p = *plan_;
    double g, a, b;
    companion (p.linear[(size_t) part], g, a, b);
    if (g == 0.0) return 0.0;
    const auto& l = *chosen (p.linear[(size_t) part]);
    // The added master control lets the steady part through whole.
    const double across = volts[(size_t) (l.a == p.masterTo && p.masterFrom >= 0 ? p.masterFrom : l.a)] - volts[(size_t) (l.b == p.masterTo && p.masterFrom >= 0 ? p.masterFrom : l.b)];
    return l.reactive == Reactive::capacitor ? g * across : g * across - across / std::max (l.series, 1.0e-3);
}

double Network::steadyState (const ClusterPlan& q, int state, const std::vector<double>& volts) const noexcept
{
    const Plan& p = *plan_;
    const auto at = [&] (int node) { return node >= 0 ? volts[(size_t) node] : 0.0; };
    const auto& info = q.states[(size_t) state];
    if (info.kind == State::part) return steadyPart (info.index, volts);
    if (info.kind == State::node)
    {
        double sum = 0.0;
        for (int i : q.shared) { const auto& l = p.linear[(size_t) i]; if (l.a == info.index) sum += steadyPart (i, volts); if (l.b == info.index) sum -= steadyPart (i, volts); }
        return sum;
    }
    const auto& d = p.devices[(size_t) info.index];
    if (info.kind == State::output) return at (d.nodes[2]);
    const double half = 0.5 * d.extra[1] * p.rate, ohm = std::max (d.extra[2], 0.01), g = kTheta / (half + ohm * kTheta);
    const double across = at (d.nodes[info.kind == State::windingOne ? 0 : 2]) - at (d.nodes[1]);
    return across / ohm - g * across;
}

void Network::startStates (const std::vector<double>& volts, int firstCluster) noexcept
{
    const Plan& p = *plan_;
    fluxKeep_ = 1.0 - 1.0e-3 / (p.inductance * p.rate);
    for (size_t i = (size_t) firstCluster; i < clusters_.size(); ++i)
    {
        const auto& q = p.clusters[i];
        auto& c = clusters_[i];
        for (int k = 0; k < c.probes; ++k) v_[(size_t) q.probes[(size_t) k]] = volts[(size_t) q.probes[(size_t) k]];
        for (int s = 0; s < c.states; ++s) c.state()[s] = steadyState (q, s, volts);
        for (int k = 0; k < c.ports; ++k) { const auto& x = q.ports[(size_t) k]; c.e()[k] = volts[(size_t) std::max (x.plus, 0)] - volts[(size_t) std::max (x.minus, 0)]; }
        for (int j = 0; j < c.inputs; ++j) { auto& in = links_[(size_t) (c.firstLink + j)]; in.volts = volts[(size_t) q.inputs[(size_t) j].source]; in.carry = in.current = 0.0; c.inputVolts()[j] = in.volts; }
        for (auto& s : c.others) s.last = c.e()[s.port];
        if (q.transformer >= 0 && p.fluxLimit > 0.0)
        {
            // The core carries what the two halves of the primary do not cancel.
            const auto& d = p.devices[(size_t) q.transformer];
            const double ohm = std::max (d.extra[2], 0.01), one = volts[(size_t) d.nodes[0]] - volts[(size_t) d.nodes[1]], two = d.nodes[2] >= 0 ? volts[(size_t) d.nodes[2]] - volts[(size_t) d.nodes[1]] : 0.0;
            const double amps = d.parallel * (one - two) / ohm;
            flux_ = 0.0;
            fluxLimit_ = p.fluxLimit + std::abs (amps) * p.inductance; // a gapped core has room for the steady part
            for (int k = 0; k < 60; ++k)
            {
                const double x = flux_ / fluxLimit_, x6 = x * x * x * x * x * x;
                flux_ -= (flux_ * (1.0 + x6) - amps * p.inductance) / (1.0 + 7.0 * x6);
            }
            const double x = flux_ / fluxLimit_;
            saturation_ = flux_ / p.inductance * x * x * x * x * x * x;
            // The straight part of the core carries only the rest.
            for (int s = 0; s < c.states; ++s)
            {
                if (q.states[(size_t) s].kind != State::part || std::strcmp (p.linear[(size_t) q.states[(size_t) s].index].ref, "OT.core") != 0) continue;
                c.state()[s] = -flux_ / p.inductance;
            }
        }
    }
    for (int i = (int) clusters_.size() - 1; i >= firstCluster; --i) settleCurrents (i);
}

void Network::shift (const Network& before, const std::vector<double>& from, const std::vector<double>& to) noexcept
{
    const Plan& p = *plan_;
    if (whole_.up) handOver (false);
    for (size_t i = 0; i < dc_.size(); ++i) { v_[i] += to[i] - from[i]; dc_[i] = to[i]; }
    updateOffsets();
    applyIdleCurrent();
    refresh();
    for (size_t i = 0; i < clusters_.size(); ++i)
    {
        const auto& q = p.clusters[i];
        auto& c = clusters_[i];
        for (int s = 0; s < c.states; ++s)
        {
            const auto& info = q.states[(size_t) s];
            const bool was = info.kind != State::part || before.chosen (p.linear[(size_t) info.index]) == chosen (p.linear[(size_t) info.index]);
            const double now = steadyState (q, s, to), old = before.steadyState (q, s, from);
            c.state()[s] = was ? c.state()[s] + now - old : now;
        }
        for (int k = 0; k < c.ports; ++k)
        {
            const auto& x = q.ports[(size_t) k]; const auto a = (size_t) std::max (x.plus, 0), b = (size_t) std::max (x.minus, 0);
            c.e()[k] += to[a] - to[b] - from[a] + from[b];
        }
        for (int j = 0; j < c.inputs; ++j) { auto& in = links_[(size_t) (c.firstLink + j)]; const auto n = (size_t) q.inputs[(size_t) j].source; in.volts += to[n] - from[n]; in.carry = 0.0; c.inputVolts()[j] = in.volts; }
        for (auto& s : c.others) s.last = c.e()[s.port];
    }
    for (int i = (int) clusters_.size() - 1; i >= 0; --i) settleCurrents (i);
}

// Currents, `part` and answers that belong to the present controls. The later clusters come first.
void Network::settleCurrents (int ci) noexcept
{
    auto& c = clusters_[(size_t) ci];
    if (! c.on) return;
    double* const i = c.i(); double* const e = c.e(); double* const part = c.at (c.partAt); double* const x = c.at (c.variablesAt);
    const double* const control = c.at (c.controlAt); const int rows = c.controlRows;
    v_[plan_->names.size() + 1] = saturation_;
    for (int k = 0; k < c.knowns; ++k) x[k] = v_[(size_t) c.knownNodes[(size_t) k]];
    gatherLoads (ci);
    std::fill_n (i, c.portRows, 0.0);
    look (ci, i, c.at (c.slopesAt));
    for (int k = 0; k < c.ports; ++k) { part[k] = e[k]; for (int p = 0; p < c.ports; ++p) part[k] -= control[(c.given + p) * rows + k] * i[p]; }
    for (int j = 0; j < c.inputs; ++j)
    {
        const int k = c.ports + j;
        part[k] = 0.0; for (int p = 0; p < c.given; ++p) part[k] += control[p * rows + k] * x[p];
        e[k] = part[k]; for (int p = 0; p < c.ports; ++p) e[k] += control[(c.given + p) * rows + k] * i[p];
    }
    fromNothing (c);
    announce (ci);
    std::copy_n (i, c.portRows + rows, c.at (c.beforeAt));
    std::fill_n (c.at (c.extraAt), c.portRows, 0.0); std::fill_n (c.at (c.earlierAt), c.portRows, 0.0);
    std::copy_n (i, c.ports, c.result());
    c.stale = c.resync = false;
    whole_.up = false;
}

void Network::supplyCurrents (double* amps) const noexcept { std::copy_n (drawn_.begin(), plan_->supplyNodes.size(), amps); }

double Network::plateCurrent (const char* ref, const std::vector<double>& volts) const noexcept
{
    for (const auto& first : plan_->devices)
    {
        const Device* now = chosen (first);
        if (std::strcmp (first.ref, ref) != 0 || now == nullptr) continue;
        const Device& d = *now;
        const double vk = volts[(size_t) d.nodes[2]], ug = volts[(size_t) d.nodes[1]] - vk, up = volts[(size_t) d.nodes[0]] - vk;
        if (d.kind == DeviceKind::triode) return d.parallel * d.tube->triode (ug, up).i;
        if (d.kind == DeviceKind::pentode) return d.parallel * d.tube->pentode (ug, up, volts[(size_t) d.nodes[3]] - vk).i;
    }
    return 0.0;
}

double Network::gridVoltage (const char* ref, const std::vector<double>& volts) const noexcept
{
    for (const auto& d : plan_->devices) if (std::strcmp (d.ref, ref) == 0 && chosen (d) != nullptr) return volts[(size_t) d.nodes[1]] - volts[(size_t) d.nodes[2]];
    return 0.0;
}

double Network::gridNow (const char* ref) const noexcept
{
    for (size_t i = 0; i < clusters_.size(); ++i)
    {
        const auto& c = clusters_[i];
        const double* const e = whole_.up && (int) i < used_ ? whole_.field.data() + whole_.e + whole_.stages[i].rowAt + whole_.stages[i].inputs + whole_.stages[i].loads : c.e();
        for (const auto& s : c.triodes)  if (s.on && std::strcmp (plan_->devices[(size_t) s.device].ref, ref) == 0) return e[s.port + 1];
        for (const auto& s : c.pentodes) if (s.on && std::strcmp (plan_->devices[(size_t) s.device].ref, ref) == 0) return e[s.port + 2];
    }
    return 0.0;
}

bool Network::finite() const noexcept
{
    for (double v : v_) if (! (std::abs (v) < 1.0e6)) return false;
    return true;
}
} // namespace mr::amp
