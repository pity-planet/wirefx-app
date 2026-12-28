// Measures the looper against signals whose right answer is known sample by sample.
#include "../Source/dsp/core/Dsp.h"
#include "../Source/engine/Looper.h"
#include "bench/AllocationHooks.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <new>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace mr;
using dsp::kPi;
using Action = Looper::Action;
using State = Looper::State;

namespace
{
int failed = 0, total = 0;
void between (const char* name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-66s %-13.7g range %.6g .. %.6g\n", ok ? "ok  " : "FAIL", name, got, lo, hi);
}
void equal (const char* name, double got, double wanted) { between (name, got, wanted, wanted); }
void section (const char* name)
{
    static const auto start = std::chrono::steady_clock::now();
    std::printf ("\n%s (at %.1f s)\n", name, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
}

struct Frame { float l = 0.0f, r = 0.0f; };

// A sample that says when it was played: exact in a float for the first 87 seconds, also
// after the input has been added to the loop.
constexpr double kCode = 1.0 / 16777216.0;
Frame coded (int64_t n) { return { (float) ((double) n * kCode), (float) ((double) -n * kCode) }; }
int64_t decoded (float x) { return std::llround ((double) x / kCode); }

// Plays a looper offline with blocks of changing size and a sample-exact Transport.
struct Rig
{
    explicit Rig (double rate = 48000.0, double poolSeconds = 240.0) : fs (rate) { looper.prepare (fs, 512, poolSeconds); }

    void run (int64_t samples)
    {
        while (samples > 0)
        {
            const int n = (int) std::min<int64_t> (samples, block > 0 ? block : std::uniform_int_distribution<int> (1, 512) (random));
            float l[4096], r[4096], dryL[4096], dryR[4096];
            for (int i = 0; i < n; ++i)
            {
                const Frame x = source ? source (clock + i) : Frame {};
                l[i] = dryL[i] = x.l; r[i] = dryR[i] = x.r;
            }
            Transport t;
            t.bpm = bpm; t.playing = playing; t.ppq = ppqAt (clock);
            {
                const bench::AudioCall watched;
                looper.process (l, r, n, t);
            }
            if (keep) for (int i = 0; i < n; ++i) { wetL.push_back (l[i] - dryL[i]); wetR.push_back (r[i] - dryR[i]); }
            clock += n;
            samples -= n;
        }
    }
    void press (Action a, int track = 0) { if (! looper.perform (a, track)) std::printf ("queue full\n"); }
    void play (double ppq) { playing = true; startPpq = ppq; startClock = clock; }
    double ppqAt (int64_t n) const { return startPpq + (double) (n - startClock) * bpm / (60.0 * fs); }
    double clockOf (double ppq) const { return (double) startClock + (ppq - startPpq) * 60.0 * fs / bpm; }

    // Records `length` frames of `signal` into a track. The input goes on for a while, as
    // it does in life, so that the loop point can be crossfaded, and then falls silent.
    void record (int track, int64_t length, std::function<Frame (int64_t)> signal, Action end = Action::play)
    {
        source = std::move (signal);
        press (Action::record, track);
        run (length);
        press (end, track);
        run (600);
        source = nullptr;
    }
    Looper::TrackStatus status (int track = 0) const { return looper.status (track); }
    float left (int64_t n) const { return wetL[(size_t) n]; }
    float right (int64_t n) const { return wetR[(size_t) n]; }

    template <typename Fn> void change (int track, Fn&& fn) { auto s = looper.track (track); fn (s); looper.setTrack (track, s); }
    template <typename Fn> void change (Fn&& fn) { auto s = looper.settings(); fn (s); looper.setSettings (s); }

    Looper looper;
    double fs, bpm = 120.0, startPpq = 0.0;
    int64_t clock = 0, startClock = 0;
    bool playing = false, keep = true;
    int block = 0;
    std::function<Frame (int64_t)> source;
    std::mt19937 random { 7 };
    std::vector<float> wetL, wetR;
};

std::function<Frame (int64_t)> sine (double hz, double amplitude, double fs = 48000.0)
{
    return [=] (int64_t n) { const float v = (float) (amplitude * std::sin (2 * kPi * hz * (double) n / fs)); return Frame { v, v }; };
}

struct Tone { double amplitude, restDb; };   // rest: everything that is not the tone
Tone tone (const std::vector<float>& x, int64_t from, int64_t count, double hz, double fs = 48000.0)
{
    double re = 0, im = 0, power = 0;
    for (int64_t i = 0; i < count; ++i)
    {
        const double p = 2 * kPi * hz * (double) i / fs, v = x[(size_t) (from + i)];
        re += v * std::cos (p); im += v * std::sin (p); power += v * v;
    }
    const double a = 2 * std::hypot (re, im) / (double) count;
    return { a, 10 * std::log10 (std::max (power / (double) count - a * a / 2, 1.0e-20) / (a * a / 2)) };
}

// Largest bend of the waveform. A click bends it far more than the signal itself does.
double bend (const std::vector<float>& x, int64_t from, int64_t to)
{
    double worst = 0;
    for (int64_t i = from + 1; i + 1 < to; ++i) worst = std::max (worst, std::abs ((double) x[(size_t) i - 1] - 2.0 * x[(size_t) i] + x[(size_t) i + 1]));
    return worst;
}
double peakOf (const std::vector<float>& x, int64_t from, int64_t to)
{
    double worst = 0;
    for (int64_t i = from; i < to; ++i) worst = std::max (worst, (double) std::abs (x[(size_t) i]));
    return worst;
}

// ---------------------------------------------------------------------------------
void testRecording()
{
    section ("Recording and the loop point");
    {
        Rig rig;
        rig.record (0, 48000, [] (int64_t n) { return Frame { (float) (0.5 * std::sin (2 * kPi * 100 * n / 48000.0)), (float) (0.4 * std::sin (2 * kPi * 150 * n / 48000.0)) }; });
        rig.run (5 * 48000);
        double worst = 0;
        for (int64_t n = 48600; n < 5 * 48000; ++n)
            worst = std::max ({ worst, std::abs (rig.left (n) - 0.5 * std::sin (2 * kPi * 100 * n / 48000.0)), std::abs (rig.right (n) - 0.4 * std::sin (2 * kPi * 150 * n / 48000.0)) });
        between ("whole periods: error against the endless sine, five passes", worst, 0, 1.0e-7);
        equal ("length in frames", rig.status().length, 48000);
        equal ("first loop reported as master", rig.looper.master().length, 48000);
        equal ("silent while recording", peakOf (rig.wetL, 0, 48000), 0);
    }
    {
        // 103.7 Hz over 30011 frames: the loop ends in the middle of a wave.
        Rig rig;
        const auto signal = sine (103.7, 0.5);
        rig.record (0, 30011, signal);
        rig.run (4 * 30011);
        const double pure = 0.5 * std::pow (2 * kPi * 103.7 / 48000.0, 2), jump = std::abs (signal (30010).l - signal (0).l);
        between ("bend at three loop points / bend of the sine itself", bend (rig.wetL, 30011 + 600, 4 * 30011) / pure, 0, 1.5);
        between ("  the same without a crossfade would be", jump / pure, 100, 1.0e6);
        int64_t wrong = 0;
        for (int64_t n = 30011 + 600; n < 4 * 30011; ++n) if (n % 30011 >= 480 && rig.left (n) != signal (n % 30011).l) ++wrong;
        equal ("samples that differ from the recording outside the crossfade", (double) wrong, 0);
    }
    {
        Rig rig;
        rig.source = coded;
        rig.press (Action::main);
        rig.run (1000);
        rig.press (Action::main);
        rig.run (1000);
        equal ("20 ms between two presses: discarded", (double) rig.status().state, (double) State::empty);
        rig.press (Action::main);
        rig.run (10000);
        equal ("one-switch use: recording", (double) rig.status().state, (double) State::recording);
        equal ("  position while recording", rig.status().position, 10000);
        rig.press (Action::main); rig.run (6000);
        equal ("  then playing", (double) rig.status().state, (double) State::playing);
        equal ("  first pass starts with the first recorded frame", (double) decoded (rig.left (12000 + 5000)), 2000 + 5000);
        rig.press (Action::main); rig.run (100);
        equal ("  then overdubbing", (double) rig.status().state, (double) State::overdubbing);
        rig.press (Action::main); rig.run (100);
        equal ("  then playing again", (double) rig.status().state, (double) State::playing);
        rig.press (Action::stop); rig.run (1000);
        equal ("  stop", (double) rig.status().state, (double) State::stopped);
        equal ("  silent 10 ms after stop", peakOf (rig.wetL, rig.clock - 519, rig.clock), 0);
        rig.source = nullptr;
        rig.press (Action::main); rig.run (6000);
        equal ("  starts again from the beginning", (double) decoded (rig.left (rig.clock - 6000 + 5000)), 2000 + 5000);
        rig.press (Action::clear); rig.run (1000);
        equal ("  clear", (double) rig.status().state, (double) State::empty);
        equal ("  position after clear", rig.status().position, 0);
        equal ("  no memory lost", rig.looper.freeSeconds(), rig.looper.poolSeconds());
    }
    {
        Rig rig;
        rig.source = [] (int64_t n) { return n == 5000 ? Frame { NAN, INFINITY } : Frame { 0.1f, 0.1f }; };
        rig.press (Action::record); rig.run (10000); rig.press (Action::play); rig.run (600);
        rig.source = nullptr;
        rig.run (20000);
        between ("a broken input sample does not get into the loop", peakOf (rig.wetL, 11000, 30000), 0.0999, 0.1001);
    }
}

void testOverdub()
{
    section ("Overdub, decay, undo");
    {
        // The same place is entered and left exactly one pass apart: the two ramps add up to one.
        Rig rig;
        rig.record (0, 24000, [] (int64_t) { return Frame {}; });
        rig.run (3000);
        rig.source = [] (int64_t) { return Frame { 0.25f, -0.5f }; };
        rig.press (Action::overdub); rig.run (24000); rig.press (Action::overdub); rig.run (1000);
        rig.source = nullptr;
        rig.run (24000);
        const int64_t from = rig.clock;
        rig.run (24000);
        double worst = 0;
        for (int64_t n = from; n < from + 24000; ++n) worst = std::max ({ worst, std::abs (rig.left (n) - 0.25), std::abs (rig.right (n) + 0.5) });
        between ("one full pass of a constant: largest error anywhere", worst, 0, 1.0e-6);
    }
    {
        Rig rig;
        rig.change (0, [] (auto& s) { s.decay = 0.5f; });
        rig.record (0, 24000, [] (int64_t) { return Frame {}; });
        rig.run (24000 - 600);
        const int64_t start = rig.clock;
        rig.source = [=] (int64_t n) { return n == start + 5000 ? Frame { 0.8f, 0.8f } : Frame {}; };
        rig.press (Action::overdub);
        rig.run (5 * 24000);
        double worst = 0;
        for (int pass = 1; pass < 5; ++pass) worst = std::max (worst, std::abs (rig.left (start + 5000 + pass * 24000) - 0.8 * std::pow (0.5, pass - 1)));
        between ("50 % decay: error of 0.8, 0.4, 0.2, 0.1", worst, 0, 1.0e-6);
        equal ("  the live input is not doubled", rig.left (start + 5000), 0);
    }
    {
        std::mt19937 random (3);
        std::uniform_real_distribution<float> noise (-0.3f, 0.3f);
        std::vector<Frame> material (200000);
        for (auto& f : material) f = { noise (random), noise (random) };
        Rig rig;
        rig.record (0, 40000, [&] (int64_t n) { return material[(size_t) n]; });
        rig.run (79400);
        const auto pass = [&rig] { const auto from = rig.wetL.size(); rig.run (40000); return std::vector<float> (rig.wetL.begin() + (std::ptrdiff_t) from, rig.wetL.end()); };
        const auto before = pass();
        rig.source = [&] (int64_t n) { return material[(size_t) n - 100000]; };
        rig.press (Action::overdub); rig.run (90000); rig.press (Action::overdub); rig.run (30000);
        rig.source = nullptr;
        const auto dubbed = pass();
        equal ("overdub changed the loop", before == dubbed, 0);
        equal ("  undo is offered", rig.status().canUndo, 1);
        rig.press (Action::undo); rig.run (40000);
        equal ("undo brings back every bit", before == pass(), 1);
        rig.press (Action::redo); rig.run (40000);
        equal ("redo brings back every bit", dubbed == pass(), 1);
        rig.press (Action::undoRedo); rig.run (40000);
        equal ("one switch for both", before == pass(), 1);
        rig.press (Action::undo); rig.run (40000);
        equal ("a second undo does nothing", before == pass(), 1);
        rig.press (Action::clear); rig.press (Action::undoRedo); rig.run (1000);
        equal ("undo after clear does nothing", (double) rig.status().state, (double) State::empty);
        equal ("no memory lost", rig.looper.freeSeconds(), rig.looper.poolSeconds());
    }
    {
        // Undo and redo while a sine plays must not click.
        Rig rig;
        rig.record (0, 48000, sine (100, 0.5));
        rig.run (1000);
        rig.source = sine (100, 0.25);
        rig.press (Action::overdub); rig.run (48000); rig.press (Action::overdub); rig.run (1000);
        rig.source = nullptr;
        rig.run (48000);
        const int64_t from = rig.clock;
        for (int i = 0; i < 6; ++i) { rig.press (Action::undoRedo); rig.run (7013); }
        const double pure = 0.75 * std::pow (2 * kPi * 100 / 48000.0, 2);
        between ("bend while switching undo and redo / bend of the sine", bend (rig.wetL, from, rig.clock) / pure, 0, 1.5);
    }
    {
        // A bouncing switch: off and on again before the end has faded.
        Rig rig;
        rig.record (0, 48000, sine (100, 0.5));
        rig.run (1000);
        const auto pass = [&rig] { rig.run (48000 - rig.clock % 48000); const auto from = rig.wetL.size(); rig.run (48000); return std::vector<float> (rig.wetL.begin() + (std::ptrdiff_t) from, rig.wetL.end()); };
        const auto before = pass();
        rig.source = sine (100, 0.25);
        rig.press (Action::overdub); rig.run (20000); rig.press (Action::overdub); rig.run (200);
        rig.press (Action::overdub); rig.run (5000); rig.press (Action::overdub); rig.run (1000);
        rig.source = nullptr;
        between ("overdub off and on within 4 ms: no gap or click, bend ratio", bend (pass(), 0, 48000) / (0.75 * std::pow (2 * kPi * 100 / 48000.0, 2)), 0, 1.5);
        rig.press (Action::undo); rig.run (1000);
        equal ("  undo takes back both parts, every bit", before == pass(), 1);
    }
    {
        // Straight from recording into overdub: the loop point is still being made.
        Rig rig;
        const auto signal = sine (103.7, 0.5);
        rig.change ([] (auto& s) { s.overdubAfterRecord = true; });
        rig.source = signal;
        rig.press (Action::main); rig.run (30011); rig.press (Action::main); rig.run (200);
        equal ("record straight into overdub", (double) rig.status().state, (double) State::overdubbing);
        rig.run (9800);
        rig.press (Action::main); rig.run (600);
        rig.source = nullptr;
        rig.press (Action::undo); rig.run (30011);
        const int64_t from = rig.clock;
        rig.run (2 * 30011);
        int64_t wrong = 0;
        for (int64_t n = from; n < rig.clock; ++n) if (const int64_t p = n % 30011; p >= 480 && rig.left (n) != signal (p).l) ++wrong;
        equal ("  undo leaves the plain recording, wrong samples", (double) wrong, 0);
        between ("  and its loop point is clean, bend ratio", bend (rig.wetL, from, rig.clock) / (0.5 * std::pow (2 * kPi * 103.7 / 48000.0, 2)), 0, 1.5);
        rig.press (Action::redo); rig.run (30011);
        const int64_t again = rig.clock;
        rig.run (2 * 30011);
        double worst = 0;
        for (int64_t n = again; n < rig.clock; ++n) if (const int64_t p = n % 30011; p >= 480 && p < 9900) worst = std::max (worst, (double) std::abs (rig.left (n) - (signal (p).l + signal (p + 30011).l)));
        between ("  redo has both layers, error", worst, 0, 1.0e-6);
    }
    {
        // The player hears the loop late and is heard late: 300 samples altogether.
        Rig rig;
        rig.change ([] (auto& s) { s.latencySamples = 300; });
        rig.record (0, 24000, [] (int64_t n) { return n == 6000 ? Frame { 0.5f, 0.5f } : Frame {}; });
        rig.run (24000 - 600);
        rig.source = [&] (int64_t n) { return Frame { rig.left (n - 300 - 24000), 0.0f }; };   // plays along perfectly
        rig.run (24000);
        rig.press (Action::overdub); rig.run (24000); rig.press (Action::overdub);
        rig.source = nullptr;
        rig.run (48000);
        equal ("latency compensation: both notes fall on the same frame", rig.left (4 * 24000 + 6000), 1.0);
        equal ("  and nothing 300 frames later", rig.left (4 * 24000 + 6300), 0.0);
    }
}

void testTrackControls()
{
    section ("Level, pan, mute, fades, one-shot");
    {
        Rig rig;
        rig.record (0, 24000, [] (int64_t) { return Frame { 0.5f, 0.25f }; });
        rig.run (1000);
        const auto settled = [&rig] { rig.run (9600); return std::pair (rig.wetL.back(), rig.wetR.back()); };
        rig.change (0, [] (auto& s) { s.levelDb = -6.0f; });
        between ("level -6 dB", dsp::gainToDb (settled().first / 0.5), -6.001, -5.999);
        rig.change ([] (auto& s) { s.levelDb = -6.0f; });
        between ("  and -6 dB for all tracks", dsp::gainToDb (settled().first / 0.5), -12.001, -11.999);
        rig.change ([] (auto& s) { s.levelDb = 0.0f; });
        rig.change (0, [] (auto& s) { s.levelDb = 0.0f; s.pan = 1.0f; });
        auto out = settled();
        between ("pan right: left side", std::abs (out.first), 0, 1.0e-6); between ("  right side keeps its level", out.second, 0.249999, 0.250001);
        rig.change (0, [] (auto& s) { s.pan = -0.5f; });
        out = settled();
        between ("pan half left: left side", out.first, 0.499999, 0.500001); between ("  right side, cosine law", out.second / 0.25, 0.70710, 0.70712);
        rig.change (0, [] (auto& s) { s.pan = 0.0f; });
        rig.press (Action::mute);
        between ("mute", std::abs (settled().first), 0, 1.0e-6);
        rig.press (Action::mute);
        between ("unmute", settled().first, 0.499999, 0.500001);
        between ("no step while turning controls: largest sample-to-sample change", [&] { double w = 0; for (size_t i = 2000; i < rig.wetL.size(); ++i) w = std::max (w, (double) std::abs (rig.wetL[i] - rig.wetL[i - 1])); return w; }(), 0, 0.002);
    }
    {
        Rig rig;
        rig.change (0, [] (auto& s) { s.fadeInSeconds = 0.5f; s.fadeOutSeconds = 0.25f; });
        rig.record (0, 24000, [] (int64_t) { return Frame { 0.5f, 0.5f }; }, Action::stop);
        rig.run (1000);
        rig.press (Action::play);
        int64_t from = rig.clock;
        rig.run (48000);
        between ("fade in 0.5 s: gain half way (quarter)", rig.left (from + 12000) / 0.5, 0.2499, 0.2501);
        between ("  at the end", rig.left (from + 24010) / 0.5, 0.99999, 1.00001);
        rig.press (Action::stop);
        from = rig.clock;
        rig.run (11000);
        equal ("fade out: still running", rig.status().fading && rig.status().state == State::playing, 1);
        rig.run (3000);
        between ("fade out 0.25 s: gain half way (quarter)", rig.left (from + 6000) / 0.5, 0.2499, 0.2501);
        equal ("  silent and stopped afterwards", rig.left (from + 12001) == 0.0f && rig.status().state == State::stopped, 1);
        rig.press (Action::play); rig.run (30000); rig.press (Action::stop); rig.run (100); rig.press (Action::stop); rig.run (600);
        equal ("a second stop does not wait for the fade", (double) rig.status().state, (double) State::stopped);
    }
    {
        Rig rig;
        rig.change (0, [] (auto& s) { s.oneShot = true; });
        rig.record (0, 20000, coded);
        rig.run (5000);
        equal ("one-shot waits after recording", rig.status().state == State::stopped && peakOf (rig.wetL, 20000, 25000) == 0, 1);
        rig.press (Action::play);
        int64_t from = rig.clock;
        rig.run (30000);
        equal ("one-shot plays from its beginning", (double) decoded (rig.left (from + 3000)), 3000);
        equal ("  to its end", (double) decoded (rig.left (from + 19999)), 19999);
        equal ("  and stops, silent after the 10 ms fade", rig.status().state == State::stopped && peakOf (rig.wetL, from + 20480, rig.clock) == 0, 1);
        rig.press (Action::play); rig.run (8000); rig.press (Action::play);
        from = rig.clock;
        rig.run (5000);
        equal ("fired again while it plays: from the beginning", (double) decoded (rig.left (from + 3000)), 3000);
    }
}

void testDirectionAndSpeed()
{
    section ("Reverse and speed");
    {
        Rig rig;
        rig.record (0, 30000, coded);
        rig.run (10000 - 600);
        rig.press (Action::reverse);
        int64_t from = rig.clock;     // at frame 10000
        rig.run (50000);
        int64_t wrong = 0;
        for (int64_t k = 480; k < 50000; ++k) { const int64_t p = ((10000 - k) % 30000 + 30000) % 30000; if (p >= 480 && decoded (rig.left (from + k)) != p) ++wrong; }
        equal ("reverse from where it is: wrong samples in 50000", (double) wrong, 0);
        rig.press (Action::reverse);  // at frame 20000
        from = rig.clock;
        rig.run (9000);
        equal ("forwards again: goes on from there", (double) decoded (rig.left (from + 2000)), 22000);
    }
    {
        Rig rig;
        rig.record (0, 48000, sine (1000, 0.5));
        rig.press (Action::halfSpeed); rig.run (1000);
        int64_t from = rig.clock;
        rig.run (96000);
        Tone t = tone (rig.wetL, from, 96000, 500);
        between ("half speed: 1 kHz becomes 500 Hz, level", t.amplitude / 0.5, 0.9999, 1.0001);
        between ("  everything else, dB", t.restDb, -200, -80);
        rig.press (Action::doubleSpeed); rig.run (1000);
        from = rig.clock;
        rig.run (48000);
        t = tone (rig.wetL, from, 48000, 2000);
        between ("double speed: 2 kHz, level", t.amplitude / 0.5, 0.9999, 1.0001);
        between ("  everything else, dB", t.restDb, -200, -80);
        equal ("  switch is one of three", (double) rig.status().speed, (double) Looper::Speed::twice);
    }
    {
        // 15 kHz at double speed would be 30 kHz, which must not come back as 18 kHz.
        Rig rig;
        rig.record (0, 48000, sine (15000, 0.5));
        rig.press (Action::doubleSpeed); rig.run (1000);
        const int64_t from = rig.clock;
        rig.run (24000);
        between ("double speed: alias of 15 kHz, dB", dsp::gainToDb (peakOf (rig.wetL, from, rig.clock) / 0.5), -200, -75);
        Rig low;
        low.record (0, 48000, sine (9000, 0.5));
        low.press (Action::doubleSpeed); low.run (1000);
        low.run (48000);
        between ("  9 kHz plays as 18 kHz, level in dB", dsp::gainToDb (tone (low.wetL, low.clock - 48000, 48000, 18000).amplitude / 0.5), -0.05, 0.05);
    }
    {
        Rig rig;
        rig.record (0, 48000, sine (100, 0.5));
        rig.run (3000);
        const int64_t from = rig.clock;
        for (Action a : { Action::halfSpeed, Action::reverse, Action::doubleSpeed, Action::reverse, Action::doubleSpeed, Action::reverse, Action::reverse }) { rig.press (a); rig.run (6007); }
        between ("bend during seven changes / bend of the sine at double speed", bend (rig.wetL, from, rig.clock) / (0.5 * std::pow (2 * kPi * 200 / 48000.0, 2)), 0, 1.6);
    }
    // Overdubbing at another speed or backwards: every frame must hold the input of the
    // moment in which the loop passed it.
    struct Case { const char* name; Looper::Speed speed; bool reverse; double rate; };
    for (const Case c : { Case { "overdub at half speed", Looper::Speed::half, false, 0.5 }, Case { "overdub at double speed", Looper::Speed::twice, false, 2.0 },
                          Case { "overdub in reverse", Looper::Speed::normal, true, -1.0 }, Case { "overdub in reverse at half speed", Looper::Speed::half, true, -0.5 } })
    {
        Rig rig;
        rig.change (0, [&] (auto& s) { s.speed = c.speed; s.reverse = c.reverse; });
        rig.record (0, 48000, [] (int64_t) { return Frame {}; }, Action::stop);
        rig.press (Action::play); rig.run (1000);
        const int64_t dub = rig.clock;
        const double place = (c.reverse ? 47999 : 0) + 1000 * c.rate;
        rig.source = sine (440, 0.5);
        rig.press (Action::overdub); rig.run (20000); rig.press (Action::overdub); rig.run (1000);
        rig.source = nullptr;
        rig.change (0, [] (auto& s) { s.speed = Looper::Speed::normal; s.reverse = false; });
        rig.press (Action::stop); rig.run (1000); rig.press (Action::play);
        const int64_t from = rig.clock;
        rig.run (48000);
        double worst = 0;
        for (int64_t p = 1000; p < 47000; ++p)
        {
            double after = ((double) p - place) / c.rate;            // when the overdub passed frame p
            if (after < 0) after += 48000 / std::abs (c.rate);
            if (after < 600 || after > 19900) continue;
            worst = std::max (worst, std::abs (rig.left (from + p) - 0.5 * std::sin (2 * kPi * 440 * ((double) dub + after) / 48000.0)));
        }
        between ((std::string (c.name) + ": error against the ideal, dB").c_str(), dsp::gainToDb (worst / 0.5), -300, -75);
    }
}

void testGrid()
{
    section ("Count-in and quantising");
    {
        Rig rig;                       // 120 bpm, Transport stopped
        rig.change ([] (auto& s) { s.countInBeats = 4; });
        rig.source = coded;
        rig.run (777);
        rig.press (Action::record);
        rig.run (24000 * 2 + 100);
        equal ("count-in: beats left after two and a bit", rig.status().beatsLeft, 2);
        rig.run (24000 * 2 + 20000);
        rig.press (Action::play);
        const int64_t end = rig.clock;
        rig.run (10000);
        equal ("  recording began after exactly four beats, sample", (double) decoded (rig.left (end + 5000)) - 5000, 777 + 4 * 24000);
        int clicks = 0;
        for (int64_t n = 1; n < end; ++n) if (std::abs (rig.left (n)) > 0.01f && peakOf (rig.wetL, std::max<int64_t> (0, n - 2000), n) < 0.01) ++clicks;
        equal ("  clicks heard", clicks, 4);
        equal ("  first click on the press", peakOf (rig.wetL, 0, 777) == 0 && peakOf (rig.wetL, 777, 800) > 0, 1);
        rig.press (Action::record, 1); rig.run (100);
        rig.press (Action::record, 1); rig.run (100);
        equal ("  pressed again: called off", (double) rig.status (1).state, (double) State::empty);
    }
    // Tempo with a bar that is not a whole number of samples: 98209.718...
    const double bar = 4 * 60.0 / 117.3 * 48000.0;
    {
        Rig rig;
        rig.bpm = 117.3;
        rig.change ([] (auto& s) { s.quantise = Looper::Quantise::bar; });
        rig.source = coded;
        rig.play (0.37);
        rig.run (30000);
        rig.press (Action::record); rig.run (100);
        equal ("waits for the bar", rig.status().state == State::armed && rig.status().waiting == Looper::Waiting::grid, 1);
        rig.run ((int64_t) (rig.clockOf (12.0) + 0.3 * bar / 4) - rig.clock);     // two bars, pressed 0.3 beats late
        rig.press (Action::play);
        const int64_t end = rig.clock;
        rig.run (20000);
        equal ("two bars, end pressed late: length", rig.status().length, std::round (2 * bar));
        // Every sample tells when it was played, the status which frame of the loop it is.
        const int64_t heard = decoded (rig.left (end + 19999));
        between ("  frame 0 was played on the bar line, samples off", (double) (heard - (rig.status().position - 1)) - rig.clockOf (4.0), -0.51, 0.51);
        between ("  and comes back exactly two bars later, samples off", (double) (end + 19999) - 2 * bar - (double) heard, -1.0, 1.0);
        equal ("  known to be eight quarters", rig.looper.master().quarters, 8);
        equal ("  and locked to the Transport", rig.looper.master().locked, 1);
        between ("  tempo of the loop", rig.looper.tempoForLoop(), 117.2999999, 117.3000001);
    }
    {
        Rig rig;
        rig.bpm = 117.3;
        rig.change ([] (auto& s) { s.quantise = Looper::Quantise::bar; });
        rig.source = coded;
        rig.play (0.0);
        rig.run ((int64_t) rig.clockOf (4.0) + 2400);                              // 50 ms too late
        rig.press (Action::record); rig.run (10);
        equal ("50 ms after the line still counts: records at once", (double) rig.status().state, (double) State::recording);
        rig.run ((int64_t) (rig.clockOf (8.0) - 0.4 * bar / 4) - rig.clock);       // and the end too early
        rig.press (Action::play); rig.run (100);
        equal ("  end pressed early: goes on to the line", rig.status().state == State::recording && rig.status().waiting == Looper::Waiting::length, 1);
        rig.run (60000);
        equal ("  one bar long", rig.status().length, std::round (bar));
        const int64_t heard = decoded (rig.left (rig.clock - 1));
        between ("  with what was played from the line on, samples off", (double) (heard - (rig.status().position - 1)) - rig.clockOf (4.0), -0.51, 0.51);
    }
    {
        // What is played to a click arrives 300 samples late. The loop has to start with it.
        Rig rig;
        rig.change ([] (auto& s) { s.quantise = Looper::Quantise::bar; s.latencySamples = 300; });
        rig.source = coded;
        rig.play (0.0);
        rig.run (50000);
        rig.press (Action::record); rig.run (150000);
        rig.press (Action::play); rig.run (60000);
        equal ("latency on the grid: length", rig.status().length, 96000);
        equal ("  what arrived 300 late sounds on time in the loop", (double) decoded (rig.left (192000 + 10000)), 96000 + 300 + 10000);
        rig.press (Action::record, 1); rig.run (288300 + 95000 - rig.clock);     // from the bar at 288000
        rig.press (Action::play, 1); rig.press (Action::stop, 0); rig.run (120000);
        const int64_t last = rig.clock - 1;
        equal ("  the same for a second track", rig.status (1).length, 96000);
        equal ("  on time as well", (double) ((decoded (rig.left (last)) - 300 - last) % 96000), 0);
    }
    {
        // Two bars, stopped and started again on an odd bar while the drums go on.
        Rig rig;
        rig.change ([] (auto& s) { s.quantise = Looper::Quantise::bar; });
        rig.source = coded;
        rig.play (0.0);
        rig.press (Action::record); rig.run (192000); rig.press (Action::play); rig.run (50000);
        rig.press (Action::stop); rig.run (96000);
        equal ("stopped on the bar", (double) rig.status().state, (double) State::stopped);
        rig.source = nullptr;
        rig.press (Action::play); rig.run (200000);
        // Pressed at 338000: bar five, at 384000, is the second half of the old place.
        equal ("started on an odd bar: from its beginning", (double) decoded (rig.left (384000 + 10000)), 10000);
        equal ("  and still locked", rig.looper.master().locked, 1);
    }
    {
        Rig rig;                       // seven eighths
        rig.change ([] (auto& s) { s.quantise = Looper::Quantise::bar; s.beatQuarters = 0.5; s.beatsPerBar = 7; });
        rig.source = coded;
        rig.play (0.0);
        rig.run (20000);
        rig.press (Action::record);
        rig.run ((int64_t) rig.clockOf (7.0) + 2000 - rig.clock);
        rig.press (Action::play); rig.run (10000);
        equal ("7/8: one bar is 3.5 quarters", rig.status().length, 84000);
        equal ("  and starts at quarter 3.5", (double) decoded (rig.left ((int64_t) rig.clockOf (7.0) + 5000)) - 5000, 84000);
    }
    {
        Rig rig;
        rig.record (0, 48000, coded);
        rig.change ([] (auto& s) { s.quantise = Looper::Quantise::beat; });
        rig.play (0.0);
        const int64_t origin = rig.clock;
        rig.run (30000);
        rig.press (Action::stop); rig.run (17900);
        equal ("stop waits for the beat", (double) rig.status().state, (double) State::playing);
        rig.run (700);
        equal ("  and comes on it", rig.status().state == State::stopped && peakOf (rig.wetL, origin + 48000 + 480, rig.clock) == 0 && rig.left (origin + 47999) != 0.0f, 1);
        rig.run (origin + 80000 - rig.clock);
        rig.press (Action::play); rig.run (20000);
        equal ("play starts on the beat", peakOf (rig.wetL, origin + 80000, origin + 96000) == 0 && rig.left (origin + 96100) != 0.0f, 1);
        rig.run (origin + 108000 - rig.clock);
        rig.press (Action::stop); rig.run (50);
        equal ("stop between two beats waits", (double) rig.status().state, (double) State::playing);
        rig.press (Action::stop); rig.run (600);
        equal ("  a second stop does not", (double) rig.status().state, (double) State::stopped);
        rig.press (Action::play); rig.run (10); rig.press (Action::play); rig.run (48000);
        equal ("a second play calls it off", (double) rig.status().state, (double) State::stopped);
    }
    {
        Rig rig;
        rig.change ([] (auto& s) { s.countInBeats = 4; s.quantise = Looper::Quantise::bar; s.clickDb = -60.0f; });
        rig.source = coded;
        rig.play (0.0);
        rig.run ((int64_t) rig.clockOf (1.5));
        rig.press (Action::record);
        rig.run ((int64_t) rig.clockOf (12.0) - rig.clock);
        rig.press (Action::play); rig.run (10000);
        equal ("count-in with the Transport: begins on the next possible bar", (double) decoded (rig.left ((int64_t) rig.clockOf (12.0) + 5000)) - 5000, rig.clockOf (8.0));
        equal ("  and its clicks can be switched off", peakOf (rig.wetL, 0, (int64_t) rig.clockOf (12.0)), 0);
    }
    {
        Rig rig;
        rig.change ([] (auto& s) { s.autoStart = true; s.thresholdDb = -40.0f; });
        rig.source = [] (int64_t n) { return n < 50000 ? Frame { 0.005f, 0.0f } : Frame { 0.0f, (float) (0.5 * std::sin (2 * kPi * 440 * (n - 50000) / 48000.0)) }; };
        rig.press (Action::record); rig.run (50000);
        equal ("automatic start: -46 dB of noise does not start it", rig.status().state == State::armed && rig.status().waiting == Looper::Waiting::signal, 1);
        rig.run (30000);
        rig.press (Action::play);
        const int64_t end = rig.clock;
        rig.source = nullptr;
        rig.run (40000);
        // 0.01 is passed on the first sample after the onset: the recording begins 240 before it.
        equal ("  recording includes 5 ms before the signal", rig.status().length, (double) (end - (50001 - 240)));
        int64_t onset = end + 25000;
        while (rig.right (onset) == 0.0f || rig.right (onset - 1) != 0.0f) ++onset;
        equal ("  the onset is whole", (double) (onset - end) - rig.status().length, 240);
    }
}

// ---------------------------------------------------------------------------------
using Turns = Looper::Turns;
using ChangeAt = Looper::ChangeAt;

// Three parts of different length, each of which says of every sample when it was played: which part sounds, and where it is.
struct Parts
{
    Rig rig; int64_t from[4] {}, length[4] {};
    explicit Parts (std::initializer_list<int64_t> lengths, double rate = 48000.0, int block = 0) : rig (rate)
    {
        rig.block = block; int t = 0;
        for (const int64_t n : lengths) { rig.change (t, [] (auto& s) { s.length = Looper::Length::free; }); from[t] = rig.clock; length[t] = n; rig.record (t, n, coded, Action::stop); rig.run (2000); ++t; }
        rig.source = nullptr; rig.press (Action::stopAll); rig.run (1000);
    }
    // The track that is heard alone in this sample and its frame, or -1.
    std::pair<int, int64_t> at (int64_t n) const { const int64_t c = decoded (rig.left (n)); for (int t = 0; t < 4; ++t) if (length[t] > 0 && c >= from[t] && c < from[t] + length[t]) return { t, c - from[t] }; return { -1, 0 }; }
    // Where the part that is heard at n began, on the clock.
    int64_t began (int64_t n) const { const auto [t, f] = at (n); return t < 0 ? -1 : n - f; }
};

void testTurns()
{
    section ("Parts that take turns");
    for (const int block : { 0, 1, 512 })
    {
        const std::string with = block == 0 ? "" : ", blocks of " + std::to_string (block); const auto name = [&] (const char* s) { static std::string kept; kept = s + with; return kept.c_str(); };
        Parts p ({ 48000, 30011, 40000 }, 48000.0, block); auto& r = p.rig; r.change ([] (auto& s) { s.turns = Turns::inTurn; });
        r.press (Action::main, 0); const int64_t start = r.clock; r.run (20000);
        r.press (Action::main, 1); r.run (1000);
        equal (name ("one at a time: the second part waits for the end"), r.status (1).waiting == Looper::Waiting::turn && r.status (0).state == State::playing, 1);
        r.run (start + 48000 + 20000 - r.clock);
        equal (name ("  it begins on the sample on which the first one ends"), (double) p.began (r.clock - 1), (double) (start + 48000)); equal (name ("  and the first one has stopped"), r.status (0).state == State::stopped && p.at (r.clock - 1).first == 1, 1);
        const int64_t second = start + 48000; r.press (Action::play, 0); r.run (100); r.press (Action::play, 2); r.run (second + 30011 + 15000 - r.clock);
        equal (name ("another choice while it waits: that one comes"), p.at (r.clock - 1).first, 2); equal (name ("  at the end of the second part, which has an odd length"), (double) p.began (r.clock - 1), (double) (second + 30011));
        r.press (Action::play, 0); r.run (50); r.press (Action::play, 0); r.run (40000); equal (name ("pressed twice: called off, the part goes on"), r.status (2).state == State::playing && r.status (0).state == State::stopped && r.status (0).waiting == Looper::Waiting::nothing, 1);
        r.press (Action::play, 1); r.run (50); r.press (Action::stop, 2); r.run (1000); equal (name ("stopped while another waits: silence, nothing starts by itself"), r.status (1).state == State::stopped && r.status (2).state == State::stopped && peakOf (r.wetL, r.clock - 100, r.clock) == 0, 1);
        r.press (Action::playAll); r.run (6000); equal (name ("Play all starts the part that played last, and no other"), p.at (r.clock - 1).first, 2); equal (name ("  alone"), r.status (0).state == State::stopped && r.status (1).state == State::stopped, 1);
    }
    {
        // Track 1 is the ground: it must not notice anything.
        const auto play = [] (bool change) { Parts p ({ 24000, 48000, 72000 }); auto& r = p.rig; r.change ([] (auto& s) { s.turns = Turns::overFirst; }); r.change (1, [] (auto& s) { s.pan = 1.0f; }); r.change (2, [] (auto& s) { s.pan = 1.0f; }); r.press (Action::play, 0); r.run (10000); if (change) r.press (Action::play, 1); r.run (30000); if (change) r.press (Action::play, 2); r.run (120000); return std::tuple (std::vector<float> (r.wetL.end() - 150000, r.wetL.end()), std::vector<float> (r.wetR.end() - 160000, r.wetR.end()), p.from[1], p.from[2]); };
        const auto [bare, bareR, a0, b0] = play (false); const auto [left, right, a, b] = play (true); equal ("over loop 1: loop 1 is the same to the bit while 2 and 3 change over it", bare == left, 1);
        const auto part = [&, &bareR = bareR, &right = right] (size_t i) { return decoded (right[i] - bareR[i]); };
        // Pressed at 10000: 2 begins when 1 comes round, at 24000, is two rounds of it long and is followed by 3 at 72000.
        equal ("  the second part waits until loop 1 comes round", (double) (- part (30000) - a), 30000 - 24000); equal ("  and gives way at its own end", (double) (- part (90000) - b), 90000 - 72000); equal ("  silent before", (double) part (23999), 0);
    }
    {
        Parts p ({ 48000, 30000 }); auto& r = p.rig; r.change ([] (auto& s) { s.turns = Turns::inTurn; }); r.source = coded; r.press (Action::play, 0); const int64_t start = r.clock; r.run (10000); r.press (Action::main, 2); r.run (100);
        equal ("an empty track waits as well", r.status (2).state == State::armed && r.status (2).waiting == Looper::Waiting::turn, 1); r.run (start + 48000 + 5000 - r.clock); equal ("  and records from the end of the part on", r.status (2).state == State::recording && r.status (2).position == 5000 && r.status (0).state == State::stopped, 1);
        r.change (2, [] (auto& s) { s.length = Looper::Length::free; }); r.run (20000); r.press (Action::play, 2); r.run (12000); equal ("  its first frame is the one that was played then", (double) decoded (r.left (r.clock - 1)) - (r.clock - 1 - (start + 48000 + 25000)), (double) (start + 48000));
        // Pressed while one is still being recorded: that one is closed, and the next one follows without a gap.
        r.press (Action::clear, 2); r.press (Action::clear, 1); r.press (Action::stop, 0); r.press (Action::stop, 0); r.run (1000); r.change (1, [] (auto& s) { s.length = Looper::Length::free; }); r.press (Action::record, 1); const int64_t one = r.clock; r.run (33333); r.press (Action::record, 2); const int64_t two = r.clock; r.run (22222); r.press (Action::play, 2); r.run (9000);
        equal ("recording straight on into the next track: the first is closed", r.status (1).length, (double) (two - one)); equal ("  and the second begins with the very next sample", (double) decoded (r.left (r.clock - 1)) - (r.clock - 1 - (two + 22222)), (double) two); equal ("  the first one stays silent", r.status (1).state == State::stopped, 1);
    }
    {
        // Backwards and at other speeds the end is where the loop comes round, in its own time.
        for (const auto& [speed, reverse, passes] : std::vector<std::tuple<Looper::Speed, bool, double>> { { Looper::Speed::half, false, 2.0 }, { Looper::Speed::twice, false, 0.5 }, { Looper::Speed::normal, true, 1.0 }, { Looper::Speed::half, true, 2.0 } })
        {
            Parts p ({ 30000, 30000 }); auto& r = p.rig; r.change ([] (auto& s) { s.turns = Turns::inTurn; }); const auto sp = speed; const bool back = reverse; r.change (0, [=] (auto& s) { s.speed = sp; s.reverse = back; }); r.press (Action::play, 0); const int64_t start = r.clock; r.run (3000); r.press (Action::play, 1); r.run ((int64_t) (30000 * passes) + 8000);
            between (reverse ? "a part that runs backwards ends when it comes round, samples off" : "a part at another speed ends when it comes round, samples off", (double) (p.began (r.clock - 1) - (start + (int64_t) (30000 * passes))), -2, 2);
        }
        Parts p ({ 30000, 30000 }); auto& r = p.rig; r.change ([] (auto& s) { s.turns = Turns::inTurn; }); r.change (1, [] (auto& s) { s.speed = Looper::Speed::half; }); r.press (Action::play, 0); const int64_t start = r.clock; r.run (3000); r.press (Action::play, 1); r.run (start + 30000 + 20000 - r.clock); equal ("the part that takes over at half speed begins at its beginning", r.status (1).playhead, 10000);
    }
    {
        // One foot switch for verse, chorus and bridge; an empty track is passed over.
        Parts p ({ 24000, 24000, 24000 }); auto& r = p.rig; r.press (Action::clear, 1); r.run (1000); r.change ([] (auto& s) { s.turns = Turns::inTurn; }); r.press (Action::nextPart); int64_t start = r.clock; r.run (6000); equal ("Next part: the first one begins at once", p.at (r.clock - 1).first == 0 && p.began (r.clock - 1) == start, 1);
        r.press (Action::nextPart); r.run (24000); equal ("  the next one at its end, the empty one is passed over", p.at (r.clock - 1).first == 2 && p.began (r.clock - 1) == start + 24000, 1); r.press (Action::nextPart); r.run (24000); equal ("  and round again", p.at (r.clock - 1).first == 0 && p.began (r.clock - 1) == start + 48000, 1);
        // With all tracks together it changes 2 and 3 over 1, and leaves things as they were.
        Parts q ({ 24000, 24000, 24000 }); auto& s = q.rig; s.press (Action::play, 0); s.press (Action::play, 1); s.run (5000); s.press (Action::nextPart); s.run (30000); equal ("Next part while all may sound together: 3 takes the place of 2 over 1", s.status (0).state == State::playing && s.status (1).state == State::stopped && s.status (2).state == State::playing, 1); s.press (Action::play, 1); s.run (1000); equal ("  after which they may sound together again", s.status (1).state == State::playing && s.status (2).state == State::playing, 1);
        s.press (Action::stopAll); s.run (1000); s.press (Action::play, 0); s.press (Action::play, 1); s.run (3000); s.press (Action::nextPart); s.run (100); s.press (Action::stop, 2); s.run (100); s.press (Action::play, 2); s.run (1000); equal ("  also when it was called off", s.status (1).state == State::playing && s.status (2).state == State::playing, 1);
    }
    {
        // On the grid: two loops of a bar and of two, changed on bar lines, with a record of what was asked and what happened.
        Rig r; r.change ([] (auto& s) { s.quantise = Looper::Quantise::bar; }); r.source = coded; r.play (0.0); r.run (10000); r.press (Action::record, 0); r.run (96000 - r.clock + 95000); r.press (Action::stop, 0); r.run (12000); r.press (Action::record, 1); r.run (288000 + 190000 - r.clock); r.press (Action::stop, 1); r.run (5000); r.source = nullptr;
        equal ("on the grid: one bar and two", r.status (0).length == 96000 && r.status (1).length == 192000, 1);
        r.change ([] (auto& s) { s.turns = Turns::inTurn; s.changeAt = ChangeAt::partEnd; }); r.press (Action::play, 1); r.run (300000); const uint32_t before = r.looper.eventCount(); r.press (Action::play, 0); const double asked = 1.0 + r.ppqAt (r.clock) / 4.0; r.run (220000);
        Looper::Event e[4]; const int n = r.looper.events (e, 4); equal ("one change, one event", r.looper.eventCount() - before, 1); equal ("  from 2 to 1", n > 0 && e[0].kind == Looper::Event::Kind::changed && e[0].from == 1 && e[0].to == 0, 1); between ("  the bar in which it was asked for", e[0].askedBar - asked, -0.01, 0.01); between ("  the bar on which it happened is a whole one", std::abs (e[0].bar - std::round (e[0].bar)), 0, 1.0e-4); between ("  and up to two bars later", e[0].bar - asked, 0.0, 2.001); between ("  the part had come round as often as that", e[0].passes, 1, 3);
        r.change ([] (auto& s) { s.changeAt = ChangeAt::grid; }); r.press (Action::play, 1); const double again = r.ppqAt (r.clock) / 4.0; r.run (100000); r.looper.events (e, 1); equal ("change on the next bar: on the next bar line", e[0].bar - 1.0, std::ceil (again)); equal ("  from its beginning", r.status (1).playhead, (double) (r.clock - (int64_t) std::llround (r.clockOf ((e[0].bar - 1.0) * 4.0)))); equal ("  the other one has stopped", (double) r.status (0).state, (double) State::stopped);
        r.press (Action::play, 0); r.run (100); r.press (Action::play, 0); r.run (100000); equal ("  a second press calls it off here too", r.status (1).state == State::playing && r.status (0).state == State::stopped, 1);
        std::string error; const auto file = (std::filesystem::temp_directory_path() / "wirefx looper turn test.wav").string(); r.looper.saveTrack (1, file, error); r.looper.events (e, 1); equal ("a loop that is saved is on record with its bar", e[0].kind == Looper::Event::Kind::saved && e[0].to == 1 && e[0].bar > 1.0, 1); std::error_code code; std::filesystem::remove (file, code);
        r.playing = false; r.run (2000); r.press (Action::play, 0); r.run (1000); r.press (Action::play, 0); r.press (Action::play, 1); r.run (200000); r.looper.events (e, 1); equal ("without the Transport it changes at the end of the part, and names no bar", e[0].to == 1 && e[0].bar == 0.0, 1);
    }
    {
        // A tempo whose bars are no whole number of samples, and 60 changes: every part still begins on its bar.
        Rig r; r.bpm = 117.3; r.change ([] (auto& s) { s.quantise = Looper::Quantise::bar; }); const double bar = 4 * 60.0 / 117.3 * 48000.0; r.source = coded; r.play (0.0); r.run (1); r.press (Action::record, 0); r.run ((int64_t) (2 * bar) - 3000); r.press (Action::stop, 0); r.run (6000); r.press (Action::record, 1); r.run ((int64_t) (2 * bar)); r.press (Action::stop, 1); r.run ((int64_t) bar); r.source = nullptr;
        r.change ([] (auto& s) { s.turns = Turns::inTurn; }); r.press (Action::play, 0); r.run ((int64_t) (1.3 * bar)); r.keep = false; double worst = 0; int seen = 0; for (int i = 0; i < 60; ++i) { const uint32_t had = r.looper.eventCount(); r.press (Action::nextPart); r.run ((int64_t) (0.9 * bar)); if (r.looper.eventCount() == had) r.run ((int64_t) (1.2 * bar)); Looper::Event e; if (r.looper.eventCount() == had + 1 && r.looper.events (&e, 1) == 1) { ++seen; worst = std::max (worst, std::abs ((double) e.frame - r.clockOf (4.0 * std::round (r.ppqAt (e.frame) / 4.0)))); } }
        equal ("117.3 bpm, 60 changes: all took place", seen, 60); between ("  farthest from its bar line, samples", worst, 0, 2.1);
    }
    {
        // Two parts of the same tone in whole periods: nothing may click where one gives way to the other.
        Rig r; for (int t = 0; t < 2; ++t) { r.record (t, 48000, sine (100, 0.5), Action::stop); r.run (48000 - r.clock % 48000); } r.change ([] (auto& s) { s.turns = Turns::inTurn; }); r.press (Action::play, 0); r.run (600); const int64_t from = r.clock; for (int i = 0; i < 6; ++i) { r.press (Action::nextPart); r.run (48000); }
        between ("bend over six changes of part / bend of the sine", bend (r.wetL, from, r.clock) / (0.5 * std::pow (2 * kPi * 100 / 48000.0, 2)), 0, 1.5); between ("  and no dip, level of the lowest 5 ms, dB", [&] { double low = 1.0; for (int64_t n = from; n + 480 < r.clock; n += 240) low = std::min (low, peakOf (r.wetL, n, n + 480)); return 20 * std::log10 (low / 0.5); }(), -0.5, 0.1);
    }
    {
        Parts p ({ 30000, 30000 }); auto& r = p.rig; r.change ([] (auto& s) { s.turns = Turns::inTurn; s.follow = Looper::Follow::startStop; }); r.press (Action::play, 0); r.run (40000); r.press (Action::stop, 0); r.run (1000); r.press (Action::play, 1); r.run (1000); r.press (Action::play, 0); r.run (1000); r.play (0.0); r.run (100); r.playing = false; r.run (1000); equal ("the Transport stops: the part that waited does not start by itself", r.status (0).state == State::stopped, 1);
    }
}

void testReverseSolo()
{
    section ("Reverse Solo");
    const auto play = [] (bool solo, int block) { Rig r; r.block = block; r.record (0, 48000, sine (110, 0.3)); r.run (9000); if (solo) r.press (Action::reverseSolo); r.run (30000); if (solo) r.press (Action::reverseSolo); r.run (30000); return r.wetL; };
    equal ("a loop under silent hands is the same to the bit with the switch and without", play (true, 0) == play (false, 0), 1);
    {
        // Every sample says when it was played. While the switch is down time runs backwards, half a second at a time.
        Rig r; r.source = [] (int64_t n) { return coded (n); }; r.run (60000); const int64_t down = r.clock; r.press (Action::reverseSolo); r.run (24000 * 3); r.press (Action::reverseSolo); const int64_t up = r.clock; r.run (6000); const auto heard = [&] (int64_t n) { return decoded (r.left (n) + coded (n).l); };
        int wrong = 0; for (int64_t n = down + 28000; n < down + 47000; ++n) if (heard (n) - heard (n - 1) != -1) ++wrong; equal ("within a stretch every sample is the one before the last", wrong, 0); equal ("  the first half second is quiet: it gathers what is played", peakOf ([&] { std::vector<float> v; for (int64_t n = down + 400; n < down + 24000; ++n) v.push_back (r.left (n) + coded (n).l); return v; }(), 0, 23600), 0);
        const int64_t next = heard (down + 24000 + 5000); between ("the first stretch is the half second before it, turned round, samples back", (double) (down + 24000 - (next + 5000)), -2, 700);
        equal ("20 ms after the foot is up the hands are heard as they are", (double) (heard (up + 960) - (up + 960)), 0); equal ("  and stay so", (double) (heard (up + 5000) - (up + 5000)), 0);
    }
    {
        Rig r; r.source = [] (int64_t n) { return n < 60000 ? Frame { 0.25f, 0.25f } : Frame {}; }; r.run (60000); r.press (Action::reverseSolo); r.run (100000); double most = 0; for (int64_t n = 60000; n < 160000; ++n) most = std::max (most, (double) std::abs (r.left (n))); equal ("nothing from before the press comes back", most, 0);
    }
    {
        Rig r; r.press (Action::reverseSolo); r.run (1000); equal ("on the page it can be read off", r.looper.settings().reverseSolo, 1); const int number = (Looper::kTracks + 1) * (int) Action::reverseSolo; r.looper.holdCommand (number, true); equal ("held: pressed while it is on changes nothing", r.looper.settings().reverseSolo, 1); r.looper.holdCommand (number, false); equal ("  let go: off", r.looper.settings().reverseSolo, 0); r.looper.holdCommand (number, false); r.looper.holdCommand (number, true); equal ("  down: on", r.looper.settings().reverseSolo, 1); r.looper.holdCommand ((Looper::kTracks + 1) * (int) Action::main + 1, true); r.run (100); r.looper.holdCommand ((Looper::kTracks + 1) * (int) Action::main + 1, false); r.run (100); equal ("  another command acts once, when it is pressed", (double) r.status (0).state, (double) State::recording);
    }
    {
        // What is heard is what is recorded, and the loop under it stays as it was.
        Rig r; r.record (0, 48000, [] (int64_t) { return Frame {}; }); r.run (48000 - r.clock % 48000); r.source = [] (int64_t n) { const double t = (double) (n % 24000) / 48000.0; const float v = (float) (0.4 * std::exp (-9.0 * t) * std::sin (2 * kPi * 330.0 * t)); return Frame { v, v }; }; r.press (Action::reverseSolo); r.run (48000); r.press (Action::overdub); r.run (48000); r.press (Action::overdub); r.press (Action::reverseSolo); r.run (500); r.source = nullptr; r.run (47500); const int64_t from = r.clock; r.run (48000);
        const auto rms = [&] (int64_t a, int64_t b) { double s = 0; for (int64_t n = a; n < b; ++n) s += r.wetL[(size_t) n] * r.wetL[(size_t) n]; return std::sqrt (s / (double) (b - a)); }; double rise = 0; for (int k = 0; k < 2; ++k) { double top = 0; int where = 0; for (int i = 0; i < 24; ++i) if (const double v = rms (from + 24000 * k + 1000 * i, from + 24000 * k + 1000 * (i + 1)); v > top) { top = v; where = i; } const int64_t peak = from + 24000 * k + 1000 * where; rise += 0.5 * 20 * std::log10 (top / std::max (1.0e-6, rms (peak - 6000, peak - 5000))); } between ("an overdub keeps the reversed notes: they grow, dB in an eighth of a second", rise, 6.0, 20.0);
    }
    {
        // A host may turn the hands round first: then process() does not do it again.
        Rig a, b; std::vector<float> l (512), r (512), m (512), s (512); a.press (Action::reverseSolo); b.press (Action::reverseSolo); double worst = 0; for (int k = 0; k < 200; ++k) { for (int i = 0; i < 512; ++i) { const auto x = sine (220, 0.3) (k * 512 + i); l[(size_t) i] = r[(size_t) i] = m[(size_t) i] = s[(size_t) i] = x.l; } a.looper.process (l.data(), r.data(), 512, {}); b.looper.solo (m.data(), s.data(), 512, {}); b.looper.process (m.data(), s.data(), 512, {}); for (int i = 0; i < 512; ++i) worst = std::max (worst, (double) std::abs (l[(size_t) i] - m[(size_t) i])); } equal ("turned round by itself first: the same sound, and only once", worst, 0);
    }
}

void testLongSync()
{
    section ("Staying in step");
    const auto drift = [] (Looper::Follow follow, double tempoAfter, int passes, bool& locked)
    {
        // A click half way through a loop of one bar. Where does it sound after n passes?
        Rig rig;
        rig.bpm = 117.3;
        rig.change ([=] (auto& s) { s.quantise = Looper::Quantise::bar; s.follow = follow; });
        const double bar = 4 * 60.0 / 117.3 * 48000.0;
        const int64_t mark = (int64_t) std::lround (bar) + 50000;
        rig.source = [=] (int64_t n) { return n == mark ? Frame { 1.0f, 1.0f } : Frame {}; };
        rig.play (0.0);
        rig.run (1);
        rig.run ((int64_t) std::lround (bar) - 1000);
        rig.press (Action::record); rig.run ((int64_t) std::lround (bar)); rig.press (Action::play);
        rig.run (3000);
        rig.keep = false;
        const double first = rig.ppqAt (mark), now = rig.ppqAt (rig.clock);
        rig.bpm = tempoAfter;
        rig.play (now);
        double worst = 0;
        for (int pass = 1; pass <= passes; ++pass)
        {
            const double ideal = rig.clockOf (first + 4 * pass);
            const int64_t to = (int64_t) ideal + 400;
            if (pass % 25 != 0) { rig.run (to - rig.clock); continue; }
            rig.run (to - 1200 - rig.clock);
            rig.keep = true; rig.wetL.clear(); rig.wetR.clear();
            const int64_t from = rig.clock;
            rig.run (to - from);
            rig.keep = false;
            // Centre of what sounds: during a correction the click may be split over two samples.
            double sum = 0, moment = 0;
            for (size_t i = 0; i < rig.wetL.size(); ++i) { sum += rig.wetL[i]; moment += rig.wetL[i] * (double) i; }
            worst = sum > 0.5 ? std::max (worst, std::abs ((double) from + moment / sum - ideal)) : 1.0e9;
        }
        locked = rig.looper.master().locked;
        return worst;
    };
    bool locked = false;
    std::printf ("      (a bar has 98209.72 samples: repeating whole samples would be off by %.0f after 300 bars)\n", 300 * (98210 - 4 * 60.0 / 117.3 * 48000.0));
    between ("300 bars at 117.3 bpm (10 minutes): largest distance to the grid, samples", drift (Looper::Follow::lock, 117.3, 300, locked), 0, 1.6);
    equal ("  locked", locked, 1);
    // A host whose tempo is rounded a little differently pulls the grid away sample by sample.
    between ("grid that is one sample per bar faster: distance with the lock", drift (Looper::Follow::lock, 117.3012, 300, locked), 0, 1.6);
    between ("  and without it", drift (Looper::Follow::off, 117.3012, 300, locked), 290, 312);

    {
        // Bent waveforms would give away the one-sample corrections.
        Rig rig;
        rig.bpm = 117.3;
        rig.change ([] (auto& s) { s.quantise = Looper::Quantise::beat; });
        const double beat = 60.0 / 117.3 * 48000.0, hz = 48000.0 / beat * 100;     // whole periods in a beat
        rig.source = sine (hz, 0.5);
        rig.play (0.0);
        rig.press (Action::record); rig.run ((int64_t) std::lround (beat)); rig.press (Action::play); rig.run (1000);
        rig.source = nullptr;
        rig.run ((int64_t) (60 * beat));
        between ("bend over 60 beats with corrections / bend of the sine", bend (rig.wetL, 26000, rig.clock) / (0.5 * std::pow (2 * kPi * hz / 48000.0, 2)), 0, 1.1);
    }
    {
        // Played freely; then the drums take their tempo from the loop and start.
        Rig rig;
        rig.record (0, 91234, [] (int64_t n) { return n == 30000 ? Frame { 1.0f, 1.0f } : Frame {}; });
        rig.bpm = rig.looper.tempoForLoop();
        between ("tempo proposed for a loop of 91234 frames", rig.bpm, 4 * 60 * 48000.0 / 91234 - 1.0e-9, 4 * 60 * 48000.0 / 91234 + 1.0e-9);
        rig.run (40000);
        rig.play (0.0);
        const int64_t start = rig.clock;
        rig.run (91234 * 20);
        equal ("starting the Transport starts the loop over with it", rig.left (start + 30000), 1.0);
        equal ("  twenty passes later", rig.left (start + 30000 + 19 * 91234), 1.0);
        equal ("  locked", rig.looper.master().locked, 1);
        // A repeated section of the drum pattern: back by two bars must not disturb the loop.
        rig.startPpq -= 8.0;
        rig.run (91234);
        equal ("  a jump back by whole bars is not heard", rig.left (start + 30000 + 20 * 91234), 1.0);
        rig.bpm = 100.0; rig.startPpq = 0.0; rig.startClock = rig.clock;
        rig.run (2000);
        equal ("  another tempo lets go of it", rig.looper.master().locked, 0);
    }
    {
        // The drums repeat a section of four bars while a loop of three bars is recorded.
        Rig rig;
        rig.change ([] (auto& s) { s.quantise = Looper::Quantise::bar; });
        rig.source = coded;
        rig.play (0.0);
        rig.run (90000);
        rig.press (Action::record); rig.run (110000);
        rig.startPpq -= 16.0;
        rig.run (96000 * 4 + 1000 - 200000);
        rig.press (Action::play); rig.run (1000);
        rig.source = nullptr;
        rig.run (96000 * 6);
        equal ("jump by four bars while recording three: length", rig.status().length, 288000);
        equal ("  locked", rig.looper.master().locked, 1);
        int64_t wrong = 0;
        for (int64_t n = 96000 * 4 + 2000; n < rig.clock; ++n) if (const int64_t p = (n - 96000) % 288000; p >= 480 && decoded (rig.left (n)) != 96000 + p) ++wrong;
        equal ("  the loop comes back in its own order, wrong samples", (double) wrong, 0);
    }
    for (bool byStartingOver : { true, false })
    {
        // The engine's own clock never stops, so there is no start of the Transport to catch.
        Rig rig;
        rig.bpm = 100;
        rig.play (0.0);
        rig.run (12345);
        const int64_t mark = rig.clock + 30000;
        rig.record (0, 91234, [=] (int64_t n) { return n == mark ? Frame { 1.0f, 1.0f } : Frame {}; });
        equal ("played freely while the clock runs: not locked", rig.looper.master().locked, 0);
        const double now = rig.ppqAt (rig.clock);
        rig.bpm = rig.looper.tempoForLoop();
        rig.play (now);
        rig.change ([] (auto& s) { s.quantise = Looper::Quantise::bar; });
        rig.run (1000);
        if (byStartingOver) rig.press (Action::startOver);
        else { rig.press (Action::stop); rig.press (Action::stop); rig.run (1000); rig.press (Action::play); }
        rig.run (91234);
        equal (byStartingOver ? "  start over on the next bar: locked" : "  stopped and started on the next bar: locked", rig.looper.master().locked, 1);
        rig.run (91234 * 20);
        const double bar = std::floor (rig.ppqAt (rig.clock) / 4 - 1) * 4;
        const int64_t beat = (int64_t) std::lround (rig.clockOf (bar));
        double sum = 0, moment = 0;
        for (int64_t n = beat + 29000; n < beat + 31000; ++n) { sum += rig.left (n); moment += rig.left (n) * (double) (n - beat); }
        between ("  twenty bars later the loop starts on the bar line, samples off", moment / sum - 30000, -1.1, 1.1);
    }
    {
        // Two tracks, one of them reversed and shuffled, start over off the grid.
        Rig rig;
        rig.record (0, 48000, coded);
        rig.run (20000);
        rig.press (Action::startOver);
        const int64_t from = rig.clock;
        rig.run (48000);
        equal ("start over without a grid: at once", (double) decoded (rig.left (from + 5000)), 5000);
        rig.press (Action::stopAll); rig.run (1000); rig.press (Action::startOver);
        const int64_t again = rig.clock;
        rig.run (10000);
        equal ("  stopped tracks start as well", (double) decoded (rig.left (again + 5000)), 5000);
    }
    {
        Rig rig;
        rig.change ([] (auto& s) { s.follow = Looper::Follow::startStop; });
        rig.record (0, 96000, coded, Action::play);
        rig.press (Action::stop); rig.run (1000); rig.press (Action::play); rig.run (1000);
        rig.play (0.0); rig.run (10000);
        rig.playing = false; rig.run (1000);
        equal ("stops with the Transport", (double) rig.status().state, (double) State::stopped);
        rig.play (0.0);
        const int64_t start = rig.clock;
        rig.run (10000);
        equal ("  and starts with it, from its beginning", (double) decoded (rig.left (start + 5000)), 5000);
    }
}

void testTracks()
{
    section ("Several tracks");
    struct Case { int played, wanted; };
    for (const Case c : { Case { 100000, 96000 }, Case { 90000, 96000 }, Case { 52000, 48000 }, Case { 26000, 24000 }, Case { 11000, 12000 }, Case { 5000, 6000 }, Case { 150000, 144000 } })
    {
        Rig rig;
        rig.record (0, 48000, coded);
        rig.run (7000);
        rig.source = coded;
        rig.press (Action::record, 1); rig.run (c.played); rig.press (Action::play, 1); rig.run (10000);
        equal (("first loop 48000, second played for " + std::to_string (c.played)).c_str(), rig.status (1).length, c.wanted);
    }
    {
        Rig rig;
        rig.record (0, 48000, [] (int64_t) { return Frame {}; });
        rig.run (7000);
        const int64_t start = rig.clock;
        rig.record (1, 100000, coded);
        const auto wrong = [&] (int64_t from, int64_t count) { int64_t w = 0; for (int64_t n = from; n < from + count; ++n) if (const int64_t p = (n - start) % 96000; p >= 480 && decoded (rig.left (n)) != start + p) ++w; return (double) w; };
        rig.run (100000);
        equal ("second track plays where it was played, wrong samples", wrong (rig.clock - 90000, 90000), 0);
        rig.press (Action::stop, 1); rig.run (33333); rig.press (Action::play, 1); rig.run (100000);
        equal ("  stopped and started: falls back into step", wrong (rig.clock - 90000, 90000), 0);
        rig.press (Action::reverse, 1); rig.run (12345); rig.press (Action::doubleSpeed, 1); rig.run (5000);
        rig.press (Action::doubleSpeed, 1); rig.press (Action::reverse, 1); rig.run (100000);
        equal ("  reversed, doubled and back: in step again", wrong (rig.clock - 90000, 90000), 0);
        rig.press (Action::stopAll); rig.run (4321); rig.press (Action::playAll);
        const int64_t again = rig.clock;
        rig.run (150000);
        int64_t w = 0;
        for (int64_t n = again + 480; n < rig.clock; ++n) if (const int64_t p = ((n - again - start) % 96000 + 96000) % 96000; p >= 480 && decoded (rig.left (n)) != start + p) ++w;   // as if `again` were time 0
        equal ("  play all: together as recorded, wrong samples", (double) w, 0);
        equal ("  in step", rig.status (1).inStep, 1);
    }
    {
        // A third of 48001 is not whole. 600 passes would add up to 200 samples.
        Rig rig;
        rig.record (0, 48001, [] (int64_t n) { return n == 1000 ? Frame { 1.0f, 0.0f } : Frame {}; });
        rig.run (48001 - 600);
        rig.change (1, [] (auto& s) { s.length = Looper::Length::ratio; s.divide = 3; });
        const int64_t start = rig.clock;
        rig.source = [=] (int64_t n) { return n == start + 1000 ? Frame { 0.0f, 1.0f } : Frame {}; };
        rig.press (Action::record, 1); rig.run (30000);
        rig.source = nullptr;
        equal ("fixed length 1/3 of 48001: ends by itself", rig.status (1).length, 16000);
        rig.keep = false; rig.run (48001LL * 200 - 30000);
        rig.keep = true; rig.wetL.clear(); rig.wetR.clear();
        rig.run (3000);
        double l = 0, r = 0, lm = 0, rm = 0;
        for (size_t i = 0; i < 3000; ++i) { l += rig.wetL[i]; lm += rig.wetL[i] * (double) i; r += rig.wetR[i]; rm += rig.wetR[i] * (double) i; }
        between ("  after 200 passes of the first loop, samples apart", std::abs (lm / l - rm / r), 0, 1.6);
    }
    {
        Rig rig;
        rig.record (0, 48000, coded);
        rig.change (1, [] (auto& s) { s.length = Looper::Length::free; });
        rig.record (1, 31234, coded);
        equal ("free length", rig.status (1).length, 31234);
        rig.source = sine (440, 0.5);
        rig.press (Action::record, 2); rig.run (60000); rig.press (Action::stop, 2); rig.run (1000);
        equal ("stopped while recording: the rest is silence, length", rig.status (2).length, 48000);
        rig.press (Action::record, 3); rig.run (70000); rig.press (Action::stop, 3); rig.run (1000);
        equal ("  or", rig.status (3).length, 48000);
        rig.source = nullptr;
        rig.press (Action::clear, 3); rig.press (Action::stopAll); rig.run (1000);
        rig.source = sine (440, 0.5);
        rig.press (Action::record, 3); rig.run (80000); rig.press (Action::stop, 3); rig.run (1000);
        rig.source = nullptr;
        equal ("  80000 played, stopped: two loops long", rig.status (3).length, 96000);
        rig.press (Action::play, 3);
        const int64_t from = rig.clock;
        rig.run (96000);
        equal ("  sound where it was played, silence after it", peakOf (rig.wetL, from + 79000, from + 79500) > 0.4 && peakOf (rig.wetL, from + 80001, from + 95900) == 0, 1);
        between ("  and no click at the cut, bend ratio", bend (rig.wetL, from + 1, from + 95000) / (0.5 * std::pow (2 * kPi * 440 / 48000.0, 2)), 0, 1.2);
        // An overdub into the silent part gets its own memory.
        rig.press (Action::stop, 3); rig.run (1000); rig.press (Action::play, 3); rig.run (85000);
        rig.source = [] (int64_t) { return Frame { 0.125f, 0.125f }; };
        rig.press (Action::overdub, 3); rig.run (5000); rig.press (Action::overdub, 3); rig.run (600);
        rig.source = nullptr;
        rig.press (Action::stop, 3); rig.run (1000); rig.press (Action::play, 3); rig.run (90000);
        between ("  overdub into the silence", rig.left (rig.clock - 90000 + 88000), 0.12499, 0.12501);
        rig.press (Action::clearAll); rig.run (2000);
        equal ("  no memory lost", rig.looper.freeSeconds(), rig.looper.poolSeconds());
        equal ("  no first loop any more", rig.looper.master().length, 0);
    }
}

void testShuffle()
{
    section ("Shuffling");
    constexpr int kSlice = 6000, kSlices = 16, kLoop = kSlice * kSlices;
    // The loop is a ramp, so every sample tells its frame, also between frames.
    const auto prepareRig = [] (Rig& rig, float reverse, float octave, float repeat, bool keepOrder = false)
    {
        rig.record (0, kLoop, coded);
        rig.change (0, [=] (auto& s) { s.shuffle = { true, kSlices, keepOrder, reverse, octave, repeat }; });
        rig.run (kLoop - 600);
    };
    const auto frameOf = [] (const Rig& rig, int64_t n) { return rig.left (n) / kCode; };
    {
        Rig rig;
        prepareRig (rig, 0, 0, 0);
        std::vector<std::vector<int>> orders;
        int wrong = 0;
        for (int pass = 0; pass < 6; ++pass)
        {
            const int64_t from = rig.clock;
            rig.run (kLoop);
            std::vector<int> order;
            for (int s = 0; s < kSlices; ++s)
            {
                const int64_t at = from + s * kSlice;
                const int source = (int) std::floor (frameOf (rig, at + 3000) / kSlice);
                order.push_back (source);
                for (int k = 500; k < kSlice; ++k) wrong += decoded (rig.left (at + k)) != source * kSlice + k;
            }
            orders.push_back (order);
        }
        equal ("samples that are not the slice they should be, six passes", wrong, 0);
        int whole = 0;
        for (const auto& o : orders) whole += std::set<int> (o.begin(), o.end()).size() == kSlices;
        equal ("passes that play every slice exactly once", whole, 6);
        equal ("different orders in six passes", (double) std::set<std::vector<int>> (orders.begin(), orders.end()).size(), 6);
        rig.press (Action::shuffle); rig.run (1000);
        const int64_t from = rig.clock;
        rig.run (kLoop);
        int64_t off = 0;
        for (int64_t n = from; n < rig.clock; ++n) if (const int64_t p = n % kLoop; p >= 480 && decoded (rig.left (n)) != p) ++off;
        equal ("switched off: the straight loop, still in time, wrong samples", (double) off, 0);
    }
    {
        Rig rig;
        prepareRig (rig, 0, 0, 0, true);
        const auto pass = [&] { const auto from = rig.wetL.size(); rig.run (kLoop); return std::vector<float> (rig.wetL.begin() + (std::ptrdiff_t) from, rig.wetL.end()); };
        const auto first = pass();
        equal ("kept order: the next pass is the same", first == pass(), 1);
    }
    const auto slopes = [&] (float reverse, float octave)
    {
        Rig rig;
        prepareRig (rig, reverse, octave, 0);
        std::map<double, int> count;
        for (int pass = 0; pass < 12; ++pass)
        {
            const int64_t from = rig.clock;
            rig.run (kLoop);
            for (int s = 0; s < kSlices; ++s) ++count[std::round (2.0 * (frameOf (rig, from + s * kSlice + 2000) - frameOf (rig, from + s * kSlice + 1000)) / 1000) / 2.0];
        }
        return count;
    };
    equal ("reverse 100 %: slices that run backwards, of 192", slopes (1, 0)[-1.0], 192);
    between ("reverse 25 %", slopes (0.25f, 0)[-1.0], 30, 66);
    auto octaves = slopes (0, 1);
    equal ("octave 100 %: slices at double or half speed", octaves[2.0] + octaves[0.5], 192);
    between ("  of which up", octaves[2.0], 70, 122);
    {
        Rig rig;
        prepareRig (rig, 0, 0, 1);
        const int64_t from = rig.clock;
        rig.run (kLoop);
        int right = 0;
        for (int s = 0; s < kSlices; ++s)
        {
            const int64_t at = from + s * kSlice;
            const double value = frameOf (rig, at + 1000);
            for (int parts : { 2, 3, 4 }) if (frameOf (rig, at + kSlice / parts + 1000) == value) { ++right; break; }
        }
        equal ("repeat 100 %: slices whose beginning comes again", right, kSlices);
    }
    {
        Rig rig;
        rig.record (0, 96000, sine (100, 0.5));
        rig.change (0, [] (auto& s) { s.shuffle = { true, 32, false, 0.5f, 0.5f, 0.5f }; });
        rig.run (1000);
        rig.run (96000 * 6);
        between ("bend of a shuffled sine / bend at double speed", bend (rig.wetL, 97000, rig.clock) / (0.5 * std::pow (2 * kPi * 200 / 48000.0, 2)), 0, 1.6);
        // An overdub while shuffling belongs to the straight loop.
        rig.press (Action::clear); rig.run (1000);
        rig.record (0, 48000, [] (int64_t) { return Frame {}; });
        const int64_t start = rig.clock - 600;
        rig.run (48000 - 600);
        rig.source = [=] (int64_t n) { return n == start + 48000 + 20000 ? Frame { 0.5f, 0.5f } : Frame {}; };
        rig.press (Action::overdub); rig.run (48000); rig.press (Action::overdub); rig.run (1000);
        rig.press (Action::shuffle); rig.run (95000);
        equal ("overdub while shuffling lands at its straight place", rig.left (start + 3 * 48000 + 20000), 0.5);
    }
}

// --- files -------------------------------------------------------------------------
std::string readAll (const std::filesystem::path& p) { std::ifstream in (p, std::ios::binary); return { std::istreambuf_iterator<char> (in), {} }; }
void writeAll (const std::filesystem::path& p, const std::string& data) { std::ofstream (p, std::ios::binary).write (data.data(), (std::streamsize) data.size()); }
template <typename T> void put (std::string& s, T v) { char b[sizeof (T)]; std::memcpy (b, &v, sizeof (T)); s.append (b, sizeof (T)); }

std::string wav (int format, int channels, int rate, int bits, const std::string& data)
{
    std::string s = "RIFF";
    put<uint32_t> (s, (uint32_t) data.size() + 36); s += "WAVEfmt "; put<uint32_t> (s, 16); put<uint16_t> (s, (uint16_t) format); put<uint16_t> (s, (uint16_t) channels);
    put<uint32_t> (s, (uint32_t) rate); put<uint32_t> (s, (uint32_t) (rate * channels * bits / 8)); put<uint16_t> (s, (uint16_t) (channels * bits / 8)); put<uint16_t> (s, (uint16_t) bits);
    s += "data"; put<uint32_t> (s, (uint32_t) data.size());
    return s + data;
}

void testFiles()
{
    section ("Files");
    namespace fs = std::filesystem;
    const fs::path dir = "looper-test-files";
    fs::create_directories (dir);
    const std::string path = "looper-test-files/\xEB\xA3\xA8\xED\x94\x84 1.wav";   // two Korean syllables in UTF-8
    std::string error;
    {
        Rig rig;
        equal ("nothing to save on an empty track", rig.looper.saveTrack (0, path, error), 0);
        std::printf ("      \"%s\"\n", error.c_str());
        rig.bpm = 117.3;
        rig.change ([] (auto& s) { s.quantise = Looper::Quantise::bar; });
        rig.play (0.0);
        rig.source = coded;
        rig.press (Action::record); rig.run (100000); rig.press (Action::play);
        rig.source = nullptr;
        rig.run (98210 * 3);
        const int64_t anchor = (int64_t) std::lround (rig.clockOf (12.0));
        equal ("save", rig.looper.saveTrack (0, path, error), 1);
        const std::string bytes = readAll (fs::path (std::u8string (path.begin(), path.end())));
        equal ("  the file has its UTF-8 name and size", (double) bytes.size(), 12 + 26 + 12 + 68 + 40 + 8 + 98210 * 8);
        float worst = 0;
        for (int i = 480; i < 98210; ++i) { float v; std::memcpy (&v, bytes.data() + bytes.size() - (size_t) (98210 - i) * 8, 4); worst = std::max (worst, std::abs (v - coded (i).l)); }
        equal ("  samples in the file against the recording", worst, 0);
        equal ("  no partial file left behind", fs::exists (fs::path (std::u8string (path.begin(), path.end()) + u8".part")), 0);

        Rig other;
        equal ("load into another looper", other.looper.loadTrack (2, path, error), 1);
        other.run (1);
        equal ("  length", other.status (2).length, 98210);
        equal ("  knows its place in the grid, quarters", other.looper.master().quarters, 4);
        between ("  and the exact tempo", other.looper.tempoForLoop(), 117.3 - 1.0e-9, 117.3 + 1.0e-9);
        other.press (Action::play, 2);
        const int64_t from = other.clock;
        other.run (98210 * 2);
        int64_t wrong = 0;
        for (int64_t k = 500; k < 98210 * 2; ++k) if (k % 98210 >= 480 && decoded (other.left (from + k)) != k % 98210) ++wrong;
        equal ("  plays bit for bit, wrong samples", (double) wrong, 0);
        (void) anchor;
    }
    {
        // Two tracks that belong together find each other again, in either order.
        Rig rig;
        rig.record (0, 48000, [] (int64_t n) { return n == 1000 ? Frame { 1.0f, 0.0f } : Frame {}; });
        rig.run (10000);
        const int64_t mark = rig.clock + 5000;
        rig.record (1, 96000, [=] (int64_t n) { return n == mark ? Frame { 0.0f, 1.0f } : Frame {}; });
        rig.run (200000);
        const std::string a = "looper-test-files/a.wav", b = "looper-test-files/b.wav";
        equal ("save two tracks", rig.looper.saveTrack (0, a, error) && rig.looper.saveTrack (1, b, error), 1);
        const int64_t apart = (mark - 1000) % 48000;
        for (int order = 0; order < 2; ++order)
        {
            Rig next;
            equal ("  load both", next.looper.loadTrack (order, order ? b : a, error) && next.looper.loadTrack (1 - order, order ? a : b, error), 1);
            next.press (Action::playAll); next.run (300000);
            int64_t l = 100000, r = 100000;
            while (next.left (l) < 0.9f) ++l;
            while (next.right (r) < 0.9f) ++r;
            equal ("  distance of their clicks", (double) (((r - l) % 48000 + 48000) % 48000), (double) apart);
        }
    }
    {
        // Files from elsewhere: 16 bits, mono, 44.1 kHz.
        std::string data;
        for (int i = 0; i < 44100; ++i) put<int16_t> (data, (int16_t) std::lround (16384 * std::sin (2 * kPi * 1000 * i / 44100.0)));
        writeAll (dir / "pcm16.wav", wav (1, 1, 44100, 16, data));
        Rig rig;
        equal ("load 16-bit mono at 44.1 kHz", rig.looper.loadTrack (0, "looper-test-files/pcm16.wav", error), 1);
        rig.press (Action::play); rig.run (150000);
        equal ("  length at 48 kHz", rig.status().length, 48000);
        const Tone t = tone (rig.wetR, 5000, 96000, 1000);
        between ("  1 kHz keeps its pitch and level, two passes", t.amplitude / 0.5, 0.9999, 1.0001);
        between ("  everything else, dB", t.restDb, -200, -80);

        data.clear();
        for (int i = 0; i < 48000; ++i) { const int32_t v = (int32_t) std::lround (4194304 * std::sin (2 * kPi * 1000 * i / 48000.0)); data.append (reinterpret_cast<const char*> (&v), 3); data.append (3, '\0'); }
        writeAll (dir / "pcm24.wav", wav (1, 2, 48000, 24, data));
        equal ("load 24-bit stereo", rig.looper.loadTrack (1, "looper-test-files/pcm24.wav", error), 1);
        rig.press (Action::stopAll); rig.run (1000); rig.press (Action::play, 1); rig.run (50000);
        const Tone u = tone (rig.wetL, rig.clock - 48000, 48000, 1000);
        between ("  level", u.amplitude / 0.5, 0.99999, 1.00001); between ("  everything else, dB", u.restDb, -200, -125);
        equal ("  right side is silent", peakOf (rig.wetR, rig.clock - 48000, rig.clock), 0);

        // Not cut as a loop: 0.5 at the end, -0.5 at the beginning.
        data.clear();
        for (int i = 0; i < 48000; ++i) { put<float> (data, (float) (i / 48000.0 - 0.5)); }
        writeAll (dir / "saw.wav", wav (3, 1, 48000, 32, data));
        rig.press (Action::clearAll); rig.run (1000);
        equal ("load a file that is not a loop", rig.looper.loadTrack (0, "looper-test-files/saw.wav", error), 1);
        rig.press (Action::play); rig.run (100000);
        double step = 0;
        for (int64_t n = rig.clock - 60000; n < rig.clock; ++n) step = std::max (step, (double) std::abs (rig.left (n) - rig.left (n - 1)));
        between ("  its jump of 1.0 is rounded off, largest step", step, 0, 0.01);
    }
    {
        Rig rig;
        rig.record (0, 48000, coded);
        const std::string good = wav (1, 2, 48000, 16, std::string (48000 * 4, 'a'));
        int refused = 0, crashedLoop = 0;
        const auto refuse = [&] (const std::string& name, const std::string& bytes)
        {
            writeAll (dir / "bad.wav", bytes);
            error.clear();
            const bool ok = rig.looper.loadTrack (0, "looper-test-files/bad.wav", error);
            refused += ! ok && ! error.empty();
            crashedLoop += (rig.run (1), rig.status().length != 48000);
            std::printf ("      %-22s \"%s\"\n", name.c_str(), error.c_str());
        };
        refuse ("empty file", ""); refuse ("text", "this is not audio at all, just a line"); refuse ("cut in the header", good.substr (0, 30));
        refuse ("no samples", good.substr (0, 44)); refuse ("compressed", wav (2, 2, 48000, 4, std::string (5000, 'a'))); refuse ("no channels", wav (1, 0, 48000, 16, std::string (5000, 'a')));
        refuse ("rate 0", wav (1, 2, 0, 16, std::string (50000, 'a'))); refuse ("10 ms", wav (1, 2, 48000, 16, std::string (480 * 4, 'a')));
        refuse ("seven minutes", wav (1, 1, 8000, 8, std::string (8000 * 420, 'a')));
        equal ("damaged files refused with a reason, of 9", refused, 9);
        equal ("  and the old loop stays", crashedLoop, 0);
        const auto start = std::chrono::steady_clock::now();
        rig.looper.saveTrack (0, "looper-test-files/x.wav", error);
        between ("saving while audio is off takes, s", std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count(), 0.2, 1.0);
        equal ("missing file", rig.looper.loadTrack (0, "looper-test-files/nowhere.wav", error), 0);
        equal ("folder that does not exist", rig.looper.saveTrack (0, "looper-test-files/none/x.wav", error), 0);
        writeAll (dir / "bad.wav", good.substr (0, 44 + 96000));
        equal ("a file that was cut off while writing still loads", rig.looper.loadTrack (0, "looper-test-files/bad.wav", error) && (rig.run (1), rig.status().length == 24000), 1);
        // Random damage to a good file must never do worse than fail.
        std::mt19937 random (11);
        int survived = 0;
        for (int i = 0; i < 300; ++i)
        {
            std::string bytes = good.substr (0, 44 + 20000);
            for (int k = 0; k < 4; ++k) bytes[random() % 48] = (char) random();
            writeAll (dir / "bad.wav", bytes);
            rig.looper.loadTrack (1, "looper-test-files/bad.wav", error);
            rig.press (Action::play, 1);
            if (i % 20 == 0) rig.run (300);      // loading waits for audio that was there a moment ago
            ++survived;
        }
        equal ("300 randomly damaged headers survived", survived, 300);
        rig.press (Action::clearAll); rig.run (3000);
        equal ("no memory lost", rig.looper.freeSeconds(), rig.looper.poolSeconds());
    }
    fs::remove_all (dir);
}

void testThreads()
{
    section ("Audio, control and file threads together");
    namespace fs = std::filesystem;
    fs::create_directories ("looper-test-files");
    // Track 1 is overdubbed with a constant all the time. A copy taken in between must be
    // one moment in time: some frames have one layer more, in one piece.
    Rig rig;
    rig.keep = false;
    rig.record (0, 48000, [] (int64_t) { return Frame { 0.25f, 0.25f }; });
    rig.source = [] (int64_t) { return Frame { 0.0009765625f, 0.0009765625f }; };
    rig.press (Action::overdub);
    rig.block = 64;
    std::atomic<bool> stop { false };
    std::atomic<int64_t> blocks { 0 };
    std::thread audio ([&] { while (! stop) { rig.run (64); ++blocks; if (blocks % 64 == 0) std::this_thread::yield(); } });
    std::string error;
    int saved = 0, broken = 0, loaded = 0;
    std::mt19937 random (5);
    std::atomic<bool> done { false };
    std::thread files ([&]
    {
        for (int i = 0; i < 40; ++i)
        {
            saved += rig.looper.saveTrack (0, "looper-test-files/live.wav", error);
            const std::string bytes = readAll ("looper-test-files/live.wav");
            const size_t at = bytes.size() - 48000 * 8;
            int edges = 0;
            float before = 0;
            for (size_t f = 0; f < 48000; ++f) { float v; std::memcpy (&v, bytes.data() + at + f * 8, 4); if (f > 0 && std::abs (v - before) > 0.0005f) ++edges; before = v; }
            broken += edges > 2;
            loaded += rig.looper.loadTrack (3, "looper-test-files/live.wav", error);
        }
        done = true;
    });
    int full = 0;
    while (! done)
    {
        const Action actions[] { Action::record, Action::play, Action::stop, Action::clear, Action::reverse, Action::shuffle, Action::halfSpeed, Action::undoRedo, Action::overdub };
        if (! rig.looper.perform (actions[random() % 9], 1 + (int) (random() % 3))) ++full;
        float points[320];
        rig.looper.overview ((int) (random() % 4), points, 320);
        (void) rig.looper.status (1);
        std::this_thread::sleep_for (std::chrono::microseconds (300));
    }
    stop = true;
    files.join();
    audio.join();
    equal ("saves while overdubbing, of 40", saved, 40);
    equal ("  copies that are not one moment in time", broken, 0);
    equal ("loads while other commands arrive, of 40", loaded, 40);
    equal ("commands lost", full, 0);
    between ("  audio blocks meanwhile", (double) blocks.load(), 100, 1.0e9);
    rig.source = nullptr;
    rig.press (Action::clearAll); rig.run (100000);
    equal ("no memory lost", rig.looper.freeSeconds(), rig.looper.poolSeconds());

    int sent = 0;
    while (rig.looper.perform (Action::play, 0) && sent < 10000) ++sent;
    equal ("a full queue is reported, not overwritten, after", sent, 256);
    fs::remove_all ("looper-test-files");
}

void testMemory()
{
    section ("Memory");
    {
        Rig rig (48000.0, 4 * 360.0);
        rig.keep = false; rig.block = 512;
        rig.source = [] (int64_t n) { return coded (n & 0x3FFFFF); };
        for (int t = 0; t < 4; ++t) rig.press (Action::record, t);
        rig.run (17280000 + 700);
        for (int t = 0; t < 4; ++t) equal (("six minutes on track " + std::to_string (t + 1) + ", frames").c_str(), rig.status (t).length, 17280000);
        rig.source = nullptr;
        between ("  seconds left in the pool", rig.looper.freeSeconds(), 0, 10);
        // Nothing left for undo: the overdub has to work without it.
        rig.press (Action::stopAll); rig.run (1000); rig.press (Action::play, 0);
        const int64_t from = rig.clock;
        rig.source = [=] (int64_t n) { return n - from >= 1000 ? Frame { 0.25f, 0.25f } : Frame {}; };
        rig.press (Action::overdub, 0); rig.run (2000000); rig.press (Action::overdub, 0); rig.run (1000);
        rig.source = nullptr;
        equal ("overdub with full memory: undo is given up", rig.status (0).canUndo, 0);
        equal ("  and nothing is lost", rig.status (0).memoryFull, 0);
        rig.press (Action::stop, 0); rig.run (1000); rig.press (Action::play, 0);
        const int64_t again = rig.clock;
        rig.run (1900000 - 1);
        rig.keep = true; rig.run (1);
        equal ("  the new layer is there", rig.wetL[0], coded ((rig.clock - 1 - again) & 0x3FFFFF).l + 0.25f);
        rig.keep = false;
        // Commands on full tracks handle thousands of pages at once.
        double longest = 0;
        float l[64] {}, r[64] {};
        const auto block = [&] { const auto t = std::chrono::steady_clock::now(); rig.looper.process (l, r, 64, {}); return std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t).count(); };
        for (Action a : { Action::overdub, Action::overdub, Action::undo, Action::redo, Action::clearAll }) { rig.press (a, 1); longest = std::max (longest, block()); for (int i = 0; i < 100; ++i) block(); }
        between ("longest block with a command on six-minute tracks, us of 1333", longest, 0, 660);
        rig.run (300000);
        equal ("all of it comes back, seconds", rig.looper.freeSeconds(), rig.looper.poolSeconds());
    }
    {
        Rig rig (48000.0, 10.0);
        rig.source = coded;
        rig.press (Action::record); rig.run (48000 * 20);
        equal ("pool of 10 s: the recording ends early", rig.status().memoryFull && rig.status().state == State::playing, 1);
        const int length = rig.status().length;
        between ("  with everything that fitted, seconds", length / 48000.0, 10, 16);
        const int64_t n = rig.clock - 10, p = n % length;
        equal ("  and it plays", (double) (decoded (rig.left (n)) == p || p < 480), 1);
        rig.press (Action::record, 1); rig.run (1000);
        equal ("  a second track is refused", rig.status (1).state == State::empty && rig.status (1).memoryFull, 1);
    }
    {
        // Undo in the last moments of memory. The overdub that is being taken back still
        // fades out, into a table that now only waits for redo. When that needs a new page
        // and there is none, the table itself is what gets given up.
        for (const int before : { 60, 200, 420 })
        {
            Rig rig (48000.0, 1.0);
            rig.block = 16;
            rig.source = [] (int64_t) { return Frame { 0.25f, 0.25f }; };
            rig.press (Action::record); rig.run (30 * 4096); rig.press (Action::play); rig.run (608);
            const auto pages = [&rig] { return (int) std::lround (rig.looper.freeSeconds() * 48000.0 / 4096.0); };
            rig.change (1, [] (auto& s) { s.length = Looper::Length::free; });
            rig.press (Action::record, 1);
            while (pages() > 6) rig.run (256);
            rig.press (Action::stop, 1); rig.run (16);
            while (rig.status().position > 1000) rig.run (16);
            rig.press (Action::overdub);
            while (pages() > 0) rig.run (16);
            while (4096 - rig.status().position % 4096 > before) rig.run (16);
            rig.press (Action::undo); rig.run (2000);
            const auto s = rig.status();
            equal (("undo with full memory, " + std::to_string (before) + " frames before a new page: redo is given up").c_str(), s.canRedo || s.canUndo, 0);
            equal ("  that is not a failed overdub", s.memoryFull, 0);
            rig.source = nullptr; rig.run (30 * 4096);
            const int64_t from = rig.clock; rig.run (30 * 4096);
            double worst = 0;
            for (int64_t n = from; n < rig.clock; ++n) worst = std::max (worst, std::abs (rig.left (n) - 0.25));
            between ("  the loop is what it was before the overdub, error", worst, 0, 0);
            rig.press (Action::clearAll); rig.run (100000);
            equal ("  no memory lost", rig.looper.freeSeconds(), rig.looper.poolSeconds());
        }
    }
}

void testPrepare()
{
    section ("Device changes");
    Rig rig;
    rig.record (0, 48000, sine (1000, 0.5));
    rig.run (20000);
    rig.looper.prepare (48000, 64, 240.0);
    rig.run (48000);
    between ("new block size: goes on playing, level", tone (rig.wetL, rig.clock - 48000, 48000, 1000).amplitude / 0.5, 0.99999, 1.00001);
    rig.record (1, 96000, sine (500, 0.25));
    rig.press (Action::clear, 3);
    rig.looper.prepare (96000, 64, 240.0);
    rig.fs = 96000;
    rig.run (10);
    equal ("48 to 96 kHz: loops are kept, length", rig.status().length, 96000);
    equal ("  second track", rig.status (1).length, 192000);
    equal ("  still in step", rig.status (1).inStep, 1);
    rig.press (Action::play); rig.run (10000);
    const int64_t from = rig.clock;
    rig.run (192000);
    const Tone t = tone (rig.wetL, from, 192000, 1000, 96000.0);
    between ("  same pitch and level", t.amplitude / 0.5, 0.9999, 1.0001);
    between ("  everything else, dB", t.restDb, -200, -85);
    rig.looper.reset();
    rig.run (100);
    equal ("reset stops at once", rig.status().state == State::stopped && peakOf (rig.wetL, rig.clock - 100, rig.clock) == 0, 1);
    equal ("  and keeps the loops", rig.status().length, 96000);
    for (double fs : { 44100.0, 88200.0, 192000.0 })
    {
        Rig r (fs, 30.0);
        r.source = sine (440, 0.5, fs);
        r.press (Action::record); r.run ((int64_t) fs); r.press (Action::play); r.run ((int64_t) (0.02 * fs));
        r.source = nullptr;
        r.run ((int64_t) fs * 2);
        const Tone u = tone (r.wetL, r.clock - (int64_t) fs, (int64_t) fs, 440, fs);
        between ((std::to_string ((int) fs) + " Hz: everything but the tone, dB").c_str(), u.restDb, -200, -120);
    }
}

void testDisplay()
{
    section ("Display and commands");
    Rig rig;
    // Four steps of level over the loop.
    const auto stairs = [] (int64_t n) { const float v = 0.2f * (float) (1 + n / 25000); return Frame { (n & 1) ? v : -v, 0.0f }; };
    rig.source = stairs;
    rig.press (Action::record); rig.run (100000);
    float points[640];
    equal ("overview while recording", rig.looper.overview (0, points, 640), 1);
    between ("  last point", points[639], 0.7999, 0.8001);
    rig.press (Action::play); rig.source = nullptr; rig.run (1000);
    rig.looper.overview (0, points, 640);
    double worst = 0;
    for (int i = 0; i < 640; ++i) if (i % 160 > 1 && i % 160 < 158) worst = std::max (worst, std::abs (points[i] - 0.2 * (1 + i / 160)));
    between ("overview of a four-step loop, largest error", worst, 0, 1.0e-6);
    rig.run (24000);
    const int at = rig.status().position;
    rig.source = [] (int64_t n) { return Frame { (n & 1) ? 0.9f : -0.9f, 0.0f }; };
    rig.press (Action::overdub); rig.run (30000); rig.press (Action::overdub); rig.run (1000);
    rig.source = nullptr;
    rig.looper.overview (0, points, 640);
    equal ("position", at, 25000);
    between ("  an overdub shows up", points[(at + 15000) * 640 / 100000], 1.29, 1.31);
    rig.press (Action::undo); rig.run (100);
    rig.looper.overview (0, points, 640);
    between ("  and goes with undo", points[(at + 15000) * 640 / 100000], 0.3999, 0.4001);
    equal ("empty track", rig.looper.overview (2, points, 640), 0);

    equal ("commands for switches", Looper::kNumCommands, 110);
    equal ("  the numbers in saved rigs still mean the same", Looper::commandName (99) .empty() && Looper::commandName (95) == "Start over" && Looper::commandName (5 * (int) Action::shuffle + 2) == "Shuffle 2", 1);
    std::set<std::string> names;
    int named = 0;
    for (int i = 0; i < Looper::kNumCommands; ++i) if (const auto name = Looper::commandName (i); ! name.empty()) { names.insert (name); ++named; }
    equal ("  with a name of their own: 15 for five targets, 7 for all", names.size() == 82 && named == 82, 1);
    rig.looper.selectTrack (2);
    rig.source = coded;
    rig.looper.performCommand (5 * (int) Action::main); rig.run (100);
    equal ("  the first number acts on the selected track", (double) rig.status (2).state, (double) State::recording);
    rig.looper.performCommand (5 * (int) Action::record + 4); rig.run (100);
    equal ("  the last one on track 4", (double) rig.status (3).state, (double) State::recording);
    equal ("  an unknown number is refused", rig.looper.performCommand (110) || rig.looper.performCommand (-1), 0);
    Looper::TrackSettings odd;
    odd.levelDb = NAN; odd.pan = 7; odd.multiply = 0; odd.shuffle.slices = 1000; odd.decay = -3;
    rig.looper.setTrack (1, odd);
    const auto s = rig.looper.track (1);
    equal ("settings out of range are clamped", s.levelDb == -60 && s.pan == 1 && s.multiply == 1 && s.shuffle.slices == 64 && s.decay == 0, 1);
}

void testAnything()
{
    section ("Forty minutes of random use");
    int bad = 0, leaks = 0;
    double loudest = 0;
    for (int seed = 0; seed < 24; ++seed)
    {
        Rig rig (48000.0, seed % 3 == 0 ? 20.0 : 240.0);
        rig.keep = false;
        std::mt19937 random ((unsigned) seed);
        const auto pick = [&random] (int n) { return (int) (random() % (unsigned) n); };
        const auto unit = [&random] { return (float) (random() % 1000) / 999.0f; };
        rig.source = [] (int64_t n) { return Frame { (float) (0.05 * std::sin (0.031 * (double) n)), (float) ((n * 7919) % 1009) * 1.0e-4f - 0.05f }; };
        for (int64_t end = 48000LL * 100; rig.clock < end;)
        {
            rig.block = pick (4) == 0 ? 0 : 1 << pick (10);
            if (pick (3) != 0) rig.press ((Action) pick ((int) Action::count), pick (4));
            if (pick (12) == 0) rig.change (pick (4), [&] (auto& s)
            {
                s = { -6.0f * unit(), 2 * unit() - 1, false, pick (2) == 0, pick (4) == 0, (Looper::Speed) pick (3), 0.3f + 0.7f * unit(), 0.2f * unit(), 0.2f * unit(),
                      (Looper::Length) pick (3), 1 + pick (4), 1 + pick (8), { pick (2) == 0, 2 + pick (63), pick (2) == 0, unit(), unit(), unit() } };
            });
            if (pick (20) == 0) rig.change ([&] (auto& s)
            {
                s.quantise = (Looper::Quantise) pick (3); s.beatsPerBar = 1 + pick (7); s.beatQuarters = pick (2) ? 1.0 : 0.5; s.follow = (Looper::Follow) pick (3);
                s.overdubAfterRecord = pick (2) == 0; s.countInBeats = pick (3) ? 0 : pick (5); s.autoStart = pick (5) == 0; s.latencySamples = pick (2) ? 0 : pick (2000);
            });
            if (pick (15) == 0) { if (rig.playing) rig.playing = false; else rig.play (pick (100) * 0.37); }
            if (pick (25) == 0) { const double now = rig.ppqAt (rig.clock); rig.bpm = 60 + pick (120); rig.play (now); rig.playing = pick (2) == 0; }
            if (pick (400) == 0) rig.looper.reset();
            if (pick (300) == 0) rig.looper.prepare (48000.0, 128, seed % 3 == 0 ? 20.0 : 240.0);
            rig.keep = true; rig.wetL.clear(); rig.wetR.clear();
            rig.run (1 + pick (20000));
            for (float v : rig.wetL) { if (! std::isfinite (v)) ++bad; else loudest = std::max (loudest, (double) std::abs (v)); }
            for (float v : rig.wetR) if (! std::isfinite (v)) ++bad;
            for (int t = 0; t < 4; ++t) { const auto s = rig.status (t); if (s.length < 0 || s.position < 0 || (s.length > 0 && s.position > s.length)) ++bad; }
        }
        rig.press (Action::clearAll); rig.run (100000);
        leaks += rig.looper.freeSeconds() != rig.looper.poolSeconds();
    }
    equal ("samples or positions out of order", bad, 0);
    between ("loudest sample", loudest, 0.05, 20);
    equal ("runs that lost memory", leaks, 0);
}

void testSpeed()
{
    section ("Cost");
    const auto measure = [] (const char* name, bool worst)
    {
        Rig rig;
        rig.keep = false;
        rig.source = sine (440, 0.1);
        for (int t = 0; t < 4; ++t)
        {
            rig.change (t, [=] (auto& s) { s.decay = 0.5f; s.length = Looper::Length::free; if (worst) { s.speed = Looper::Speed::twice; s.shuffle = { true, 64, false, 0.5f, 1.0f, 0.5f }; } });
            rig.press (Action::record, t);
        }
        rig.run (48000 * 10);
        for (int t = 0; t < 4; ++t) rig.press (worst ? Action::overdub : Action::play, t);
        rig.run (1000);
        float l[64] {}, r[64] {};
        std::vector<double> times;
        for (int i = 0; i < 48000 * 10 / 64; ++i)
        {
            for (float& v : l) v = 0.1f;
            for (float& v : r) v = 0.1f;
            const auto from = std::chrono::steady_clock::now();
            rig.looper.process (l, r, 64, {});
            times.push_back (std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - from).count());
        }
        double sum = 0;
        for (double t : times) sum += t;
        std::sort (times.begin(), times.end());
        const double budget = 64 / 48000.0 * 1.0e6;
        std::printf ("      %s: mean %.1f us, 99.9 %% of blocks under %.1f us, longest %.1f us of %.0f us\n", name, sum / (double) times.size(), times[times.size() * 999 / 1000], times.back(), budget);
        return sum / (double) times.size() / budget * 100;
    };
    // Generous limits: other programs may be running. The printed numbers are what counts.
    between ("four tracks playing, 64-sample blocks: % of real time", measure ("playing", false), 0, 5);
    between ("four at double speed, shuffled, overdubbed: % of real time", measure ("worst case", true), 0, 40);
}
} // namespace

int main()
{
    std::setvbuf (stdout, nullptr, _IOLBF, 1024);
    const auto from = std::chrono::steady_clock::now();
    testRecording();
    testOverdub();
    testTrackControls();
    testDirectionAndSpeed();
    testGrid();
    testTurns();
    testReverseSolo();
    testLongSync();
    testTracks();
    testShuffle();
    testFiles();
    testThreads();
    testMemory();
    testPrepare();
    testDisplay();
    testAnything();
    testSpeed();
    section ("Real-time rules");
    equal ("allocations, frees and locks inside process(), whole run", (double) bench::AudioCall::faults.load(), 0);
    std::printf ("\n%d checks, %d failed, %.1f s\n", total, failed, std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count());
    return failed ? 1 : 0;
}
