// Clicks while a dial is turned: every dial and every switch of every effect is moved the way the engine moves it while a note rings.
//
//   ClickTest [which]                checks, prints failures only; which: a part of an id
//   ClickTest --table [which]        one line for every control that is heard, as csv
//   ClickTest --still <file> [which] the sound of every effect that stands still, as numbers: written when the file is not there, compared when it is
//   ... --threads <n>
//
// The note is a low tone of three partials, so that nothing it has reaches the band above 3 kHz. A click is a stretch of 5 ms in which that
// band is louder than 40 to 70 ms before and behind it, and louder than it ever gets while the control rests at one of seven places. An
// analogue delay bends its pitch when its time is turned: that lifts the band too, but smoothly, so a click also has to reach above 9 kHz.
#include "../Source/dsp/Catalog.h"
#include "../Source/engine/Engine.h"
#include "../Source/engine/EngineNode.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace mr;

namespace
{
constexpr double kFs = 48000.0; constexpr int kBlock = 64, kPeriod = 240;      // 200 Hz
constexpr double kHeard = -40.0;                 // dBFS
using Values = std::vector<float>; struct Sound { std::vector<float> c[2]; };

// What still clicks, in dBFS, measured in December 2026; without a name: several of its dials. None may get worse than this and no other
// may join. Some of it belongs to the effect: a chopper, a fuzz that squeals, a sampler that cuts, steps of a converter.
struct Known { const char* effectId; const char* param; double click; };
constexpr Known kKnown[] {
    { "reverb.lever-room", "decay", -23 },
    { "fuzz.sawmill", "", -3 }, { "modulation.lamplight-vibe", "feedback", -6 }, { "drive.grid", "bits", -9 }, { "fuzz.geyser", "stab", -9 }, { "grain.sharedclock", "", -11 },
    { "grain.eightglitches", "", -12 }, { "drive.pumice", "filter", -17 }, { "pitch.splice-box", "repeat", -29 }, { "pitch.splice-box", "mainDelay", -19 }, { "grain.wornlayers", "", -20 },
    { "texture.lost-property", "", -20 }, { "synth.partial-bank", "group", -22 }, { "modulation.follow-panner", "speed", -24 }, { "synth.breath-and-bore", "overblow", -24 }, { "pitch.candy-spiral", "tracking", -25 },
    { "delay.echo-house", "style", -25 }, { "delay.echo-house", "feedback", -36 }, { "delay.driftduck", "time", -28 }, { "delay.driftduck", "tap", -26 }, { "reverb.four-in-a-row", "pitch", -26 },
    { "reverb.halo", "decay", -27 }, { "grain.longmemory", "", -28 }, { "texture.twin-decks", "voice", -28 }, { "texture.little-four-track", "", -28 }, { "delay.backroom", "time", -35 },
    { "delay.backroom", "note", -28 }, { "reverb.twin-reversal", "time", -29 }, { "reverb.sheet-metal", "size", -29 }, { "grain.threeheads", "", -30 }, { "grain.swarm", "activity", -32 },
    { "pitch.night-operator", "filterType", -32 }, { "delay.shards", "", -33 }, { "reverb.octave-sky", "", -33 }, { "vocal.harmony", "level4", -35 }, { "delay.hotreel", "program", -36 },
    { "reverb.tiled-bath", "decay", -36 }, { "delay.twin", "mode", -37 }, { "reverb.twin-voice", "time", -37 }, { "reverb.rack-eight", "mode", -37 }, { "dynamics.fet-limiter-stereo", "input", -39 },
    { "dynamics.fet-limiter", "input", -39 }, { "delay.ten-dials", "timea", -39 }, { "delay.ten-dials", "extra", -40 }, { "reverb.near-air", "size", -39 }, { "reverb.star-field", "delay", -39 },
    { "reverb.dozen-spaces", "nine", -39 }, { "synth.six-op", "sound", -39 }, { "vocal.choir", "spread", -40 } };

double db (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-6)); }
bool discrete (const ParamSpec& s) { return s.unit == Unit::choice || s.unit == Unit::onOff; }
float at (const ParamSpec& s, double t) { return (float) (s.min + ((double) s.max - s.min) * (s.skew == 1.0f || s.skew <= 0.0f ? t : std::pow (t, 1.0 / s.skew))); }

// One block as the engine runs it (its dials travel in 30 ms, a switch is thrown in a short gap or by a second effect), without the rest of the rig.
// turn: called before every stretch with the time in seconds.
Sound render (const Registry&, const EffectDef& d, const Values& v, double seconds, const std::function<void (engine::Node&, BlockState&, double)>& turn = {}, const std::vector<float>* played = nullptr)
{
    BlockState b; b.id = 1; b.effectId = d.info.id; b.values = v; b.inputDb = d.info.inputDb; b.trails = trailsByDefault (d.info.id);
    engine::Node node (1, d); node.push (b); node.prepare (kFs, kBlock); engine::NodeBuffers rooms; for (auto* r : { &rooms.dryL, &rooms.dryR, &rooms.wetL, &rooms.wetR, &rooms.thenL, &rooms.thenR }) r->assign (kBlock, 0.0f); std::atomic<int> faults { 0 };
    const int total = (int) (seconds * kFs) / kBlock * kBlock; Sound out; for (auto& c : out.c) c.assign ((size_t) total, 0.0f); Transport clock; clock.playing = true;
    for (int from = 0; from < total; from += kBlock)
    {
        for (int i = 0; i < kBlock; ++i)
        {
            const double w = 2.0 * 3.14159265358979 * ((from + i) % kPeriod) / kPeriod;
            out.c[0][(size_t) (from + i)] = out.c[1][(size_t) (from + i)] = played != nullptr ? (*played)[(size_t) (from + i) % played->size()] : d.info.instrument ? 0.0f : (float) (0.17 * std::min (1.0, (from + i) / 960.0) * (std::sin (w) + 0.4 * std::sin (2.0 * w + 0.7) + 0.2 * std::sin (3.0 * w + 1.9)));
        }
        if (turn) turn (node, b, from / kFs);
        NoteEvent note; note.note = 55; note.value = 0.8f; clock.ppq = from / kFs * clock.bpm / 60.0; clock.notes = d.info.instrument && from == 0 ? &note : nullptr; clock.numNotes = clock.notes != nullptr ? 1 : 0;
        node.process (&out.c[0][(size_t) from], &out.c[1][(size_t) from], kBlock, clock, rooms, faults);
    }
    return out;
}
void set (engine::Node& n, BlockState& b, size_t param, float value) { if (b.values[param] == value) return; b.values[param] = value; n.turn (b, param); }

// A high-pass of fourth order, and the peak of what it leaves in every period.
struct Pass
{
    double b0, b1, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    Pass (double hz, double q) { const double w = 2.0 * 3.14159265358979 * hz / kFs, c = std::cos (w), a = std::sin (w) / (2.0 * q), n = 1.0 + a; b0 = b2 = (1.0 + c) / 2.0 / n; b1 = -(1.0 + c) / n; a1 = -2.0 * c / n; a2 = (1.0 - a) / n; }
    double operator() (double x) { const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
};
struct Peaks { std::vector<double> all, high, air; };
Peaks peaks (const Sound& s)
{
    Peaks p; const size_t n = s.c[0].size() / kPeriod; p.all.assign (n, 0.0); p.high.assign (n, 0.0); p.air.assign (n, 0.0);
    for (const auto& c : s.c)
    {
        Pass h1 (3000.0, 0.541), h2 (3000.0, 1.307), a1 (9000.0, 0.541), a2 (9000.0, 1.307);
        for (size_t i = 0; i < n * kPeriod; ++i) { const size_t k = i / kPeriod; const double x = c[i], h = h2 (h1 (x)), a = a2 (a1 (x)); p.all[k] = std::max (p.all[k], std::abs (x)); p.high[k] = std::max (p.high[k], std::abs (h)); p.air[k] = std::max (p.air[k], std::abs (a)); }
    }
    return p;
}
double most (const std::vector<double>& p, double from) { double m = 0.0; for (size_t k = (size_t) (from * kFs / kPeriod); k < p.size(); ++k) m = std::max (m, p[k]); return m; }

// How far a stretch stands above what is around it.
struct Spike { double by = 0.0, when = 0.0; };
Spike spike (const std::vector<double>& p, double from, double to)
{
    Spike s; const int n = (int) p.size(); for (int k = std::max (15, (int) (from * kFs / kPeriod)); k < std::min (n - 15, (int) (to * kFs / kPeriod)); ++k)
    {
        double around = 0.0; for (int j = 8; j <= 14; ++j) around = std::max ({ around, p[(size_t) (k - j)], p[(size_t) (k + j)] });
        if (p[(size_t) k] - around > s.by) s = { p[(size_t) k] - around, k * kPeriod / kFs };
    }
    return s;
}

struct Line { std::string id, param, mode, how; double click = -120, air = -120, grit = -120, still = -120, over = 0, when = 0; };

// One control in one mode: thrown to the one end and to the other, then turned slowly there and back. A switch goes through its places.
void control (const Registry& registry, const EffectDef& d, const Values& v, size_t p, const std::string& mode, std::vector<Line>& lines)
{
    const auto& s = d.info.params[p]; const bool echoes = trailsByDefault (d.info.id); const double ready = echoes ? 1.2 : 0.6; Line l { d.info.id, s.id, mode, "" };
    std::vector<float> places; std::vector<std::pair<double, double>> times; Sound turned;
    if (discrete (s))
    {
        const int n = std::min (24, (int) std::lround (s.max - s.min) + 1); for (int k = 1; k <= n; ++k) places.push_back (s.min + (float) (((int) std::lround (v[p] - s.min) + k) % std::max (1, (int) std::lround (s.max - s.min) + 1)));
        size_t next = 0; const double each = 0.25; turned = render (registry, d, v, ready + each * n + 0.2, [&] (engine::Node& e, BlockState& b, double t) { while (next < places.size() && t >= ready + each * (double) next) set (e, b, p, places[next++]); });
        times = { { ready - 0.03, ready + each * n + 0.1 } }; l.how = "switched";
    }
    else
    {
        const double slow = ready + 0.75; double last = -1; int step = -1;
        turned = render (registry, d, v, slow + 1.6, [&] (engine::Node& e, BlockState& b, double t)
        {
            const double from = std::clamp ((double) (v[p] - s.min) / std::max (1.0e-9, (double) s.max - s.min), 0.0, 1.0), here = s.skew == 1.0f || s.skew <= 0.0f ? from : std::pow (from, (double) s.skew);
            if (t < ready) return; const int now = (int) (t / 0.012); double x = 0.0;
            if (t < ready + 0.25) x = here < 0.5 ? 1.0 : 0.0; else if (t < ready + 0.5) x = here < 0.5 ? 0.0 : 1.0; else if (t < slow) x = here; else { if (now == step) return; step = now; const double u = t - slow; x = u < 0.3 ? here + (1.0 - here) * u / 0.3 : u < 1.1 ? 1.0 - (u - 0.3) / 0.8 : std::min (here, here * (u - 1.1) / 0.3); }
            if (x != last) set (e, b, p, at (s, last = x));
        });
        for (int k = 0; k <= 6; ++k) places.push_back (at (s, k / 6.0)); times = { { ready - 0.03, slow }, { slow, slow + 1.5 } };
    }
    const auto t = peaks (turned); std::vector<Spike> high, air; for (const auto& [a, b] : times) { high.push_back (spike (t.high, a, b)); air.push_back (spike (t.air, a, b)); }
    const double whole = most (t.high, times.front().first), wholeAir = most (t.air, times.front().first);
    double click = 0.0; for (const auto& x : high) click = std::max (click, x.by);
    if (db (std::max (click, whole)) < kHeard - 6.0) return;       // nothing is there above the note at all
    double rest = 0.0, restAir = 0.0, restSpike = 0.0, restAll = 0.0; std::sort (places.begin(), places.end()); places.erase (std::unique (places.begin(), places.end()), places.end());
    for (const float place : places) { auto w = v; w[p] = place; const auto q = peaks (render (registry, d, w, ready + 0.55)); rest = std::max (rest, most (q.high, ready - 0.2)); restAir = std::max (restAir, most (q.air, ready - 0.2)); restAll = std::max (restAll, most (q.all, ready - 0.2)); restSpike = std::max (restSpike, spike (q.high, ready - 0.2, 99.0).by); }
    for (size_t k = 0; k < high.size(); ++k)
    {
        const double over = high[k].by > 1.5 * restSpike ? high[k].by - restSpike : 0.0; if (db (over) <= l.click) continue;
        l.click = db (over); l.air = db (air[k].by); l.when = high[k].when; if (! discrete (s)) l.how = k == 0 ? "thrown" : "turned";
    }
    l.grit = whole > 1.15 * rest ? db (whole - rest) : -120.0; if (wholeAir <= 1.15 * restAir) l.grit = -120.0; l.still = db (rest); l.over = db (most (t.all, times.front().first)) - db (restAll); lines.push_back (l);
}

Values usual (const EffectInfo& i) { Values v; for (const auto& p : i.params) v.push_back (p.def); return v; }
// The switch with the most places is the one that makes another effect of it: every control is moved in each of them. Circuits and instruments are the
// same ones at every place of their switches, and there are hundreds of them; a note of the tempo is only a time.
int modesOf (const EffectInfo& i) { for (const char* k : { "amp.", "cab.", "drive.", "fuzz.", "utility.", "synth." }) if (i.id.starts_with (k)) return -1; int best = -1, n = 2; const auto beats = [] (const ParamSpec& s) { for (const auto& c : s.choices) if (c.find ("1/") != std::string::npos) return true; return false; }; for (size_t p = 0; p < i.params.size(); ++p) if (i.params[p].unit == Unit::choice && ! beats (i.params[p]) && (int) i.params[p].choices.size() > n) { n = (int) i.params[p].choices.size(); best = (int) p; } return best; }

bool clicks (const Line& l) { return l.click > kHeard && l.air > l.click - 14.0 && l.click > l.still - 3.0; }

std::vector<Line> effect (const Registry& registry, const EffectDef& d)
{
    std::vector<Line> lines; const auto v = usual (d.info); const int m = modesOf (d.info); const size_t places = m < 0 ? 1 : std::min<size_t> (16, d.info.params[(size_t) m].choices.size());
    for (size_t k = 0; k < places; ++k)
    {
        auto w = v; if (m >= 0) w[(size_t) m] = d.info.params[(size_t) m].min + (float) k;
        for (size_t p = 0; p < d.info.params.size(); ++p) if (! ((int) p == m && k > 0)) control (registry, d, w, p, m < 0 ? "" : d.info.params[(size_t) m].choices[k], lines);
    }
    return lines;
}

// A plucked phrase that dies away, through every mode of the effect and at seven places of its dials: the sound that may not change.
std::string still (const Registry& registry, const EffectDef& d)
{
    std::vector<float> x (96000); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) (i % 24000) / kFs, hz = 110.0 * std::pow (2.0, (double) (i / 24000 * 5) / 12.0); double y = 0.0; for (int k = 1; k < 9; ++k) y += std::sin (2.0 * 3.14159265358979 * hz * k * t) / k * std::exp (-t * (1.5 + k)); x[i] = (float) (0.16 * y * std::min (1.0, t / 0.002)); }
    std::string text; const auto v = usual (d.info); const int m = modesOf (d.info); const size_t places = m < 0 ? 1 : d.info.params[(size_t) m].choices.size();
    const auto one = [&] (const Values& w) { const auto s = render (registry, d, w, 2.0, {}, &x); uint64_t h = 1469598103934665603ull; for (const auto& c : s.c) for (const float f : c) { uint32_t u; std::memcpy (&u, &f, 4); h = (h ^ u) * 1099511628211ull; } char n[24]; std::snprintf (n, sizeof n, " %016llx", (unsigned long long) h); text += n; };
    for (size_t k = 0; k < places; ++k) { auto w = v; if (m >= 0) w[(size_t) m] = d.info.params[(size_t) m].min + (float) k; one (w); }
    for (int k = 0; k < 4; ++k) { auto w = v; for (size_t p = 0; p < w.size(); ++p) { const auto& s = d.info.params[p]; const double t = std::fmod (0.137 + 0.31 * k + 0.618 * (double) p, 1.0); w[p] = discrete (s) ? s.min + (float) std::floor (t * (s.max - s.min + 0.999)) : at (s, t); } one (w); }
    return text;
}
} // namespace

int main (int argc, char** argv)
{
    std::vector<std::string> said; unsigned hands = std::clamp (std::thread::hardware_concurrency() / 2, 1u, 8u); for (int i = 1; i < argc; ++i) if (std::string (argv[i]) == "--threads" && i + 1 < argc) hands = (unsigned) std::max (1, std::atoi (argv[++i])); else said.push_back (argv[i]);
    const std::string mode = ! said.empty() && said[0].starts_with ("--") ? said[0] : ""; if (! mode.empty()) said.erase (said.begin()); std::string file; if (mode == "--still") { if (said.empty()) return 2; file = said[0]; said.erase (said.begin()); }
    Registry registry; registerAll (registry); std::vector<const EffectDef*> todo; for (const auto& d : registry.all()) if (said.empty() || std::any_of (said.begin(), said.end(), [&] (const auto& w) { return d->info.id.find (w) != std::string::npos; })) todo.push_back (d.get());
    std::mutex mouth; const auto tell = [&] (const EffectDef& d, const std::vector<Line>& lines)
    {
        auto original = d.info.reference; std::replace (original.begin(), original.end(), '"', '\''); const std::lock_guard hold (mouth);
        for (const auto& l : lines) std::printf ("%s,\"%s\",%s,\"%s\",%s,%.0f,%.0f,%.0f,%.0f,%.1f,%.2f\n", l.id.c_str(), original.c_str(), l.param.c_str(), l.mode.c_str(), l.how.c_str(), l.click, l.air, l.grit, l.still, l.over, l.when); std::fflush (stdout);
    };
    if (mode == "--table") std::printf ("effect,original,control,mode,how,click dBFS,above 9 kHz dBFS,grit dBFS,at rest dBFS,peak over rest dB,at s\n");
    std::vector<std::vector<Line>> found (todo.size()); std::vector<std::string> stood (todo.size()); std::atomic<size_t> next { 0 }; std::vector<std::thread> crew;
    for (unsigned k = 0; k < hands; ++k) crew.emplace_back ([&] { for (size_t i; (i = next++) < todo.size();) if (mode == "--still") stood[i] = still (registry, *todo[i]); else { found[i] = effect (registry, *todo[i]); if (mode == "--table") tell (*todo[i], found[i]); } }); for (auto& t : crew) t.join();

    if (mode == "--still")
    {
        std::map<std::string, std::string> was; { std::ifstream in (file); std::string id, rest; while (in >> id && std::getline (in, rest)) was[id] = rest; }
        if (was.empty()) { std::ofstream out (file); for (size_t i = 0; i < todo.size(); ++i) out << todo[i]->info.id << stood[i] << "\n"; std::printf ("%d effects written\n", (int) todo.size()); return 0; }
        int off = 0, same = 0; for (size_t i = 0; i < todo.size(); ++i) { const auto w = was.find (todo[i]->info.id); if (w == was.end()) std::printf ("new      %s\n", todo[i]->info.id.c_str()); else if (w->second != stood[i]) { ++off; std::printf ("CHANGED  %s\n", todo[i]->info.id.c_str()); } else ++same; }
        std::printf ("%d effects sound as before, %d do not\n", same, off); return off != 0;
    }
    if (mode == "--table") return 0;
    int wrong = 0, heard = 0;
    for (size_t i = 0; i < todo.size(); ++i) for (const auto& l : found[i])
    {
        ++heard;
        double allowed = kHeard; for (const auto& k : kKnown) if (l.id == k.effectId && (k.param[0] == 0 || l.param == k.param)) allowed = std::max (allowed, k.click);
        if (clicks (l) && l.click > allowed + 1.0) { ++wrong; std::printf ("FAIL  %s: %s clicks when it is %s, %.0f dBFS%s%s\n", l.id.c_str(), l.param.c_str(), l.how.c_str(), l.click, l.mode.empty() ? "" : " in ", l.mode.c_str()); }
    }
    std::printf ("%d effects, %d controls heard above the note, %d click\n", (int) todo.size(), heard, wrong);
    return wrong != 0;
}
