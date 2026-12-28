// The rig at work. Three parts:
//
//   Graph    what the control thread compiles from a RigState: which block sits
//            where, which way the signals go, and how much each of them has to be
//            delayed so that they meet in time. Never changed after it is posted.
//   Player   the audio thread. Everything that must survive a new graph (fades,
//            delay lines, filters) lives in the RigRun that successive graphs of
//            one rig share, so a new graph only sets new targets and the sound
//            glides there.
//   Impl     the control thread: editing, undo, scenes, bindings, files.
//
// How changes stay free of clicks
//   gains, routing, bands   ramps and cross fades in place
//   block added, removed,   the old and the new contents of the cell run side by side
//   replaced                during a cross fade, which waits for the new block's latency
//   block moved             one effect cannot be in two places, so its cells fade out,
//                           the graph is swapped, and they fade in again
//   new rig                 both rigs run: the input fades over, the old one rings out
// Only one such change runs at a time. Later ones wait, and the newest wins.

#include "Engine.h"
#include "../dsp/blocks/FileSupport.h"
#include "Cores.h"
#include "DrumMachine.h"
#include "EngineDsp.h"
#include "EngineNode.h"
#include "Looper.h"
#include "OneMix.h"
#include "Tuner.h"

#include <chrono>
#include <deque>
#include <filesystem>
#include <limits>
#include <map>
#include <new>
#include <tuple>

namespace mr
{
using namespace engine;

namespace
{
constexpr int kBoundaries = kColumns + 1;
constexpr int kSinks = 2;               // main, send
constexpr size_t kMaxSpills = 2;        // rigs that may ring out at the same time
constexpr size_t kHistory = 100;        // undo steps

using Clock = std::chrono::steady_clock;

// ===========================================================================
// What lives as long as the rig plays. Touched by the audio thread only.
struct Path                             // one way a signal takes: delayed, then scaled
{
    Ramp left, right;
    AlignDelay* line = nullptr;
    bool closed() const noexcept { return left.restsAt (0.0f) && right.restsAt (0.0f); }
};

struct LinkRun { Path path; BandSplit split; uint32_t mark = 0; };

struct CellRun
{
    Ramp gain;                          // around the whole cell, for moves
    Ramp cross;                         // from `leaving` (null: the dry signal) to what is there now
    Node* leaving = nullptr;
    bool crossing = false, moving = false;
};

// How loud a rig is played, so that presets and scenes are alike. It changes from one scene to the next, by 20 dB between a clean one and a solo. An echo and a room
// still hold what was played before: were they turned up with the rest, the end of the solo would come back 20 dB louder. So the new level is reached at once for
// what is played from now on, and what rings goes on as loud as it was: `end` stays and follows slowly, `lift` makes up for the difference. A block that rings gets
// its signal lifted and gives it back as much lower (Player::playCell); together, lift * end, they are the level.
struct Loud
{
    std::atomic<float> wanted { 1.0f };             // written by the control thread
    float goal = 1.0f, end = 1.0f, lift = 1.0f;     // the audio thread's
    void start (float v) noexcept { wanted.store (v, std::memory_order_relaxed); goal = end = v; lift = aim_ = 1.0f; left_ = wait_ = 0; }
    // Fills both when something moves; otherwise the level is `goal`.
    // late: how far the rig is behind its input.
    bool next (float* lifts, float* levels, int n, int late, double fs) noexcept
    {
        if (const float w = wanted.load (std::memory_order_relaxed); w != goal)
        {
            // What a scene changes goes over between 25 and 50 ms after it (Node::kListens, kOver). Louder: only when what was loud has gone. Softer: at once, for a wah that is
            // switched off may be what makes it loud.
            goal = w; aim_ = goal / end; const bool up = aim_ > lift; wait_ = up ? (int) (0.045 * fs) + late : 0; left_ = std::max (1, (int) (0.008 * fs));
            step_ = std::pow (aim_ / lift, 1.0f / (float) left_); hold_ = (int) (0.3 * fs); creep_ = (float) std::pow (10.0, 5.0 / 20.0 / fs);
        }
        if (left_ == 0 && end == goal) return false;
        for (int i = 0; i < n; ++i)
        {
            if (wait_ > 0) --wait_;
            else if (left_ > 0) lift = --left_ == 0 ? aim_ : lift * step_;
            else if (hold_ > 0) --hold_;
            else if (end != goal) { end = end < goal ? std::min (goal, end * creep_) : std::max (goal, end / creep_); lift = end == goal ? 1.0f : goal / end; }
            lifts[i] = lift; levels[i] = lift * end;
        }
        return true;
    }
    void rests (float* lifts, float* levels, int n) const noexcept { for (int i = 0; i < n; ++i) { lifts[i] = 1.0f; levels[i] = goal; } }

private:
    float aim_ = 1.0f, step_ = 1.0f, creep_ = 1.0f; int left_ = 0, wait_ = 0, hold_ = 0;
};

struct RigRun
{
    struct Row { std::array<std::array<Ramp, kNumInputs>, 2> source; std::array<Path, kSinks> sink; };
    struct Leaving { LinkRun* run; int boundary, from, to; };

    RigRun() { leaving.reserve ((size_t) (kBoundaries * kRows * kRows)); in.snap (1.0f); out.snap (1.0f); for (auto& r : cells) for (auto& c : r) c.gain.snap (1.0f); }

    std::array<Row, kRows> rows;
    std::array<std::array<Path, kRows>, kBoundaries> own;
    std::array<std::array<CellRun, kColumns>, kRows> cells;
    std::vector<Leaving> leaving;       // links that fade out; never grows past its reserve
    int crossings = 0;
    Ramp in, out;                       // for changing from one rig to another
    Loud level, keys;                   // the whole rig; the rows that only instruments play, on top of it
};

// ===========================================================================
struct Graph
{
    struct CellStep { Node* node = nullptr; AlignDelay* line = nullptr; int latency = 0; int side = -1; AlignDelay* sideLine = nullptr; int sideDelay = 0; bool rings = false; };      // rings: an echo or a room that nothing distorts any more
    struct PathStep { AlignDelay* line = nullptr; int delay = 0; float left = 0.0f, right = 0.0f; };
    struct LinkStep { LinkRun* run = nullptr; int boundary = 0, from = 0, to = 0; PathStep path; Band band = Band::full; float hz = 250.0f; };
    struct RowStep { std::array<int, 2> input { -1, -1 }; float gain = 0.0f; std::array<PathStep, kSinks> sink; };

    std::shared_ptr<RigRun> rig;
    std::array<std::array<CellStep, kColumns>, kRows> cells;
    std::array<std::array<PathStep, kRows>, kBoundaries> own;
    std::vector<LinkStep> links;                    // in the order of their boundaries
    std::array<size_t, kBoundaries + 1> firstLink {};
    std::array<RowStep, kRows> rows;
    std::array<bool, kRows> keys {};                // rows that only instruments play
    int latency = 0;
    std::vector<std::shared_ptr<const void>> keep;  // owners of all the pointers above
};

// Old graphs on their way back to the control thread. One writer, one reader.
class ReturnQueue
{
public:
    size_t space() const noexcept { return items_.size() - (size_t) (head_.load (std::memory_order_relaxed) - tail_.load (std::memory_order_acquire)); }
    void push (Graph* g) noexcept
    {
        const uint32_t h = head_.load (std::memory_order_relaxed);
        items_[h % items_.size()] = g;
        head_.store (h + 1, std::memory_order_release);
    }
    Graph* pop() noexcept
    {
        const uint32_t t = tail_.load (std::memory_order_relaxed);
        if (t == head_.load (std::memory_order_acquire)) return nullptr;
        Graph* const g = items_[t % items_.size()];
        tail_.store (t + 1, std::memory_order_release);
        return g;
    }
private:
    std::array<Graph*, 64> items_ {};
    std::atomic<uint32_t> head_ { 0 }, tail_ { 0 };
};

// GlobalSettings for the audio thread. `changes` rises after a set of writes, so
// a set that was read half way is read again in the next block.
struct SharedGlobals
{
    struct EqBand { std::atomic<bool> on { false }; std::atomic<float> hz { 1000.0f }, q { 0.707f }, db { 0.0f }; };
    std::atomic<float> inputGain { 1.0f }, outputGain { 1.0f };
    std::array<EqBand, 5> eq;
    struct Comp { std::atomic<bool> on { false }; std::atomic<float> threshold { -20.0f }, ratio { 2.0f }, attack { 20.0f }, release { 150.0f }, makeup { 0.0f }, mix { 1.0f }; } comp;
    struct Pre { std::atomic<bool> on { false }; std::atomic<int> type { 0 }; std::atomic<float> drive { 3.0f }, tone { 0.0f }, level { 0.0f }; } pre;
    std::atomic<bool> limiter { true }, tunerMutes { true }, spillover { true }, tunerActive { false };
    std::atomic<uint32_t> changes { 0 };
};

// ===========================================================================
class Player
{
public:
    Player (SharedGlobals& g, Meters& m) : globals_ (g), meters_ (m) {}
    ~Player() { drop(); }

    // --- control thread ----------------------------------------------------
    void post (std::unique_ptr<Graph> g) { delete pending_.exchange (g.release(), std::memory_order_acq_rel); }
    void collect()                       { while (Graph* g = returned_.pop()) delete g; }

    // Only while process() is not running.
    void drop()
    {
        collect();
        delete pending_.exchange (nullptr, std::memory_order_acq_rel);
        delete incoming_; delete old_; delete current_;
        incoming_ = old_ = current_ = nullptr;
        for (auto& s : spills_) { delete s.graph; s = {}; }
        ready_ = false;
    }
    void prepare (double sampleRate, int maxBlock, std::unique_ptr<Graph> first)
    {
        drop();
        fs_ = sampleRate;
        maxBlock_ = maxBlock;
        fade_ = std::max (1, (int) (kFadeSeconds * fs_));
        const size_t n = (size_t) maxBlock;
        for (auto& b : in_) b.assign (n, 0.0f);
        for (auto& d : desks_) d.prepare (n); for (auto& b : bus_) b.assign (n, 0.0f); for (auto& b : a_) b.assign (n, 0.0f); gain_.assign (n, 0.0f);

        looperUsable = true;
        try { looper.prepareLater (sampleRate, maxBlock); }   // most rigs never use its 550 MB
        catch (const std::bad_alloc&) { looperUsable = false; } // the rig plays on without a looper
        drums.prepare (sampleRate, maxBlock);
        tuner.prepare (sampleRate);

        pre_.prepare (sampleRate); eq_.prepare (sampleRate); comp_.prepare (sampleRate);
        limiter_.prepare (sampleRate);
        readGlobals (true);
        looperBefore_ = looper.position() == Looper::Position::beforeGrid;
        looperGain_.snap (1.0f);
        ppq_ = 0.0;
        load_ = 0.0f; busyBlocks_ = 0; wheels_ = Node::kWheels;

        current_ = first.release();
        adopt (*current_, nullptr);
        ready_ = true;
    }

    // --- audio thread ------------------------------------------------------
    void process (const AudioIO& io) noexcept
    {
        const auto began = Clock::now();
        const FlushDenormals noDenormals; cores_ = helpers.load (std::memory_order_acquire); if (cores_ != nullptr && shared_ > 0) { --shared_; cores_->begin(); }
        if (! ready_ || io.numSamples <= 0)
        {
            for (int c = 0; c < io.numOutputs; ++c) if (io.outputs[c] != nullptr && io.numSamples > 0) clear (io.outputs[c], io.numSamples);
            return;
        }

        Transport transport;
        const double own = bpm.load (std::memory_order_relaxed);
        hostTempo.store (io.useHostTempo, std::memory_order_relaxed);
        if (io.useHostTempo)
        {
            transport = io.host;
            if (! (transport.bpm >= 1.0 && transport.bpm <= 1000.0)) transport.bpm = own;
            if (! std::isfinite (transport.ppq)) transport.ppq = 0.0;
        }
        else { transport.bpm = own; transport.ppq = ppq_; transport.playing = true; } // our own clock never stops

        // A host may hand over more than it announced.
        for (int at = 0; at < io.numSamples;)
        {
            const int n = std::min (io.numSamples - at, maxBlock_);
            {
                int count = 0; for (int k = 0; k < io.numNotes && count < (int) notes_.size(); ++k) if (const auto& e = io.notes[k]; e.offset >= at && (e.offset < at + n || at + n >= io.numSamples)) { notes_[(size_t) count] = e; notes_[(size_t) count++].offset = std::min (e.offset - at, n - 1); }
                transport.notes = notes_.data(); transport.numNotes = count; for (int k = 0; k < count; ++k) if (const auto& e = notes_[(size_t) k]; Node::isWheel (e.kind)) wheels_[(size_t) e.kind] = e.value;
            }
            chunk (io, at, n, transport); transport.notes = nullptr; transport.numNotes = 0;
            if (transport.playing) transport.ppq += n * transport.bpm / (60.0 * fs_);
            if (! io.useHostTempo) followDrums (transport);
            at += n;
        }
        ppq_ = transport.ppq;   // carries on from here when the host lets go
        if (cores_ != nullptr) cores_->end();

        const double spent = std::chrono::duration<double> (Clock::now() - began).count(), budget = io.numSamples / fs_;
        const float share = (float) (spent / budget);
        load_ += (float) (1.0 - std::exp (-budget / 0.2)) * (share - load_);
        meters_.cpu.store (load_, std::memory_order_relaxed);
        if (share > 1.0f) meters_.overloads.fetch_add (1, std::memory_order_relaxed);

        // Two rigs at once can be too much. The one that only rings out goes first.
        busyBlocks_ = share > 1.0f && ! io.unhurried ? busyBlocks_ + 1 : 0;
        if (busyBlocks_ >= 16) { for (auto& s : spills_) hurry (s); busyBlocks_ = 0; }
    }

    Transport clock (bool& heard) const noexcept { heard = drums.bar().valid || (looperUsable && looper.onGrid()); Transport t; t.bpm = bpm.load (std::memory_order_relaxed); t.ppq = ppq_; t.playing = true; return t; }

    Looper looper;
    DrumMachine drums;
    Tuner tuner;
    bool looperUsable = false;
    std::atomic<double> bpm { 120.0 };
    std::atomic<bool> shareAll { false }; std::atomic<Cores*> helpers { nullptr };        // threads that take over rows; null: everything on the audio thread
    std::atomic<bool> hostTempo { false };  // that of the DAW is heard, and ours is not

private:
    static constexpr double kFadeSeconds = 0.010, kWarm = 0.025;
    using Stereo = std::array<std::vector<float>, 2>;

    struct Spill { Graph* graph = nullptr; int64_t age = 0; int quiet = 0; bool hurried = false; };
    static constexpr double kRingsOn = 0.2, kLedOut = 1.9;      // seconds: how long the preset before rings on as it was, and is then faded

    // What one rig needs to be played: every row has its own, so that rows can be played at the same time. One for the rig that plays, one for each that rings out.
    struct Desk
    {
        std::array<Stereo, kRows> row, sum, side;           // side: side chains of one column: of what is there, of what leaves
        std::array<Stereo, kRows> cross; std::array<NodeBuffers, kRows> node;      // scratch of a row
        std::array<bool, kRows> live {};                    // false: known to be all zeros
        std::array<bool, kRows> fed {}; std::array<std::array<const float*, 2>, kRows> key {}; std::array<int, kRows> crossed {};
        std::array<std::vector<float>, kNumOutputs> bus; Stereo b, keyed; std::vector<float> gain;
        std::array<Stereo, 2> lift; std::array<std::vector<float>, 2> level; bool turns = false;       // while the level moves (Loud): of the rig and of its keys. lift[1][0]: of both
        std::array<std::array<float, kRows>, 2 * kBoundaries> cost {};      // seconds that a row takes from there to where the rows meet again, as a mean
        std::array<std::array<float, kColumns>, kRows> part {};             // and each of its blocks
        std::array<NodeBuffers, 3> stage;                                   // scratch of the later parts of a row that several cores play in turn
        void prepare (size_t n)
        {
            for (auto* group : { &row, &sum, &side, &cross }) for (auto& s : *group) for (auto& x : s) x.assign (n, 0.0f); for (auto& x : bus) x.assign (n, 0.0f); for (auto* s : { &b, &keyed, &lift[0], &lift[1] }) for (auto& x : *s) x.assign (n, 0.0f); for (auto& x : level) x.assign (n, 0.0f); gain.assign (n, 0.0f);
            for (auto* some : { node.data(), stage.data() }) for (size_t i = 0; i < (some == node.data() ? node.size() : stage.size()); ++i) { auto& k = some[i]; for (auto* x : { &k.dryL, &k.dryR, &k.wetL, &k.wetR, &k.thenL, &k.thenR }) x->assign (n, 0.0f); } for (auto& c : cost) c.fill (0.0f); for (auto& c : part) c.fill (0.0f);
        }
    };

    // --- changing graphs ---------------------------------------------------
    void takeGraph() noexcept
    {
        if (incoming_ == nullptr)
        {
            if (old_ != nullptr || returned_.space() < 8) return;
            incoming_ = pending_.exchange (nullptr, std::memory_order_acquire);
            if (incoming_ == nullptr) return;
            if (incoming_->rig == current_->rig) findMoves();
        }

        if (incoming_->rig == current_->rig)
        {
            if (! movesAreSilent()) return;
            old_ = current_;
            current_ = incoming_;
            adopt (*current_, old_);
        }
        else
        {
            Spill* slot = nullptr;
            for (auto& s : spills_) if (s.graph == nullptr) slot = &s;
            if (slot == nullptr) { hurry (spills_[spills_[0].age >= spills_[1].age ? 0 : 1]); return; }

            const bool ring = globals_.spillover.load (std::memory_order_relaxed);
            // A new rig with more latency is heard later, so the old one stays longer.
            // And it is heard only when it has listened for a moment: a compressor that has not yet closed lets the first 10 ms through 6 to 8 dB too loud. Until then
            // the old one is played on.
            const int warm = (int) (kWarm * fs_), lead = std::clamp (incoming_->latency - current_->latency, 0, (int) (0.1 * fs_)) + warm, comes = std::min (std::max (incoming_->latency, current_->latency), (int) (0.1 * fs_)) + warm;
            for (auto& r : current_->cells) for (auto& c : r) if (c.node != nullptr) c.node->leave();
            RigRun& before = *current_->rig;
            before.in.glide (0.0f, 2 * fade_, lead);
            // Echoes and rooms go on under the new preset for a moment and are led out. Left to themselves some take half a minute, a held one never ends, and hum and
            // hiss of the old rig would stay as well.
            if (ring) before.out.glide (0.0f, (int) (kLedOut * fs_), lead + (int) (kRingsOn * fs_)); else before.out.glide (0.0f, 2 * fade_, comes);
            *slot = { current_, 0, false };

            current_ = incoming_;
            adopt (*current_, nullptr);
            current_->rig->in.snap (0.0f);
            current_->rig->in.glide (1.0f, fade_ / 2); current_->rig->out.snap (0.0f); current_->rig->out.glide (1.0f, 2 * fade_, comes);
        }
        incoming_ = nullptr;
    }

    // Marks every cell that a moving block leaves or enters, and fades it out.
    void findMoves() noexcept
    {
        for (auto& r : current_->cells) for (auto& c : r) if (c.node != nullptr) c.node->mark = -1;
        for (int r = 0; r < kRows; ++r) for (int c = 0; c < kColumns; ++c)
            if (Node* n = incoming_->cells[(size_t) r][(size_t) c].node) n->mark = r * kColumns + c;
        for (int r = 0; r < kRows; ++r) for (int c = 0; c < kColumns; ++c)
        {
            const Node* n = current_->cells[(size_t) r][(size_t) c].node;
            if (n == nullptr || n->mark < 0 || n->mark == r * kColumns + c) continue;
            for (CellRun* cell : { &current_->rig->cells[(size_t) r][(size_t) c], &current_->rig->cells[(size_t) (n->mark / kColumns)][(size_t) (n->mark % kColumns)] })
            {
                cell->moving = true;
                cell->gain.glide (0.0f, fade_);
            }
        }
    }
    bool movesAreSilent() const noexcept
    {
        for (auto& r : current_->rig->cells) for (auto& c : r) if (c.moving && ! c.gain.restsAt (0.0f)) return false;
        return true;
    }

    void aim (Path& p, const Graph::PathStep& s, bool atOnce) const noexcept
    {
        if (s.line != nullptr && s.line != p.line) { if (p.line != nullptr) s.line->takeOver (*p.line); p.line = s.line; }
        // Nobody hears a closed path, so its line can start afresh at the right
        // length. It opens as soon as something comes out at the other end.
        const bool restart = atOnce || p.closed();
        if (p.line != nullptr) p.line->setDelay (s.delay, restart);
        if (atOnce) { p.left.snap (s.left); p.right.snap (s.right); return; }
        const int wait = restart ? s.delay : 0;
        p.left.glide (s.left, 2 * fade_, wait);
        p.right.glide (s.right, 2 * fade_, wait);
    }

    // Sets the targets of `g`. Without `before` it starts from silence, at once.
    void adopt (Graph& g, const Graph* before) noexcept
    {
        const bool atOnce = before == nullptr;
        RigRun& run = *g.rig;
        ++stamp_;

        for (size_t r = 0; r < kRows; ++r)
        {
            for (size_t side = 0; side < 2; ++side)
                for (size_t k = 0; k < kNumInputs; ++k)
                {
                    const float gain = g.rows[r].input[side] == (int) k ? g.rows[r].gain : 0.0f;
                    if (atOnce) run.rows[r].source[side][k].snap (gain); else run.rows[r].source[side][k].glide (gain, 2 * fade_);
                }
            for (size_t s = 0; s < kSinks; ++s) aim (run.rows[r].sink[s], g.rows[r].sink[s], atOnce);
            for (size_t c = 0; c < kBoundaries; ++c) aim (run.own[c][r], g.own[c][r], atOnce);
        }

        for (auto& l : g.links)
        {
            l.run->mark = stamp_;
            if (l.run->path.closed()) l.run->split.snap (l.band, l.hz); else l.run->split.glide (l.band, l.hz, 2 * fade_);
            aim (l.run->path, l.path, atOnce);
        }
        if (before != nullptr)
            for (const auto& l : before->links)
                if (l.run->mark != stamp_)
                {
                    l.run->path.left.glide (0.0f, fade_);
                    l.run->path.right.glide (0.0f, fade_);
                    run.leaving.push_back ({ l.run, l.boundary, l.from, l.to });
                }

        if (before != nullptr) for (auto& r : before->cells) for (auto& c : r) if (c.node != nullptr) c.node->mark = -2;
        for (size_t r = 0; r < kRows; ++r)
            for (size_t c = 0; c < kColumns; ++c)
            {
                CellRun& cell = run.cells[r][c];
                const Graph::CellStep& step = g.cells[r][c];
                Node* const now = step.node;
                const bool known = now != nullptr && now->mark == -2;
                if (now != nullptr) now->connect (step.line, step.latency, atOnce ? Node::Entry::first : (known ? Node::Entry::running : Node::Entry::joining));
                if (now != nullptr) now->connectSide (step.side, step.sideLine, step.sideDelay);
                if (now != nullptr && ! known) now->remind (wheels_);
                if (atOnce) continue;

                Node* const then = before->cells[r][c].node;
                if (cell.moving) { cell.moving = false; cell.gain.glide (1.0f, fade_); }
                else if (now != then)
                {
                    cell.crossing = true;
                    cell.leaving = then;
                    cell.cross.snap (0.0f);
                    cell.cross.glide (1.0f, fade_, step.latency);
                    ++run.crossings;
                }
            }
    }

    void finishChange() noexcept
    {
        if (old_ == nullptr) return;
        RigRun& run = *current_->rig;
        std::erase_if (run.leaving, [] (const RigRun::Leaving& l) { return l.run->path.closed(); });
        if (run.crossings > 0 || ! run.leaving.empty()) return;
        returned_.push (old_);
        old_ = nullptr;
    }

    void hurry (Spill& s) const noexcept
    {
        if (s.graph == nullptr) return;
        Ramp& out = s.graph->rig->out;
        if (s.hurried) return;              // is on its way already
        out.snap (out.value());             // cancels the slower fade
        out.glide (0.0f, 3 * fade_);
        s.hurried = true;
    }

    // Drums and loops have to agree on where a bar begins. As long as no loop depends on
    // the bars of our own clock, the drums start when they are told to and the clock is
    // moved to their bar line. As soon as one does, or a host has the clock, it is the
    // drums that wait for the next bar (DrumMachine::holdBars).
    void followDrums (Transport& transport) const noexcept
    {
        const auto bar = drums.bar();
        if (! bar.valid || (looperUsable && looper.onGrid())) return;
        double ppq = bar.inside + bar.length * std::round ((transport.ppq - bar.inside) / bar.length);
        if (ppq < 0.0) ppq += bar.length;
        if (std::abs (ppq - transport.ppq) > 1.0e-7) transport.ppq = ppq;
    }

    // --- sound -------------------------------------------------------------
    void chunk (const AudioIO& io, int at, int n, const Transport& transport) noexcept
    {
        takeGraph();
        if (globals_.changes.load (std::memory_order_acquire) != globalsSeen_) readGlobals (false);
        const float fall = (float) std::exp (-n / (0.2 * fs_));

        for (int k = 0; k < kNumInputs; ++k)
        {
            // A single input is a mono cable: it feeds both sides.
            const int from = k == 1 && io.numInputs == 1 ? 0 : k;
            const float* const x = from < io.numInputs ? io.inputs[from] : nullptr;
            float* const y = in_[(size_t) k].data();
            if (x == nullptr) clear (y, n); else copyTo (y, x + at, n);
            if (anyBeyond (y, n, std::numeric_limits<float>::max())) clear (y, n);
        }
        if (globals_.tunerActive.load (std::memory_order_relaxed)) tuner.push (in_[0].data(), in_[1].data(), n);
        if (! inputGain_.restsAt (1.0f))
        {
            for (int i = 0; i < n; ++i) gain_[(size_t) i] = inputGain_.next();
            for (auto& x : in_) for (int i = 0; i < n; ++i) x[(size_t) i] *= gain_[(size_t) i];
        }
        for (size_t k = 0; k < kNumInputs; ++k) updateMeter (meters_.input[k], peakOf (in_[k].data(), in_[k].data(), n), fall);

        // It moves between two loops, never in the middle of a recording.
        const bool wantBefore = looper.recordsInput() ? looperBefore_ : looper.position() == Looper::Position::beforeGrid;
        looperGain_.glide (wantBefore == looperBefore_ ? 1.0f : 0.0f, fade_);
        if (looperBefore_) loop (in_[0].data(), in_[1].data(), n, transport);

        for (auto& b : bus_) clear (b.data(), n);
        // Rigs that ring out go beside the one that plays, each on a core of its own if there is one: a change of preset costs no more than the preset.
        Cores::Group ringing; Task tasks[kMaxSpills]; for (size_t i = 0; i < kMaxSpills; ++i) if (auto& s = spills_[i]; s.graph != nullptr && cores_ != nullptr) { tasks[i] = { this, s.graph, &desks_[i + 1], &transport, n }; shared_ = kStaysAwake; cores_->post (ringing, [] (void* what, int) noexcept { auto& t = *static_cast<Task*> (what); t.player->play (*t.graph, *t.desk, t.n, *t.transport, nullptr, false); }, &tasks[i], 0); }
        play (*current_, desks_[0], n, transport, &fall, cores_ != nullptr); mixDown (*current_, desks_[0], n);
        if (cores_ != nullptr) cores_->finish (ringing); else for (size_t i = 0; i < kMaxSpills; ++i) if (auto& s = spills_[i]; s.graph != nullptr) play (*s.graph, desks_[i + 1], n, transport, nullptr, false);
        for (size_t i = 0; i < kMaxSpills; ++i) if (spills_[i].graph != nullptr) ringOut (spills_[i], desks_[i + 1], n);
        finishChange();

        float* const mainL = bus_[0].data(); float* const mainR = bus_[1].data();
        float* const sendL = bus_[2].data(); float* const sendR = bus_[3].data();
        // Reverse Solo turns the hands round, not the loops: it belongs to what the rig plays.
        if (looperUsable && ! looperBefore_) looper.solo (mainL, mainR, n, transport);
        if (io.rig != nullptr) { guard (mainL, mainR, n); copyTo (io.rig[0] + at, mainL, n); copyTo (io.rig[1] + at, mainR, n); }
        // What is added from here on, each by itself: what there is afterwards less what there was before.
        const auto added = [&] (float* const* to, auto&& play) { if (to == nullptr) { play(); return; } for (int i = 0; i < n; ++i) { to[0][at + i] = -mainL[i]; to[1][at + i] = -mainR[i]; } play(); for (int i = 0; i < n; ++i) { to[0][at + i] += mainL[i]; to[1][at + i] += mainR[i]; } };
        added (io.loops, [&] { if (! looperBefore_) loop (mainL, mainR, n, transport); });
        // At the end of a fade the looper changes places. It has run exactly once.
        if (wantBefore != looperBefore_ && looperGain_.restsAt (0.0f)) looperBefore_ = wantBefore;
        drums.holdBars (io.useHostTempo || (looperUsable && looper.onGrid()));
        added (io.drums, [&] { drums.process (mainL, mainR, n, transport); });
        rigHeard_.glide (io.rig != nullptr ? io.heard : 1.0f, fade_); if (io.rig != nullptr && ! rigHeard_.restsAt (1.0f)) for (int i = 0; i < n; ++i) { const float g = 1.0f - shape (rigHeard_.next()); mainL[i] -= g * io.rig[0][at + i]; mainR[i] -= g * io.rig[1][at + i]; }

        // The last line of defence: nothing broken gets into the filters below.
        guard (mainL, mainR, n);
        guard (sendL, sendR, n);
        pre_.process (mainL, mainR, n);
        eq_.process (mainL, mainR, n);
        comp_.process (mainL, mainR, n); updateMeter (meters_.comp, comp_.pressedDb(), 0.0f);
        scale (outputGain_, mainL, mainR, n);
        limiter_.process (mainL, mainR, n, limiterOn_); updateMeter (meters_.limiter, limiter_.pressedDb(), fall);
        const bool silent = globals_.tunerActive.load (std::memory_order_relaxed) && tunerMutes_;
        audible_.glide (silent ? 0.0f : 1.0f, fade_);
        if (! audible_.restsAt (1.0f))
            for (int i = 0; i < n; ++i) { const float g = shape (audible_.next()); for (auto& b : bus_) b[(size_t) i] *= g; }

        for (size_t k = 0; k < kNumOutputs; ++k) updateMeter (meters_.output[k], peakOf (bus_[k].data(), bus_[k].data(), n), fall);
        if (io.numOutputs == 1 && io.outputs[0] != nullptr)
            for (int i = 0; i < n; ++i) io.outputs[0][at + i] = 0.5f * (mainL[i] + mainR[i]);
        else
            for (int k = 0; k < io.numOutputs; ++k)
                if (io.outputs[k] != nullptr) { if (k < kNumOutputs) copyTo (io.outputs[k] + at, bus_[(size_t) k].data(), n); else clear (io.outputs[k] + at, n); }
    }

    static void scale (Ramp& ramp, float* l, float* r, int n) noexcept
    {
        if (ramp.restsAt (1.0f)) return;
        for (int i = 0; i < n; ++i) { const float g = ramp.next(); l[i] *= g; r[i] *= g; }
    }
    static void eased (Ramp& fade, float* l, float* r, int n) noexcept
    {
        if (fade.restsAt (1.0f)) return;
        for (int i = 0; i < n; ++i) { const float g = shape (fade.next()); l[i] *= g; r[i] *= g; }
    }

    void guard (float* l, float* r, int n) noexcept
    {
        if (! anyBeyond (l, n, 1.0e6f) && ! anyBeyond (r, n, 1.0e6f)) return;
        clear (l, n); clear (r, n);
        meters_.overloads.fetch_add (1, std::memory_order_relaxed);
    }

    // The looper adds to the signal. Only what it adds is faded.
    void loop (float* l, float* r, int n, const Transport& transport) noexcept
    {
        if (! looperUsable) { looperGain_.snap (looperGain_.target()); return; }
        if (looperGain_.restsAt (1.0f)) { looper.process (l, r, n, transport); return; }
        float* const a = a_[0].data(); float* const b = a_[1].data();
        copyTo (a, l, n);
        copyTo (b, r, n);
        looper.process (a, b, n, transport);
        for (int i = 0; i < n; ++i) { const float g = shape (looperGain_.next()); l[i] += g * (a[i] - l[i]); r[i] += g * (b[i] - r[i]); }
    }

    void ringOut (Spill& s, Desk& d, int n) noexcept
    {
        RigRun& run = *s.graph->rig;
        const float peak = mixDown (*s.graph, d, n);
        s.age += n; s.quiet = peak < 1.0e-5f ? s.quiet + n : 0;
        if (run.out.restsAt (0.0f) || (run.in.restsAt (0.0f) && s.quiet > (int) (1.2 * fs_))) { returned_.push (s.graph); s = {}; }
    }

    struct Task { Player* player = nullptr; Graph* graph = nullptr; Desk* desk = nullptr; const Transport* transport = nullptr; int n = 0; };
    // A stretch in which no row needs anything of another: from one place where they meet to the next. Two steps for every column: 2c the boundary in
    // front of it, 2c + 1 its blocks.
    struct Stretch { Player* player; Graph& g; RigRun& run; Desk& d; int from, to, n; const Transport& transport; const float* fall; };

    // One rig, from the inputs to its own buses.
    void play (Graph& g, Desk& d, int n, const Transport& transport, const float* meterFall, bool share) noexcept
    {
        RigRun& run = *g.rig;
        { float *a = d.lift[0][0].data(), *b = d.lift[1][0].data(), *c = d.lift[1][1].data(); const bool one = run.level.next (a, d.level[0].data(), n, std::min (g.latency, 9600), fs_), two = run.keys.next (c, d.level[1].data(), n, std::min (g.latency, 9600), fs_); d.turns = one || two;
          if (d.turns) { if (! one) run.level.rests (a, d.level[0].data(), n); if (! two) run.keys.rests (c, d.level[1].data(), n); for (int i = 0; i < n; ++i) b[i] = a[i] * c[i]; } }
        for (size_t r = 0; r < kRows; ++r)
        {
            d.live[r] = false; d.crossed[r] = 0;
            for (size_t side = 0; side < 2; ++side)
            {
                float* const y = d.row[r][side].data();
                clear (y, n);
                for (size_t k = 0; k < kNumInputs; ++k)
                {
                    Ramp& gain = run.rows[r].source[side][k];
                    if (gain.restsAt (0.0f)) continue;
                    d.live[r] = true;
                    const float* const x = in_[k].data();
                    if (gain.moving()) for (int i = 0; i < n; ++i) y[i] += gain.next() * x[i];
                    else { const float v = gain.value(); for (int i = 0; i < n; ++i) y[i] += v * x[i]; }
                }
            }
        }
        if (! run.in.restsAt (1.0f))
        {
            for (int i = 0; i < n; ++i) d.gain[(size_t) i] = shape (run.in.next());
            for (auto& r : d.row) for (auto& side : r) for (int i = 0; i < n; ++i) side[(size_t) i] *= d.gain[(size_t) i];
        }

        constexpr int last = 2 * kBoundaries - 1;           // behind the last boundary
        for (int from = 0; from < last;)
        {
            // All links read the rows as they are in front of the boundary, and side chains as they are before any block of the column has changed its row.
            const auto c = (size_t) (from / 2); if (from % 2 == 0) feedAll (g, run, d, c, n); else for (size_t r = 0; r < kRows; ++r) { const CellRun& cell = run.cells[r][c]; d.key[r] = { keyFor (d, g.cells[r][c].node, d.side[r][0], n), cell.crossing ? keyFor (d, cell.leaving, d.side[r][1], n) : nullptr }; }
            int to = from + 1; while (to < last && ! (to % 2 == 0 ? linked (g, run, (size_t) (to / 2)) : sided (g, run, (size_t) (to / 2)))) ++to;
            walk ({ this, g, run, d, from, to, n, transport, meterFall }, share); from = to;
        }
        for (const int k : d.crossed) run.crossings -= k;

        for (auto& b : d.bus) clear (b.data(), n);
        for (size_t r = 0; r < kRows; ++r) if (g.keys[r] && (d.turns || run.keys.goal != 1.0f)) for (auto& side : d.row[r]) { if (d.turns) for (int i = 0; i < n; ++i) side[(size_t) i] *= d.level[1][(size_t) i]; else for (int i = 0; i < n; ++i) side[(size_t) i] *= run.keys.goal; }
        for (size_t r = 0; r < kRows; ++r)
            for (size_t s = 0; s < kSinks; ++s)
            {
                Path& p = run.rows[r].sink[s];
                if (p.closed()) continue;
                add (d, p, d.row[r], d.bus[2 * s], d.bus[2 * s + 1], n);
            }
    }

    // From the buses of a rig to those of the player. Returns its output peak.
    // It falls like an echo that dies away, most of it at the start, and comes the same way back: another preset may be chosen while this one is still coming.
    float mixDown (Graph& g, Desk& d, int n) noexcept
    {
        RigRun& run = *g.rig; float peak = 0.0f;
        const bool fading = ! run.out.restsAt (1.0f);
        if (fading) for (int i = 0; i < n; ++i) { const float v = shape (run.out.next()); d.gain[(size_t) i] = v * v; }
        for (size_t k = 0; k < kNumOutputs; ++k)
        {
            const float* const x = d.bus[k].data(); float* const y = bus_[k].data();
            peak = std::max (peak, peakOf (x, x, n));
            // The send feeds hardware: it is not made louder. Each rig keeps its own level, also while it rings out under the next one.
            if (k < 2 && (d.turns || run.level.goal != 1.0f)) for (int i = 0; i < n; ++i) y[i] += (fading ? d.gain[(size_t) i] : 1.0f) * (d.turns ? d.level[0][(size_t) i] : run.level.goal) * x[i];
            else if (fading) for (int i = 0; i < n; ++i) y[i] += d.gain[(size_t) i] * x[i];
            else        for (int i = 0; i < n; ++i) y[i] += x[i];
        }
        return peak;
    }

    static bool linked (const Graph& g, const RigRun& run, size_t c) noexcept { return g.firstLink[c] < g.firstLink[c + 1] || std::any_of (run.leaving.begin(), run.leaving.end(), [c] (const RigRun::Leaving& l) { return l.boundary == (int) c; }); }
    static bool sided (const Graph& g, const RigRun& run, size_t c) noexcept
    {
        for (size_t r = 0; r < kRows; ++r) { const Node* const a = g.cells[r][c].node; const CellRun& cell = run.cells[r][c]; if ((a != nullptr && a->sideRow() >= 0) || (cell.crossing && cell.leaving != nullptr && cell.leaving->sideRow() >= 0)) return true; } return false;
    }

    // The rows of a stretch, on several cores when it is worth it. In which order and on which core they are played makes no difference to a single sample.
    void walk (const Stretch& s, bool share) noexcept
    {
        const float least = shareAll.load (std::memory_order_relaxed) ? -1.0f : 15.0e-6f; std::array<int, kRows> heavy {}; int count = 0; auto& cost = s.d.cost[(size_t) s.from]; float all = 0.0f, most = 0.0f;
        if (share) for (int r = 0; r < kRows; ++r) if (cost[(size_t) r] > least) { heavy[(size_t) count++] = r; all += cost[(size_t) r]; most = std::max (most, cost[(size_t) r]); }
        // Below that the handing over would cost as much as it saves. A row alone can still be played by several cores in turn: the one that takes the most.
        if (count < 2 || (least > 0.0f && all - most < 40.0e-6f)) { const auto top = share ? (int) (std::max_element (cost.begin(), cost.end()) - cost.begin()) : -1; for (int r = 0; r < kRows; ++r) step (s, r, r == top ? cores_->helpers() : 0); return; }
        std::sort (heavy.begin(), heavy.begin() + count, [&] (int a, int b) { return cost[(size_t) a] > cost[(size_t) b] || (cost[(size_t) a] == cost[(size_t) b] && a < b); });
        Cores::Group group; shared_ = kStaysAwake; for (int i = 1; i < count; ++i) cores_->post (group, [] (void* what, int r) noexcept { const auto& t = *static_cast<const Stretch*> (what); t.player->step (t, r); }, const_cast<Stretch*> (&s), heavy[(size_t) i]);
        step (s, heavy[0], cores_->helpers() - count + 1); for (int r = 0; r < kRows; ++r) if (std::find (heavy.begin(), heavy.begin() + count, r) == heavy.begin() + count) step (s, r); cores_->finish (group);
    }
    // One row through a stretch. Touches nothing but what belongs to this row. helpers: how many cores may join in, on the audio thread only.
    void step (const Stretch& s, int row, int helpers = 0) noexcept
    {
        const auto r = (size_t) row; const auto began = Clock::now(); bool works = false, relayed = false; float parts = 0.0f; int tried = s.from; const bool measures = helpers > 0 && cores_ != nullptr;
        for (int k = s.from; k < s.to; ++k)
        {
            const auto c = (size_t) (k / 2);
            if (measures && k >= tried) if (const int end = relay (s, r, k, helpers, tried); end > k) { relayed = works = true; for (int i = k; i < end; ++i) if (i % 2 == 1) parts += s.d.part[r][(size_t) (i / 2)]; k = end - 1; continue; }
            if (k % 2 == 0) { passOn (s.run, s.d, c, r, s.n, k == s.from && s.d.fed[r]); if (s.fall != nullptr) updateMeter (meters_.grid[r][c], s.d.live[r] ? peakOf (s.d.row[r][0].data(), s.d.row[r][1].data(), s.n) : 0.0f, *s.fall); }
            else if (! measures) works = playCell (s.run, s.d, s.run.cells[r][c], s.g.cells[r][c].node, r, s.n, s.transport, k == s.from, liftOf (s, r, c)) || works;
            else if (const auto t = Clock::now(); playCell (s.run, s.d, s.run.cells[r][c], s.g.cells[r][c].node, r, s.n, s.transport, k == s.from, liftOf (s, r, c))) { works = true; const float took = std::chrono::duration<float> (Clock::now() - t).count(); float& part = s.d.part[r][c]; part += 0.1f * (took - part); parts += part; }
        }
        // What is done by several cores at once says nothing about how much there is to do: the sum of its blocks does.
        float& cost = s.d.cost[(size_t) s.from][r]; const float spent = relayed ? parts : works ? std::chrono::duration<float> (Clock::now() - began).count() : 0.0f; cost += 0.1f * (spent - cost);
    }

    // --- one row on several cores --------------------------------------------
    // The blocks of a row stand one behind the other, but the samples come in small pieces: while one core has the amp play the first piece another has the
    // pedal in front of it play the second. Nothing is heard later by it. Only for blocks that give the same bits in pieces, and only while nothing fades.
    struct Relay
    {
        const Stretch* s = nullptr; size_t row = 0; int stages = 0, piece = 8; std::array<int, 5> cut {}; std::array<float, 2 * kBoundaries> peak {}, took {};
        struct alignas (64) Done { std::atomic<int> pieces { 0 }; }; std::array<Done, 4> done;
    };
    static const float* liftOf (const Stretch& s, size_t r, size_t c) noexcept { return s.d.turns && s.g.cells[r][c].rings ? s.d.lift[s.g.keys[r] ? 1 : 0][0].data() : nullptr; }
    bool passes (const Stretch& s, size_t r, int k) const noexcept
    {
        const auto c = (size_t) (k / 2); if (k == s.from) return false;         // sums and side chains come in there: in one go
        if (k % 2 == 0) { const Path& p = s.run.own[c][r]; return p.left.restsAt (1.0f) && p.right.restsAt (1.0f); }
        const CellRun& cell = s.run.cells[r][c]; const Node* const node = s.g.cells[r][c].node; return ! cell.crossing && cell.gain.restsAt (1.0f) && liftOf (s, r, c) == nullptr && (node == nullptr || node->rests());
    }
    // From step k on as far as it goes, if that saves time. Returns where it ended, or k when nothing was done.
    int relay (const Stretch& s, size_t r, int k, int helpers, int& tried) noexcept
    {
        if (! s.d.live[r] || s.n < 32) return k; int end = k; float all = 0.0f; int blocks = 0; while (end < s.to && passes (s, r, end)) { if (end % 2 == 1 && s.g.cells[r][(size_t) (end / 2)].node != nullptr) { ++blocks; all += s.d.part[r][(size_t) (end / 2)]; } ++end; } tried = std::max (end, k + 1);
        const bool always = shareAll.load (std::memory_order_relaxed); if (blocks < 2 || (! always && all < 120.0e-6f)) return k;
        // Where to cut: the longest part should be as short as possible.
        Relay q; q.s = &s; q.row = r; q.piece = s.n <= 64 ? 8 : 16; const float turns = (float) (s.n / q.piece); float best = always ? 1.0e9f : 0.85f * all - 10.0e-6f; const int most = std::min ({ helpers + 1, 4, blocks });
        const auto part = [&] (int i) noexcept { return i % 2 == 1 && s.g.cells[r][(size_t) (i / 2)].node != nullptr ? std::max (1.0e-7f, s.d.part[r][(size_t) (i / 2)]) : 0.0f; };
        for (int stages = 2; stages <= most; ++stages)
        {
            float low = 0.0f, high = all + 1.0e-5f; std::array<int, 5> cut {}; const auto fits = [&] (float limit) noexcept { int used = 1; float sum = 0.0f; cut[0] = k; for (int i = k; i < end; ++i) { const float p = part (i); if (p > limit) return false; if (sum + p > limit) { if (used == stages) return false; cut[(size_t) used++] = i; sum = 0.0f; } sum += p; } for (int j = used; j <= stages; ++j) cut[(size_t) j] = end; return true; };
            for (int turn = 0; turn < 12; ++turn) { const float mid = 0.5f * (low + high); if (fits (mid)) high = mid; else low = mid; } if (! fits (high)) continue;
            const float takes = high * (1.0f + (float) (stages - 1) / turns) + 3.0e-6f * (float) stages; if (takes < best || (always && stages == most)) { best = always ? 1.0e9f : takes; q.stages = stages; q.cut = cut; }
        }
        if (q.stages < 2) return k;
        Cores::Group group; shared_ = kStaysAwake; for (int i = 1; i < q.stages; ++i) cores_->post (group, [] (void* what, int i2) noexcept { auto& x = *static_cast<Relay*> (what); x.s->player->play (x, i2); }, &q, i);
        play (q, 0); cores_->finish (group);
        for (int i = k; i < end; ++i) if (i % 2 == 1) { float& mean = s.d.part[r][(size_t) (i / 2)]; mean += 0.1f * (q.took[(size_t) i] - mean); } else if (s.fall != nullptr) updateMeter (meters_.grid[r][(size_t) (i / 2)], q.peak[(size_t) i], *s.fall);
        return end;
    }
    // One part of the row, piece after piece, each as soon as the part in front is through with it. That one is always under way: the parts are taken in order,
    // and the first is the audio thread's own.
    void play (Relay& q, int stage) noexcept
    {
        const Stretch& s = *q.s; const size_t r = q.row; float* const l = s.d.row[r][0].data(); float* const rr = s.d.row[r][1].data(); NodeBuffers& scratch = stage == 0 ? s.d.node[r] : s.d.stage[(size_t) stage - 1];
        const double beats = s.transport.playing ? s.transport.bpm / 60.0 / fs_ : 0.0; Transport transport = s.transport; transport.notes = nullptr; transport.numNotes = 0; int number = 0;
        for (int at = 0; at < s.n; at += q.piece, ++number)
        {
            const int n = std::min (q.piece, s.n - at); if (stage > 0) for (int turns = 0; q.done[(size_t) stage - 1].pieces.load (std::memory_order_acquire) <= number;) Cores::wait (turns);
            transport.ppq = s.transport.ppq + at * beats;
            for (int k = q.cut[(size_t) stage]; k < q.cut[(size_t) stage + 1]; ++k)
            {
                const auto c = (size_t) (k / 2);
                if (k % 2 == 0) { if (Path& p = s.run.own[c][r]; p.line != nullptr) p.line->process (l + at, rr + at, l + at, rr + at, n); if (s.fall != nullptr) q.peak[(size_t) k] = std::max (q.peak[(size_t) k], peakOf (l + at, rr + at, n)); }
                else if (Node* const node = s.g.cells[r][c].node; node != nullptr) { const auto t = Clock::now(); node->process (l + at, rr + at, n, transport, scratch, meters_.overloads, nullptr); q.took[(size_t) k] += std::chrono::duration<float> (Clock::now() - t).count(); }
            }
            q.done[(size_t) stage].pieces.store (number + 1, std::memory_order_release);
        }
    }

    const float* keyFor (Desk& d, Node* node, std::vector<float>& to, int n) noexcept
    {
        if (node == nullptr || node->sideRow() < 0) return nullptr;
        const Stereo& from = d.row[(size_t) node->sideRow()];
        return node->side (from[0].data(), from[1].data(), to.data(), n);
    }

    // y += gain * delayed x. Uses the scratch pair b.
    void add (Desk& d, Path& p, const Stereo& x, std::vector<float>& yl, std::vector<float>& yr, int n, BandSplit* split = nullptr) noexcept
    {
        const float* l = x[0].data(); const float* r = x[1].data();
        if (p.line != nullptr || split != nullptr)
        {
            float* const bl = d.b[0].data(); float* const br = d.b[1].data();
            if (p.line != nullptr) p.line->process (l, r, bl, br, n);
            else { copyTo (bl, l, n); copyTo (br, r, n); }
            if (split != nullptr) split->process (bl, br, n, fs_);
            l = bl; r = br;
        }
        if (p.left.moving() || p.right.moving())
            for (int i = 0; i < n; ++i) { yl[(size_t) i] += p.left.next() * l[i]; yr[(size_t) i] += p.right.next() * r[i]; }
        else
        {
            const float gl = p.left.value(), gr = p.right.value();
            for (int i = 0; i < n; ++i) { yl[(size_t) i] += gl * l[i]; yr[(size_t) i] += gr * r[i]; }
        }
    }

    // What the links of a boundary bring, summed up on the side: they read the rows as they are in front of it.
    void feedAll (Graph& g, RigRun& run, Desk& d, size_t c, int n) noexcept
    {
        d.fed.fill (false);
        const auto feed = [&] (LinkRun& link, int from, int to) noexcept
        {
            Stereo& sum = d.sum[(size_t) to];
            if (! d.fed[(size_t) to]) { clear (sum[0].data(), n); clear (sum[1].data(), n); d.fed[(size_t) to] = true; }
            // Keys that go through the room of the strings are as loud there as they are in a row of their own.
            const Stereo* x = &d.row[(size_t) from]; if ((d.turns || run.keys.goal != 1.0f) && g.keys[(size_t) from] && ! g.keys[(size_t) to]) { for (size_t side = 0; side < 2; ++side) for (int i = 0; i < n; ++i) d.keyed[side][(size_t) i] = (*x)[side][(size_t) i] * (d.turns ? d.level[1][(size_t) i] : run.keys.goal); x = &d.keyed; }
            add (d, link.path, *x, sum[0], sum[1], n, &link.split);
        };
        for (size_t i = g.firstLink[c]; i < g.firstLink[c + 1]; ++i) feed (*g.links[i].run, g.links[i].from, g.links[i].to);
        for (auto& l : run.leaving) if (l.boundary == (int) c) feed (*l.run, l.from, l.to);
    }
    void passOn (RigRun& run, Desk& d, size_t c, size_t r, int n, bool fed) const noexcept
    {
        Path& p = run.own[c][r];
        float* const l = d.row[r][0].data(); float* const rr = d.row[r][1].data();
        if (p.closed()) { if (d.live[r]) { clear (l, n); clear (rr, n); d.live[r] = false; } }
        else
        {
            if (p.line != nullptr) { p.line->process (l, rr, l, rr, n); d.live[r] = true; }
            if (p.left.moving()) for (int i = 0; i < n; ++i) { const float v = p.left.next(); p.right.next(); l[i] *= v; rr[i] *= v; }
        }
        if (fed)
        {
            const float* const a = d.sum[r][0].data(); const float* const b = d.sum[r][1].data();
            for (int i = 0; i < n; ++i) { l[i] += a[i]; rr[i] += b[i]; }
            d.live[r] = true;
        }
    }

    // keyed: the side chains in `key` are those of this column. Returns whether there was anything to play.
    // lift: while the level of the rig moves, around a block that rings (Loud).
    bool playCell (RigRun&, Desk& d, CellRun& cell, Node* node, size_t r, int n, const Transport& transport, bool keyed, const float* lift) noexcept
    {
        if (node == nullptr && ! cell.crossing && cell.gain.restsAt (1.0f)) return false;
        float* const l = d.row[r][0].data(); float* const rr = d.row[r][1].data(); NodeBuffers& scratch = d.node[r]; const float* const key = keyed ? d.key[r][0] : nullptr;
        d.live[r] = true; if (lift != nullptr) for (int i = 0; i < n; ++i) { l[i] *= lift[i]; rr[i] *= lift[i]; }

        // Around a move: fades what the block hears as well as what it says. A
        // delay would otherwise repeat the jump at its input.
        Ramp again = cell.gain;
        eased (cell.gain, l, rr, n);

        if (cell.crossing)
        {
            float* const al = d.cross[r][0].data(); float* const ar = d.cross[r][1].data();
            copyTo (al, l, n);
            copyTo (ar, rr, n);
            if (cell.leaving != nullptr) cell.leaving->process (al, ar, n, transport, scratch, meters_.overloads, keyed ? d.key[r][1] : nullptr);
            if (node != nullptr) node->process (l, rr, n, transport, scratch, meters_.overloads, key);
            for (int i = 0; i < n; ++i)
            {
                const float x = shape (cell.cross.next());
                l[i] = al[i] + x * (l[i] - al[i]);
                rr[i] = ar[i] + x * (rr[i] - ar[i]);
            }
            if (cell.cross.restsAt (1.0f)) { cell.crossing = false; cell.leaving = nullptr; ++d.crossed[r]; }
        }
        else if (node != nullptr) node->process (l, rr, n, transport, scratch, meters_.overloads, key);

        eased (again, l, rr, n); if (lift != nullptr) for (int i = 0; i < n; ++i) { const float v = 1.0f / lift[i]; l[i] *= v; rr[i] *= v; }
        return true;
    }

    void readGlobals (bool atOnce) noexcept
    {
        globalsSeen_ = globals_.changes.load (std::memory_order_acquire);
        MasterEq::Bands bands;
        for (size_t i = 0; i < bands.size(); ++i)
            bands[i] = { globals_.eq[i].on.load (std::memory_order_relaxed), globals_.eq[i].hz.load (std::memory_order_relaxed),
                         globals_.eq[i].q.load (std::memory_order_relaxed), globals_.eq[i].db.load (std::memory_order_relaxed) };
        eq_.set (bands, atOnce);
        { const auto& c = globals_.pre; GlobalSettings::Pre now; now.on = c.on.load (std::memory_order_relaxed); now.type = c.type.load (std::memory_order_relaxed); now.drive = c.drive.load (std::memory_order_relaxed); now.tone = c.tone.load (std::memory_order_relaxed); now.levelDb = c.level.load (std::memory_order_relaxed); pre_.set (now, atOnce); }
        { const auto& c = globals_.comp; GlobalSettings::Comp now; now.on = c.on.load (std::memory_order_relaxed); now.thresholdDb = c.threshold.load (std::memory_order_relaxed); now.ratio = c.ratio.load (std::memory_order_relaxed); now.attackMs = c.attack.load (std::memory_order_relaxed);
          now.releaseMs = c.release.load (std::memory_order_relaxed); now.makeupDb = c.makeup.load (std::memory_order_relaxed); now.mix = c.mix.load (std::memory_order_relaxed); comp_.set (now, atOnce); }
        const float in = globals_.inputGain.load (std::memory_order_relaxed), out = globals_.outputGain.load (std::memory_order_relaxed);
        if (atOnce) { inputGain_.snap (in); outputGain_.snap (out); audible_.snap (1.0f); rigHeard_.snap (1.0f); }
        else { inputGain_.glide (in, 2 * fade_); outputGain_.glide (out, 2 * fade_); }
        limiterOn_ = globals_.limiter.load (std::memory_order_relaxed);
        tunerMutes_ = globals_.tunerMutes.load (std::memory_order_relaxed);
    }

    SharedGlobals& globals_;
    Meters& meters_;

    std::atomic<Graph*> pending_ { nullptr };
    ReturnQueue returned_;

    // Audio thread from here on.
    Graph* current_ = nullptr;
    Graph* incoming_ = nullptr;         // waits until moving blocks are silent
    Graph* old_ = nullptr;              // still owns what fades out
    std::array<Spill, kMaxSpills> spills_;
    uint32_t stamp_ = 0;

    double fs_ = 48000.0;
    int maxBlock_ = 0, fade_ = 1;
    bool ready_ = false;

    std::array<std::vector<float>, kNumInputs> in_;
    std::array<Desk, 1 + kMaxSpills> desks_; std::array<std::vector<float>, kNumOutputs> bus_;
    Stereo a_;                          // scratch
    std::vector<float> gain_;
    static constexpr int kStaysAwake = 200; Cores* cores_ = nullptr; int shared_ = 0;      // blocks for which the helpers are still called at the start: work was shared not long ago

    uint32_t globalsSeen_ = 0;
    Ramp inputGain_, outputGain_, audible_, looperGain_, rigHeard_;
    bool limiterOn_ = true, tunerMutes_ = true, looperBefore_ = false; std::array<NoteEvent, 1024> notes_ {}; Node::Wheels wheels_ = Node::kWheels;
    MasterEq eq_;
    MasterComp comp_; MasterPre pre_;
    SafetyLimiter limiter_;
    double ppq_ = 0.0;
    float load_ = 0.0f;
    int busyBlocks_ = 0;
};
} // namespace

// ===========================================================================
struct Engine::Impl
{
    explicit Impl (const Registry& r) : registry (r), rig (std::make_shared<RigRun>()), player (shared, meters) {}

    enum class Op { structure, parameter, mix, level, row, link, tempo, control, data };
    using EditKey = std::tuple<Op, uint32_t, int, int>;

    const Registry& registry;
    RigState state;
    uint64_t sparesFor = ~0ull;         // the revision whose scenes have their second effects
    uint64_t revision = 1;
    BlockId nextId = 1;                         // never reused, also not after undo
    GlobalSettings globals;
    TunerReading reading;

    double fs = 48000.0;
    int maxBlock = 512;
    bool prepared = false;

    std::map<BlockId, std::shared_ptr<Node>> nodes;         // unknown effects have none
    std::map<BlockId, std::string> broken;                  // and those that could not be made: why
    std::map<int, std::shared_ptr<AlignDelay>> lines;       // made when first needed
    std::map<int, std::shared_ptr<LinkRun>> linkRuns;
    std::shared_ptr<RigRun> rig;

    struct Step { RigState state; uint64_t rig; bool edited; double offered; };
    std::deque<Step> undo, redo;
    struct Aside { Step mine; std::deque<Step> undo, redo; };
    std::optional<Aside> aside;                 // the player's own rig while another one is listened to
    uint64_t rigNumber = 1, lastRig = 1;
    bool edited = false;
    std::optional<EditKey> lastEdit;
    double lastEditTime = 0.0;
    bool performing = false;                    // changes by a pedal or MIDI are not undo steps
    std::optional<EditKey> gesture;             // one knob, many bindings, one step
    enum class Whole { no, waiting, kept } whole = Whole::no;       // between beginStep() and endStep(): waiting for the first change, or it is on the stack
    int leftOut = 0;                            // pinned effects that the last rig had no place for

    std::map<std::tuple<int, int, int>, float> positions;   // of every control moved so far
    std::vector<Binding> waiting;               // MIDI knobs that have not met their value yet
    int sceneBefore = 0;
    std::vector<double> taps;
    double offered = 0.0;                       // the tempo of this rig, while another one had to stay
    bool takeLater = false;
    std::function<bool()> songPlays;

    Meters meters;
    SharedGlobals shared;
    std::atomic<int> latency { 0 };
    Player player;                              // behind the nodes: it goes before them and lets go of them
    std::unique_ptr<Cores> helpers;             // last: the threads are gone before anything they could touch

    std::function<void (int)> keysCommand;

    // --- the pedals of the player ------------------------------------------
    std::vector<Binding> pedals;
    std::function<void (int)> presetCommand;
    struct Foot { bool comesUp = false, down = false; double at = 0.0; };       // down: it was pressed for the player, not for the rig
    std::map<std::tuple<int, int, int>, Foot> feet;

    void movePedal (const std::tuple<int, int, int>& control, float from, float position, bool pressed, bool released)
    {
        const auto [source, index, channel] = control;
        if (source != (int) Binding::Source::midiCc) return;
        Foot& foot = feet[control];
        const double now = std::chrono::duration<double> (Clock::now().time_since_epoch()).count();
        // Some pedals send only "on", once with each press. One that has never come up and says the same again is such a
        // one. Within a tenth of a second it is the same press, heard through two inputs.
        if (position < 0.5f) foot.comesUp = true;
        else if (! pressed && ! foot.comesUp && from == position && now - foot.at > 0.1) pressed = true;
        if (pressed) foot.at = now;
        const auto hears = [source = source, index = index, channel = channel] (const Binding& b) { return (int) b.source == source && b.sourceIndex == index && (b.midiChannel == 0 || b.midiChannel == channel); };
        // What was pressed here is let go here, also when another rig has come meanwhile and has a job for the same pedal.
        const bool taken = std::any_of (state.bindings.begin(), state.bindings.end(), hears);
        if (taken && ! (released && foot.down)) return;
        foot.down = ! released && (foot.down || pressed);
        for (const auto& b : pedals) if (hears (b)) apply (b, position, pressed, released);
    }

    // --- small things ------------------------------------------------------
    BlockState* find (BlockId id) noexcept
    {
        if (id != 0) for (auto& b : state.blocks) if (b.id == id) return &b;
        return nullptr;
    }
    BlockState* at (Cell c) noexcept
    {
        for (auto& b : state.blocks) if (b.cell == c) return &b;
        return nullptr;
    }
    Node* node (BlockId id) const noexcept
    {
        const auto it = nodes.find (id);
        return it == nodes.end() ? nullptr : it->second.get();
    }
    static bool onGrid (Cell c) noexcept { return c.row >= 0 && c.row < kRows && c.column >= 0 && c.column < kColumns; }
    // Takes the blocks and the routes of a row away, and all that points to them.
    void empty (int row)
    {
        const auto isBlockTarget = [] (Binding::Target t) { return t == Binding::Target::parameter || t == Binding::Target::enabled || t == Binding::Target::mix || t == Binding::Target::level; };
        std::vector<BlockId> gone; for (const auto& b : state.blocks) if (b.cell.row == row) gone.push_back (b.id); const auto is = [&] (BlockId id) { return std::find (gone.begin(), gone.end(), id) != gone.end(); };
        std::erase_if (state.blocks, [&] (const BlockState& b) { return is (b.id); }); for (auto& s : state.scenes) std::erase_if (s.entries, [&] (const SceneState::Entry& e) { return is (e.block); });
        std::erase_if (state.bindings, [&] (const Binding& b) { return isBlockTarget (b.target) && is (b.block); }); std::erase_if (state.links, [row] (const Link& l) { return l.fromRow == row || l.toRow == row; });
        for (auto& c : state.cuts) c[(size_t) row] = false; for (auto& b : state.blocks) if (b.sidechainRow == row) b.sidechainRow = -1;
    }
    static bool isRow (int r) noexcept   { return r >= 0 && r < kRows; }
    static float clampTo (float v, float lo, float hi, float otherwise) noexcept { return std::isnan (v) ? otherwise : std::clamp (v, lo, hi); }
    static float fader (float db) noexcept { return clampTo (db, kSilentDb, kLoudestDb, 0.0f); }

    static float allowed (const ParamSpec& s, float v) noexcept
    {
        v = clampTo (v, s.min, s.max, s.def);
        return isDiscrete (s) ? std::round (v) : v;
    }
    // One value per parameter, for an effect that is new in the rig: see fillOldValues() for
    // those from a file. More than that came from a newer version of the effect and stays.
    static void complete (const EffectInfo& info, std::vector<float>& values)
    {
        for (size_t i = 0; i < info.params.size(); ++i)
        {
            if (i >= values.size()) values.push_back (info.params[i].def);
            values[i] = allowed (info.params[i], values[i]);
        }
    }
    static std::array<int, kNumKnobs> defaultKnobs (const EffectInfo& info) noexcept
    {
        std::array<int, kNumKnobs> knobs {};
        for (int i = 0; i < kNumKnobs; ++i) knobs[(size_t) i] = i < (int) info.params.size() ? i : -1;
        return knobs;
    }

    static void clean (RowState& r) noexcept
    {
        r.inputDb = fader (r.inputDb);
        r.outputDb = fader (r.outputDb);
        r.pan = clampTo (r.pan, -1.0f, 1.0f, 0.0f);
    }
    static void clean (Link& l) noexcept
    {
        l.gainDb = fader (l.gainDb);
        l.pan = clampTo (l.pan, -1.0f, 1.0f, 0.0f);
        l.crossoverHz = clampTo (l.crossoverHz, 20.0f, 20000.0f, 250.0f);
    }
    static bool valid (const Link& l) noexcept { return l.boundary >= 0 && l.boundary < kBoundaries && isRow (l.fromRow) && isRow (l.toRow); }

    // Whatever a caller or a damaged file put into a rig, the audio thread only
    // ever sees one that makes sense.
    void clean (RigState& s)
    {
        s.bpm = std::isfinite (s.bpm) ? std::clamp (s.bpm, 20.0, 400.0) : 120.0;
        s.activeScene = std::clamp (s.activeScene, 0, kNumScenes - 1);
        for (auto& r : s.rows) clean (r);
        fillOldValues (s, registry);

        // A damaged file may hold the largest number there is, after which there is no next
        // one. Such ids are given anew; the scenes and bindings that name them lose them.
        constexpr BlockId kLargest = 0x7fffffff;
        std::vector<BlockState> blocks;
        for (auto& b : s.blocks) if (b.id <= kLargest) nextId = std::max (nextId, b.id + 1);
        for (auto& b : s.blocks)
        {
            const auto same = [&] (auto fn) { return std::any_of (blocks.begin(), blocks.end(), fn); };
            if (! onGrid (b.cell) || same ([&] (const BlockState& o) { return o.cell == b.cell; })) continue;
            if (b.id == 0 || b.id > kLargest || same ([&] (const BlockState& o) { return o.id == b.id; })) b.id = nextId++;
            b.mix = clampTo (b.mix, 0.0f, 1.0f, 1.0f);
            b.levelDb = fader (b.levelDb); b.inputDb = std::isfinite (b.inputDb) ? std::clamp (b.inputDb, -24.0f, 12.0f) : 0.0f;
            if (! isRow (b.sidechainRow)) b.sidechainRow = -1; b.keys = b.keys.tidy();
            if (const EffectDef* def = registry.find (b.effectId)) complete (def->info, b.values);
            blocks.push_back (std::move (b));
        }
        s.blocks = std::move (blocks);

        std::vector<Link> links;
        for (auto l : s.links)
        {
            clean (l);
            const bool twice = std::any_of (links.begin(), links.end(), [&] (const Link& o) { return o.boundary == l.boundary && o.fromRow == l.fromRow && o.toRow == l.toRow; });
            if (valid (l) && ! twice) links.push_back (l);
        }
        s.links = std::move (links);

        // Every drive comes with a level that brings it down to the loudness of what goes in. Behind the mix that level took
        // the dry sound down as well: at 0 % Mix a new Metal Core was 18 dB softer than the guitar. It belongs to the effect
        // alone now. A rig from before keeps its sound: where a mix is in use, in a scene or under a pedal, all stays as it was.
        for (auto& b : s.blocks)
        {
            const bool mixed = b.mix != 1.0f
                || std::any_of (s.scenes.begin(), s.scenes.end(), [&] (const SceneState& x) { return std::any_of (x.entries.begin(), x.entries.end(), [&] (const SceneState::Entry& i) { return i.block == b.id && i.mix != 1.0f; }); })
                || std::any_of (s.bindings.begin(), s.bindings.end(), [&] (const Binding& x) { return x.block == b.id && (x.target == Binding::Target::mix || (x.target == Binding::Target::parameter && x.param == kOneMix)); });
            b.dryStays = b.dryStays || ! mixed;
        }
    }

    // --- undo --------------------------------------------------------------
    // Called before a change. A drag of one control arrives as many changes; as
    // long as they follow each other within a second they are one step.
    void remember (EditKey key, bool drag)
    {
        ++revision;
        if (performing) return;
        if (whole == Whole::kept) { edited = true; return; }
        if (whole == Whole::waiting) { whole = Whole::kept; drag = false; }
        if (gesture) { key = *gesture; drag = true; }
        const double now = std::chrono::duration<double> (Clock::now().time_since_epoch()).count();
        const bool goesOn = drag && lastEdit == key && now - lastEditTime < 1.0;
        lastEditTime = now;
        const bool before = std::exchange (edited, true);
        if (goesOn) return;
        lastEdit = drag ? std::optional<EditKey> (key) : std::nullopt;
        undo.push_back ({ state, rigNumber, before, offered });
        if (undo.size() > kHistory) undo.pop_front();
        redo.clear();
    }
    void remember() { remember ({ Op::structure, 0, 0, 0 }, false); }

    void travel (std::deque<Step>& from, std::deque<Step>& to)
    {
        if (from.empty()) return;
        Step next = std::move (from.back());
        from.pop_back();
        const bool otherRig = next.rig != rigNumber;
        const double heard = state.bpm;
        to.push_back ({ std::move (state), rigNumber, edited, offered });
        become (std::move (next));
        if (otherRig) keepTempo (heard);
        player.bpm.store (state.bpm, std::memory_order_relaxed);
        syncNodes();
        publish();
    }
    void become (Step next)
    {
        const bool other = next.rig != rigNumber; state = std::move (next.state); if (other) askLevels();
        rigNumber = next.rig;
        edited = next.edited;
        offered = next.offered; takeLater = false; levelScene();
        lastEdit.reset();
        if (whole == Whole::kept) whole = Whole::waiting;       // the hand is still on it: what it does next is a step of the rig that is there now
        ++revision;
    }

    // --- another rig -------------------------------------------------------
    // Nothing is shared with the rig that still plays, not even equal effects.
    void swapIn (RigState next)
    {
        state = std::move (next);
        rigNumber = ++lastRig;
        edited = false;
        lastEdit.reset();
        if (whole == Whole::kept) whole = Whole::waiting;
        waiting.clear();
        player.bpm.store (state.bpm, std::memory_order_relaxed);
        nodes.clear();
        lines.clear();
        linkRuns.clear();
        askLevels(); newRun();
        syncNodes();
        publish();
    }

    // Whether anything runs that a jump of the tempo would throw off its beat.
    bool loopRuns() const noexcept
    {
        using S = Looper::State;
        if (player.looperUsable)
            for (int t = 0; t < Looper::kTracks; ++t)
                if (const S s = player.looper.status (t).state; s != S::empty && s != S::stopped) return true;
        return false;
    }
    bool held = false;
    TempoOwner tempoOwner() const noexcept
    {
        const bool song = songPlays && songPlays();      // while it plays its clock is the host's for the rig
        if (! song && player.hostTempo.load (std::memory_order_relaxed)) return TempoOwner::rig;
        if (loopRuns()) return TempoOwner::loop;
        if (song) return TempoOwner::song;
        if (held) return TempoOwner::held;
        if (player.drums.clock() == DrumMachine::Clock::rig && player.drums.status().running) return TempoOwner::drums;
        return TempoOwner::rig;
    }
    // Whether a tempo that was taken has to wait: a loop and a song are never pulled off their beat. A tempo that
    // is held may belong to a loop that stands still; the lock of the player gives way to the player.
    bool tempoWaits() const noexcept
    {
        const auto owner = tempoOwner();
        if (owner != TempoOwner::held) return owner == TempoOwner::loop || owner == TempoOwner::song;
        if (player.looperUsable) for (int t = 0; t < Looper::kTracks; ++t) if (player.looper.status (t).state != Looper::State::empty) return true;
        return false;
    }
    // Another rig is in `state`: it plays at the tempo that was heard, if that one has to stay, and offers its own.
    void keepTempo (double heard)
    {
        const double own = offered > 0.0 ? offered : state.bpm;
        if (tempoOwner() == TempoOwner::rig) return;
        state.bpm = heard;
        offered = std::abs (own - heard) < 0.05 || state.blocks.empty() ? 0.0 : own;    // an empty rig was made for no tempo
    }

    // --- blocks at run time ------------------------------------------------
    // How old the newest file of a resource is. Nothing when one of them is not there,
    // and `missing` says which. Paths are UTF-8 on every system. A block that plays
    // several files has one per line (see joinImpulsePaths in FileBlocks.h).
    static std::optional<std::filesystem::file_time_type> fileTime (const std::string& resource, std::string* missing = nullptr)
    {
        std::optional<std::filesystem::file_time_type> newest;
        for (size_t from = 0; from <= resource.size();)
        {
            const size_t to = std::min (resource.find ('\n', from), resource.size());
            const std::string path = resource.substr (from, to - from);
            from = to + 1;
            if (path.empty()) continue;
            std::error_code failed = std::make_error_code (std::errc::invalid_argument);
            std::filesystem::file_time_type time {};
            try { time = std::filesystem::last_write_time (std::filesystem::path (std::u8string (path.begin(), path.end())), failed); }
            catch (const std::exception&) {}    // not even a possible file name
            if (failed) { if (missing != nullptr) *missing = path; return std::nullopt; }
            newest = newest ? std::max (*newest, time) : time;
        }
        return newest;
    }

    // Every line of a resource where it is now; empty when one of them is nowhere.
    static std::string whereNow (const std::string& resource)
    {
        std::string all;
        for (size_t from = 0; from <= resource.size();)
        {
            const size_t to = std::min (resource.find ('\n', from), resource.size());
            const std::string path = resource.substr (from, to - from), now = path.empty() ? path : file::find (path);
            if (now.empty() && ! path.empty()) return {};
            all += (from > 0 ? "\n" : "") + now;
            from = to + 1;
        }
        return all;
    }

    // What the player made inside an instrument. One without it has nothing to do with the text, and keeps it.
    static bool workInto (Node& n, const std::string& text, std::string& error)
    {
        auto* own = dynamic_cast<OwnWork*> (n.effect.get());
        if (own == nullptr) { n.data = text; if (text.empty()) return true; error = "This block has nothing of its own to edit."; return false; }
        std::string why;
        bool done = false;
        try { done = own->loadData (text, why); }
        catch (const std::exception& e) { why = e.what(); }
        if (done) { n.data = text; n.dataTried.clear(); return true; }
        error = why.empty() ? "What was made in this instrument could not be read." : why;
        n.dataTried = text;
        return false;
    }

    static bool loadInto (Node& n, const std::string& path, std::string& error)
    {
        std::string why;
        bool done = false;
        try { done = n.effect->loadResource (path, why); }
        catch (const std::exception& e) { why = e.what(); }
        std::string missing = path;
        const auto time = fileTime (path, &missing);
        // Moved or renamed folders: the same files where the app finds them now. The rig keeps the path it has.
        if (! done && ! time)
            if (const std::string now = whereNow (path); ! now.empty())
            {
                try { done = n.effect->loadResource (now, why); }
                catch (const std::exception& e) { why = e.what(); }
            }
        if (done) { n.resource = path; n.resourceTime = time.value_or (std::filesystem::file_time_type {}); n.resourceTried.clear(); n.resourceError.clear(); n.resourceMissing.clear(); return true; }

        // The most common reason deserves a plain sentence, whatever the effect says.
        error = ! time ? "The file \"" + missing + "\" was not found." : (why.empty() ? "The file \"" + path + "\" could not be loaded." : why);
        n.resourceTried = path;
        n.resourceError = error;
        n.resourceMissing = time ? std::string() : missing;
        return false;
    }

    // One effect that cannot be made costs its own block and not the whole rig.
    std::shared_ptr<Node> makeNode (const BlockState& b)
    {
        const EffectDef* def = registry.find (b.effectId);
        if (def == nullptr || ! def->create) return nullptr;
        std::string why;
        try
        {
            auto n = std::make_shared<Node> (b.id, *def);
            if (n->effect != nullptr)
            {
                n->push (b);
                n->prepare (fs, maxBlock);
                std::string kept;           // in the node: troubles() tells it
                bool news = ! b.resource.empty() && loadInto (*n, b.resource, kept);
                if (! b.data.empty() && workInto (*n, b.data, kept)) news = true;
                if (news) n->settle();
                if (b.inputDb < -1.0f) n->warm();
                return n;
            }
        }
        catch (const std::exception& e) { why = e.what(); }
        catch (...) {}
        broken[b.id] = "The effect could not be started" + (why.empty() ? std::string (".") : ": " + why);
        return nullptr;
    }

    // Gives every block of the state its node: the one it has, or a new one.
    void syncNodes()
    {
        std::map<BlockId, std::shared_ptr<Node>> next;
        broken.clear();
        for (const auto& b : state.blocks)
        {
            const auto it = nodes.find (b.id);
            // A file cannot be taken out of an effect again, only another put in.
            const bool keep = it != nodes.end() && it->second->def.info.id == b.effectId && ! (b.resource.empty() && ! it->second->resource.empty());
            if (keep)
            {
                it->second->push (b);
                std::string ignored;
                if (b.resource != it->second->resource && b.resource != it->second->resourceTried) loadInto (*it->second, b.resource, ignored);
                if (b.data != it->second->data && (b.data.empty() || b.data != it->second->dataTried)) workInto (*it->second, b.data, ignored);
                next[b.id] = it->second;
            }
            else if (auto n = makeNode (b)) next[b.id] = std::move (n);
        }
        nodes = std::move (next);
    }

    // --- state -> graph ----------------------------------------------------
    AlignDelay* lineOf (std::shared_ptr<AlignDelay>& line, int delay, Graph& g) const
    {
        if (line == nullptr && delay == 0) return nullptr;
        if (line == nullptr || line->maxDelay() < delay)
        {
            line = std::make_shared<AlignDelay>();
            line->prepare (delay, maxBlock, (int) (0.010 * fs));
        }
        g.keep.push_back (line);
        return line.get();
    }
    Graph::PathStep path (int key, int delay, float left, float right, Graph& g)
    {
        AlignDelay* line = nullptr;
        if (delay > 0 || lines.count (key) != 0) line = lineOf (lines[key], delay, g);
        return { line, delay, left, right };
    }
    static int linkKey (const Link& l) noexcept { return 1000 + (l.boundary * kRows + l.fromRow) * kRows + l.toRow; }

    std::unique_ptr<Graph> compile()
    {
        auto g = std::make_unique<Graph>();
        g->rig = rig;

        // A link that is gone takes its delay line with it: while it fades out, a
        // new one in the same place must not write into the same line.
        std::erase_if (linkRuns, [&] (const auto& entry)
        {
            const bool gone = std::none_of (state.links.begin(), state.links.end(), [&] (const Link& l) { return linkKey (l) == entry.first; });
            if (gone) lines.erase (entry.first);
            return gone;
        });

        // `late` is how far a signal is behind the input. Rows without any input
        // do not count: an idle row must not hold back the others.
        struct Signal { bool live = false; int late = 0; };
        std::array<Signal, kRows> now;
        for (size_t r = 0; r < kRows; ++r)
        {
            const RowState& row = state.rows[r];
            auto& step = g->rows[r];
            step.gain = faderGain (row.inputDb);
            switch (row.source)
            {
                case RowSource::none:                                      break;
                case RowSource::guitarStereo: step.input = { 0, 1 };       break;
                case RowSource::guitarLeft:   step.input = { 0, 0 };       break;
                case RowSource::guitarRight:  step.input = { 1, 1 };       break;
                case RowSource::mic:          step.input = { 2, 2 };       break;
                case RowSource::aux:          step.input = { 3, 3 };       break;
                case RowSource::returnStereo: step.input = { 4, 5 };       break;
            }
            now[r].live = row.source != RowSource::none;
        }

        for (int c = 0; c < kBoundaries; ++c)
        {
            const auto before = now;
            const auto& cuts = state.cuts[(size_t) c];
            for (int r = 0; r < kRows; ++r)
            {
                Signal s = cuts[(size_t) r] ? Signal {} : before[(size_t) r];
                for (const auto& l : state.links)
                    if (l.boundary == c && l.toRow == r && before[(size_t) l.fromRow].live) s = { true, std::max (s.late, before[(size_t) l.fromRow].late) };
                now[(size_t) r] = s;
            }
            for (int r = 0; r < kRows; ++r)
            {
                const bool passes = ! cuts[(size_t) r];
                const int delay = passes && before[(size_t) r].live ? now[(size_t) r].late - before[(size_t) r].late : 0;
                const float gain = passes ? 1.0f : 0.0f;
                g->own[(size_t) c][(size_t) r] = path (c * kRows + r, delay, gain, gain, *g);
            }
            g->firstLink[(size_t) c] = g->links.size();
            for (const auto& l : state.links)
            {
                if (l.boundary != c) continue;
                auto& run = linkRuns[linkKey (l)];
                if (run == nullptr) run = std::make_shared<LinkRun>();
                g->keep.push_back (run);
                const Signal& from = before[(size_t) l.fromRow];
                const float gain = faderGain (l.gainDb) * (l.invert ? -1.0f : 1.0f);
                g->links.push_back ({ run.get(), c, l.fromRow, l.toRow,
                                      path (linkKey (l), from.live ? now[(size_t) l.toRow].late - from.late : 0, gain * panLeft (l.pan), gain * panRight (l.pan), *g),
                                      l.band, l.crossoverHz });
            }
            g->firstLink[(size_t) c + 1] = g->links.size();

            if (c == kColumns) break;
            const auto here = now;      // the side chains listen in front of the column
            for (const auto& b : state.blocks)
            {
                const auto it = nodes.find (b.id);
                if (b.cell.column != c || it == nodes.end()) continue;
                Node& n = *it->second;
                auto& step = g->cells[(size_t) b.cell.row][(size_t) c];
                step = { &n, lineOf (n.delay, n.latency, *g), n.latency };
                if (isRow (b.sidechainRow))
                {
                    // An earlier row waits for this one. A later one cannot be hurried.
                    const Signal& own = here[(size_t) b.cell.row]; const Signal& other = here[(size_t) b.sidechainRow];
                    step.side = b.sidechainRow;
                    step.sideDelay = own.live && other.live ? std::max (0, own.late - other.late) : 0;
                    step.sideLine = lineOf (n.sideDelay, step.sideDelay, *g);
                }
                else if (n.sideDelay != nullptr) g->keep.push_back (n.sideDelay);
                g->keep.push_back (it->second);
                if (now[(size_t) b.cell.row].live) now[(size_t) b.cell.row].late += n.latency;
            }
        }

        // The rows meet once more in each output. The send is not held back for the
        // main output: it feeds hardware, where every millisecond counts.
        const bool soloed = std::any_of (state.rows.begin(), state.rows.end(), [] (const RowState& r) { return r.solo; });
        std::array<Signal, kSinks> bus;
        const auto feeds = [] (RowSink sink, size_t s) { return sink == RowSink::both || sink == (s == 0 ? RowSink::main : RowSink::send); };
        for (size_t s = 0; s < kSinks; ++s)
            for (size_t r = 0; r < kRows; ++r)
                if (now[r].live && feeds (state.rows[r].sink, s)) bus[s] = { true, std::max (bus[s].late, now[r].late) };
        for (size_t s = 0; s < kSinks; ++s)
            for (size_t r = 0; r < kRows; ++r)
            {
                const RowState& row = state.rows[r];
                const bool wanted = feeds (row.sink, s);
                const float gain = wanted && ! row.mute && (! soloed || row.solo) ? faderGain (row.outputDb) : 0.0f;
                g->rows[r].sink[s] = path (500 + (int) (r * kSinks + s), wanted && now[r].live ? bus[s].late - now[r].late : 0, gain * panLeft (row.pan), gain * panRight (row.pan), *g);
            }
        markRinging (*g); g->keys = keysRows (state); g->latency = bus[0].live ? bus[0].late : bus[1].late;
        return g;
    }

    // Which echoes and rooms, and what else is late by a few hundredths of a second, hold a sound that is as loud as it is going to be: those with no drive, fuzz or amp behind them, on any way the signal takes from
    // there. What rings in front of an amp is only as loud as the amp makes it now.
    static bool isRinging (std::string_view id) noexcept { for (const std::string_view kind : { "delay.", "reverb.", "grain.", "texture.", "modulation.", "pitch.", "cab." }) if (id.starts_with (kind)) return true; return false; }
    static bool isDirty (std::string_view id) noexcept   { for (const std::string_view kind : { "drive.", "fuzz.", "amp.", "file." }) if (id.starts_with (kind)) return true; return false; }
    void markRinging (Graph& g) const
    {
        std::array<bool, kRows> dirt {}; const auto plays = [&] (const BlockState& b) { return b.enabled || std::any_of (state.scenes.begin(), state.scenes.end(), [&] (const SceneState& s) { return std::any_of (s.entries.begin(), s.entries.end(), [&] (const SceneState::Entry& e) { return e.block == b.id && e.enabled; }); }); };
        for (int c = kColumns; c >= 0; --c)
        {
            if (c < kColumns) for (const auto& b : state.blocks) if (b.cell.column == c && isRow (b.cell.row)) { auto& d = dirt[(size_t) b.cell.row]; g.cells[(size_t) b.cell.row][(size_t) c].rings = isRinging (b.effectId) && ! d; d = d || (isDirty (b.effectId) && plays (b)); }
            const auto behind = dirt; for (int r = 0; r < kRows; ++r) { bool d = ! state.cuts[(size_t) c][(size_t) r] && behind[(size_t) r]; for (const auto& l : state.links) d = d || (l.boundary == c && l.fromRow == r && behind[(size_t) l.toRow]); dirt[(size_t) r] = d; }
        }
    }

    void publish()
    {
        auto g = compile();
        latency.store (g->latency, std::memory_order_relaxed);
        if (prepared) player.post (std::move (g));
    }

    // --- values ------------------------------------------------------------
    void notify (Node& n) const noexcept { n.changes.fetch_add (1, std::memory_order_release); }

    void parameter (BlockId id, int index, float value)
    {
        BlockState* b = find (id);
        const EffectDef* def = b != nullptr ? registry.find (b->effectId) : nullptr;
        if (def == nullptr || index < 0 || index >= (int) def->info.params.size() || std::isnan (value)) return;
        value = allowed (def->info.params[(size_t) index], value);
        if (b->values[(size_t) index] == value) return;
        remember ({ Op::parameter, id, index, 0 }, true);
        b->values[(size_t) index] = value;
        if (Node* n = node (id)) n->turn (*b, (size_t) index);
    }
    // The Mix of a delay or a reverb: its own dial, its levels together, or what is around the block.
    void oneMix (BlockId id, float mix)
    {
        const BlockState* b = find (id); const EffectDef* def = b != nullptr ? registry.find (b->effectId) : nullptr; if (def == nullptr || std::isnan (mix)) return;
        const auto one = OneMix::of (def->info); if (one.kind == OneMix::Kind::around) { setMix (id, mix); return; }
        for (const auto& [p, v] : one.set (def->info, b->values, mix)) parameter (id, p, v);
    }
    std::optional<double> oneMixNow (const BlockState& b) const
    {
        const EffectDef* def = registry.find (b.effectId); const auto one = def != nullptr ? OneMix::of (def->info) : OneMix(); if (! one.any()) return {};
        return (double) one.read (def->info, b.values, b.mix);
    }
    void enable (BlockId id, bool on)
    {
        BlockState* b = find (id);
        if (b == nullptr || b->enabled == on) return;
        remember();
        b->enabled = on;
        if (Node* n = node (id)) { n->enabled.store (on, std::memory_order_relaxed); notify (*n); }
    }
    void setMix (BlockId id, float mix)
    {
        BlockState* b = find (id);
        if (b == nullptr || std::isnan (mix)) return;
        mix = std::clamp (mix, 0.0f, 1.0f);
        if (b->mix == mix) return;
        remember ({ Op::mix, id, 0, 0 }, true);
        b->mix = mix;
        if (Node* n = node (id)) { n->mix.store (mix, std::memory_order_relaxed); notify (*n); }
    }
    void setInput (BlockId id, float db)
    {
        BlockState* b = find (id); if (b == nullptr || std::isnan (db)) return; db = std::clamp (db, -24.0f, 12.0f); if (b->inputDb == db) return;
        remember ({ Op::level, id, 1, 0 }, true); b->inputDb = db; if (Node* n = node (id)) { n->drive.store (std::pow (10.0f, db / 20.0f), std::memory_order_relaxed); notify (*n); }
    }
    void setLevel (BlockId id, float db)
    {
        BlockState* b = find (id);
        if (b == nullptr || std::isnan (db)) return;
        db = fader (db);
        if (b->levelDb == db) return;
        remember ({ Op::level, id, 0, 0 }, true);
        b->levelDb = db;
        if (Node* n = node (id)) { n->level.store (faderGain (db), std::memory_order_relaxed); notify (*n); }
    }
    void tempo (double bpm, bool undoable)
    {
        if (! std::isfinite (bpm)) return;
        bpm = std::clamp (bpm, 20.0, 400.0);
        if (state.bpm == bpm) { offered = 0.0; takeLater = false; return; }
        if (undoable) remember ({ Op::tempo, 0, 0, 0 }, true); else ++revision;
        offered = 0.0; takeLater = false;       // whoever sets a tempo has answered
        state.bpm = bpm;
        player.bpm.store (bpm, std::memory_order_relaxed);
    }
    // Averages the latest taps. After a pause, or a tap far off the beat so far,
    // a new count begins. Two quick ones are a double click or a switch that bounces, not a beat: faster than 200 it takes a third one that agrees.
    void tap (double now)
    {
        if (! std::isfinite (now)) return;
        if (! taps.empty())
        {
            const double gap = now - taps.back();
            const double usual = taps.size() < 2 ? gap : (taps.back() - taps.front()) / (double) (taps.size() - 1);
            if (gap < 0.19) { if (gap < 0.0) taps.clear(); else return; }
            else if (gap > 2.5) taps.clear();
            else if (std::abs (gap - usual) > 0.3 * usual) taps.erase (taps.begin(), taps.end() - 1);
        }
        taps.push_back (now);
        if (taps.size() > 6) taps.erase (taps.begin());
        if (taps.size() >= 3 || (taps.size() == 2 && taps[1] - taps[0] >= 0.3)) tempo (60.0 * (double) (taps.size() - 1) / (taps.back() - taps.front()), false);
    }

    // Each scene is as loud as it is meant to be: what it lacks comes with it.
    std::array<float, kNumScenes> sceneGains {}, keysGains {};
    using Gains = std::array<float, kNumScenes>; std::function<void (const RigState&, Gains&, Gains&)> levelsOf;       // asked for every other rig, before it is heard
    static Gains safe (const Gains& db, float most) { Gains to {}; for (size_t i = 0; i < db.size(); ++i) to[i] = std::isfinite (db[i]) ? std::clamp (db[i], -40.0f, most) : 0.0f; return to; }
    void askLevels() { if (! levelsOf) return; Gains a {}, b {}; levelsOf (state, a, b); sceneGains = safe (a, 24.0f); keysGains = safe (b, 40.0f); }
    std::pair<float, float> levelNow() const noexcept { const auto at = (size_t) std::clamp (state.activeScene, 0, kNumScenes - 1); return { (float) dsp::dbToGain (sceneGains[at]), (float) dsp::dbToGain (keysGains[at]) }; }
    void levelScene() noexcept { const auto [all, keys] = levelNow(); rig->level.wanted.store (all, std::memory_order_relaxed); rig->keys.wanted.store (keys, std::memory_order_relaxed); }
    void newRun() { auto run = std::make_shared<RigRun>(); const auto [all, keys] = levelNow(); run->level.start (all); run->keys.start (keys); rig = std::move (run); }
    // The rows that nothing but instruments plays: no input, and no other row that has one.
    std::array<bool, kRows> keysRows (const RigState& s) const
    {
        std::array<bool, kRows> keys {}; for (const auto& b : s.blocks) if (const auto* d = registry.find (b.effectId); d != nullptr && d->info.instrument) keys[(size_t) b.cell.row] = true;
        for (int r = 0; r < kRows; ++r) if (s.rows[(size_t) r].source != RowSource::none) keys[(size_t) r] = false;
        for (int turn = 0; turn < kRows; ++turn) for (const auto& l : s.links) if (! keys[(size_t) l.fromRow] && l.fromRow != l.toRow) keys[(size_t) l.toRow] = false;
        return keys;
    }

    void scene (int index)
    {
        if (index < 0 || index >= kNumScenes) return;
        remember();
        state.activeScene = index; levelScene();
        const SceneState& s = state.scenes[(size_t) index];
        for (const auto& e : s.entries)
        {
            BlockState* b = find (e.block);
            if (b == nullptr) continue;     // removed since the scene was stored
            b->enabled = e.enabled;
            b->mix = clampTo (e.mix, 0.0f, 1.0f, b->mix);
            b->levelDb = clampTo (e.levelDb, kSilentDb, kLoudestDb, b->levelDb);
            const EffectDef* def = registry.find (b->effectId);
            for (size_t i = 0; i < e.values.size() && i < b->values.size(); ++i)
                b->values[i] = def != nullptr && i < def->info.params.size() ? allowed (def->info.params[i], e.values[i]) : e.values[i];
            if (Node* n = node (b->id)) if (! n->exchange (*b)) n->push (*b);
        }
    }

    // One at a time: a second effect for every block that a scene moves far (Node::exchange).
    void makeSpares()
    {
        if (sparesFor == revision) return;
        for (const auto& b : state.blocks)
        {
            Node* const n = node (b.id); if (n == nullptr || n->spare != nullptr || ! n->exchangeable()) continue;
            std::vector<std::pair<const std::vector<float>*, float>> ways { { &b.values, faderGain (b.levelDb) } }; for (const auto& s : state.scenes) for (const auto& e : s.entries) if (e.block == b.id && e.enabled) ways.push_back ({ &e.values, faderGain (e.levelDb) });
            for (size_t i = 0; i < ways.size(); ++i) for (size_t j = 0; j < i; ++j) if (n->far (*ways[i].first, ways[i].second, *ways[j].first, ways[j].second)) { if (n->makeSpare()) return; i = ways.size() - 1; break; }
        }
        sparesFor = revision;
    }

    // --- controls ----------------------------------------------------------
    // The travel of a level is that of a volume pedal: silence at the heel, 0 dB
    // in the middle, +12 dB at the toe.
    static float levelAt (double travel) noexcept      { return travel < 0.002 ? kSilentDb : (float) (12.0 + 40.0 * std::log10 (travel)); }
    static double travelOfLevel (float db) noexcept    { return db <= kSilentDb ? 0.0 : std::clamp (std::pow (10.0, (db - 12.0) / 40.0), 0.0, 1.0); }

    // Whether a knob that went from one position to the other has met the value it moves. Where it
    // set the value itself a moment ago, it has. Switches and commands have nothing to wait for.
    bool meets (const Binding& b, float from, float to)
    {
        constexpr double kNear = 0.012;         // one and a half steps of a MIDI controller
        const BlockState* block = find (b.block);
        if (block == nullptr) return true;
        const double least = std::min (b.from, b.to), most = std::max (b.from, b.to), x = dsp::lerp (b.from, b.to, from), y = dsp::lerp (b.from, b.to, to);
        const double lo = std::max (0.0, std::min (x, y) - kNear), hi = std::min (1.0, std::max (x, y) + kNear);
        const auto between = [&] (double at) { at = std::clamp (at, least, most); return at >= lo && at <= hi; };    // a value the knob cannot reach is met at its end
        switch (b.target)
        {
            case Binding::Target::parameter:
            {
                if (b.param == kOneMix) { const auto at = oneMixNow (*block); return ! at || between (*at); }
                const EffectDef* def = registry.find (block->effectId);
                if (def == nullptr || b.param < 0 || b.param >= (int) def->info.params.size()) return true;
                const ParamSpec& s = def->info.params[(size_t) b.param];
                const float now = block->values[(size_t) b.param];
                if (! isDiscrete (s)) return between (travelOf (s, now));
                const float first = allowed (s, (float) valueAt (s, lo)), last = allowed (s, (float) valueAt (s, hi)), low = allowed (s, (float) valueAt (s, least)), high = allowed (s, (float) valueAt (s, most));
                const float goal = std::clamp (now, low, high);
                return goal >= first && goal <= last;
            }
            case Binding::Target::mix:   return between (block->mix);
            case Binding::Target::level: return between (travelOfLevel (block->levelDb));
            default: return true;
        }
    }

    void apply (const Binding& b, float position, bool pressed, bool released)
    {
        const bool momentarySwitch = b.source == Binding::Source::footswitch || b.source == Binding::Source::midiCc;
        const bool toggles = b.latching && momentarySwitch;
        const double travel = dsp::lerp (b.from, b.to, position);

        // A latching footswitch jumps between both ends of a value; anything else
        // moves along with the control.
        const auto move = [&] (double current, auto&& set)
        {
            if (! (b.latching && b.source == Binding::Source::footswitch)) set (travel);
            else if (pressed) set (std::abs (current - b.to) < std::abs (current - b.from) ? (double) b.from : (double) b.to);
        };

        BlockState* block = find (b.block);
        switch (b.target)
        {
            case Binding::Target::parameter:
            {
                if (b.param == kOneMix) { if (const auto at = block != nullptr ? oneMixNow (*block) : std::nullopt) move (*at, [&] (double t) { oneMix (b.block, (float) t); }); return; }
                const EffectDef* def = block != nullptr ? registry.find (block->effectId) : nullptr;
                if (def == nullptr || b.param < 0 || b.param >= (int) def->info.params.size()) return;
                const ParamSpec& s = def->info.params[(size_t) b.param];
                move (travelOf (s, block->values[(size_t) b.param]), [&] (double t) { parameter (b.block, b.param, (float) valueAt (s, t)); });
                return;
            }
            case Binding::Target::enabled:
                if (block == nullptr) return;
                if (! toggles) enable (b.block, travel >= 0.5);
                else if (pressed) enable (b.block, ! block->enabled);
                return;
            case Binding::Target::mix:
                if (block != nullptr) move (block->mix, [&] (double t) { setMix (b.block, (float) t); });
                return;
            case Binding::Target::level:
                if (block != nullptr) move (travelOfLevel (block->levelDb), [&] (double t) { setLevel (b.block, levelAt (t)); });
                return;
            case Binding::Target::scene:
                if (pressed) { sceneBefore = state.activeScene; scene (b.param); }
                else if (released && ! b.latching) scene (sceneBefore);
                return;
            case Binding::Target::tempoTap:
                if (pressed) tap (std::chrono::duration<double> (Clock::now().time_since_epoch()).count());
                return;
            case Binding::Target::looper:
                if (! b.latching && (pressed || released)) { player.looper.holdCommand (b.param, pressed); return; }
                if (pressed) player.looper.performCommand (b.param);
                return;
            case Binding::Target::drums:
                if (pressed && b.param >= 0 && b.param < (int) DrumCommand::count) player.drums.command ((DrumCommand) b.param);
                return;
            case Binding::Target::keys:
                if (pressed && keysCommand) keysCommand (b.param);
                return;
            case Binding::Target::preset:
                if (pressed && presetCommand) presetCommand (b.param);
                return;
            case Binding::Target::tuner:
                if (! toggles) tunerActive (travel >= 0.5);
                else if (pressed) tunerActive (! shared.tunerActive.load (std::memory_order_relaxed));
                return;
        }
    }

    // What the looper calls a beat and a bar follows the drums while they are switched on.
    void followMeter()
    {
        const DrumMachine& drums = player.drums;
        if (! player.looperUsable || drums.clock() == DrumMachine::Clock::own) return;
        const auto now = drums.status();
        if (! now.armed) return;
        const DrumMeter meter = drums.mode() == DrumMachine::Mode::metronome ? drums.metronomeMeter() : drums.meter (now.pattern >= 0 ? now.pattern : drums.selectedPattern());

        // Even groups up to a dotted quarter are counted as one beat each, as in 6/8. Uneven
        // ones, as in 7/8, and long ones, as in 4/4 felt in two, are counted out in units.
        int groups = 0;
        bool even = true;
        for (const auto g : meter.groups) if (g != 0) { ++groups; even = even && g == meter.groups[0]; }
        Looper::Settings s = player.looper.settings();
        const int beats = even && groups > 0 && meter.quarters() / groups <= 1.5 ? groups : meter.beats;
        const double quarters = meter.quarters() / beats;
        if (s.beatsPerBar == beats && s.beatQuarters == quarters) return;
        s.beatsPerBar = beats;
        s.beatQuarters = quarters;
        player.looper.setSettings (s);
    }

    void tunerActive (bool on)
    {
        if (on == shared.tunerActive.load (std::memory_order_relaxed)) return;
        player.tuner.restart();
        reading = {};
        shared.tunerActive.store (on, std::memory_order_relaxed);
    }
};

// ===========================================================================
Engine::Engine (const Registry& registry) : impl_ (std::make_unique<Impl> (registry)) {}
Engine::~Engine() = default;

// Not while process() runs, like every prepare() here.
void Engine::useCores (int helpers, bool always)
{
    Impl& m = *impl_; m.player.shareAll.store (always, std::memory_order_relaxed); if (helpers < 0) helpers = Cores::suggested(); if (helpers == 0) { m.player.helpers.store (nullptr, std::memory_order_release); return; }
    // Threads that were made stay until the engine goes: the audio thread may still be in the middle of a block with them.
    if (m.helpers == nullptr) m.helpers = std::make_unique<Cores> (helpers); m.player.helpers.store (m.helpers.get(), std::memory_order_release);
}
int Engine::cores() const noexcept { const auto* c = impl_->player.helpers.load (std::memory_order_acquire); return c != nullptr ? c->helpers() : 0; }

void Engine::prepare (double sampleRate, int maxBlock)
{
    Impl& m = *impl_;
    m.player.drop();
    const bool newRate = sampleRate != m.fs;
    m.fs = sampleRate;
    m.maxBlock = std::max (1, maxBlock); m.sparesFor = ~0ull;
    m.newRun();
    m.lines.clear();
    m.linkRuns.clear();
    for (auto it = m.nodes.begin(); it != m.nodes.end();)
    {
        auto& n = it->second;
        try { n->prepare (m.fs, m.maxBlock); }
        catch (const std::exception& e) { m.broken[it->first] = std::string ("The effect could not be started: ") + e.what(); it = m.nodes.erase (it); continue; }
        ++it;
        // For effects that convert their file to the sample rate when they load it.
        // If the file is gone by now, the effect keeps what it has.
        std::string ignored;
        bool news = newRate && ! n->resource.empty() && Impl::loadInto (*n, std::string (n->resource), ignored);
        if (newRate && ! n->data.empty() && Impl::workInto (*n, std::string (n->data), ignored)) news = true;
        if (news) n->settle();
    }
    auto g = m.compile();
    m.latency.store (g->latency, std::memory_order_relaxed);
    m.player.prepare (m.fs, m.maxBlock, std::move (g));
    m.prepared = true;
}

void Engine::process (const AudioIO& io) noexcept  { impl_->player.process (io); }
int  Engine::latencySamples() const noexcept       { return impl_->latency.load (std::memory_order_relaxed); }

void Engine::collectGarbage()
{
    Impl& m = *impl_;
    m.player.collect();
    bool late = false;
    for (auto& [id, n] : m.nodes)
    {
        n->effect->collectGarbage();
        // Some effects change their latency with a setting or a file.
        const int now = n->latencyNow.load (std::memory_order_relaxed);
        if (now != n->latency) { n->latency = now; late = true; }
    }
    m.makeSpares();
    if (late) m.publish();
    if (m.takeLater && ! m.tempoWaits()) m.tempo (m.offered, true);
    if (m.player.looperUsable) m.player.looper.idle();
    m.followMeter();
    if (m.shared.tunerActive.load (std::memory_order_relaxed)) m.reading = m.player.tuner.analyse (m.globals.tunerReferenceHz);
}

const RigState& Engine::state() const noexcept     { return impl_->state; }
uint64_t Engine::revision() const noexcept         { return impl_->revision; }
uint64_t Engine::rigNumber() const noexcept        { return impl_->rigNumber; }
bool Engine::edited() const noexcept               { return impl_->edited; }

void Engine::load (RigState rig, bool undoable)
{
    Impl& m = *impl_;
    m.clean (rig);
    if (m.aside)                    // the step of undo is the player's rig and not the one that was only listened to
    {
        m.undo = std::move (m.aside->undo);
        m.redo = std::move (m.aside->redo);
        m.become (std::move (m.aside->mine));
        m.aside.reset();
    }
    const double heard = m.state.bpm;
    if (m.whole == Impl::Whole::kept) m.whole = Impl::Whole::waiting;       // another preset is never part of what a hand is doing
    if (undoable) m.remember();
    else
    {
        ++m.revision;
        m.undo.clear();             // the steps belong to the other preset
        m.redo.clear();
    }
    m.offered = 0.0; m.takeLater = false;
    m.leftOut = undoable ? carryPinned (m.state, rig) : 0;      // a project brings its own pins
    for (const auto& b : rig.blocks) m.nextId = std::max (m.nextId, b.id + 1);
    m.state = std::move (rig);
    if (undoable) m.keepTempo (heard);      // a project or a session brings its own, with all that runs
    m.swapIn (std::move (m.state));
}

Beside Engine::addBeside (RigState other, float gainDb, float keysDb)
{
    Impl& m = *impl_; if (m.aside) return {};       // the other one is only listened to
    m.clean (other); RigState next = m.state; const auto keys = m.keysRows (other); std::array<float, kRows> gains; for (size_t i = 0; i < gains.size(); ++i) gains[i] = gainDb + (keys[i] ? keysDb - keysGain() : 0.0f); auto r = layBeside (other, next, gains, m.nextId); if (! r.done) return r;
    m.remember(); m.state = std::move (next); m.nextId += (BlockId) other.blocks.size(); m.syncNodes(); m.publish(); return r;
}

void Engine::audition (RigState rig)
{
    Impl& m = *impl_;
    m.clean (rig);
    if (! m.aside)
    {
        m.aside.emplace (Impl::Aside { { m.state, m.rigNumber, m.edited, m.offered }, std::move (m.undo), std::move (m.redo) });
        m.undo.clear();
        m.redo.clear();
    }
    if (m.tempoOwner() != TempoOwner::rig) rig.bpm = m.aside->mine.state.bpm;
    m.leftOut = carryPinned (m.aside->mine.state, rig);
    for (const auto& b : rig.blocks) m.nextId = std::max (m.nextId, b.id + 1);
    m.offered = 0.0; m.takeLater = false;
    ++m.revision;
    m.swapIn (std::move (rig));
}

void Engine::endAudition()
{
    Impl& m = *impl_;
    if (! m.aside) return;
    m.undo = std::move (m.aside->undo);
    m.redo = std::move (m.aside->redo);
    m.become (std::move (m.aside->mine));
    m.aside.reset();
    m.player.bpm.store (m.state.bpm, std::memory_order_relaxed);
    m.syncNodes();
    m.publish();
}
const RigState& Engine::ownState() const noexcept { return impl_->aside ? impl_->aside->mine.state : impl_->state; }

// The name belongs to the file: undoing an edit must not turn it back into that of
// another preset, which the next save would then overwrite.
void Engine::setName (const std::string& name)
{
    Impl& m = *impl_;
    auto& state = m.aside ? m.aside->mine.state : m.state;
    const std::string old = state.name;
    if (old == name) return;
    const auto number = m.aside ? m.aside->mine.rig : m.rigNumber;
    const auto rename = [&] (std::deque<Impl::Step>& steps) { for (auto& s : steps) if (s.rig == number) s.state.name = name; };
    rename (m.aside ? m.aside->undo : m.undo);
    rename (m.aside ? m.aside->redo : m.redo);
    state.name = name;
    ++m.revision;
}

// --- blocks ----------------------------------------------------------------
namespace
{
// Frees a cell beside `at` and returns its column, or -1 when nothing can give way.
// The cell of `mover`, the block that is about to go there, counts as free.
int makeRoom (RigState& s, BlockId mover, Cell at, bool after)
{
    const auto held = [&] (int c) -> BlockState*
    {
        for (auto& b : s.blocks) if (b.id != mover && b.cell == Cell { at.row, c }) return &b;
        return nullptr;
    };
    // Pushing a block across a split, a merge or a cut would change what it is fed with.
    const auto wall = [&] (int boundary)
    {
        return s.cuts[(size_t) boundary][(size_t) at.row]
            || std::any_of (s.links.begin(), s.links.end(), [&] (const Link& l) { return l.boundary == boundary && (l.fromRow == at.row || l.toRow == at.row); });
    };
    int lo = at.column, hi = at.column + 1;                 // the stretch between two walls: columns lo to hi - 1
    while (lo > 0 && ! wall (lo)) --lo;
    while (hi < kColumns && ! wall (hi)) ++hi;

    const int edge = at.column + (after ? 1 : 0);           // the boundary where the block goes in
    int right = edge, left = edge - 1;                      // the nearest free cell on either side
    while (right < hi && held (right) != nullptr) ++right;
    while (left >= lo && held (left) != nullptr) --left;
    const bool canRight = right < hi, canLeft = left >= lo;

    int own = -1;
    for (const auto& b : s.blocks) if (b.id == mover && b.cell.row == at.row) own = b.cell.column;
    // Reordering closes the gap that the block leaves; otherwise as few as possible move.
    const bool goLeft = canLeft && (left == own || ! canRight || (right != own && edge - 1 - left < right - edge));
    if (goLeft)   { for (int c = left; c < edge - 1; ++c) held (c + 1)->cell.column = c; return edge - 1; }
    if (canRight) { for (int c = right; c > edge; --c) held (c - 1)->cell.column = c; return edge; }

    // The stretch is full: a new column for all rows, so that every split stays where it was
    // in the signal. This takes an empty first or last column.
    const auto empty = [&] (int c) { return std::none_of (s.blocks.begin(), s.blocks.end(), [&] (const BlockState& b) { return b.id != mover && b.cell.column == c; }); };
    const auto routed = [&] (int boundary)
    {
        const auto& cuts = s.cuts[(size_t) boundary];
        return std::find (cuts.begin(), cuts.end(), true) != cuts.end()
            || std::any_of (s.links.begin(), s.links.end(), [&] (const Link& l) { return l.boundary == boundary; });
    };
    const auto old = s.cuts;
    if (empty (kColumns - 1) && ! (routed (kColumns) && routed (kColumns - 1)))
    {
        const int from = after ? edge : edge + 1;           // the first boundary that moves
        for (auto& b : s.blocks) if (b.id != mover && b.cell.column >= edge) ++b.cell.column;
        for (auto& l : s.links) if (l.boundary >= from) l.boundary = std::min (l.boundary + 1, kColumns);
        for (int b = from; b <= kColumns; ++b) s.cuts[(size_t) b] = {};
        for (int b = from; b <= kColumns; ++b) for (size_t r = 0; r < (size_t) kRows; ++r) if (old[(size_t) b][r]) s.cuts[(size_t) std::min (b + 1, kColumns)][r] = true;
        return edge;
    }
    if (empty (0) && ! (routed (0) && routed (1)))
    {
        const int to = after ? edge - 1 : edge;             // the last boundary that moves
        for (auto& b : s.blocks) if (b.id != mover && b.cell.column < edge) --b.cell.column;
        for (auto& l : s.links) if (l.boundary <= to) l.boundary = std::max (l.boundary - 1, 0);
        for (int b = 0; b <= to; ++b) s.cuts[(size_t) b] = {};
        for (int b = 0; b <= to; ++b) for (size_t r = 0; r < (size_t) kRows; ++r) if (old[(size_t) b][r]) s.cuts[(size_t) std::max (b - 1, 0)][r] = true;
        return edge - 1;
    }
    return -1;
}
} // namespace

BlockId Engine::addBlock (const std::string& effectId, Cell cell) { return impl_->at (cell) != nullptr ? 0 : insertBlock (effectId, cell, false); }

BlockId Engine::insertBlock (const std::string& effectId, Cell cell, bool after)
{
    Impl& m = *impl_;
    const EffectDef* def = m.registry.find (effectId);
    if (def == nullptr || ! Impl::onGrid (cell)) return 0;
    if (m.at (cell) != nullptr)
    {
        RigState next = m.state;
        const int column = makeRoom (next, 0, cell, after);
        if (column < 0) return 0;
        m.remember();
        m.state = std::move (next);
        cell.column = column;
    }
    else m.remember();
    BlockState b;
    b.id = m.nextId++;
    b.effectId = effectId;
    b.cell = cell;
    b.quickParams = Impl::defaultKnobs (def->info);
    b.trails = trailsByDefault (effectId);
    b.inputDb = def->info.inputDb; b.levelDb = def->info.levelDb; b.dryStays = true;
    Impl::complete (def->info, b.values);
    m.state.blocks.push_back (std::move (b));
    m.syncNodes();
    m.publish();
    return m.state.blocks.back().id;
}

bool Engine::moveBlock (BlockId id, Cell cell)
{
    Impl& m = *impl_;
    BlockState* b = m.find (id);
    if (b == nullptr || ! Impl::onGrid (cell)) return false;
    if (b->cell == cell) return true;
    m.remember();
    if (BlockState* other = m.at (cell)) other->cell = b->cell;
    b->cell = cell;
    m.publish();
    return true;
}

namespace
{
struct Gap { int first = 0, next = 0, end = 0; };
// From the first empty place to the next block, between the places where the row meets others.
Gap gapAround (const RigState& s, Cell c)
{
    if (c.row < 0 || c.row >= kRows || c.column < 0 || c.column >= kColumns) return {}; Gap g; g.end = kColumns; g.next = kColumns;
    const auto stop = [&] (int boundary) { if (boundary > c.column) g.end = std::min (g.end, boundary); else g.first = std::max (g.first, boundary); };
    for (const auto& l : s.links) if (l.fromRow == c.row || l.toRow == c.row) stop (l.boundary); for (int b = 0; b < kBoundaries; ++b) if (s.cuts[(size_t) b][(size_t) c.row]) stop (b);
    for (const auto& b : s.blocks) if (b.cell.row == c.row) { if (b.cell.column == c.column) return {}; if (b.cell.column < c.column) g.first = std::max (g.first, b.cell.column + 1); else g.next = std::min (g.next, b.cell.column); }
    return g.next < g.end ? g : Gap {};
}
}
int Engine::emptyAt (Cell c) const { const auto g = gapAround (impl_->state, c); return g.next - g.first; }
bool Engine::closeGap (Cell c)
{
    Impl& m = *impl_; const auto g = gapAround (m.state, c); const int by = g.next - g.first; if (by <= 0) return false; m.remember();
    for (auto& b : m.state.blocks) if (b.cell.row == c.row && b.cell.column >= g.next && b.cell.column < g.end) b.cell.column -= by; m.publish(); return true;
}

bool Engine::moveBlockBeside (BlockId id, Cell cell, bool after)
{
    Impl& m = *impl_;
    const BlockState* there = Impl::onGrid (cell) ? m.at (cell) : nullptr;
    if (there == nullptr || there->id == id || m.find (id) == nullptr) return moveBlock (id, cell);
    RigState next = m.state;
    const int column = makeRoom (next, id, cell, after);
    if (column < 0) return false;
    for (auto& b : next.blocks) if (b.id == id) b.cell = { cell.row, column };
    const bool same = next.links == m.state.links && next.cuts == m.state.cuts
                   && std::equal (next.blocks.begin(), next.blocks.end(), m.state.blocks.begin(), [] (const BlockState& a, const BlockState& b) { return a.cell == b.cell; });
    if (same) return true;
    m.remember();
    m.state = std::move (next);
    m.publish();
    return true;
}

BlockId Engine::duplicateBlock (BlockId id, Cell cell)
{
    Impl& m = *impl_;
    const BlockState* b = m.find (id);
    if (b == nullptr || ! Impl::onGrid (cell) || m.at (cell) != nullptr) return 0;
    BlockState copy = *b;
    m.remember();
    copy.id = m.nextId++;
    copy.cell = cell;
    for (auto& s : m.state.scenes)      // the copy follows the scenes like the original
        for (size_t i = 0, n = s.entries.size(); i < n; ++i)
            if (s.entries[i].block == id) { auto e = s.entries[i]; e.block = copy.id; s.entries.push_back (std::move (e)); }
    m.state.blocks.push_back (std::move (copy));
    m.syncNodes();
    m.publish();
    return m.state.blocks.back().id;
}

// The place, the level, the mix and the switch stay. Everything that speaks of
// the old effect's parameters goes.
bool Engine::replaceBlock (BlockId id, const std::string& effectId)
{
    Impl& m = *impl_;
    BlockState* b = m.find (id);
    const EffectDef* def = m.registry.find (effectId);
    if (b == nullptr || def == nullptr) return false;
    m.remember();
    const std::string before = b->effectId;
    b->effectId = effectId;
    b->resource.clear(); b->data.clear();
    b->values.clear();
    Impl::complete (def->info, b->values);
    b->quickParams = Impl::defaultKnobs (def->info);
    b->trails = trailsByDefault (effectId);
    // A level that was only the old effect's own goes with it.
    if (const auto* old = m.registry.find (before); old != nullptr && b->levelDb == old->info.levelDb) b->levelDb = def->info.levelDb;
    b->inputDb = def->info.inputDb;
    for (auto& s : m.state.scenes) for (auto& e : s.entries) if (e.block == id) e.values = b->values;
    std::erase_if (m.state.bindings, [&] (const Binding& x) { return x.block == id && x.target == Binding::Target::parameter; });
    m.syncNodes();
    m.publish();
    return true;
}

void Engine::shareWithScenes (BlockId id)
{
    Impl& m = *impl_;
    const BlockState* b = m.find (id);
    if (b == nullptr) return;
    const auto stands = [&] (const SceneState::Entry& e) { return e.block == id && e.values != b->values; };
    if (std::none_of (m.state.scenes.begin(), m.state.scenes.end(), [&] (const SceneState& s) { return std::any_of (s.entries.begin(), s.entries.end(), stands); })) return;
    m.remember();
    for (auto& s : m.state.scenes) for (auto& e : s.entries) if (e.block == id) e.values = b->values;
}

void Engine::carryOver (BlockId id, const RigState& before, const std::vector<int>& follow, bool values)
{
    Impl& m = *impl_; BlockState* b = m.find (id); const auto old = std::find_if (before.blocks.begin(), before.blocks.end(), [id] (const BlockState& x) { return x.id == id; }); if (b == nullptr || old == before.blocks.end()) return;
    const EffectDef *from = m.registry.find (old->effectId), *to = m.registry.find (b->effectId); if (from == nullptr || to == nullptr) return;
    const auto goes = [&] (int i) { return i >= 0 && i < (int) follow.size() && i < (int) from->info.params.size() && follow[(size_t) i] >= 0 && follow[(size_t) i] < (int) to->info.params.size() ? follow[(size_t) i] : -1; };
    const auto same = [&] (int i, int k, float v)
    {
        const auto &a = from->info.params[(size_t) i], &c = to->info.params[(size_t) k]; const bool counts = a.unit == c.unit && (a.unit == Unit::milliseconds || a.unit == Unit::seconds || a.unit == Unit::hertz || a.unit == Unit::decibel);
        return Impl::allowed (c, counts ? v : (float) engine::valueAt (c, engine::travelOf (a, v)));
    };
    m.remember();
    if (values)
    {
        for (int i = 0; i < (int) old->values.size(); ++i) if (const int k = goes (i); k >= 0 && k < (int) b->values.size()) b->values[(size_t) k] = same (i, k, old->values[(size_t) i]);
        for (size_t s = 0; s < m.state.scenes.size() && s < before.scenes.size(); ++s) for (auto& e : m.state.scenes[s].entries) if (e.block == id) for (const auto& was : before.scenes[s].entries) if (was.block == id) for (int i = 0; i < (int) was.values.size(); ++i) if (const int k = goes (i); k >= 0 && k < (int) e.values.size()) e.values[(size_t) k] = same (i, k, was.values[(size_t) i]);
    }
    for (const auto& x : before.bindings) if (x.block == id && x.target == Binding::Target::parameter)
    {
        auto n = x; if (x.param == kOneMix) n.param = kOneMix; else if (const int k = goes (x.param); k >= 0) n.param = k; else continue;
        if (std::none_of (m.state.bindings.begin(), m.state.bindings.end(), [&] (const Binding& o) { return o.source == n.source && o.sourceIndex == n.sourceIndex && o.midiChannel == n.midiChannel && o.target == n.target && o.block == n.block && o.param == n.param; })) m.state.bindings.push_back (n);
    }
    if (Node* n = m.node (id)) n->push (*b);
}

// What replaceBlock() above lets go of.
ReplaceCost Engine::costOfReplacing (BlockId id) const
{
    const Impl& m = *impl_;
    ReplaceCost cost;
    const auto b = std::find_if (m.state.blocks.begin(), m.state.blocks.end(), [&] (const BlockState& x) { return x.id == id; });
    if (id == 0 || b == m.state.blocks.end()) return cost;
    for (const auto& x : m.state.bindings) if (x.block == id && x.target == Binding::Target::parameter) cost.bindings.push_back (x);
    for (const auto& s : m.state.scenes) for (const auto& e : s.entries) if (e.block == id && ! e.values.empty() && e.values != b->values) ++cost.scenes;
    cost.resource = b->resource;
    return cost;
}

void Engine::removeBlock (BlockId id)
{
    Impl& m = *impl_;
    if (m.find (id) == nullptr) return;
    m.remember();
    const auto isBlockTarget = [] (Binding::Target t) { return t == Binding::Target::parameter || t == Binding::Target::enabled || t == Binding::Target::mix || t == Binding::Target::level; };
    std::erase_if (m.state.blocks, [&] (const BlockState& b) { return b.id == id; });
    for (auto& s : m.state.scenes) std::erase_if (s.entries, [&] (const SceneState::Entry& e) { return e.block == id; });
    std::erase_if (m.state.bindings, [&] (const Binding& b) { return b.block == id && isBlockTarget (b.target); });
    m.syncNodes();
    m.publish();
}

// --- routing ---------------------------------------------------------------
bool Engine::setLink (const Link& wanted)
{
    Impl& m = *impl_;
    Link l = wanted;
    if (! Impl::valid (l)) return false;
    Impl::clean (l);
    const auto it = std::find_if (m.state.links.begin(), m.state.links.end(), [&] (const Link& o) { return Impl::linkKey (o) == Impl::linkKey (l); });
    if (it != m.state.links.end())
    {
        if (*it == l) return true;
        m.remember ({ Impl::Op::link, (uint32_t) Impl::linkKey (l), 0, 0 }, true);
        *it = l;
    }
    else
    {
        m.remember();
        m.state.links.push_back (l);
    }
    m.publish();
    return true;
}

void Engine::removeLink (int boundary, int fromRow, int toRow)
{
    Impl& m = *impl_;
    const auto is = [&] (const Link& l) { return l.boundary == boundary && l.fromRow == fromRow && l.toRow == toRow; };
    if (std::none_of (m.state.links.begin(), m.state.links.end(), is)) return;
    m.remember();
    std::erase_if (m.state.links, is);
    m.publish();
}

bool Engine::moveLink (const Link& which, int boundary, int fromRow, int toRow)
{
    Impl& m = *impl_;
    const auto same = [] (const Link& a) { return [key = Impl::linkKey (a)] (const Link& l) { return Impl::linkKey (l) == key; }; };
    const auto it = std::find_if (m.state.links.begin(), m.state.links.end(), same (which));
    if (it == m.state.links.end()) return false;
    Link l = *it;
    l.boundary = boundary; l.fromRow = fromRow; l.toRow = toRow;
    if (! Impl::valid (l)) return false;
    if (Impl::linkKey (l) == Impl::linkKey (which)) return true;
    m.remember();
    std::erase_if (m.state.links, same (which));
    std::erase_if (m.state.links, same (l));
    m.state.links.push_back (l);
    m.publish();
    return true;
}

void Engine::moveRow (int row, int to)
{
    Impl& m = *impl_;
    if (! Impl::isRow (row) || ! Impl::isRow (to) || row == to) return;
    m.remember();
    const auto moved = [=] (int r) { return r == row ? to : row < r && r <= to ? r - 1 : to <= r && r < row ? r + 1 : r; };
    const auto rows = m.state.rows;
    const auto cuts = m.state.cuts;
    for (int r = 0; r < kRows; ++r)
    {
        m.state.rows[(size_t) moved (r)] = rows[(size_t) r];
        for (size_t b = 0; b < cuts.size(); ++b) m.state.cuts[b][(size_t) moved (r)] = cuts[b][(size_t) r];
    }
    for (auto& b : m.state.blocks) { b.cell.row = moved (b.cell.row); if (Impl::isRow (b.sidechainRow)) b.sidechainRow = moved (b.sidechainRow); }
    for (auto& l : m.state.links) { l.fromRow = moved (l.fromRow); l.toRow = moved (l.toRow); }
    m.publish();
}

void Engine::clearRow (int row)
{
    Impl& m = *impl_; if (! Impl::isRow (row)) return; const auto of = [row] (const Link& l) { return l.fromRow == row || l.toRow == row; };
    if (std::none_of (m.state.blocks.begin(), m.state.blocks.end(), [row] (auto& b) { return b.cell.row == row; }) && std::none_of (m.state.links.begin(), m.state.links.end(), of)) return;
    m.remember(); m.empty (row); m.syncNodes(); m.publish();
}

void Engine::deleteRow (int row)
{
    Impl& m = *impl_; if (! Impl::isRow (row)) return; m.remember(); m.empty (row); const auto gone = m.state.rows[(size_t) row]; const auto up = [row] (int r) { return r > row ? r - 1 : r; };
    for (size_t r = (size_t) row; r + 1 < (size_t) kRows; ++r) { m.state.rows[r] = m.state.rows[r + 1]; for (auto& c : m.state.cuts) c[r] = c[r + 1]; } m.state.rows.back() = {}; for (auto& c : m.state.cuts) c.back() = false;
    for (auto& b : m.state.blocks) { b.cell.row = up (b.cell.row); b.sidechainRow = up (b.sidechainRow); } for (auto& l : m.state.links) { l.fromRow = up (l.fromRow); l.toRow = up (l.toRow); }
    // What was fed by the deleted row would be silent: when no row has an input any more, the first with effects takes over what was plugged in here. The last row of all stays a wire.
    auto& rows = m.state.rows; if (gone.source != RowSource::none && std::all_of (rows.begin(), rows.end(), [] (auto& r) { return r.source == RowSource::none; }))
    {
        int first = -1; for (const auto& b : m.state.blocks) if (first < 0 || b.cell.row < first) first = b.cell.row; auto& r = rows[(size_t) std::max (0, first)]; r.source = gone.source; if (r.sink == RowSink::none) r.sink = RowSink::main;
    }
    m.syncNodes(); m.publish();
}

void Engine::setCut (int boundary, int row, bool cut)
{
    Impl& m = *impl_;
    if (boundary < 0 || boundary >= kBoundaries || ! Impl::isRow (row) || m.state.cuts[(size_t) boundary][(size_t) row] == cut) return;
    m.remember();
    m.state.cuts[(size_t) boundary][(size_t) row] = cut;
    m.publish();
}

void Engine::setRow (int row, const RowState& wanted)
{
    Impl& m = *impl_;
    if (! Impl::isRow (row)) return;
    RowState r = wanted;
    Impl::clean (r);
    if (m.state.rows[(size_t) row] == r) return;
    m.remember ({ Impl::Op::row, (uint32_t) row, 0, 0 }, true);
    m.state.rows[(size_t) row] = r;
    m.publish();
}

// --- values ----------------------------------------------------------------
void Engine::setParameter (BlockId id, int param, float value) { impl_->parameter (id, param, value); }
void Engine::setParameters (BlockId id, int first, float one, int second, float two)
{
    Impl& m = *impl_;
    m.gesture = Impl::EditKey { Impl::Op::parameter, id, first, 1 };
    m.parameter (id, first, one); m.parameter (id, second, two);
    m.gesture.reset();
}
void Engine::setParameters (BlockId id, const std::vector<std::pair<int, float>>& all)
{
    Impl& m = *impl_; if (all.empty()) return;
    m.gesture = Impl::EditKey { Impl::Op::parameter, id, all.back().first, 1 };
    for (const auto& [p, v] : all) m.parameter (id, p, v);
    m.gesture.reset();
}
void Engine::setOneMix (BlockId id, float mix)
{
    Impl& m = *impl_; const BlockState* b = m.find (id); const EffectDef* def = b != nullptr ? m.registry.find (b->effectId) : nullptr; if (def == nullptr || std::isnan (mix)) return;
    const auto one = OneMix::of (def->info); if (one.kind == OneMix::Kind::levels) setParameters (id, one.set (def->info, b->values, mix)); else m.oneMix (id, mix);
}
void Engine::setPinned (BlockId id, bool on)
{
    Impl& m = *impl_; BlockState* b = m.find (id); if (b == nullptr || b->pinned == on) return;
    m.remember(); b->pinned = on;
}
int Engine::pinnedLeftOut() const noexcept  { return impl_->leftOut; }
void Engine::setRigGain (float db)          { std::array<float, kNumScenes> all; all.fill (db); setRigGains (all); }
void Engine::setRigGains (const std::array<float, kNumScenes>& db)
{
    Impl& m = *impl_;
    m.sceneGains = Impl::safe (db, 24.0f);
    m.levelScene();
}
void Engine::levelWith (std::function<void (const RigState&, std::array<float, kNumScenes>&, std::array<float, kNumScenes>&)> of) { impl_->levelsOf = std::move (of); }
const std::array<float, kNumScenes>& Engine::rigGains() const noexcept { return impl_->sceneGains; }
void Engine::setKeysGains (const std::array<float, kNumScenes>& db)
{
    Impl& m = *impl_; m.keysGains = Impl::safe (db, 40.0f); m.levelScene();
}
const std::array<float, kNumScenes>& Engine::keysGains() const noexcept { return impl_->keysGains; }
float Engine::keysGain() const noexcept     { return (float) dsp::gainToDb (impl_->rig->keys.wanted.load (std::memory_order_relaxed)); }
void Engine::keepRigGains() { Impl& m = *impl_; auto& s = m.aside ? m.aside->mine.state : m.state; s.levelsDb = m.sceneGains; s.keysDb = m.keysGains; }
float Engine::rigGain() const noexcept      { return (float) dsp::gainToDb (impl_->rig->level.wanted.load (std::memory_order_relaxed)); }
void Engine::setEnabled (BlockId id, bool on)                  { impl_->enable (id, on); }
void Engine::setMix (BlockId id, float mix)                    { impl_->setMix (id, mix); }
void Engine::setLevel (BlockId id, float db)                   { impl_->setLevel (id, db); }
void Engine::setInput (BlockId id, float db)                   { impl_->setInput (id, db); }

// Also the way to learn why a block is silent after load(): asked for the file a
// block already has, this returns true at once if it plays, and otherwise tries
// again and says what is wrong. Neither counts as a change. A file that was
// written again since then is loaded again. An empty path takes the file away.
bool Engine::setResource (BlockId id, const std::string& path, std::string& error)
{
    Impl& m = *impl_;
    error.clear();
    BlockState* b = m.find (id);
    if (b == nullptr) { error = "There is no such block."; return false; }
    Node* n = m.node (id);
    if (n == nullptr) { error = m.registry.find (b->effectId) != nullptr ? m.broken[id] : "The effect \"" + b->effectId + "\" is not part of this version, so it cannot load a file."; return false; }

    if (path.empty())
    {
        if (b->resource.empty()) return true;
        m.remember();
        b->resource.clear();
        m.syncNodes();
        m.publish();
        return true;
    }
    const auto time = Impl::fileTime (path);
    const bool plays = path == n->resource && (! time || *time == n->resourceTime);
    const auto tried = n->resourceTried, why = n->resourceError, missing = n->resourceMissing;
    if (! plays && ! Impl::loadInto (*n, path, error))
    {
        // Another file was refused: what is wrong with the one of the rig, if anything, is as it was.
        if (path != b->resource) { n->resourceTried = tried; n->resourceError = why; n->resourceMissing = missing; }
        return false;
    }
    if (b->resource != path)
    {
        m.remember();
        b->resource = path;
    }
    return true;
}

std::vector<BlockTrouble> Engine::troubles() const
{
    const Impl& m = *impl_;
    std::vector<BlockTrouble> all;
    for (const auto& b : m.state.blocks)
    {
        using K = BlockTrouble::Kind;
        const Node* n = m.node (b.id);
        if (n == nullptr)
        {
            const auto why = m.broken.find (b.id);
            if (why != m.broken.end()) all.push_back ({ b.id, K::faulty, why->second, {}, true });
            else all.push_back ({ b.id, K::missingEffect, "The effect \"" + b.effectId + "\" is not part of this version. It passes the sound on and is kept in the rig.", {}, true });
        }
        else if (! b.resource.empty() && n->resource != b.resource)
            all.push_back ({ b.id, n->resourceMissing.empty() ? K::unreadableFile : K::missingFile, n->resourceError, n->resourceMissing.empty() ? b.resource : n->resourceMissing, true });
        else if (const auto health = n->health.load (std::memory_order_relaxed); health != Node::Health::good)
            all.push_back ({ b.id, K::faulty, health == Node::Health::givenUp ? "Its sound broke down again and again, so it stays silent." : "Its sound broke down, so it was muted for a moment.", {}, health == Node::Health::givenUp });
    }
    return all;
}

bool Engine::setData (BlockId id, const std::string& text, std::string& error, bool drag)
{
    Impl& m = *impl_;
    error.clear();
    BlockState* b = m.find (id);
    if (b == nullptr) { error = "There is no such block."; return false; }
    Node* n = m.node (id);
    if (n == nullptr) { error = "The effect \"" + b->effectId + "\" is not part of this version."; return false; }
    if (b->data == text && n->data == text) return true;
    if (! Impl::workInto (*n, text, error)) return false;
    if (b->data != text)
    {
        m.remember ({ Impl::Op::data, id, 0, 0 }, drag);
        b->data = text;
    }
    return true;
}

bool Engine::retry (BlockId id, std::string& error)
{
    Impl& m = *impl_;
    error.clear();
    BlockState* b = m.find (id);
    if (b == nullptr) { error = "There is no such block."; return false; }
    if (m.node (id) == nullptr)
    {
        m.syncNodes();
        m.publish();
        if (m.node (id) == nullptr) { for (const auto& t : troubles()) if (t.block == id) error = t.reason; return false; }
    }
    Node& n = *m.node (id);
    if (! b->resource.empty() && n.resource != b->resource && ! Impl::loadInto (n, b->resource, error)) return false;
    if (n.health.load (std::memory_order_relaxed) != Node::Health::good) m.notify (n);
    return true;
}

void Engine::setTrails (BlockId id, bool on)
{
    Impl& m = *impl_;
    BlockState* b = m.find (id);
    if (b == nullptr || b->trails == on) return;
    m.remember();
    b->trails = on;
    if (Node* n = m.node (id)) { n->trails.store (on, std::memory_order_relaxed); m.notify (*n); }
}

void Engine::setSidechain (BlockId id, int row)
{
    Impl& m = *impl_;
    BlockState* b = m.find (id);
    if (! Impl::isRow (row)) row = -1;
    if (b == nullptr || b->sidechainRow == row) return;
    m.remember();
    b->sidechainRow = row;
    m.publish();
}

void Engine::setKeys (BlockId id, const KeyZone& wanted)
{
    Impl& m = *impl_;
    BlockState* b = m.find (id);
    const KeyZone z = wanted.tidy();
    if (b == nullptr || b->keys == z) return;
    m.remember ({ Impl::Op::level, id, 2, 0 }, true);
    b->keys = z;
    if (Node* n = m.node (id)) n->zone.store (z.packed(), std::memory_order_relaxed);
}
float Engine::costOf (BlockId id) const noexcept { const BlockState* b = impl_->find (id); const Node* n = impl_->node (id); return b != nullptr && b->enabled && n != nullptr ? n->cost.load (std::memory_order_relaxed) : 0.0f; }
void Engine::onKeys (std::function<void (int)> f) { impl_->keysCommand = std::move (f); }
Transport Engine::clock (bool& heard) const noexcept { return impl_->player.clock (heard); }

// --- scenes ----------------------------------------------------------------
void Engine::storeScene (int index)
{
    Impl& m = *impl_;
    if (index < 0 || index >= kNumScenes) return;
    m.remember();
    SceneState& s = m.state.scenes[(size_t) index];
    if (s.name.empty()) s.name = "Scene " + std::to_string (index + 1);
    s.entries.clear();
    for (const auto& b : m.state.blocks) s.entries.push_back ({ b.id, b.enabled, b.values, b.mix, b.levelDb });
    m.sceneGains[(size_t) index] = m.sceneGains[(size_t) std::clamp (m.state.activeScene, 0, kNumScenes - 1)]; m.keysGains[(size_t) index] = m.keysGains[(size_t) std::clamp (m.state.activeScene, 0, kNumScenes - 1)];       // it is kept as it is heard
    m.state.activeScene = index;
}

void Engine::nameScene (int index, const std::string& name)
{
    Impl& m = *impl_;
    if (index < 0 || index >= kNumScenes || m.state.scenes[(size_t) index].name == name) return;
    m.remember();
    m.state.scenes[(size_t) index].name = name;
}

std::vector<SceneState::Entry> Engine::sceneNow() const
{
    std::vector<SceneState::Entry> now; for (const auto& b : impl_->state.blocks) now.push_back ({ b.id, b.enabled, b.values, b.mix, b.levelDb }); return now;
}

bool Engine::sceneAltered() const
{
    const auto& s = impl_->state; const auto& entries = s.scenes[(size_t) std::clamp (s.activeScene, 0, kNumScenes - 1)].entries; if (entries.empty()) return false;
    const auto played = [&] (BlockId id, Binding::Target what, int param) { return std::any_of (s.bindings.begin(), s.bindings.end(), [&] (const Binding& b) { return b.block == id && b.target == what && (what != Binding::Target::parameter || b.param == param || b.param == kOneMix); }); };
    const auto off = [] (float a, float b) { return std::abs (a - b) > 1.0e-4f * std::max (1.0f, std::max (std::abs (a), std::abs (b))); }; using T = Binding::Target;
    for (const auto& b : s.blocks)
    {
        const auto e = std::find_if (entries.begin(), entries.end(), [&] (const SceneState::Entry& x) { return x.block == b.id; }); if (e == entries.end()) continue;      // added since: it plays in every scene
        if (e->enabled != b.enabled && ! played (b.id, T::enabled, 0)) return true;
        if (off (e->mix, b.mix) && ! played (b.id, T::mix, 0) && ! played (b.id, T::parameter, kOneMix)) return true;
        if (off (e->levelDb, b.levelDb) && ! played (b.id, T::level, 0)) return true;
        for (size_t i = 0; i < e->values.size() && i < b.values.size(); ++i) if (off (e->values[i], b.values[i]) && ! played (b.id, T::parameter, (int) i)) return true;
    }
    return false;
}

void Engine::putScene (int index, std::vector<SceneState::Entry> entries)
{
    Impl& m = *impl_; if (index < 0 || index >= kNumScenes || entries.empty()) return;
    m.remember(); auto& s = m.state.scenes[(size_t) index]; if (s.name.empty()) s.name = "Scene " + std::to_string (index + 1); s.entries = std::move (entries);
}

void Engine::clearScene (int index)
{
    Impl& m = *impl_; if (index < 0 || index >= kNumScenes) return; auto& s = m.state.scenes[(size_t) index]; if (s.entries.empty() && s.name.empty()) return;
    m.remember(); s = {};
}

// A scene that was never stored only becomes the active one, and keeps the sound.
void Engine::recallScene (int index) { impl_->scene (index); }

// --- controls --------------------------------------------------------------
void Engine::setBinding (const Binding& wanted)
{
    Impl& m = *impl_;
    Binding b = wanted;
    b.from = Impl::clampTo (b.from, 0.0f, 1.0f, 0.0f);
    b.to = Impl::clampTo (b.to, 0.0f, 1.0f, 1.0f);
    m.remember();
    for (auto& o : m.state.bindings)
        if (o.source == b.source && o.sourceIndex == b.sourceIndex && o.midiChannel == b.midiChannel && o.target == b.target && o.block == b.block && o.param == b.param) { o = b; return; }
    m.state.bindings.push_back (b);
}

void Engine::removeBindings (Binding::Source source, int sourceIndex)
{
    Impl& m = *impl_;
    const auto is = [&] (const Binding& b) { return b.source == source && b.sourceIndex == sourceIndex; };
    if (std::none_of (m.state.bindings.begin(), m.state.bindings.end(), is)) return;
    m.remember();
    std::erase_if (m.state.bindings, is);
}

void Engine::removeBinding (const Binding& b)
{
    Impl& m = *impl_;
    const auto is = [&] (const Binding& o) { return o.source == b.source && o.sourceIndex == b.sourceIndex && o.midiChannel == b.midiChannel && o.target == b.target && o.block == b.block && o.param == b.param; };
    if (std::none_of (m.state.bindings.begin(), m.state.bindings.end(), is)) return;
    m.remember();
    std::erase_if (m.state.bindings, is);
}

void Engine::moveControl (Binding::Source source, int sourceIndex, float position, int midiChannel)
{
    Impl& m = *impl_;
    if (std::isnan (position)) return;
    position = std::clamp (position, 0.0f, 1.0f);
    const auto known = m.positions.find ({ (int) source, sourceIndex, midiChannel });
    const float from = known != m.positions.end() ? known->second : position;       // where it stood before it was first moved nobody knows
    float& last = m.positions[{ (int) source, sourceIndex, midiChannel }];
    const bool pressed = position >= 0.5f && last < 0.5f, released = position < 0.5f && last >= 0.5f;
    last = position;

    // Turning an encoder is editing. A pedal or MIDI is playing: it would only
    // push the edits out of the history.
    if (source == Binding::Source::knob) m.gesture = Impl::EditKey { Impl::Op::control, 0, (int) source, sourceIndex };
    else m.performing = true;
    const auto bindings = m.state.bindings;     // a scene may be recalled on the way
    for (const auto& b : bindings)
        if (b.source == source && b.sourceIndex == sourceIndex && (b.midiChannel == 0 || b.midiChannel == midiChannel))
        {
            const bool waits = source == Binding::Source::midiCc && m.globals.takeover && ! m.meets (b, from, position);
            const auto w = std::find_if (m.waiting.begin(), m.waiting.end(), [&] (const Binding& x) { return x.source == b.source && x.sourceIndex == b.sourceIndex && x.midiChannel == b.midiChannel && x.target == b.target && x.block == b.block && x.param == b.param; });
            if (waits && w == m.waiting.end()) m.waiting.push_back (b);
            if (! waits && w != m.waiting.end()) m.waiting.erase (w);
            if (! waits) m.apply (b, position, pressed, released);
        }
    m.movePedal ({ (int) source, sourceIndex, midiChannel }, from, position, pressed, released);
    m.performing = false;
    m.gesture.reset();
}

const std::vector<Binding>& Engine::waiting() const noexcept { return impl_->waiting; }
void Engine::setPedals (std::vector<Binding> all)
{
    std::erase_if (all, [] (const Binding& b) { return ! ofStage (b); });
    for (auto& b : all) { b.from = Impl::clampTo (b.from, 0.0f, 1.0f, 0.0f); b.to = Impl::clampTo (b.to, 0.0f, 1.0f, 1.0f); }
    impl_->pedals = std::move (all);
}
const std::vector<Binding>& Engine::pedals() const noexcept  { return impl_->pedals; }
void Engine::onPreset (std::function<void (int)> f)          { impl_->presetCommand = std::move (f); }

void Engine::undo()                         { impl_->travel (impl_->undo, impl_->redo); }
void Engine::redo()                         { impl_->travel (impl_->redo, impl_->undo); }
void Engine::joinSteps (int count)          { auto& u = impl_->undo; for (; count > 1 && u.size() > 1; --count) u.pop_back(); }
void Engine::beginStep()                    { impl_->whole = Impl::Whole::waiting; }
void Engine::endStep()                      { impl_->whole = Impl::Whole::no; impl_->lastEdit.reset(); }
bool Engine::attempt (const std::function<bool()>& edits)
{
    Impl& m = *impl_;
    Impl::Step before { m.state, m.rigNumber, m.edited, m.offered };
    auto undo = m.undo, redo = m.redo;
    const auto last = m.lastEdit; const bool later = m.takeLater; const auto whole = m.whole;
    if (edits()) return true;
    m.undo = std::move (undo);
    m.redo = std::move (redo);
    m.become (std::move (before));
    m.lastEdit = last; m.takeLater = later; m.whole = whole;
    m.player.bpm.store (m.state.bpm, std::memory_order_relaxed);
    m.syncNodes();
    m.publish();
    return false;
}
bool Engine::canUndo() const noexcept       { return ! impl_->undo.empty(); }
bool Engine::canRedo() const noexcept       { return ! impl_->redo.empty(); }

// --- global ----------------------------------------------------------------
void Engine::setGlobals (const GlobalSettings& wanted)
{
    Impl& m = *impl_;
    GlobalSettings g = wanted;
    g.inputGainDb = Impl::fader (g.inputGainDb);
    g.outputGainDb = Impl::fader (g.outputGainDb);
    g.tunerReferenceHz = Impl::clampTo (g.tunerReferenceHz, 390.0f, 490.0f, 440.0f);
    for (auto& b : g.mainEq)
    {
        b.hz = Impl::clampTo (b.hz, 20.0f, 20000.0f, 1000.0f);
        b.q = Impl::clampTo (b.q, 0.1f, 20.0f, 0.707f);
        b.db = Impl::clampTo (b.db, -24.0f, 24.0f, 0.0f);
    }
    m.globals = g;

    SharedGlobals& s = m.shared;
    s.inputGain.store (faderGain (g.inputGainDb), std::memory_order_relaxed);
    s.outputGain.store (faderGain (g.outputGainDb), std::memory_order_relaxed);
    for (size_t i = 0; i < g.mainEq.size(); ++i)
    {
        s.eq[i].on.store (g.mainEq[i].on, std::memory_order_relaxed);
        s.eq[i].hz.store (g.mainEq[i].hz, std::memory_order_relaxed);
        s.eq[i].q.store (g.mainEq[i].q, std::memory_order_relaxed);
        s.eq[i].db.store (g.mainEq[i].db, std::memory_order_relaxed);
    }
    {
        auto& c = m.globals.mainPre; c.type = std::clamp (c.type, 0, 2); c.drive = Impl::clampTo (c.drive, 0.0f, 10.0f, 3.0f); c.tone = Impl::clampTo (c.tone, -5.0f, 5.0f, 0.0f); c.levelDb = Impl::clampTo (c.levelDb, -12.0f, 12.0f, 0.0f);
        s.pre.on.store (c.on, std::memory_order_relaxed); s.pre.type.store (c.type, std::memory_order_relaxed); s.pre.drive.store (c.drive, std::memory_order_relaxed); s.pre.tone.store (c.tone, std::memory_order_relaxed); s.pre.level.store (c.levelDb, std::memory_order_relaxed);
    }
    {
        auto& c = m.globals.mainComp;
        c.thresholdDb = Impl::clampTo (c.thresholdDb, -60.0f, 0.0f, -20.0f); c.ratio = Impl::clampTo (c.ratio, 1.0f, 20.0f, 2.0f); c.attackMs = Impl::clampTo (c.attackMs, 0.1f, 200.0f, 20.0f);
        c.releaseMs = Impl::clampTo (c.releaseMs, 10.0f, 2000.0f, 150.0f); c.makeupDb = Impl::clampTo (c.makeupDb, -12.0f, 24.0f, 0.0f); c.mix = Impl::clampTo (c.mix, 0.0f, 1.0f, 1.0f);
        s.comp.on.store (c.on, std::memory_order_relaxed); s.comp.threshold.store (c.thresholdDb, std::memory_order_relaxed); s.comp.ratio.store (c.ratio, std::memory_order_relaxed); s.comp.attack.store (c.attackMs, std::memory_order_relaxed);
        s.comp.release.store (c.releaseMs, std::memory_order_relaxed); s.comp.makeup.store (c.makeupDb, std::memory_order_relaxed); s.comp.mix.store (c.mix, std::memory_order_relaxed);
    }
    s.limiter.store (g.limiter, std::memory_order_relaxed);
    s.tunerMutes.store (g.tunerMutes, std::memory_order_relaxed);
    s.spillover.store (g.spillover, std::memory_order_relaxed);
    s.changes.fetch_add (1, std::memory_order_release);
}
const GlobalSettings& Engine::globals() const noexcept { return impl_->globals; }

void Engine::setTempo (double bpm)          { impl_->tempo (bpm, true); }
void Engine::tapTempo (double secondsNow)   { impl_->tap (secondsNow); }
TempoOwner Engine::tempoOwner() const noexcept    { return impl_->tempoOwner(); }
double Engine::offeredTempo() const noexcept      { return impl_->offered; }
void Engine::holdTempo (bool on) noexcept         { impl_->held = on; }
bool Engine::tempoHeld() const noexcept           { return impl_->held; }
double Engine::ownTempo() const noexcept          { const auto& m = *impl_; const double wanted = m.aside ? m.aside->mine.offered : m.offered; return wanted > 0.0 ? wanted : ownState().bpm; }
bool Engine::takesTempoLater() const noexcept     { return impl_->takeLater; }
void Engine::keepTempoWhile (std::function<bool()> songPlays) { impl_->songPlays = std::move (songPlays); }
bool Engine::takeTempo()
{
    Impl& m = *impl_;
    if (m.offered <= 0.0) return false;
    m.takeLater = m.tempoWaits();
    if (m.takeLater) return false;
    m.tempo (m.offered, true);
    return true;
}

void Engine::setTunerActive (bool on)       { impl_->tunerActive (on); }
TunerReading Engine::tuner() const noexcept { return impl_->reading; }
bool Engine::tunerOn() const noexcept       { return impl_->shared.tunerActive.load (std::memory_order_relaxed); }

Looper& Engine::looper() noexcept           { return impl_->player.looper; }
DrumMachine& Engine::drums() noexcept       { return impl_->player.drums; }
const Meters& Engine::meters() const noexcept      { return impl_->meters; }
const Registry& Engine::registry() const noexcept  { return impl_->registry; }
Effect* Engine::instrumentFor (BlockId id) noexcept
{
    const Node* n = impl_->node (id);
    return n != nullptr && n->def.info.instrument ? n->effect.get() : nullptr;
}
const Effect* Engine::effectFor (BlockId id) const noexcept
{
    const Node* n = impl_->node (id);
    return n != nullptr ? n->effect.get() : nullptr;
}
} // namespace mr
