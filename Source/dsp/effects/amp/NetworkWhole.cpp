// Where the numbers of Network::Whole lie, and how they come from the clusters and go back to
// them: at the start, when a control has moved, and around the few steps in which the
// clusters are solved one by one.
//
// Matrices of a stage, by columns. `control`: rows as in `reply`; columns are the changes of
// knowns and states. `memory`: rows are the next states, then probes; columns are knowns,
// inputs, states and currents. `supply`: the same columns.
#include "NetworkNumbers.h"

#include <stdexcept>

namespace mr::amp
{
namespace
{
// renew() for a matrix that comes from nothing, to the same bits. There each stage at first knows
// only itself, and rows of zeros add nothing: they are left out. This happens in the steps that
// are hard anyway.
MR_AMP_KERNEL void renewFromNothing (double* matrix, int rows, int columns, int current, const int* row, const double* change, int count) noexcept
{
    using simd::Four;
    alignas (32) double column[kMaxAllRows];
    int full[kMaxAllRows / 4], some = 0;                     // vectors that are not all zeros
    const double* const own = matrix + current * rows;
    for (int r = 0; r < rows; r += 4)
    {
        Four::load (own + r).store (column + r);
        if (own[r] != 0.0 || own[r + 1] != 0.0 || own[r + 2] != 0.0 || own[r + 3] != 0.0) full[some++] = r;
    }
    double d = 1.0; for (int k = 0; k < count; ++k) d -= change[k] * own[row[k]];
    if (! (std::abs (d) > 1.0e-9)) d = 1.0e-9;
    const double inverse = 1.0 / d;
    for (int j = 0; j < columns; ++j, matrix += rows)
    {
        double y = change[0] * matrix[row[0]]; for (int k = 1; k < count; ++k) y += change[k] * matrix[row[k]];
        if (y == 0.0) continue;
        const Four f = Four::all (y * inverse);
        for (int k = 0; k < some; ++k) { const int r = full[k]; plusProduct (Four::load (matrix + r), Four::load (column + r), f).store (matrix + r); }
    }
}
} // namespace

void Network::layOutWhole()
{
    const Plan& p = *plan_;
    Whole& a = whole_;
    a = {};
    const int count = (int) p.clusters.size();
    if (count > 60) throw std::runtime_error ("too many clusters");
    int triodes = 0, pentodes = 0, others = 0;
    for (const auto& c : p.clusters) { triodes += (int) c.triodes.size(); pentodes += (int) c.pentodes.size(); for (int d : c.others) others += p.devices[(size_t) d].kind == DeviceKind::jfet ? 2 : 1; }
    const int fours = simd::padded (triodes) / 4, fives = simd::padded (pentodes) / 4;
    if (fours > TubeRow::kMost || fives > TubeRow::kMost) throw std::runtime_error ("too many tubes");
    a.triodes.resize ((size_t) fours); a.pentodes.resize ((size_t) fives);
    a.triodeDevice.assign ((size_t) (4 * fours), -1); a.pentodeDevice.assign ((size_t) (4 * fives), -1);
    a.firstPentode = 8 * fours; a.firstOther = a.firstPentode + 12 * fives; a.firstNode = simd::padded (a.firstOther + others); a.pentodeSlopes = 12 * fours;

    const auto givenOf = [&a] (int node) { for (size_t k = 0; k < a.knownNodes.size(); ++k) if (a.knownNodes[k] == node) return (int) k; a.knownNodes.push_back (node); return (int) a.knownNodes.size() - 1; };
    for (const auto& c : clusters_) for (int node : c.knownNodes) givenOf (node);

    // --- stages, the nodes between them, devices
    int triode = 0, pentode = 0, other = 0, otherCount = 0;
    for (int i = 0; i < count; ++i)
    {
        const auto& q = p.clusters[(size_t) i]; const auto& c = clusters_[(size_t) i];
        Stage s;
        s.inputs = q.ownInputs; s.loads = c.loadPorts; s.devicePorts = c.ports - c.loadPorts;
        s.knowns = c.knowns; s.states = c.states; s.probes = c.probes; s.supplies = (int) q.supplies.size();
        s.size = c.ports + s.inputs;
        // Rows of small stages share a vector; none lies in more vectors than it has to.
        if ((a.rows % 8 + s.size + 7) / 8 > (s.size + 7) / 8) a.rows = (a.rows + 7) & ~7;
        s.rowAt = a.rows; a.rows += s.size;
        s.memoryRows = (c.states + c.probes + 7) & ~7; s.supplyRows = s.supplies > 0 ? 8 * ((s.supplies + 7) / 8) : 0; s.stateAt = a.states; a.states += s.memoryRows;
        s.firstNode = (int) a.nodes.size(); s.firstWire = (int) a.wires.size(); s.firstDevice = (int) a.devices.size();
        s.others = ! c.others.empty();
        for (int l = 0; l < s.loads; ++l)
        {
            Between x; x.node = q.ports[(size_t) (s.devicePorts + l)].plus; x.stage = i; x.row = s.rowAt + s.inputs + l; x.firstWire = -1;
            x.voltSlot = a.firstNode + 2 * (int) a.nodes.size(); x.ampSlot = x.voltSlot + 1;
            a.nodes.push_back (x);
        }
        for (int j = 0; j < s.inputs; ++j)
        {
            const auto& in = q.inputs[(size_t) j]; const auto& owner = p.clusters[(size_t) in.owner];
            Wire x; x.node = in.node; x.stage = i; x.row = s.rowAt + j; x.input = j;
            x.between = a.stages[(size_t) in.owner].firstNode + owner.loads[(size_t) in.load].port - (owner.numPorts() - owner.loadPorts);
            x.next = a.nodes[(size_t) x.between].firstWire; a.nodes[(size_t) x.between].firstWire = (int) a.wires.size();
            a.wires.push_back (x);
        }
        const auto add = [&] (DeviceKind kind, int port, int controls, int slot, int slope, int which)
        {
            Device4 d; d.kind = kind; d.stage = i; d.port = port; d.row = s.rowAt + s.inputs + s.loads + port; d.controls = controls; d.slot = slot; d.slope = slope; d.other = which;
            a.devices.push_back (d); ++s.devices;
        };
        for (const auto& t : c.triodes)  { a.triodeDevice[(size_t) triode] = (int) a.devices.size(); add (DeviceKind::triode, t.port, 2, 8 * (triode / 4) + triode % 4, 12 * (triode / 4) + triode % 4, -1); ++triode; }
        for (const auto& t : c.pentodes) { a.pentodeDevice[(size_t) pentode] = (int) a.devices.size(); add (DeviceKind::pentode, t.port, 3, a.firstPentode + 12 * (pentode / 4) + pentode % 4, a.pentodeSlopes + 28 * (pentode / 4) + pentode % 4, -1); ++pentode; }
        for (size_t k = 0; k < c.others.size(); ++k)
        {
            const int controls = c.others[k].kind == DeviceKind::jfet ? 2 : 1;
            add (c.others[k].kind, c.others[k].port, controls, a.firstOther + other, a.pentodeSlopes + 28 * fives + 8 * otherCount++, (int) k); other += controls;
        }
        a.stages.push_back (s);
        a.charge.resize (a.charge.size() + q.charges.size(), 0.0);
    }
    // Columns of `reply`: the nodes first, then the devices, stage by stage.
    for (auto& n : a.nodes) { n.column = a.columns; a.slotOf.push_back (n.voltSlot); a.slotOf.push_back (n.ampSlot); a.columns += 2; }
    for (auto& s : a.stages)
    {
        s.columnAt = a.columns;
        for (int k = s.firstDevice; k < s.firstDevice + s.devices; ++k) { Device4& d = a.devices[(size_t) k]; d.column = a.columns; for (int x = 0; x < d.controls; ++x) a.slotOf.push_back (d.slot + x * (d.other < 0 ? 4 : 1)); a.columns += d.controls; }
    }
    a.rows = (a.rows + 7) & ~7;
    const int nowhere = a.rows; a.rows += 8;                 // zeros, for the places in `triodes` and `pentodes` that stay free
    a.triodeRows.assign ((size_t) (8 * fours), nowhere); a.pentodeRows.assign ((size_t) (12 * fives), nowhere);
    for (const auto& d : a.devices)
        for (int k = 0; k < d.controls; ++k)
        {
            if (d.kind == DeviceKind::triode) a.triodeRows[(size_t) (d.slot + 4 * k)] = d.row + k;
            if (d.kind == DeviceKind::pentode) a.pentodeRows[(size_t) (d.slot - a.firstPentode + 4 * k)] = d.row + k;
        }
    for (auto& t : a.triodes) for (int k = 0; k < 4; ++k) t.set (k, *Tube::of ("12AX7"), 0.0);
    for (auto& t : a.pentodes) for (int k = 0; k < 4; ++k) t.set (k, *Tube::of ("EL84"), 0.0);
    const int knowns = (int) a.knownNodes.size();
    for (size_t k = 0; k < a.wires.size(); ++k) a.wires[k].given = knowns + (int) k;
    a.slots = simd::padded (a.firstNode + 2 * (int) a.nodes.size()); a.slopes = a.pentodeSlopes + 28 * fives + 8 * otherCount;
    a.given = simd::padded (knowns + (int) a.wires.size());

    // What the arrays on the stack of the running network hold.
    bool fits = a.rows <= kMaxAllRows && (int) a.nodes.size() <= kMaxNodes && a.slots <= kMaxSlots && a.columns <= kMaxSlots;
    for (const auto& s : a.stages) fits = fits && s.size <= kMaxRows && s.devicePorts <= kMaxLost && s.states + s.probes <= kMaxRows && s.knowns + s.inputs + s.states <= 2 * kMaxRows && s.supplies <= 16;
    if (! fits) throw std::runtime_error ("circuit too large");

    int size = 0;
    const auto take = [&size] (int number) { const int place = size; size = (size + number + 7) & ~7; return place; }; // whole cache lines
    a.e = take (a.rows); a.before = take (a.rows); a.change = take (a.rows);
    a.line = take (a.slots); a.lineBefore = take (a.slots); a.bend = take (a.slots);
    a.used = take (a.slopes); a.band = take (a.slopes); a.found = take (a.slopes); a.floor = take (a.slopes);
    a.sources = take (a.given + a.states + a.slots); a.work = take (a.rows * a.columns);
    a.field.assign ((size_t) size, 0.0);
    a.dueTriodes.assign ((size_t) fours, 0); a.duePentodes.assign ((size_t) fives, 0);

    // --- the products. An odd number of columns gets one more, of zeros.
    size = 0;
    const auto room = [&size] (int number) { const int place = size; size = (size + number + 15) & ~15; return place; };
    a.rest = room (a.slots); a.delta = room (a.given + a.states + a.slots); a.next = room (a.states); a.moves = room (a.rows); a.step = room (a.rows); a.limit = room (a.rows); a.drift = room (a.rows);
    a.drawn = room (16 * count); a.all = room (a.given + a.states + a.slots); a.reply = room (a.rows * (a.columns + 1));
    const auto add = [] (Jobs& jobs, int stage, int matrix, int rows, int index, int columns, int to)
    {
        for (int row = 0; row < rows;)
        {
            const int left = (rows - row) / 8, some = left <= 6 ? left : (left <= 10 ? (left + 1) / 2 : 5);
            jobs.all.push_back ({ matrix + row, rows, index, (columns + 1) / 2, to + row, some, stage });
            row += 8 * some;
        }
    };
    const auto listed = [&a] (std::vector<int> list) { const int at = (int) a.index.size(); if (list.size() % 2 != 0) list.push_back (list.front()); a.index.insert (a.index.end(), list.begin(), list.end()); return at; };
    const int rows = a.rows - 8, nodeColumns = 2 * (int) a.nodes.size();
    const auto whole = [&] (Jobs& jobs, int from) { if (from == a.columns) return; add (jobs, 0, a.reply + from * a.rows, rows, listed ({ a.slotOf.begin() + from, a.slotOf.end() }), a.columns - from, a.step); for (auto& x : jobs.all) x.stride = a.rows; };
    whole (a.replyJobs, 0); whole (a.tubeJobs, nodeColumns);
    std::vector<std::vector<int>> changes;                   // of each stage: where the changes of its knowns and states are
    for (int i = 0; i < count; ++i)
    {
        Stage& s = a.stages[(size_t) i]; const auto& c = clusters_[(size_t) i];
        std::vector<int> mine; for (int node : c.knownNodes) mine.push_back (givenOf (node));
        std::vector<int> memory = mine;
        for (int j = 0; j < s.inputs; ++j) memory.push_back (a.wires[(size_t) (s.firstWire + j)].given);
        for (int x = 0; x < s.states; ++x) { mine.push_back (a.given + s.stateAt + x); memory.push_back (a.given + s.stateAt + x); }
        for (int x = 0; x < s.devicePorts; ++x) memory.push_back (a.given + a.states + a.slotOf[(size_t) (s.columnAt + x)]);
        for (int l = 0; l < s.loads; ++l) memory.push_back (a.given + a.states + a.nodes[(size_t) (s.firstNode + l)].ampSlot);
        changes.push_back (mine);
        if (memory.empty()) continue;
        const int place = listed (memory), columns = (int) memory.size();
        s.memoryAt = room (s.memoryRows * (columns + 1)); s.supplyAt = room (s.supplyRows * (columns + 1));
        add (a.memoryJobs, i, s.memoryAt, s.memoryRows, place, columns, a.next + s.stateAt);
        add (a.supplyJobs, i, s.supplyAt, s.supplyRows, place, columns, a.drawn + 16 * i);
    }
    for (int row = 0; row < rows;)
    {
        const auto stagesIn = [&] (int from) { int first = count, last = -1; for (int i = 0; i < count; ++i) { const Stage& s = a.stages[(size_t) i]; if (s.rowAt < from + 8 && s.rowAt + s.size > from) { first = std::min (first, i); last = std::max (last, i); } } return std::pair (first, last); };
        Piece x; x.rowAt = row; x.rows = 8;
        std::tie (x.firstStage, x.lastStage) = stagesIn (row);
        while (row + x.rows < rows && x.rows < 48 && stagesIn (row + x.rows) == std::pair (x.firstStage, x.lastStage)) x.rows += 8;
        row += x.rows;
        std::vector<int> all; for (int i = x.firstStage; i <= x.lastStage; ++i) all.insert (all.end(), changes[(size_t) i].begin(), changes[(size_t) i].end());
        if (all.empty()) continue;
        x.matrix = room (x.rows * ((int) all.size() + 1));
        add (a.controlJobs, x.firstStage, x.matrix, x.rows, listed (all), (int) all.size(), a.moves + x.rowAt);
        a.pieces.push_back (x);
    }
    a.matrices.assign ((size_t) size, 0.0f);
    for (Jobs* jobs : { &a.controlJobs, &a.replyJobs, &a.tubeJobs, &a.memoryJobs, &a.supplyJobs })
    {
        std::stable_sort (jobs->all.begin(), jobs->all.end(), [] (const Job& x, const Job& y) { return x.vectors < y.vectors; });
        jobs->list = jobs->all;
    }
}

// --- one stage ----------------------------------------------------------------------------------------
void Network::load (int k) noexcept
{
    Whole& a = whole_; Stage& s = a.stages[(size_t) k]; const Cluster& c = clusters_[(size_t) k];
    double* const f = a.field.data(); float* const g = a.matrices.data();
    const int before = c.knowns + c.inputs, M = s.inputs, L = s.loads, D = s.devicePorts;
    // Rows of the cluster: controls of the devices, loads, inputs.
    const double* const control = c.at (c.controlAt);
    const auto rowOf = [&] (int r) { return r < M ? D + L + r : (r < M + L ? D + r - M : r - M - L); };
    for (const Piece& p : a.pieces)
    {
        if (k < p.firstStage || k > p.lastStage) continue;
        int column = 0; for (int i = p.firstStage; i < k; ++i) column += a.stages[(size_t) i].knowns + a.stages[(size_t) i].states;
        for (int x = 0; x < s.knowns + s.states; ++x)
        {
            const double* const from = control + (x < s.knowns ? x : before + x - s.knowns) * c.controlRows; float* const to = g + p.matrix + (column + x) * p.rows;
            for (int r = std::max (p.rowAt, s.rowAt); r < std::min (p.rowAt + p.rows, s.rowAt + s.size); ++r) to[r - p.rowAt] = c.on ? (float) from[rowOf (r - s.rowAt)] : 0.0f;
        }
    }
    const auto most = [&] (int to, int toRows, int from, int fromRows) // knowns, own inputs, states, currents
    {
        const int some = std::min (toRows, fromRows);
        for (int x = 0; x < s.knowns + M + s.states + D + L; ++x)
            for (int r = 0; r < some; ++r) g[to + x * toRows + r] = c.on ? (float) c.at (from)[(x < s.knowns + M ? x : before + x - s.knowns - M) * fromRows + r] : 0.0f;
    };
    most (s.memoryAt, s.memoryRows, c.memoryAt, c.memoryRows); most (s.supplyAt, s.supplyRows, c.supplyAt, c.supplyRows);
    const auto& tolerance = plan_->clusters[(size_t) k].tolerance;

    // Tubes, how far their controls may go without another look, and how far their slopes may
    // move: against what a grid works, if it hangs on an input, counts there as well.
    const auto ohms = [this] (int cluster, int port) { const Cluster& d = clusters_[(size_t) cluster]; return -d.at (d.controlAt)[(d.given + port) * d.controlRows + port]; };
    size_t triode = 0, pentode = 0;
    const double* floor = c.at (c.floorAt);
    for (int x = s.firstDevice; x < s.firstDevice + s.devices; ++x)
    {
        const Device4& d = a.devices[(size_t) x];
        for (int y = 0; y < d.controls; ++y) g[a.limit + d.row + y] = (float) (kNarrow * tolerance[(size_t) (d.port + y)]);
        for (int q = 0; q < slopesIn ((int) d.kind); ++q) f[a.floor + d.slope + 4 * q] = floor[q];
        floor += d.kind == DeviceKind::pentode ? 8 : 4;
        if (d.kind == DeviceKind::triode) { const auto& t = c.triodes[triode++]; a.triodes[(size_t) d.slot / 8].set (d.slot % 4, *t.tube, t.parallel); }
        if (d.kind == DeviceKind::pentode) { const auto& t = c.pentodes[pentode++]; a.pentodes[(size_t) (d.slot - a.firstPentode) / 12].set (d.slot % 4, *t.tube, t.parallel); }
        if (d.other >= 0) continue;
        const int grid = d.port + d.controls - 1;
        for (int j = 0; j < M; ++j)
        {
            const auto& in = plan_->clusters[(size_t) k].inputs[(size_t) j];
            if (std::find (in.grids.begin(), in.grids.end(), grid) == in.grids.end()) continue;
            f[a.floor + d.slope + (d.controls == 2 ? 8 : 12)] = 1.0 / std::max (ohms (k, grid) + ohms (in.owner, plan_->clusters[(size_t) in.owner].loads[(size_t) in.load].port), 1.0);
        }
        for (int q = 0; q < slopesIn ((int) d.kind); ++q) f[a.band + d.slope + 4 * q] = kBand * (std::abs (f[a.used + d.slope + 4 * q]) + f[a.floor + d.slope + 4 * q]);
    }
    double* const state = f + a.sources + a.given + s.stateAt;
    for (int x = 0; x < s.states; ++x) if (c.gone[(size_t) x]) { state[x] = 0.0; g[a.delta + a.given + s.stateAt + x] = 0.0f; }
    s.on = c.on; s.fresh = a.full = true;
}

// --- the whole ------------------------------------------------------------------------------------------
// The answers of the linear parts of each stage alone, then one after the other the tangents
// of the tubes and the ties between the stages: the voltage of an input is that of the node
// it hangs on, and the current of that node what its inputs draw. Each is a division, and the
// largest number to divide by goes first: in another order the way may lead past tubes that
// drive each other without end.
void Network::answerFromNothing (double* part) noexcept
{
    Whole& a = whole_;
    double* const f = a.field.data(); double* const reply = f + a.work; const float* const delta = a.matrices.data() + a.delta; const int R = a.rows;
    std::fill_n (reply, R * a.columns, 0.0);
    if (part != nullptr) std::fill_n (part, R, 0.0);
    for (int k = 0; k < used_; ++k)
    {
        const Stage& s = a.stages[(size_t) k]; const Cluster& c = clusters_[(size_t) k];
        if (! s.on)
        {
            // Nothing here plays any more, and the nodes stay where they are.
            if (part != nullptr) for (int l = 0; l < s.loads; ++l) part[s.rowAt + s.inputs + l] = v_[(size_t) a.nodes[(size_t) (s.firstNode + l)].node];
            continue;
        }
        const int M = s.inputs, L = s.loads, D = s.devicePorts;
        const double* const control = c.at (c.controlAt);
        const auto column = [&] (double* to, int from, double times) // rows of the cluster: devices, loads, inputs
        {
            const double* const x = control + from * c.controlRows; double* const y = to + s.rowAt;
            for (int r = 0; r < M; ++r) y[r] += times * x[D + L + r];
            for (int r = 0; r < L; ++r) y[M + r] += times * x[D + r];
            for (int r = 0; r < D; ++r) y[M + L + r] += times * x[r];
        };
        for (int j = 0; j < M; ++j)
        {
            const Wire& w = a.wires[(size_t) (s.firstWire + j)];
            column (reply + a.nodes[(size_t) w.between].column * R, c.knowns + j, w.scale);
            if (part != nullptr) column (part, c.knowns + j, w.offset);
            // What the grids on an input draw counts there.
            for (int port : plan_->clusters[(size_t) k].inputs[(size_t) j].grids) reply[(s.columnAt + port) * R + w.row] += 1.0;
        }
        for (int l = 0; l < L; ++l) column (reply + (a.nodes[(size_t) (s.firstNode + l)].column + 1) * R, c.given + D + l, 1.0);
        for (int x = 0; x < D; ++x) column (reply + (s.columnAt + x) * R, c.given + x, 1.0);
        if (part == nullptr) continue;
        const auto source = [&] (int at) { return f[a.sources + at] - (1.0 - a.share) * delta[at]; };
        for (int x = 0; x < s.knowns; ++x) column (part, x, source ((int) (std::find (a.knownNodes.begin(), a.knownNodes.end(), c.knownNodes[(size_t) x]) - a.knownNodes.begin())));
        for (int x = 0; x < s.states; ++x) column (part, c.knowns + c.inputs + x, source (a.given + s.stateAt + x));
    }

    constexpr int kMost = 8;
    struct Row { int column, count, first; int row[kMost]; double slope[kMost]; } rows[2 * kMaxNodes + kMaxCurrents];
    int left = 0;
    for (int n = 0; n < a.usedNodes; ++n)
    {
        const Between& x = a.nodes[(size_t) n];
        if (! a.stages[(size_t) x.stage].on) continue;
        Row& v = rows[left++]; v.column = x.column; v.count = 1; v.row[0] = x.row; v.slope[0] = 1.0;
        Row& i = rows[left++]; i.column = x.column + 1; i.count = 0;
        for (int w = x.firstWire; w >= 0; w = a.wires[(size_t) w].next)
            if (const Wire& y = a.wires[(size_t) w]; y.stage < used_ && i.count < kMost) { i.row[i.count] = y.row; i.slope[i.count++] = y.scale; }
        if (i.count == 0) --left;                            // nobody who plays draws from this node
    }
    for (const Device4& d : a.devices)
    {
        if (d.stage >= used_ || ! a.stages[(size_t) d.stage].on) continue;
        const SlopeList list = slopesOf (d.kind == DeviceKind::triode, d.kind == DeviceKind::pentode, d.controls);
        for (int w = 0; w < list.count; ++w)
        {
            const Slopes& y = list.first[w]; Row& t = rows[left++];
            t.column = d.column + y.current; t.count = y.count;
            for (int z = 0; z < y.count; ++z) { t.row[z] = d.row + y.control + z; t.slope[z] = f[a.used + d.slope + 4 * (y.slope + z)]; }
        }
    }
    while (left > 0)
    {
        int best = 0; double most = -1.0;
        for (int x = 0; x < left; ++x)
        {
            const Row& t = rows[x]; double y = 1.0;
            for (int z = 0; z < t.count; ++z) y -= t.slope[z] * reply[t.column * R + t.row[z]];
            if (std::abs (y) > most) { most = std::abs (y); best = x; }
        }
        const Row t = rows[best]; rows[best] = rows[--left];
        renewFromNothing (reply, R, a.columns, t.column, t.row, t.slope, t.count);
    }
    float* const to = a.matrices.data() + a.reply;
    for (int x = 0; x < R * a.columns; ++x) to[x] = (float) reply[x];
    a.rough = false; a.renewals = 0;
}

// Where everything stands if all currents go along their tangents.
void Network::restate() noexcept
{
    Whole& a = whole_;
    double* const f = a.field.data(); double* const e = f + a.e;
    double part[kMaxAllRows], y[kMaxRows], rest[kMaxSlots];
    answerFromNothing (part);
    std::fill_n (rest, a.slots, 0.0);
    for (int k = 0; k < used_; ++k)
    {
        const Stage& s = a.stages[(size_t) k];
        if (! s.on) continue;
        alongTangents (s, f + a.used, part + s.rowAt + s.inputs + s.loads, y);
        for (int x = 0; x < s.devicePorts; ++x) { const int slot = a.slotOf[(size_t) (s.columnAt + x)]; rest[slot] = y[x] + f[a.line + slot]; }
    }
    for (int n = 0; n < a.usedNodes; ++n)
    {
        const Between& x = a.nodes[(size_t) n];
        if (! a.stages[(size_t) x.stage].on) { rest[x.voltSlot] = part[x.row]; continue; } // its column still moves what hangs on it
        rest[x.voltSlot] = part[x.row];
        for (int w = x.firstWire; w >= 0; w = a.wires[(size_t) w].next) if (const Wire& z = a.wires[(size_t) w]; z.stage < used_) rest[x.ampSlot] += z.scale * part[z.row];
    }
    std::copy_n (part, a.rows, e);
    for (int c = 0; c < a.columns; ++c) simd::add (e, f + a.work + c * a.rows, rest[a.slotOf[(size_t) c]], 0, a.rows);
}

// To stages with new matrices, or from the start.
void Network::attend() noexcept
{
    Whole& a = whole_;
    a.attention = a.due = a.dueOthers = false; a.age = 0;
    const bool all = ! a.up;
    if (all) takeOver();
    for (int k = 0; k < used_; ++k)
    {
        Stage& s = a.stages[(size_t) k];
        if (! s.fresh) load (k);
        for (int j = 0; j < s.inputs; ++j) { const Link& x = links_[(size_t) (clusters_[(size_t) k].firstLink + j)]; Wire& w = a.wires[(size_t) (s.firstWire + j)]; w.scale = x.scale; w.offset = x.offset; }
    }
    // Where the last step ended: open() will bring in what the memory has done since.
    std::fill_n (a.matrices.data() + a.delta, a.given, 0.0f);
    a.share = 0.0;
    restate();
    a.share = 1.0; a.drifted = false;
    if (! all) return;
    double* const f = a.field.data();
    std::copy_n (f + a.line, a.slots, f + a.lineBefore); std::fill_n (f + a.bend, a.slots, 0.0); std::copy_n (f + a.e, a.rows, f + a.before);
}

void Network::takeOver() noexcept
{
    Whole& a = whole_;
    double* const f = a.field.data(); double* const amps = f + a.sources + a.given + a.states;
    std::fill_n (a.matrices.data() + a.rest, a.slots, 0.0f); std::fill_n (a.matrices.data() + a.delta, a.given + a.states + a.slots, 0.0f);
    // Also of stages that are not played: nobody works these out for them, and what stood there would be added again in every step.
    for (int at : { a.moves, a.step, a.drift }) std::fill_n (a.matrices.data() + at, a.rows, 0.0f);
    std::fill_n (a.matrices.data() + a.next, a.states, 0.0f); std::fill_n (f + a.change, a.rows, 0.0);
    a.full = true; a.drifted = false;
    for (size_t x = 0; x < a.knownNodes.size(); ++x) f[a.sources + (int) x] = v_[(size_t) a.knownNodes[x]];
    a.usedTriodes = a.usedPentodes = a.usedNodes = 0;
    int triodes = 0, pentodes = 0;
    for (int k = 0; k < used_; ++k)
    {
        Stage& s = a.stages[(size_t) k]; Cluster& c = clusters_[(size_t) k];
        triodes += (int) c.triodes.size(); pentodes += (int) c.pentodes.size(); a.usedNodes += s.loads; s.looks = 0;
        std::copy_n (c.state(), s.states + s.probes, f + a.sources + a.given + s.stateAt);
        const double* y = c.at (c.slopesAt);
        for (int x = s.firstDevice; x < s.firstDevice + s.devices; ++x)
        {
            const Device4& d = a.devices[(size_t) x];
            const SlopeList list = slopesOf (d.kind == DeviceKind::triode, d.kind == DeviceKind::pentode, d.controls);
            for (int z = 0; z < slopesIn ((int) d.kind); ++z) { f[a.used + d.slope + 4 * z] = y[z]; f[a.band + d.slope + 4 * z] = kBand * (std::abs (y[z]) + f[a.floor + d.slope + 4 * z]); }
            for (int w = 0; w < list.count; ++w)
            {
                const Slopes& t = list.first[w]; const int slot = d.slot + t.current * (d.other < 0 ? 4 : 1);
                double line = amps[slot] = c.i()[d.port + t.current];
                for (int z = 0; z < t.count; ++z) line -= y[t.slope + z] * c.e()[d.port + t.control + z];
                f[a.line + slot] = line;
            }
            if (d.other >= 0 && d.controls == 2) f[a.line + d.slot + 1] = 0.0;
            y += d.kind == DeviceKind::pentode ? 8 : 4;
        }
    }
    a.usedTriodes = simd::padded (triodes) / 4; a.usedPentodes = simd::padded (pentodes) / 4;
    for (size_t k = (size_t) used_; k < a.stages.size(); ++k) // clusters that are not played draw nothing
    {
        Stage& s = a.stages[k];
        for (int x = s.firstDevice; x < s.firstDevice + s.devices; ++x) { const Device4& d = a.devices[(size_t) x]; if (d.kind == DeviceKind::triode) a.triodes[(size_t) d.slot / 8].parallel[d.slot % 4] = 0.0; if (d.kind == DeviceKind::pentode) a.pentodes[(size_t) (d.slot - a.firstPentode) / 12].parallel[d.slot % 4] = 0.0; }
        s.fresh = false;
        std::fill_n (f + a.e + s.rowAt, s.size, 0.0);
    }
    // The products of the stages that are played, by number of vectors. No memory is asked for.
    for (Jobs* jobs : { &a.controlJobs, &a.replyJobs, &a.tubeJobs, &a.memoryJobs, &a.supplyJobs })
    {
        jobs->list.clear(); jobs->from.fill (0);
        for (const Job& x : jobs->all) if (x.firstStage < used_) jobs->list.push_back (x);
        for (const Job& x : jobs->list) ++jobs->from[(size_t) x.vectors];
        int from = 0;
        for (auto& x : jobs->from) { const int number = x; x = from; from += number; }
    }
    a.held = 0; a.share = 1.0; a.begun = a.refined = a.charged = false;
    a.up = true;
}

void Network::handOver (bool begun) noexcept
{
    Whole& a = whole_;
    double* const f = a.field.data(); const double* const amps = f + a.sources + a.given + a.states;
    const double* const rows = f + (begun ? a.before : a.e);
    const auto drawn = [&] (const Between& x) { double y = 0.0; for (int w = x.firstWire; w >= 0; w = a.wires[(size_t) w].next) if (const Wire& z = a.wires[(size_t) w]; z.stage < used_) y += z.scale * rows[z.row]; return y; };
    for (int k = 0; k < used_; ++k)
    {
        Stage& s = a.stages[(size_t) k]; Cluster& c = clusters_[(size_t) k];
        const int M = s.inputs, L = s.loads, D = s.devicePorts;
        double* const i = c.i(); double* const e = c.e(); const double* const mine = rows + s.rowAt;
        std::fill_n (i, c.portRows + c.controlRows, 0.0);
        std::copy_n (mine + M + L, D, e); std::copy_n (mine + M, L, e + D);
        double* y = c.at (c.slopesAt);
        for (int x = s.firstDevice; x < s.firstDevice + s.devices; ++x)
        {
            const Device4& d = a.devices[(size_t) x];
            for (int z = 0; z < slopesIn ((int) d.kind); ++z) y[z] = f[a.used + d.slope + 4 * z];
            const SlopeList list = slopesOf (d.kind == DeviceKind::triode, d.kind == DeviceKind::pentode, d.controls);
            for (int w = 0; w < list.count; ++w)
            {
                const Slopes& t = list.first[w]; const int slot = d.slot + t.current * (d.other < 0 ? 4 : 1);
                double flow = begun ? f[a.lineBefore + slot] : amps[slot];
                for (int z = 0; z < t.count && begun; ++z) flow += y[t.slope + z] * e[d.port + t.control + z];
                i[d.port + t.current] = flow;
            }
            y += d.kind == DeviceKind::pentode ? 8 : 4;
        }
        for (int l = 0; l < L; ++l) { y[l] = 0.0; i[D + l] = drawn (a.nodes[(size_t) (s.firstNode + l)]); }
        std::copy_n (f + a.sources + a.given + s.stateAt, s.states + s.probes, c.state());
        const auto& inputs = plan_->clusters[(size_t) k].inputs;
        for (int j = 0; j < c.inputs; ++j)
        {
            // Every input hangs on a node between two stages, also one that only passes.
            const auto& in = inputs[(size_t) j]; const auto& owner = plan_->clusters[(size_t) in.owner];
            Link& x = links_[(size_t) (c.firstLink + j)];
            x.volts = c.inputVolts()[j] = x.scale * rows[a.nodes[(size_t) (a.stages[(size_t) in.owner].firstNode + owner.loads[(size_t) in.load].port - (owner.numPorts() - owner.loadPorts))].row] + x.offset;
            x.carry = 0.0;
            if (j >= M) continue;
            // Alone, a cluster counts at its inputs only what linear parts draw.
            e[c.ports + j] = mine[j]; for (int port : in.grids) e[c.ports + j] -= i[port];
        }
        const double* const currents = c.at (c.controlAt) + c.given * c.controlRows; double* const part = c.at (c.partAt);
        for (int r = 0; r < c.controlRows; ++r) { part[r] = e[r]; for (int x = 0; x < c.ports; ++x) part[r] -= currents[x * c.controlRows + r] * i[x]; }
        std::fill_n (c.at (c.extraAt), c.portRows, 0.0); std::fill_n (c.at (c.earlierAt), c.portRows, 0.0);
        c.stale = true;
        if (s.fresh) c.resync = false;
    }
    a.up = false;
}
} // namespace mr::amp
