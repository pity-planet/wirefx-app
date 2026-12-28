// From the parts list to clusters and the shape of their equations. Runs once, in prepare().
#include "Network.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>

namespace mr::amp
{
double lawFraction (Law law, double position) noexcept
{
    const double x = std::clamp (position, 0.0, 1.0);
    const auto knee = [] (double t, double middle) { return t < 0.5 ? 2.0 * middle * t : middle + 2.0 * (1.0 - middle) * (t - 0.5); };
    switch (law)
    {
        case Law::audio5:    return (std::pow (361.0, x) - 1.0) / 360.0;
        case Law::audio10:   return (std::pow (81.0, x) - 1.0) / 80.0;
        case Law::audio15:   return knee (x, 0.15);
        case Law::audio20:   return knee (x, 0.20);
        case Law::audio30:   return knee (x, 0.30);
        case Law::reverse15: return 1.0 - knee (1.0 - x, 0.15);
        case Law::linear:    break;
    }
    return x;
}

namespace
{
bool startsWith (const char* s, const char* with) noexcept { return std::strncmp (s, with, std::strlen (with)) == 0; }

class Groups // union-find
{
public:
    explicit Groups (int n) : up_ ((size_t) n) { std::iota (up_.begin(), up_.end(), 0); }
    int of (int i) { while (up_[(size_t) i] != i) i = up_[(size_t) i] = up_[(size_t) up_[(size_t) i]]; return i; }
    void join (int a, int b) { up_[(size_t) of (a)] = of (b); }
private:
    std::vector<int> up_;
};

// Strongly connected parts of a directed graph, numbered so that every edge leads to
// the same or a higher number.
std::vector<int> stronglyConnected (int n, const std::vector<std::set<int>>& next, const std::vector<int>& level)
{
    std::vector<int> index ((size_t) n, -1), low ((size_t) n, 0), group ((size_t) n, -1), stack;
    std::vector<char> onStack ((size_t) n, 0);
    int counter = 0, groups = 0;
    std::function<void (int)> visit = [&] (int v)
    {
        index[(size_t) v] = low[(size_t) v] = counter++;
        stack.push_back (v); onStack[(size_t) v] = 1;
        for (int w : next[(size_t) v])
            if (index[(size_t) w] < 0) { visit (w); low[(size_t) v] = std::min (low[(size_t) v], low[(size_t) w]); }
            else if (onStack[(size_t) w]) low[(size_t) v] = std::min (low[(size_t) v], index[(size_t) w]);
        if (low[(size_t) v] != index[(size_t) v]) return;
        for (int w = -1; w != v;) { w = stack.back(); stack.pop_back(); onStack[(size_t) w] = 0; group[(size_t) w] = groups; }
        ++groups;
    };
    for (int v = 0; v < n; ++v) if (index[(size_t) v] < 0) visit (v);

    // Kahn's order, the group nearest to the input first.
    std::vector<std::set<int>> after ((size_t) groups);
    std::vector<int> waiting ((size_t) groups, 0), nearest ((size_t) groups, 1 << 20), number ((size_t) groups, -1);
    for (int v = 0; v < n; ++v)
    {
        auto& near = nearest[(size_t) group[(size_t) v]];
        near = std::min (near, level[(size_t) v]);
        for (int w : next[(size_t) v]) if (group[(size_t) v] != group[(size_t) w]) after[(size_t) group[(size_t) v]].insert (group[(size_t) w]);
    }
    for (const auto& a : after) for (int g : a) ++waiting[(size_t) g];
    for (int done = 0; done < groups; ++done)
    {
        int best = -1;
        for (int g = 0; g < groups; ++g)
            if (number[(size_t) g] < 0 && waiting[(size_t) g] == 0 && (best < 0 || nearest[(size_t) g] < nearest[(size_t) best])) best = g;
        number[(size_t) best] = done;
        for (int g : after[(size_t) best]) --waiting[(size_t) g];
    }
    for (auto& g : group) g = number[(size_t) g];
    return group;
}
} // namespace

void Network::buildPlan (const BlockData& data, double rate, const Options& options)
{
    auto plan = std::make_shared<Plan>();
    Plan& p = *plan;
    p.rate = rate;

    std::vector<int> watched;

    // --- parts, with the ones every tube and loudspeaker brings along
    std::vector<Part> parts (data.parts, data.parts + data.numParts);
    if (options.speakerOhm > 0.0)
    {
        const When speaker { (signed char) options.speakerParameter, 1u }, resistor { (signed char) options.speakerParameter, 2u };
        const double r = options.speakerOhm, w = 2.0 * 3.14159265358979 * 90.0, peak = 6.0 * r;
        for (auto& q : parts) if (std::strcmp (q.ref, "RL") == 0) q.when[0] = resistor;
        // Voice coil: resistance, then the inductance with the losses in the iron across it.
        for (auto q : { R ("SP.Re", "spk", "sp0", 0.8 * r), L ("SP.Le", "sp0", "sp1", 0.075e-3 * r, 0.0), R ("SP.Rl", "sp0", "sp1", 2.0 * r), R ("SP.Rm", "sp1", "0", peak), C ("SP.Cm", "sp1", "0", 5.0 / (w * peak)), L ("SP.Lm", "sp1", "0", peak / (w * 5.0), 0.0) })
        {
            q.when[0] = speaker;
            parts.push_back (q);
        }
    }

    // --- nodes: ground, input, everything with a given voltage, the rest
    std::map<std::string, int> index;
    const auto node = [&] (const char* name) -> int
    {
        const auto it = index.find (name);
        if (it != index.end()) return it->second;
        const int i = (int) p.names.size();
        index.emplace (name, i); p.names.push_back (name);
        return i;
    };
    node ("0"); node ("in");
    const auto isChain = [] (const Part& q) { return startsWith (q.ref, "PS.") && (q.kind == Kind::resistor || q.kind == Kind::inductor); };
    const auto addSupply = [&] (int n) { if (n > 0 && std::find (p.supplyNodes.begin(), p.supplyNodes.end(), n) == p.supplyNodes.end()) p.supplyNodes.push_back (n); };
    if (data.supply.node != nullptr) addSupply (node (data.supply.node));
    for (const auto& q : parts) if (isChain (q)) { addSupply (node (q.nodes[0])); addSupply (node (q.nodes[1])); }
    for (const auto& q : parts)
    {
        if (q.kind != Kind::supply) continue;
        const int n = node (q.nodes[0]);
        p.fixedNode.push_back (n); p.fixedVolts.push_back (q.extra[0] != 0.0 && ! options.asDrawn ? q.extra[0] : q.value); p.fixedWhen.push_back (q.when[0]); p.fixedSets.push_back (q.sets);
        if (q.when[1].param >= 0) throw std::runtime_error (std::string (data.id) + ": a supply with two conditions");
        // Further plate supplies come from the same transformer and follow the first.
        if (data.supply.node != nullptr && q.value > 100.0) addSupply (n);
        if (data.supply.node != nullptr && startsWith (q.ref, "SW.")) addSupply (n);           // a node that a tremolo moves, however low it lies
    }
    for (const auto& q : parts) if (q.kind == Kind::master) { p.masterFrom = -2; p.masterTo = node (q.nodes[1]); }
    p.numKnown = (int) p.names.size();
    for (const auto& q : parts) if (q.kind == Kind::master) p.masterFrom = node (q.nodes[0]);
    const auto known = [&] (int n) { return n < p.numKnown; };

    // --- parts by type
    for (const auto& q : parts)
    {
        int n[5]; int count = 0;
        for (; count < 5 && q.nodes[count] != nullptr; ++count) n[count] = node (q.nodes[count]);
        Linear l { q.ref, Reactive::none, false, false, q.inverse, q.sets, q.law, q.control, 0, 0, q.value, 0.0, { q.when[0], q.when[1], q.when[2] } };
        const auto addLinear = [&] (int a, int b) { l.a = a; l.b = b; if (a != b) (startsWith (q.ref, "PS.") ? p.chain : p.linear).push_back (l); };
        Device d { DeviceKind::triode, q.ref, { 0, 0, 0, 0, 0 }, q.value, { q.extra[0], q.extra[1], q.extra[2], q.extra[3] }, nullptr, { q.when[0], q.when[1], q.when[2] } };
        for (int i = 0; i < count; ++i) d.nodes[i] = n[i];
        const auto stray = [&] (double farads, int a, int b)
        {
            Linear s = l; s.reactive = Reactive::capacitor; s.value = farads * q.value; s.control = -1; s.sets = false; s.a = a; s.b = b;
            if (farads > 0.0 && a != b && ! (known (a) && known (b))) p.linear.push_back (s);
        };
        // The core: an inductance across the secondary. Its resistance only keeps the solution defined.
        const auto addCore = [&] (int secondary, const Part& t)
        {
            Linear s = l; s.ref = "OT.core"; s.reactive = Reactive::coil; s.control = -1; s.sets = false; s.a = secondary; s.b = 0;
            s.value = p.inductance = t.extra[0] / ((t.kind == Kind::transformer ? 4.0 : 1.0) * t.value * t.value); s.series = 1.0e-3;
            p.linear.push_back (s);
        };
        // Capacitance of half the primary and the losses that damp it. Sized to meet the leakage
        // inductance at 50 kHz: typical, not published. Without them the feedback of several
        // amplifiers would sing above the audio range, which the originals do not do.
        const auto addWinding = [&] (int plate, int centre, const Part& t)
        {
            if (options.asDrawn) return;
            const double w = 2.0 * 3.14159265358979 * 50.0e3, leakage = 0.5 * t.extra[1];
            const int inner = node ((p.names[(size_t) plate] + "*").c_str());
            Linear s = l; s.ref = "OT.stray"; s.reactive = Reactive::capacitor; s.control = -1; s.sets = false; s.a = inner; s.b = centre;
            s.value = 1.0 / (w * w * leakage);
            p.linear.push_back (s);
            s.ref = "OT.loss"; s.reactive = Reactive::none; s.a = plate; s.b = inner; s.value = w * leakage;
            p.linear.push_back (s);
        };
        switch (q.kind)
        {
            case Kind::resistor:  l.control = -1; addLinear (n[0], n[1]); break;
            case Kind::capacitor: l.control = -1; l.reactive = Reactive::capacitor; addLinear (n[0], n[1]); break;
            case Kind::inductor:  l.control = -1; l.reactive = Reactive::coil; l.series = q.extra[0]; addLinear (n[0], n[1]); break;
            case Kind::rheostat:  l.potLow = true; addLinear (n[0], n[1]); break;
            case Kind::pot:       l.potLow = true; addLinear (n[0], n[1]); l.potLow = false; l.potHigh = true; addLinear (n[1], n[2]); break;
            case Kind::supply:    break;
            case Kind::triode: case Kind::pentode:
                d.kind = q.kind == Kind::triode ? DeviceKind::triode : DeviceKind::pentode;
                d.tube = Tube::of (q.model);
                p.devices.push_back (d);
                stray (d.tube->constants().cgk, n[1], n[2]); stray (d.tube->constants().cgp, n[1], n[0]); stray (d.tube->constants().cpk, n[0], n[2]);
                break;
            case Kind::jfet:      d.kind = DeviceKind::jfet; p.devices.push_back (d); break;
            case Kind::diode:
            {
                // Two diodes back to back are one device that conducts both ways.
                d.kind = DeviceKind::diode; d.extra[2] = 0.0; d.extra[3] = 1.0;
                const auto same = [&d] (const Device& o)
                {
                    bool y = o.kind == DeviceKind::diode && o.nodes[0] == d.nodes[1] && o.nodes[1] == d.nodes[0] && o.extra[2] == 0.0;
                    for (int w = 0; w < 3; ++w) y = y && o.when[w].param == d.when[w].param && o.when[w].mask == d.when[w].mask;
                    return y;
                };
                const auto other = std::find_if (p.devices.begin(), p.devices.end(), same);
                if (other == p.devices.end()) p.devices.push_back (d); else { other->extra[2] = d.extra[0]; other->extra[3] = d.extra[1]; }
                break;
            }
            case Kind::clamp:     d.kind = DeviceKind::clamp; p.devices.push_back (d); break;
            case Kind::opamp:     d.kind = DeviceKind::opamp; p.devices.push_back (d); break;
            case Kind::gain:      d.kind = DeviceKind::gain; p.devices.push_back (d); break;
            case Kind::master:    d.kind = DeviceKind::master; p.devices.push_back (d); break;
            case Kind::transformer: d.kind = DeviceKind::transformer; p.devices.push_back (d); addCore (n[3], q); addWinding (n[0], n[1], q); addWinding (n[2], n[1], q); break;
            case Kind::transformerSingle: // plate, supply, secondary: the second half stays away
                d.kind = DeviceKind::transformer; d.nodes[2] = -1; d.nodes[3] = n[2]; d.nodes[4] = 0; p.devices.push_back (d); addCore (n[2], q); addWinding (n[0], n[1], q); break;
        }
    }

    for (const auto& name : options.watch) { const auto it = index.find (name); if (it != index.end() && ! known (it->second)) watched.push_back (it->second); }
    p.fluxLimit = options.fluxLimit;
    // A few picofarads to a supply act like as many to ground. Capacitances between the
    // same two nodes become one.
    for (size_t i = 0; i < p.linear.size(); ++i)
    {
        auto& l = p.linear[i];
        if (l.reactive != Reactive::capacitor) continue;
        if (l.value < 9.0e-9) for (int* n : { &l.a, &l.b }) if (*n > p.inputNode && known (*n) && *n != p.masterTo) *n = 0;
        for (size_t k = i + 1; k < p.linear.size();)
        {
            const auto& o = p.linear[k];
            const bool same = o.reactive == Reactive::capacitor && ((o.a == l.a && o.b == l.b) || (o.a == l.b && o.b == l.a) || (l.a == 0 && o.a == l.b && o.b > p.inputNode && known (o.b) && o.value < 9.0e-9) || (l.b == 0 && o.a == l.a && o.b > p.inputNode && known (o.b) && o.value < 9.0e-9));
            bool alike = same;
            for (int w = 0; w < 3; ++w) alike = alike && o.when[w].param == l.when[w].param && o.when[w].mask == l.when[w].mask;
            const bool named = std::any_of (parts.begin(), parts.end(), [&] (const Part& q) { return q.gridOf != nullptr && std::strcmp (q.ref, o.ref) == 0; });
            if (alike && ! named) { l.value += o.value; p.linear.erase (p.linear.begin() + (std::ptrdiff_t) k); } else ++k;
        }
    }

    // Capacitors and coils between the same nodes, and tubes in the same socket, of which
    // the switches never leave more than one, take one place in the equations.
    const auto apart = [] (const When (&a)[3], const When (&b)[3])
    {
        for (const auto& x : a) for (const auto& y : b) if (x.param >= 0 && x.param == y.param && (x.mask & y.mask) == 0) return true;
        return false;
    };
    const auto share = [&] (auto& list, auto& others, auto&& same)
    {
        for (size_t i = 0; i < list.size(); ++i) for (size_t k = i + 1; k < list.size();)
        {
            bool fits = same (list[i], list[k]) && apart (list[i].when, list[k].when);
            int last = -1;
            for (int n = list[i].next; n >= 0 && fits; n = others[(size_t) n].next) { fits = apart (others[(size_t) n].when, list[k].when); last = n; }
            if (! fits) { ++k; continue; }
            others.push_back (list[k]);
            (last < 0 ? list[i].next : others[(size_t) last].next) = (int) others.size() - 1;
            list.erase (list.begin() + (std::ptrdiff_t) k);
        }
    };
    share (p.linear, p.otherLinear, [] (const Linear& x, const Linear& y) { return x.reactive != Reactive::none && x.reactive == y.reactive && x.a == y.a && x.b == y.b; });
    share (p.devices, p.otherDevices, [] (const Device& x, const Device& y)
    {
        return x.kind == y.kind && (x.kind == DeviceKind::triode || x.kind == DeviceKind::pentode) && std::equal (x.nodes, x.nodes + 5, y.nodes);
    });

    divide (p, options);
    arrange (p, watched);

    // --- grid current through the coupling capacitors of the output stage
    for (const auto& q : parts)
    {
        if (q.gridOf == nullptr) continue;
        int part = -1, device = -1;
        for (size_t i = 0; i < p.linear.size(); ++i) if (std::strcmp (p.linear[i].ref, q.ref) == 0 && p.linear[i].reactive == Reactive::capacitor) part = (int) i;
        for (size_t i = 0; i < p.devices.size(); ++i) if (std::strcmp (p.devices[i].ref, q.gridOf) == 0 && device < 0) device = (int) i;
        if (part < 0 || device < 0) throw std::runtime_error (std::string (data.id) + ": " + q.ref + " charges nothing");
        for (auto& c : p.clusters)
            for (size_t s = 0; s < c.states.size(); ++s)
            {
                // Fed into the node of the part's own memory, or into the nodes at both of its ends.
                double sign = q.gridAtFirst ? -1.0 : 1.0;
                const auto& info = c.states[s]; const auto& l = p.linear[(size_t) part];
                const bool shared = std::find (c.shared.begin(), c.shared.end(), part) != c.shared.end();
                if (info.kind == State::node && shared && (info.index == l.a || info.index == l.b)) sign *= info.index == l.a ? 1.0 : -1.0;
                else if (info.kind != State::part || info.index != part) continue;
                for (size_t i = 0; i < p.devices.size(); ++i) // every type that may sit in this socket
                {
                    if (std::strcmp (p.devices[i].ref, q.gridOf) != 0) continue;
                    const auto& home = p.clusters[(size_t) p.devices[i].cluster];
                    for (size_t k = 0; k < home.triodes.size(); ++k) if (home.triodes[k] == (int) i) c.charges.push_back ({ (int) s, (int) i, (int) (2 * k + 1), sign });
                    for (size_t k = 0; k < home.pentodes.size(); ++k) if (home.pentodes[k] == (int) i) c.charges.push_back ({ (int) s, (int) i, (int) (2 * home.triodes.size() + 3 * k + 2), sign });
                }
            }
    }
    plan_ = plan;
}

void Network::divide (Plan& p, const Options& options) const
{
    const int total = (int) p.names.size();
    const auto known = [&] (int n) { return n < p.numKnown; };

    // What touches a node besides linear parts?
    std::vector<char> isDevice ((size_t) total, 0), isGrid ((size_t) total, 0);
    for (const auto& d : p.devices)
    {
        const auto mark = [&] (std::vector<char>& m, int slot) { if (d.nodes[slot] >= 0) m[(size_t) d.nodes[slot]] = 1; };
        switch (d.kind)
        {
            case DeviceKind::triode:      mark (isDevice, 0); mark (isGrid, 1); mark (isDevice, 2); break;
            case DeviceKind::pentode:     mark (isDevice, 0); mark (isGrid, 1); mark (isDevice, 2); mark (isDevice, 3); break;
            case DeviceKind::jfet:        case DeviceKind::opamp: mark (isDevice, 0); mark (isDevice, 1); mark (isDevice, 2); break;
            case DeviceKind::diode:       case DeviceKind::clamp: case DeviceKind::gain: mark (isDevice, 0); mark (isDevice, 1); break;
            case DeviceKind::transformer: mark (isDevice, 0); if (d.nodes[2] >= 0) mark (isDevice, 2); mark (isDevice, 3); break;
            case DeviceKind::master:      break;
        }
    }
    std::vector<char> split ((size_t) total, 0);
    for (int n = p.numKnown; n < total; ++n) split[(size_t) n] = isGrid[(size_t) n] && ! isDevice[(size_t) n] && ! options.undivided;

    // Groups of nodes tied together by linear parts, cut open at the grids.
    Groups tied (total);
    for (const auto& l : p.linear) if (! known (l.a) && ! known (l.b) && ! split[(size_t) l.a] && ! split[(size_t) l.b]) tied.join (l.a, l.b);
    std::vector<int> group ((size_t) total, -1);
    int groups = 0;
    {
        std::map<int, int> number;
        for (int n = p.numKnown; n < total; ++n)
        {
            if (split[(size_t) n]) continue;
            const auto [it, fresh] = number.emplace (options.undivided ? 0 : tied.of (n), groups);
            if (fresh) ++groups;
            group[(size_t) n] = it->second;
        }
    }

    // Walk from the input along the signal. A grid belongs to the group that reaches it
    // first, but not to the one its own tube works into, unless there is no other.
    const auto members = [&] (const Device& d) // nodes whose currents this device sets
    {
        std::vector<int> m;
        const auto take = [&] (int slot) { if (d.nodes[slot] >= 0 && ! known (d.nodes[slot])) m.push_back (d.nodes[slot]); };
        switch (d.kind)
        {
            case DeviceKind::triode:      take (0); take (2); break;
            case DeviceKind::pentode:     take (0); take (2); take (3); break;
            case DeviceKind::jfet:        take (0); take (1); take (2); break;
            case DeviceKind::diode:       case DeviceKind::clamp: take (0); take (1); break;
            case DeviceKind::opamp:       take (2); break;
            case DeviceKind::gain:        take (1); break;
            case DeviceKind::transformer: take (0); take (2); take (3); break;
            case DeviceKind::master:      break;
        }
        return m;
    };
    const auto listeners = [] (const Device& d) -> std::vector<int> // nodes it only listens to
    {
        switch (d.kind)
        {
            case DeviceKind::triode: case DeviceKind::pentode: return { d.nodes[1] };
            case DeviceKind::opamp: return { d.nodes[0], d.nodes[1] };
            case DeviceKind::gain:  return { d.nodes[0] };
            default: return {};
        }
    };
    std::vector<int> level;
    std::vector<int> queue;
    const auto levelOf = [&] (int g) -> int& { if ((int) level.size() <= g) level.resize ((size_t) g + 1, -1); return level[(size_t) g]; };
    const auto visit = [&] (int g, int at) { if (levelOf (g) < 0) { levelOf (g) = at; queue.push_back (g); } };
    const auto worksInto = [&] (int grid, int g) // does a tube with this grid drive group g?
    {
        for (const auto& d : p.devices)
            if ((d.kind == DeviceKind::triode || d.kind == DeviceKind::pentode) && d.nodes[1] == grid)
                for (int m : members (d)) if (group[(size_t) m] == g) return true;
        return false;
    };
    // Everything a part or device hangs on `n` leads to.
    const auto spread = [&] (int n, int at)
    {
        for (const auto& l : p.linear)
        {
            if (l.a != n && l.b != n) continue;
            const int other = l.a == n ? l.b : l.a;
            if (known (other)) continue;
            if (group[(size_t) other] < 0) { if (known (n)) group[(size_t) other] = groups++; else continue; }
            visit (group[(size_t) other], at);
        }
        for (const auto& d : p.devices)
        {
            const auto heard = listeners (d);
            if (std::find (heard.begin(), heard.end(), n) != heard.end())
                for (int m : members (d)) visit (group[(size_t) m], at);
        }
    };
    const auto drain = [&]
    {
        for (size_t i = 0; i < queue.size(); ++i)
        {
            const int g = queue[i], at = levelOf (g);
            for (bool more = true; more;) // take the grids next to this group, also through a stopper
            {
                more = false;
                for (const auto& l : p.linear)
                {
                    if (known (l.a) || known (l.b)) continue;
                    for (const auto [from, to] : { std::pair (l.a, l.b), std::pair (l.b, l.a) })
                        if (group[(size_t) from] == g && group[(size_t) to] < 0 && ! worksInto (to, g)) { group[(size_t) to] = g; more = true; }
                }
            }
            for (int n = p.numKnown; n < total; ++n) if (group[(size_t) n] == g) spread (n, at + 1);
            if (p.masterFrom >= 0 && group[(size_t) p.masterFrom] == g) spread (p.masterTo, at + 1);
            for (const auto& d : p.devices)
            {
                const auto m = members (d);
                if (std::any_of (m.begin(), m.end(), [&] (int n) { return group[(size_t) n] == g; })) for (int n : m) visit (group[(size_t) n], at + 1);
            }
        }
        queue.clear();
    };
    spread (p.inputNode, 0);
    drain();
    for (bool more = true; more;) // grids that hang on nothing but their own stage
    {
        more = false;
        for (int n = p.numKnown; n < total && ! more; ++n)
        {
            if (group[(size_t) n] >= 0) continue;
            int best = -1;
            for (const auto& l : p.linear)
            {
                const int other = l.a == n ? l.b : (l.b == n ? l.a : 0);
                if (known (other) || group[(size_t) other] < 0 || levelOf (group[(size_t) other]) < 0) continue;
                if (best < 0 || levelOf (group[(size_t) other]) < levelOf (best)) best = group[(size_t) other];
            }
            if (best < 0) continue;
            group[(size_t) n] = best; more = true;
            spread (n, levelOf (best) + 1);
            drain();
        }
    }
    for (int n = p.numKnown; n < total; ++n) // what the input does not reach
    {
        if (group[(size_t) n] < 0) group[(size_t) n] = groups++;
        if (levelOf (group[(size_t) n]) < 0) { visit (group[(size_t) n], 1000 + n); drain(); }
    }

    // Who depends on whom? What depends on itself becomes one cluster.
    std::vector<std::set<int>> next;
    const auto edge = [&] (int from, int to) { if (! known (from) && ! known (to)) next[(size_t) group[(size_t) from]].insert (group[(size_t) to]); };
    const auto reach = [&] (std::vector<int> from) // groups that can be reached, the first ones included
    {
        std::vector<char> seen ((size_t) groups, 0);
        for (int g : from) seen[(size_t) g] = 1;
        for (size_t i = 0; i < from.size(); ++i) for (int g : next[(size_t) from[i]]) if (! seen[(size_t) g]) { seen[(size_t) g] = 1; from.push_back (g); }
        return seen;
    };
    const auto behind = [&] (int grid) // everything that the tubes with this grid drive
    {
        std::vector<int> from;
        for (const auto& d : p.devices)
            if ((d.kind == DeviceKind::triode || d.kind == DeviceKind::pentode) && d.nodes[1] == grid) for (int m : members (d)) from.push_back (group[(size_t) m]);
        return reach (from);
    };
    for (bool again = true; again;)
    {
        again = false;
        next.assign ((size_t) groups, {});
        for (const auto& d : p.devices)
        {
            const auto m = members (d);
            for (int x : m) for (int y : m) edge (x, y);
            for (int h : listeners (d)) for (int x : m) edge (h == p.masterTo && p.masterFrom >= 0 ? p.masterFrom : h, x);
        }
        for (const auto& l : p.linear)
            for (const auto [x, y] : { std::pair (l.a, l.b), std::pair (l.b, l.a) }) if (x == p.masterTo && p.masterFrom >= 0 && ! known (y)) edge (p.masterFrom, y);

        // Where two stages drive one grid, the later one of them solves it.
        for (int grid = p.numKnown; grid < total && ! again; ++grid)
        {
            if (! split[(size_t) grid]) continue;
            const auto after = behind (grid), mine = reach ({ group[(size_t) grid] });
            for (const auto& l : p.linear)
            {
                const int other = l.a == grid ? l.b : (l.b == grid ? l.a : 0);
                if (known (other) || again) continue;
                const int g = group[(size_t) other];
                if (g == group[(size_t) grid] || after[(size_t) g] || ! mine[(size_t) g] || reach ({ g })[(size_t) group[(size_t) grid]]) continue;
                group[(size_t) grid] = g; again = true;
            }
        }
    }
    // Parts between a grid and another group: either that group helps to drive the grid, or
    // it lies behind it. Around a single tube that is no more than a load, which the
    // prediction covers; around several it is feedback and makes them one cluster.
    {
        std::vector<std::pair<int, int>> extra;
        for (const auto& l : p.linear)
            for (const auto [grid, other] : { std::pair (l.a, l.b), std::pair (l.b, l.a) })
            {
                if (known (grid) || known (other) || ! split[(size_t) grid] || group[(size_t) grid] == group[(size_t) other]) continue;
                if (! behind (grid)[(size_t) group[(size_t) other]] || ! worksInto (grid, group[(size_t) other])) extra.push_back ({ other, grid });
            }
        for (const auto& [from, to] : extra) edge (from, to);
    }
    // A grid with nothing but given voltages before it needs no cluster of its own.
    for (int g = 0; g < groups; ++g)
    {
        int grid = -1, count = 0;
        for (int n = p.numKnown; n < total; ++n) if (group[(size_t) n] == g) { grid = n; ++count; }
        if (count == 1 && split[(size_t) grid] && next[(size_t) g].size() == 1) { const int only = *next[(size_t) g].begin(); next[(size_t) only].insert (g); }
    }
    const auto cluster = stronglyConnected (groups, next, level);
    const int count = groups == 0 ? 0 : 1 + *std::max_element (cluster.begin(), cluster.end());
    p.clusters.assign ((size_t) count, {});
    const auto clusterOf = [&] (int n) { return cluster[(size_t) group[(size_t) n]]; };

    // --- parts and devices
    for (size_t i = 0; i < p.linear.size(); ++i)
    {
        const auto& l = p.linear[i];
        const int a = known (l.a) ? -1 : clusterOf (l.a), b = known (l.b) ? -1 : clusterOf (l.b);
        if (std::max (a, b) >= 0) p.clusters[(size_t) std::max (a, b)].parts.push_back ((int) i);
    }
    for (size_t i = 0; i < p.devices.size(); ++i)
    {
        auto& d = p.devices[i];
        const auto m = members (d);
        if (m.empty()) continue;
        d.cluster = clusterOf (m.front());
        auto& c = p.clusters[(size_t) d.cluster];
        if (d.kind == DeviceKind::triode) c.triodes.push_back ((int) i);
        else if (d.kind == DeviceKind::pentode) c.pentodes.push_back ((int) i);
        else if (d.kind == DeviceKind::transformer) { if (c.transformer >= 0) throw std::runtime_error ("two output transformers in one loop"); c.transformer = (int) i; }
        else (d.kind == DeviceKind::gain ? c.gains : c.others).push_back ((int) i);
    }

    for (int n = p.numKnown; n < total; ++n) p.clusters[(size_t) clusterOf (n)].nodes.push_back (n);

    for (int ci = 0; ci < count; ++ci)
    {
        auto& c = p.clusters[(size_t) ci];
        const auto need = [&] (int n)
        {
            const bool scaled = n == p.masterTo && p.masterFrom >= 0;
            const int source = scaled ? p.masterFrom : n;
            if (known (source)) return;
            const int owner = clusterOf (source);
            if (owner == ci) return;
            if (owner > ci) throw std::runtime_error ("signal order: " + p.names[(size_t) n]);
            for (const auto& in : c.inputs) if (in.node == n) return;
            c.inputs.push_back ({ n, source, owner, -1, scaled, {} });
        };
        for (int i : c.parts) { need (p.linear[(size_t) i].a); need (p.linear[(size_t) i].b); }
        for (const auto* list : { &c.triodes, &c.pentodes, &c.others, &c.gains }) for (int i : *list) for (int n : p.devices[(size_t) i].nodes) if (n > 0) need (n);
    }
    for (auto& c : p.clusters) c.ownInputs = (int) c.inputs.size();
    // Eliminating a cluster with inputs from two others ties those two together.
    for (int ci = count - 1; ci >= 0; --ci)
    {
        const auto inputs = p.clusters[(size_t) ci].inputs;
        for (const auto& a : inputs) for (const auto& b : inputs)
        {
            if (a.owner >= b.owner) continue;
            auto& later = p.clusters[(size_t) b.owner].inputs;
            if (std::none_of (later.begin(), later.end(), [&] (const Input& i) { return i.node == a.node; })) later.push_back (a);
        }
    }
    for (int ci = 0; ci < count; ++ci) if (p.clusters[(size_t) ci].inputs.size() > 7) throw std::runtime_error ("too many inputs in one cluster");
    for (int ci = 0; ci < count; ++ci)
    {
        auto& c = p.clusters[(size_t) ci];
        for (size_t j = 0; j < c.inputs.size(); ++j)
        {
            auto& owner = p.clusters[(size_t) c.inputs[j].owner];
            c.inputs[j].load = (int) owner.loads.size();
            owner.loads.push_back ({ ci, (int) j, c.inputs[j].source, -1, {}, {} });
        }
    }
}

// Finds groups of capacitors with loops and gives them the memory of their nodes. All
// integration steps weigh the old and the new sample alike, so the sums at the nodes go on
// by themselves; only capacitors that a switch or the added master control touches keep their own.
void Network::shareMemory (const Plan& p, ClusterPlan& c) const
{
    // Nodes whose sum of currents somebody asks for. The rest is as good as ground.
    const auto counts = [&] (int n)
    {
        for (int d : c.others) if (p.devices[(size_t) d].kind == DeviceKind::opamp && p.devices[(size_t) d].nodes[2] == n) return false;
        for (int d : c.gains) if (p.devices[(size_t) d].nodes[1] == n) return false;
        if (n >= p.numKnown) return true;
        for (const auto& in : c.inputs) if (in.node == n) return true;
        for (int s : c.supplies) if (p.supplyNodes[(size_t) s] == n) return true;
        return false;
    };
    const auto suits = [&] (const StateInfo& s)
    {
        if (s.kind != State::part) return false;
        const auto& l = p.linear[(size_t) s.index];
        return l.reactive == Reactive::capacitor && l.next < 0 && std::all_of (std::begin (l.when), std::end (l.when), [] (const When& w) { return w.param < 0; })
            && (p.masterFrom < 0 || (l.a != p.masterTo && l.b != p.masterTo));
    };
    Groups tied ((int) p.names.size());
    const auto end = [&] (int n) { return counts (n) ? n : 0; };
    for (const auto& s : c.states) if (suits (s)) { const auto& l = p.linear[(size_t) s.index]; tied.join (end (l.a), end (l.b)); }
    std::map<int, std::vector<int>> parts; std::map<int, std::set<int>> nodes;
    for (const auto& s : c.states)
    {
        if (! suits (s)) continue;
        const auto& l = p.linear[(size_t) s.index];
        const int group = tied.of (end (l.a));
        parts[group].push_back (s.index);
        for (int n : { end (l.a), end (l.b) }) nodes[group].insert (n);
    }
    std::vector<StateInfo> fewer;
    for (const auto& [group, list] : parts)
    {
        const auto& all = nodes[group];
        if (all.size() - 1 >= list.size()) continue;          // no loop: nothing to gain
        c.shared.insert (c.shared.end(), list.begin(), list.end());
        // One node of the group goes without: ground, or else the last one, which gets what the others give.
        const int without = *all.begin() == 0 ? 0 : *all.rbegin();
        for (int n : all) if (n != without) fewer.push_back ({ State::node, n });
        if (without != 0) for (int n : all) if (n != without) c.implied.push_back ({ without, n });
    }
    for (const auto& s : c.states) if (s.kind != State::part || std::find (c.shared.begin(), c.shared.end(), s.index) == c.shared.end()) fewer.push_back (s);
    c.states = fewer;
    for (auto& i : c.implied) for (size_t s = 0; s < c.states.size(); ++s) if (c.states[s].kind == State::node && c.states[s].index == i.state) { i.state = (int) s; break; }
}

// Which columns and rows the equations of each cluster have.
void Network::arrange (Plan& p, const std::vector<int>& watched) const
{
    const auto known = [&] (int n) { return n < p.numKnown; };
    for (size_t ci = 0; ci < p.clusters.size(); ++ci)
    {
        auto& c = p.clusters[ci];
        const auto isInput = [&] (int n) { return std::any_of (c.inputs.begin(), c.inputs.end(), [&] (const Input& i) { return i.node == n; }); };
        const auto addKnown = [&] (int n)
        {
            if (n <= 0 || ! known (n) || isInput (n)) return;
            if (n == p.masterTo && p.masterFrom >= 0) return;
            if (std::none_of (c.knowns.begin(), c.knowns.end(), [&] (const KnownInfo& k) { return k.node == n; })) c.knowns.push_back ({ Column::supply, n });
            const auto it = std::find (p.supplyNodes.begin(), p.supplyNodes.end(), n);
            const int s = (int) (it - p.supplyNodes.begin());
            if (it != p.supplyNodes.end() && std::find (c.supplies.begin(), c.supplies.end(), s) == c.supplies.end()) c.supplies.push_back (s);
        };
        for (int i : c.parts)
        {
            const auto& l = p.linear[(size_t) i];
            addKnown (l.a); addKnown (l.b);
            if (l.reactive != Reactive::none) c.states.push_back ({ State::part, i });
            if (p.masterFrom >= 0 && (l.a == p.masterTo || l.b == p.masterTo) && ! isInput (p.masterTo)) c.scaledPart = i;
        }
        for (const auto* list : { &c.triodes, &c.pentodes, &c.others, &c.gains }) for (int i : *list) for (int n : p.devices[(size_t) i].nodes)
        {
            addKnown (n);
            if (p.masterFrom >= 0 && n == p.masterTo && ! isInput (n)) throw std::runtime_error ("master control: a grid behind it inside a loop");
        }

        for (int i : c.triodes)
        {
            const auto* n = p.devices[(size_t) i].nodes;
            c.ports.push_back ({ n[0], n[2], n[0], n[2] }); c.ports.push_back ({ n[1], n[2], n[1], n[2] });
            c.tolerance.insert (c.tolerance.end(), { 5.0e-3, 3.0e-4 });
        }
        for (int i : c.pentodes)
        {
            const auto* n = p.devices[(size_t) i].nodes;
            c.ports.push_back ({ n[0], n[2], n[0], n[2] }); c.ports.push_back ({ n[3], n[2], n[3], n[2] }); c.ports.push_back ({ n[1], n[2], n[1], n[2] });
            c.tolerance.insert (c.tolerance.end(), { 2.0e-2, 5.0e-3, 5.0e-4 });
        }
        for (int i : c.others)
        {
            const auto& d = p.devices[(size_t) i];
            if (d.kind == DeviceKind::opamp) { c.ports.push_back ({ d.nodes[2], 0, -1, -1 }); c.states.push_back ({ State::output, i }); c.tolerance.push_back (1.0e-4); }
            else if (d.kind == DeviceKind::jfet)
            {
                c.ports.push_back ({ d.nodes[0], d.nodes[2], d.nodes[0], d.nodes[2] }); c.ports.push_back ({ d.nodes[1], d.nodes[2], 0, 0 });
                c.tolerance.insert (c.tolerance.end(), { 1.0e-3, 1.0e-4 });
            }
            else { c.ports.push_back ({ d.nodes[0], d.nodes[1], d.nodes[0], d.nodes[1] }); c.tolerance.push_back (1.0e-4); }
        }
        shareMemory (p, c);
        for (auto& in : c.inputs) for (size_t k = 0; k < 2 * c.triodes.size() + 3 * c.pentodes.size(); ++k) if (c.ports[k].plus == in.node) in.grids.push_back ((int) k);
        // One port for each node with loads, however many clusters hang on it.
        const int firstLoad = c.numPorts();
        for (auto& l : c.loads)
        {
            for (int k = firstLoad; k < c.numPorts() && l.port < 0; ++k) if (c.ports[(size_t) k].plus == l.node) l.port = k;
            if (l.port >= 0) continue;
            l.port = c.numPorts(); c.ports.push_back ({ l.node, 0, l.node, 0 }); c.tolerance.push_back (3.0e-4);
        }
        c.loadPorts = c.numPorts() - firstLoad;

        if (c.transformer >= 0)
        {
            const auto& d = p.devices[(size_t) c.transformer];
            c.states.push_back ({ State::windingOne, c.transformer });
            if (d.nodes[2] >= 0) c.states.push_back ({ State::windingTwo, c.transformer });
            addKnown (d.nodes[1]);
            if (p.fluxLimit > 0.0) { c.knowns.push_back ({ Column::saturation, 0 }); c.probes.push_back (d.nodes[3]); }
        }
        if (c.scaledPart >= 0) c.knowns.push_back ({ Column::one, 0 });
        for (int n : watched) if (std::find (c.nodes.begin(), c.nodes.end(), n) != c.nodes.end() && std::find (c.probes.begin(), c.probes.end(), n) == c.probes.end()) c.probes.push_back (n);

        if (c.loads.size() > 8) throw std::runtime_error ("too many loads on one cluster");
        for (auto& load : c.loads)
        {
            const auto& d = p.clusters[(size_t) load.cluster];
            for (size_t k = 0; k < d.inputs.size(); ++k)
            {
                const auto& other = d.inputs[k];
                int where = -1;
                if (other.owner == (int) ci) where = other.load;
                else if (other.owner < (int) ci) for (size_t j = 0; j < c.inputs.size(); ++j) if (c.inputs[j].node == other.node) where = -2 - (int) j;
                load.others.push_back (where);
            }
            for (int where : load.others) c.passesBack = c.passesBack || where <= -2;
        }
        c.plainLoads = c.loadPorts == (int) c.loads.size() && std::all_of (c.loads.begin(), c.loads.end(), [&] (const Load& l) { return p.clusters[(size_t) l.cluster].inputs.size() == 1; });
        for (size_t j = 0; j < c.inputs.size(); ++j) for (size_t k = 0; k < c.inputs.size(); ++k) if (c.inputs[k].owner > c.inputs[j].owner) { c.later.push_back ((int) j); c.later.push_back ((int) k); }
        for (auto& t : c.tolerance) t = 1.0 / t;
        if (c.numPorts() > 64) throw std::runtime_error ("too many currents in one cluster");
        p.maxNodes = std::max (p.maxNodes, (int) c.nodes.size());
        p.maxColumns = std::max (p.maxColumns, (int) (c.states.size() + c.knowns.size() + c.inputs.size() + c.ports.size()));
    }
    for (auto& c : p.clusters) for (auto& load : c.loads) load.grids = p.clusters[(size_t) load.cluster].inputs[(size_t) load.input].grids;
}

std::string Network::describe() const
{
    std::string s;
    char line[256];
    for (size_t i = 0; i < plan_->clusters.size(); ++i)
    {
        const auto& c = plan_->clusters[i];
        std::snprintf (line, sizeof line, "  %2d: %2d nodes, %2d currents, %2d states, %d supplies, %d inputs:", (int) i, (int) c.nodes.size(), c.numPorts(), (int) c.states.size(), (int) c.knowns.size(), (int) c.inputs.size());
        s += line;
        for (const auto* list : { &c.triodes, &c.pentodes, &c.others }) for (int d : *list) s += std::string (" ") + plan_->devices[(size_t) d].ref;
        s += "  ->";
        for (const auto& l : c.loads) s += " " + plan_->names[(size_t) l.node];
        s += "\n";
    }
    return s;
}
} // namespace mr::amp
