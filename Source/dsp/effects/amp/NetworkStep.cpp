// The running network: one step of all clusters together. See Network.h for the method,
// Network::Whole for where everything lies and NetworkWhole.cpp for how it gets there.
#include "NetworkNumbers.h"

#include <bit>
#include <cstring>

namespace mr::amp
{
namespace
{
using simd::Eight; using simd::Four;

constexpr double kRough = 0.05;                              // a smaller number to divide by costs too many digits
constexpr double kSame = 0.3;                                // of its band: so far a slope may move and still count as the same
constexpr float kLost = 200.0f;                              // times its limit: a step this large leaves the common way, see repair()
constexpr double kFound = 20.0;                              // the same at the end of refine(): the next look at all tubes does the rest
constexpr int kMaxRounds = 20, kMaxLooks = 14;               // of quick tries, see repair()

// Is a step below so many times its limit at every control?
MR_AMP_INLINE bool within (const float* step, const float* limit, int rows, float times) noexcept
{
    bool yes = true;
    for (int k = 0; k < rows; ++k) yes = yes && std::abs (step[k] * limit[k]) < times;
    return yes; // no also for what is not a number
}

// Products with `Vectors` times eight rows, two columns at a time.
template <int Vectors, typename Job>
MR_AMP_KERNEL void runJobs (const Job* job, const Job* end, float* f, const float* x, const int* index) noexcept
{
    for (; job != end; ++job)
    {
        const float* m = f + job->matrix; const int* at = index + job->index; const std::ptrdiff_t stride = job->stride; float* const y = f + job->to;
        Eight s[Vectors], t[Vectors];
        for (int k = 0; k < Vectors; ++k) s[k] = t[k] = Eight::all (0.0f);
        for (int n = job->pairs; n > 0; --n, m += 2 * stride, at += 2)
        {
            const Eight a = Eight::each (x + at[0]), b = Eight::each (x + at[1]);
            for (int k = 0; k < Vectors; ++k) { s[k] = plusProduct (s[k], Eight::load (m + 8 * k), a); t[k] = plusProduct (t[k], Eight::load (m + stride + 8 * k), b); }
        }
        for (int k = 0; k < Vectors; ++k) plus (s[k], t[k]).store (y + 8 * k);
    }
}
template <typename Jobs>
MR_AMP_INLINE void run (const Jobs& jobs, float* f, const float* x, const int* index) noexcept
{
    const auto* const list = jobs.list.data(); const int* const from = jobs.from.data();
    if (from[2] > from[1]) runJobs<1> (list + from[1], list + from[2], f, x, index);
    if (from[3] > from[2]) runJobs<2> (list + from[2], list + from[3], f, x, index);
    if (from[4] > from[3]) runJobs<3> (list + from[3], list + from[4], f, x, index);
    if (from[5] > from[4]) runJobs<4> (list + from[4], list + from[5], f, x, index);
    if (from[6] > from[5]) runJobs<5> (list + from[5], list + from[6], f, x, index);
    if (from[7] > from[6]) runJobs<6> (list + from[6], list + from[7], f, x, index);
}
} // namespace

// What memory and supplies did since the last step, and what the tubes are expected to do off
// their tangents: that has been a straight line for a while.
void Network::open() noexcept
{
    Whole& a = whole_;
    double* const f = a.field.data(); double* const e = f + a.e; double* const change = f + a.change;
    float* const g = a.matrices.data(); float* const rest = g + a.rest; float* const delta = g + a.delta;
    double* const sources = f + a.sources; const double* const volts = v_.data();
    {
        const int* const nodes = a.knownNodes.data(); const int count = (int) a.knownNodes.size();
        for (int k = 0; k < count; ++k) { const double y = volts[nodes[k]]; delta[k] = (float) (y - sources[k]); sources[k] = y; }
    }
    run (a.controlJobs, g, delta, a.index.data());
    if (a.drifted) { a.drifted = false; for (int k = 0; k < a.rows; k += 8) plus (Eight::load (g + a.moves + k), Eight::load (g + a.drift + k)).store (g + a.moves + k); }
    {
        double* const before = f + a.before; const float* const moves = g + a.moves; const int rows = a.rows;
        for (int k = 0; k < rows; k += 8)
        {
            const Eight moved = Eight::load (moves + k); const Four x = first (moved), y = second (moved), u = Four::load (e + k), w = Four::load (e + k + 4);
            u.store (before + k); w.store (before + k + 4); x.store (change + k); y.store (change + k + 4); plus (u, x).store (e + k); plus (w, y).store (e + k + 4);
        }
    }
    double* const line = f + a.line; double* const lineBefore = f + a.lineBefore; double* const bend = f + a.bend; const double* const used = f + a.used;
    const auto ahead = [&] (int slot) // the bend of the tangents that this step is expected to bring
    {
        const Four y = Four::load (line + slot), moved = minus (y, Four::load (lineBefore + slot)), more = minus (plus (moved, moved), Four::load (bend + slot));
        moved.store (bend + slot); y.store (lineBefore + slot); plus (y, more).store (line + slot);
        return more;
    };
    const auto slope = [&] (int at) { return Four::load (used + at); };
    const int triodes = a.usedTriodes, pentodes = a.usedPentodes;
    for (int k = 0; k < triodes; ++k)
    {
        const int* const rows = a.triodeRows.data() + 8 * k; const int at = 12 * k, slot = 8 * k;
        const Four p = simd::pick (change, rows), grid = simd::pick (change, rows + 4);
        simd::storeFloats (plusProduct (plusProduct (ahead (slot), slope (at), p), slope (at + 4), grid), rest + slot);
        simd::storeFloats (plusProduct (ahead (slot + 4), slope (at + 8), grid), rest + slot + 4);
    }
    for (int k = 0; k < pentodes; ++k)
    {
        const int* const rows = a.pentodeRows.data() + 12 * k; const int at = a.pentodeSlopes + 28 * k, slot = a.firstPentode + 12 * k;
        const Four p = simd::pick (change, rows), s = simd::pick (change, rows + 4), grid = simd::pick (change, rows + 8);
        simd::storeFloats (plusProduct (plusProduct (plusProduct (ahead (slot), slope (at), p), slope (at + 4), s), slope (at + 8), grid), rest + slot);
        simd::storeFloats (plusProduct (plusProduct (plusProduct (ahead (slot + 4), slope (at + 16), p), slope (at + 20), s), slope (at + 24), grid), rest + slot + 4);
        simd::storeFloats (plusProduct (ahead (slot + 8), slope (at + 12), grid), rest + slot + 8);
    }
    if (a.firstNode > a.firstOther)
    {
        for (int slot = a.firstOther; slot < a.firstNode; slot += 4) simd::storeFloats (ahead (slot), rest + slot);
        for (const Device4& d : a.devices) if (d.other >= 0 && d.stage < used_) for (int x = 0; x < d.controls; ++x) rest[d.slot] += (float) (used[d.slope + 4 * x] * change[d.row + x]);
    }
    // Between the stages: a node is ahead of the inputs that hang on it, and what they draw ahead of what it gives.
    const Between* const nodes = a.nodes.data(); const Wire* const wires = a.wires.data();
    for (int n = 0; n < a.usedNodes; ++n)
    {
        const Between& x = nodes[n];
        double y = 0.0; for (int w = x.firstWire; w >= 0; w = wires[w].next) if (wires[w].stage < used_) y += wires[w].scale * change[wires[w].row];
        rest[x.voltSlot] = (float) change[x.row]; rest[x.ampSlot] = (float) y;
    }
}

// Looks at the tubes of all stages. What their currents lack goes to `rest`.
void Network::look() noexcept
{
    Whole& a = whole_;
    double* const f = a.field.data(); const double* const e = f + a.e; float* const rest = a.matrices.data() + a.rest;
    double* const line = f + a.line; const double* const used = f + a.used; const double* const band = f + a.band; double* const found = f + a.found;
    const auto lack = [&] (int slot, Four current) { simd::storeFloats (minus (current, Four::load (line + slot)), rest + slot); current.store (line + slot); };
    const auto slope = [&] (int at) { return Four::load (used + at); };
    const auto keep = [&] (int at, Four y) { y.store (found + at); return below (simd::magnitude (minus (y, Four::load (used + at))), Four::load (band + at)); };
    int due = 0;
    const int triodes = a.usedTriodes, pentodes = a.usedPentodes;
    TubeRow row;
    for (int k = 0; k < triodes; ++k) { const int* const rows = a.triodeRows.data() + 8 * k; auto& x = row.triodes[k]; x.vp = simd::pick (e, rows); x.vg = simd::pick (e, rows + 4); }
    for (int k = 0; k < pentodes; ++k) { const int* const rows = a.pentodeRows.data() + 12 * k; auto& x = row.pentodes[k]; x.vp = simd::pick (e, rows); x.vs = simd::pick (e, rows + 4); x.vg = simd::pick (e, rows + 8); }
    Four screens[TubeRow::kMost]; for (int k = 0; k < pentodes; ++k) screens[k] = row.pentodes[k].vs; // look() limits them
    row.look (a.triodes.data(), triodes, a.pentodes.data(), pentodes);
    for (int k = 0; k < triodes; ++k)
    {
        const int at = 12 * k, slot = 8 * k;
        const Four p = row.triodes[k].vp, g = row.triodes[k].vg;
        const auto y = TubeRow::valuesOf (row.triodes[k], a.triodes.data()[k]);
        lack (slot, minusProduct (minusProduct (y.i, slope (at), p), slope (at + 4), g));
        lack (slot + 4, minusProduct (y.ig, slope (at + 8), g));
        due |= a.dueTriodes.data()[k] = 15 ^ bits (both (both (keep (at, y.gp), keep (at + 4, y.gm)), keep (at + 8, y.gg)));
    }
    for (int k = 0; k < pentodes; ++k)
    {
        const int at = a.pentodeSlopes + 28 * k, slot = a.firstPentode + 12 * k;
        const Four p = row.pentodes[k].vp, s = screens[k], g = row.pentodes[k].vg;
        const auto y = TubeRow::valuesOf (row.pentodes[k], a.pentodes.data()[k]);
        lack (slot, minusProduct (minusProduct (minusProduct (y.i, slope (at), p), slope (at + 4), s), slope (at + 8), g));
        lack (slot + 4, minusProduct (minusProduct (minusProduct (y.is, slope (at + 16), p), slope (at + 20), s), slope (at + 24), g));
        lack (slot + 8, minusProduct (y.ig, slope (at + 12), g));
        due |= a.duePentodes.data()[k] = 15 ^ bits (both (both (both (keep (at, y.gp), keep (at + 4, y.gs)), both (keep (at + 8, y.gm), keep (at + 12, y.gg))), both (both (keep (at + 16, y.sp), keep (at + 20, y.ss)), keep (at + 24, y.sm))));
    }
    a.due = due != 0;
    if (a.firstNode > a.firstOther) for (int k = 0; k < used_; ++k) if (a.stages.data()[k].others && lookAtOthers (k)) a.held |= 1ull << k;
    stats_.solutions += used_;
}

bool Network::lookAtOthers (int k) noexcept
{
    Whole& a = whole_; const Stage& s = a.stages[(size_t) k]; auto& others = clusters_[(size_t) k].others;
    double* const f = a.field.data(); const double* const e = f + a.e; float* const rest = a.matrices.data() + a.rest;
    bool held = false;
    for (int n = s.firstDevice; n < s.firstDevice + s.devices; ++n)
    {
        const Device4& d = a.devices[(size_t) n];
        if (d.other < 0) continue;
        double i, g, h;
        held = otherDevice (others[(size_t) d.other], e + d.row - d.port, false, i, g, h) || held;
        const double* const used = f + a.used + d.slope; double* const found = f + a.found + d.slope; const double* const band = f + a.band + d.slope;
        double y = i - used[0] * e[d.row];
        if (d.controls == 2) { y -= used[4] * e[d.row + 1]; rest[d.slot + 1] = 0.0f; f[a.line + d.slot + 1] = 0.0; }
        rest[d.slot] = (float) (y - f[a.line + d.slot]); f[a.line + d.slot] = y;
        found[0] = g; found[4] = h;
        if (! (std::abs (g - used[0]) < band[0]) || ! (std::abs (h - used[4]) < band[4])) a.due = a.dueOthers = true;
    }
    return held;
}

// Everything answers to what `rest` holds; without `Nodes` the nodes were right already. Tells
// whether that moved every control by less than it may; `step` keeps the moves.
template <bool Nodes>
bool Network::settle() noexcept
{
    Whole& a = whole_;
    double* const e = a.field.data() + a.e; float* const g = a.matrices.data(); const float* const step = g + a.step; const float* const limit = g + a.limit;
    run (Nodes ? a.replyJobs : a.tubeJobs, g, g + a.rest, a.index.data());
    bool small = true;
    const Eight one = Eight::all (1.0f);
    for (int k = 0, rows = a.rows - 8; k < rows; k += 8)
    {
        const Eight moved = Eight::load (step + k);
        small = allWithin (times (moved, Eight::load (limit + k)), one) && small;
        plus (Four::load (e + k), first (moved)).store (e + k); plus (Four::load (e + k + 4), second (moved)).store (e + k + 4);
    }
    return small && a.held == 0;
}

// A step was too large for the tangents. Mostly it was not by much: the slopes are known now,
// and the correction of the correction will be small after another look at all tubes. Stages
// that are far off find their own way first.
bool Network::repair() noexcept
{
    Whole& a = whole_;
    const float* const step = a.matrices.data() + a.step; const float* const limit = a.matrices.data() + a.limit;
    for (int looks = 1; looks < kMaxLooks; ++looks)
    {
        unsigned long long lost = a.held;
        for (int k = 0; k < used_; ++k)
        {
            const Stage& s = a.stages.data()[k];
            if (s.on && ! within (step + s.rowAt, limit + s.rowAt, s.size, kLost)) lost |= 1ull << k;
        }
        a.held = 0;
        for (; lost != 0; lost &= lost - 1) { a.refined = true; if (! refine (std::countr_zero (lost))) return false; }
        if (a.due) renewDue();
        look();
        if (settle<false>()) return true;
    }
    return false;
}

// The end of a step: currents, the next states, and what others read.
void Network::close (bool account) noexcept
{
    Whole& a = whole_;
    double* const f = a.field.data(); const double* const e = f + a.e; double* const sources = f + a.sources; double* const amps = sources + a.given + a.states;
    float* const g = a.matrices.data(); float* const delta = g + a.delta; float* const flows = delta + a.given + a.states;
    const double* const line = f + a.line; const double* const used = f + a.used; const int* const index = a.index.data();
    const auto slope = [&] (int at) { return Four::load (used + at); };
    const auto flow = [&] (int slot, Four y) { simd::storeFloats (minus (y, Four::load (amps + slot)), flows + slot); y.store (amps + slot); };
    const int triodes = a.usedTriodes, pentodes = a.usedPentodes;
    for (int k = 0; k < triodes; ++k)
    {
        const int* const rows = a.triodeRows.data() + 8 * k; const int at = 12 * k, slot = 8 * k;
        const Four p = simd::pick (e, rows), grid = simd::pick (e, rows + 4);
        flow (slot, plusProduct (plusProduct (Four::load (line + slot), slope (at), p), slope (at + 4), grid));
        flow (slot + 4, plusProduct (Four::load (line + slot + 4), slope (at + 8), grid));
    }
    for (int k = 0; k < pentodes; ++k)
    {
        const int* const rows = a.pentodeRows.data() + 12 * k; const int at = a.pentodeSlopes + 28 * k, slot = a.firstPentode + 12 * k;
        const Four p = simd::pick (e, rows), s = simd::pick (e, rows + 4), grid = simd::pick (e, rows + 8);
        flow (slot, plusProduct (plusProduct (plusProduct (Four::load (line + slot), slope (at), p), slope (at + 4), s), slope (at + 8), grid));
        flow (slot + 4, plusProduct (plusProduct (plusProduct (Four::load (line + slot + 4), slope (at + 16), p), slope (at + 20), s), slope (at + 24), grid));
        flow (slot + 8, plusProduct (Four::load (line + slot + 8), slope (at + 12), grid));
    }
    if (a.firstNode > a.firstOther)
        for (const Device4& d : a.devices)
            if (d.other >= 0) { double y = line[d.slot]; for (int x = 0; x < d.controls; ++x) { y += used[d.slope + 4 * x] * e[d.row + x]; } flows[d.slot] = (float) (y - amps[d.slot]); amps[d.slot] = y; }
    const int count = used_;
    double* const volts = v_.data(); const Between* const nodes = a.nodes.data(); const Wire* const wires = a.wires.data();
    for (int n = 0; n < a.usedNodes; ++n)
    {
        const Between& x = nodes[n]; const double w = e[x.row];
        double y = 0.0;
        volts[x.node] = w;
        for (int k = x.firstWire; k >= 0; k = wires[k].next) { const Wire& z = wires[k]; const double v = z.scale * w + z.offset; if (z.stage < count) y += z.scale * e[z.row]; volts[z.node] = v; delta[z.given] = (float) (v - sources[z.given]); sources[z.given] = v; }
        flows[x.ampSlot] = (float) (y - amps[x.ampSlot]); amps[x.ampSlot] = y;
    }
    if (account)
    {
        float* const all = g + a.all;
        for (int x = 0, some = a.given + a.states + a.slots; x < some; x += 4) simd::storeFloats (Four::load (sources + x), all + x);
        run (a.supplyJobs, g, all, index);
        std::fill (drawn_.begin(), drawn_.end(), 0.0);
        for (int k = 0; k < count; ++k) { const int* const supplies = plan_->clusters.data()[k].supplies.data(); for (int x = 0; x < a.stages.data()[k].supplies; ++x) drawn_.data()[supplies[x]] += g[a.drawn + 16 * k + x]; }
    }
    ++a.age;
    if (a.full || ++a.changes >= (a.soon ? kSoon : kFull)) remember();
    else
    {
        run (a.memoryJobs, g, delta, index);
        double* const now = sources + a.given; const float* const next = g + a.next; float* const changes = delta + a.given;
        for (int k = 0; k < a.states; k += 8)
        {
            const Eight y = Eight::load (next + k);
            y.store (changes + k); plus (Four::load (now + k), first (y)).store (now + k); plus (Four::load (now + k + 4), second (y)).store (now + k + 4);
        }
    }
    for (int k = 0; k < count; ++k)
        if (const Stage& s = a.stages.data()[k]; s.probes > 0) { const int* const probes = plan_->clusters.data()[k].probes.data(); for (int x = 0; x < s.probes; ++x) volts[probes[x]] = sources[a.given + s.stateAt + s.states + x]; }
}

// The voltages as they follow from memory and currents, and by how much those that are there
// have drifted away from them.
MR_AMP_OUTSIDE void Network::measureDrift() noexcept
{
    Whole& a = whole_;
    const double* const f = a.field.data(); const double* const e = f + a.e; const double* const sources = f + a.sources; float* const drift = a.matrices.data() + a.drift;
    const Between* const nodes = a.nodes.data(); const Wire* const wires = a.wires.data();
    for (int k = 0; k < used_; ++k)
    {
        const Stage& s = a.stages.data()[k]; const Cluster& c = clusters_.data()[k];
        const int M = s.inputs, L = s.loads, D = s.devicePorts;
        const double* const mine = e + s.rowAt; float* const lost = drift + s.rowAt;
        if (! s.on) { std::fill_n (lost, s.size, 0.0f); continue; }
        double given[2 * kMaxRows], currents[kMaxRows], full[kMaxRows];
        for (int x = 0; x < c.knowns; ++x) given[x] = v_.data()[c.knownNodes.data()[x]];
        for (int x = 0; x < c.inputs; ++x) { const Wire& w = wires[s.firstWire + x]; given[c.knowns + x] = x < M ? w.scale * e[nodes[w.between].row] + w.offset : 0.0; } // the others only pass
        std::copy_n (sources + a.given + s.stateAt, s.states, given + c.knowns + c.inputs);
        alongTangents (s, f + a.used, mine + M + L, currents);
        for (int x = 0; x < D; ++x) currents[x] += f[a.line + a.slotOf.data()[s.columnAt + x]];
        for (int l = 0; l < L; ++l) { double y = 0.0; for (int w = nodes[s.firstNode + l].firstWire; w >= 0; w = wires[w].next) if (wires[w].stage < used_) y += wires[w].scale * e[wires[w].row]; currents[D + l] = y; }
        const double* const control = c.at (c.controlAt);    // its rows: devices, loads, inputs
        simd::productAny<false> (full, nullptr, { control, given, c.given }, c.controlRows, c.controlRows);
        simd::productAny<true> (full, full, { control + c.given * c.controlRows, currents, c.ports }, c.controlRows, c.controlRows);
        for (int x = 0; x < D; ++x) lost[M + L + x] = (float) (full[x] - mine[M + L + x]);
        for (int x = 0; x < L; ++x) lost[M + x] = (float) (full[D + x] - mine[M + x]);
        for (int x = 0; x < M; ++x) { double y = full[D + L + x]; for (int port : plan_->clusters.data()[k].inputs.data()[x].grids) y += currents[port]; lost[x] = (float) (y - mine[x]); }
    }
}

// The next states from the present ones, and not from how everything has changed. What the
// voltages have lost meanwhile goes into the next step.
MR_AMP_OUTSIDE void Network::remember() noexcept
{
    Whole& a = whole_;
    a.full = a.soon = false; a.drifted = true; a.changes = 0;
    measureDrift();
    double* const sources = a.field.data() + a.sources; const double* const amps = sources + a.given + a.states; float* const delta = a.matrices.data() + a.delta;
    for (int k = 0; k < used_; ++k)
    {
        const Stage& s = a.stages.data()[k]; Cluster& c = clusters_.data()[k];
        double* const now = sources + a.given + s.stateAt; float* const changes = delta + a.given + s.stateAt;
        if (! s.on) { std::fill_n (changes, s.memoryRows, 0.0f); continue; }
        double given[2 * kMaxRows], currents[kMaxRows], next[kMaxRows];
        for (int x = 0; x < c.knowns; ++x) given[x] = v_.data()[c.knownNodes.data()[x]];
        for (int x = 0; x < c.inputs; ++x) given[c.knowns + x] = x < s.inputs ? sources[a.wires.data()[s.firstWire + x].given] : 0.0; // the others only pass
        std::copy_n (now, s.states, given + c.knowns + c.inputs);
        for (int x = 0; x < s.devicePorts; ++x) currents[x] = amps[a.slotOf.data()[s.columnAt + x]];
        for (int x = 0; x < s.loads; ++x) currents[s.devicePorts + x] = amps[a.nodes.data()[s.firstNode + x].ampSlot];
        c.memoryProduct (next, c.at (c.memoryAt), given, c.given, c.at (c.memoryAt) + c.given * c.memoryRows, currents, c.ports);
        for (int x = 0; x < s.states + s.probes; ++x) { changes[x] = (float) (next[x] - now[x]); now[x] = next[x]; }
    }
}

void Network::stepTogether (bool account) noexcept
{
    Whole& a = whole_;
    if (a.attention || ! a.up || a.age >= kRestate) attend();
    a.begun = true;
    open();
    settle<true>();
    look();
    if (! settle<false>() && ! repair() && ! walk()) { ++stats_.alone; handOver (true); stepSingly (account); return; }
    if (a.refined) a.soon = true;                            // floats lose more in such a step
    close (account);
    a.begun = false;
    if (gridCharge_ != 1.0 || a.charged) chargeGrids();
    if (a.refined)
    {
        // How the currents left their tangents says little after many looks.
        a.refined = false;
        double* const f = a.field.data();
        for (int k = 0; k < used_; ++k)
        {
            Stage& s = a.stages[(size_t) k];
            if (s.looks == 0) continue;
            for (int x = s.columnAt; x < s.columnAt + s.devicePorts; ++x)
            {
                const int slot = a.slotOf[(size_t) x];
                f[a.bend + slot] = s.looks > 2 ? 0.0 : f[a.line + slot] - f[a.lineBefore + slot];
                if (s.looks > 2) f[a.lineBefore + slot] = f[a.line + slot];
            }
            s.looks = 0;
        }
    }
    if (a.due) renewDue();
}

// --- tangents ------------------------------------------------------------------------------------------
// Works the slopes found last of one current in, if they have left their band or with
// `every` if they differ. The current stays what it is.
bool Network::renewTangent (const Device4& d, int current, int control, int slope, int count, bool every) noexcept
{
    Whole& a = whole_; const Stage& s = a.stages.data()[d.stage];
    double* const f = a.field.data();
    double* const used = f + a.used + d.slope + 4 * slope; double* const band = f + a.band + d.slope + 4 * slope;
    const double* const found = f + a.found + d.slope + 4 * slope; const double* const floor = f + a.floor + d.slope + 4 * slope;
    bool left = false;
    for (int k = 0; k < count; ++k) left = left || (every ? found[4 * k] != used[4 * k] : ! (std::abs (found[4 * k] - used[4 * k]) < band[4 * k]));
    if (! left) return false;
    const double* const e = f + a.e + d.row + control; const double* const before = f + a.before + d.row + control;
    double moved[4], now = 0.0, then = 0.0;
    int rows[4];
    for (int k = 0; k < count; ++k)
    {
        moved[k] = found[4 * k] - used[4 * k]; now += moved[k] * e[k]; then += moved[k] * before[k]; rows[k] = d.row + control + k;
        used[4 * k] = found[4 * k]; band[4 * k] = kBand * (std::abs (found[4 * k]) + floor[4 * k]);
    }
    const int slot = d.slot + current * (d.other < 0 ? 4 : 1);
    f[a.line + slot] -= now; f[a.lineBefore + slot] -= then;
    if (s.looks == 0) f[a.bend + slot] -= now - then;
    if (renewWhole (a.matrices.data() + a.reply, a.rows, a.columns, d.column + current, rows, moved, count) < kRough) a.rough = true;
    ++stats_.factorisations; ++a.renewals;
    return true;
}

MR_AMP_OUTSIDE void Network::renewDevice (const Device4& d, bool every) noexcept
{
    const SlopeList list = slopesOf (d.kind == DeviceKind::triode, d.kind == DeviceKind::pentode, d.controls);
    for (int k = 0; k < list.count; ++k) { const Slopes& x = list.first[k]; renewTangent (d, x.current, x.control, x.slope, x.count, every); }
}

void Network::renewDue() noexcept
{
    Whole& a = whole_;
    a.due = false;
    const auto all = [&] (std::vector<int>& due, const std::vector<int>& devices, int count)
    {
        for (int k = 0; k < count; ++k)
            for (unsigned int lanes = (unsigned int) due.data()[k]; lanes != 0; lanes &= lanes - 1)
                if (const int which = devices.data()[4 * k + std::countr_zero (lanes)]; which >= 0) renewDevice (a.devices.data()[which], false);
    };
    all (a.dueTriodes, a.triodeDevice, a.usedTriodes); all (a.duePentodes, a.pentodeDevice, a.usedPentodes);
    if (a.dueOthers) { a.dueOthers = false; for (const Device4& d : a.devices) if (d.other >= 0 && d.stage < used_) renewDevice (d, false); }
    if (a.rough && a.begun) restate(); else if (a.rough || a.renewals > kMaxRenewals) answerFromNothing (nullptr);
}

// Currents along the tangents `of` for a change of the controls.
MR_AMP_OUTSIDE void Network::alongTangents (const Stage& s, const double* of, const double* change, double* y) const noexcept
{
    const Device4* const devices = whole_.devices.data() + s.firstDevice;
    for (int k = 0; k < s.devices; ++k)
    {
        const Device4& d = devices[k]; const double* const g = of + d.slope; const double* const u = change + d.port; double* const i = y + d.port;
        if (d.kind == DeviceKind::triode) { i[0] = g[0] * u[0] + g[4] * u[1]; i[1] = g[8] * u[1]; }
        else if (d.kind == DeviceKind::pentode) { i[0] = g[0] * u[0] + g[4] * u[1] + g[8] * u[2]; i[1] = g[16] * u[0] + g[20] * u[1] + g[24] * u[2]; i[2] = g[12] * u[2]; }
        else { i[0] = g[0] * u[0]; if (d.controls == 2) { i[0] += g[4] * u[1]; i[1] = 0.0; } }
    }
}

// More than the one small step just made (`step`): Newton for one stage alone, the others
// answering along their tangents. `reply` stays as it is meanwhile: with G the slopes found
// and J those in use, the surplus r of the currents beyond the tangents in use obeys
//     r = c + (G - J) (u + E r)
// where E is the part of `reply` that this stage has on itself. Where slopes have hardly
// changed, those in use do, and r is known at once: mostly one or two tubes remain to be
// solved for. When nothing moves any more, all rows get their share, and the tangents that
// are due follow.
bool Network::refine (int k) noexcept
{
    Whole& a = whole_; Stage& s = a.stages[(size_t) k]; Cluster& c = clusters_[(size_t) k];
    const int first = s.rowAt + s.inputs + s.loads, D = s.devicePorts;
    double* const f = a.field.data(); double* const e = f + a.e; double* const line = f + a.line; const int* const slots = a.slotOf.data() + s.columnAt; const float* const g = a.matrices.data();
    const Device4* const devices = a.devices.data() + s.firstDevice;
    const int triodes = (int) c.triodes.size(), pentodes = (int) c.pentodes.size();
    double flowing[kMaxRows], trial[kMaxRows], now[kMaxRows], found[kMaxSlopes]; // trial: where the tubes were looked at last
    if (D > kMaxLost) return false;
    for (int x = 0; x < D; ++x) { trial[x] = f[a.before + first + x]; now[x] = e[first + x]; }
    const auto own = [&] (int column) { return g + a.reply + (s.columnAt + column) * a.rows + first; };
    for (int round = 0; round < kMaxRounds; ++round)
    {
        // A plate conducts above its cathode and hardly below. Approach that bend from
        // above in steps, or the solution jumps to and fro across it.
        bool other = false;
        const auto hold = [&] (int plate) { const double was = trial[plate]; trial[plate] = now[plate]; if (was > 1.0 && now[plate] < 0.15 * was) { trial[plate] = 0.15 * was; other = true; } };
        // Going round in circles: meet half way now and then.
        if (round >= 6 && round % 3 == 0) { for (int x = 0; x < D; ++x) trial[x] = 0.5 * (now[x] + trial[x]); other = true; }
        else
        {
            int x = 0;
            for (int t = 0; t < triodes; ++t, x += 2) { hold (x); trial[x + 1] = now[x + 1]; }
            for (int t = 0; t < pentodes; ++t, x += 3) { hold (x); trial[x + 1] = now[x + 1]; trial[x + 2] = now[x + 2]; }
            for (; x < D; ++x) trial[x] = now[x];
        }
        ++stats_.solutions; ++s.looks;
        const bool held = lookAtDevices (c, trial, false, flowing, found) || other;

        double r[kMaxLost] {}, next[kMaxRows];
        struct Open { int row, control, count; double more[4], rest; } open[kMaxLost]; // still to be solved for
        int left = 0;
        const double* y = found;
        for (int x = 0; x < s.devices; ++x)
        {
            const Device4& d = devices[x]; const SlopeList list = slopesOf (d.kind == DeviceKind::triode, d.kind == DeviceKind::pentode, d.controls);
            for (int w = 0; w < list.count; ++w)
            {
                const Slopes& t = list.first[w]; const int row = d.port + t.current, at = d.slope + 4 * t.slope;
                bool near = true; for (int z = 0; z < t.count; ++z) near = near && std::abs (y[t.slope + z] - f[a.used + at + 4 * z]) < kSame * f[a.band + at + 4 * z];
                double c0 = flowing[row] - line[slots[row]];
                if (near) { for (int z = 0; z < t.count; ++z) c0 -= f[a.used + at + 4 * z] * trial[d.port + t.control + z]; r[row] = c0; continue; }
                Open& o = open[left++]; o.row = row; o.control = d.port + t.control; o.count = t.count;
                for (int z = 0; z < t.count; ++z) { o.more[z] = y[t.slope + z] - f[a.used + at + 4 * z]; c0 -= y[t.slope + z] * trial[o.control + z]; }
                o.rest = c0;
            }
            y += d.kind == DeviceKind::pentode ? 8 : 4;
        }
        std::copy_n (e + first, D, next);
        for (int p = 0; p < D; ++p) if (const double z = r[p]; z != 0.0) { const float* const x = own (p); for (int v = 0; v < D; ++v) next[v] += z * x[v]; }
        if (left > 0)
        {
            double system[kMaxLost][kMaxLost + 1];
            for (int x = 0; x < left; ++x)
            {
                const Open& o = open[x];
                for (int p = 0; p < left; ++p) { const float* const z = own (open[p].row) + o.control; double sum = x == p ? 1.0 : 0.0; for (int w = 0; w < o.count; ++w) sum -= o.more[w] * z[w]; system[x][p] = sum; }
                double sum = o.rest; for (int w = 0; w < o.count; ++w) sum += o.more[w] * next[o.control + w];
                system[x][left] = sum;
            }
            for (int p = 0; p < left; ++p)
            {
                int best = p; for (int x = p + 1; x < left; ++x) if (std::abs (system[x][p]) > std::abs (system[best][p])) best = x;
                if (best != p) std::swap_ranges (system[best] + p, system[best] + left + 1, system[p] + p);
                const double inverse = 1.0 / system[p][p];
                for (int x = p + 1; x < left; ++x) { const double z = system[x][p] * inverse; if (z != 0.0) for (int w = p + 1; w <= left; ++w) system[x][w] -= z * system[p][w]; }
            }
            double solved[kMaxLost];
            for (int p = left - 1; p >= 0; --p) { double z = system[p][left]; for (int w = p + 1; w < left; ++w) z -= system[p][w] * solved[w]; solved[p] = z / system[p][p]; }
            for (int p = 0; p < left; ++p) { const double z = r[open[p].row] = solved[p]; const float* const x = own (open[p].row); for (int v = 0; v < D; ++v) next[v] += z * x[v]; }
        }
        bool small = ! held, sane = true;
        for (int x = 0; x < D; ++x)
        {
            small = small && std::abs (next[x] - now[x]) * g[a.limit + first + x] < kFound;
            sane = sane && std::abs (next[x]) < 1.0e12;      // false also for what is not a number
        }
        if (! sane) return false;
        std::copy_n (next, D, now);
        if (! small) continue;
        alignas (32) float step[kMaxAllRows] {};
        for (int x = 0; x < D; ++x) { line[slots[x]] += r[x]; addShare (step, g + a.reply + (s.columnAt + x) * a.rows, r[x], a.rows); }
        for (int x = 0; x < a.rows - 8; ++x) e[x] += step[x];
        y = found;
        for (int x = 0; x < s.devices; ++x)
        {
            const Device4& d = devices[x]; const int count = slopesIn ((int) d.kind);
            for (int q = 0; q < count; ++q) f[a.found + d.slope + 4 * q] = y[q];
            y += d.kind == DeviceKind::pentode ? 8 : 4;
            renewDevice (d, false);
        }
        if (a.rough) restate();
        return true;
    }
    return false;
}

// For the few steps in which several tubes tip over at once and the quick tries go astray:
// back to the last solution, and from there to this one by bringing in the changes of memory
// and supplies bit by bit. Of several solutions this finds the one that the last step leads to.
bool Network::walk() noexcept
{
    ++stats_.walks;
    Whole& a = whole_;
    double* const f = a.field.data(); double* const e = f + a.e; float* const rest = a.matrices.data() + a.rest; const double* const change = f + a.change;
    // A place on the way: all rows, and the currents of the devices.
    double placeE[kMaxAllRows], placeI[kMaxSlots], along[kMaxSlots] {};
    const auto currents = [&] (const double* rows, double* i) // along the tangents
    {
        double flow[kMaxRows];
        for (int k = 0; k < used_; ++k)
        {
            const Stage& s = a.stages[(size_t) k]; const int* const slots = a.slotOf.data() + s.columnAt;
            alongTangents (s, f + a.used, rows + s.rowAt + s.inputs + s.loads, flow);
            for (int x = 0; x < s.devicePorts; ++x) i[slots[x]] = flow[x];
        }
    };
    const auto keep = [&] { std::copy_n (e, a.rows, placeE); currents (e, placeI); for (int x = 0; x < a.firstNode; ++x) placeI[x] += f[a.line + x]; };
    const auto goBack = [&]
    {
        std::copy_n (placeE, a.rows, e);
        currents (e, along);
        for (int x = 0; x < a.firstNode; ++x) f[a.line + x] = placeI[x] - along[x];
        for (int k = 0; k < used_; ++k) if (const Stage& s = a.stages[(size_t) k]; s.others) for (OtherSlot& d : clusters_[(size_t) k].others) d.last = e[s.rowAt + s.inputs + s.loads + d.port];
        a.held = 0;
    };
    const auto renewAll = [&] (bool every)
    {
        a.due = a.dueOthers = false;
        for (const Device4& d : a.devices) if (d.stage < used_ && a.stages[(size_t) d.stage].on) renewDevice (d, every);
        if (a.rough) restate();
    };

    // The last solution, with the tangents of that place.
    std::fill_n (placeI, a.slots, 0.0);
    std::copy_n (f + a.before, a.rows, placeE);
    currents (placeE, placeI);
    for (int x = 0; x < a.firstNode; ++x) placeI[x] += f[a.lineBefore + x];
    for (int k = 0; k < used_; ++k) a.stages[(size_t) k].looks = 3; // see stepTogether()
    a.share = 0.0;
    goBack(); look(); goBack();                              // for the slopes
    renewAll (true);
    double way = 0.0;
    for (double stride = 0.25; way < 1.0;)
    {
        const double next = std::min (1.0, way + stride), part = next - way;
        a.share = next;
        for (int k = 0; k < a.rows; ++k) e[k] += part * change[k];
        currents (change, along);
        for (int x = 0; x < a.firstNode; ++x) rest[x] = (float) (part * along[x]);
        for (int n = 0; n < a.usedNodes; ++n)
        {
            const Between& x = a.nodes[(size_t) n];
            double y = 0.0; for (int w = x.firstWire; w >= 0; w = a.wires[(size_t) w].next) if (a.wires[(size_t) w].stage < used_) y += a.wires[(size_t) w].scale * change[a.wires[(size_t) w].row];
            rest[x.voltSlot] = (float) (part * change[x.row]); rest[x.ampSlot] = (float) (part * y);
        }
        settle<true>();
        bool there = false;
        for (int looks = 0; looks < 15 && ! there; ++looks)
        {
            look();
            there = settle<false>();
            a.held = 0;
            bool sane = true;
            for (int k = 0; k < a.rows; ++k) sane = sane && std::abs (e[k]) < 1.0e7; // false also for what is not a number
            if (! sane) break;
            if (! there) renewAll (looks > 0);
        }
        if (there) { way = next; stride *= 2.0; keep(); continue; }
        a.share = way;
        stride *= 0.2;
        if (stride < 1.0e-5) { a.share = 1.0; return false; }
        // Tangents of the place to go on from; those found last belong to where it went astray.
        goBack(); look(); goBack();
        renewAll (true);
    }
    a.share = 1.0; a.refined = true;
    return true;
}

// Grid current that has passed the coupling capacitor counts more, or less, than it did.
// Later clusters are asked for their currents of the last step.
// The memory moves on by differences, and in those the addition of the last step would come
// back for good. So it is taken out again, unless the memory was just worked out in full.
void Network::chargeGrids() noexcept
{
    Whole& a = whole_;
    double* const f = a.field.data(); const double* const amps = f + a.sources + a.given + a.states;
    const bool again = a.charged && a.changes != 0;
    a.charged = gridCharge_ != 1.0;
    double* last = a.charge.data();
    for (int k = 0; k < used_; ++k)
    {
        const Stage& s = a.stages[(size_t) k]; Cluster& c = clusters_[(size_t) k];
        const int* const slots = a.slotOf.data() + s.columnAt;
        for (int x = 0; x < s.devicePorts; ++x) c.result()[x] = amps[slots[x]];
        for (const auto& charge : plan_->clusters[(size_t) k].charges)
        {
            const auto& d = plan_->devices[(size_t) charge.device];
            const double now = (gridCharge_ - 1.0) / kTheta * charge.sign * clusters_[(size_t) d.cluster].result()[charge.port], more = again ? now - *last : now;
            *last++ = now;
            f[a.sources + a.given + s.stateAt + charge.state] += more; a.matrices[(size_t) (a.delta + a.given + s.stateAt + charge.state)] += (float) more;
        }
    }
}

void Network::step (double input, bool account) noexcept
{
    ++stats_.steps;
    v_[(size_t) plan_->inputNode] = input;
    v_[plan_->names.size() + 1] = saturation_;
    const double old = saturationNode_ >= 0 ? v_[(size_t) saturationNode_] : 0.0;
    stepTogether (account);
    if (saturationNode_ < 0 || ! corePlays_) return;
    // The core beyond its straight part. It changes so slowly that the next step may use it.
    flux_ = flux_ * fluxKeep_ + (kTheta * v_[(size_t) saturationNode_] + kRest * old) / plan_->rate;
    const double x = flux_ / fluxLimit_, x2 = x * x;
    saturation_ = flux_ / plan_->inductance * x2 * x2 * x2;
}
} // namespace mr::amp
