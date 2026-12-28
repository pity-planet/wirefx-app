#pragma once
// What the tests of the instruments play, and how they measure how loud it is: KeysRigsTest and KeysInSongsTest.
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <string>
#include <vector>

constexpr double kRate = 48000.0;

// Loudness after ITU-R BS.1770 with both gates.
struct Loudness
{
    struct Biquad
    {
        double b0, b1, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        double run (double x) { const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
    };
    std::vector<double> power;       // K-weighted, of 10 ms each
    explicit Loudness (const std::array<std::vector<float>, 2>& x, size_t from, size_t to)
    {
        const size_t step = (size_t) (0.01 * kRate);
        power.assign ((to - from) / step, 0.0);
        for (const auto& side : x)
        {
            Biquad shelf { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 }, high { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
            for (size_t i = 0; i < power.size() * step; ++i) { const double y = high.run (shelf.run (side[from + i])); power[i / step] += y * y / (double) step; }
        }
    }
    static double db (double p) { return -0.691 + 10.0 * std::log10 (p + 1e-12); }
    double gated() const
    {
        std::vector<double> blocks; for (size_t i = 0; i + 40 <= power.size(); i += 10) { double s = 0; for (size_t k = i; k < i + 40; ++k) s += power[k]; blocks.push_back (s / 40.0); }
        const auto over = [&] (double limit) { double s = 0; size_t n = 0; for (const double b : blocks) if (db (b) > limit) { s += b; ++n; } return n > 0 ? db (s / (double) n) : -99.0; };
        return over (over (-70.0) - 10.0);
    }
};

// --- phrases, in beats of the preset's own tempo ---------------------------------------------------------------------
struct Note { double at, length; int key; float hard; };
struct Phrase { std::vector<Note> notes; double beats = 8.0; };

inline Phrase phrase (const std::string& kind)
{
    Phrase p; const auto add = [&] (double at, double length, std::initializer_list<int> keys, float hard) { for (const int k : keys) p.notes.push_back ({ at, length, k, hard }); };
    if (kind == "bass")
    {
        const int keys[] { 33, 33, 45, 33, 36, 36, 40, 43, 29, 29, 41, 29, 31, 31, 35, 38 }; const float hard[] { 0.9f, 0.65f, 0.75f, 0.7f };
        for (int i = 0; i < 16; ++i) add (0.5 * i, i % 4 == 0 ? 0.45 : 0.32, { keys[i] }, hard[i % 4]);
    }
    else if (kind == "riff")
    {
        struct S { double at, length; int key; float hard; };          // lengths over the next key are slides
        for (const S& s : { S { 0, .2, 33, .95f }, S { .5, .15, 33, .6f }, S { .75, .3, 45, .7f }, S { 1, .2, 36, .6f }, S { 1.5, .3, 33, .95f }, S { 1.75, .15, 40, .7f }, S { 2.25, .15, 33, .6f }, S { 2.5, .3, 43, .7f }, S { 2.75, .2, 45, .95f }, S { 3.25, .15, 38, .6f }, S { 3.5, .3, 36, .7f }, S { 3.75, .15, 31, .7f } })
            for (int bar = 0; bar < 2; ++bar) add (s.at + 4.0 * bar, s.length, { s.key }, s.hard);
    }
    else if (kind == "lead") { add (0, 1.4, { 69 }, .8f); add (1.5, .55, { 72 }, .7f); add (2, 1.6, { 76 }, .9f); add (3.5, .55, { 74 }, .7f); add (4, 1.05, { 67 }, .8f); add (5, 1.05, { 71 }, .75f); add (6, 1.8, { 64 }, .95f); }
    else if (kind == "slow") { add (0, 2.1, { 45 }, .75f); add (2, 1.1, { 48 }, .7f); add (3, 1.1, { 50 }, .8f); add (4, 2.1, { 43 }, .85f); add (6, 1.8, { 52 }, .8f); }
    else if (kind == "chords") { add (0, 1.4, { 45, 57, 60, 64 }, .75f); add (1.5, .4, { 57, 60, 64, 67 }, .6f); add (2, 1.7, { 57, 60, 64, 67 }, .8f); add (4, 1.4, { 41, 57, 60, 65 }, .75f); add (5.5, .4, { 55, 59, 62 }, .65f); add (6, 1.7, { 43, 55, 59, 62, 65 }, .85f); }
    else if (kind == "stabs") { add (0, .3, { 48, 55, 60, 63 }, .9f); add (1.5, .25, { 48, 55, 60, 65 }, .75f); add (4, .3, { 46, 53, 58, 62 }, .9f); add (5.5, .25, { 46, 55, 58, 62 }, .75f); add (6.5, .3, { 43, 53, 58, 62 }, .8f); }
    else if (kind == "pad") { add (0, 3.9, { 45, 57, 60, 64 }, .7f); add (4, 3.8, { 41, 57, 60, 65 }, .7f); }
    else if (kind == "ostinato") { const int top[] { 64, 64, 64, 65, 65, 62, 62, 60 }; for (int i = 0; i < 16; ++i) add (.5 * i, .36, { 57, top[i / 2] }, i % 4 == 0 ? .9f : .65f); }
    else if (kind == "arpeggio") { const int up[] { 57, 64, 69, 72, 76, 72, 69, 64, 53, 60, 65, 69, 72, 69, 65, 60 }; for (int i = 0; i < 16; ++i) add (.5 * i, .3, { up[i] }, i % 4 == 0 ? .9f : .7f); }
    else if (kind == "bells") { add (0, 1.2, { 76 }, .8f); add (1.5, 1.0, { 83 }, .65f); add (3, 1.5, { 72 }, .75f); add (5, 1.0, { 79 }, .8f); add (6.5, 1.0, { 74 }, .7f); }
    else if (kind == "split")
    {
        const int low[] { 33, 45, 36, 43, 29, 41, 31, 43 }; for (int i = 0; i < 8; ++i) add (i, .4, { low[i] }, i % 2 ? .7f : .9f);
        add (.5, .9, { 69 }, .8f); add (1.5, .4, { 72 }, .7f); add (2, 1.4, { 74 }, .85f); add (4, .9, { 72 }, .8f); add (5, .4, { 69 }, .7f); add (5.5, 1.8, { 67 }, .85f);
    }
    else if (kind == "hold") { add (0, 7.8, { 45 }, .85f); add (8, 7.8, { 41 }, .85f); p.beats = 16; }
    return p;
}
