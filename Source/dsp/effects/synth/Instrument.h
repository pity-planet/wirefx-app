#pragma once
// What the instruments have in common: the way keys come in, and nothing that is heard. A block derives from
// Instrument, answers event() and adds its sound in render(). What comes into the block passes on beside it.
#include "../../core/Effect.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace mr::synth
{
class Instrument : public Effect
{
public:
    void process (Block& b) noexcept final
    {
        begin (b);
        int at = 0;
        for (int k = 0; k < b.numNotes; ++k)
        {
            const auto& e = b.notes[k]; const int here = std::clamp (e.offset, at, b.numSamples);
            if (here > at) render (b.left + at, b.right + at, here - at);
            at = here; event (e);
        }
        if (at < b.numSamples) render (b.left + at, b.right + at, b.numSamples - at);
    }
protected:
    virtual void begin (const Block&) noexcept {}                            // once per block: tempo and the like
    virtual void event (const NoteEvent&) noexcept = 0;
    virtual void render (float* left, float* right, int n) noexcept = 0;     // adds to what is there
};

// What one key does by itself, beside the wheels that move all of them: it is bent (a string, a keyboard with MPE) or made
// brighter. Every new note of a key starts from nothing. As long as nobody asks for it, it adds a plain zero.
class KeyTouch
{
public:
    void clear() noexcept { for (auto& k : key_) k = {}; all_ = allTo_ = 0.0; busy_ = false; }
    void event (const NoteEvent& e) noexcept
    {
        using K = NoteEvent::Kind; auto& k = key_[(size_t) (e.note & 127)]; const auto fine = [&e] (double least, double most) { return std::isfinite (e.value) ? std::clamp ((double) e.value, least, most) : 0.0; };
        if (e.kind == K::on) { k = {}; k.fresh = true; }
        else if (e.kind == K::keyBend) { k.bendTo = fine (-96.0, 96.0); if (k.fresh) k.bend = k.bendTo; busy_ = true; }
        else if (e.kind == K::keyTimbre) { k.brightTo = 2.0 * fine (0.0, 1.0) - 1.0; if (k.fresh) k.bright = k.brightTo; busy_ = true; }
        else if (e.kind == K::timbre) { allTo_ = 2.0 * fine (0.0, 1.0) - 1.0; busy_ = true; }
    }
    void glide (double part) noexcept                                        // once in a while, that part of the way
    {
        if (! busy_) return; busy_ = false; const auto go = [&] (double& at, double to) { at += part * (to - at); if (std::abs (to - at) < 1.0e-6) at = to; busy_ = busy_ || at != to || to != 0.0; };
        for (auto& k : key_) { k.fresh = false; go (k.bend, k.bendTo); go (k.bright, k.brightTo); } go (all_, allTo_);
    }
    void next (double sampleRate) noexcept { if (busy_ && --wait_ < 0) { wait_ = 15; glide (1.0 - std::exp (-16.0 / (0.004 * sampleRate))); } }      // for those that go sample by sample
    double bend (int note) const noexcept { return note >= 0 && note < 128 ? key_[(size_t) note].bend : 0.0; }                                       // semitones
    float  bright (int note) const noexcept { return (float) std::clamp (all_ + (note >= 0 && note < 128 ? key_[(size_t) note].bright : 0.0), -1.0, 1.0); }      // -1 .. 1
private:
    struct Key { double bend = 0.0, bendTo = 0.0, bright = 0.0, brightTo = 0.0; bool fresh = false; }; std::array<Key, 128> key_ {}; double all_ = 0.0, allTo_ = 0.0; int wait_ = 0; bool busy_ = false;
};

// Which keys are down, for instruments with one voice: the last one plays, and when it is let go the one before comes back.
class Keys
{
public:
    void clear() noexcept { count_ = 0; }
    void on (int note, float hard) noexcept { off (note); if (count_ == (int) all_.size()) { std::move (all_.begin() + 1, all_.end(), all_.begin()); --count_; } all_[(size_t) count_++] = { note, hard }; }
    void off (int note) noexcept { for (int i = 0; i < count_; ++i) if (all_[(size_t) i].note == note) { std::move (all_.begin() + i + 1, all_.begin() + count_, all_.begin() + i); --count_; return; } }
    bool any() const noexcept { return count_ > 0; }
    int  count() const noexcept { return count_; }
    int  last() const noexcept { return count_ > 0 ? all_[(size_t) count_ - 1].note : -1; }
    float hard() const noexcept { return count_ > 0 ? all_[(size_t) count_ - 1].hard : 0.0f; }
    int  lowest() const noexcept { int n = 999; for (int i = 0; i < count_; ++i) n = std::min (n, all_[(size_t) i].note); return count_ > 0 ? n : -1; }
    int  highest() const noexcept { int n = -1; for (int i = 0; i < count_; ++i) n = std::max (n, all_[(size_t) i].note); return n; }
private:
    struct Key { int note = 0; float hard = 0.0f; }; std::array<Key, 32> all_ {}; int count_ = 0;
};

inline double hertz (double note) noexcept { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }
} // namespace mr::synth
