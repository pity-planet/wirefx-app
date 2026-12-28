#pragma once
// Which keys an instrument of the rig plays, so that two of them can share one keyboard: a range, a shift and a channel.
// Part of a block (BlockState::keys) and saved with the rig.
#include "../dsp/core/Effect.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace mr
{
struct KeyZone
{
    int low = 0, high = 127, shift = 0, channel = 0;              // shift: semitones, after the range; channel 0: all of them
    bool operator== (const KeyZone&) const = default;
    KeyZone tidy() const noexcept { KeyZone z; z.low = std::clamp (low, 0, 127); z.high = std::clamp (high, z.low, 127); z.shift = std::clamp (shift, -48, 48); z.channel = std::clamp (channel, 0, 16); return z; }
    // In one piece, for another thread.
    uint32_t packed() const noexcept { return (uint32_t) low | (uint32_t) high << 7 | (uint32_t) (shift + 64) << 14 | (uint32_t) channel << 21; }
    static KeyZone from (uint32_t p) noexcept { return { (int) (p & 127), (int) (p >> 7 & 127), (int) (p >> 14 & 127) - 64, (int) (p >> 21 & 31) }; }
};

// Audio thread. Remembers what each key has struck: a key ends where it began, whatever is moved meanwhile, and an off
// that does not fit into this block comes with the next one.
class KeyFilter
{
public:
    KeyFilter() { struck_.fill (-1); }
    void set (const KeyZone& z) noexcept { zone_ = z; }
    bool holds() const noexcept { return held_ > 0; }

    // Those with from <= offset < to, counted from `from` on.
    int take (const NoteEvent* in, int count, int from, int to, NoteEvent* out, int room) noexcept
    {
        int n = 0; if (owes_) { owes_ = false; for (int k = 0; k < 128; ++k) if (owed_[(size_t) k]) { if (n < room) { owed_[(size_t) k] = false; end (k, out[n++], 0.0f); } else owes_ = true; } }
        for (int i = 0; i < count; ++i)
        {
            NoteEvent e = in[i]; if (e.offset < from || e.offset >= to) continue; e.offset -= from; const int key = e.note & 127; auto& struck = struck_[(size_t) key]; using K = NoteEvent::Kind;
            switch (e.kind)
            {
                case K::on:
                {
                    const int note = key + zone_.shift; if (key < zone_.low || key > zone_.high || note < 0 || note > 127 || (zone_.channel > 0 && e.channel + 1 != zone_.channel) || n >= room - 34) break;
                    if (struck >= 0 && struck != note) { out[n] = e; end (key, out[n++], 0.0f); out[n - 1].offset = e.offset; } if (struck < 0) ++held_; struck = (signed char) note; owed_[(size_t) key] = false; e.note = (unsigned char) note; out[n++] = e; break;
                }
                case K::off: if (struck < 0) break; if (n >= room) { owed_[(size_t) key] = owes_ = true; break; } { const int at = e.offset; end (key, e, e.value); e.offset = at; out[n++] = e; } break;
                case K::keyPressure: case K::keyBend: case K::keyTimbre: if (struck >= 0) { e.note = (unsigned char) struck; if (n < room - 40) out[n++] = e; } break;
                case K::allOff: struck_.fill (-1); owed_.fill (false); owes_ = false; held_ = 0; if (n >= room) --n; out[n++] = e; break;
                case K::sustain: if (n < room - 32) out[n++] = e; break;
                default: if (n < room - 40) out[n++] = e;
            }
        }
        return n;
    }
    // The pedal up and every key let go, for a rig that leaves.
    int letGo (NoteEvent* out, int room) noexcept
    {
        int n = 0; out[n] = {}; out[n++].kind = NoteEvent::Kind::sustain; for (int k = 0; k < 128; ++k) if (struck_[(size_t) k] >= 0) { if (n < room) end (k, out[n++], 0.0f); else owed_[(size_t) k] = owes_ = true; } return n;
    }
private:
    void end (int key, NoteEvent& e, float value) noexcept { const auto note = struck_[(size_t) key]; e.kind = NoteEvent::Kind::off; e.note = (unsigned char) (note >= 0 ? note : key); e.value = value; e.offset = 0; if (note >= 0) --held_; struck_[(size_t) key] = -1; }
    KeyZone zone_; std::array<signed char, 128> struck_; std::array<bool, 128> owed_ {}; bool owes_ = false; int held_ = 0;
};
} // namespace mr
