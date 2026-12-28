// Finding a tone, tested with tones whose rig is known: they are rendered from the app's own blocks, with
// other notes than the dry playing. The kind of amp and the time of the echo have to come back. And it
// has to say no: to silence, to a second of playing, to a band. (Step 23)
#include "../Source/dsp/Catalog.h"
#include "../Source/plugin/Match.cpp"      // needs none of JUCE, so it is included here

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>

using namespace match;
namespace
{
int failed = 0; void check (bool ok, const char* what, double a = 0, double b = 0) { if (! ok) ++failed; std::printf ("%s  %s  (%.2f, %.2f)\n", ok ? "ok  " : "FAIL", what, a, b); std::fflush (stdout); }
// Plucked strings; every pluck has its own noise, so no two are alike. Chords, single notes, rests.
Sound play (unsigned seed, double seconds)
{
    std::mt19937 rng (seed); std::normal_distribution<double> noise; std::uniform_real_distribution<double> u (0, 1); const size_t n = (size_t) (seconds * kRate); std::vector<double> x (n, 0.0); double t = 0.1; int turn = (int) seed;
    while (t < seconds - 0.5)
    {
        const int voices = turn % 3 == 0 ? 4 : turn % 3 == 1 ? 1 : 2; const double root = 82.41 * std::pow (2.0, std::floor (u (rng) * 13.0) / 12.0), hold = 0.35 + 0.5 * u (rng), hard = 0.35 + 0.65 * u (rng); static const double chord[] { 1.0, 1.4983, 2.0, 2.5198 };
        for (int v = 0; v < voices; ++v)
        {
            const double hz = root * chord[v] * (voices == 1 ? 2.0 : 1.0), period = kRate / hz - 0.5; const size_t len = (size_t) period; const double frac = period - (double) len; std::vector<double> d (len + 2); double lp = 0; for (auto& s : d) { lp += 0.55 * (noise (rng) - lp); s = lp; } size_t w = 0; double gate = 1.0; const size_t from = (size_t) ((t + 0.008 * v) * kRate);
            for (size_t i = from; i < n; ++i) { const size_t r1 = (w + 1) % d.size(), r2 = (w + 2) % d.size(); const double a = d[r1] * frac + d[r2] * (1.0 - frac), b = d[r2] * frac + d[(w + 3) % d.size()] * (1.0 - frac), y = 0.4985 * (a + b); x[i] += 0.05 * hard * y * gate; d[w] = y; w = r1; if ((double) (i - from) > hold * kRate) { gate *= 0.99955; if (gate < 1e-4) break; } }
        }
        t += hold + (turn % 4 == 3 ? 0.6 : 0.05); ++turn;
    }
    Sound s; s[0].resize (n); double p = 0; for (double v : x) p += v * v; const double g = 0.09 / std::sqrt (p / (double) n); for (size_t i = 0; i < n; ++i) s[0][i] = (float) (g * x[i]); s[1] = s[0]; return s;
}
struct Set { const char* id; std::vector<std::pair<const char*, float>> values; };
mr::RigState rigOf (const mr::Registry& r, const std::vector<Set>& sets)
{
    mr::Engine e (r); e.prepare (kRate, 256); mr::RigState s; s.rows[0] = { mr::RowSource::guitarLeft, mr::RowSink::main, 0, 0, 0, false, false }; e.load (s); int c = 0;
    for (const auto& x : sets) { const auto b = e.addBlock (x.id, { 0, c++ }); check (b != 0, x.id); if (b == 0) continue; const auto& ps = r.find (x.id)->info.params; for (const auto& [id, v] : x.values) for (size_t i = 0; i < ps.size(); ++i) if (ps[i].id == id) e.setParameter (b, (int) i, v); }
    return e.state();
}
void print (const Tone& t) { std::printf ("      fill %.2f fall %.1f spread %.1f crest %.1f echo %.0f ms %.3f rep %.2f length %.2f s sounding %.1f\n", t.fill, t.fall, t.spread, t.crest, t.echoMs, t.echo, t.repeats, t.length, t.seconds); }
}

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0); mr::Registry registry; mr::registerAll (registry); const auto dry = play (1, 5.0), other = play (12, 8.0); const auto began = std::chrono::steady_clock::now();
    // MatchTest --more: how often the right kind comes first over more rigs and other playing. A table, not a check.
    if (argc > 1 && std::string (argv[1]) == "--more")
    {
        struct More { const char* amp; const char* knob; float gain; const char* cab; int group; }; const More more[] { { "amp.black-panel-40", "volume", 3.0f, "cab.broad-410", 0 }, { "amp.high-headroom-100", "volumeb", 4.0f, "cab.head-412", 0 }, { "amp.class-a-30", "volumeb", 6.5f, "cab.mixed-212", 1 }, { "amp.wide-tweed", "volumeb", 7.0f, "cab.tweed-112", 1 }, { "amp.pictorial-80", "drive", 4.0f, "cab.slab-412", 2 }, { "amp.anniversary-lead", "gain", 6.5f, "cab.modern-412t", 2 }, { "amp.hot-british-100", "gain", 8.5f, "cab.weave-412m", 3 }, { "amp.striped-100", "gain", 7.0f, "cab.tall-412", 3 } }; const char* words[] { "clean", "edge", "crunch", "high gain", "drive", "fuzz" }; int first = 0, three = 0, near = 0, n = 0;
        for (const auto& m : more) for (unsigned seed : { 5u, 21u }) { const auto r = find (registry, render (registry, rigOf (registry, { { m.amp, { { m.knob, m.gain } } }, { m.cab, {} } }), play (seed, 7.0), 1.0), dry, Instrument::guitar); if (r.found.empty()) { std::printf ("%s: refused, %s\n", m.amp, explain (r.fault, r.faultInDry)); ++n; continue; } const int k = (int) r.found[0].kind; bool any = false; for (size_t i = 0; i < r.found.size() && i < 3; ++i) any |= (int) r.found[i].kind == m.group; first += k == m.group; three += any; near += k < 4 ? std::abs (k - m.group) <= 1 : m.group > 0; ++n; std::printf ("%-26s %-10s first %-10s echo %.0f\n", m.amp, words[m.group], words[k], r.target.echoMs); }
        std::printf ("right kind first %d, among the first three %d, first or a neighbour %d, of %d\n", first, three, near, n); return 0;
    }
    struct Case { const char* name; std::vector<Set> rig; std::vector<Kind> right; float echo; bool room; };
    const std::vector<Case> cases {
        { "clean, echo 380 ms", { { "amp.transistor-chorus-120", { { "volume", 1.5f } } }, { "cab.solid-212", {} }, { "delay.courtesy", { { "time", 380.0f }, { "mix", 35.0f }, { "feedback", 30.0f } } } }, { Kind::clean }, 380, false },
        { "crunch, other amp, room", { { "amp.master-lead-50", { { "gain", 7.0f } } }, { "cab.weave-412h", {} }, { "reverb.open-hall", { { "time", 3.0f }, { "level", 40.0f } } } }, { Kind::crunch, Kind::edge }, 0, true },
        { "high gain, other amp, echo 510 ms", { { "amp.saturation-100", { { "gain", 8.0f } } }, { "cab.slab-412", {} }, { "delay.clear", { { "time", 510.0f }, { "mix", 22.0f }, { "feedback", 35.0f } } } }, { Kind::highGain, Kind::fuzz }, 510, false } };
    Result last;
    for (const auto& c : cases)
    {
        std::printf ("-- %s\n", c.name); const auto t0 = std::chrono::steady_clock::now(); auto wanted = render (registry, rigOf (registry, c.rig), other, 1.5); auto r = find (registry, wanted, dry, Instrument::guitar); check (r.fault == Fault::none, "judged", (double) (int) r.fault); if (r.fault != Fault::none) { print (r.target); continue; }
        print (r.target); for (const auto& f : r.found) { std::printf ("   %-34s %.2f  %s\n", f.title.c_str(), f.distance, f.line.c_str()); print (f.tone); }
        check (r.found.size() >= 3 && r.found.size() <= 5, "three to five", (double) r.found.size()); check (! r.found.empty() && std::count (c.right.begin(), c.right.end(), r.found[0].kind) > 0, "the right kind of amp comes first", (double) (int) r.found[0].kind);
        check (c.echo > 0 ? std::abs (r.target.echoMs - c.echo) < 4.0f : r.target.echoMs == 0.0f, "echo time", r.target.echoMs, c.echo); bool has = false, room = false; for (const auto& b : r.found[0].rig.blocks) { has |= b.effectId.starts_with ("delay."); room |= b.effectId.starts_with ("reverb."); } check (has == (c.echo > 0), "an echo in the rig only when there is one"); check (room == c.room, "a room in the rig only when there is one");
        double lo = 99, hi = -99; for (const auto& f : r.found) { double p = 0; for (float v : f.heard[0]) p += v * v; const double d = 10 * std::log10 (p / (double) f.heard[0].size() + 1e-12); lo = std::min (lo, d); hi = std::max (hi, d); } check (hi - lo < 2.0, "before and after at one loudness", lo, hi); std::printf ("   %.1f s\n", std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count()); last = std::move (r);
    }
    // One step of undo brings the old rig back.
    if (! last.found.empty()) { mr::Engine e (registry); e.prepare (kRate, 256); auto old = rigOf (registry, cases[0].rig); old.name = "Mine"; e.load (old); e.load (last.found[0].rig, true); check (e.state().blocks.size() == last.found[0].rig.blocks.size() && e.canUndo(), "applied"); e.undo(); check (e.state().name == "Mine" && mr::toJson (e.state()) == mr::toJson (old), "one undo brings the old rig back"); std::string why; check (mr::rigFromJson (mr::toJson (last.found[0].rig), why).has_value(), "it is an ordinary rig that can be saved"); }

    const Sound silent { std::vector<float> (480000, 0.0f), std::vector<float> (480000, 0.0f) }; check (find (registry, silent, dry, Instrument::guitar).fault == Fault::silent, "silence is refused"); auto r = find (registry, dry, silent, Instrument::guitar); check (r.fault == Fault::silent && r.faultInDry, "a silent input is refused");
    check (analyse (play (3, 1.6)).fault == Fault::tooShort, "a short piece is refused"); check (analyse (Sound {}).fault == Fault::silent, "nothing at all is refused");
    { auto band = render (registry, rigOf (registry, cases[1].rig), other, 0.0); double p = 0; for (float v : band[0]) p += v * v; const float g = (float) (0.09 / std::sqrt (p / (double) band[0].size())); std::mt19937 rng (4); std::normal_distribution<float> noise; float last1 = 0; double ph = 0;
        for (size_t i = 0; i < band[0].size(); ++i) { const double beat = std::fmod ((double) i / kRate, 0.5), eighth = std::fmod ((double) i / kRate, 0.25); const float w = noise (rng), hat = (w - last1) * 0.05f * (float) std::exp (-eighth * 40.0), kick = 0.5f * (float) (std::sin (2 * 3.14159 * (50.0 * beat + 6.0 * (1 - std::exp (-beat * 30.0)))) * std::exp (-beat * 9.0)); last1 = w; ph += 2 * 3.14159 * 55.0 / kRate; const float bass = 0.12f * (float) std::sin (ph); for (auto& c : band) c[i] = c[i] * g + hat + kick + bass; }
        const auto t = analyse (band); print (t); check (t.fault == Fault::mix, "a band is refused"); }
    // Stopped in the middle: soon, and with nothing in hand.
    { Search s; s.start (registry, dry, dry, Instrument::guitar); std::this_thread::sleep_for (std::chrono::milliseconds (1500)); check (s.running() && s.progress() > 0, "progress", s.progress()); const auto t0 = std::chrono::steady_clock::now(); s.stop(); check (std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() < 2.0, "stops soon", std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count()); Result x; check (s.take (x) && x.fault == Fault::stopped && x.found.empty(), "stopped with nothing changed"); }
    std::printf ("%d failed, %.1f s\n", failed, std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count()); return failed != 0;
}
