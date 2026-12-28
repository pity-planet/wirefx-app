// The clusters solved one after the other, for the few steps in which all together find no
// solution. Slow and sure. Every step runs through them twice:
//
//   predict   from the loudspeaker to the input. Each cluster is solved once with its tubes
//             replaced by their tangents. The result says how the cluster answers to its
//             grids and which current it draws from them, and that current is the load the
//             cluster before it works against.
//   correct   from the input to the loudspeaker. The voltages of the grids are known now, and
//             each cluster repeats Newton steps with its real tube curves until nothing moves
//             any more.
//
// Parts that cross a border between two clusters are exact to first order here; what is left
// is made up for in the next step.
#include "NetworkNumbers.h"

#include <stdexcept>

namespace mr::amp
{
namespace
{
using simd::Four; using simd::Run;

constexpr double kMaxCarry = 1.0e-3;                         // amperes
constexpr int kMaxRounds = 30;

// Memory and supply currents of a cluster, by number of vectors.
template <int Vectors>
void productOf (double* y, const double* matrix, const double* x, int columns, const double* second, const double* z, int more) noexcept
{
    const Run runs[] { { matrix, x, columns }, { second, z, more } };
    simd::product<Vectors, simd::setsFor (Vectors), false> (y, nullptr, runs, Vectors * simd::kWidth);
}
} // namespace

struct Network::Numbers
{
    int triodes, pentodes, loads, inputs, devicePorts, ports, portRows, controlRows, slopeCount;
    explicit Numbers (const Cluster& c) noexcept
        : triodes ((int) c.triodes.size()), pentodes ((int) c.pentodes.size()), loads (c.loadPorts), inputs (c.inputs), devicePorts (c.ports - c.loadPorts),
          ports (c.ports), portRows (c.portRows), controlRows (c.controlRows), slopeCount (c.slopeCount) {}
};

struct Network::Singly
{
    // y = start + matrix x, or without `Onto` the product alone.
    template <bool Onto>
    static void product (double* y, const double* start, const double* matrix, const double* x, int columns, int rows) noexcept { simd::productAny<Onto> (y, start, { matrix, x, columns }, rows, rows); }

    // Looks at the tubes at the controls `e`: what the currents `i` lack goes to `rest`, the
    // same more than `guess` to `total`, the slopes to `now`. `same`: all slopes are still
    // within their band. The result tells whether a diode took a smaller step than the one
    // that was asked for.
    static bool look (Cluster& c, const Numbers& s, const double* e, const double* i, const double* guess, double* rest, double* total, double* now, bool& same) noexcept
    {
        const bool held = lookAtDevices (c, e, false, rest, now);
        for (int k = s.slopeCount - simd::padded (s.loads); k < s.slopeCount; ++k) now[k] = 0.0;
        addLoads (c, s, e, rest, now);
        for (int k = 0; k < s.ports; ++k) { rest[k] -= i[k]; total[k] = guess[k] + rest[k]; }
        const double* const used = c.memory.data() + c.slopesAt; const double* const band = c.memory.data() + c.bandAt;
        same = true;
        for (int k = 0; k < s.slopeCount; k += 4) same = simd::allBelow (simd::magnitude (minus (Four::load (now + k), Four::load (used + k))), Four::load (band + k)) && same;
        return held;
    }
    static void addLoads (const Cluster& c, const Numbers& s, const double* e, double* i, double* slopes) noexcept
    {
        double* const g = slopes + s.slopeCount - simd::padded (s.loads);
        for (int l = 0; l < s.loads; ++l) i[s.devicePorts + l] = 0.0;
        for (const LoadSlot& d : c.loads) { double x; i[d.port] += d.current (e, x); g[d.port - s.devicePorts] += x; }
    }

    // y += slopes times a change of the controls.
    static void alongTangents (const Cluster& c, const Numbers& s, double* y, const double* g, const double* change) noexcept
    {
        int k = 0;
        for (int t = 0; t < s.triodes; ++t, k += 2, g += 4) { y[k] += g[0] * change[k] + g[1] * change[k + 1]; y[k + 1] += g[2] * change[k + 1]; }
        for (int t = 0; t < s.pentodes; ++t, k += 3, g += 8)
        {
            y[k] += g[0] * change[k] + g[1] * change[k + 1] + g[2] * change[k + 2]; y[k + 1] += g[4] * change[k] + g[5] * change[k + 1] + g[6] * change[k + 2];
            y[k + 2] += g[3] * change[k + 2];
        }
        for (int width : c.widths) { y[k] += g[0] * change[k]; if (width == 2) y[k] += g[1] * change[k + 1]; k += width; g += 4; }
        for (int l = 0; l < s.loads; ++l, ++k) y[k] += g[l] * change[k];
    }

    static void workIn (const Numbers& s, double* inverse, int row, int control, const double* change, int count) noexcept
    {
        const int both = s.portRows + s.controlRows, rows[] { s.portRows + control, s.portRows + control + 1, s.portRows + control + 2, s.portRows + control + 3 };
        renew (inverse, both, s.ports + s.inputs, row, rows, change, count);
    }

    // Works in the slopes of `now` that have left their band, or with `every` all that differ.
    // With `change`, the way the controls went in this step, `extra` and `earlier` follow.
    static int renewAll (Cluster& c, const Numbers& s, const double* now, bool every, const double* change) noexcept
    {
        double* const m = c.memory.data();
        double* const w = m + c.inverseAt; double* used = m + c.slopesAt; const double* floor = m + c.floorAt; double* band = m + c.bandAt;
        double* const extra = m + c.extraAt; double* const earlier = m + c.earlierAt;
        int count = 0, at = 0;
        const auto take = [&] (int row, int control, int from, int width)
        {
            const double* const n = now + at + from; double* const u = used + at + from; double* const b = band + at + from; const double* const f = floor + at + from;
            bool left = false;
            for (int k = 0; k < width; ++k) left = left || (every ? n[k] != u[k] : ! (std::abs (n[k] - u[k]) < b[k]));
            if (! left) return;
            double moved[4], less = 0.0;
            for (int k = 0; k < width; ++k) { moved[k] = n[k] - u[k]; u[k] = n[k]; b[k] = kBand * (std::abs (n[k]) + f[k]); if (change != nullptr) less += moved[k] * change[control + k]; }
            if (change != nullptr) { extra[row] -= less; earlier[row] -= less; }
            workIn (s, w, row, control, moved, width);
            ++count;
        };
        int k = 0;
        for (int t = 0; t < s.triodes; ++t, k += 2, at += 4) { take (k, k, 0, 2); take (k + 1, k + 1, 2, 1); }
        for (int t = 0; t < s.pentodes; ++t, k += 3, at += 8) { take (k, k, 0, 3); take (k + 1, k, 4, 3); take (k + 2, k + 2, 3, 1); }
        for (int width : c.widths) { take (k, k, 0, width); k += width; at += 4; }
        change = nullptr;                                     // what loads lack is counted from another place, see predict()
        for (int l = 0; l < s.loads; ++l, ++k) take (k, k, l, 1);
        c.renewals += count;
        if (c.renewals > kMaxRenewals) c.stale = true;
        return count;
    }

    // The inverse for the tangents in use, beginning with tubes that let nothing through.
    static void fromNothing (Cluster& c) noexcept
    {
        const Numbers s (c);
        double* const m = c.memory.data(); double* w = m + c.inverseAt; const int both = s.portRows + s.controlRows;
        const double* const inputs = m + c.controlAt + c.knowns * s.controlRows; const double* const currents = m + c.controlAt + c.given * s.controlRows;
        std::fill_n (w, (s.ports + s.inputs + 1) * both, 0.0);
        for (int k = 0; k < s.ports; ++k, w += both) { w[k] = 1.0; std::copy_n (currents + k * s.controlRows, s.controlRows, w + s.portRows); }
        for (int j = 0; j < s.inputs; ++j, w += both) std::copy_n (inputs + j * s.controlRows, s.controlRows, w + s.portRows);
        double now[kMaxSlopes];
        std::copy_n (m + c.slopesAt, s.slopeCount, now);
        std::fill_n (m + c.slopesAt, s.slopeCount, 0.0);
        for (int k = 0; k < s.slopeCount; ++k) m[c.bandAt + k] = kBand * m[c.floorAt + k];
        c.renewals = 0;
        renewAll (c, s, now, true, nullptr);
        c.stale = false; c.renewals = 0;
    }

    // --- from the loudspeaker to the input
    static void predict (Network& net, int index) noexcept
    {
        Cluster& c = net.clusters_.data()[index];
        if (! c.on) return;
        const Numbers s (c);
        double* const m = c.memory.data(); const int both = s.portRows + s.controlRows;
        double* const e = m + s.portRows; double* const part = m + c.partAt; double* const w = m + c.inverseAt;
        for (int k = 0; k < c.knowns; ++k) m[c.variablesAt + k] = net.v_[(size_t) c.knownNodes[(size_t) k]];
        if (c.stale || c.resync) begin (net, index, s);

        // Controls and input currents as far as memory, supplies and the old inputs set them.
        double fresh[kMaxRows], change[kMaxRows], rest[kMaxRows];
        product<false> (fresh, nullptr, m + c.controlAt, m + c.variablesAt, c.given, s.controlRows);
        std::copy_n (m, both, m + c.beforeAt);
        for (int k = 0; k < s.controlRows; ++k) { change[k] = fresh[k] - part[k]; part[k] = fresh[k]; e[k] += change[k]; }

        // The solution moves with what the memory and the supplies did.
        const int first = s.devicePorts;
        std::fill_n (rest, s.ports, 0.0);
        alongTangents (c, s, rest, m + c.slopesAt, change);
        product<true> (m, m, w, rest, s.ports, both);

        // The later clusters may draw more or less now.
        if (s.loads > 0)
        {
            double missing[kMaxInputs], slope[kMaxInputs];
            net.gatherLoads (index);
            for (int l = 0; l < s.loads; ++l) { missing[l] = -m[first + l]; slope[l] = 0.0; }
            for (const LoadSlot& d : c.loads) { double g; missing[d.port - first] += d.current (e, g); slope[d.port - first] += g; }
            const int place = s.slopeCount - simd::padded (s.loads);
            double* const used = m + c.slopesAt + place; double* const band = m + c.bandAt + place;
            for (int l = 0; l < s.loads; ++l)
            {
                if (std::abs (slope[l] - used[l]) < 0.2 * band[l]) continue;
                const double moved = slope[l] - used[l];
                workIn (s, w, first + l, first + l, &moved, 1);
                used[l] = slope[l]; band[l] = kBand * (std::abs (slope[l]) + m[c.floorAt + place + l]);
                ++net.stats_.factorisations; ++c.renewals;
            }
            product<true> (m, m, w + first * both, missing, s.loads, both);
        }
        if (s.inputs > 0) net.announce (index);
    }

    // After the matrices are new, or the inverse has gone through many changes.
    static void begin (Network& net, int index, const Numbers& s) noexcept
    {
        Cluster& c = net.clusters_[(size_t) index];
        double* const m = c.memory.data(); double* const e = m + s.portRows; double* const part = m + c.partAt; const int both = s.portRows + s.controlRows;
        const double* const currents = m + c.controlAt + c.given * s.controlRows;
        if (c.resync) product<false> (part, nullptr, m + c.controlAt, m + c.variablesAt, c.given, s.controlRows);
        product<true> (e, part, currents, m, s.ports, s.controlRows);
        if (! c.resync) { fromNothing (c); return; }

        // Other controls than before: one Newton step from the currents that flow now.
        double flowing[kMaxRows], rest[kMaxRows];
        net.gatherLoads (index);
        net.look (index, flowing, m + c.slopesAt);
        fromNothing (c);
        for (int k = 0; k < s.ports; ++k) rest[k] = flowing[k] - m[k];
        product<true> (m, m, m + c.inverseAt, rest, s.ports, both);
        std::fill_n (m + c.extraAt, s.portRows, 0.0); std::fill_n (m + c.earlierAt, s.portRows, 0.0);
        c.resync = false;
    }

    // --- from the input to the loudspeaker
    static void correct (Network& net, int index, bool account) noexcept
    {
        Cluster& c = net.clusters_.data()[index];
        if (! c.on) return;
        const ClusterPlan& q = net.plan_->clusters.data()[index];
        const Numbers s (c);
        double* const m = c.memory.data(); const int both = s.portRows + s.controlRows;
        double* const i = m; double* const e = m + s.portRows; double* const part = m + c.partAt; double* const w = m + c.inverseAt;
        double* const x = m + c.variablesAt; double* const volts = net.v_.data();
        double* const guess = m + c.guessAt; double* const extra = m + c.extraAt; double* const earlier = m + c.earlierAt;
        for (int k = 0; k < s.ports; ++k) guess[k] = 2.0 * extra[k] - earlier[k];
        double move[kMaxInputs];
        Link* const links = net.links_.data() + c.firstLink;
        for (int j = 0; j < s.inputs; ++j)
        {
            Link& a = links[j];
            double y = volts[a.source];
            if (a.scaled) { y = a.scale * y + a.offset; volts[a.node] = y; }
            move[j] = y - a.volts;
            a.volts = x[c.knowns + j] = y;
        }
        product<true> (part, part, m + c.controlAt + c.knowns * s.controlRows, move, s.inputs, s.controlRows);
        if (! c.back.empty()) for (LoadSlot& d : c.loads) for (int k = 0; k < d.numCross; ++k) if (d.cross[k].port < 0) d.constant += d.cross[k].slope * move[d.cross[k].input];

        product<true> (m, m, w, guess, s.ports, both);
        product<true> (m, m, w + s.ports * both, move, s.inputs, both);
        double rest[kMaxRows], total[kMaxRows], now[kMaxSlopes];
        ++net.stats_.solutions;
        bool same;
        const bool held = look (c, s, e, i, guess, rest, total, now, same);
        double* const step = w + (s.ports + s.inputs) * both;
        product<false> (step, nullptr, w, rest, s.ports, both);
        // As long as the tangents fit, what remains after a correction is of second order: far
        // less than the correction itself. With tangents that are due it is a share of it.
        const bool small = within (s, step, m + (same ? c.wideLimitAt : c.limitAt));
        if (small && ! held)
        {
            for (int k = 0; k < both; ++k) m[k] += step[k];
            for (int k = 0; k < s.ports; ++k) { earlier[k] = extra[k]; extra[k] = total[k]; }
            if (! same) follow (net, c, s, now);
        }
        else refine (net, index, s, rest, total, now, held);

        // Everything else follows from the currents.
        if (s.loads > 0) net.shareLoads (index);
        if (s.inputs > 0)
        {
            // What this cluster drew beyond the prediction its driver worked with is made up for in the next step.
            double drawn[kMaxInputs];
            for (int j = 0; j < s.inputs; ++j)
            {
                drawn[j] = e[s.ports + j];
                for (int k = 0; k < links[j].numGrids; ++k) drawn[j] += i[links[j].grid[k].port];
            }
            net.shareBack (index, move, drawn);
            // The part that was already made up for in this step is no news. No small tube delivers
            // more than the limit: without it an error could grow from step to step.
            for (int j = 0; j < s.inputs; ++j) links[j].carry = std::clamp (links[j].carry + drawn[j] - links[j].assumed, -kMaxCarry, kMaxCarry);
        }

        double* const state = c.state();
        if (account && c.supplyRows > 0)
        {
            alignas (32) double drawn[16];
            c.supplyProduct (drawn, m + c.supplyAt, x, c.given, m + c.supplyAt + c.given * c.supplyRows, i, s.ports);
            for (size_t k = 0; k < q.supplies.size(); ++k) net.drawn_[(size_t) q.supplies[k]] += drawn[k];
        }
        std::copy_n (i, s.portRows, c.result());
        c.memoryProduct (state, m + c.memoryAt, x, c.given, m + c.memoryAt + c.given * c.memoryRows, i, s.ports);
        for (int k = 0; k < c.probes; ++k) volts[q.probes.data()[k]] = state[c.states + k];

        if (net.gridCharge_ != 1.0) for (const auto& charge : q.charges)
        {
            const auto& d = net.plan_->devices[(size_t) charge.device]; // see chargeGrids()
            state[charge.state] += (net.gridCharge_ - 1.0) / kTheta * charge.sign * net.clusters_[(size_t) d.cluster].result()[charge.port];
        }
    }

    // Is a correction below its limit at every control?
    static bool within (const Numbers& s, const double* step, const double* limit) noexcept
    {
        bool yes = true;
        for (int k = 0; k < s.controlRows; ++k) yes = yes && std::abs (step[s.portRows + k] * limit[k]) < 1.0;
        return yes; // no also for what is not a number
    }

    // The step was good, but some tangents are due for the next one.
    static void follow (Network& net, Cluster& c, const Numbers& s, const double* now) noexcept
    {
        const double* const m = c.memory.data(); const double* const e = m + s.portRows; const double* const before = m + c.beforeAt + s.portRows;
        double change[kMaxRows];
        for (int k = 0; k < s.controlRows; ++k) change[k] = e[k] - before[k];
        net.stats_.factorisations += renewAll (c, s, now, false, change);
    }

    // More than one small step along known tangents.
    static void refine (Network& net, int index, const Numbers& s, double* rest, const double* total, double* now, bool held) noexcept
    {
        Cluster& c = net.clusters_[(size_t) index];
        double* const m = c.memory.data(); const int both = s.portRows + s.controlRows;
        double* const i = m; double* const e = m + s.portRows; double* const w = m + c.inverseAt; double* const step = w + (s.ports + s.inputs) * both;
        double* const used = m + c.slopesAt; double* const extra = m + c.extraAt; double* const earlier = m + c.earlierAt;
        const int first = s.devicePorts;
        double old[kMaxSlopes], trial[kMaxRows], away[kMaxRows], unused[kMaxRows]; // trial: where the tubes were looked at last
        std::copy_n (used, s.slopeCount, old); std::copy_n (e, s.controlRows, trial);

        bool found = false;
        int round = 0;
        for (;; ++round)
        {
            net.stats_.factorisations += renewAll (c, s, now, held, nullptr);
            product<false> (step, nullptr, w, rest, s.ports, both);
            bool sane = true;
            for (int k = 0; k < s.controlRows; ++k) sane = sane && std::abs (step[s.portRows + k]) < 1.0e12; // false also for what is not a number
            if (! sane) break;
            const bool small = ! held && within (s, step, m + c.wideLimitAt);
            for (int k = 0; k < both; ++k) m[k] += step[k];
            if (small) { found = true; break; }
            if (round == kMaxRounds) break;
            // A plate conducts above its cathode and hardly below. Approach that bend from
            // above in steps, or the solution jumps to and fro across it.
            bool other = false;
            const auto hold = [&] (int plate) { const double was = trial[plate]; trial[plate] = e[plate]; if (was > 1.0 && e[plate] < 0.15 * was) { trial[plate] = 0.15 * was; other = true; } };
            // Going round in circles: meet half way now and then.
            if (round >= 6 && round % 3 == 0) { for (int k = 0; k < s.ports; ++k) trial[k] = 0.5 * (e[k] + trial[k]); other = true; }
            else
            {
                int k = 0;
                for (int t = 0; t < s.triodes; ++t, k += 2) { hold (k); trial[k + 1] = e[k + 1]; }
                for (int t = 0; t < s.pentodes; ++t, k += 3) { hold (k); trial[k + 1] = e[k + 1]; trial[k + 2] = e[k + 2]; }
                for (; k < s.ports; ++k) trial[k] = e[k];
            }
            ++net.stats_.solutions;
            bool same;
            held = look (c, s, trial, i, m + c.guessAt, rest, unused, now, same) || other;
            if (! other) continue;
            // Looked at from another place than the solution stands at: along the tangents from there to here.
            for (int k = 0; k < s.ports; ++k) away[k] = e[k] - trial[k];
            alongTangents (c, s, rest, now, away);
        }
        if (! found && ! net.solveCarefully (index)) ++net.stats_.failures;

        // How far the currents left the tangents that are in use now; in the step before by as much as fits to it.
        if (! found || round > 2) { std::fill_n (extra, s.portRows, 0.0); std::fill_n (earlier, s.portRows, 0.0); return; }
        double change[kMaxRows], here[kMaxRows], there[kMaxRows];
        const double* const before = m + c.beforeAt;
        for (int k = 0; k < s.ports; ++k) { change[k] = e[k] - before[s.portRows + k]; here[k] = there[k] = 0.0; }
        alongTangents (c, s, here, used, change); alongTangents (c, s, there, old, change);
        for (int k = 0; k < first; ++k) { earlier[k] = extra[k] + there[k] - here[k]; extra[k] = i[k] - before[k] - here[k]; }
        for (int k = first; k < s.ports; ++k) earlier[k] = extra[k] = total[k];
    }

    // What a load does as a function of the control here.
    static void gather (LoadSlot& s, const Link& a) noexcept
    {
        const double away = a.offset - a.volts;
        s.slope = a.scale * a.scale * a.admittance; s.constant = a.scale * (a.current + a.admittance * away);
        s.numGrids = a.numGrids;
        for (int k = 0; k < a.numGrids; ++k) { s.grid[k].a = a.grid[k].e + a.grid[k].follow * away; s.grid[k].b = a.grid[k].follow * a.scale; s.grid[k].w = a.scale * a.grid[k].parallel; }
    }
};

double Network::LoadSlot::current (const double* e, double& g) const noexcept
{
    const double u = e[port];
    double y = constant + slope * u, z = slope;
    for (int k = 0; k < numCross; ++k) if (cross[k].port >= 0) y += cross[k].slope * e[cross[k].port];
    for (int k = 0; k < numGrids; ++k) { const auto x = GridCurrent::at (grid[k].a + grid[k].b * u); y += grid[k].w * x.i; z += grid[k].w * grid[k].b * x.g; }
    g = z;
    return y;
}

// --- between the clusters --------------------------------------------------------------
// Which grids of later clusters hang on a node here, and what else ties the clusters.
void Network::connect() noexcept
{
    for (size_t ci = 0; ci < clusters_.size(); ++ci)
    {
        Cluster& c = clusters_[ci];
        const ClusterPlan& q = plan_->clusters[ci];
        for (size_t j = 0; j < q.inputs.size(); ++j)
        {
            Link& a = links_[(size_t) c.firstLink + j];
            a.numGrids = 0;
            if ((int) ci >= used_) { a.current = a.admittance = 0.0; std::fill (std::begin (a.with), std::end (a.with), 0.0); continue; }
            for (int port : q.inputs[j].grids)
            {
                double parallel = 0.0;
                for (const auto& t : c.triodes) if (t.port + 1 == port && t.on) parallel = t.parallel;
                for (const auto& t : c.pentodes) if (t.port + 2 == port && t.on) parallel = t.parallel;
                if (parallel == 0.0 || a.numGrids == kMaxGrids) continue;
                auto& g = a.grid[a.numGrids++];
                g.port = port; g.parallel = parallel; g.e = c.e()[port]; g.follow = c.answer ((int) j)[port];
            }
        }
        size_t ties = 0;
        for (size_t l = 0; l < c.loads.size(); ++l)
        {
            LoadSlot& s = c.loads[l];
            const auto& others = q.loads[l].others;
            s.numCross = 0;
            for (int k = 0; k < (int) others.size(); ++k)
            {
                const int where = others[(size_t) k], link = clusters_[(size_t) s.cluster].firstLink + k;
                if (where <= -2) c.back[ties++] = { -2 - where, s.port, s.link, link, s.input };
                if (k == s.input || where == -1) continue;   // further on: that cluster passes its share back itself
                auto& x = s.cross[s.numCross++];
                x.link = link; x.column = k;
                x.port = where >= 0 ? c.loads[(size_t) where].port : -1; x.input = -2 - where;
                x.from = where >= 0 ? c.loads[(size_t) where].link : c.firstLink - 2 - where;
            }
        }
    }
}

// Tells the links of the inputs what this cluster draws from them. Two grids of a later
// stage, the other one driven further ahead: what that one feels of the grid here goes back
// through this cluster.
void Network::announce (int ci) noexcept
{
    const Cluster& c = clusters_[(size_t) ci];
    const double* const e = c.e();
    Link* const links = links_.data() + c.firstLink;
    const int m = c.inputs;
    for (int j = 0; j < m; ++j)
    {
        Link& a = links[j];
        const double* const answer = c.answer (j);
        a.current = e[c.ports + j] + a.carry;
        for (int k = 0; k < m; ++k) links[k].with[j] = answer[c.ports + k];
        for (int k = 0; k < a.numGrids; ++k) { a.grid[k].e = e[a.grid[k].port]; a.grid[k].follow = answer[a.grid[k].port]; }
    }
    for (const Back& x : c.back)
    {
        const double y = links_[(size_t) x.row].with[x.column]; const Link& b = links_[(size_t) x.load];
        links[x.input].current += y * (b.scale * e[x.port] + b.offset - b.volts);
        for (int k = 0; k < m; ++k) links[x.input].with[k] += y * b.scale * c.answer (k)[x.port];
    }
    for (int j = 0; j < m; ++j) links[j].admittance = links[j].with[j];
}

// What the later clusters draw from the nodes of this one, as a function of its controls.
void Network::gatherLoads (int ci) noexcept
{
    const Link* const links = links_.data();
    for (LoadSlot& s : clusters_[(size_t) ci].loads)
    {
        const Link& a = links[s.link];
        Singly::gather (s, a);
        for (int k = 0; k < s.numCross; ++k)
        {
            auto& x = s.cross[k];
            const Link& b = links[x.from]; const Link& there = links[x.link];
            const double y = a.scale * a.with[x.column];
            if (x.port >= 0) { x.slope = y * b.scale; s.constant += y * (b.offset - there.volts); }
            else { x.slope = y; s.constant += y * (b.volts - there.volts); }
        }
    }
}

// Takes from what was drawn the business of later clusters, and adds what goes back through this one.
void Network::shareBack (int ci, const double* move, double* drawn) const noexcept
{
    const Cluster& c = clusters_[(size_t) ci];
    const ClusterPlan& q = plan_->clusters[(size_t) ci];
    const Link* const links = links_.data(); const double* const e = c.e();
    const int* const later = q.later.data();
    for (size_t p = 0; p + 1 < q.later.size(); p += 2) drawn[later[p]] -= links[c.firstLink + later[p]].with[later[p + 1]] * move[later[p + 1]];
    for (const Back& x : c.back) { const Link& b = links[x.load]; drawn[x.input] += links[x.row].with[x.column] * (b.scale * e[x.port] + b.offset - b.volts); }
}

// Voltages of the nodes with loads, and what each load was taken to draw.
void Network::shareLoads (int ci) noexcept
{
    Cluster& c = clusters_[(size_t) ci];
    const double* const i = c.i(); const double* const e = c.e();
    double left[kMaxInputs + 1];
    const int first = c.ports - c.loadPorts;
    for (int k = 0; k < c.loadPorts; ++k) left[k] = i[first + k];
    for (const LoadSlot& s : c.loads)
    {
        Link& a = links_[(size_t) s.link];
        double g; const double y = s.current (e, g);
        left[s.port - first] -= y; a.assumed = a.scale != 0.0 ? y / a.scale : 0.0;
        v_[(size_t) a.source] = e[s.port];
    }
    // What the last correction left between the sum and its parts goes to one of them, so that nothing gets lost.
    for (const LoadSlot& s : c.loads) { Link& a = links_[(size_t) s.link]; if (a.scale != 0.0) { a.assumed += left[s.port - first] / a.scale; left[s.port - first] = 0.0; } }
}

// Currents of all devices and loads at the present controls and their slopes, one by one.
bool Network::lookAtDevices (Cluster& c, const double* e, bool careful, double* i, double* s) noexcept
{
    for (const auto& d : c.triodes)
    {
        const int k = d.port; const double m = d.parallel;
        const auto t = d.tube->triode (e[k + 1], e[k]); const auto g = GridCurrent::at (e[k + 1]);
        i[k] = m * t.i; i[k + 1] = m * g.i;
        s[0] = m * t.gp; s[1] = m * t.gm; s[2] = m * g.g; s[3] = 0.0;
        s += 4;
    }
    for (const auto& d : c.pentodes)
    {
        const int k = d.port; const double m = d.parallel;
        const auto t = d.tube->pentode (e[k + 2], e[k], e[k + 1]); const auto g = GridCurrent::at (e[k + 2]);
        i[k] = m * t.i; i[k + 1] = m * t.is; i[k + 2] = m * g.i;
        s[0] = m * t.gp; s[1] = m * t.gs; s[2] = m * t.gm; s[3] = m * g.g; s[4] = m * t.sp; s[5] = m * t.ss; s[6] = m * t.sm; s[7] = 0.0;
        s += 8;
    }
    bool held = false;
    for (auto& d : c.others)
    {
        held = otherDevice (d, e, careful, i[d.port], s[0], s[1]) || held;
        if (d.kind == DeviceKind::jfet) i[d.port + 1] = 0.0;
        s[2] = s[3] = 0.0; s += 4;
    }
    return held;
}

void Network::look (int ci, double* i, double* slopes) noexcept
{
    auto& c = clusters_[(size_t) ci];
    std::fill_n (i, c.ports, 0.0);
    std::fill_n (slopes, c.slopeCount, 0.0);
    lookAtDevices (c, c.e(), true, i, slopes);
    Singly::addLoads (c, Numbers (c), c.e(), i, slopes);
}

void Network::fromNothing (Cluster& c) noexcept { Singly::fromNothing (c); }

void Network::layOut (Cluster& c, const ClusterPlan& q)
{
    const int V = simd::kWidth;
    c.loadPorts = q.loadPorts;
    c.portRows = simd::padded (std::max (c.ports, 1)); c.controlRows = simd::padded (std::max (c.ports + c.inputs, 1));
    c.memoryRows = simd::padded (std::max (c.states + c.probes, 1)); c.supplyRows = simd::padded ((int) q.supplies.size());
    c.slopeCount = 4 * (int) c.triodes.size() + 8 * (int) c.pentodes.size() + 4 * (int) c.others.size() + simd::padded (c.loadPorts);
    for (const auto& d : c.others) c.widths.push_back (d.kind == DeviceKind::jfet ? 2 : 1);
    c.gone.assign ((size_t) c.states, 0);
    if (c.controlRows + V > kMaxRows || c.slopeCount > kMaxSlopes || c.inputs >= kMaxInputs || c.loadPorts >= kMaxInputs || c.supplyRows > 16 || c.memoryRows > 48) throw std::runtime_error ("a cluster is too large");
    const int both = c.portRows + c.controlRows, ahead = c.knowns + c.inputs, columns = c.given + c.ports;
    int size = 0;
    const auto take = [&size] (int count) { const int place = size; size = (size + count + 7) & ~7; return place; }; // whole cache lines
    take (both);
    c.beforeAt = take (both); c.partAt = take (c.controlRows); c.extraAt = take (c.portRows); c.earlierAt = take (c.portRows); c.guessAt = take (c.controlRows);
    c.limitAt = take (c.controlRows); c.wideLimitAt = take (c.controlRows); c.slopesAt = take (c.slopeCount); c.bandAt = take (c.slopeCount); c.floorAt = take (c.slopeCount);
    c.inverseAt = take ((c.ports + c.inputs + 1) * both);
    c.stateAt = take (simd::padded (ahead) + c.memoryRows) + simd::padded (ahead); c.variablesAt = c.stateAt - ahead; // the states start on a whole vector
    c.controlAt = take (c.controlRows * columns); c.memoryAt = take (c.memoryRows * columns); c.supplyAt = take (c.supplyRows * columns);
    c.resultAt = take (c.portRows); c.triedAt = take (c.portRows);
    c.memory.assign ((size_t) size, 0.0);
    for (int k = 0; k < c.ports; ++k) { c.memory[(size_t) (c.limitAt + k)] = q.tolerance[(size_t) k]; c.memory[(size_t) (c.wideLimitAt + k)] = 0.5 * q.tolerance[(size_t) k]; }

    static constexpr Cluster::Product products[] { &productOf<1>, &productOf<2>, &productOf<3>, &productOf<4>, &productOf<5>, &productOf<6>, &productOf<7>, &productOf<8>, &productOf<9>, &productOf<10>, &productOf<11>, &productOf<12> };
    c.memoryProduct = products[c.memoryRows / V - 1];
    if (c.supplyRows > 0) c.supplyProduct = products[c.supplyRows / V - 1];
}

void Network::stepSingly (bool account) noexcept
{
    if (account) std::fill (drawn_.begin(), drawn_.end(), 0.0);
    for (int k = used_ - 1; k >= 0; --k) Singly::predict (*this, k);
    for (int k = 0; k < used_; ++k) Singly::correct (*this, k, account);
}
} // namespace mr::amp
