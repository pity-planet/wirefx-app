// What holds for every block of the family: the catalogue, the same sound at every sample
// rate, one channel or two, after a reset and in any block size, and solvers that always
// find their answer however the knobs are thrown about.
#include "DynamicsTestTools.h"
#include "../Source/dsp/effects/dynamics/BusVca.h"
#include "../Source/dsp/effects/dynamics/FetLimiter.h"
#include "../Source/dsp/effects/dynamics/JfetPedal.h"
#include "../Source/dsp/effects/dynamics/OpticalLeveler.h"
#include "../Source/dsp/effects/dynamics/OtaPedal.h"
#include "../Source/dsp/effects/dynamics/PhotoPedal.h"
#include "../Source/dsp/effects/dynamics/SwellPedal.h"
#include "../Source/dsp/effects/dynamics/VcaPedal.h"

#include <algorithm>
#include <set>

using namespace dyntest;

namespace
{
struct Entry { const char* id; Method method; int params; };
constexpr Entry kBlocks[] {
    { "capstan", Method::behavioural, 6 },
    { "bare-lamp", Method::circuit, 4 },
    { "stop-line", Method::behavioural, 9 }, { "three-falls", Method::behavioural, 6 }, { "still-engine", Method::behavioural, 4 },
    { "deep-river", Method::behavioural, 7 }, { "four-rungs", Method::behavioural, 6 }, { "parted-strings", Method::circuit, 6 }, { "broad-crossing", Method::behavioural, 6 },
    { "buffered-sustain", Method::circuit, 5 }, { "trimmed-squash", Method::circuit, 6 }, { "photo-tilt", Method::circuit, 4 }, { "valve-lights", Method::behavioural, 6 }, { "fet-parallel", Method::behavioural, 8 },
    { "low-control", Method::behavioural, 9 }, { "split-grain", Method::behavioural, 12 }, { "bow-in", Method::behavioural, 7 },
    { "ota-squash", Method::circuit, 5 },          { "shunt-jfet", Method::circuit, 5 },            { "vca-sustain", Method::circuit, 5 },
    { "photo-sustain", Method::circuit, 5 },       { "fet-limiter", Method::circuit, 7 },           { "fet-limiter-stereo", Method::circuit, 8 },
    { "optical-leveler", Method::circuit, 6 },     { "bus-vca", Method::circuit, 7 },               { "slow-bow", Method::circuit, 5 },
    { "rms-vca", Method::behavioural, 7 },         { "peak-dual-release", Method::behavioural, 8 }, { "ota-blend", Method::behavioural, 6 },
    { "opto-bass", Method::behavioural, 6 },       { "vari-mu", Method::behavioural, 7 },           { "clean-comp", Method::behavioural, 9 },
    { "three-band", Method::behavioural, 25 },     { "multi-limiter", Method::behavioural, 6 },     { "pedal-voices", Method::behavioural, 7 },
    { "register-sustain", Method::behavioural, 6 }, { "register-bass", Method::behavioural, 6 },    { "lookahead-limiter", Method::behavioural, 7 },
    { "mastering", Method::behavioural, 6 },       { "soft-gate", Method::behavioural, 3 },         { "hard-gate", Method::behavioural, 9 },
    { "tight-gate", Method::behavioural, 3 },      { "two-step-expander", Method::behavioural, 2 }, { "decay-keeper", Method::behavioural, 3 },
    { "rack-shutter", Method::behavioural, 4 },    { "slow-bow-bass", Method::behavioural, 4 },     { "auto-swell", Method::behavioural, 4 },
    { "feedback-note", Method::behavioural, 9 },   { "feedback-harmonics", Method::behavioural, 12 }, { "fixed-slope", Method::behavioural, 2 },
    { "rising-slope", Method::behavioural, 2 },    { "boost-comp", Method::behavioural, 5 } };

void catalogue()
{
    section ("Catalogue");
    const auto& all = registry().all();
    close ("blocks registered", (double) all.size(), (double) std::size (kBlocks), 0);
    std::set<std::string> names; bool ok = true;
    for (const auto& e : kBlocks)
    {
        const auto* d = registry().find (std::string ("dynamics.") + e.id);
        const bool good = d != nullptr && d->info.method == e.method && (int) d->info.params.size() == e.params && d->info.category == "Dynamics" && ! d->info.note.empty() && names.insert (d->info.name).second
                       && (e.method != Method::circuit || ! d->info.reference.empty());
        if (! good) std::printf ("      %s is missing or not as described\n", e.id);
        if (good) for (const auto& p : d->info.params) if (p.unit == mr::Unit::milliseconds && ! p.tempoSync) { std::printf ("      %s: %s does not follow the tempo\n", e.id, p.id.c_str()); ok = false; }
        ok = ok && good;
    }
    yes ("ids, methods, parameter counts, notes, distinct names, tempo on every time", ok);
}

// A note that is struck, held, and dies, with a quieter one after it.
Samples phrase (double fs, double hz)
{
    Samples x ((size_t) (0.9 * fs));
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / fs, a = t < 0.5 ? 0.35 * std::exp (-3 * t) : 0.12 * std::exp (-3 * (t - 0.5));
        x[i] = (float) (a * (std::sin (2 * kPi * hz * t) + 0.4 * std::sin (4 * kPi * hz * t)));
    }
    return x;
}
double energy (const Samples& x, double fs, double from, double to) { double s = 0; const auto a = (size_t) (from * fs), b = std::min ((size_t) (to * fs), x.size()); for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return db (std::sqrt (s / (double) (b - a))); }

void everyBlock()
{
    section ("Every block: sample rates, sides, reset, block size");
    double worstRate = 0, worstSide = 0, worstReset = 0, worstSize = 0, worstSwap = 0; std::string rateAt, sideAt, resetAt, sizeAt, swapAt;
    const auto worse = [] (double v, double& worst, std::string& where, const char* id) { if (! (v <= worst)) { worst = v; where = id; } };
    for (const auto& e : kBlocks)
    {
        const std::string id = std::string ("dynamics.") + e.id;
        double at48[4] {};
        for (double fs : { 48000.0, 44100.0, 96000.0, 192000.0 })
        {
            Rig r (id, fs);
            const auto o = r.run (phrase (fs, 220), 256);
            for (int k = 0; k < 4; ++k) { const double v = energy (o.l, fs, 0.2 * k + 0.05, 0.2 * k + 0.2); if (fs == 48000.0) at48[k] = v; else worse (std::abs (v - at48[k]), worstRate, rateAt, e.id); }
        }
        Rig r (id);
        const Samples x = phrase (kFs, 220), y = phrase (kFs, 311);
        const auto far = [] (const Samples& a, const Samples& b) { double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); return db (d); };
        const auto one = r.run (x, 64);
        worse (300 + far (one.l, one.r), worstSide, sideAt, e.id);                                // the same input gives the same output on both sides
        r.fx->reset(); const auto again = r.run (x, 64); worse (300 + far (one.l, again.l), worstReset, resetAt, e.id);
        r.fx->reset(); const auto small = r.run (x, 7); worse (300 + far (one.l, small.l), worstSize, sizeAt, e.id);
        // Left and right exchanged: the block has no favourite side.
        r.fx->reset(); const auto a = r.run (x, y); r.fx->reset(); const auto b = r.run (y, x); worse (300 + std::max (far (a.l, b.r), far (a.r, b.l)), worstSwap, swapAt, e.id);
    }
    within ("largest change of level against 48 kHz at 44.1, 96 and 192 kHz, dB (" + rateAt + ")", worstRate, 0, 1.0);
    within ("difference between equal sides, dBFS (" + sideAt + ")", worstSide - 300, -300, -120);
    within ("after a reset against the first run, dBFS (" + resetAt + ")", worstReset - 300, -300, -120);
    within ("blocks of 7 against blocks of 64, dBFS (" + sizeAt + ")", worstSize - 300, -300, -100);
    within ("sides exchanged, dBFS (" + swapAt + ")", worstSwap - 300, -300, -90);
}

// Two sides that differ and fall silent together between the notes. Silence is equal on both
// sides, but what the sides remember is not.
void silentGaps()
{
    section ("Every block: two sides with silence between the notes");
    const auto notes = [] (double hz, double a)
    {
        Samples x = silence (1.2);
        for (double start : { 0.0, 0.45, 0.9 }) for (size_t i = 0; i < at (0.25); ++i)
        {
            const double t = (double) i / kFs;
            x[at (start) + i] = (float) (a * std::min (1.0, (0.25 - t) / 0.002) * std::exp (-3 * t) * (std::sin (2 * kPi * hz * t) + 0.4 * std::sin (4 * kPi * hz * t)));
        }
        return x;
    };
    const auto far = [] (const Samples& a, const Samples& b) { double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); return db (d); };
    const Samples loud = notes (220, 0.6), soft = notes (330, 0.05);
    double worstSize = -300, worstSide = -300; std::string sizeAt, sideAt;
    for (const auto& e : kBlocks)
    {
        const std::string id = std::string ("dynamics.") + e.id;
        // Blocks that treat the sides apart, some of them only with their link open.
        const std::set<std::string> apart { "ota-squash", "shunt-jfet", "vca-sustain", "photo-sustain", "fet-limiter", "optical-leveler", "slow-bow", "ota-blend", "boost-comp", "fet-limiter-stereo", "rms-vca", "peak-dual-release", "vari-mu", "lookahead-limiter", "stop-line" };
        const bool alone = apart.count (e.id) > 0;
        const auto run = [&] (const Samples& l, const Samples& r, int step)
        {
            Rig u (id);
            if (alone) for (const auto& p : u.info.params) if (p.id == "link") u.set ("link", std::string (e.id) == "vari-mu" ? 1 : 0);
            return u.run (l, r, nullptr, step);
        };
        const auto a = run (loud, soft, 64);
        for (int step : { 1, 2048 }) { const auto b = run (loud, soft, step); const double d = std::max (far (a.l, b.l), far (a.r, b.r)); if (d > worstSize) { worstSize = d; sizeAt = e.id; } }
        if (alone) { const double d = std::max (far (a.l, run (loud, loud, 64).l), far (a.r, run (soft, soft, 64).l)); if (d > worstSide) { worstSide = d; sideAt = e.id; } }
    }
    within ("blocks of 1 and 2048 against 64, dBFS (" + sizeAt + ")", worstSize, -300, -100);
    within ("each side against the same signal alone, dBFS (" + sideAt + ")", worstSide, -300, -100);
}

// Every control thrown to its ends, every switch to all its places, under a held 220 Hz tone.
// What lies above 6 kHz in the next 60 ms and was not there before is a click.
void clicks()
{
    section ("Every block: controls thrown while a tone is held");
    const auto top = [] (const Samples& x) { dsp::Biquad a, b; a.highpass (kFs, 6000, 0.541); b.highpass (kFs, 6000, 1.307); Samples y (x.size()); for (size_t i = 0; i < x.size(); ++i) y[i] = (float) b.process (a.process (x[i])); return y; };
    double worst = -300; std::string where;
    for (const auto& e : kBlocks) for (const auto& p : registry().find (std::string ("dynamics.") + e.id)->info.params)
    {
        std::vector<double> values { p.min, p.max };
        if (p.unit == mr::Unit::choice) for (int v = 1; v < (int) p.max; ++v) values.push_back (v);
        for (double v : values)
        {
            Rig r (std::string ("dynamics.") + e.id);
            const Samples x = sine (220, 0.2, 0.7);
            const auto a = r.run (Samples (x.begin(), x.begin() + 24000)); r.turn (p.id, v); const auto b = r.run (Samples (x.begin() + 24000, x.end()));
            Samples all = a.l; all.insert (all.end(), b.l.begin(), b.l.end());
            const Samples h = top (all);
            const double jump = db (peak (h, 0.499, 0.56)), before = std::max (db (peak (h, 0.4, 0.49)), db (peak (h, 0.62, 0.7)));
            if (jump > before + 6 && jump > worst) { worst = jump; where = std::string (e.id) + ", " + p.name; }
        }
    }
    within ("loudest click, dBFS (" + where + ")", worst, -300, -44);
}

// Mono, then two different sides, then mono again, while the controls move.
void changes()
{
    section ("Every block: from one channel to two and back, with moving controls");
    int bad = 0; double loudest = 0; std::string where;
    for (const auto& e : kBlocks)
    {
        Rig r (std::string ("dynamics.") + e.id);
        dsp::Noise n (1234), pick (99);
        for (int k = 0; k < 700; ++k)
        {
            Samples l (97), q (97);
            for (size_t i = 0; i < l.size(); ++i) { l[i] = (float) (0.8 * n.next()); q[i] = (k / 50) % 2 ? (float) (0.8 * n.next()) : l[i]; }
            const int p = std::min ((int) r.info.params.size() - 1, (int) (0.5 * (pick.next() + 1) * (double) r.info.params.size()));
            const auto& s = r.info.params[(size_t) p]; const double u = 0.5 * (pick.next() + 1);
            r.fx->setParameter (p, (float) (s.min + (s.unit == mr::Unit::choice || s.unit == mr::Unit::onOff ? std::round (u * (s.max - s.min)) : u * (s.max - s.min))));
            const auto o = r.run (l, q);
            for (const auto* side : { &o.l, &o.r }) for (float v : *side) { if (! std::isfinite (v)) ++bad; if (std::abs (v) > loudest) { loudest = std::abs (v); where = e.id; } }
            if (! std::isfinite (o.shown.back())) ++bad;
        }
    }
    close ("samples or display values that are not finite", bad, 0, 0);
    within ("loudest output, dBFS (" + where + ")", db (loudest), 0, 60);
}

template <typename Model, typename Turn>
void stress (const char* name, double rate, double volts, Turn&& turn)
{
    Model m; m.prepare (rate); m.reset();
    dsp::Noise n (4242), k (7); bool finite = true; double hold = 0;
    for (int i = 0; i < (int) (1.5 * rate); ++i)
    {
        if (i % 400 == 0) turn (m, [&k] { return 0.5 * (k.next() + 1); });
        if (i % 37 == 0) hold = volts * (n.next() > 0 ? 1.0 : -1.0);
        // White noise, a random square wave, or a loud sine, a third of the time each.
        const double x = (i / 9000) % 3 == 0 ? volts * n.next() : ((i / 9000) % 3 == 1 ? hold : volts * std::sin (2 * kPi * 330 * i / rate));
        finite = finite && std::isfinite (m.tick (x));
    }
    close (std::string (name) + ": samples without a solution", (double) m.failures(), 0, 0);
    yes (std::string (name) + ": every output is finite", finite);
}

void solvers()
{
    section ("Solvers under stress: twice full scale, controls thrown about");
    const double volts = 2 * kFullScaleVolts;
    stress<dynamics::OtaModel> ("OTA pedal", 192000, volts, [] (auto& m, auto u) { m.setSustain (u()); m.setLevel (u()); m.setAttack (4700 * u()); });
    stress<dynamics::JfetModel> ("FET pedal", 192000, volts, [] (auto& m, auto u) { m.setBias (1.1 + 0.9 * u()); m.setLevel (u()); m.setAttackOhms (300 + 14700 * u()); });
    stress<dynamics::VcaModel> ("VCA pedal", 96000, volts, [] (auto& m, auto u) { m.setSustain (u()); m.setTone (u()); m.setRecharge (u()); m.setLevel (u()); });
    stress<dynamics::PhotoModel> ("photocell pedal", 96000, volts, [] (auto& m, auto u) { m.setSustain (u()); m.setLevel (u()); m.setTreble (u() > 0.5); m.setAttack (u()); });
    stress<dynamics::OpticalModel> ("leveler", 96000, volts, [] (auto& m, auto u) { m.setReduction (u()); m.setGain (u()); m.setLimit (u() > 0.5); m.setEmphasis (u()); });
    stress<dynamics::SwellModel> ("swell pedal", 96000, volts, [] (auto& m, auto u) { m.setSens (u()); m.setRise (u()); m.setRange (1 + 19 * u()); });
    for (int unit = 0; unit < 2; ++unit)
    {
        const auto c = unit == 0 ? dynamics::monoFetUnit() : dynamics::stereoFetUnit();
        dynamics::FetLoop<2> l; l.prepare (192000);
        for (auto& s : l.side) { s.junction = c.junction; s.source = c.series; s.cut.set (192000, 100); s.stage.fet = dynamics::Jfet::of (c.idss, c.pinch); s.stage.load = c.load; s.stage.gateShare = c.gateShare; s.stage.tap = c.tap; s.stage.gain = c.gain; s.stage.forward = c.forward; s.stage.high = c.high; s.stage.low = c.low; }
        auto& q = l.control; q.memory = c.memory; q.gateFeed = c.gateFeed; q.gateBlock = c.gateBlock; q.gateBleed = c.gateBleed; q.couple = c.couple; q.feed = c.feed; q.kickC = c.kick; q.limit = c.controlLimit; q.balance = c.controlBalance;
        q.gateLift = -l.side[0].stage.restFor (c.idleDb, c.series);
        dsp::Noise n (31), k (8); bool finite = true;
        const auto u = [&k] { return 0.5 * (k.next() + 1); };
        l.reset();
        for (int i = 0; i < 288000; ++i)
        {
            if (i % 400 == 0)
            {
                const int ratio = std::min (4, (int) (5 * u()));
                if (unit == 0) { q.gain = c.controlGain * dynamics::monoTap (ratio); q.offset = (q.gateLift - 10) * dynamics::monoLadder (ratio); const double a = 25e3 * u() + 1; q.attackA = a * 470 / (a + 470); q.attackB = 25001 - a; q.release = dynamics::monoRelease (u()); }
                else { q.gain = dynamics::stereoGain (std::min (3, ratio)); q.offset = 0.32 - dynamics::stereoOffset (std::min (3, ratio)); q.attackB = 68 + 25e3 * u(); q.release = dynamics::stereoRelease (u()); }
            }
            l.side[0].e = volts * n.next(); l.side[1].e = volts * ((i / 50) % 2 ? 1 : -1) * u();
            l.tick (2);
            finite = finite && std::isfinite (l.side[0].out) && std::isfinite (l.side[1].out) && std::isfinite (l.memoryVolts());
        }
        close (std::string (unit == 0 ? "mono" : "stereo") + " FET limiter: samples without a solution", (double) l.failures(), 0, 0);
        yes ("every output is finite", finite);
    }
    dynamics::BusSideChain b; b.prepare (96000); dsp::Noise n (2), k (3); bool finite = true;
    for (int i = 0; i < 200000; ++i) { if (i % 500 == 0) { b.setRatio ((int) (2 * (k.next() + 1))); b.setAttack ((int) (3 * (k.next() + 1))); b.setRelease ((int) (2.5 * (k.next() + 1))); } finite = finite && std::isfinite (b.tick (13 * std::abs (n.next()))); }
    close ("bus side chain: samples without a solution", (double) b.failures(), 0, 0); yes ("every output is finite", finite);
}

void speed()
{
    section ("Processor time at 48 kHz, one core, mono: fastest of three runs");
    double circuit = 0, plain = 0; std::string ca, pa;
    for (const auto& e : kBlocks)
    {
        Rig r (std::string ("dynamics.") + e.id); double best = 1e9; const Samples x = phrase (kFs, 220);
        for (int i = 0; i < 3; ++i) { r.fx->reset(); best = std::min (best, cpuPercent (r.run (x))); }
        std::printf ("      %-20s %5.2f %%\n", e.id, best);
        auto& w = e.method == Method::circuit ? circuit : plain; if (best > w) { w = best; (e.method == Method::circuit ? ca : pa) = e.id; }
    }
    // The aims are 6 and 2 %. Twice that is allowed here, for a machine that has other work.
    within ("slowest circuit block, % (" + ca + ")", circuit, 0, 12);
    within ("slowest other block, % (" + pa + ")", plain, 0, 4);
}
} // namespace

int main()
{
    catalogue();
    everyBlock();
    silentGaps();
    clicks();
    changes();
    solvers();
    speed();
    return finish();
}
