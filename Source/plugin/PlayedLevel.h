#pragma once
// How hard is played. Pedals and amps answer the hand only when the instrument comes in as loud as it does in reality:
// Measure finds the gain for that, Hardest says how far off it is. The first start, the strip at the meters and the
// settings all go by what stands here.
#include <juce_audio_basics/juce_audio_basics.h>

#include <array>

namespace howhard
{
constexpr float kInstrument = -12.0f, kVoice = -18.0f;       // dB, where the hardest note belongs: about one volt, a humbucker struck hard
constexpr float kAround = 6.0f, kSoft = 12.0f;               // so far from there it is still right; so far below it pedals hardly answer
constexpr float kNote = 0.005f, kSome = 0.002f;              // from here on it is a note and not hum; less than this is nothing at all
constexpr float kReach = 24.0f, kClips = 0.98f;              // the gain goes so far either way; an interface that shows this much has cut the tops off
inline float goal (bool voice) noexcept { return voice ? kVoice : kInstrument; }

// Listens for a few seconds, counted from the first note, and keeps the hardest one.
class Measure
{
public:
    // anew: what still rings from before is not the first note. It has to be over, or a harder one has to come.
    void start (double seconds, bool anew = false) noexcept { left_ = seconds; top_ = 0.0f; rings_ = anew ? 1.2 : 0.0; low_ = 1.0e6f; }
    void stop() noexcept                 { left_ = 0.0; }
    bool on() const noexcept             { return left_ > 0.0; }
    bool begun() const noexcept          { return top_ > 0.0f; }
    int seconds() const noexcept         { return (int) std::ceil (left_ - 0.001); }      // that are left
    float top() const noexcept           { return top_; }
    // peak: since the last call. True once, when it is over.
    bool step (float peak, double dt) noexcept
    {
        if (left_ > 0.0 && rings_ > 0.0) { low_ = juce::jmin (low_, peak); rings_ = peak < kNote || peak > 1.5f * low_ ? 0.0 : rings_ - dt; if (rings_ > 0.0 || peak < kNote) return false; }
        if (left_ <= 0.0 || (top_ <= 0.0f && peak < kNote)) return false; top_ = juce::jmax (top_, peak); left_ -= dt; if (left_ > 0.0) return false; left_ = 0.0; return true;
    }
    // The gain that puts the hardest note where it belongs. was: the gain it was measured behind.
    static float wanted (float top, float goalDb, float was = 0.0f) noexcept { return was + goalDb - juce::Decibels::gainToDecibels (top, -100.0f); }
    static float gain (float top, float goalDb, float was = 0.0f) noexcept   { return juce::jlimit (-kReach, kReach, wanted (top, goalDb, was)); }
private:
    double left_ = 0.0, rings_ = 0.0; float top_ = 0.0f, low_ = 0.0f;
};

// The hardest note of the last thirty seconds in which something was played. Rests do not count.
class Hardest
{
public:
    void step (float peak, double dt) noexcept
    {
        top_ = juce::jmax (top_, peak); if ((time_ += dt) < kEach) return; time_ = juce::jmin (time_ - kEach, kEach);
        if (top_ > kSome) { kept_[(size_t) at_] = top_; at_ = (at_ + 1) % (int) kept_.size(); count_ = juce::jmin (count_ + 1, (int) kept_.size()); } top_ = 0.0f;
    }
    double seconds() const noexcept { return kEach * count_; }                                      // of playing, up to thirty
    float peak() const noexcept     { float m = 0.0f; for (int i = 0; i < count_; ++i) m = juce::jmax (m, kept_[(size_t) i]); return m; }
    float db() const noexcept       { return juce::Decibels::gainToDecibels (peak(), -100.0f); }
    bool heard() const noexcept     { return peak() > kNote; }
    bool soft (bool voice, double least) const noexcept { return heard() && seconds() >= least && db() < goal (voice) - kSoft; }
    void shift (float db) noexcept  { const float k = juce::Decibels::decibelsToGain (db); top_ *= k; for (auto& v : kept_) v *= k; }     // the gain was turned by so much: what is said about it is true at once
    void forget() noexcept          { *this = {}; }
    void begin (float peak) noexcept { forget(); kept_[0] = peak; at_ = count_ = 1; }              // from here on, with this note as the hardest so far
private:
    static constexpr double kEach = 0.25;
    std::array<float, 120> kept_ {}; int at_ = 0, count_ = 0; float top_ = 0.0f; double time_ = 0.0;
};
} // namespace howhard
