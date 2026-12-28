#include "SongEdit.h"

using namespace juce;

namespace song
{
namespace
{
void sorted (std::vector<Clip>& c) { std::stable_sort (c.begin(), c.end(), [] (auto& a, auto& b) { return a.at < b.at; }); }
bool among (const std::vector<Where>& w, int t, int k) { return std::find (w.begin(), w.end(), Where { t, k }) != w.end(); }
std::vector<int> filesOf (const std::vector<Clip>& c) { std::vector<int> f; for (const auto& x : c) f.push_back (x.file); std::sort (f.begin(), f.end()); f.erase (std::unique (f.begin(), f.end()), f.end()); return f; }
const Clip* clipAt (const State& s, const Where& w) { return isPositiveAndBelow (w.track, kTracks) && isPositiveAndBelow (w.clip, (int) s.tracks[(size_t) w.track].clips.size()) ? &s.tracks[(size_t) w.track].clips[(size_t) w.clip] : nullptr; }
}

std::vector<Clip> cut (const Track& t, Frame from, Frame to)
{
    std::vector<Clip> out; if (to <= from) return out;
    for (auto c : t.clips)
    {
        if (c.end() <= from || c.at >= to) continue;
        if (c.at < from) { c.from += from - c.at; c.length -= from - c.at; c.at = from; c.fadeIn = 0; } if (c.end() > to) { c.length = to - c.at; c.fadeOut = 0; }
        out.push_back (c);
    }
    return out;
}
void clear (Track& t, Frame from, Frame to)
{
    if (to <= from) return; auto kept = cut (t, 0, from); for (auto& c : cut (t, to, std::numeric_limits<Frame>::max() / 2)) kept.push_back (c); sorted (kept); t.clips = std::move (kept);
}

int retake (Track& t, Frame from, Frame to, Clip fresh, const String& name, const String& nameOfOld, bool use)
{
    const auto old = cut (t, from, to); int k = -1; for (int i = 0; i < (int) t.choices.size(); ++i) if (t.choices[(size_t) i].from == from && t.choices[(size_t) i].to == to) k = i;
    if (k < 0 && old.empty()) { if (use) place (t, fresh); return -1; }
    if (k < 0) { t.choices.push_back ({ from, to, 0, { { nameOfOld, old } } }); k = (int) t.choices.size() - 1; }
    // One that ended early goes over into what was there before.
    Version v { name, {} }; for (auto& c : cut (t, from, fresh.at)) v.clips.push_back (c); v.clips.push_back (fresh); for (auto& c : cut (t, fresh.end(), to)) v.clips.push_back (c); t.choices[(size_t) k].versions.push_back (std::move (v));
    if (use) choose (t, k, (int) t.choices[(size_t) k].versions.size() - 1); return k;
}
void choose (Track& t, int choice, int version)
{
    if (! isPositiveAndBelow (choice, (int) t.choices.size())) return; auto& c = t.choices[(size_t) choice]; if (! isPositiveAndBelow (version, (int) c.versions.size()) || version == c.chosen) return;
    // What lies there now may have been trimmed or replaced since. Nothing of it is lost: the same take is kept as it is now, anything else becomes a take of its own.
    const auto now = cut (t, c.from, c.to); if (isPositiveAndBelow (c.chosen, (int) c.versions.size())) if (auto& was = c.versions[(size_t) c.chosen]; ! (was.clips == now))
    {
        bool known = now.empty(); for (const auto& v : c.versions) known = known || v.clips == now;
        if (filesOf (now) == filesOf (was.clips)) was.clips = now; else if (! known) c.versions.push_back ({ "Before this", now });
    }
    clear (t, c.from, c.to); for (const auto& x : c.versions[(size_t) version].clips) t.clips.push_back (x); sorted (t.clips); c.chosen = version;
}
void keepOnly (Track& t, int k) { if (isPositiveAndBelow (k, (int) t.choices.size())) t.choices.erase (t.choices.begin() + k); }
int choiceAt (const Track& t, Frame at)
{
    int k = -1; for (int i = 0; i < (int) t.choices.size(); ++i) if (const auto& c = t.choices[(size_t) i]; at >= c.from && at < c.to && (k < 0 || c.to - c.from <= t.choices[(size_t) k].to - t.choices[(size_t) k].from)) k = i; return k;
}

bool fits (const State& s, const std::vector<Where>& w, Frame by, int tracks, bool copy)
{
    for (const auto& x : w)
    {
        const auto* c = clipAt (s, x); const int to = x.track + tracks; if (c == nullptr) continue; if (! isPositiveAndBelow (to, kTracks) || s.tracks[(size_t) to].notes.is || c->at + by < 0) return false;
        const auto& others = s.tracks[(size_t) to].clips; for (int k = 0; k < (int) others.size(); ++k) if ((copy || ! among (w, to, k)) && others[(size_t) k].at < c->end() + by && others[(size_t) k].end() > c->at + by) return false;
    }
    return true;
}
std::optional<Frame> nearest (const State& s, const std::vector<Where>& w, Frame by, int tracks, bool copy)
{
    if (fits (s, w, by, tracks, copy)) return by; std::vector<Frame> ways;
    for (const auto& x : w) if (const auto* c = clipAt (s, x)) { ways.push_back (-c->at); if (const int to = x.track + tracks; isPositiveAndBelow (to, kTracks)) for (const auto& o : s.tracks[(size_t) to].clips) { ways.push_back (o.end() - c->at); ways.push_back (o.at - c->end()); } }
    std::sort (ways.begin(), ways.end(), [by] (Frame a, Frame b) { return std::abs (a - by) < std::abs (b - by); }); for (const auto x : ways) if (fits (s, w, x, tracks, copy)) return x; return {};
}
std::vector<Where> move (State& s, const std::vector<Where>& w, Frame by, int tracks, bool copy)
{
    std::vector<std::pair<int, Clip>> held; std::vector<std::pair<int, Choice>> gone; for (const auto& x : w) if (const auto* c = clipAt (s, x); c != nullptr && isPositiveAndBelow (x.track + tracks, kTracks)) held.push_back ({ x.track + tracks, *c });
    // The other takes of a place go with the one that is heard, when all of it goes.
    if (! copy) for (int t = 0; t < kTracks; ++t)
    {
        auto& tr = s.tracks[(size_t) t]; const auto goes = [&] (const Choice& c)
        {
            bool any = false; for (int k = 0; k < (int) tr.clips.size(); ++k) if (const auto& x = tr.clips[(size_t) k]; x.at < c.to && x.end() > c.from) { if (! among (w, t, k) || x.at < c.from || x.end() > c.to) return false; any = true; } return any && c.from + by >= 0 && isPositiveAndBelow (t + tracks, kTracks);
        };
        std::vector<Choice> stay; for (auto& c : tr.choices) { if (! goes (c)) { stay.push_back (std::move (c)); continue; } c.from += by; c.to += by; for (auto& v : c.versions) for (auto& x : v.clips) x.at += by; gone.push_back ({ t + tracks, std::move (c) }); } tr.choices = std::move (stay);
    }
    if (! copy) for (int t = 0; t < kTracks; ++t) { auto& c = s.tracks[(size_t) t].clips; for (int k = (int) c.size(); --k >= 0;) if (among (w, t, k)) c.erase (c.begin() + k); }
    for (auto& [t, c] : gone) s.tracks[(size_t) t].choices.push_back (std::move (c)); for (auto& [t, c] : held) { c.at += by; s.tracks[(size_t) t].clips.push_back (c); } for (auto& t : s.tracks) sorted (t.clips);
    std::vector<Where> now; for (const auto& [t, c] : held) for (int k = 0; k < (int) s.tracks[(size_t) t].clips.size(); ++k) if (s.tracks[(size_t) t].clips[(size_t) k] == c && ! among (now, t, k)) { now.push_back ({ t, k }); break; } return now;
}
Frame room (const Track& t, Frame at, Frame length)
{
    const auto free = [&] (Frame f) { if (f < 0) return false; for (const auto& c : t.clips) if (c.at < f + length && c.end() > f) return false; return true; };
    if (free (at)) return at; std::vector<Frame> ways { 0 }; for (const auto& c : t.clips) { ways.push_back (c.end()); ways.push_back (c.at - length); } std::sort (ways.begin(), ways.end(), [at] (Frame a, Frame b) { return std::abs (a - at) < std::abs (b - at); }); for (const auto f : ways) if (free (f)) return f; return at;
}
std::pair<Frame, Frame> between (const Track& t, int clip)
{
    std::pair<Frame, Frame> r { 0, std::numeric_limits<Frame>::max() / 2 }; if (! isPositiveAndBelow (clip, (int) t.clips.size())) return r; const auto& c = t.clips[(size_t) clip];
    for (int k = 0; k < (int) t.clips.size(); ++k) if (k != clip) { const auto& o = t.clips[(size_t) k]; if (o.at < c.at) r.first = jmax (r.first, o.end()); else r.second = jmin (r.second, o.at); } return r;
}
bool joined (const Clip& a, const Clip& b) { return a.file == b.file && a.end() == b.at && a.from + a.length == b.from && a.gainDb == b.gainDb; }
} // namespace song
