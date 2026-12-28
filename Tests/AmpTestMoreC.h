#pragma once
// Blocks 78 to 94, what the tests of the whole tables leave out: every node at every end of
// every control, the slopes and limits of each stage, the output stage on its load line, the
// charging pulses of the supply, and the differences to the relatives that the specification
// names. The numbers come from scripts/amp-node-tables.js.
#include "AmpTestTools.h"

namespace amptest
{
struct Run      { const char* block; Setting set[8]; int first, count; };      // rows of `gains` measured with these settings
struct Gains    { const char* node; double db[5]; };
struct Driven   { const char* block; const char* node; Setting set[8]; double volts, low, high, db[8]; };
struct Bench    { const char* block; const char* tube; const char* plateNode; const char* cathodeNode; double plate, cathode, gm, rp, gainDb, up, down, loadOhm, feed; };
struct Clip     { const char* block; const char* tube; int tubes; bool cathodeBias; double plateWatt, plateWattMax, screenMilliamp, swing, watts, volts, loadOhm, speakerOhm, rated, milliamps, ripple60, ripple50, reservoir; const char* rectifier; };
struct Relative { const char* block; const char* other; double gainDb, hz, relativeDb, feedback, otherFeedback; const char* tubes; const char* otherTubes; const char* supply; const char* otherSupply; const char* cold; const char* otherCold; };

inline const mr::amp::Part* partOf (const mr::amp::BlockData& b, const char* ref) { for (int i = 0; i < b.numParts; ++i) if (std::strcmp (b.parts[i].ref, ref) == 0) return &b.parts[i]; return nullptr; }

// Rows of a table that belong to blocks `from` up to `to` of the seventeen.
inline const char* kBlocks[] = {
    "amp.high-pass-tweed", "amp.open-loop-30", "amp.power-grid", "amp.slow-burn", "amp.long-note", "amp.modded-fifty", "amp.hard-stop", "amp.smooth-talker",
    "amp.smooth-talker-open", "amp.heavy-bottom", "amp.full-range-clean", "amp.even-clean", "amp.picked-crunch", "amp.big-cab-crunch", "amp.vintage-plus", "amp.wall-of-iron", "amp.string-clear-crunch" };
constexpr int kNumBlocks = 17;
template <typename Row, size_t N, typename Fn>
void rowsOf (const Row (&rows)[N], const char* block, Fn&& fn) { for (const auto& r : rows) if (std::strcmp (r.block, block) == 0) fn (r); }

inline bool isSwitch (const mr::amp::Knob& k) { return k.choices != nullptr || k.unit == mr::Unit::onOff; }
// At rest with these settings. With a control at its end the operating point is not always
// found; then, like the effect, it starts from the one with every knob at its default.
template <size_t N>
bool ready (Rig& rig, const mr::amp::BlockData& b, const Setting (&set)[N])
{
    for (const auto& s : set) if (s.param >= 0 && isSwitch (b.knobs[s.param])) rig.set (s.param, s.value);
    if (! rig.settle()) return false;
    const auto usual = rig.dc;
    for (const auto& s : set) if (s.param >= 0 && ! isSwitch (b.knobs[s.param])) rig.set (s.param, s.value);
    if (! rig.settle()) { rig.dc = usual; rig.net.start (rig.dc); }
    return true;
}

// --- every node ---------------------------------------------------------------------------
template <size_t R, size_t G>
void checkNodes (const Run (&runs)[R], const Gains (&gains)[G], const double (&hz)[5], int from, int to, double limitDb = 0.25)
{
    for (int i = from; i < std::min (to, kNumBlocks); ++i)
    {
        const auto& b = *mr::amp::findBlock (kBlocks[i]);
        std::map<std::string, double> top;                  // highest gain to each node
        rowsOf (runs, b.id, [&] (const Run& r) { for (int k = r.first; k < r.first + r.count; ++k) for (double x : gains[k].db) { auto& t = top.emplace (gains[k].node, -300.0).first->second; t = std::max (t, x); } });
        // Small enough to stay linear everywhere, whatever a control lets through to the end.
        double loudest = -300.0;
        for (const auto& t : top) loudest = std::max (loudest, t.second);
        const double amplitude = std::max (0.02 * std::pow (10.0, -loudest / 20.0), 2.0e-6);
        double worst = 0.0; std::string where = "-"; int points = 0, silent = 0, settings = 0; long long failures = 0;
        rowsOf (runs, b.id, [&] (const Run& r)
        {
            std::vector<std::string> nodes;
            for (int k = r.first; k < r.first + r.count; ++k) nodes.push_back (gains[k].node);
            Rig rig (b, nodes);
            ++settings;
            if (! ready (rig, b, r.set)) { ++failures; std::printf ("      %s: no operating point\n", settingText (r.set, b).c_str()); return; }
            const auto got = response (rig, nodes, { hz[0], hz[1], hz[2], hz[3], hz[4] }, amplitude, 192000.0, 0.5, 0.2);
            failures += rig.net.stats().failures;
            if (rig.net.stats().failures > 0) std::printf ("      %s: %d samples without a solution\n", settingText (r.set, b).c_str(), (int) rig.net.stats().failures);
            for (int n = 0; n < r.count; ++n) for (size_t f = 0; f < 5; ++f)
            {
                const auto& want = gains[r.first + n];
                // Screens beside a push-pull pair at rest: 100 dB below the plates, nothing hangs on them.
                if (want.db[f] < loudest - 100.0) { ++silent; continue; }
                // What leaks past a control at zero only has to be right within 1 dB when it lies
                // 60 dB below the loudest setting, and within 3 dB from 80 dB on: there it comes
                // through the supply, which moves once per host sample.
                const double below = top[want.node] - want.db[f];
                const double e = std::abs (got[(size_t) n][f] - want.db[f]) * (below > 80.0 ? limitDb / 3.0 : (below > 60.0 ? 0.25 : 1.0));
                ++points;
                if (e > limitDb) std::printf ("      %s, %s, %.0f Hz: %.2f dB, reference %.2f dB\n", want.node, settingText (r.set, b).c_str(), hz[f], got[(size_t) n][f], want.db[f]);
                if (! (e <= worst)) { worst = e; where = std::string (want.node) + ", " + settingText (r.set, b) + ", " + std::to_string ((int) hz[f]) + " Hz"; }
            }
        });
        std::printf ("      %s: %d settings, %d gains, %d more than 100 dB below the loudest node left out\n", b.id, settings, points, silent);
        between (std::string (b.id) + ": worst gain, dB (" + where + ")", worst, 0, limitDb);
        between (std::string (b.id) + ": solver failures", (double) failures, 0, 0);
        std::fflush (stdout);
    }
}

// --- clipping -----------------------------------------------------------------------------
// A sine drives the amplifier. The ends of the wave at the plate of every tube, at the
// preamplifier's output and at the loudspeaker, and eight harmonics there, against the
// solver of scripts/amp-waveform.js, which knows no cuts, no tables and other steps in time.
// The ends are the voltages beyond which the wave spends 2 % of its time each: when an output
// tube cuts off, the leakage of the transformer kicks for a few microseconds, and through the
// tubes before it the spike reaches the preamplifier. How high it gets depends on the step.
template <size_t D>
void checkDriven (const Driven (&driven)[D], double hz, double limit = 0.03)
{
    constexpr double rate = 192000.0;
    const int before = (int) std::lround (0.03 * rate), count = (int) std::lround (3.0 * rate / hz);
    for (size_t at = 0; at < D;)
    {
        const char* id = driven[at].block;
        const auto& b = *mr::amp::findBlock (id);
        double worstEnd = 0.0, worstPart = 0.0; std::string atEnd = "-", atPart = "-"; int drives = 0, points = 0; long long failures = 0;
        while (at < D && std::strcmp (driven[at].block, id) == 0)
        {
            // One run: rows with the same settings and voltage.
            const auto& first = driven[at];
            const std::string name = settingText (first.set, b) + ", " + std::to_string (first.volts).substr (0, 4) + " V";
            std::vector<const Driven*> list; std::vector<std::string> nodes;
            for (; at < D && std::strcmp (driven[at].block, id) == 0 && driven[at].volts == first.volts && settingText (driven[at].set, b) == settingText (first.set, b); ++at) { list.push_back (&driven[at]); nodes.push_back (driven[at].node); }
            Rig rig (b, nodes);
            ++drives;
            if (! ready (rig, b, first.set)) { ++failures; continue; }
            struct Heard { int node; double low = 0.0, high = 0.0, re[8] {}, im[8] {}; std::vector<double> wave {}; };
            std::vector<Heard> heard;
            for (const auto& n : nodes) { heard.push_back ({ rig.net.node (n) }); heard.back().wave.reserve ((size_t) count); }
            for (int k = 0; k < before + count; ++k)
            {
                const double phase = 2.0 * kPi * hz * (k + 1) / rate;
                rig.step (first.volts * std::sin (phase));
                if (k < before) continue;
                const double w = 1.0 - std::cos (2.0 * kPi * (k - before) / count);
                for (auto& h : heard)
                {
                    const double v = rig.net.voltage (h.node), x = w * (v - rig.dc[(size_t) h.node]);
                    h.wave.push_back (v);
                    for (int m = 0; m < 8; ++m) { h.re[m] += x * std::cos ((m + 1) * phase); h.im[m] += x * std::sin ((m + 1) * phase); }
                }
            }
            failures += rig.net.stats().failures;
            for (auto& h : heard) { std::sort (h.wave.begin(), h.wave.end()); h.low = h.wave[(size_t) std::lround (0.02 * count)]; h.high = h.wave[(size_t) std::lround (0.98 * count)]; }
            for (size_t n = 0; n < list.size(); ++n)
            {
                const auto& want = *list[n]; const auto& got = heard[n];
                ++points;
                const double swing = std::max (want.high - want.low, 1.0);
                const double end = std::max (std::abs (got.low - want.low), std::abs (got.high - want.high)) / swing;
                if (end > limit) std::printf ("      %s, %s: %.2f to %.2f V, reference %.2f to %.2f V\n", want.node, name.c_str(), got.low, got.high, want.low, want.high);
                if (! (end <= worstEnd)) { worstEnd = end; atEnd = std::string (want.node) + ", " + name; }
                // Each harmonic as a share of the strongest one.
                const double top = std::pow (10.0, *std::max_element (want.db, want.db + 8) / 20.0);
                for (int m = 0; m < 8; ++m)
                {
                    const double now = 2.0 * std::hypot (got.re[m], got.im[m]) / count, share = std::abs (now - std::pow (10.0, want.db[m] / 20.0)) / top;
                    if (share > limit) std::printf ("      %s, %s, harmonic %d: %.2f dB, reference %.2f dB\n", want.node, name.c_str(), m + 1, 20.0 * std::log10 (now + 1.0e-9), want.db[m]);
                    if (! (share <= worstPart)) { worstPart = share; atPart = std::string (want.node) + ", " + name + ", harmonic " + std::to_string (m + 1); }
                }
            }
        }
        std::printf ("      %s: %d drives, %d nodes\n", id, drives, points);
        between (std::string (id) + ": ends of the wave, share of the swing (" + atEnd + ")", worstEnd, 0, limit);
        between (std::string (id) + ": harmonics, share of the strongest (" + atPart + ")", worstPart, 0, limit);
        between (std::string (id) + ": samples without a solution", (double) failures, 0, 0);
        std::fflush (stdout);
    }
}

// --- single stages ------------------------------------------------------------------------------
// A circuit of a few parts, driven at the node "in", after it has come to rest at `volts`.
class Small
{
public:
    explicit Small (std::vector<mr::amp::Part> parts) : parts_ (std::move (parts))
    {
        data_.id = "test"; data_.name = data_.reference = data_.note = ""; data_.parts = parts_.data(); data_.numParts = (int) parts_.size();
        data_.speaker = "out"; data_.preampOut = "out"; data_.ratedWatts = 1.0;
    }
    double rest (double volts)
    {
        mr::amp::Network net;
        mr::amp::Network::Options o; o.watch = { "out" };
        net.prepare (data_, 192000.0, o);
        net.refresh();
        std::vector<double> dc;
        if (! net.solveDc (dc)) return NAN;
        net.start (dc);
        for (int i = 0; i < 40000; ++i) net.step (volts * std::min (1.0, i / 20000.0)); // slowly, so that nothing overshoots
        return net.stats().failures > 0 ? NAN : net.voltage (net.node ("out"));
    }
private:
    std::vector<mr::amp::Part> parts_;
    mr::amp::BlockData data_;
};

// Slopes of each triode at its operating point, and how far its plate can go to either side:
// to the supply when the tube is cut off, and down to where the grid reaches the cathode.
template <size_t S>
void checkStages (const Bench (&stages)[S])
{
    using namespace mr::amp;
    for (const char* id : kBlocks)
    {
        const auto& b = *findBlock (id);
        std::vector<std::string> watch;
        rowsOf (stages, id, [&] (const Bench& s) { watch.push_back (s.plateNode); watch.push_back (s.cathodeNode); });
        Rig rig (b, watch);
        double volts = 0.0, slopes = 0.0, gain = 0.0, limits = 0.0; std::string at[4]; int count = 0;
        const auto take = [&] (int which, double& worst, double error, const std::string& where) { if (! (error <= worst)) { worst = error; at[which] = where; } };
        between (std::string (id) + ": operating point found", rig.settle(), 1, 1);
        rowsOf (stages, id, [&] (const Bench& s)
        {
            ++count;
            const auto& part = *partOf (b, s.tube);
            const Tube& tube = *Tube::of (part.model);
            const double vp = rig.dc[(size_t) rig.net.node (s.plateNode)], vk = rig.dc[(size_t) rig.net.node (s.cathodeNode)], vg = rig.net.gridVoltage (s.tube, rig.dc);
            take (0, volts, std::max (std::abs (vp - s.plate), std::abs (vk - s.cathode)) / std::max (s.plate, 1.0), s.tube);
            take (0, volts, std::abs (vk - s.cathode) / std::max (s.cathode, 0.5), std::string (s.tube) + " cathode");
            const auto t = tube.triode (vg, vp - vk);
            take (1, slopes, std::max (std::abs (1000.0 * t.gm / s.gm - 1.0), std::abs (1.0 / t.gp / s.rp - 1.0)), s.tube);
            if (s.loadOhm <= 0.0 || s.up <= 0.0) return;       // a follower has no plate load
            take (2, gain, std::abs (20.0 * std::log10 (t.gm / (t.gp + 1.0 / s.loadOhm)) - s.gainDb), s.tube);
            // The stage alone: its load on the resting voltage of the supply, its cathode held.
            Small stage ({ V ("B", "b", s.feed), V ("K", "k", s.cathode), R ("Ra", "b", "out", s.loadOhm), triode ("T", part.model, "out", "in", "k") });
            take (3, limits, std::abs (stage.rest (s.cathode - 30.0) - s.plate - s.up) / s.up, std::string (s.tube) + " upwards");
            take (3, limits, std::abs (s.plate - stage.rest (s.cathode) - s.down) / s.down, std::string (s.tube) + " downwards");
        });
        std::printf ("      %s: %d tubes\n", id, count);
        between (std::string (id) + ": plate and cathode voltages (" + at[0] + ")", volts, 0, 0.02);
        between (std::string (id) + ": slope and plate resistance (" + at[1] + ")", slopes, 0, 0.02);
        between (std::string (id) + ": unloaded gain, dB (" + at[2] + ")", gain, 0, 0.2);
        between (std::string (id) + ": swing to cut-off and to zero grid voltage (" + at[3] + ")", limits, 0, 0.02);
    }
}

// --- output stage --------------------------------------------------------------------------------
// One side alone on its load line with stiff supplies: a quarter of the load between the
// plates, the cathode held where it rests, the grid brought up to the cathode. Then the idle
// dissipation, and the reach of the added Bias control.
template <size_t C>
void checkOutputs (const Clip (&clips)[C])
{
    using namespace mr::amp;
    for (const auto& c : clips)
    {
        const auto& b = *findBlock (c.block);
        const auto& tube = *partOf (b, "OUT.V1"); const auto& screen = *partOf (b, "OUT.Rsc1"); const auto& ot = *partOf (b, "OT");
        Rig rig (b, { tube.nodes[0], tube.nodes[1], tube.nodes[2], tube.nodes[3] });
        const std::string id = b.id;
        rig.settle();
        const auto at = [&] (const char* node) { return std::strcmp (node, "0") == 0 ? 0.0 : rig.dc[(size_t) rig.net.node (node)]; };
        between (id + ": tubes and their number", std::strcmp (tube.model, c.tube) == 0 && 2.0 * tube.value == c.tubes, 1, 1);
        between (id + ": cathode bias as listed", (std::strcmp (tube.nodes[2], "0") != 0) == c.cathodeBias, 1, 1);
        const double k = at (tube.nodes[2]), idle = rig.net.plateCurrent ("OUT.V1", rig.dc);
        const double watt = idle / tube.value * (at (tube.nodes[0]) - k);
        between (id + ": idle dissipation of a plate, W", watt, 0.95 * c.plateWatt, std::min (1.05 * c.plateWatt, c.plateWattMax));
        const auto now = Tube::of (tube.model)->pentode (rig.net.gridVoltage ("OUT.V1", rig.dc), at (tube.nodes[0]) - k, at (tube.nodes[3]) - k);
        between (id + ": idle current of a screen, mA", 1000.0 * now.is, 0.95 * c.screenMilliamp - 0.05, 1.05 * c.screenMilliamp + 0.05);

        const double plates = at (ot.nodes[1]);
        Small side ({ V ("B", "b", plates), V ("S", "s", at (screen.nodes[0])), V ("K", "k", k), R ("RL", "b", "out", 0.25 * c.loadOhm), R ("RS", "s", "g2", screen.value),
                      pentode ("T", tube.model, "out", "in", "k", "g2", tube.value) });
        const double swing = plates - side.rest (k), volts = swing / std::sqrt (2.0) / (0.5 * std::sqrt (c.loadOhm / c.speakerOhm));
        between (id + ": swing of a plate where grid current begins, V", swing, 0.95 * c.swing, 1.05 * c.swing);
        between (id + ": loudspeaker voltage there, V", volts, 0.95 * c.volts, 1.05 * c.volts);
        between (id + ": power there, W", volts * volts / c.speakerOhm, 0.93 * c.watts, 1.07 * c.watts);

        for (const double share : { 0.5, 1.5 })
        {
            Rig other (b, { tube.nodes[0] });
            other.settle();
            other.net.setIdleCurrent (share);
            if (! other.settle()) { between (id + ": operating point with another idle current", 0, 1, 1); continue; }
            between (id + ": idle current with Bias at " + (share < 1.0 ? "0" : "10") + ", share of the listed one", other.net.plateCurrent ("OUT.V1", other.dc) / idle, share - 0.06, share + 0.06);
        }
    }
}

// --- supply ----------------------------------------------------------------------------------------
// Ripple at rest. The specification takes the charge balance of the reservoir: the whole
// current for half a period of the mains. That holds for a rectifier without resistance;
// with its own one the reservoir is charged longer, and the ripple must not become larger.
template <size_t C>
void checkRipple (const Clip (&clips)[C])
{
    using namespace mr::amp;
    for (const auto& c : clips)
    {
        const auto& b = *findBlock (c.block);
        const std::string id = b.id;
        Rig rig (b);
        rig.settle();
        for (int i = 0; i < 8; ++i) rig.net.step (0.0, true);
        std::vector<std::string> nodes;
        PowerSupply::Point point;
        rig.net.supplyCurrents (point.amps.data());
        for (int i = 0; i < rig.net.numSupplies(); ++i) { nodes.push_back (rig.net.supplyName (i)); point.volts[(size_t) i] = rig.dc[(size_t) rig.net.supplyNode (i)]; }
        double shown[2] {}, mean = 0.0, screens = 0.0;
        for (int k = 0; k < 2; ++k)
        {
            point.sourceOhm = k == 0 ? 2.0 : b.supply.sourceOhm; point.correction = 0.0;
            PowerSupply supply;
            supply.prepare (b, 48000.0, nodes); supply.calibrate (point); supply.use (point); supply.start();
            double volts[PowerSupply::kMaxNodes], least = 1.0e9, most = 0.0, behind = 1.0e9, behindTop = 0.0;
            mean = 0.0;
            for (int i = 0; i < 96000; ++i)
            {
                supply.step (point.amps.data(), volts);
                if (i < 64000) continue;
                least = std::min (least, volts[0]); most = std::max (most, volts[0]); mean += volts[0] / 32000.0;
                behind = std::min (behind, volts[1]); behindTop = std::max (behindTop, volts[1]);
            }
            shown[k] = most - least; screens = behindTop - behind;
        }
        std::printf ("      %s: %s, %.0f ohm, %.0f uF: %.1f V at the plates, %.2f V behind the choke\n", b.id, c.rectifier, b.supply.sourceOhm, 1.0e6 * c.reservoir, shown[1], screens);
        between (id + ": ripple with an ideal rectifier, V", shown[0], 0.85 * c.ripple60, 1.15 * c.ripple60);
        between (id + ": ripple with its own rectifier, V", shown[1], 0.4 * c.ripple60, 1.0 * c.ripple60);
        between (id + ": mean voltage at rest", mean, 0.995 * point.volts[0], 1.005 * point.volts[0]);
    }
}

// --- relatives ---------------------------------------------------------------------------------------
// What tells a block from its two nearest relatives, in the words of the specification:
// gain at 1 kHz, tone against 1 kHz, feedback, tubes, and stages biased cold.
template <size_t N>
void checkRelatives (const Relative (&relatives)[N])
{
    using namespace mr::amp;
    for (const auto& r : relatives)
    {
        double gain[2][2] {}, loop[2] {}; std::string tubes[2], cold[2]; double source[2] {};
        for (int k = 0; k < 2; ++k)
        {
            const auto& b = *findBlock (k == 0 ? r.block : r.other);
            Changed open (b);
            for (auto& p : open.parts) if (p.kind == Kind::resistor && (std::strncmp (p.ref, "RFB", 3) == 0 || std::strncmp (p.ref, "RNF", 3) == 0)) p.value *= 1.0e9;
            for (int o = 0; o < 2; ++o)
            {
                Rig rig (o == 0 ? b : open.data, { "spk" });
                rig.settle();
                const auto got = response (rig, { "spk" }, { 1000.0, r.hz }, 2.0e-6, 192000.0, 0.5, 0.2)[0];
                if (o == 0) { gain[k][0] = got[0]; gain[k][1] = got[1]; } else loop[k] = got[0] - gain[k][0];
            }
            const auto* v = partOf (b, "OUT.V1");
            tubes[k] = std::to_string ((int) ((partOf (b, "OUT.V2") != nullptr ? 2.0 : 1.0) * v->value)) + " x " + v->model;
            source[k] = b.supply.sourceOhm;
            double top = 0.0;
            for (int i = 0; i < b.numParts; ++i) if (b.parts[i].kind == Kind::triode && std::strncmp (b.parts[i].ref, "PI", 2) != 0 && std::strncmp (b.parts[i].ref, "F_", 2) != 0)
                for (int j = 0; j < b.numParts; ++j) if (b.parts[j].kind == Kind::resistor && std::strcmp (b.parts[j].nodes[0], b.parts[i].nodes[2]) == 0 && std::strcmp (b.parts[j].nodes[1], "0") == 0 && b.parts[j].value < 50000.0) top = std::max (top, b.parts[j].value);
            cold[k] = top >= 10000.0 ? std::to_string ((int) std::lround (top / 1000.0)) + "k" : "none";
        }
        const std::string name = std::string (r.block) + " against " + r.other;
        between (name + ": gain at 1 kHz, dB", gain[0][0] - gain[1][0], r.gainDb - 0.3, r.gainDb + 0.3);
        between (name + ": " + std::to_string ((int) r.hz) + " Hz against 1 kHz, dB", gain[0][1] - gain[0][0] - gain[1][1] + gain[1][0], r.relativeDb - 0.3, r.relativeDb + 0.3);
        if (r.feedback >= 0.0) { between (name + ": feedback, dB", loop[0], r.feedback - 0.5, r.feedback + 0.5); between (name + ": feedback of the other, dB", loop[1], r.otherFeedback - 0.5, r.otherFeedback + 0.5); }
        if (*r.tubes != 0) between (name + ": " + tubes[0] + " against " + tubes[1], tubes[0] == r.tubes && tubes[1] == r.otherTubes, 1, 1);
        if (*r.cold != 0) between (name + ": cold stages " + cold[0] + " against " + cold[1], cold[0] == r.cold && cold[1] == r.otherCold, 1, 1);
        if (*r.supply != 0) std::printf ("      %s: %s with %.0f ohm against %s with %.0f ohm\n", name.c_str(), r.supply, source[0], r.otherSupply, source[1]);
        std::fflush (stdout);
    }
}
} // namespace amptest
