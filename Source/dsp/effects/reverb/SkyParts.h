#pragma once
// What the twelve machines of Weather Map (WeatherMap.cpp) have in common: the dials they are given, the frame each of
// them stands in, and small parts. How the lines are joined is the business of every machine alone.
#include "Cells.h"
#include "Extras.h"
#include "IconCells.h"
#include "Parts.h"
#include "PitchVoice.h"

namespace mr::reverb::sky
{
using icon::Bank;
using icon::Chain;
using icon::Line;
using icon::Losses;
using icon::Passes;
using icon::Slide;
using icon::prime;

// Everything the panel says, in the ranges the machines think in.
struct Dials
{
    double seconds = 2.0, travel = 0.5;            // Decay as a time, in the range the machine has, and as the place of the dial, 0 .. 1
    double pre = 0.0;                              // the place of the Pre-Delay dial, which is Feedback on two machines
    double tone = 0.0, mod = 0.0, low = 0.0, mid = 0.0;    // all but mod: -1 .. 1
    double soft = 0.5, rise = 1.0, length = 0.5, around = 0.3, amount = 0.5, late = 0.0, lateSeconds = 1.0, pace = 0.5, x = 0.0, y = 0.0;
    double up[2] { 12.0, 0.0 };                    // semitones of the two voices
    bool second = false;                           // the second voice sings
    int size = 0, dwell = 0, coils = 2, dries = 0, vowel = 0, sharp = 0, source = 0, heads = 2, spread = 0, shape = 0, walls = 0;
    bool hold = false;
};

class Machine
{
public:
    virtual ~Machine() = default;
    virtual void prepare (double fs) = 0;
    virtual void clear() noexcept = 0;
    virtual void aim (const Dials&, bool now) noexcept = 0;
    virtual void tick() noexcept = 0;                                                                       // every kGrid samples
    virtual void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept = 0;        // n <= kGrid
    virtual double gain() const noexcept { return 1.0; }                                                    // evens out what a longer tail holds
    virtual double lasts() const noexcept = 0;                                                              // seconds until it is quiet
    virtual double shown (double hz) const noexcept = 0;                                                    // T60
    // The dry sound of two machines does not simply pass: it swells, or it is moved across the room.
    float dry[2][kGrid] {};
    bool dries = false;
};

// Tails that are held take in every new note for ever. Above twice full scale the sum bends, long before anything breaks.
inline float full (float x) noexcept
{
    const float a = std::abs (x), over = std::max (0.0f, a - 2.0f), y = std::min (a, 2.0f) + over / (1.0f + 0.5f * over);
    return x < 0.0f ? -y : y;
}

// N lines with an all-pass and a loss behind each. It keeps the books; the machine does the joining.
template <int N>
struct Lanes
{
    Bank<N> line; Passes<N> pass; Losses<N> loss; double mean = 0.0, fs = 48000.0;
    void prepare (double rate, double longestMs, double longestPassMs) { fs = rate; line.prepare (0.001 * (longestMs + 8.0) * fs); pass.line.prepare (0.001 * (longestPassMs + 4.0) * fs); }
    void clear() noexcept { line.clear(); pass.clear(); loss.clear(); }
    struct Fade { double seconds, low, lowHz, high, highHz; };
    void aim (const double* ms, const double* passMs, double size, const Fade& f, bool now) noexcept
    {
        loss.corners (fs, f.lowHz, f.highHz); mean = 0.0;
        for (int i = 0; i < N; ++i)
        {
            const int a = prime (0.001 * ms[i] * size * fs), b = prime (0.001 * passMs[i] * size * fs);
            line.length (i, a); pass.line.length (i, b); loss.set (i, a + 1.1 * b, f.seconds, f.low, f.high); mean += (double) (a + b) / (N * fs);
        }
        if (now) { line.jump(); pass.line.jump(); loss.jump(); }
    }
    void tick() noexcept { loss.tick(); line.tick(); pass.line.tick(); }
    double decay (double hz) const noexcept { return loss.decay (0, line.goal (0) + 1.1 * pass.line.goal (0), hz); }
};

// Low End of a tank: how long the bass lasts against the middle.
inline double bassOf (double low) noexcept { return low < 0.0 ? std::exp2 (1.6 * low) : 1.0 + 0.7 * low; }
inline double trebleOf (double tone, double least, double most) noexcept { return least * std::pow (most / least, 0.5 + 0.5 * tone); }

// The upper half of the Mod dial of Room and Hall: what goes into the tank is moved as well.
class Stir
{
public:
    void prepare (double fs) { fs_ = fs; for (auto& l : l_) l.prepare (0.016 * fs); turn_.prepare (fs); share_.prepare (fs, 30.0); }
    void clear() noexcept { for (auto& l : l_) l.clear(); turn_.reset(); place (true); }
    void set (double mod, bool now) noexcept { const double w = std::max (0.0, 2.0 * mod - 1.0); share_.set (w); if (now) share_.snap(); turn_.rate (0.6 + 0.5 * w); }
    void tick() noexcept { share_.tick(); turn_.tick(); place (false); }
    void run (float& a, float& b) noexcept
    {
        const float w = 0.7f * share_.next(); float* const x[2] { &a, &b };
        for (int c = 0; c < 2; ++c) { l_[c].write (*x[c]); at_[c] += step_[c]; if (w > 0.0f) *x[c] = (1.0f - 0.3f * w) * *x[c] + w * l_[c].read (at_[c]); }
    }
private:
    void place (bool now) noexcept { for (int c = 0; c < 2; ++c) { const double to = fs_ * (0.0072 + 0.0036 * turn_.at (0.25 * c)); if (now) at_[c] = to; step_[c] = now ? 0.0 : (to - at_[c]) / kGrid; } }
    Line l_[2]; Turn turn_; Glide share_; double fs_ = 48000.0, at_[2] { 300.0, 300.0 }, step_[2] {};
};

// Hears a new note: the level of the last 2 ms against that of the last tenth of a second.
class Pluck
{
public:
    void prepare (double fs) noexcept
    {
        rise_ = (float) (1.0 - std::exp (-1.0 / (0.002 * fs))); slow_ = (float) (1.0 - std::exp (-1.0 / (0.090 * fs))); fall_ = (float) std::exp (-1.0 / (0.030 * fs)); wait_ = (int) (0.10 * fs); clear();
    }
    void clear() noexcept { quick_ = still_ = 0.0f; left_ = 0; }
    bool hears (float x) noexcept
    {
        const float a = std::abs (x); top_ = std::max (a, top_ * fall_); quick_ += rise_ * (top_ - quick_); still_ += slow_ * (quick_ - still_); if (left_ > 0) { --left_; return false; }
        if (quick_ < 0.0025f || quick_ < 1.9f * still_) return false;
        left_ = wait_; return true;
    }
    float level() const noexcept { return quick_; }
private:
    float quick_ = 0.0f, still_ = 0.0f, top_ = 0.0f, rise_ = 0.01f, slow_ = 0.001f, fall_ = 0.99f; int wait_ = 4800, left_ = 0;
};

// Mirror images of a source in a box: for every ear, how much later than the direct sound and how much weaker.
struct Box { double wide, deep, tall; };
struct Image { int i, j, k; };
struct Wall { int at; float tall; int hits; };
inline Wall mirrored (const Box& b, const double* source, const double* ear, const Image& m, double keep, double fs) noexcept
{
    const auto axis = [] (double size, double s, int n) { return n % 2 == 0 ? n * size + s : (n + 1) * size - s; };
    const double size[3] { b.wide, b.deep, b.tall }; const int n[3] { m.i, m.j, m.k }; double far = 0.0, near = 0.0;
    for (int a = 0; a < 3; ++a) { const double d = axis (size[a], source[a], n[a]) - ear[a], e = source[a] - ear[a]; far += d * d; near += e * e; }
    far = std::sqrt (far); near = std::max (0.8, std::sqrt (near)); const int hits = std::abs (m.i) + std::abs (m.j) + std::abs (m.k);
    return { std::max (1, (int) std::lround ((far - std::min (near, far)) / 343.0 * fs)), (float) (near / std::max (far, near) * std::pow (keep, hits) * (hits % 2 ? -1.0 : 1.0)), hits };
}
} // namespace mr::reverb::sky
