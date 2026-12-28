// Every delay and every reverb has one Mix (Source/engine/OneMix.h). For each of them, as it comes:
//
//   0 %      the dry sound alone: nothing of the effect is left, also not after the playing has stopped
//   100 %    the effect alone: what is played is not found in it at the time it is played
//   between  the dry sound never grows, the effect never shrinks, and at 50 % both are there
//   turned   from wherever the levels stand it goes on without a jump, and at the same place nothing changes
//
//   MixTest          checks, prints failures only
//   MixTest table    one line per block
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Dsp.h"
#include "../Source/engine/Engine.h"
#include "../Source/engine/OneMix.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace mr;

namespace
{
constexpr double kFs = 48000.0; constexpr int kBlock = 64;
constexpr int kPlayed = 96000, kWhole = 192000;                 // two seconds of playing, two to ring out
using Values = std::vector<float>; struct Sound { std::vector<float> l, r; };
std::atomic<int> checks { 0 }, failures { 0 }; thread_local std::string said;      // the blocks are measured side by side and speak one after the other
template <typename... T> void say (const char* format, T... x) { char line[600]; std::snprintf (line, sizeof line, format, x...); said += line; }
void check (const std::string& what, bool ok, double found = 0.0) { ++checks; if (! ok) { ++failures; say ("FAIL  %s   %.4g\n", what.c_str(), found); } }

// Struck noise: it is like nothing but itself, so its direct sound can be told from every echo of it. The two sides are the same.
std::vector<float> strokes()
{
    std::vector<float> x ((size_t) kWhole, 0.0f); uint32_t s = 0x2545F491u; double low = 0.0;
    for (int i = 0; i < kPlayed; ++i) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; low += 0.55 * (s / 2147483648.0 - 1.0 - low); const double t = (double) (i % 24000) / kFs; x[(size_t) i] = (float) (0.30 * low * std::min (1.0, t * 800.0) * std::exp (-2.2 * t)); }
    return x;
}
Values usual (const EffectInfo& info) { Values v; for (const auto& p : info.params) v.push_back (p.def); return v; }
Values withMix (const EffectInfo& info, const OneMix& one, Values v, float mix) { for (const auto& [p, x] : one.set (info, v, mix)) v[(size_t) p] = x; return v; }

Sound render (const EffectDef& d, const OneMix& one, const Values& start, const std::vector<float>& x, const std::function<float (int)>& mixAt)
{
    auto fx = d.create(); fx->prepare (kFs, kBlock); Values now = withMix (d.info, one, start, mixAt (0)); for (size_t p = 0; p < now.size(); ++p) fx->setParameter ((int) p, now[p]); fx->reset();
    Sound y { x, x }; const int late = fx->latencySamples();
    for (int i = 0; i < (int) x.size(); i += kBlock)
    {
        const float mix = mixAt (i); if (one.kind != OneMix::Kind::around) for (const auto& [p, v] : one.set (d.info, now, mix)) if (now[(size_t) p] != v) { now[(size_t) p] = v; fx->setParameter (p, v); }
        Block b; b.left = y.l.data() + i; b.right = y.r.data() + i; b.numSamples = kBlock; fx->process (b);
        if (one.kind == OneMix::Kind::around) for (int k = i; k < i + kBlock; ++k) { const float dry = k >= late ? x[(size_t) (k - late)] : 0.0f; y.l[(size_t) k] = mix * y.l[(size_t) k] + (1.0f - mix) * dry; y.r[(size_t) k] = mix * y.r[(size_t) k] + (1.0f - mix) * dry; }
    }
    return y;
}
double dot (const std::vector<float>& a, const std::vector<float>& b, int from, int to) { double s = 0.0; for (int i = from; i < to; ++i) s += (double) a[(size_t) i] * b[(size_t) i]; return s; }
double rms (const std::vector<float>& a, int from, int to) { return std::sqrt (dot (a, a, from, to) / (to - from)); }
double db (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-9)); }

// How much of the dry sound is in it, and how loud what is left without it.
struct Parts { double dry = 0.0, wet = 0.0; };
Parts parts (const Sound& y, const Sound& dry)
{
    Parts p; const double n = dot (dry.l, dry.l, 0, kPlayed) + dot (dry.r, dry.r, 0, kPlayed); p.dry = n > 0.0 ? (dot (y.l, dry.l, 0, kPlayed) + dot (y.r, dry.r, 0, kPlayed)) / n : 0.0;
    double s = 0.0; for (int i = 0; i < kWhole; ++i) for (const auto q : { &Sound::l, &Sound::r }) { const double e = (y.*q)[(size_t) i] - p.dry * (dry.*q)[(size_t) i]; s += e * e; } p.wet = std::sqrt (s / (2.0 * kPlayed)); return p;
}
double steepest (const Sound& y, int from) { double m = 0.0; for (size_t i = (size_t) from; i < y.l.size(); ++i) m = std::max (m, (double) std::max (std::abs (y.l[i] - y.l[i - 1]), std::abs (y.r[i] - y.r[i - 1]))); return m; }

void one (const EffectDef& d, bool table)
{
    const auto& info = d.info; const auto& id = info.id; const auto m = OneMix::of (info); const auto x = strokes(); const auto start = usual (info); const float shown = m.read (info, start, 1.0f);
    check (id + ": it has a Mix", m.any()); if (! m.any()) return;

    // ---- the numbers
    const auto same = [&] (const Values& v, const Values& w) { double most = 0.0; for (size_t i = 0; i < v.size(); ++i) { const auto& s = info.params[i]; most = std::max (most, (double) std::abs (v[i] - w[i]) / std::max (1.0e-6f, s.max - s.min)); } return most; };
    std::vector<Values> places { start };
    if (m.kind == OneMix::Kind::levels) for (const float a : { 0.0f, 0.2f, 0.55f, 0.8f, 1.0f }) for (const float b : { 0.0f, 0.35f, 0.7f, 1.0f }) { if (a + b == 0.0f) continue; auto v = start; const auto put = [&] (int p, float t) { const auto& s = info.params[(size_t) p]; v[(size_t) p] = s.min + t * (s.max - s.min); }; put (m.dry, a); for (size_t k = 0; k < m.wet.size(); ++k) put (m.wet[k], k == 0 ? b : 0.6f * b); if (m.gate >= 0) v[(size_t) m.gate] = m.kills ? 0.0f : 1.0f; places.push_back (v); }
    if (m.kind != OneMix::Kind::around) for (const auto& v : places)
    {
        const float at = m.read (info, v, 1.0f); check (id + ": where it stands, nothing moves", same (v, withMix (info, m, v, at)) < 2.0e-4, same (v, withMix (info, m, v, at)));
        auto w = v; float last = at; double jump = 0.0, off = 0.0; const auto levelOf = [&] (int p, const Values& a) { const auto& s = info.params[(size_t) p]; return s.unit == Unit::decibel ? (a[(size_t) p] <= s.min + 0.01f ? 0.0 : std::pow (10.0, a[(size_t) p] / 20.0)) : (double) a[(size_t) p] / s.max; };
        // The lowest decibel of a dial is silence. Between it and nothing the Mix has no place to stand, which only shows where both levels are nearly down.
        double hole = 0.0, high = std::max (1.0e-3, levelOf (std::max (0, m.dry), v)); if (m.kind == OneMix::Kind::levels) { const auto low = [&] (int p) { const auto& s = info.params[(size_t) p]; hole = std::max (hole, s.unit == Unit::decibel ? std::pow (10.0, s.min / 20.0) : 0.0); }; low (m.dry); for (const int p : m.wet) { low (p); high = std::max (high, levelOf (p, v)); } }
        const auto go = [&] (float to) { while (std::abs (last - to) > 1.0e-6f) { last += std::clamp (to - last, -0.01f, 0.01f); const auto n = withMix (info, m, w, last); if (m.kind == OneMix::Kind::levels) { double top = std::max (0.0, levelOf (m.dry, w)); for (const int p : m.wet) top = std::max (top, levelOf (p, w)); jump = std::max (jump, std::abs (levelOf (m.dry, n) - levelOf (m.dry, w)) / std::max (top, 1.0)); for (const int p : m.wet) jump = std::max (jump, std::abs (levelOf (p, n) - levelOf (p, w)) / std::max (top, 1.0)); } w = n; off = std::max (off, (double) std::abs (m.read (info, w, 1.0f) - last)); } };
        go (1.0f); go (0.0f); go (0.5f); go (at);
        check (id + ": one step of the dial moves no level by as much as a decibel", jump < 0.1, jump); check (id + ": it stands where it was put", off < 2.0e-3 + 0.51 * hole / high, off);
    }
    if (m.kind == OneMix::Kind::levels && m.wet.size() > 1)
    {
        // Down to nothing and up again: the echo and the room still stand to one another as before.
        const auto w = withMix (info, m, withMix (info, m, start, 0.0f), shown); check (id + ": its two effects keep their balance through 0 %", same (start, w) < 2.0e-3 || start[(size_t) m.dry] != 100.0f, same (start, w));
    }

    // ---- the sound
    const auto at = [&] (float mix) { return render (d, m, start, x, [mix] (int) { return mix; }); };
    const auto none = at (0.0f), quarter = at (0.25f), half = at (0.5f), three = at (0.75f), full = at (1.0f); const double loud = rms (x, 0, kPlayed);
    const auto p0 = parts (none, none), p1 = parts (quarter, none), p2 = parts (half, none), p3 = parts (three, none), p4 = parts (full, none);
    const double rest = std::max (rms (none.l, kPlayed + 2400, kWhole), rms (none.r, kPlayed + 2400, kWhole)), like = dot (none.l, x, 0, kPlayed) / std::sqrt (std::max (1.0e-20, dot (none.l, none.l, 0, kPlayed) * dot (x, x, 0, kPlayed)));
    if (table) say ("%-24s %-7s stands %3.0f %%   at 0 %%: %5.1f dB, rings %6.1f dB, like the input %.2f   dry %.2f %.2f %.2f %.2f %.3f   effect %5.1f %5.1f %5.1f %5.1f %5.1f dB\n", id.c_str(), m.kind == OneMix::Kind::own ? "own" : m.kind == OneMix::Kind::levels ? "levels" : "around", 100.0 * shown, db (rms (none.l, 0, kPlayed) / loud), db (rest / loud), like, p0.dry, p1.dry, p2.dry, p3.dry, p4.dry, db (p0.wet / loud), db (p1.wet / loud), db (p2.wet / loud), db (p3.wet / loud), db (p4.wet / loud));
    check (id + ": at 0 % the dry sound is there", rms (none.l, 0, kPlayed) > 0.1 * loud, db (rms (none.l, 0, kPlayed) / loud));
    check (id + ": at 0 % nothing rings", db (rest / loud) < -45.0, db (rest / loud));
    // The Mixer of the 6G15 leaves a little of the dry sound at its end, as its circuit does; the diffusers of Octave Sky let a part of what comes in straight through, which belongs to its effect.
    // The Mix of the M300 ends at an even half, as its manual says; what takes the dry sound out is its Wet Mode.
    check (id + ": at 100 % the dry sound is gone", std::abs (p4.dry) < (id == "reverb.brown-tank" || id == "reverb.octave-sky" ? 0.35 : id == "reverb.six-lamps" ? 1.0 : 0.08), p4.dry);
    check (id + ": at 100 % the effect is there", db (p4.wet / loud) > -30.0, db (p4.wet / loud));
    check (id + ": at 50 % both are there", p2.dry > 0.25 && p2.wet > 0.2 * p4.wet, p2.dry);
    const double way[5] { p0.dry, p1.dry, p2.dry, p3.dry, p4.dry }, rise[5] { p0.wet, p1.wet, p2.wet, p3.wet, p4.wet };
    for (int k = 1; k < 5; ++k) { check (id + ": the dry sound never grows", way[k] < way[k - 1] + 0.08, way[k]); check (id + ": the effect never shrinks", db (rise[k] / loud) > db (rise[k - 1] / loud) - 1.5 || rise[k] > 0.8 * p4.wet, db (rise[k] / loud)); }

    // ---- while it is turned: from one end to the other in a second and back, a low tone goes through it
    std::vector<float> tone ((size_t) kWhole); for (int i = 0; i < kWhole; ++i) tone[(size_t) i] = (float) (0.2 * std::sin (2.0 * 3.14159265358979 * 110.0 * i / kFs) * std::min (1.0, i / 4800.0));
    const auto still = [&] (float mix) { return steepest (render (d, m, start, tone, [mix] (int) { return mix; }), 1); };
    const double usualStep = std::max ({ still (0.0f), still (0.25f), still (0.5f), still (0.75f), still (1.0f) }), turned = steepest (render (d, m, start, tone, [] (int i) { const double t = i / kFs; return (float) (t < 1.0 ? 0.0 : t < 2.0 ? t - 1.0 : t < 3.0 ? 3.0 - t : 0.0); }), 1);
    if (table) say ("%-24s         steepest step while it stands %.4f, while it is turned %.4f\n", "", usualStep, turned);
    check (id + ": nothing jumps while it is turned", turned < 1.25 * usualStep + 0.002, turned / usualStep);
}

// In a rig: one step of undo, a pedal on it, and a rig from before the direct level.
void inRig (const Registry& registry)
{
    for (const char* id : { "delay.aura", "delay.room", "delay.twelveway", "delay.fuzztide", "reverb.cracked-spring", "delay.doubler", "delay.clear" })
    {
        Engine e (registry); e.prepare (kFs, 256); const auto block = e.addBlock (id, { 0, 0 }); const auto& info = registry.find (id)->info; const auto m = OneMix::of (info);
        const auto now = [&] { const auto& b = e.state().blocks.front(); return m.read (info, b.values, b.mix); }; const float was = now(); const auto values = e.state().blocks.front().values;
        for (int i = 1; i <= 40; ++i) e.setOneMix (block, was + (0.9f - was) * (float) i / 40.0f); check (std::string (id) + ": it goes where it is turned", std::abs (now() - 0.9f) < 2.0e-3f, now());
        e.undo(); check (std::string (id) + ": one undo", std::abs (now() - was) < 1.0e-5f && e.state().blocks.front().values == values, now()); e.redo(); check (std::string (id) + ": and one redo", std::abs (now() - 0.9f) < 2.0e-3f, now());
        Binding b; b.source = Binding::Source::midiCc; b.sourceIndex = 20; b.block = block; b.param = m.own >= 0 ? m.own : kOneMix; e.setBinding (b);
        e.moveControl (Binding::Source::midiCc, 20, 0.0f); check (std::string (id) + ": a pedal at the heel", now() < 1.0e-3f, now()); e.moveControl (Binding::Source::midiCc, 20, 0.5f); check (std::string (id) + ": in the middle", std::abs (now() - 0.5f) < 2.0e-3f, now()); e.moveControl (Binding::Source::midiCc, 20, 1.0f); check (std::string (id) + ": at the toe", now() > 0.999f, now());
        // It survives a file, and a knob that has not met it waits.
        std::string error; const auto back = rigFromJson (toJson (e.state()), error); check (std::string (id) + ": the pedal is in the file", back && back->bindings.size() == 1 && back->bindings[0].param == b.param && back->blocks[0].values == e.state().blocks[0].values);
        auto g = e.globals(); g.takeover = true; e.setGlobals (g); e.setOneMix (block, 0.2f); e.moveControl (Binding::Source::midiCc, 20, 0.9f); check (std::string (id) + ": a knob far away waits", std::abs (now() - 0.2f) < 2.0e-3f, now()); e.moveControl (Binding::Source::midiCc, 20, 0.1f); e.moveControl (Binding::Source::midiCc, 20, 0.3f); check (std::string (id) + ": and takes over where it meets it", std::abs (now() - 0.3f) < 2.0e-3f, now());
    }
    int added = 0;
    for (const auto& d : registry.all())
    {
        const auto& p = d->info.params; if (OneMix::of (d->info).kind != OneMix::Kind::levels || p.back().id != "direct" || p.size() < 2) continue;
        RigState s; BlockState b; b.id = 1; b.effectId = d->info.id; b.values = usual (d->info); b.values.pop_back(); s.blocks.push_back (b); Engine e (registry); e.prepare (kFs, 256); e.load (s); ++added;
        check (d->info.id + ": a rig from before has its dry sound", e.state().blocks[0].values.size() == p.size() && e.state().blocks[0].values.back() == 100.0f);
    }
    std::printf ("%d blocks have a direct level as their last parameter\n", added);
}
} // namespace

int main (int argc, char** argv)
{
    const bool table = argc > 1 && std::strcmp (argv[1], "table") == 0; const std::string only = argc > 2 ? argv[2] : ""; Registry registry; registerAll (registry);
    int count[2][4] {}; std::vector<const EffectDef*> todo;
    for (const auto& d : registry.all()) if (const auto m = OneMix::of (d->info); m.any() && d->info.id.find (only) != std::string::npos) { ++count[d->info.id.starts_with ("reverb.")][(int) m.kind]; todo.push_back (d.get()); } else if (! m.any()) check (d->info.id + " needs one", ! d->info.id.starts_with ("delay.") && ! d->info.id.starts_with ("reverb."));
    std::vector<std::string> words (todo.size()); std::atomic<size_t> next { 0 }; std::vector<std::thread> hands;
    for (unsigned i = 0; i < std::clamp (std::thread::hardware_concurrency(), 1u, 4u); ++i) hands.emplace_back ([&] { for (size_t k; (k = next++) < todo.size();) { said.clear(); one (*todo[k], table); words[k] = said; } }); for (auto& h : hands) h.join();
    for (const auto& w : words) std::fputs (w.c_str(), stdout);
    if (only.empty()) inRig (registry); std::fputs (said.c_str(), stdout);
    for (int k = 0; k < 2; ++k) std::printf ("%s: %d with a Mix of their own, %d with one over their levels, %d with the one around the block\n", k == 0 ? "delays" : "reverbs", count[k][1], count[k][2], count[k][3]);
    std::printf ("%d checks, %d failed\n", checks.load(), failures.load()); return failures == 0 ? 0 : 1;
}
