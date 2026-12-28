// Checks of delay.graindrift: times, pitches, directions, density, freezing, stability, speed.
#include "DelayTestTools.h"

using namespace delaytest;

namespace
{
const char* kId = "delay.graindrift";
enum Mode { delayDensity, delayLfo, delayPitch, delayRandom, delayReverse, pitchDetune, pitchDensity, pitchLfo };

Unit wet (int mode, double param, double fs = 48000.0, int block = 64)
{
    Unit u (kId, fs, block);
    u.set ("mode", mode).set ("param", param).set ("mix", 100).set ("feedback", 0);
    return u;
}
double share (const Signal& s, int from, int n, int piece, double limit)
{
    int loud = 0, all = 0;
    for (int i = from; i + piece <= from + n; i += piece) { ++all; if (rms (s, i, piece) > limit) ++loud; }
    return (double) loud / all;
}

void times()
{
    std::printf ("--- times\n");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (double ms : { 20.0, 400.0, 2500.0 })
        {
            auto u = wet (delayDensity, 100, fs); u.set ("time", ms).settle();
            const auto y = u.run (pulse ((int) (fs * (ms * 0.001 + 0.3)), 0.5, 100)).l;
            int at = 0; for (int i = 0; i < (int) y.size(); ++i) if (std::abs (y[(size_t) i]) > std::abs (y[(size_t) at])) at = i;
            near ("delay at " + std::to_string ((int) fs) + " Hz, wanted " + std::to_string ((int) ms) + " ms", (at - 100) * 1000.0 / fs, ms, 0.05);
            near ("  its level", y[(size_t) at], 0.5, 0.001);
        }
    auto u = wet (delayDensity, 100); u.tempo (90).set ("note", 7).settle(); // 1/8
    const auto y = u.run (pulse (48000, 0.5)).l;
    int at = 0; for (int i = 0; i < 48000; ++i) if (std::abs (y[(size_t) i]) > std::abs (y[(size_t) at])) at = i;
    near ("1/8 at 90 bpm, ms", at / 48.0, 333.333, 0.05);

    // Scrambled delays lie between nothing and the full time, and are spread out.
    auto s = wet (delayRandom, 100); s.set ("time", 1000).set ("grain", 40).settle();
    double early = 0, late = 0;
    int hit = 0;
    for (int k = 0; k < 40; ++k)
    {
        const auto z = s.run (pulse (72000, 0.5)).l;
        double e = 0, sum = 0; for (int i = 0; i < 72000; ++i) { const double p = (double) z[(size_t) i] * z[(size_t) i]; e += p * i; sum += p; if (p > 0 && i > 49000) late = std::max (late, (double) i); }
        if (sum > 1e-6) { ++hit; if (e / sum < 24000) ++early; }
    }
    between ("random: share of pulses centred in the first half", early / std::max (hit, 1), 0.2, 0.8);
    between ("random: latest sample of any echo, ms", late / 48.0, 0, 1050);
}

void pitches()
{
    std::printf ("--- pitches\n");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (double semis : { -12.0, -5.0, 7.0, 12.0 })
            for (double hz : { 110.0, 440.0 })
            {
                auto u = wet (pitchDetune, 0, fs); u.set ("pitch", semis).settle();
                const int n = (int) (2 * fs);
                const auto y = u.run (sine (n, fs, hz, 0.25)).l;
                const double want = hz * std::exp2 (semis / 12.0), got = pitch (y, (int) (0.7 * fs), (int) (1.2 * fs), fs, want);
                char name[128]; std::snprintf (name, sizeof name, "%.0f Hz by %+.0f semitones at %.0f Hz, error in cents", hz, semis, fs);
                near (name, cents (got, want), 0, 3);
                std::snprintf (name, sizeof name, "  its level, dB");
                near (name, level (y, (int) (0.7 * fs), (int) (1.2 * fs), fs, want) - db (0.25), 0, 1.5);
            }
    // The random pitch stays inside its range: 12 * 0.5^2 = 3 semitones each way.
    auto u = wet (delayPitch, 50); u.set ("time", 200).set ("grain", 300).settle();
    const auto y = u.run (sine (48000 * 8, 48000, 440, 0.25)).l;
    auto t = track (y, 48000, 48000 * 7, 48000, 440, 480);
    std::sort (t.begin(), t.end());
    const double lo = cents (t[t.size() / 20], 440), hi = cents (t[t.size() - t.size() / 20], 440);
    between ("random pitch, lowest 5 % in cents", lo, -330, -150);
    between ("random pitch, highest 5 % in cents", hi, 150, 330);
    // LFO: 0.05 * 200^0.5 = 0.707 Hz between plus and minus Pitch.
    auto v = wet (pitchLfo, 50); v.set ("pitch", 5).set ("grain", 40).settle();
    const auto z = v.run (sine (48000 * 6, 48000, 440, 0.25)).l;
    auto w = track (z, 24000, 48000 * 5, 48000, 440, 480);
    std::sort (w.begin(), w.end());
    between ("pitch LFO, low end in cents", cents (w[w.size() / 20], 440), -520, -330);
    between ("pitch LFO, high end in cents", cents (w[w.size() - w.size() / 20], 440), 330, 520);
}

void directions()
{
    std::printf ("--- directions\n");
    // A chirp upwards comes back as falling pieces: within a grain the pitch goes the other way.
    const double fs = 48000; const int n = 96000;
    Signal x ((size_t) n); double phase = 0;
    for (int i = 0; i < n; ++i) { phase += 2 * kPi * (400.0 + 800.0 * i / fs) / fs; x[(size_t) i] = (float) (0.25 * std::sin (phase)); }
    for (int back = 0; back < 2; ++back)
    {
        auto u = wet (delayReverse, back * 100); u.set ("time", 600).set ("grain", 400).settle();
        const auto y = u.run (x).l;
        // The middle of a grain, where it sounds alone: grains begin every 200 ms.
        const int middle = (int) (0.2 * fs) * 6;
        const double base = 400.0 + 800.0 * (middle - 0.6 * fs) / fs;
        const double a = pitch (y, middle - 1900, 1200, fs, base), b = pitch (y, middle + 700, 1200, fs, base);
        between (back ? "reverse: slope inside a grain, Hz per s" : "forward: slope inside a grain, Hz per s", (b - a) / (2600.0 / fs), back ? -900 : 700, back ? -700 : 900);
    }
}

void density()
{
    std::printf ("--- density\n");
    double last = -1;
    for (int mode : { (int) delayDensity, (int) pitchDensity })
    {
        last = -1;
        for (double p : { 0.0, 50.0, 100.0 })
        {
            auto u = wet (mode, p); u.set ("grain", 60).set ("time", 100).settle();
            const auto y = u.run (sine (48000 * 10, 48000, 500, 0.25)).l;
            const double s = share (y, 24000, 48000 * 9, 240, 0.02);
            between ("share of time with sound, param " + std::to_string ((int) p), s, p == 0 ? 0.02 : p == 100 ? 0.999 : last, p == 0 ? 0.35 : 1.0);
            yes ("  more than before", s > last); last = s;
        }
    }
}

void freezing()
{
    std::printf ("--- freezing\n");
    for (int mode = 0; mode < 8; ++mode)
    {
        auto u = wet (mode, 100); u.set ("time", 500).settle();
        const int fs = 48000;
        u.run (sine (fs * 2, fs, 330, 0.25));
        u.set ("freeze", 1);
        u.run (sine (fs / 2, fs, 330, 0.25));
        const auto held = u.quiet (fs * 20).l;
        between ("mode " + std::to_string (mode) + ": held for 20 s, last second against the third, dB", db (rms (held, fs * 19, fs) / rms (held, fs * 2, fs)), -1.5, 1.5);
        const auto other = u.run (sine (fs, fs, 2000, 0.25)).l;
        between ("  a new note does not get in, dB", level (other, 0, fs, fs, 2000) - db (0.25), -300, -40);
        u.set ("freeze", 0);
        const auto after = u.quiet (fs * 3).l;
        between ("  after letting go it ends, dBFS", db (peak (after, fs * 2, fs)), -500, -100);
    }
    auto u = wet (delayDensity, 100); u.set ("time", 300).set ("autofreeze", 50).settle(); // -33 dBFS
    const auto quietNote = u.run (sine (48000, 48000, 330, 0.01));
    const auto z = u.quiet (48000).l;
    between ("auto freeze: a quiet note passes, dBFS after it", db (peak (z, 30000, 18000)), -500, -100);
    u.settle();
    u.run (sine (24000, 48000, 330, 0.25));
    const auto second = u.run (sine (24000, 48000, 1100, 0.25)).l;
    between ("auto freeze: a loud note stays, dB", level (second, 12000, 12000, 48000, 330) - db (0.25), -3, 3);
    between ("  and keeps the next one out, dB", level (second, 12000, 12000, 48000, 1100) - db (0.25), -300, -30);
}

void stability()
{
    std::printf ("--- stability\n");
    for (int mode = 0; mode < 8; ++mode)
        for (double semis : { -12.0, 0.0, 12.0 })
        {
            auto u = wet (mode, 100); u.set ("feedback", 100).set ("pitch", semis).set ("time", 60).set ("grain", 30).set ("spread", 100).settle();
            bool finite = true; double top = 0, late = 0;
            for (int s = 0; s < 12; ++s)
            {
                const auto y = u.run (s < 3 ? noise (48000, 0.7, (uint32_t) s + 1) : Signal (48000));
                for (const auto* q : { &y.l, &y.r }) for (float v : *q) finite = finite && std::isfinite (v);
                const double p = std::max (peak (y.l), peak (y.r)); top = std::max (top, p); if (s > 9) late = std::max (late, p);
            }
            char name[128]; std::snprintf (name, sizeof name, "mode %d, %+.0f semitones, feedback 100 %%: finite", mode, semis);
            yes (name, finite);
            between ("  peak", top, 0.01, 4.0); between ("  late against peak", late / top, 0, 1.0);
        }
    // Knobs that jump while it plays, NaN as a value.
    auto u = Unit (kId); u.settle();
    uint32_t seed = 99; bool finite = true; double top = 0;
    for (int k = 0; k < 4000; ++k)
    {
        seed = seed * 1664525u + 1013904223u;
        const auto& p = u.info().params[(seed >> 8) % u.info().params.size()];
        u.set (p.id, p.id == "level" ? 0.0 : p.min + (p.max - p.min) * ((seed >> 16) & 1023) / 1023.0);
        const auto y = u.run (noise (240, 0.5, seed));
        for (float v : y.l) finite = finite && std::isfinite (v);
        top = std::max (top, peak (y.l));
    }
    yes ("4000 random knob moves: finite", finite); between ("  peak", top, 0, 6.0);
    u.set ("time", std::nan ("")); yes ("NaN as a time: finite", std::isfinite (peak (u.run (noise (4800, 0.5, 3)).l)));
}

void tails()
{
    std::printf ("--- tail\n");
    for (int mode : { 0, 3, 4, 5, 7 }) for (double fb : { 0.0, 60.0 })
    {
        auto u = wet (mode, 100); u.set ("feedback", fb).set ("time", 300).set ("pitch", mode > 4 ? 5 : 0).settle();
        u.run (noise (48000, 0.5, 5));
        const int n = (int) (u.fx().tailSeconds() * 48000);
        const auto y = u.quiet (n + 9600).l;
        between ("mode " + std::to_string (mode) + ", feedback " + std::to_string ((int) fb) + ", tail " + std::to_string (u.fx().tailSeconds()) + " s: level behind it, dBFS", db (rms (y, n, 9600)), -500, -60);
    }
}

void blocks()
{
    std::printf ("--- block sizes and speed\n");
    for (int mode = 0; mode < 8; ++mode)
    {
        const auto x = noise (48000, 0.3, 21);
        auto a = wet (mode, 60, 48000, 1), b = wet (mode, 60, 48000, 512);
        for (auto* u : { &a, &b }) u->set ("pitch", 4).set ("feedback", 50).set ("spread", 50).settle();
        const auto p = a.run (x), q = b.run (x);
        yes ("mode " + std::to_string (mode) + ": blocks of 1 and 512 sound identical", p.l == q.l && p.r == q.r);
    }
    for (double fs : { 48000.0, 96000.0 }) for (double grain : { 10.0, 100.0 })
    {
        auto u = wet (pitchDetune, 80, fs); u.set ("pitch", 7).set ("feedback", 60).set ("spread", 60).set ("grain", grain);
        const auto x = noise ((int) fs, 0.3, 4);
        between ("CPU at " + std::to_string ((int) fs) + " Hz, grains of " + std::to_string ((int) grain) + " ms, % of a core", cpuPercent (u, x, x, 4), 0, 3);
    }
}
} // namespace

int main()
{
    Common c; c.cpuLimit = 3.0;
    common (kId, c);
    times(); pitches(); directions(); density(); freezing(); stability(); tails(); blocks();
    return finish();
}
