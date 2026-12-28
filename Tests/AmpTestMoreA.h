#pragma once
// Blocks 44 to 60 of the specification, what the tests of the whole tables leave out:
// every node and every end of every control, the amplifier while it clips, the limits of
// each stage, the output stage on its load line, the ripple of the supply, and the
// differences to the relatives. The numbers come from scripts/amp-more-a.js and are solved
// there twice, in frequency and in time, by programs that share only the tube equations
// with the engine.
#include "AmpTestTables.h"

#include <array>
#include <complex>

namespace amptest::moreA
{
constexpr int kNumHz = 10, kFirst = 44;
struct Run      { const char* block; float set[16]; int first, count; };       // rows of `gains` at these settings
struct Gains    { const char* node; double db[kNumHz]; };
struct Driven   { const char* block; const char* node; float set[16]; double volts, hz, low, high, harmonics[16]; }; // sine and cosine part of 1 to 8
struct Tube     { const char* block; const char* tube; const char* plateNode; const char* cathodeNode; double plate, cathode, gm, rp, up, down, loadOhm, feed; };
struct LoadLine { const char* block; double tubes, plateWatt, screenMilliamp, swing, watts, volts, loadOhm, speakerOhm, milliamps, ripple, reservoir; };
struct Relative { const char* block; const char* other; float set[16], otherSet[16]; const char* speaker; const char* otherSpeaker; double gainDb, hz, relativeDb, feedback, otherFeedback; const char* loop; const char* otherLoop; };

// The seventeen blocks: they are the first ones of the second table.
inline const mr::amp::BlockData& block (int i) { return mr::amp::tableTwo().blocks[i]; }
constexpr int kNumBlocks = 17;

template <typename Row, size_t N, typename Fn>
void rowsOf (const Row (&rows)[N], const char* id, Fn&& fn) { for (const auto& r : rows) if (std::strcmp (r.block, id) == 0) fn (r); }

// Controls of the original, which come before those that every block gets.
inline int ownKnobs (const mr::amp::BlockData& b)
{
    for (int i = 0; i < b.numKnobs; ++i) for (const char* added : { "chorus", "masterVolume", "powerAmp" }) if (std::strcmp (b.knobs[i].id, added) == 0) return i;
    return b.numKnobs;
}
// Like the effect: at rest in the present position of the switches with its default knobs,
// which cannot move the operating point.
inline bool ready (Rig& rig, const mr::amp::BlockData& b, const float (&set)[16])
{
    for (int i = 0; i < ownKnobs (b); ++i) rig.set (i, set[i]);
    return rig.settle();
}
inline std::string changed (const mr::amp::BlockData& b, const float (&set)[16])
{
    std::string t; int count = 0;
    for (int i = 0; i < ownKnobs (b); ++i) if (set[i] != b.knobs[i].def)
    {
        char text[64]; std::snprintf (text, sizeof text, "%s%s %g", t.empty() ? "" : ", ", b.knobs[i].id, set[i]);
        t += text; ++count;
    }
    return count == 0 ? "default" : t;
}

// --- small signals ----------------------------------------------------------------------
template <size_t R, size_t G>
void checkNodes (const Run (&runs)[R], const Gains (&gains)[G], const double (&hz)[kNumHz], int from, int to)
{
    // 0.25 dB, and a little more at 10 kHz, where the step of 5 us begins to show. Op-amps lose
    // more there: the engine follows their bandwidth in steps of first order only. With second
    // order it is 0.24 dB; see Docs/amp-engine.md.
    constexpr double limitDb = 0.25, topDb = 0.3, topDbOpAmps = 0.65;
    const std::vector<double> tones (hz, hz + kNumHz);
    for (int i = from; i < to; ++i)
    {
        const auto& b = block (i);
        std::map<std::string, double> top;                     // highest gain to each node
        rowsOf (runs, b.id, [&] (const Run& r) { for (int k = r.first; k < r.first + r.count; ++k) for (double x : gains[k].db) { auto& t = top.emplace (gains[k].node, -400.0).first->second; t = std::max (t, x); } });
        double worst[2] {}; std::string where[2] { "-", "-" }; int points = 0, settings = 0, over = 0; long long failures = 0;
        bool opAmps = false;
        for (int k = 0; k < b.numParts; ++k) opAmps = opAmps || b.parts[k].kind == mr::amp::Kind::opamp;
        rowsOf (runs, b.id, [&] (const Run& r)
        {
            std::vector<std::string> nodes; double loudest = -400.0;
            for (int k = r.first; k < r.first + r.count; ++k) { nodes.push_back (gains[k].node); for (double x : gains[k].db) loudest = std::max (loudest, x); }
            ++settings;
            inBatches (nodes, [&] (size_t start, const std::vector<std::string>& some)
            {
            Rig rig (b, some);
            if (! ready (rig, b, r.set)) { ++failures; return; }
            // Loud enough for the solver, which leaves a current of a nanoampere alone, and
            // small enough for the tubes: 0.2 V per tone where it is loudest.
            const double amplitude = std::clamp (0.2 * std::pow (10.0, -loudest / 20.0), 5.0e-7, 1.0e-2);
            const auto got = response (rig, some, tones, amplitude, 192000.0, 0.5, 0.2);
            failures += rig.net.stats().failures;
            for (int n = 0; n < (int) some.size(); ++n) for (size_t f = 0; f < tones.size(); ++f)
            {
                const auto& want = gains[r.first + (int) start + n];
                // A bypassed cathode, a screen, what leaks past a control at zero: 80 dB and more
                // below the same node at its loudest, or below the loudest node, nobody hears it.
                if (want.db[f] < top[want.node] - 80.0 || (want.db[f] < -20.0 && want.db[f] < loudest - 80.0)) continue;
                // Four times the limit for what is 60 dB below its loudest or 35 dB below the input,
                // and where the two sides of the output stage cancel each other.
                const bool cancels = std::strcmp (want.node, "OUT.k") == 0 || std::strncmp (want.node, "OUT.s", 5) == 0;
                const double e = std::abs (got[(size_t) n][f] - want.db[f]) * (cancels || want.db[f] < std::max (top[want.node] - 60.0, -35.0) ? 0.25 : 1.0);
                ++points;
                const bool high = hz[f] > 7000.0;
                if (e > (! high ? limitDb : opAmps ? topDbOpAmps : topDb) && ++over <= 12) std::printf ("      %s, %s, %.0f Hz: %.2f dB, reference %.2f dB\n", want.node, changed (b, r.set).c_str(), hz[f], got[(size_t) n][f], want.db[f]);
                if (! (e <= worst[high])) { worst[high] = e; where[high] = std::string (want.node) + ", " + changed (b, r.set) + ", " + std::to_string ((int) hz[f]) + " Hz"; }
            }
            });
        });
        std::printf ("      %s: %d gains at %d settings%s\n", b.id, points, settings, over > 0 ? (", " + std::to_string (over) + " over the limit").c_str() : "");
        between (std::string (b.id) + ": worst gain up to 6 kHz, dB (" + where[0] + ")", worst[0], 0, limitDb);
        between (std::string (b.id) + ": worst gain at 10 kHz, dB (" + where[1] + ")", worst[1], 0, opAmps ? topDbOpAmps : topDb);
        between (std::string (b.id) + ": solver failures", (double) failures, 0, 0);
        std::fflush (stdout);
    }
}

// --- clipping ------------------------------------------------------------------------------
// Harmonics 1 to 8, sine and cosine parts, as the generator takes them.
inline std::array<std::complex<double>, 8> harmonics (const std::vector<double>& y, double rate, double hz, long long begin)
{
    std::array<std::complex<double>, 8> h {};
    for (size_t k = 0; k < h.size(); ++k)
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < y.size(); ++i)
        {
            const double w = 1.0 - std::cos (2.0 * kPi * (double) i / (double) y.size()), p = 2.0 * kPi * (double) (k + 1) * hz * (double) (begin + (long long) i + 1) / rate;
            re += w * y[i] * std::sin (p); im += w * y[i] * std::cos (p);
        }
        h[k] = { 2.0 * re / (double) y.size(), 2.0 * im / (double) y.size() };
    }
    return h;
}

struct Played { std::vector<std::vector<double>> volts; std::vector<double> rest; long long failures = 0; bool settled = false; };
// The last periods of a sine that began at rest, at each of the nodes.
inline Played playSine (const mr::amp::BlockData& b, const Driven& r, const std::vector<std::string>& nodes, double rate, long long begin, long long last)
{
    Played p;
    Options options; options.rate = rate;
    Rig rig (b, nodes, options);
    p.settled = ready (rig, b, r.set);
    if (! p.settled) return p;
    std::vector<int> index; for (const auto& n : nodes) { index.push_back (rig.net.node (n)); p.rest.push_back (rig.dc[(size_t) index.back()]); }
    p.volts.assign (nodes.size(), std::vector<double> ((size_t) last));
    for (long long s = 0; s < begin + last; ++s)
    {
        rig.step (r.volts * std::sin (2.0 * kPi * r.hz * (double) (s + 1) / rate));
        if (s >= begin) for (size_t n = 0; n < nodes.size(); ++n) p.volts[n][(size_t) (s - begin)] = rig.net.voltage (index[n]);
    }
    p.failures = rig.net.stats().failures;
    return p;
}

// The voltages it is beyond for half a percent of the time at either end. Behind the edges of
// a wave that several stages clipped there are spikes shorter than a step of the solver.
inline std::pair<double, double> usualEnds (std::vector<double> y)
{
    const size_t part = y.size() / 200;
    std::nth_element (y.begin(), y.begin() + (std::ptrdiff_t) part, y.end());
    const double low = y[part];
    std::nth_element (y.begin(), y.end() - 1 - (std::ptrdiff_t) part, y.end());
    return { low, y[y.size() - 1 - part] };
}

// Error of the harmonics together against the fundamental, and of the voltages at the ends
// against the distance between them.
template <size_t D>
void checkDriven (const Driven (&driven)[D], int from, int to)
{
    constexpr double limit = 0.02, limitEnds = 0.03;
    constexpr double rate = 192000.0;
    for (int i = from; i < to; ++i)
    {
        const auto& b = block (i);
        double worst = 0.0, worstEnds = 0.0; std::string where = "-", whereEnds = "-"; int points = 0; long long failures = 0;
        size_t k = 0;
        while (k < D)
        {
            const auto& r = driven[k];
            size_t end = k + 1;
            const auto same = [&] (const Driven& q) { return std::strcmp (q.block, r.block) == 0 && q.volts == r.volts && std::memcmp (q.set, r.set, sizeof r.set) == 0; };
            while (end < D && same (driven[end]) && std::strcmp (driven[end].node, r.node) != 0) ++end;
            const size_t first = k; k = end;
            if (std::strcmp (r.block, b.id) != 0) continue;
            std::vector<std::string> nodes;
            for (size_t q = first; q < end; ++q) nodes.push_back (driven[q].node);
            const int periods = r.hz == 100.0 ? 3 : 6;
            const long long begin = std::llround (0.03 * rate);
            const Played y = playSine (b, r, nodes, rate, begin, std::llround (periods * rate / r.hz));
            failures += y.failures;
            if (! y.settled) { ++failures; continue; }
            for (size_t n = 0; n < nodes.size(); ++n)
            {
                const auto& want = driven[first + n];
                const auto [low, high] = usualEnds (y.volts[n]);
                const double off = std::max (std::abs (low - want.low), std::abs (high - want.high)) / std::max (want.high - want.low, 1.0);
                auto wave = y.volts[n];
                for (auto& v : wave) v -= y.rest[n];
                const auto h = harmonics (wave, rate, r.hz, begin);
                double error = 0.0;
                for (size_t q = 0; q < h.size(); ++q) error += std::norm (h[q] - std::complex<double> (want.harmonics[2 * q], want.harmonics[2 * q + 1]));
                error = std::sqrt (error) / std::max (std::hypot (want.harmonics[0], want.harmonics[1]), 1.0e-3);
                char text[200]; std::snprintf (text, sizeof text, "%s, %.2f V, %s", want.node, r.volts, changed (b, r.set).c_str());
                ++points;
                if (error > limit || off > limitEnds) std::printf ("      %s: harmonics off by %.2f %%, extremes by %.2f %%\n", text, 100.0 * error, 100.0 * off);
                if (! (error <= worst)) { worst = error; where = text; }
                if (! (off <= worstEnds)) { worstEnds = off; whereEnds = text; }
            }
        }
        between (std::string (b.id) + ": harmonics of a driven sine at " + std::to_string (points) + " places, error (" + where + ")", worst, 0, limit);
        between (std::string (b.id) + ": highest and lowest voltage while driven, error (" + whereEnds + ")", worstEnds, 0, limitEnds);
        between (std::string (b.id) + ": samples without a solution", (double) failures, 0, 0);
        std::fflush (stdout);
    }
}

// --- single stages ----------------------------------------------------------------------------
// A few parts, driven at the node "in".
class Small
{
public:
    explicit Small (std::vector<mr::amp::Part> parts, const char* speaker = "out") : parts_ (std::move (parts))
    {
        data_.id = "test"; data_.name = data_.reference = data_.note = ""; data_.parts = parts_.data(); data_.numParts = (int) parts_.size();
        data_.speaker = speaker; data_.preampOut = speaker; data_.ratedWatts = 1.0;
    }
    Small (const Small&) = delete;
    Small& operator= (const Small&) = delete;
    bool start (const std::vector<std::string>& watch)
    {
        mr::amp::Network::Options o; o.watch = watch; o.asDrawn = true;
        net.prepare (data_, 192000.0, o);
        net.refresh();
        if (! net.solveDc (dc)) return false;
        net.start (dc);
        return true;
    }
    // Where the output comes to rest when the input is brought to `volts` slowly.
    double rest (double volts)
    {
        if (! start ({ "out" })) return NAN;
        for (int i = 0; i < 40000; ++i) net.step (volts * std::min (1.0, i / 20000.0));
        return net.stats().failures > 0 ? NAN : net.voltage (net.node ("out"));
    }
    mr::amp::Network net;
    std::vector<double> dc;
private:
    std::vector<mr::amp::Part> parts_;
    mr::amp::BlockData data_;
};
// The part of that name in the default position of the switches, free of conditions.
inline bool present (const mr::amp::BlockData& b, const mr::amp::Part& p) { for (const auto& w : p.when) if (w.param >= 0 && ((w.mask >> (int) b.knobs[w.param].def) & 1u) == 0) return false; return true; }
inline mr::amp::Part partOf (const mr::amp::BlockData& b, const char* ref)
{
    for (int i = 0; i < b.numParts; ++i) if (std::strcmp (b.parts[i].ref, ref) == 0 && present (b, b.parts[i])) { auto p = b.parts[i]; for (auto& w : p.when) w = {}; return p; }
    return {};
}

// Voltages of plate and cathode, slope and plate resistance there, and how far the plate can
// go: up to the supply when the tube is cut off, down to where the grid reaches the cathode.
template <size_t T>
void checkTubes (const Tube (&tubes)[T])
{
    using namespace mr::amp;
    for (int i = 0; i < kNumBlocks; ++i)
    {
        const auto& b = block (i);
        std::vector<std::string> watch;
        rowsOf (tubes, b.id, [&] (const moreA::Tube& s) { watch.push_back (s.plateNode); watch.push_back (s.cathodeNode); });
        if (watch.empty()) continue;                          // transistors and op-amps only
        Rig rig (b, watch);
        double volts = 0.0, slopes = 0.0, limits = 0.0; std::string at[3]; int count = 0, limited = 0;
        const auto take = [&] (int which, double& worst, double error, const std::string& where) { if (! (error <= worst)) { worst = error; at[which] = where; } };
        between (std::string (b.id) + ": operating point found", rig.settle(), 1, 1);
        rowsOf (tubes, b.id, [&] (const moreA::Tube& s)
        {
            ++count;
            const auto part = partOf (b, s.tube);
            const double vp = rig.dc[(size_t) rig.net.node (s.plateNode)], vk = rig.dc[(size_t) rig.net.node (s.cathodeNode)];
            take (0, volts, std::abs (vp - s.plate) / std::max (s.plate, 1.0), std::string (s.tube) + " plate");
            take (0, volts, std::abs (vk - s.cathode) / std::max (std::abs (s.cathode), 0.5), std::string (s.tube) + " cathode");
            const auto t = mr::amp::Tube::of (part.model)->triode (rig.net.gridVoltage (s.tube, rig.dc), vp - vk);
            take (1, slopes, std::max (std::abs (1000.0 * t.gm * part.value / s.gm - 1.0), std::abs (1.0 / (t.gp * part.value) / s.rp - 1.0)), s.tube);
            if (s.loadOhm <= 0.0 || s.up <= 0.0) return;       // a follower has no plate load
            ++limited;
            Small up ({ V ("B", "b", s.feed), V ("K", "k", s.cathode), R ("Ra", "b", "out", s.loadOhm), triode ("T", part.model, "out", "in", "k", part.value) }),
                  down ({ V ("B", "b", s.feed), V ("K", "k", s.cathode), R ("Ra", "b", "out", s.loadOhm), triode ("T", part.model, "out", "in", "k", part.value) });
            take (2, limits, std::abs (up.rest (s.cathode - 40.0) - s.plate - s.up) / s.up, std::string (s.tube) + " upwards");
            take (2, limits, std::abs (s.plate - down.rest (s.cathode) - s.down) / s.down, std::string (s.tube) + " downwards");
        });
        std::printf ("      %s: %d tubes, %d of them with a plate load\n", b.id, count, limited);
        between (std::string (b.id) + ": plate and cathode voltages (" + at[0] + ")", volts, 0, 0.02);
        between (std::string (b.id) + ": slope and plate resistance (" + at[1] + ")", slopes, 0, 0.02);
        between (std::string (b.id) + ": swing to cut-off and to zero grid voltage (" + at[2] + ")", limits, 0, 0.02);
    }
}

// --- output stage ---------------------------------------------------------------------------------
// First as the specification computed it: one side alone with its share of the load and a
// stiff supply, its grid at the voltage of the cathode. Then both sides with the real
// transformer, driven by a sine of that size: its windings take 5 to 20 % of the power, flat tops give some back.
template <size_t L, size_t O>
void checkLoadLines (const LoadLine (&lines)[L], const Output (&outputs)[O])
{
    using namespace mr::amp;
    for (const auto& s : lines)
    {
        const auto& b = *findBlock (s.block);
        const std::string id = b.id;
        const Part tubes[2] { partOf (b, "OUT.V1"), partOf (b, "OUT.V2") };
        const auto& one = tubes[0];
        const bool single = tubes[1].model == nullptr;
        const Part ot = partOf (b, "OT"), rl = partOf (b, "RL");
        Rig rig (b, { one.nodes[0], one.nodes[1], one.nodes[2], one.nodes[3], b.speaker });
        between (id + ": operating point found", rig.settle(), 1, 1);
        const auto at = [&] (const char* node) { return std::strcmp (node, "0") == 0 ? 0.0 : rig.dc[(size_t) rig.net.node (node)]; };
        const auto screenResistor = [&] (const Part& tube) { for (int i = 0; i < b.numParts; ++i) if (b.parts[i].kind == Kind::resistor && std::strncmp (b.parts[i].ref, "PS.", 3) != 0 && std::strcmp (b.parts[i].nodes[1], tube.nodes[3]) == 0) return b.parts[i]; return Part {}; };
        const double cathode = at (one.nodes[2]), feed = at (ot.nodes[1]);
        between (id + ": idle dissipation of a plate, W", rig.net.plateCurrent ("OUT.V1", rig.dc) / one.value * (at (one.nodes[0]) - cathode), 0.95 * s.plateWatt, 1.05 * s.plateWatt);
        const auto idle = mr::amp::Tube::of (one.model)->pentode (rig.net.gridVoltage ("OUT.V1", rig.dc), at (one.nodes[0]) - cathode, at (one.nodes[3]) - cathode);
        each (outputs, b.id, [&] (const Output& o) { between (id + ": idle current of a screen, mA", 1000.0 * idle.is, 0.95 * o.screenMilliamps - 0.02, 1.05 * o.screenMilliamps + 0.02); });

        // One side on its load line.
        const Part stopper = screenResistor (one);
        const double load = single ? s.loadOhm : 0.25 * s.loadOhm, screenFeed = stopper.model == nullptr && stopper.value > 0.0 ? at (stopper.nodes[0]) : at (one.nodes[3]);
        Small side ({ V ("B", "b", feed), V ("K", "k", cathode), V ("S", "s", screenFeed), R ("RL", "b", "out", load), R ("RS", "s", "g2", stopper.value > 0.0 ? stopper.value : 1.0), pentode ("T", one.model, "out", "in", "k", "g2", one.value) });
        const double swing = feed - side.rest (cathode);
        between (id + ": swing of a plate down to grid current, V", swing, 0.95 * s.swing, 1.05 * s.swing);
        // A single tube can only let go of the current it has at rest.
        const double peak = single ? std::min (swing, load * rig.net.plateCurrent ("OUT.V1", rig.dc)) : swing;
        between (id + ": loudspeaker voltage there, V rms", peak / ot.value / std::sqrt (2.0), 0.95 * s.volts, 1.05 * s.volts);
        between (id + ": power there, W", peak * peak / 2.0 / load, 0.95 * s.watts, 1.05 * s.watts);

        // Everything from the output grids on.
        std::vector<Part> parts;
        std::vector<std::string> names;
        for (int i = 0; i < rig.net.numSupplies(); ++i) names.push_back (rig.net.supplyName (i));
        for (size_t i = 0; i < names.size(); ++i) parts.push_back (V ("B", names[i].c_str(), rig.dc[(size_t) rig.net.supplyNode ((int) i)]));
        if (std::strcmp (one.nodes[2], "0") != 0) parts.push_back (V ("K", one.nodes[2], cathode));
        for (int k = 0; k < (single ? 1 : 2); ++k)
        {
            const auto& tube = tubes[k];
            parts.push_back (tube);
            if (const Part r = screenResistor (tube); r.value > 0.0) parts.push_back (r);
            parts.push_back (gain (k == 0 ? "G1" : "G2", "in", k == 0 ? "d1" : "d2", k == 0 ? 1.0 : -1.0));
            parts.push_back (C (k == 0 ? "C1" : "C2", k == 0 ? "d1" : "d2", tube.nodes[1], 0.01));
            parts.push_back (V (k == 0 ? "E1" : "E2", k == 0 ? "e1" : "e2", at (tube.nodes[1])));
            parts.push_back (R (k == 0 ? "R1" : "R2", k == 0 ? "e1" : "e2", tube.nodes[1], 1.0e6));
        }
        parts.push_back (ot); parts.push_back (rl);
        Small stage (parts, b.speaker);
        between (id + ": output stage alone finds its operating point", stage.start ({ b.speaker }), 1, 1);
        const double top = -rig.net.gridVoltage ("OUT.V1", rig.dc);
        const int speaker = stage.net.node (b.speaker);
        double re = 0.0, im = 0.0;
        for (int i = 0; i < 9600; ++i)
        {
            const double p = 2.0 * kPi * 400.0 * i / 192000.0;
            stage.net.step (top * std::sin (p));
            if (i >= 4800) { re += stage.net.voltage (speaker) * std::sin (p) / 2400.0; im += stage.net.voltage (speaker) * std::cos (p) / 2400.0; }
        }
        between (id + ": power of the whole output stage, W", (re * re + im * im) / 2.0 / s.speakerOhm, 0.75 * s.watts, 1.3 * s.watts);
        between (id + ": solver failures", (double) stage.net.stats().failures, 0, 0);

        if (s.ripple <= 0.0) continue;
        // Reservoir and rectifier. The charge balance of the specification, I / 2 f C, leaves out
        // that the reservoir is not drained while it is charged. With a rectifier of 3 ohm that
        // is the part of the half wave above peak - ripple.
        double shown[2] {}, amps = 0.0;
        for (int k = 0; k < 2; ++k)
        {
            PowerSupply::Point point;
            for (int i = 0; i < 4; ++i) rig.net.step (0.0, true);
            rig.net.supplyCurrents (point.amps.data());
            amps = 0.0;
            for (int i = 0; i < rig.net.numSupplies(); ++i) { point.volts[(size_t) i] = rig.dc[(size_t) rig.net.supplyNode (i)]; amps += point.amps[(size_t) i]; }
            for (int i = 0; i < b.numParts; ++i) if (std::strncmp (b.parts[i].ref, "PS.", 3) == 0 && b.parts[i].kind == Kind::resistor && std::strcmp (b.parts[i].nodes[1], "0") == 0) amps += at (b.parts[i].nodes[0]) / b.parts[i].value; // bleeder
            point.sourceOhm = k == 0 ? 3.0 : b.supply.sourceOhm;
            PowerSupply supply;
            supply.prepare (b, 48000.0, names); supply.calibrate (point); supply.use (point); supply.start();
            double volts[PowerSupply::kMaxNodes], least = 1.0e9, most = 0.0;
            for (int i = 0; i < 48000; ++i) { supply.step (point.amps.data(), volts); if (i >= 40000) { least = std::min (least, volts[0]); most = std::max (most, volts[0]); } }
            shown[k] = most - least;
        }
        const double drained = amps / (2.0 * PowerSupply::kMainsHz * s.reservoir), mean = rig.dc[(size_t) rig.net.supplyNode (0)];
        double want = drained;
        for (int i = 0; i < 40; ++i) want = drained * (1.0 - std::acos (1.0 - want / (mean + 0.5 * want)) / kPi);
        std::printf ("      %s: %.1f mA, specification %.1f mA; ripple %.1f V by its formula, %.1f V with the rectifier of the block\n", b.id, 1000.0 * amps, s.milliamps, s.ripple, shown[1]);
        between (id + ": charge balance of the specification, V", drained, 0.95 * s.ripple, 1.05 * s.ripple);
        between (id + ": ripple at rest, V", shown[0], 0.95 * want, 1.05 * want);
    }
}

// --- relatives -------------------------------------------------------------------------------------
template <size_t N>
void checkRelatives (const Relative (&relatives)[N])
{
    for (const auto& s : relatives)
    {
        double gain[2][2] {}, loop[2] {};
        for (int k = 0; k < 2; ++k)
        {
            const auto& b = *mr::amp::findBlock (k == 0 ? s.block : s.other);
            const char* speaker = k == 0 ? s.speaker : s.otherSpeaker; const char* parts = k == 0 ? s.loop : s.otherLoop;
            std::vector<double> hz { 1000.0 }; if (s.hz != 1000.0) hz.push_back (s.hz);
            for (int open = 0; open < (*parts != 0 ? 2 : 1); ++open)
            {
                Changed other (b);
                if (open == 1) for (const char* c = parts; *c != 0;) { const char* e = std::strchr (c, ','); const std::string ref = e != nullptr ? std::string (c, e) : std::string (c); other.scale (ref.c_str(), 1.0e9); c = e != nullptr ? e + 1 : c + ref.size(); }
                Rig rig (open == 1 ? other.data : b, { speaker });
                const auto& set = k == 0 ? s.set : s.otherSet;
                if (! ready (rig, b, set)) { gain[k][0] = NAN; continue; }
                const auto got = response (rig, { speaker }, hz, 2.0e-6, 192000.0, 0.2, 0.3)[0];
                if (open == 0) { gain[k][0] = got[0]; gain[k][1] = got.back(); } else loop[k] = got[0] - gain[k][0];
            }
        }
        const std::string name = std::string (s.block) + " against " + (s.other + 4) + ": ";
        between (name + "gain at 1 kHz, dB", gain[0][0] - gain[1][0], s.gainDb - 0.3, s.gainDb + 0.3);
        between (name + "at " + std::to_string ((int) s.hz) + " Hz relative to 1 kHz, dB", gain[0][1] - gain[0][0] - gain[1][1] + gain[1][0], s.relativeDb - 0.3, s.relativeDb + 0.3);
        if (s.feedback < 0.0) continue;
        between (name + "feedback of its own, dB", loop[0], s.feedback - 0.5, s.feedback + 0.5);
        between (name + "feedback of the other, dB", loop[1], s.otherFeedback - 0.5, s.otherFeedback + 0.5);
    }
}
} // namespace amptest::moreA
