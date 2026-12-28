#include "Keys.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace keys
{
// ==== settings ============================================================================
void Setup::tidy() noexcept
{
    const auto in = [] (auto& v, auto lo, auto hi, auto otherwise) { if (! (v >= lo && v <= hi)) v = v < lo ? lo : v > hi ? hi : otherwise; };
    in (channel, 0, 16, 0); in (transpose, -48, 48, 0); in (touch, Touch::light, Touch::fixed, Touch::played); in (bend, 0.0f, 48.0f, 2.0f); in (zone, Zone::asked, Zone::both, Zone::asked); in (members, 1, 15, 15); in (memberBend, 1.0f, 96.0f, 48.0f);
    in (base, 0, 112, 60); in (strength, 1, 127, 100); in (play, Play::off, Play::steps, Play::off); in (rate, 0, kRates - 1, 5); in (gate, 0.05f, 1.0f, 0.5f); in (swing, 0.5f, 0.75f, 0.5f); in (way, Way::up, Way::chord, Way::up); in (octaves, 1, 4, 1);
    in (count, 1, kSteps, kSteps); in (root, 0, 127, 48); for (auto& x : step) { in (x.note, -36, 36, 0); in (x.strength, 0.05f, 1.0f, 0.8f); }
    in (stringInput, 0, 1, 0); in (stringRange, 0, 2, 0); in (stringShift, -36, 36, 0); in (sure, 0.70f, 0.99f, 0.90f);
}

std::string toText (const Setup& s)
{
    std::ostringstream o; o.imbue (std::locale::classic()); o.precision (9);
    o << "channel=" << s.channel << " transpose=" << s.transpose << " touch=" << (int) s.touch << " pedalReversed=" << s.pedalReversed << " bend=" << s.bend << " zone=" << (int) s.zone << " members=" << s.members << " memberBend=" << s.memberBend
      << " base=" << s.base << " strength=" << s.strength << " byPlace=" << s.byPlace
      << " play=" << (int) s.play << " hold=" << s.hold << " rate=" << s.rate << " gate=" << s.gate << " swing=" << s.swing << " way=" << (int) s.way << " octaves=" << s.octaves << " count=" << s.count << " root=" << s.root << " takeKeys=" << s.takeKeys
      << " string=" << s.string << " stringInput=" << s.stringInput << " stringRange=" << s.stringRange << " stringShift=" << s.stringShift << " stringBend=" << s.stringBend << " sure=" << s.sure << " step=";
    for (size_t i = 0; i < s.step.size(); ++i) o << (i > 0 ? "/" : "") << s.step[i].on << ',' << s.step[i].tie << ',' << s.step[i].note << ',' << s.step[i].strength;
    return o.str();
}

Setup fromText (const std::string& text)
{
    Setup s; std::istringstream all (text); std::string word;
    while (all >> word)
    {
        const auto cut = word.find ('='); if (cut == std::string::npos) continue; const auto name = word.substr (0, cut), rest = word.substr (cut + 1); std::istringstream in (rest); in.imbue (std::locale::classic()); double v = 0.0;
        if (name == "step") { size_t i = 0; std::string one; while (i < s.step.size() && std::getline (in, one, '/')) { std::istringstream each (one); each.imbue (std::locale::classic()); Step x; char c = 0; int on = 1, tie = 0; if (each >> on >> c >> tie >> c >> x.note >> c >> x.strength) { x.on = on != 0; x.tie = tie != 0; s.step[i] = x; } ++i; } continue; }
        if (! (in >> v) || ! std::isfinite (v)) continue; const int whole = (int) std::clamp (v, -1.0e6, 1.0e6); const float part = (float) v; const bool yes = v != 0.0;
        if (name == "channel") s.channel = whole; else if (name == "transpose") s.transpose = whole; else if (name == "touch") s.touch = (Touch) whole; else if (name == "pedalReversed") s.pedalReversed = yes; else if (name == "bend") s.bend = part; else if (name == "zone") s.zone = (Zone) whole; else if (name == "members") s.members = whole; else if (name == "memberBend") s.memberBend = part;
        else if (name == "base") s.base = whole; else if (name == "strength") s.strength = whole; else if (name == "byPlace") s.byPlace = yes;
        else if (name == "play") s.play = (Play) whole; else if (name == "hold") s.hold = yes; else if (name == "rate") s.rate = whole; else if (name == "gate") s.gate = part; else if (name == "swing") s.swing = part; else if (name == "way") s.way = (Way) whole; else if (name == "octaves") s.octaves = whole; else if (name == "count") s.count = whole; else if (name == "root") s.root = whole; else if (name == "takeKeys") s.takeKeys = yes;
        else if (name == "string") s.string = yes; else if (name == "stringInput") s.stringInput = whole; else if (name == "stringRange") s.stringRange = whole; else if (name == "stringShift") s.stringShift = whole; else if (name == "stringBend") s.stringBend = yes; else if (name == "sure") s.sure = part;
    }
    s.tidy(); return s;      // run is left out on purpose: nothing plays by itself when a project is opened
}

// ==== the audio thread: what comes in =======================================================
namespace
{
constexpr int kString = 18, kSpare = 160;                         // kSpare: room that only an off may use
constexpr unsigned kMidi = 0xffffu;
unsigned bitOf (From f) noexcept { return f == From::midi ? kMidi : 1u << (15 + (int) f); }
bool moves (Kind k) noexcept { return k != Kind::on && k != Kind::off && k != Kind::allOff; }
}

void Router::prepare (double sampleRate)
{
    fs_ = sampleRate; ear_.prepare (fs_); inCount_ = inNext_ = outCount_ = takeCount_ = 0; sounding_.fill (0); own_.fill (0); channelOf_.fill (0); takenOn_.fill (0);
    for (auto& c : ch_) { c = {}; c.given.fill (-1); } silence_ = false; pedals_ = 0; pedalDown_ = false; pedalSent_ = 0.0f; heldCount_ = 0; for (auto& m : made_) m = {};
    runs_ = rests_ = inTime_ = false; wasPlaying_ = true; free_ = expected_ = origin_ = 0.0; ticked_ = -1.0e9; for (auto& d : down_) d.store (0); shown_.store (-1); zones();
}

// What is read from MIDI goes by the new settings at once; the rest waits for its place in the stretch.
void Router::set (const Setup& s) noexcept
{
    next_ = s; next_.tidy(); fresh_ = true; const bool other = s_.zone != next_.zone || s_.members != next_.members;
    s_.channel = next_.channel; s_.transpose = next_.transpose; s_.touch = next_.touch; s_.strength = next_.strength; s_.pedalReversed = next_.pedalReversed; s_.bend = next_.bend; s_.memberBend = next_.memberBend; s_.zone = next_.zone; s_.members = next_.members;
    if (other) { if (s_.zone == Zone::asked) lower_ = upper_ = 0; zones(); }
}

void Router::zones() noexcept
{
    if (s_.zone != Zone::asked) { const int n = s_.zone == Zone::off ? 0 : s_.zone == Zone::both ? std::min (s_.members, 7) : s_.members; lower_ = s_.zone == Zone::lower || s_.zone == Zone::both ? n : 0; upper_ = s_.zone == Zone::upper || s_.zone == Zone::both ? n : 0; }
    zoneShown_.store (lower_ + 16 * upper_, std::memory_order_relaxed);
}
bool Router::member (int c) const noexcept { return (c >= 1 && c <= lower_) || (c <= 14 && c >= 15 - upper_); }

float Router::touched (float v) const noexcept
{
    switch (s_.touch) { case Touch::light: return std::pow (v, 0.6f); case Touch::heavy: return std::pow (v, 1.7f); case Touch::fixed: return (float) s_.strength / 127.0f; case Touch::played: break; }
    return v;
}

// In order of time; what comes at the same moment stays in the order in which it came.
void Router::put (const Event& e, int owner) noexcept
{
    const bool end = e.kind == Kind::off || e.kind == Kind::allOff || (e.kind == Kind::sustain && e.value < 0.5f);
    // A wheel that moves faster than anybody hears: only the last place counts.
    if (moves (e.kind)) for (int i = inCount_, back = 0; --i >= inNext_ && back < 12; ++back) { auto& x = in_[(size_t) i]; if (x.owner != owner || (x.e.kind != e.kind && ! moves (x.e.kind))) break; if (x.e.kind == e.kind && x.e.note == e.note && x.e.channel == e.channel) { if (e.offset - x.e.offset < 16 && e.kind != Kind::sustain) { x.e.value = e.value; return; } break; } }
    if (inCount_ >= (int) in_.size() - (end ? 0 : kSpare)) { lost_.fetch_add (1, std::memory_order_relaxed); return; }
    int i = inCount_++; while (i > inNext_ && in_[(size_t) (i - 1)].e.offset > e.offset) { in_[(size_t) i] = in_[(size_t) (i - 1)]; --i; } in_[(size_t) i] = { e, owner };
}
void Router::put (Kind k, int note, float value, int channel, int offset, int owner) noexcept
{
    Event e; e.kind = k; e.note = (unsigned char) std::clamp (note, 0, 127); e.channel = (unsigned char) (channel & 15); e.value = value; e.offset = offset; put (e, owner);
}
void Router::add (const Event& e, From from) noexcept
{
    if (from == From::midi) { put (e, e.channel & 15); if (e.kind == Kind::allOff) for (int c = 0; c < 16; ++c) if (c != (e.channel & 15)) put (Kind::allOff, 0, 0.0f, c, e.offset, c); return; }
    put (e, 15 + (int) from);
}

// Every key that this channel holds, or the last one it held: its sound may still ring.
template <typename Fn> void Router::eachOf (int c, Fn&& fn) const noexcept
{
    const auto& ch = ch_[(size_t) c]; bool any = false; for (const auto g : ch.given) if (g >= 0) { fn ((int) g); any = true; } if (! any && ch.last >= 0) fn (ch.last);
}

void Router::midi (const unsigned char* d, int bytes, int at) noexcept
{
    if (bytes < 2 || d[0] < 0x80 || d[0] >= 0xf0) return;
    const int kind = d[0] & 0xf0, c = d[0] & 15, a = d[1] & 127, b = bytes > 2 ? d[2] & 127 : 0; auto& ch = ch_[(size_t) c]; const float v = (float) b / 127.0f; const bool mpe = lower_ + upper_ > 0, one = member (c);
    // The zones are asked for on channel 1 or 16, whichever channel is chosen.
    if (! mpe && s_.channel > 0 && c + 1 != s_.channel && ! (kind == 0xb0 && (a == 100 || a == 101 || a == 6) && (c == 0 || c == 15))) { if (! (kind == 0x80 || (kind == 0x90 && b == 0)) || ch.given[(size_t) a] < 0) return; }
    switch (kind)
    {
        case 0x90: case 0x80:
        {
            auto& given = ch.given[(size_t) a];
            if (kind == 0x80 || b == 0) { if (given < 0) return; put (Kind::off, given, v, c, at, c); ch.last = given; given = -1; return; }
            const int note = a + s_.transpose; if (note < 0 || note > 127) return; if (given >= 0 && given != note) put (Kind::off, given, 0.0f, c, at, c); given = (signed char) note; put (Kind::on, note, touched (v), c, at, c);
            if (one) { if (ch.bend != 0.0f) put (Kind::keyBend, note, ch.bend, c, at, c); if (ch.timbre != 0.5f) put (Kind::keyTimbre, note, ch.timbre, c, at, c); if (ch.press > 0.0f) put (Kind::keyPressure, note, ch.press, c, at, c); }
            return;
        }
        case 0xa0: if (const int g = ch.given[(size_t) a]; g >= 0) put (Kind::keyPressure, g, v, c, at, c); return;
        case 0xd0: { const float p = (float) a / 127.0f; if (one) { ch.press = p; eachOf (c, [&] (int n) { put (Kind::keyPressure, n, p, c, at, c); }); } else put (Kind::pressure, 0, p, c, at, c); return; }
        case 0xe0:
        {
            const int w = (b << 7 | a) - 8192; const float range = ch.range >= 0.0f ? ch.range : one ? s_.memberBend : s_.bend; ch.bend = range * (float) w / (w > 0 ? 8191.0f : 8192.0f);
            if (one) eachOf (c, [&] (int n) { put (Kind::keyBend, n, ch.bend, c, at, c); }); else put (Kind::bend, 0, ch.bend, c, at, c); return;
        }
        case 0xb0: break;
        default: return;
    }
    switch (a)
    {
        case 1: put (Kind::modulation, 0, v, c, at, c); return;
        case 2: put (Kind::breath, 0, v, c, at, c); return;
        case 64: put (Kind::sustain, 0, s_.pedalReversed ? 1.0f - v : v, c, at, c); return;
        case 74: { const float t = b == 64 ? 0.5f : v; if (one) { ch.timbre = t; eachOf (c, [&] (int n) { put (Kind::keyTimbre, n, t, c, at, c); }); } else put (Kind::timbre, 0, t, c, at, c); return; }
        case 98: case 99: ch.msb = ch.lsb = 127; return;      // another kind of number follows: not ours
        case 100: ch.lsb = b; return; case 101: ch.msb = b; return;
        case 6: case 38:
            if (ch.msb != 0) return;
            if (ch.lsb == 0) { const float old = ch.range >= 0.0f ? ch.range : 0.0f, range = std::clamp (a == 6 ? (float) b : std::floor (old) + 0.01f * (float) b, 0.0f, 96.0f); if (one) { for (int k = 1; k < 15; ++k) if (member (k) && (k <= lower_) == (c <= lower_)) ch_[(size_t) k].range = range; } else ch.range = range; }
            else if (ch.lsb == 6 && a == 6 && s_.zone == Zone::asked && (c == 0 || c == 15)) { const int n = std::min (b, 15); if (c == 0) { lower_ = n; upper_ = std::min (upper_, std::max (0, 14 - n)); } else { upper_ = n; lower_ = std::min (lower_, std::max (0, 14 - n)); } for (int k = 1; k < 15; ++k) ch_[(size_t) k].range = -1.0f; zones(); }
            return;
        case 121: put (Kind::bend, 0, 0.0f, c, at, c); put (Kind::modulation, 0, 0.0f, c, at, c); put (Kind::pressure, 0, 0.0f, c, at, c); put (Kind::breath, 0, 0.0f, c, at, c); put (Kind::timbre, 0, 0.5f, c, at, c); put (Kind::sustain, 0, 0.0f, c, at, c); ch.bend = ch.press = 0.0f; ch.timbre = 0.5f; return;
        case 120: case 123: ch.given.fill (-1); if (! one && mpe) { for (int k = 1; k < 15; ++k) if (member (k) && (k <= lower_) == (c == 0)) { ch_[(size_t) k].given.fill (-1); put (Kind::allOff, 0, 0.0f, k, at, k); } } put (Kind::allOff, 0, 0.0f, c, at, c); return;
        default: return;
    }
}

// ==== who holds what ========================================================================
void Router::emit (Kind k, int note, float value, int channel, int t) noexcept
{
    auto& s = sounding_[(size_t) note]; auto& d = down_[(size_t) note / 64]; const uint64_t bit = (uint64_t) 1 << (note % 64);
    if (k == Kind::on) { if (s > 0) emit (Kind::off, note, 0.0f, channelOf_[(size_t) note], t); if (outCount_ >= kRoom - kSpare) { lost_.fetch_add (1, std::memory_order_relaxed); return; } s = 1; channelOf_[(size_t) note] = (unsigned char) channel; d.fetch_or (bit, std::memory_order_relaxed); }
    else if (k == Kind::off) { if (s == 0) return; s = 0; channel = channelOf_[(size_t) note]; d.fetch_and (~bit, std::memory_order_relaxed); }
    else if (k != Kind::allOff && outCount_ >= kRoom - kSpare - 32) { lost_.fetch_add (1, std::memory_order_relaxed); return; }
    if (outCount_ >= kRoom) { lost_.fetch_add (1, std::memory_order_relaxed); return; }
    auto& e = out_[(size_t) outCount_++]; e.kind = k; e.note = (unsigned char) note; e.channel = (unsigned char) channel; e.value = value; e.offset = t;
}
void Router::take (Kind k, int note, float value, int channel, int t) noexcept
{
    auto& on = takenOn_[(size_t) note]; if (k == Kind::on) { if (on != 0) take (Kind::off, note, 0.0f, channel, t); } else if (k == Kind::off && on == 0) return;
    if (takeCount_ >= kRoom - (k == Kind::off || k == Kind::allOff ? 0 : kSpare)) return; if (k == Kind::on) on = 1; else if (k == Kind::off) on = 0; else if (k == Kind::allOff) takenOn_.fill (0);
    auto& e = takes_[(size_t) takeCount_++]; e.kind = k; e.note = (unsigned char) note; e.channel = (unsigned char) channel; e.value = value; e.offset = t;
}

void Router::handle (const In& in, int t) noexcept
{
    const auto& e = in.e; const int n = e.note & 127; const unsigned bit = 1u << in.owner; auto& own = own_[(size_t) n];
    switch (e.kind)
    {
        case Kind::on: own |= bit; take (Kind::on, n, e.value, e.channel, t); strike (n, e.value, e.channel, t); return;
        case Kind::off: if ((own & bit) == 0) return; own &= ~bit; if (own == 0) { take (Kind::off, n, e.value, e.channel, t); release (n, e.value, t); } return;
        case Kind::allOff:
        {
            forget (bit, t); bool any = heldCount_ > 0 || pedals_ != 0; for (const auto s : sounding_) any = any || s > 0;
            if (! any) { emit (Kind::allOff, 0, 0.0f, e.channel, t); take (Kind::allOff, 0, 0.0f, e.channel, t); } return;      // nobody plays: whatever still sounds has lost its key
        }
        case Kind::sustain: if (e.value >= 0.5f) pedals_ |= bit; else pedals_ &= ~bit; take (Kind::sustain, 0, (pedals_ & ~bit) != 0 ? 1.0f : e.value, e.channel, t); pedal ((pedals_ & ~bit) != 0 ? 1.0f : e.value, t); return;
        case Kind::keyBend: case Kind::keyTimbre: case Kind::keyPressure: if (own != 0 && (own & bit) == 0) return; take (e.kind, n, e.value, e.channel, t); if (! makes() || sounding_[(size_t) n] > 0) emit (e.kind, n, e.value, e.channel, t); return;
        case Kind::bend: case Kind::pressure: case Kind::modulation: case Kind::breath: case Kind::timbre: take (e.kind, 0, e.value, e.channel, t); emit (e.kind, 0, e.value, e.channel, t); return;
    }
}

void Router::strike (int note, float hard, int channel, int t) noexcept
{
    bool any = false; for (int i = 0; i < heldCount_; ++i) any = any || held_[(size_t) i].down;
    if (! any && heldCount_ > 0) dropHeld (t, true);              // what was held on to makes way for what is struck now
    for (int i = 0; i < heldCount_; ++i) if (held_[(size_t) i].note == note) { std::move (held_.begin() + i + 1, held_.begin() + heldCount_, held_.begin() + i); --heldCount_; break; }
    if (heldCount_ == (int) held_.size()) { if (! makes()) emit (Kind::off, held_[0].note, 0.0f, held_[0].channel, t); std::move (held_.begin() + 1, held_.end(), held_.begin()); --heldCount_; }
    held_[(size_t) heldCount_++] = { note, hard, true, (unsigned char) channel }; key_ = note; keyHard_ = hard; keyChannel_ = (unsigned char) channel;
    if (! makes()) emit (Kind::on, note, hard, channel, t); else rests_ = false; update (t);
}

void Router::release (int note, float hard, int t) noexcept
{
    for (int i = 0; i < heldCount_; ++i) if (held_[(size_t) i].note == note)
    {
        held_[(size_t) i].down = false; if (keeps()) return;
        const int channel = held_[(size_t) i].channel; std::move (held_.begin() + i + 1, held_.begin() + heldCount_, held_.begin() + i); --heldCount_; if (! makes()) emit (Kind::off, note, hard, channel, t); break;
    }
    update (t);
}

void Router::dropHeld (int t, bool all) noexcept
{
    int n = 0; for (int i = 0; i < heldCount_; ++i) { const auto h = held_[(size_t) i]; if (h.down && ! all) held_[(size_t) n++] = h; else if (! makes()) emit (Kind::off, h.note, 0.0f, h.channel, t); } heldCount_ = n;
}

void Router::forget (unsigned owners, int t) noexcept
{
    for (int n = 0; n < 128; ++n) if (auto& own = own_[(size_t) n]; (own & owners) != 0) { own &= ~owners; if (own == 0) { take (Kind::off, n, 0.0f, 0, t); release (n, 0.0f, t); } }
    if ((pedals_ & owners) != 0) { pedals_ &= ~owners; if (pedals_ == 0) { take (Kind::sustain, 0, 0.0f, 0, t); pedal (0.0f, t); } }
}

// While notes are made of the keys, a pedal keeps the keys and does not blur what is made of them.
void Router::pedal (float value, int t) noexcept
{
    pedalDown_ = pedals_ != 0; if (makes()) { if (! keeps()) dropHeld (t, false); update (t); return; }
    if (value != pedalSent_) { pedalSent_ = value; emit (Kind::sustain, 0, value, 0, t); }
}

void Router::quiet (int t) noexcept
{
    runs_ = false; shown_.store (-1, std::memory_order_relaxed); for (auto& m : made_) m = {}; heldCount_ = 0; own_.fill (0); pedals_ = 0; pedalDown_ = false; pedalSent_ = 0.0f;
    for (auto& c : ch_) { c.given.fill (-1); c.bend = c.press = 0.0f; c.timbre = 0.5f; c.last = -1; }
    for (int n = 0; n < 128; ++n) emit (Kind::off, n, 0.0f, 0, t);
    for (const Kind k : { Kind::sustain, Kind::bend, Kind::modulation, Kind::breath, Kind::pressure }) { emit (k, 0, 0.0f, 0, t); take (k, 0, 0.0f, 0, t); } emit (Kind::timbre, 0, 0.5f, 0, t); emit (Kind::allOff, 0, 0.0f, 0, t); take (Kind::allOff, 0, 0.0f, 0, t);
}

void Router::apply (int t) noexcept
{
    const auto old = s_; s_ = next_; fresh_ = false; const bool was = old.play != Play::off, is = makes();
    if (old.string && ! s_.string) { forget (1u << kString, t); ear_.reset(); } if (! old.string && s_.string) ear_.reset();
    if (old.stringInput != s_.stringInput) ear_.reset(); if (old.stringRange != s_.stringRange || old.sure != s_.sure || old.stringBend != s_.stringBend || ! old.string) ear_.set ((StringEar::Range) s_.stringRange, s_.sure, s_.stringBend);
    if (runs_ && old.play != s_.play) stop (t);
    if (! was && is)
    {
        for (int i = 0; i < heldCount_; ++i) emit (Kind::off, held_[(size_t) i].note, 0.0f, held_[(size_t) i].channel, t);
        if (pedalSent_ != 0.0f) { pedalSent_ = 0.0f; emit (Kind::sustain, 0, 0.0f, 0, t); }
    }
    if (was && ! is)
    {
        dropHeld (t, false); for (int i = 0; i < heldCount_; ++i) { const auto& h = held_[(size_t) i]; emit (Kind::on, h.note, h.hard, h.channel, t); } if (pedals_ != 0) pedal (1.0f, t);
    }
    else if (! keeps()) dropHeld (t, false);
    if (runs_ && (old.rate != s_.rate || old.swing != s_.swing)) { k_ = nextFrom (now (t)); if (! inTime_ && old.rate != s_.rate) { origin_ = now (t); k_ = 0; } }
    if (heldCount_ == 0 && ! old.run && s_.run) { key_ = s_.root; keyHard_ = 0.8f; } if (old.root != s_.root && heldCount_ == 0) key_ = s_.root;
    update (t);
}

// ==== the beat ==============================================================================
long long Router::nextFrom (double ppq) const noexcept { auto k = (long long) std::floor ((ppq - origin_) / length()) - 1; while (timeOf (k) < ppq - 1.0e-7) ++k; return k; }

void Router::update (int t) noexcept
{
    const bool wanted = wants() && ! rests_; if (wanted && ! runs_) start (t); else if (! wanted && runs_) stop (t);
}
// Into the beat that is there. Up to half a step late the note is still meant for the step before, and comes at once.
void Router::start (int t) noexcept
{
    runs_ = true; place_ = 0; const double here = now (t); if (! inTime_) { origin_ = here; k_ = 0; return; }
    origin_ = 0.0; k_ = nextFrom (here); if (here - timeOf (k_ - 1) < 0.5 * length()) --k_;
}
void Router::stop (int t) noexcept { runs_ = false; endSounds (t, false); shown_.store (-1, std::memory_order_relaxed); }

void Router::endSounds (int t, bool onlyTied) noexcept { for (auto& m : made_) if (m.note >= 0 && (m.tied || ! onlyTied)) { const int n = m.note, c = m.channel; m = {}; emit (Kind::off, n, 0.0f, c, t); } }

void Router::sound (int note, float hard, int channel, double samples, bool tied, int t) noexcept
{
    if (note < 0 || note > 127) return; Sound* free = nullptr; for (auto& m : made_) { if (m.note == note) { emit (Kind::off, note, 0.0f, channel, t); m = {}; } if (m.note < 0 && free == nullptr) free = &m; } if (free == nullptr) return;
    emit (Kind::on, note, std::clamp (hard, 0.02f, 1.0f), channel, t); if (sounding_[(size_t) note] > 0) *free = { note, (double) t + std::max (1.0, samples), tied, (unsigned char) channel };
}

void Router::tick (int t) noexcept
{
    const auto k = k_++; ticked_ = t; const double whole = length() / each_, lasts = whole * (double) s_.gate; const bool legato = s_.gate >= 0.995f;
    // The next note begins before the last one ends, so that an instrument with one voice can slide.
    const auto finish = [&] { for (auto& m : made_) if (m.note >= 0 && m.tied && m.left < (double) t) { const int n = m.note, c = m.channel; m = {}; emit (Kind::off, n, 0.0f, c, t); } };
    for (auto& m : made_) if (m.tied) m.left = -1.0;
    if (s_.play == Play::steps)
    {
        const int i = (int) (((k % s_.count) + s_.count) % s_.count); const auto& x = s_.step[(size_t) i]; shown_.store (i, std::memory_order_relaxed); if (! x.on) { finish(); return; }
        const int note = key_ + x.note; for (auto& m : made_) if (m.note == note && m.tied) { m.tied = x.tie || legato; m.left = (double) t + lasts; finish(); return; }
        sound (note, x.strength * keyHard_ / 0.8f, keyChannel_, lasts, x.tie || legato, t); finish(); return;
    }
    if (heldCount_ == 0) { finish(); return; }
    std::array<Held, 32> all; std::copy_n (held_.begin(), (size_t) heldCount_, all.begin()); if (s_.way != Way::played) std::sort (all.begin(), all.begin() + heldCount_, [] (const Held& a, const Held& b) { return a.note < b.note; });
    const int n = heldCount_ * s_.octaves; if (s_.way == Way::chord) { const int up = 12 * (place_++ % s_.octaves); for (int i = 0; i < heldCount_; ++i) sound (all[(size_t) i].note + up, all[(size_t) i].hard, all[(size_t) i].channel, lasts, legato, t); shown_.store (0, std::memory_order_relaxed); finish(); return; }
    int at = 0; if (s_.way == Way::random) { dice_ = dice_ * 1664525u + 1013904223u; at = (int) ((dice_ >> 8) % (uint32_t) n); if (n > 1 && at == place_) at = (at + 1) % n; place_ = at; }
    else if (s_.way == Way::upDown) { const int round = std::max (1, 2 * n - 2); at = place_++ % round; if (at >= n) at = round - at; } else { at = place_++ % n; if (s_.way == Way::down) at = n - 1 - at; }
    const auto& h = all[(size_t) (at % heldCount_)]; shown_.store (at, std::memory_order_relaxed); sound (h.note + 12 * (at / heldCount_), h.hard, h.channel, lasts, legato, t); finish();
}

void Router::advance (int from, int to) noexcept
{
    for (int guard = 0; guard < 4096; ++guard)
    {
        double end = 1.0e18; Sound* first = nullptr; for (auto& m : made_) if (m.note >= 0 && ! m.tied && m.left < end) { end = m.left; first = &m; }
        const double beat = runs_ && each_ > 0.0 ? std::ceil ((timeOf (k_) - base_) / each_ - 1.0e-6) : 1.0e18; if (std::min (end, beat) >= (double) to) return;
        if (end <= beat) { const int n = first->note, c = first->channel, t = std::max (from, (int) std::ceil (end)); *first = {}; emit (Kind::off, n, 0.0f, c, t); from = t; }
        else { from = std::max ((double) from, beat) < (double) to ? (int) std::max ((double) from, beat) : from; tick (from); }
    }
}

void Router::run (int at, int n, const float* const* inputs, int numInputs, const Beat& beat) noexcept
{
    outCount_ = takeCount_ = 0; if (n <= 0) return; const double bpm = beat.bpm >= 1.0 && beat.bpm <= 1000.0 ? beat.bpm : 120.0; each_ = bpm / (60.0 * fs_);
    // The beat may stand still, jump or be another one than before: nothing hangs, and nothing is played twice.
    if (wasPlaying_ && ! beat.playing) { if (runs_) stop (0); rests_ = true; free_ = beat.ppq; } if (beat.playing) rests_ = false; wasPlaying_ = beat.playing;
    base_ = beat.playing && std::isfinite (beat.ppq) ? beat.ppq : free_; const bool timed = beat.heard && beat.playing;
    if (runs_ && ((timed && ! inTime_) || std::abs (base_ - expected_) > 0.02 * length()))
    {
        const bool falls = timed; if (falls) origin_ = 0.0; else if (! inTime_) origin_ += base_ - expected_;      // our own beat goes on as if nothing had happened
        k_ = nextFrom (base_); if ((timeOf (k_) - base_) / each_ - ticked_ < 0.5 * length() / each_) ++k_;
    }
    inTime_ = timed; if (silence_) { silence_ = false; quiet (0); } if (fresh_) apply (0); else update (0);
    if (s_.string && inputs != nullptr)
    {
        const int from = s_.stringInput == 1 ? 2 : 0; if (from < numInputs && inputs[from] != nullptr)
        {
            const int count = ear_.listen (inputs[from], n, heard_.data(), (int) heard_.size());
            for (int i = 0; i < count; ++i) { const auto& x = heard_[(size_t) i]; const int note = x.note + s_.stringShift; if (note < 0 || note > 127) continue; put (x.what == StringEar::Note::What::on ? Kind::on : x.what == StringEar::Note::What::off ? Kind::off : Kind::keyBend, note, x.value, 0, at + x.offset, kString); }
        }
    }
    int t = 0; while (inNext_ < inCount_ && in_[(size_t) inNext_].e.offset < at + n) { const auto in = in_[(size_t) inNext_++]; const int o = std::clamp (in.e.offset - at, t, n - 1); advance (t, o); handle (in, o); t = o; }
    advance (t, n); expected_ = base_ + n * each_; if (! beat.playing && ! rests_) free_ = expected_; ticked_ = std::max (-1.0e12, ticked_ - n); for (auto& m : made_) m.left -= n;
}

// ==== the window and the pedals ===============================================================
Setup Desk::setup() const { const std::lock_guard<std::mutex> l (lock_); return s_; }
void Desk::set (const Setup& wanted, Step step)
{
    const std::lock_guard<std::mutex> l (lock_); auto s = wanted; s.tidy(); if (s == s_) return;
    if (step == Step::own || (step == Step::join && before_.empty())) { before_.push_back (s_); if (before_.size() > 64) before_.erase (before_.begin()); } if (step != Step::none) after_.clear();
    s_ = s; way_.write (s_); revision_.fetch_add (1, std::memory_order_relaxed);
}
bool Desk::undo() { const std::lock_guard<std::mutex> l (lock_); if (before_.empty()) return false; after_.push_back (s_); s_ = before_.back(); before_.pop_back(); way_.write (s_); revision_.fetch_add (1, std::memory_order_relaxed); return true; }
bool Desk::redo() { const std::lock_guard<std::mutex> l (lock_); if (after_.empty()) return false; before_.push_back (s_); s_ = after_.back(); after_.pop_back(); way_.write (s_); revision_.fetch_add (1, std::memory_order_relaxed); return true; }

void Desk::push (const Item& i)
{
    const uint32_t h = head_.load (std::memory_order_relaxed), used = h - tail_.load (std::memory_order_acquire);
    if (used >= queue_.size() - (i.e.kind == Kind::on ? 64u : 0u)) { if (i.e.kind == Kind::off || i.e.kind == Kind::allOff || i.e.kind == Kind::sustain) owed_.fetch_or (1u << (int) i.from); return; }
    queue_[h % queue_.size()] = i; head_.store (h + 1, std::memory_order_release);
}
void Desk::send (const Event& e, From from) { push ({ e, from }); }
void Desk::play (int note, float hard, From from) { Event e; e.kind = hard < 0.0f ? Kind::off : Kind::on; e.note = (unsigned char) std::clamp (note, 0, 127); e.value = std::max (0.0f, hard); push ({ e, from }); }
void Desk::letGo (From from) { Event e; e.kind = Kind::allOff; push ({ e, from }); }
void Desk::silence() { change ([] (Setup& s) { s.run = false; }, Step::none); silence_.store (true, std::memory_order_release); }
void Desk::perform (Command c)
{
    if (c == Command::silence) { silence(); return; }
    change ([c] (Setup& s) { if (c == Command::hold) s.hold = ! s.hold; else if (c == Command::arpeggio) { s.play = s.play == Play::arpeggio ? Play::off : Play::arpeggio; s.run = false; } else if (c == Command::steps) { s.run = ! (s.play == Play::steps && s.run); s.play = Play::steps; } }, Step::none);
}

void Desk::begin() noexcept
{
    router.begin(); Setup s; if (way_.read (s)) router.set (s);
    const uint32_t end = head_.load (std::memory_order_acquire); auto t = tail_.load (std::memory_order_relaxed);
    if (silence_.exchange (false, std::memory_order_acq_rel)) { router.silence(); t = end; }                        // what was struck before it is meant as well
    for (; t != end; ++t) { const auto& i = queue_[t % queue_.size()]; router.add (i.e, i.from); } tail_.store (t, std::memory_order_release);
    if (const unsigned owed = owed_.exchange (0)) for (const From f : { From::midi, From::screen, From::letters, From::string }) if ((owed & (1u << (int) f)) != 0) { Event e; e.kind = Kind::allOff; router.add (e, f); }
}
} // namespace keys
