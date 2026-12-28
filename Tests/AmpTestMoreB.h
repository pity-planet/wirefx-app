#pragma once
// Blocks 61 to 77, what the tests of the whole tables leave out: slopes, limits and bypass
// corners of each stage, operating points in every switch position, the output stage on its
// load line, the ripple of the supply, clipping against a second solver, and notes that have
// to stay steady. The numbers come from scripts/amp-more-b.js.
#include "AmpTestTables.h"

#include <cstring>
#include <stdexcept>

namespace amptest
{
// harmonics: sine and cosine part of 1 to 8, in volts.
struct Driven { const char* block; const char* node; Setting set[10]; double hz, volts, low, high, harmonics[16]; };
struct Bench
{
    const char* block; const char* tube; const char* plateNode; const char* cathodeNode;
    double plate, cathode, gm, rp, gainDb, up, down, zeroHz, poleHz, liftDb, feedbackGainDb; // gm in mA per volt; 0: not listed
    double loadOhm, feed, footOhm, bypass;                                                   // plate and cathode parts, voltage of the supply node
};
struct Clip { const char* block; const char* tube; int tubes; bool cathodeBias; double plateWatt, plateWattMax, screenMilliamp, swing, watts, volts, loadOhm, speakerOhm, rated, milliamps, ripple; };
struct Claim { const char* block; const char* relative; double gainDb, hz, relativeDb, feedback, otherFeedback; }; // feedback -1: not named

constexpr int kFirstB = 17, kNumB = 17;                      // place of block 61 within the second table
inline const mr::amp::BlockData& blockB (int i) { return mr::amp::tableTwo().blocks[kFirstB + i]; }
inline bool isSwitch (const mr::amp::Knob& k) { return k.choices != nullptr || k.unit == mr::Unit::onOff; }
inline const mr::amp::Part& partOf (const mr::amp::BlockData& b, const char* ref)
{
    for (int i = 0; i < b.numParts; ++i) if (std::strcmp (b.parts[i].ref, ref) == 0) return b.parts[i];
    throw std::runtime_error (std::string (b.id) + " has no " + ref);
}

// The worst of several errors, and where it was.
struct Worst
{
    double error = 0.0; std::string at = "-"; int count = 0;
    void take (double e, const std::string& where) { ++count; if (! (e <= error)) { error = e; at = where; } }
};

// A few parts between ideal voltages.
struct Few
{
    std::vector<mr::amp::Part> parts;
    mr::amp::BlockData data;
    explicit Few (std::vector<mr::amp::Part> p) : parts (std::move (p))
    {
        data.id = "few"; data.name = data.reference = data.note = ""; data.parts = parts.data(); data.numParts = (int) parts.size();
        data.speaker = data.preampOut = "out"; data.ratedWatts = 1.0;
    }
    double rest()
    {
        Options o; o.supply = false;
        Rig rig (data, { "out" }, o);
        return rig.settle() ? rig.dc[(size_t) rig.net.node ("out")] : NAN;
    }
    std::vector<double> gains (const std::vector<double>& hz, double rate)
    {
        Options o; o.supply = false; o.rate = rate;
        Rig rig (data, { "out" }, o);
        if (! rig.settle()) return std::vector<double> (hz.size(), NAN);
        return response (rig, { "out" }, hz, 1.0e-3, rate, 1.0, 0.4)[0];
    }
};

// --- each stage ----------------------------------------------------------------------------
// Voltages, slope and plate resistance at rest, gain, how far the plate can go to either side
// (up to the supply when the tube is cut off, down to where the grid reaches the cathode),
// and the corner of the bypass capacitor. The stage stands alone for the last three.
template <size_t N>
void checkStages (const Bench (&stages)[N])
{
    using namespace mr::amp;
    for (int i = 0; i < kNumB; ++i)
    {
        const auto& b = blockB (i);
        const std::string id = b.id;
        Rig rig (b);
        between (id + ": operating point found", rig.settle(), 1, 1);
        Worst volts, slopes, gain, limits, corner;
        each (stages, b.id, [&] (const Bench& s)
        {
            const auto& tube = partOf (b, s.tube);
            const double vp = rig.dc[(size_t) rig.net.node (s.plateNode)], vk = rig.dc[(size_t) rig.net.node (s.cathodeNode)];
            volts.take (std::abs (vp - s.plate) / s.plate, std::string (s.tube) + " plate");
            volts.take (std::abs (vk - s.cathode) / std::max (s.cathode, 0.5), std::string (s.tube) + " cathode");
            const auto t = Tube::of (tube.model)->triode (rig.net.gridVoltage (s.tube, rig.dc), vp - vk);
            slopes.take (std::abs (1000.0 * t.gm / s.gm - 1.0), std::string (s.tube) + " slope");
            slopes.take (std::abs (1.0 / t.gp / s.rp - 1.0), std::string (s.tube) + " plate resistance");
            if (s.gainDb > 0.0) gain.take (std::abs (20.0 * std::log10 (t.gm / (t.gp + 1.0 / s.loadOhm)) - s.gainDb), s.tube);
            if (s.up > 0.0) for (const bool cut : { true, false })
            {
                Few alone ({ V ("B", "b", s.feed), V ("K", "k", s.cathode), V ("G", "g", s.cathode - (cut ? 60.0 : 0.0)), R ("Ra", "b", "out", s.loadOhm), triode ("T", tube.model, "out", "g", "k") });
                const double got = cut ? alone.rest() - s.plate : s.plate - alone.rest(), want = cut ? s.up : s.down;
                limits.take (std::abs (got - want) / want, std::string (s.tube) + (cut ? " cut off" : " with the grid at the cathode"));
            }
            if (s.poleHz <= 0.0 && s.feedbackGainDb <= 0.0) return;
            std::vector<Part> parts { V ("B", "b", s.feed), R ("Ra", "b", "out", s.loadOhm), R ("Rk", "k", "0", s.footOhm), triode ("T", tube.model, "out", "in", "k") };
            if (s.bypass > 0.0) parts.push_back (C ("Ck", "k", "0", s.bypass));
            Few alone (parts);
            if (s.poleHz > 0.0)
            {
                const double low = std::max (1.0, std::round (s.poleHz)), high = std::min (50.0 * low, 8000.0);
                const auto lift = [&s] (double f) { return 10.0 * std::log10 ((1.0 + f * f / s.zeroHz / s.zeroHz) / (1.0 + f * f / s.poleHz / s.poleHz)); };
                const auto got = alone.gains ({ low, high }, 48000.0);
                corner.take (std::abs (got[1] - got[0] - lift (high) + lift (low)), std::string (s.tube) + " at " + std::to_string ((int) low) + " Hz");
                corner.take (std::abs (20.0 * std::log10 (s.poleHz / s.zeroHz) - s.liftDb), std::string (s.tube) + " whole lift");
            }
            else corner.take (std::abs (alone.gains ({ 1000.0 }, 48000.0)[0] - s.feedbackGainDb), std::string (s.tube) + " without a capacitor");
        });
        between (id + ": plate and cathode voltages of " + std::to_string (volts.count / 2) + " tubes (" + volts.at + ")", volts.error, 0, 0.02);
        between (id + ": their slopes (" + slopes.at + ")", slopes.error, 0, 0.02);
        between (id + ": unloaded gain, dB (" + gain.at + ")", gain.error, 0, 0.2);
        between (id + ": swing to both ends, " + std::to_string (limits.count) + " (" + limits.at + ")", limits.error, 0, 0.02);
        between (id + ": bypass and cathode feedback, dB (" + corner.at + ")", corner.error, 0, 0.2);
    }
}

// Voltages at every tube in every other position of the switches.
template <size_t N>
void checkSwitchedRest (const Volt (&rests)[N])
{
    for (int i = 0; i < kNumB; ++i)
    {
        const auto& b = blockB (i);
        Worst worst; int positions = 0; std::string last; std::unique_ptr<Rig> rig;
        each (rests, b.id, [&] (const Volt& v)
        {
            const auto name = settingText (v.set, b);
            if (name != last) { rig = std::make_unique<Rig> (b); rig->set (v.set); last = name; ++positions; if (! rig->settle()) { worst.take (NAN, name); return; } }
            if (! rig->dc.empty()) worst.take (std::abs (rig->dc[(size_t) rig->net.node (v.node)] - v.computed) / std::max (std::abs (v.computed), 1.0), std::string (v.node) + ", " + name);
        });
        if (positions > 0) between (std::string (b.id) + ": " + std::to_string (worst.count) + " voltages in " + std::to_string (positions) + " positions of the switches (" + worst.at + ")", worst.error, 0, 0.01);
    }
}

// --- output stage and supply -----------------------------------------------------------------
// One side alone on its load line with stiff supplies: a quarter of the load between the
// plates, the cathode held where it rests, the grid brought up to it. Then the ripple of the
// reservoir at the idle current, and with the rectifier's own resistance no more than that.
template <size_t N>
void checkOutputs (const Clip (&clips)[N])
{
    using namespace mr::amp;
    for (const auto& c : clips)
    {
        const auto& b = *findBlock (c.block);
        const std::string id = b.id;
        const auto& tube = partOf (b, "OUT.V1"); const auto& ot = partOf (b, "OT");
        Rig rig (b);
        rig.settle();
        const auto at = [&] (const char* node) { return std::strcmp (node, "0") == 0 ? 0.0 : rig.dc[(size_t) rig.net.node (node)]; };
        between (id + ": tubes, their number and bias as listed", std::strcmp (tube.model, c.tube) == 0 && 2.0 * tube.value == c.tubes && (std::strcmp (tube.nodes[2], "0") != 0) == c.cathodeBias, 1, 1);
        const double k = at (tube.nodes[2]), feed = at (ot.nodes[1]);
        between (id + ": idle dissipation of a plate, W", rig.net.plateCurrent ("OUT.V1", rig.dc) / tube.value * (at (tube.nodes[0]) - k), 0.95 * c.plateWatt, std::min (1.05 * c.plateWatt, c.plateWattMax));
        const auto rest = Tube::of (tube.model)->pentode (rig.net.gridVoltage ("OUT.V1", rig.dc), at (tube.nodes[0]) - k, at (tube.nodes[3]) - k);
        between (id + ": idle current of a screen, mA", 1000.0 * rest.is, 0.95 * c.screenMilliamp - 0.05, 1.05 * c.screenMilliamp + 0.05);
        // Screens behind a resistor, or straight at their supply.
        std::vector<Part> side { V ("B", "b", feed), V ("K", "k", k), R ("RL", "b", "out", 0.25 * c.loadOhm) };
        const Part* screen = nullptr;
        for (int i = 0; i < b.numParts; ++i) if (std::strcmp (b.parts[i].ref, "OUT.Rsc1") == 0) screen = &b.parts[i];
        side.push_back (V ("S", screen != nullptr ? "s" : "g2", at (screen != nullptr ? screen->nodes[0] : tube.nodes[3])));
        if (screen != nullptr) side.push_back (R ("RS", "s", "g2", screen->value));
        side.push_back (pentode ("T", tube.model, "out", "k", "k", "g2", tube.value));
        const double swing = feed - Few (side).rest(), volts = swing / std::sqrt (2.0) / (0.5 * std::sqrt (c.loadOhm / c.speakerOhm));
        between (id + ": swing of a plate where grid current begins, V", swing, 0.95 * c.swing, 1.05 * c.swing);
        between (id + ": loudspeaker voltage there, V", volts, 0.95 * c.volts, 1.05 * c.volts);
        between (id + ": power there, W", volts * volts / c.speakerOhm, 0.93 * c.watts, 1.07 * c.watts);

        for (int i = 0; i < 8; ++i) rig.net.step (0.0, true);
        std::vector<std::string> nodes; PowerSupply::Point point;
        rig.net.supplyCurrents (point.amps.data());
        for (int i = 0; i < rig.net.numSupplies(); ++i) { nodes.push_back (rig.net.supplyName (i)); point.volts[(size_t) i] = rig.dc[(size_t) rig.net.supplyNode (i)]; }
        double shown[2] {}, mean = 0.0;
        for (int way = 0; way < 2; ++way)
        {
            point.sourceOhm = way == 0 ? 2.0 : b.supply.sourceOhm; point.correction = 0.0;
            PowerSupply supply;
            supply.prepare (b, 48000.0, nodes); supply.calibrate (point); supply.use (point); supply.start();
            double v[PowerSupply::kMaxNodes], low = 1.0e9, high = 0.0;
            mean = 0.0;
            for (int i = 0; i < 96000; ++i) { supply.step (point.amps.data(), v); if (i < 64000) continue; low = std::min (low, v[0]); high = std::max (high, v[0]); mean += v[0] / 32000.0; }
            shown[way] = high - low;
        }
        between (id + ": ripple with an ideal rectifier, V", shown[0], 0.85 * c.ripple, 1.15 * c.ripple);
        between (id + ": ripple with its own rectifier, V", shown[1], 0.4 * c.ripple, 1.0 * c.ripple);
        between (id + ": mean voltage of the first supply node", mean, 0.995 * point.volts[0], 1.005 * point.volts[0]);
    }
}

// --- clipping -----------------------------------------------------------------------------------
// The same sine from rest through the engine and through scripts/amp-waveform.js, which
// solves the parts list undivided and at twice the rate: harmonics 1 to 8 together against
// the strongest, and the ends of the swing against the swing, at every tube.
template <size_t N>
void checkDriven (const Driven (&driven)[N], int from, int to, double limit = 0.03, double limitEnds = 0.04)
{
    constexpr double rate = 192000.0;
    for (int i = from; i < to; ++i)
    {
        const auto& b = blockB (i);
        std::map<std::string, std::vector<const Driven*>> runs;
        each (driven, b.id, [&] (const Driven& d) { char text[48]; std::snprintf (text, sizeof text, ", %.2f V, %.0f Hz", d.volts, d.hz); runs[settingText (d.set, b) + text].push_back (&d); });
        Worst tone, ends; long long failures = 0;
        for (const auto& [name, list] : runs)
        {
            std::vector<std::string> nodes; for (const auto* d : list) nodes.push_back (d->node);
            Rig rig (b, nodes);
            rig.set (list.front()->set);
            if (! rig.settle()) { tone.take (NAN, name); continue; }
            const long long before = std::llround (0.03 * rate), count = std::llround (0.05 * rate);
            std::vector<int> index; for (const auto& n : nodes) index.push_back (rig.net.node (n));
            std::vector<std::vector<double>> wave (nodes.size(), std::vector<double> ((size_t) count));
            for (long long s = 0; s < before + count; ++s)
            {
                rig.step (list.front()->volts * std::sin (2.0 * kPi * list.front()->hz * (double) (s + 1) / rate));
                if (s >= before) for (size_t n = 0; n < nodes.size(); ++n) wave[n][(size_t) (s - before)] = rig.net.voltage (index[n]);
            }
            failures += rig.net.stats().failures;
            for (size_t n = 0; n < nodes.size(); ++n)
            {
                const auto& want = *list[n]; auto& y = wave[n];
                double off = 0.0, top = 1.0e-3;
                for (int k = 1; k <= 8; ++k)
                {
                    double re = 0.0, im = 0.0;
                    for (long long s = 0; s < count; ++s)
                    {
                        const double w = 1.0 - std::cos (2.0 * kPi * (double) s / (double) count), p = 2.0 * kPi * k * want.hz * (double) (before + s + 1) / rate, v = w * (y[(size_t) s] - rig.dc[(size_t) index[n]]);
                        re += v * std::sin (p); im += v * std::cos (p);
                    }
                    const double x = want.harmonics[2 * k - 2], z = want.harmonics[2 * k - 1];
                    off += std::pow (2.0 * re / (double) count - x, 2) + std::pow (2.0 * im / (double) count - z, 2); top = std::max (top, std::hypot (x, z));
                }
                const auto part = (size_t) count / 200;
                std::sort (y.begin(), y.end());
                const double error = std::sqrt (off) / top, beyond = std::max (std::abs (y[part] - want.low), std::abs (y[(size_t) count - 1 - part] - want.high)) / std::max (want.high - want.low, 1.0);
                if (error > limit || beyond > limitEnds) std::printf ("      %s, %s: harmonics off by %.1f %%, ends by %.1f %%\n", want.node, name.c_str(), 100.0 * error, 100.0 * beyond);
                tone.take (error, std::string (want.node) + ", " + name); ends.take (beyond, std::string (want.node) + ", " + name);
            }
        }
        const std::string id = b.id;
        between (id + ": harmonics at " + std::to_string (tone.count) + " places (" + tone.at + ")", tone.error, 0, limit);
        between (id + ": ends of the swing (" + ends.at + ")", ends.error, 0, limitEnds);
        between (id + ": samples without a solution", (double) failures, 0, 5);
        std::fflush (stdout);
    }
}

// --- steady notes ---------------------------------------------------------------------------------
// A note whose period is a whole number of steps, with every gain, master, switch and
// everything turned up: each period has to repeat the one before it. The engine divides the
// amplifier; where a border is in the wrong place, a loud note becomes noise. See TOGETHER
// in scripts/amp-tables.js.
inline void checkSteady (int from, int to, double limitDb = -35.0)
{
    using Turns = std::vector<std::pair<int, float>>;
    for (int i = from; i < to; ++i)
    {
        const auto& b = blockB (i);
        std::vector<std::pair<std::string, Turns>> cases { { "default", {} } };
        Turns up, gain, master; std::vector<std::pair<std::string, Turns>> positions;
        for (int k = 0; k < b.numKnobs; ++k)
        {
            const auto& q = b.knobs[k]; const std::string id = q.id;
            bool added = q.unit == mr::Unit::decibel;
            for (const char* a : { "masterVolume", "powerAmp", "sag", "ripple", "hum", "bias", "biasShift", "load" }) added = added || id == a;
            if (added) continue;
            if (isSwitch (q)) { int count = 1; for (const char* s = q.choices; *s != 0; ++s) count += *s == '|'; for (int c = 0; c < count; ++c) if (c != (int) q.def) positions.push_back ({ id + " " + std::to_string (c), { { k, (float) c } } }); continue; }
            up.push_back ({ k, 10.0f });
            if (id == "gain" || id == "gain2" || id == "volumeb" || id == "volumen" || id == "volume") gain.push_back ({ k, 10.0f });
            if (id == "master" || id == "level" || id == "volume") master.push_back ({ k, 10.0f });
        }
        cases.push_back ({ "gain up", gain });
        if (! master.empty()) { cases.push_back ({ "master up", master }); auto both = gain; both.insert (both.end(), master.begin(), master.end()); cases.push_back ({ "gain and master up", both }); }
        cases.push_back ({ "everything up", up });
        for (const auto& p : positions) for (const auto& [name, turns] : { std::pair<std::string, Turns> { "", {} }, { ", gain up", gain }, { ", everything up", up } }) { auto t = p.second; t.insert (t.end(), turns.begin(), turns.end()); cases.push_back ({ p.first + name, t }); }

        Worst worst; long long failures = 0, steps = 0; int unsteady = 0;
        Options options; options.loudspeaker = true;
        for (const auto& [name, turns] : cases)
        {
            Rig rig (b, { b.speaker }, options);
            for (const auto& [k, v] : turns) if (isSwitch (b.knobs[k])) rig.set (k, v);
            if (! rig.settle()) { worst.take (NAN, name); continue; }
            for (const auto& [k, v] : turns) if (! isSwitch (b.knobs[k])) rig.set (k, v);
            for (const int period : { 600, 300, 192 }) for (const double volts : { 0.2, 0.75, 2.2 })
            {
                if (! rig.settle()) continue;
                const int wait = 28800 / period * period, count = 5760 / period * period, node = rig.net.node (b.speaker);
                std::vector<double> last ((size_t) period);
                double off = 0.0, power = 0.0, mean = 0.0;
                for (int s = 0; s < wait + count; ++s)
                {
                    rig.step (volts * std::sin (2.0 * kPi * (s % period) / period));
                    const double v = rig.net.voltage (node); double& before = last[(size_t) (s % period)];
                    if (s >= wait) { off += (v - before) * (v - before); power += v * v; mean += v; }
                    before = v;
                }
                steps += wait + count;
                const double db = 10.0 * std::log10 ((off + 1.0e-20) / (power - mean * mean / count + 1.0e-20));
                char text[64]; std::snprintf (text, sizeof text, ", %d Hz, %.2f V", 192000 / period, volts);
                if (db > limitDb) { ++unsteady; std::printf ("      %s%s: %.1f dB\n", name.c_str(), text, db); }
                worst.take (std::max (0.0, db + 200.0), name + text);
            }
            failures += rig.net.stats().failures;
        }
        const std::string id = b.id;
        between (id + ": unsteady notes of " + std::to_string (worst.count), unsteady, 0, 0);
        between (id + ": change from one period to the next, dB (" + worst.at + ")", worst.error - 200.0, -200, limitDb);
        between (id + ": steps without a solution in a million", 1.0e6 * (double) failures / (double) steps, 0, 30);
        std::fflush (stdout);
    }
}
} // namespace amptest
