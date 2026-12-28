// utility.shuffle-loop
#include "UtilityTestTools.h"

#include <array>

using namespace utilitytest;

namespace
{
constexpr double fs = 48000.0;
constexpr int second = 48000;

struct Loop
{
    Unit u { "utility.shuffle-loop" };
    Loop() { plain(); }
    // Slice after slice, as it was recorded.
    Loop& plain() { return dials (0, 0, 0, 0); }
    Loop& dials (double shuffle, double pitch, double reverse, double repeat)
    {
        u.set ("shuffle", shuffle).set ("pitch", pitch).set ("reverse", reverse).set ("repeat", repeat);
        return *this;
    }
    Loop& set (const char* id, double v) { u.set (id, v); return *this; }
    void press() { u.set ("switch", 1); u.set ("switch", 0); }
    void record (const Signal& l, const Signal& r) { press(); u.run (l, r); press(); }
    void record (const Signal& both) { record (both, both); }
    // What the loop adds to the input.
    Pair play (Signal l, Signal r)
    {
        auto out = u.run (l, r);
        for (size_t i = 0; i < l.size(); ++i) { out.l[i] -= l[i]; out.r[i] -= r[i]; }
        return out;
    }
    Pair play (int n) { return u.quiet (n); }
    double state()  { return u.fx().readout (0); }
    double length() { return u.fx().readout (1); }
};

Signal part (const Signal& s, size_t from, size_t n) { return Signal (s.begin() + (std::ptrdiff_t) from, s.begin() + (std::ptrdiff_t) (from + n)); }

// A recording whose slices are constants, so that a sample from the middle of a step
// tells which slice is playing.
constexpr int kSlice = 480;
Signal ladder (int slices) { Signal s; for (int k = 0; k < slices; ++k) s.insert (s.end(), (size_t) kSlice, 0.05f * (float) (k + 1)); return s; }
int sliceAt (const Signal& out, int step) { return (int) std::lround (out[(size_t) (step * kSlice + 300)] / 0.05) - 1; }

void plainPlayback()
{
    std::printf ("\nutility.shuffle-loop: plain playback\n");
    for (auto [length, slices, smoothing] : { std::tuple { 96000, 8, 10.0 }, { 96001, 7, 0.0 }, { 50003, 32, 100.0 }, { 30000, 1, 100.0 }, { 48011, 3, 50.0 } })
    {
        Loop x;
        x.set ("slices", slices).set ("length", slices).set ("smoothing", smoothing);
        const Signal a = noise (length, 0.5, 51), b = noise (length, 0.5, 52);
        x.record (a, b);
        // The player goes on with the same thing for a moment, so the end runs into the
        // beginning, then rests.
        const auto first = x.play (part (a, 0, 4800), part (b, 0, 4800));
        x.play (length - 4800);
        const auto again = x.play (length);
        char name[96]; std::snprintf (name, sizeof name, "%d samples, %d slices, Smoothing %g: second pass minus recording", length, slices, smoothing);
        between (name, fromDb (std::max (apart (again.l, a), apart (again.r, b))), 0, 1.0e-6);
        between ("  first pass once it has faded in", std::max (fromDb (apart (first.l, a, 96, 4700)), fromDb (apart (first.r, b, 96, 4700))), 0, 1.0e-6);
    }
    {
        // Silence after the end instead: the last sound fades into the beginning for 5 ms.
        Loop x;
        const Signal a = noise (48000, 0.5, 53);
        x.record (a);
        x.play (48000);
        const auto again = x.play (48000).l;
        between ("input stops at the loop point: second pass from 5 ms on", fromDb (apart (again, a, 240)), 0, 1.0e-6);
        double worst = 0.0;
        for (int i = 0; i < 240; ++i) worst = std::max (worst, std::abs (again[(size_t) i] - a[(size_t) i] * (i + 0.5) / 240.0));
        between ("  and before that a straight fade", worst, 0, 1.0e-6);
        // A tone that does not fit the loop has no click at the seam.
        Loop y;
        const Signal t = sine (2 * second, fs, 233.0, 0.5);
        y.record (part (t, 0, 48100));
        y.play (part (t, 48100, 4800), part (t, 48100, 4800));
        y.play (48100 - 4800);
        between ("a tone that does not fit: largest corner at the seam", corner (y.play (4800).l), 0, 0.02);
    }
    {
        // Silence on both sides at first, then a wide sound: the end runs into a beginning that
        // was stored as mono. Its sides have to stay apart there.
        Loop x;
        const int n = 48000;
        Signal l = sine (2 * n, fs, 200.0, 0.4, 0.5 * kPi), r = l;
        for (size_t i = 0; i < l.size(); ++i) { if (i < 4800) l[i] = 0.0f; r[i] = -l[i]; }
        x.record (part (l, 0, n), part (r, 0, n));
        x.play (part (l, n, n), part (r, n, n));
        const auto again = x.play (2 * n);
        const double w = 2.0 * kPi * 200.0 / fs;
        between ("silent start, then stereo: corner at the seam", std::max (corner (again.l, n - 100, 400), corner (again.r, n - 100, 400)) - w * w, -1, 0.02);
        double worst = 0.0;
        for (int i = 0; i < 240; ++i) worst = std::max (worst, std::abs (again.l[(size_t) (n + i)] - l[(size_t) (n + i)] * (1.0 - (i + 0.5) / 240.0)));
        between ("  the end fades out in its own place", worst, 0, 1.0e-6);
        between ("  the sides are still opposite", fromDb ([&] { Signal s = again.r; for (auto& v : s) v = -v; return apart (again.l, s); }()), 0, 1.0e-6);
        // Between the samples across the end of those five milliseconds.
        x.set ("slices", 1).set ("length", 1).set ("smoothing", 0).set ("pitch", 100).set ("interval1", -12).set ("interval2", -12);
        x.play (n); x.play (n);
        x.press();
        x.play (n);
        const auto slow = x.play (n);
        between ("  also when read an octave down: left plus right", fromDb ([&] { Signal s = slow.r; for (auto& v : s) v = -v; return apart (slow.l, s); }()), 0, 1.0e-6);
        between ("  and it is not silent there, dBFS", db (peak (slow.l, 0, 480)), -20, 0);
    }
    {
        // Both sides the same at first, then not.
        Loop x;
        const Signal a = noise (48000, 0.5, 54), c = noise (48000, 0.5, 55);
        Signal b = a;
        for (size_t i = 17000; i < b.size(); ++i) b[i] = c[i];
        x.record (a, b);
        x.play (part (a, 0, 4800), part (b, 0, 4800));
        x.play (48000 - 4800);
        const auto again = x.play (48000);
        between ("sides that part after 17000 samples: second pass minus recording", fromDb (std::max (apart (again.l, a), apart (again.r, b))), 0, 1.0e-6);
        // The same with another pitch, read between the samples across that place.
        x.set ("slices", 1).set ("length", 1).set ("smoothing", 0).set ("pitch", 100).set ("interval1", -12).set ("interval2", -12);
        x.press();
        x.play (48000);
        const auto slow = x.play (48000);
        double worst = 0.0;
        for (int i = 200; i < 47000; i += 2) worst = std::max ({ worst, (double) std::abs (slow.l[(size_t) i] - a[(size_t) i / 2]), (double) std::abs (slow.r[(size_t) i] - b[(size_t) i / 2]) });
        between ("  an octave down: every other sample is one of the recording", worst, 0, 1.0e-6);
        // Also between the samples, where twelve of them are read at once. Over the first 5 ms the
        // right side has a place of its own.
        between ("  and both sides are the same until they part", fromDb (apart (slow.l, slow.r, 200, 2 * 17000 - 300)), 0, 1.0e-6);
    }
}

void sequence()
{
    std::printf ("\nutility.shuffle-loop: the sequence\n");
    {
        Loop x;
        x.dials (50, 0, 0, 0).set ("drift", 100);
        x.record (ladder (8));
        const int steps = 20000;
        const auto out = x.play (steps * kSlice).l;
        int moved = 0, odd = 0; std::array<int, 8> seen {};
        for (int i = 0; i < steps; ++i) { const int s = sliceAt (out, i); if (s < 0 || s > 7) { ++odd; continue; } moved += s != i % 8; ++seen[(size_t) s]; }
        near ("Shuffle 50, 8 slices, 20000 steps: out of place, %", 100.0 * moved / steps, 43.75, 1.5);
        near ("  steps that are no slice at all", odd, 0, 0);
        between ("  rarest slice, share of an eighth", 8.0 * *std::min_element (seen.begin(), seen.end()) / steps, 0.93, 1);
    }
    {
        Loop x;
        x.dials (100, 0, 0, 0).set ("drift", 100);
        x.record (ladder (8));
        const int passes = 1000;
        const auto out = x.play (passes * 8 * kSlice).l;
        int same = 0;
        for (int i = 8; i < passes * 8; ++i) same += sliceAt (out, i) == sliceAt (out, i - 8);
        near ("Drift 100, 1000 passes: steps equal to the pass before by chance, %", 100.0 * same / ((passes - 1) * 8), 12.5, 1.5);
    }
    {
        Loop x;
        x.dials (100, 0, 0, 0).set ("drift", 25);
        x.record (ladder (8));
        const int passes = 1000;
        const auto out = x.play (passes * 8 * kSlice).l;
        int same = 0;
        for (int i = 8; i < passes * 8; ++i) same += sliceAt (out, i) == sliceAt (out, i - 8);
        near ("Drift 25: steps equal to the pass before, %", 100.0 * same / ((passes - 1) * 8), 100.0 - 25.0 * 7 / 8, 1.5);
    }
    {
        Loop x;
        x.dials (50, 50, 50, 50).set ("drift", 0).set ("smoothing", 50);
        const Signal a = noise (24000, 0.5, 56), b = noise (24000, 0.5, 57);
        x.record (a, b);
        x.play (24000);
        const auto first = x.play (24000);
        double worst = 0.0;
        for (int i = 0; i < 9; ++i) { const auto next = x.play (24000); worst = std::max ({ worst, fromDb (apart (next.l, first.l)), fromDb (apart (next.r, first.r)) }); }
        between ("Drift 0, ten passes with everything at 50 %: largest difference", worst, 0, 1.0e-6);
        between ("  and it is not the recording, dBFS", apart (first.l, a), -20, 10);
        x.play (24001); // past the 300 ms in which a second press would stop
        x.press();
        x.play (24000 - 1);
        between ("  a press while playing draws another one, dBFS", apart (x.play (24000).l, first.l), -20, 10);
    }
    {
        Loop x;
        x.dials (0, 0, 0, 100);
        x.record (ladder (8));
        const auto out = x.play (24 * kSlice).l;
        int wrong = 0;
        for (int i = 0; i < 24; ++i) wrong += sliceAt (out, i) != 0;
        near ("Repeat 100: steps that are not the first slice", wrong, 0, 0);
        x.dials (100, 0, 0, 30).set ("drift", 100).set ("length", 32).set ("slices", 8);
        const int steps = 32 * 600;
        const auto more = x.play (steps * kSlice).l;
        int same = 0, count = 0;
        for (int i = 33; i < steps; ++i) if (i % 32 != 0) { ++count; same += sliceAt (more, i) == sliceAt (more, i - 1); }
        near ("Repeat 30 with Shuffle 100: steps like the one before, %", 100.0 * same / count, 30.0 + 70.0 / 8.0, 1.5);
    }
    {
        // Slice 1 is a constant, slice 2 is silent, and only slice 1 is played: every step begins
        // with a sine-shaped fade whose length is half of Smoothing times the slice.
        for (auto [smoothing, fade] : { std::pair { 100.0, 2400 }, { 40.0, 960 }, { 0.0, 96 } })
        {
            Loop x;
            x.dials (0, 0, 0, 100).set ("slices", 2).set ("length", 2).set ("smoothing", smoothing);
            Signal in = constant (9600, 0.5);
            for (size_t i = 4800; i < in.size(); ++i) in[i] = 0.0f;
            x.record (in);
            x.play (part (in, 0, 4800), part (in, 0, 4800)); x.play (4800);
            const auto out = x.play (4800).l;
            char name[96]; std::snprintf (name, sizeof name, "Smoothing %g: half way through a fade of %d samples", smoothing, fade);
            near (name, out[(size_t) (fade / 2)], 0.5 * std::sin (0.25 * kPi), 0.001);
            near ("  just after it", out[(size_t) (fade + 2)], 0.5, 1.0e-5);
        }
    }
    {
        // Two recordings of different length are not shuffled alike.
        Loop x, y;
        x.dials (100, 0, 0, 0).set ("length", 32); y.dials (100, 0, 0, 0).set ("length", 32);
        constexpr int longer = kSlice + 10;
        Signal other;
        for (int k = 0; k < 8; ++k) other.insert (other.end(), (size_t) longer, 0.05f * (float) (k + 1));
        x.record (ladder (8)); y.record (other);
        const auto a = x.play (32 * kSlice).l, b = y.play (32 * longer).l;
        int same = 0, slices = 0;
        for (int i = 0; i < 32; ++i)
        {
            const int s = sliceAt (a, i), t = (int) std::lround (b[(size_t) (i * longer + 300)] / 0.05) - 1;
            same += s == t; slices += s >= 0 && s < 8 && t >= 0 && t < 8;
        }
        near ("two recordings of different length: steps of both that are slices", slices, 32, 0);
        between ("  steps with the same slice in both", same, 0, 14);
    }
    {
        Loop x;
        x.record (ladder (8));
        int wrong = 0;
        for (int i = 0; i < 24; ++i) { x.play (240); wrong += x.u.fx().readout (2) != (float) (i % 8 + 1); x.play (240); }
        near ("readout Step: wrong ones out of 24", wrong, 0, 0);
    }
    {
        Loop x;
        x.set ("length", 5);
        x.record (ladder (8));
        const auto out = x.play (15 * kSlice).l;
        int wrong = 0;
        for (int i = 0; i < 15; ++i) wrong += sliceAt (out, i) != i % 5;
        near ("Length 5 of 8 slices: steps that are not 0 1 2 3 4 0 ...", wrong, 0, 0);
    }
}

void pitches()
{
    std::printf ("\nutility.shuffle-loop: pitch and direction\n");
    for (auto [tones, want] : { std::pair { 12.0, 2000.0 }, { 7.0, 1498.307 }, { 0.0, 1000.0 }, { -5.0, 749.154 }, { -12.0, 500.0 } })
    {
        Loop x;
        x.set ("slices", 1).set ("length", 1).set ("pitch", 100).set ("interval1", tones).set ("interval2", tones);
        x.record (sine (second, fs, 1000.0, 0.5));
        const auto out = x.play (second).l;
        char name[64]; std::snprintf (name, sizeof name, "1 kHz, both intervals %+g: Hz", tones);
        near (name, pitch (out, 4800, 14400, fs, want), want, 0.001 * want);
        near ("  level, dB", level (out, 4800, 14400, fs, want), db (0.5), 0.1);
    }
    {
        // Both intervals in turn: a step plays one of them.
        Loop x;
        x.set ("slices", 1).set ("length", 1).set ("pitch", 100).set ("interval1", -12).set ("interval2", 12).set ("drift", 100);
        x.record (sine (4800, fs, 1000.0, 0.5));
        const auto out = x.play (1000 * 4800).l;
        int low = 0, high = 0;
        for (int i = 0; i < 1000; ++i) { const double a = std::abs (tone (out, i * 4800 + 600, 1200, fs, 500)), b = std::abs (tone (out, i * 4800 + 600, 1200, fs, 2000)); if (a > 0.4 && b < 0.1) ++low; if (b > 0.4 && a < 0.1) ++high; }
        near ("intervals -12 and +12, 1000 steps: share of the first, %", 0.1 * low, 50, 5);
        near ("  steps with one of them, %", 0.1 * (low + high), 100, 0);
    }
    {
        // A tone that rises from 500 to 3500 Hz within the loop.
        Signal rise ((size_t) second);
        for (int i = 0; i < second; ++i) { const double t = i / fs; rise[(size_t) i] = (float) (0.5 * std::sin (2.0 * kPi * (500.0 * t + 1500.0 * t * t))); }
        const auto direction = [&] (double reverse)
        {
            Loop x;
            x.set ("reverse", reverse);
            x.record (rise);
            x.play (second);
            const auto out = x.play (second).l;
            int falls = 0;
            for (int s = 0; s < 8; ++s)
            {
                const double from = 500.0 + 3000.0 * (reverse > 50 ? s + 0.7 : s + 0.3) / 8.0, to = 500.0 + 3000.0 * (reverse > 50 ? s + 0.3 : s + 0.7) / 8.0;
                falls += pitch (out, s * 6000 + 1500, 600, fs, from) > pitch (out, s * 6000 + 3900, 600, fs, to);
            }
            return falls;
        };
        near ("Reverse 100 with a rising tone: falling steps out of 8", direction (100), 8, 0);
        near ("Reverse 0: falling steps", direction (0), 0, 0);
        Loop x;
        x.set ("reverse", 100).set ("slices", 1).set ("length", 1);
        const Signal a = noise (24000, 0.5, 58);
        x.record (a);
        x.play (part (a, 0, 4800), part (a, 0, 4800)); x.play (24000 - 4800);
        const auto out = x.play (24000).l;
        Signal back (a.rbegin(), a.rend());
        between ("  one slice backwards is the recording backwards, dBFS", apart (out, back, 96), -400, -120);
    }
    {
        Loop x;
        x.set ("slices", 1).set ("length", 1).set ("pitch", 100).set ("interval1", 12).set ("interval2", 12);
        x.record (sine (second, fs, 15000.0, 0.5));
        const auto out = x.play (second).l;
        between ("15 kHz an octave up: what is left, dB against the recording", db (rms (out, 2400, 19200) / (0.5 / std::sqrt (2.0))), -400, -60);
        Loop y;
        y.set ("slices", 1).set ("length", 1).set ("pitch", 100).set ("interval1", -12).set ("interval2", -12);
        y.record (sine (second, fs, 10000.0, 0.5));
        const auto low = y.play (second).l;
        near ("10 kHz an octave down: level of 5 kHz, dB", level (low, 4800, 24000, fs, 5000) - db (0.5), 0.0, 0.1);
        between ("  its image at 19 kHz, dB", level (low, 4800, 24000, fs, 19000) - level (low, 4800, 24000, fs, 5000), -400, -60);
    }
    {
        // Every kind of joint on a held tone. Neighbouring slices need not be in phase, so
        // the level may move, but nothing may jump.
        Loop x;
        x.dials (60, 60, 50, 20).set ("drift", 100).set ("smoothing", 0).set ("slices", 16).set ("length", 16);
        x.record (sine (second, fs, 220.0, 0.3));
        const auto out = x.play (20 * second).l;
        const double w = 2.0 * kPi * 440.0 / fs, fade = 0.5 * kPi / 96.0;
        // Two tones under fades of 2 ms, whose sine shape starts at full slope.
        between ("320 joints on a tone: corner beyond what the fades explain", corner (out, 4800) - w * w - 2.0 * fade, -1, 0.01);
        between ("  loudest sample against the recording, dB", db (peak (out) / 0.3), -1, 3.2);
    }
}

void controls()
{
    std::printf ("\nutility.shuffle-loop: switch, limits, filters\n");
    {
        const Signal a = noise (second, 0.5, 59), b = noise (second, 0.5, 60);
        Unit u ("utility.shuffle-loop");
        const auto out = u.run (a, b);
        between ("nothing recorded: output minus input, dBFS", std::max (apart (out.l, a), apart (out.r, b)), -400, -120);
        Loop x;
        x.press();
        const auto during = x.u.run (a, b);
        between ("while recording: output minus input, dBFS", std::max (apart (during.l, a), apart (during.r, b)), -400, -120);
        near ("  state", x.state(), 1, 0);
    }
    for (bool same : { true, false })
    {
        const int limit = same ? 60 * second : 30 * second;
        Loop x;
        x.press();
        Signal a = sine (limit + 1, fs, 100.0, 0.25), b = same ? a : sine (limit + 1, fs, 101.0, 0.25);
        x.u.run (a.data(), b.data(), limit - 1);
        near (std::string (same ? "same sides" : "different sides") + ": state one sample before the limit", x.state(), 1, 0);
        x.u.run (a.data() + limit - 1, b.data() + limit - 1, 1);
        near ("  at the limit", x.state(), 2, 0);
        near ("  samples recorded", std::round (x.length() * fs), limit, 0.5);
        x.play (64);
        between ("  tailSeconds() while playing: only the filters, a loop must end with its rig", x.u.fx().tailSeconds(), 0.05, 0.5);
    }
    {
        // Sides that part after half a minute: too late for stereo, the rest is summed.
        Loop x;
        x.press();
        Signal a = constant (31 * second, 0.25), b = a;
        for (size_t i = 30 * second + 100; i < b.size(); ++i) b[i] = 0.75f;
        x.u.run (a.data(), b.data(), (int) a.size());
        x.set ("slices", 1).set ("length", 1);
        x.press();
        near ("sides that part after 30 s: still in one loop, s", x.length(), 31.0, 1.0e-3);
        x.play (30 * second);
        near ("  the end is the mean of both", x.play (second).l[24000], 0.5, 1.0e-6);
    }
    {
        Loop x;
        const Signal a = noise (second, 0.5, 61);
        x.record (a);
        x.play (second);
        near ("playing: state", x.state(), 2, 0);
        x.press(); x.play (4800); x.press();
        const auto fade = x.play (second).l;
        near ("two presses 100 ms apart: stopped", x.state(), 3, 0);
        between ("  silent after 10 ms", peak (fade, 481), 0, 0);
        between ("  tail then, s", x.u.fx().tailSeconds(), 0, 0);
        x.press();
        const auto out = x.play (second).l;
        between ("  the next press plays from the start, dBFS", apart (out, a, 480), -400, -120);
        x.press(); x.play (19200); x.press(); x.play (64);
        near ("two presses 400 ms apart: still playing", x.state(), 2, 0);

        x.play (second);
        x.u.set ("switch", 1);
        x.play (47000);
        near ("switch held for 979 ms: state", x.state(), 2, 0);
        x.play (1100);
        near ("  for a little over a second: erased", x.state(), 0, 0);
        const auto rest = x.play (second).l;
        between ("  silent after 10 ms", peak (rest, 481), 0, 0);
        near ("  loop length", x.length(), 0, 0);
        x.u.set ("switch", 0);
        // The press that starts a recording may last as long as it wants, and so may the one that ends it.
        x.u.set ("switch", 1); x.play (70000);
        near ("  first press held for 1.5 s: still recording", x.state(), 1, 0);
        x.u.set ("switch", 0); x.play (4800); x.u.set ("switch", 1); x.play (70000);
        near ("  second press held for 1.5 s: still playing", x.state(), 2, 0);
        x.u.set ("switch", 0); x.play (4800); x.u.set ("switch", 1); x.play (50000); x.u.set ("switch", 0);
        near ("  third one held: erased", x.state(), 0, 0);
        const Signal c = noise (24000, 0.5, 62);
        x.record (c);
        x.play (24000);
        between ("  and the next recording is a new one, dBFS", apart (x.play (24000).l, c, 240), -400, -120);
    }
    {
        Loop x;
        x.record (noise (second, 0.5, 63));
        x.play (10000);
        x.u.fx().reset();
        const auto out = x.play (second);
        between ("reset() while playing: loudest sample after it", std::max (peak (out.l), peak (out.r)), 0, 0);
        near ("  state", x.state(), 0, 0);
        x.press(); x.play (1000); x.press(); x.play (64);
        near ("a recording of 21 ms is thrown away: state", x.state(), 0, 0);
    }
    {
        // Filters and level work on the loop, not on the input.
        const double low = 300, high = 3000;
        Loop x;
        x.set ("lowCut", low).set ("highCut", high).set ("playback", -6);
        Signal in ((size_t) second, 0.0f);
        const double hz[4] { 100, 300, 1000, 6000 };
        for (double f : hz) { const Signal s = sine (second, fs, f, 0.1); for (size_t i = 0; i < in.size(); ++i) in[i] += s[i]; }
        x.record (in);
        x.play (in, in);
        const auto out = x.play (in, in).l;
        double worst = 0.0;
        for (double f : hz)
        {
            const double a = std::tan (kPi * f / fs) / std::tan (kPi * low / fs), b = std::tan (kPi * f / fs) / std::tan (kPi * high / fs);
            const double want = db (0.1) - 6.0 - 10.0 * std::log10 (1.0 + 1.0 / (a * a * a * a)) - 10.0 * std::log10 (1.0 + b * b * b * b);
            worst = std::max (worst, std::abs (level (out, 4800, 24000, fs, f) - want));
        }
        between ("Low Cut 300, High Cut 3000, Playback -6: error at 4 frequencies, dB", worst, 0, 0.1);
    }
}

void speed()
{
    std::printf ("\nprocessor time at 48 kHz\n");
    const Signal a = noise (second, 0.3, 64), b = noise (second, 0.3, 65);
    Loop x;
    between ("empty, % of a core", cpuPercent (x.u, a, b), 0, 2);
    x.dials (50, 100, 50, 10).set ("interval1", 12).set ("interval2", 7).set ("smoothing", 100).set ("drift", 100).set ("lowCut", 100).set ("highCut", 5000);
    x.record (a, b);
    between ("playing, everything transposed up, Smoothing 100, filters on, %", cpuPercent (x.u, a, b), 0, 2);
    x.plain();
    between ("playing as recorded, %", cpuPercent (x.u, a, b), 0, 2);
}
} // namespace

int main()
{
    plainPlayback();
    sequence();
    pitches();
    controls();
    speed();
    return finish();
}
