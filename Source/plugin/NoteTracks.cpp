#include "NoteTracks.h"

#include <algorithm>
#include <cmath>

using namespace juce;
using K = mr::NoteEvent::Kind;

namespace song
{
var toVar (const NotePart& p)
{
    auto* o = new DynamicObject(); const var whole (o); o->setProperty ("layers", p.layers); o->setProperty ("frozen", p.frozen); o->setProperty ("instrument", p.instrument); Array<var> set, takes; for (const float x : p.settings) set.add (x); o->setProperty ("settings", set); if (p.resource.isNotEmpty()) o->setProperty ("resource", p.resource); o->setProperty ("render", p.render); o->setProperty ("renderAt", p.renderAt); o->setProperty ("renderLength", p.renderLength);
    for (const auto& t : p.takes)
    {
        auto* x = new DynamicObject(); x->setProperty ("name", t.name); x->setProperty ("on", t.on); Array<var> notes, controls;
        for (const auto& n : t.notes) notes.add (Array<var> { n.at, n.length, n.note, n.channel, n.strength }); for (const auto& c : t.controls) controls.add (Array<var> { c.at, (int) c.kind, c.note, c.channel, c.value });
        x->setProperty ("notes", notes); x->setProperty ("controls", controls); takes.add (var (x));
    }
    o->setProperty ("takes", takes); return whole;
}
NotePart partFrom (const var& v, int files)
{
    NotePart p; if (! v.isObject()) return p; p.is = true; p.layers = v["layers"]; p.frozen = v["frozen"]; p.instrument = v["instrument"].toString(); if (const auto* a = v["settings"].getArray()) for (const auto& x : *a) p.settings.push_back ((float) x); p.resource = v["resource"].toString();
    p.render = v["render"]; p.renderAt = jmax ((Frame) 0, (Frame) v["renderAt"]); p.renderLength = jmax ((Frame) 0, (Frame) v["renderLength"]); if (! isPositiveAndBelow (p.render, files) || p.renderLength <= 0) { p.render = -1; p.frozen = false; }
    if (const auto* a = v["takes"].getArray()) for (const auto& x : *a)
    {
        NoteTake t; t.name = x["name"].toString(); t.on = x["on"];
        if (const auto* b = x["notes"].getArray()) for (const auto& y : *b) if (y.size() >= 5) t.notes.push_back ({ jmax ((Frame) 0, (Frame) y[0]), jmax ((Frame) 1, (Frame) y[1]), jlimit (0, 127, (int) y[2]), jlimit (0, 15, (int) y[3]), jlimit (0.0f, 1.0f, (float) y[4]) });
        if (const auto* b = x["controls"].getArray()) for (const auto& y : *b) if (y.size() >= 5 && (int) y[1] >= (int) K::bend && (int) y[1] <= (int) K::keyTimbre && (int) y[1] != (int) K::allOff) t.controls.push_back ({ jmax ((Frame) 0, (Frame) y[0]), (K) (int) y[1], jlimit (0, 127, (int) y[2]), jlimit (0, 15, (int) y[3]), jlimit (-96.0f, 96.0f, (float) y[4]) });
        sort (t); p.takes.push_back (std::move (t));
    }
    return p;
}
void sort (NoteTake& t) { std::stable_sort (t.notes.begin(), t.notes.end(), [] (auto& a, auto& b) { return a.at < b.at; }); std::stable_sort (t.controls.begin(), t.controls.end(), [] (auto& a, auto& b) { return a.at < b.at; }); }
NoteTake takeFrom (const std::vector<Heard>& all, Frame end, Frame earlier)
{
    NoteTake t; std::array<int, 16 * 128> open; open.fill (-1); const auto place = [earlier] (Frame f) { return jmax ((Frame) 0, f - earlier); };
    const auto shut = [&] (int& k, Frame at) { if (k >= 0) { auto& n = t.notes[(size_t) k]; n.length = jmax ((Frame) 1, place (at) - n.at); k = -1; } };
    for (const auto& h : all)
    {
        const auto& e = h.e; auto& k = open[(size_t) ((e.channel & 15) * 128 + (e.note & 127))];
        if (e.kind == K::on) { shut (k, h.at); k = (int) t.notes.size(); t.notes.push_back ({ place (h.at), 1, e.note & 127, e.channel & 15, e.value }); } else if (e.kind == K::off) shut (k, h.at); else if (e.kind == K::allOff) for (auto& x : open) shut (x, h.at); else t.controls.push_back ({ place (h.at), e.kind, e.note & 127, e.channel & 15, e.value });
    }
    for (auto& x : open) shut (x, end); sort (t); return t;
}
void quantise (NoteTake& t, const std::vector<int>& which, double grid, float share)
{
    if (grid < 1.0) return; share = jlimit (0.0f, 1.0f, share); const auto one = [&] (Note& n) { const double to = std::round ((double) n.at / grid) * grid; n.at = jmax ((Frame) 0, (Frame) std::llround ((double) n.at + (to - (double) n.at) * share)); };
    if (which.empty()) for (auto& n : t.notes) one (n); else for (const int i : which) if (isPositiveAndBelow (i, (int) t.notes.size())) one (t.notes[(size_t) i]); sort (t);
}
} // namespace song

// In order of time; an off is never refused, there is room kept for it.
void NotePlayer::put (int to, Event e, int offset) noexcept
{
    auto& c = rawCount_[(size_t) to]; auto& q = raw_[(size_t) to]; if (c >= (e.kind == K::off || e.kind == K::allOff ? kRoom : kRoom - 400)) return; e.offset = offset; int i = c++; while (i > 0 && q[(size_t) (i - 1)].offset > offset) { q[(size_t) i] = q[(size_t) (i - 1)]; --i; } q[(size_t) i] = e;
}
void NotePlayer::control (int lane, int to, const song::Control& c, int offset) noexcept
{
    Event e; e.kind = c.kind; e.note = (unsigned char) c.note; e.channel = (unsigned char) c.channel; e.value = c.value; put (to, e, offset); used_[(size_t) lane][(size_t) c.kind] |= (unsigned short) (1 << c.channel); usedTo_[(size_t) lane] = to;
}
void NotePlayer::release (int lane, int offset) noexcept
{
    for (int k = 0; k < 128; ++k) if (auto& s = sound_[(size_t) lane][(size_t) k]; s.end >= 0) { Event e; e.kind = K::off; e.note = (unsigned char) k; e.channel = (unsigned char) s.channel; put (s.to, e, offset); s.end = -1; --holds_; }
    for (int k = (int) K::bend; k <= (int) K::timbre; ++k) if (auto& u = used_[(size_t) lane][(size_t) k]; u != 0) { for (int c = 0; c < 16; ++c) if (u & (1 << c)) { Event e; e.kind = (K) k; e.channel = (unsigned char) c; e.value = e.kind == K::timbre ? 0.5f : 0.0f; if (e.kind != K::keyPressure && e.kind != K::keyBend) put (usedTo_[(size_t) lane], e, offset); } u = 0; }
    next_[(size_t) lane] = -1;
}
void NotePlayer::run (int lane, const NoteLane& l, const void* version, song::Frame pos, int n, int offset) noexcept
{
    const int to = l.voice != nullptr ? lane + 1 : 0; auto& sounds = sound_[(size_t) lane]; if (! l.on) { release (lane, offset); return; }
    const auto first = [] (const auto& v, song::Frame at) { return std::lower_bound (v.begin(), v.end(), at, [] (const auto& x, song::Frame f) { return x.at < f; }); };
    if (next_[(size_t) lane] != pos)       // a jump, a loop or the start: let go, and put wheels and pedals where they are at this place
    {
        release (lane, offset); std::array<std::array<const song::Control*, 16>, 12> last {}; for (auto c = l.controls.begin(), e = first (l.controls, pos); c != e; ++c) if (c->kind != K::keyPressure && c->kind != K::keyBend && c->kind != K::keyTimbre) last[(size_t) c->kind][(size_t) c->channel] = &*c; for (const auto& row : last) for (const auto* c : row) if (c != nullptr && c->value != 0.0f) control (lane, to, *c, offset);
    }
    else if (version_[(size_t) lane] != version)      // the notes were changed meanwhile: what is gone ends now, what is longer goes on
        for (int k = 0; k < 128; ++k) if (auto& s = sounds[(size_t) k]; s.end >= 0)
        {
            song::Frame end = -1; for (const auto& x : l.notes) { if (x.at >= pos) break; if (x.note == k && x.end() > pos) end = jmax (end, x.end()); }
            if (end > pos && s.to == to) s.end = end; else { Event e; e.kind = K::off; e.note = (unsigned char) k; e.channel = (unsigned char) s.channel; put (s.to, e, offset); s.end = -1; --holds_; }
        }
    version_[(size_t) lane] = version; const auto end = pos + n; const auto off = [&] (int k, song::Frame at) { auto& s = sounds[(size_t) k]; Event e; e.kind = K::off; e.note = (unsigned char) k; e.channel = (unsigned char) s.channel; put (s.to, e, offset + (int) jlimit ((song::Frame) 0, (song::Frame) (n - 1), at - pos)); s.end = -1; --holds_; };
    for (int k = 0; k < 128; ++k) if (const auto e = sounds[(size_t) k].end; e >= 0 && e < end) off (k, e);
    for (auto c = first (l.controls, pos); c != l.controls.end() && c->at < end; ++c) control (lane, to, *c, offset + (int) (c->at - pos));
    for (auto x = first (l.notes, pos); x != l.notes.end() && x->at < end; ++x)
    {
        auto& s = sounds[(size_t) x->note]; if (s.end >= 0) off (x->note, x->at); if (rawCount_[(size_t) to] >= kRoom - 400) break; Event e; e.note = (unsigned char) x->note; e.channel = (unsigned char) x->channel; e.value = x->strength; put (to, e, offset + (int) (x->at - pos)); s = { x->end(), to, x->channel }; ++holds_; if (s.end < end) off (x->note, s.end);
    }
    next_[(size_t) lane] = end;
}
void NotePlayer::live (const Event& e, int to) noexcept
{
    const auto k = (size_t) (e.note & 127); if (wheelsTo_ != to) { for (const auto kind : { K::sustain, K::bend, K::modulation, K::pressure }) { Event x; x.kind = kind; x.value = 0.0f; put (wheelsTo_, x, e.offset); } wheelsTo_ = to; }
    if (e.kind == K::on) { if (down_[k].value > 0.0f) { Event x = e; x.kind = K::off; put (downTo_[k], x, e.offset); } else ++holds_; down_[k] = e; down_[k].value = jmax (0.001f, e.value); downTo_[k] = to; put (to, e, e.offset); }
    else if (e.kind == K::off) { if (down_[k].value > 0.0f) { put (downTo_[k], e, e.offset); down_[k].value = 0.0f; --holds_; } else put (to, e, e.offset); }      // one that went on before this player was asked
    else if (e.kind == K::allOff) { for (size_t i = 0; i < 128; ++i) if (down_[i].value > 0.0f) { down_[i].value = 0.0f; --holds_; } for (int t = 0; t < kTo; ++t) put (t, e, e.offset); for (auto& l : sound_) for (auto& s : l) if (s.end >= 0) { s.end = -1; --holds_; } }
    else put (to, e, e.offset);
}
// Two hands on one key, the player's and the song's: it is let go when both have let go.
void NotePlayer::finish() noexcept
{
    for (int t = 0; t < kTo; ++t)
    {
        auto& held = held_[(size_t) t]; int n = 0; for (int i = 0; i < rawCount_[(size_t) t]; ++i)
        {
            const auto& e = raw_[(size_t) t][(size_t) i]; auto& h = held[(size_t) (e.note & 127)]; if (e.kind == K::on) ++h; else if (e.kind == K::off) { if (h > 0 && --h > 0) continue; } else if (e.kind == K::allOff) held.fill (0); out_[(size_t) t][(size_t) n++] = e;
        }
        outCount_[(size_t) t] = n; rawCount_[(size_t) t] = 0;
    }
}
