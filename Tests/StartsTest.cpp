// The start values of single effects: every one is played alone through the engine and held against the same rig without it.
//
//   StartsTest                       checks, prints failures only
//   StartsTest --check <which>       the same for some of them: a part of an id, or a file with starts
//   StartsTest --table [which]       what was measured, as csv
//   StartsTest --fit <Starts.cpp>    writes the levels that fit into that file; run it again after an effect has changed
//   ... --threads <n>                in front of or behind any of these: no more than n at once
//
// Amplifiers are played into the cabinet the app adds with them. Nobody has listened to any of this.
#define MR_RIGS_FILE "../Source/plugin/Kinds.h"      // no rigs: only the instruments and the loudness of that test are used here
#define MR_RIGS_FUNCTION(registry, all) (void) registry
#define main starterRigsMain
#include "StarterRigsTest.cpp"
#undef main
#include "../Source/plugin/Kinds.cpp"
#include "../Source/plugin/Starts.cpp"
#include "../Source/plugin/StartsMotion.cpp"
#include "../Source/plugin/StartsTone.cpp"
#include "../Source/plugin/StartsIconE.cpp"
#include "../Source/plugin/StartsIconF.cpp"
#include "../Source/plugin/StartsWanted_00a-whole-strymon-mended.cpp"
#include "../Source/plugin/SynthStarts.cpp"
#include "../Source/plugin/StartsIconA.cpp"
#include "../Source/plugin/StartsWanted_00c-whole-amps-a.cpp"
#include "../Source/plugin/StartsWanted_00c-whole-amps-b.cpp"
#include "../Source/plugin/StartsWanted_00c-whole-amps-c.cpp"
#include "../Source/plugin/StartsWanted_marshall-a.cpp"
#include "../Source/plugin/StartsWanted_marshall-b.cpp"
#include "../Source/plugin/StartsWanted_marshall-c.cpp"
#include "../Source/plugin/StartsWanted_f03-amps.cpp"
#include "../Source/plugin/StartsWanted_r01-amps.cpp"
#include "../Source/plugin/StartsWanted_preamps-02-a.cpp"
#include "../Source/plugin/StartsDrives.cpp"
#include "../Source/plugin/StartsIconC.cpp"
#include "../Source/plugin/StartsIconD.cpp"
#include "../Source/plugin/StartsAmp.cpp"
#include "../Source/plugin/StartsSpace.cpp"
#include "../Source/plugin/ReverseStarts.cpp"
#include "../Source/plugin/StartsWanted_b01-wampler-a.cpp"
#include "../Source/plugin/StartsWanted_b01-wampler-c.cpp"
#include "../Source/plugin/StartsWanted_f06-gain.cpp"
#include "../Source/plugin/StartsWanted_b01-wampler-b.cpp"
#include "../Source/plugin/StartsWanted_b02-keeley-a.cpp"
#include "../Source/plugin/StartsWanted_f04-room.cpp"
#include "../Source/plugin/StartsWanted_f05-octave-filter.cpp"
#include "../Source/plugin/StartsWanted_f07-chasebliss.cpp"
#include "../Source/plugin/StartsWanted_f08-vibe.cpp"
#include "../Source/plugin/StartsWanted_f09-walrus.cpp"
#include "../Source/plugin/StartsWanted_r03-pedals.cpp"
#include "../Source/plugin/StartsWanted_comp-01-a.cpp"
#include "../Source/plugin/StartsWanted_comp-01-b.cpp"
#include "../Source/plugin/StartsWanted_r02-comps.cpp"
#include "../Source/plugin/StartsWanted_f02-strymon.cpp"
#include "../Source/plugin/StartsWanted_00b-whole-pedals.cpp"
#include "../Source/plugin/StartsWanted_f01-boss.cpp"

#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <regex>

namespace
{
using Pair = std::array<std::vector<float>, 2>;
constexpr double kNear = 0.5, kApart = 0.75;     // dB: from the loudness that is meant, and between two starts of one effect, over all that sounds
constexpr double kSofter = 18.0;                  // dB, the second time: a drive tells itself apart there, a hard hit fills it anyway
constexpr double kShort = 4.6;                    // seconds, of a take without its long pause
constexpr int kBands = 14;
constexpr double kMonoLoss = 5.0, kClick = -36.0, kThump = 4.0;         // dB, dBFS, dB: see changes()
// Effects that jump when a scene moves them from one start to another, measured in December 2026: a switch, a time or two levels inside
// the effect that do not travel together; and two that begin with a step when they are switched on under a held note. A fault of the
// effect, not of its starts. None may get worse than this and no other may join.
// There were 63 of them. A scene that moves an amplifier, a cabinet, a drive, a fuzz or a filter far is played by a second effect now
// (Node::exchange in EngineNode.h), so that the new gain is never heard with the old level; the echoes and rooms were repaired themselves.
struct Jump { const char* effectId; double click, thump, on = kClick; };
constexpr Jump kJumps[] {
    { "delay.hotreel", -33, 4.5 }, { "delay.phase", -33, kThump }, { "delay.echo-house", -31, kThump }, { "reverb.repeat-haze", kClick, 5 }, { "grain.swarm", -33, kThump }, { "pitch.trio", -29, kThump },
    { "pitch.pulse-strings", kClick, kThump, -24 }, { "pitch.court-strings", kClick, kThump, -32 } };

RigState rigWith (const Registry& registry, const std::string& effect, const std::vector<float>& values, float levelDb, const char* instrument)
{
    rigs::Make m (registry, "", "", "", 120.0, {}); if (std::string (instrument) == "voice") m.voice (0); else m.instrument(); RigState rig = m.done().rig;
    if (effect.empty()) return rig;
    const auto put = [&] (const std::string& id, std::vector<float> v, float db, int column)
    {
        BlockState b; b.id = column + 1; b.effectId = id; b.cell = { 0, column }; b.values = std::move (v); b.levelDb = db; b.trails = trailsByDefault (id); if (const auto* d = registry.find (id)) b.inputDb = d->info.inputDb;
        if (const auto* def = registry.find (id)) for (size_t i = b.values.size(); i < def->info.params.size(); ++i) b.values.push_back (def->info.params[i].def);
        rig.blocks.push_back (b);
    };
    put (effect, values, levelDb, 0); if (const auto cab = cabinetFor (effect); ! cab.empty()) put (cab, {}, 0.0f, 1);
    return rig;
}
using Turn = std::function<void (Engine&, double from, double to)>;      // before every block, with its time in seconds
Pair render (const Registry& registry, const RigState& rig, const std::vector<float>& x, const Turn& turn = {})
{
    Engine engine (registry); GlobalSettings g; g.limiter = false; engine.setGlobals (g); engine.prepare (kRate, kBlock); engine.load (rig);
    const size_t before = (size_t) (0.4 * kRate) / kBlock * kBlock, total = before + x.size() / kBlock * kBlock; Pair out; for (auto& o : out) o.assign (total, 0.0f);
    std::vector<float> none (kBlock, 0.0f), in (kBlock), send (kBlock);
    for (size_t at = 0; at < total; at += kBlock)
    {
        for (size_t i = 0; i < (size_t) kBlock; ++i) in[i] = at >= before ? x[at - before + i] : 0.0f;
        if (turn && at >= before) turn (engine, (double) (at - before) / kRate, (double) (at - before + (size_t) kBlock) / kRate);
        const float* ins[] { in.data(), in.data(), in.data(), none.data(), none.data(), none.data() }; float* outs[] { &out[0][at], &out[1][at], send.data(), send.data() };
        AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock; engine.process (io); if (at % (kBlock * 40) == 0) engine.collectGarbage();
    }
    for (auto& o : out) o.erase (o.begin(), o.begin() + (std::ptrdiff_t) before);
    return out;
}
double rmsDb (const Pair& s, double from, double to) { double sum = 0; size_t n = 0; for (const auto& c : s) for (size_t i = (size_t) (from * kRate); i < std::min (c.size(), (size_t) (to * kRate)); ++i, ++n) sum += (double) c[i] * c[i]; return 10.0 * std::log10 (sum / (double) std::max<size_t> (1, n) + 1e-14); }

// How it sounds, coarsely: the level of 14 bands from 60 Hz to 12 kHz in steps of 50 ms.
struct Picture { std::vector<std::array<float, kBands>> db; std::array<double, kBands> whole {}; };
Picture picture (const Pair& s)
{
    Picture p; const size_t step = (size_t) (0.05 * kRate), frames = s[0].size() / step; std::vector<std::array<double, kBands>> power (frames); for (auto& f : power) f.fill (0.0);
    for (int b = 0; b < kBands; ++b)
    {
        const double hz = 60.0 * std::pow (200.0, (double) b / (kBands - 1)), w = 2.0 * dsp::kPi * hz / kRate, alpha = std::sin (w) / (2.0 * 2.2), a0 = 1.0 + alpha, b0 = alpha / a0, a1 = -2.0 * std::cos (w) / a0, a2 = (1.0 - alpha) / a0;
        for (const auto& c : s) { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; for (size_t i = 0; i < frames * step; ++i) { const double x = c[i], y = b0 * (x - x2) - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; power[i / step][(size_t) b] += y * y; } }
    }
    double all = 1e-20; for (const auto& f : power) { for (const double v : f) all += v; }
    const double mean = all / kBands / (kStopped / 0.05);
    for (const auto& f : power) { std::array<float, kBands> d {}; for (size_t b = 0; b < kBands; ++b) { p.whole[b] += f[b]; d[b] = (float) (10.0 * std::log10 (std::max (f[b] / mean, 1e-5))); } p.db.push_back (d); }      // 50 dB deep
    return p;
}
double apart (const Picture& a, const Picture& b) { double sum = 0; size_t n = 0; for (size_t i = 0; i < std::min (a.db.size(), b.db.size()); ++i) for (size_t k = 0; k < kBands; ++k) if (a.db[i][k] > -40.0f || b.db[i][k] > -40.0f) { sum += std::abs (a.db[i][k] - b.db[i][k]); ++n; } return n > 0 ? sum / (double) n : 0.0; }
double share (const Picture& p, int from, int to) { double part = 0, all = 1e-20; for (int b = 0; b < kBands; ++b) { all += p.whole[(size_t) b]; if (b >= from && b < to) part += p.whole[(size_t) b]; } return 10.0 * std::log10 (part / all + 1e-9); }

// The singer of the rigs has no consonants and sings in tune. Here every note begins with an S, a breath fills the gaps, and all of it is 35 cents sharp.
std::vector<float> singer()
{
    const auto in = voice(); std::vector<float> x (in.size(), 0.0f); dsp::Noise noise (21); double low = 0.0, lower = 0.0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double at = (double) i * std::pow (2.0, 0.35 / 12.0), t = (double) i / kRate, beat = t - std::floor (t); const size_t k = (size_t) at; if (k + 1 < in.size()) x[i] = (float) (in[k] + (at - (double) k) * (in[k + 1] - in[k]));
        const double n = noise.next(); low += 0.55 * (n - low); lower += 0.55 * (low - lower); const double s = n - lower;      // the upper half of the noise
        if (t < kStopped) x[i] += (float) (s * (beat < 0.09 ? 0.09 * std::sin (dsp::kPi * beat / 0.09) : beat > 0.93 ? 0.006 : 0.0));
    }
    return x;
}
struct Dry { Picture picture; std::vector<float> x, soft, noisy, tone; double loud = 0, crest = 0, low = 0, high = 0, rest = 0, held = 0; };
struct Other { std::vector<float> values; float levelDb = 0.0f; };       // what the second scene has: another start of the effect, or how it comes
struct Heard
{
    double mono = 0, monoLow = 0;                                         // both sides into one speaker: what is lost of all, and of the lows
    double offClick = -99, offPeak = 0, sceneClick = -99, scenePeak = 0; bool back = true;       // see changes()
    double off = 99, alone = 99, peak = 0, crest = 0, low = 0, high = 0, hole = 0, width = 0, tail = -99, end = -99, idle = -99, rest = 0, held = 0, touch = 0; bool finite = true; Picture picture, soft; std::string why;
};
double apart (const Heard& a, const Heard& b) { return 0.5 * (apart (a.picture, b.picture) + apart (a.soft, b.soft)); }       // played loud and played softly
double crestOf (const Pair& s) { float top = 0; for (const auto& c : s) for (const float v : c) top = std::max (top, std::abs (v)); return 20.0 * std::log10 (top + 1e-9) - rmsDb (s, 0.0, kStopped); }
// Movement of pitch, and what happens in consonants only: the coarse picture is blind to it, so the settings alone have to be far apart there.
bool moves (const std::string& id) { const auto k = kindOf (id).name; for (const char* n : { "Clean-Up", "Chorus", "Vibrato", "Uni-Vibe", "Rotary Speaker", "Tuning", "Harmony" }) if (k == n) return true; return false; }
// What rings on by its nature is heard with the whole pause behind it. A held note stays as long as its switch is on, a drone and the dust of a record are there without playing.
bool lasts (const std::string& id) { if (trailsByDefault (id) || id.starts_with ("grain.") || id.starts_with ("texture.") || id == "modulation.swarm-taps") return true; const auto k = kindOf (id).name; for (const char* n : { "Synth", "Harmony", "Pitch Shifter", "Freeze", "Feedback" }) if (k == n) return true; return false; }
bool isHeld (const std::string& id) { for (const char* n : { "pitch.hold", "pitch.lifted-dampers", "dynamics.feedback-note", "pitch.triad-drone", "pitch.quad-drone" }) if (id == n) return true; return false; }
double silence (const std::string& id) { return id == "pitch.triad-drone" || id == "pitch.quad-drone" ? 0.0 : id.starts_with ("texture.") ? -45.0 : -60.0; }
bool isGate (const std::string& id) { return id == "vocal.breath-gate" || kindOf (id).name == "Noise Gate"; }

// A held tone, and while it sounds the block is switched off and on, then another scene comes and the first one again. A click is what is
// there only then: the largest second difference beyond that of the three sounds alone, each with the beginning of the note, in dBFS (a hard
// cut of a tone at half scale has up to -6, what cannot be heard any more lies under -48). Peak: how far the loudest sample is above theirs.
constexpr double kHeld = 2.1, kSwitch[] { 0.7, 0.95, 1.2, 1.6 };
std::vector<float> heldTone (const std::string& who)
{
    const double hz = who == "bass" ? 82.41 : who == "voice" ? 220.0 : 196.0; std::vector<float> x ((size_t) (kHeld * kRate));
    for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kRate, w = 2.0 * dsp::kPi * hz * t; x[i] = (float) (0.15 * std::min (1.0, t / 0.01) * (std::sin (w) + 0.5 * std::sin (2.0 * w + 0.7) + 0.25 * std::sin (3.0 * w + 1.9) + 0.12 * std::sin (4.0 * w + 0.4))); }
    return x;
}
struct Edge { double bend = 0, peak = 0; };
Edge edge (const Pair& s, double from, double to)
{
    Edge e; for (const auto& c : s) for (size_t i = std::max<size_t> (2, (size_t) (from * kRate)); i < std::min (c.size(), (size_t) (to * kRate)); ++i) { e.bend = std::max (e.bend, std::abs ((double) c[i] - 2.0 * c[i - 1] + c[i - 2])); e.peak = std::max (e.peak, (double) std::abs (c[i])); }
    return e;
}
void changes (Heard& h, const Registry& registry, const RigState& on, const Other& other, const Dry& dry)
{
    auto off = on, second = on; off.blocks[0].enabled = false; second.blocks[0].values = other.values; second.blocks[0].levelDb = other.levelDb;
    auto both = on; const auto scene = [&] (size_t k, const RigState& r, const char* name) { auto& s = both.scenes[k]; s.name = name; for (const auto& b : r.blocks) s.entries.push_back ({ b.id, b.enabled, b.values, b.mix, b.levelDb }); }; scene (0, on, "A"); scene (1, second, "B");
    Edge most; for (const RigState* r : { &on, (const RigState*) &off, (const RigState*) &second }) { const auto e = edge (render (registry, *r, dry.tone), 0.0, kHeld); most.bend = std::max (most.bend, e.bend); most.peak = std::max (most.peak, e.peak); }
    const auto id = on.blocks[0].id; const auto played = render (registry, both, dry.tone, [&] (Engine& e, double from, double to)
    {
        const auto now = [&] (int k) { return kSwitch[k] >= from && kSwitch[k] < to; };
        if (now (0)) e.setEnabled (id, false); if (now (1)) e.setEnabled (id, true); if (now (2)) e.recallScene (1); if (now (3)) e.recallScene (0);
        if (to > kHeld - 0.1) { const auto& b = e.state().blocks[0]; h.back = b.enabled && b.values == on.blocks[0].values && b.levelDb == on.blocks[0].levelDb; }
    });
    const auto beyond = [&] (const Edge& e, double& click, double& peak) { click = std::max (-99.0, 20.0 * std::log10 (std::max (e.bend - most.bend, 1e-6))); peak = 20.0 * std::log10 ((e.peak + 1e-6) / (most.peak + 1e-6)); };
    beyond (edge (played, kSwitch[0], kSwitch[2]), h.offClick, h.offPeak); beyond (edge (played, kSwitch[2], kHeld), h.sceneClick, h.scenePeak);
}
Heard hear (const Registry& registry, const Start& s, const Dry& dry, const Other& other, bool table, bool levelOnly)
{
    Heard h; std::vector<float> values; if (! startValues (registry, s, values, h.why)) return h;
    const auto rig = rigWith (registry, s.effectId, values, s.levelDb, s.instrument); const bool rings = lasts (s.effectId);
    const auto out = render (registry, rig, rings ? dry.x : std::vector<float> (dry.x.begin(), dry.x.begin() + (std::ptrdiff_t) (kShort * kRate)));
    float top = 0; for (const auto& c : out) for (const float v : c) { h.finite = h.finite && std::isfinite (v); top = std::max (top, std::abs (v)); }
    if (! h.finite) return h;
    const Loudness l (out); h.off = l.gated() - dry.loud; h.alone = h.off; h.peak = 20.0 * std::log10 (top + 1e-9); h.crest = crestOf (out) - dry.crest; if (levelOnly) return h;
    changes (h, registry, rig, other, dry);
    if (table && rig.blocks.size() > 1) { auto bare = rig; bare.blocks.pop_back(); h.alone = Loudness (render (registry, bare, dry.x)).gated() - dry.loud; }
    double mid = 0, side = 0; for (size_t i = 0; i < out[0].size(); ++i) { const double a = out[0][i], b = out[1][i]; mid += (a + b) * (a + b); side += (a - b) * (a - b); } h.width = 100.0 * std::sqrt (side / (mid + side + 1e-12));
    h.tail = Loudness::db (l.mean (kStopped + 0.15, kStopped + 1.15)) - Loudness::db (l.mean (0.0, kStopped)); h.end = Loudness::db (l.mean (rings ? kLength - 0.5 : kShort - 0.3, kLength)) - Loudness::db (l.mean (0.0, kStopped));
    { auto one = out; for (size_t i = 0; i < one[0].size(); ++i) one[0][i] = one[1][i] = 0.5f * (out[0][i] + out[1][i]); h.mono = Loudness (one).gated() - l.gated(); const auto p = picture (one), both = picture (out); double a = 1e-20, b = 1e-20; for (size_t k = 0; k < 4; ++k) { a += p.whole[k]; b += both.whole[k]; } h.monoLow = 10.0 * std::log10 (a / b); }
    h.picture = picture (out); h.low = share (h.picture, 0, 3) - dry.low; h.high = share (h.picture, 9, kBands) - dry.high;
    for (int b = 0; b < 4; ++b) h.hole = std::min (h.hole, share (h.picture, b, b + 1) - share (dry.picture, b, b + 1));     // 60 to 200 Hz: a clean path that cancels leaves one
    const auto quiet = render (registry, rig, dry.soft); h.touch = h.off + dry.loud - Loudness (quiet).gated(); h.soft = picture (quiet);      // played softly: how much of it is left of the difference
    h.idle = rmsDb (render (registry, rig, std::vector<float> ((size_t) (1.2 * kRate), 0.0f)), 0.7, 1.2);
    if (isGate (s.effectId)) { const auto n = render (registry, rig, dry.noisy); h.rest = rmsDb (n, 6.0, 8.0) - dry.rest; h.held = rmsDb (n, 3.4, 3.9) - dry.held; }
    return h;
}
int wrong = 0;
void bad (const Start& s, const std::string& what, double got = 0) { ++wrong; std::printf ("FAIL  %s \"%s\": %s (%.2f)\n", s.effectId, s.name, what.c_str(), got); }

// What does not fit fails alone, and says why.
void rules (const Registry& registry)
{
    const auto expect = [] (bool ok, const char* what) { if (! ok) { ++wrong; std::printf ("FAIL  %s\n", what); } };
    const auto refused = [&] (const Start& s, const char* what) { std::vector<float> v { 7.0f }; std::string why; expect (! startValues (registry, s, v, why) && ! why.empty() && v == std::vector<float> { 7.0f }, what); };
    refused ({ "drive.nowhere", "", "", "guitar", {} }, "an unknown effect is refused");
    refused ({ "drive.moss", "", "", "guitar", { { "dirt", 3.0f } } }, "an unknown control is refused");
    refused ({ "drive.moss", "", "", "guitar", { { "drive", 11.0f } } }, "a value above the range is refused");
    refused ({ "drive.moss", "", "", "guitar", { { "drive", std::numeric_limits<float>::quiet_NaN() } } }, "not a number is refused");
    refused ({ "drive.moss", "", "", "guitar", { { "drive", 3.0f }, { "drive", 4.0f } } }, "a control named twice is refused");
    refused ({ "reverb.rack-eight", "", "", "guitar", { { "mode", 3.5f } } }, "a value between two choices is refused");
    refused ({ "reverb.rack-eight", "", "", "guitar", { { "mode", 8.0f } } }, "a choice that is not there is refused");
    // The two numbers that are easily mistaken: Reverse is 4 in one block and 1 in the other.
    const auto says = [&] (const char* effect, const char* param, size_t at, const char* word) { if (const auto* d = registry.find (effect)) for (const auto& p : d->info.params) if (p.id == param) return at < p.choices.size() && p.choices[at] == word; return false; };
    expect (says ("reverb.rack-eight", "mode", 4, "Reverse") && says ("reverb.velvet-blur", "mode", 1, "Reverse"), "Reverse stands where the starts expect it");
    // What a start does not name stands where it stood when the starts were set: at the value before the new defaults, as in the rigs
    // of the app. Echoes and rooms were set after them and stand at the new one. A new block opens with all that belongs to the effect today.
    const auto stood = [] (const std::string& id, const ParamSpec& p) { return id.starts_with ("delay.") || id.starts_with ("reverb.") || std::isnan (p.before) ? p.def : p.before; };
    for (const auto& s : starts())
    {
        const auto* def = registry.find (s.effectId); std::vector<float> v; std::string why; if (def == nullptr || ! startValues (registry, s, v, why)) continue;
        for (size_t i = 0; i < v.size(); ++i) { const auto n = std::find_if (s.values.begin(), s.values.end(), [&] (const auto& x) { return def->info.params[i].id == x.first; }); if (v[i] != (n == s.values.end() ? stood (s.effectId, def->info.params[i]) : n->second)) bad (s, "changes a control it does not name", (double) i); }
    }
    for (const char* id : { "drive.cedar", "fuzz.siren", "delay.reel", "delay.swarm", "reverb.velvet-blur", "amp.black-panel-85", "filter.eq-graphic10" })
    {
        Engine e (registry); e.prepare (kRate, kBlock); const auto b = e.addBlock (id, { 0, 0 }); const auto* def = registry.find (id); if (def == nullptr || b == 0 || e.state().blocks.empty()) { expect (false, "a new block opens"); continue; }
        const auto& block = e.state().blocks[0]; bool same = block.values.size() == def->info.params.size(); for (size_t i = 0; same && i < block.values.size(); ++i) same = block.values[i] == def->info.params[i].def;
        expect (same, "a new block opens with the effect's own defaults"); expect (block.levelDb == def->info.levelDb && block.inputDb == def->info.inputDb, "a new block opens with the effect's own level and input");
    }
    const auto* cedar = registry.find ("drive.cedar"); expect (cedar != nullptr && cedar->info.levelDb < -3.0f && cedar->info.inputDb == -6.0f, "a drive brings a level and an input of its own");
}
std::string lower (std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char) (c + 32); return s; }
void texts (const Registry& registry)
{
    std::map<std::string, int> firsts; std::set<std::string> seen; auto list = starts(); list.insert (list.end(), reverseStarts().begin(), reverseStarts().end());
    for (const auto& s : list)
    {
        firsts[s.effectId] += s.first; const std::string name = s.name, use = s.use, who = s.instrument;
        if (! seen.insert (std::string (s.effectId) + "|" + name).second) bad (s, "the name is there twice");
        if (name.empty() || name.size() > 28) bad (s, "name of 1 to 28 letters", (double) name.size());
        if (use.empty() || use.size() > 64) bad (s, "use of 1 to 64 letters", (double) use.size());
        for (const char c : name + use) if (c < 32 || c > 126) { bad (s, "letters outside plain English"); break; }
        if (who != "guitar" && who != "bass" && who != "voice" && who != "keys") bad (s, "unknown instrument");
        if (const auto cab = cabinetFor (s.effectId); ! cab.empty())
        {
            const auto at = use.rfind ("; "); std::istringstream words (at == std::string::npos ? "" : use.substr (at + 2)); std::string a, b; words >> a >> b; if (b.empty()) std::swap (a, b); auto size = b; if (size.size() == 4) size.erase (1, 1); else if (size.size() == 3) size[1] = '0';      // "Fender 2x12", "Fender 1x8" (108), or the size alone
            const auto* def = registry.find (cab); if (def == nullptr || size.size() != 3 || cab.find (size) == std::string::npos || (lower (def->info.reference).find (lower (a)) == std::string::npos && cab.find ("-" + a) == std::string::npos && cab.find ("." + a) == std::string::npos)) bad (s, "names another cabinet than " + cab);
        }
        const auto* own = registry.find (s.effectId); const float input = own != nullptr ? own->info.inputDb : 0.0f;      // a pedal is played softer and gets that back behind it: its level may lie lower by as much
        // The guitar that peaks at -12 dBFS is 12 dB softer than the one this limit was found with, and a sound that is driven hard does not get softer with it.
        if (s.levelDb > 12.0f || s.levelDb < -24.0f + input) bad (s, "a level that far from zero hides a wrong setting", s.levelDb);
    }
    for (const auto& [id, n] : firsts) { if (n != 1) { ++wrong; std::printf ("FAIL  %s has %d recommended starts\n", id.c_str(), n); } const auto l = startsFor (id); if (l.empty() || ! l[0]->first) { ++wrong; std::printf ("FAIL  %s: the recommended start comes first\n", id.c_str()); } }
}
} // namespace

int main (int argc, char** argv)
{
    std::vector<std::string> said; unsigned most = std::max (1u, std::thread::hardware_concurrency()); for (int i = 1; i < argc; ++i) if (std::string (argv[i]) == "--threads" && i + 1 < argc) most = (unsigned) std::max (1, std::atoi (argv[++i])); else said.push_back (argv[i]);
    const std::string mode = said.size() > 0 ? said[0] : "", what = said.size() > 1 ? said[1] : ""; Registry registry; registerAll (registry); std::vector<Start> all; for (const auto* list : { &starts(), &reverseStarts() }) for (const auto& s : *list) if (std::string (s.instrument) != "keys") all.push_back (s);      // those of the instruments are played in their own tests
    std::map<std::string, Dry> dry; dry["guitar"].x = guitar(); dry["bass"].x = bass(); dry["voice"].x = singer();
    for (auto& [name, d] : dry)
    {
        const auto out = render (registry, rigWith (registry, "", {}, 0.0f, name.c_str()), d.x); d.loud = Loudness (out).gated(); d.crest = crestOf (out); const auto p = d.picture = picture (out); d.low = share (p, 0, 3); d.high = share (p, 9, kBands);
        d.tone = heldTone (name); d.soft = d.x; for (auto& v : d.soft) v *= (float) dsp::dbToGain (-kSofter); d.soft.resize ((size_t) (kShort * kRate)); d.noisy = d.x; dsp::Noise noise (5); for (auto& v : d.noisy) v += (float) (0.0017 * noise.next()); const auto n = render (registry, rigWith (registry, "", {}, 0.0f, name.c_str()), d.noisy); d.rest = rmsDb (n, 6.0, 8.0); d.held = rmsDb (n, 3.4, 3.9);
    }
    for (const auto& [name, d] : dry) if (! (d.loud > -30.0)) { std::printf ("FAIL  the %s is not heard without an effect (%.1f)\n", name.c_str(), d.loud); return 1; }
    std::string written; if (what.ends_with (".cpp")) { std::ifstream in (what, std::ios::binary); written.assign (std::istreambuf_iterator<char> (in), {}); if (written.empty()) { std::printf ("FAIL  %s cannot be read\n", what.c_str()); return 1; } }
    const auto wanted = [&] (const Start& s) { return written.empty() ? std::string (s.effectId).find (what) != std::string::npos : written.find ("{ \"" + std::string (s.effectId) + "\", \"" + s.name + "\",") != std::string::npos; };
    const auto otherFor = [&] (size_t i)      // the next start of the same effect, or the effect as it comes
    {
        for (size_t k = 1; k < all.size(); ++k) { const auto& o = all[(i + k) % all.size()]; Other r { {}, o.levelDb }; std::string why; if (std::string (o.effectId) == all[i].effectId && startValues (registry, o, r.values, why)) return r; }
        Other r; if (const auto* d = registry.find (all[i].effectId)) { r.levelDb = d->info.levelDb; for (const auto& p : d->info.params) r.values.push_back (p.def); } return r;
    };
    std::vector<Heard> heard (all.size()); std::atomic<size_t> next { 0 }; std::vector<std::thread> crew;
    for (unsigned k = 0; k < most; ++k) crew.emplace_back ([&] { for (size_t i; (i = next++) < all.size();) if (wanted (all[i])) heard[i] = hear (registry, all[i], dry.at (all[i].instrument), otherFor (i), mode == "--table", mode == "--fit"); });
    for (auto& t : crew) t.join();

    if (mode == "--fit")
    {
        std::ifstream in (what, std::ios::binary); std::string line, text; int moved = 0; const std::regex level (R"(\}, (-?[0-9.]+)f?, (true|false))");
        while (std::getline (in, line))
        {
            for (size_t i = 0; i < all.size(); ++i) if (const auto& s = all[i]; line.find ("{ \"" + std::string (s.effectId) + "\", \"" + s.name + "\",") != std::string::npos && wanted (s) && heard[i].why.empty() && heard[i].finite)
            {
                const double was = std::round (10.0 * s.levelDb) / 10.0, now = std::round (10.0 * std::clamp (was + s.louderDb - heard[i].off, -30.0, 24.0)) / 10.0; if (std::abs (now - was) < 0.05) continue;
                char number[32]; std::snprintf (number, sizeof number, "}, %.1ff, $2", now + 0.0); line = std::regex_replace (line, level, number, std::regex_constants::format_first_only); ++moved;
            }
            text += line + "\n";
        }
        in.close(); std::ofstream (what, std::ios::binary) << text; std::printf ("%d of %d levels changed\n", moved, (int) all.size()); return 0;
    }
    if (mode == "--table")
    {
        std::printf ("effect,original,start,instrument,recommended,level dB,meant dB,off dB,amp alone dB,peak dBFS,crest dB,18 dB softer leaves,lows dB,deepest low band dB,highs dB,width %%,tail dB,end dB,idle dBFS,hiss dB,held dB,nearest start dB,mono dB,mono lows dB,off and on click dBFS,off and on peak dB,scene click dBFS,scene peak dB,scene back\n");
        for (size_t i = 0; i < all.size(); ++i) if (const auto& s = all[i]; wanted (s))
        {
            const auto& h = heard[i]; double near = 99; for (size_t j = 0; j < all.size(); ++j) if (j != i && std::string (all[j].effectId) == s.effectId) near = std::min (near, apart (h, heard[j])); const auto* def = registry.find (s.effectId); auto original = def != nullptr ? def->info.reference : std::string ("?"); std::replace (original.begin(), original.end(), '"', '\'');
            std::printf ("%s,\"%s\",\"%s\",%s,%s,%.1f,%.1f,%.2f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.0f,%.1f,%.1f,%.0f,%.1f,%.1f,%.1f,%.1f,%.1f,%.0f,%.1f,%.0f,%.1f,%s%s\n", s.effectId, original.c_str(), s.name, s.instrument, s.first ? "yes" : "", s.levelDb, s.louderDb, h.off - s.louderDb, h.alone, h.peak, h.crest, h.touch, h.low, h.hole, h.high, h.width, h.tail, h.end, h.idle, h.rest, h.held, near, h.mono, h.monoLow, h.offClick, h.offPeak, h.sceneClick, h.scenePeak, h.back ? "yes" : "NO", h.why.empty() ? "" : (" " + h.why).c_str());
        }
        return 0;
    }
    rules (registry); texts (registry);
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& s = all[i]; if (! wanted (s)) continue; const auto& h = heard[i]; const std::string id = s.effectId; const bool echo = id.starts_with ("reverb.") || id.starts_with ("delay.") || id.starts_with ("grain.");
        if (! h.why.empty()) { bad (s, h.why); continue; } if (! h.finite) { bad (s, "not finite"); continue; }
        if (std::abs (h.off - s.louderDb) > kNear) bad (s, "loudness is not the one that is meant", h.off - s.louderDb);
        if (h.idle > silence (id)) bad (s, "sounds by itself", h.idle);
        if (! isHeld (id) && h.end > (echo ? -6.0 : -15.0)) bad (s, "does not come to rest", h.end);
        if (std::string (s.instrument) == "bass" && ! id.starts_with ("filter.") && h.hole < -7.0) bad (s, "a hole in the low strings", h.hole);
        if (h.peak > 12.0) bad (s, "peak", h.peak);
        if (h.mono < -kMonoLoss) bad (s, "gets lost in mono", h.mono);
        if (h.monoLow < -kMonoLoss) bad (s, "the lows get lost in mono", h.monoLow);
        if (h.offPeak > kThump) bad (s, "a thump when it is switched off or on", h.offPeak);
        Jump limit { "", kClick, kThump }; for (const auto& j : kJumps) if (id == j.effectId) limit = j;
        if (h.offClick > limit.on) bad (s, "a click when it is switched off or on, dBFS", h.offClick);
        if (h.sceneClick > limit.click) bad (s, "a click when the scene changes, dBFS", h.sceneClick);
        if (h.scenePeak > limit.thump) bad (s, "a thump when the scene changes", h.scenePeak);
        if (! h.back) bad (s, "the first scene does not bring the start back");
        if (isGate (id) && (h.rest > -10.0 || h.held < -1.0)) bad (s, h.held < -1.0 ? "the gate eats a ringing chord" : "the gate leaves the hiss", h.held < -1.0 ? h.held : h.rest);
        for (size_t j = 0; j < i; ++j) if (id == all[j].effectId) if (const double d = apart (h, heard[j]); d < kApart && std::abs (s.louderDb - all[j].louderDb) < 3.0f && std::abs (h.width - heard[j].width) < 15.0 && ! isGate (id) && ! moves (id)) bad (s, "is almost the same as \"" + std::string (all[j].name) + "\"", d);
    }
    if (wrong == 0) std::printf ("%d starts for %d effects\n", (int) all.size(), [&] { std::set<std::string> e; for (const auto& s : all) e.insert (s.effectId); return (int) e.size(); }());
    return wrong != 0;
}
