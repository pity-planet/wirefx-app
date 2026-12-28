// The behavioural blocks against the targets in the specification and against what
// their own controls promise. Levels in dBFS here, because there is no circuit.
#include "FuzzTestTools.h"

using namespace fuzztest;

namespace
{
constexpr double kFull = mr::kFullScaleVolts;

// A sine of `dbfs` peak; harmonics come back relative to full scale.
Tone play (Unit& u, double hz, double dbfs, double settle = 0.6, double measure = 0.5)
{
    Tone t = u.tone (hz, fromDb (dbfs) * kFull, settle, measure);
    for (double& h : t.h) h /= kFull;
    t.level /= kFull; t.dc /= kFull; t.low /= kFull; t.high /= kFull;
    return t;
}
double level (const Tone& t, double dbfs) { return db (t.level * std::sqrt (2.0)) - dbfs; } // against bypass
double thd (const Tone& t) { double s = 0.0; for (size_t k = 2; k < 10; ++k) s += t.h[k] * t.h[k]; return std::sqrt (s) / t.h[1]; }

// Amplitude of one frequency in a stretch of sound, with a window against its neighbours.
double partial (const std::vector<float>& y, size_t from, size_t to, double hz, double fs)
{
    Complex s; double sum = 0.0;
    for (size_t i = from; i < to; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) (i - from) / (double) (to - from));
        s += w * y[i] * std::polar (1.0, -2.0 * kPi * std::fmod (hz / fs * (double) i, 1.0)); sum += w;
    }
    return 2.0 * std::abs (s) / sum;
}
// Exact frequency near a guess from the phase between the two halves.
double pitch (const std::vector<float>& y, size_t from, size_t to, double guess, double fs)
{
    double hz = guess;
    for (int round = 0; round < 6; ++round)
    {
        const size_t half = (to - from) / 2;
        const auto phase = [&] (size_t a)
        {
            Complex s;
            for (size_t i = 0; i < half; ++i) s += (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) half)) * y[a + i] * std::polar (1.0, -2.0 * kPi * std::fmod (hz / fs * (double) (a + i), 1.0));
            return std::arg (s);
        };
        hz += std::remainder (phase (from + half) - phase (from), 2.0 * kPi) / (2.0 * kPi) * fs / (double) half;
    }
    return hz;
}
std::vector<float> tones (double fs, double seconds, std::initializer_list<double> hz, double dbfs)
{
    std::vector<float> s ((size_t) (seconds * fs));
    for (size_t i = 0; i < s.size(); ++i) { double x = 0.0; for (double f : hz) x += std::sin (2.0 * kPi * f * (double) i / fs); s[i] = (float) (fromDb (dbfs) * x); }
    return s;
}
// A string: partials that die away one after the other.
std::vector<float> pluck (double fs, double seconds, double hz, double dbfs, double decay = 1.2)
{
    std::vector<float> s ((size_t) (seconds * fs));
    for (int k = 1; k < 24 && k * hz < 0.4 * fs; ++k)
        for (size_t i = 0; i < s.size(); ++i)
        {
            const double t = (double) i / fs;
            s[i] += (float) (fromDb (dbfs) * std::sin (kPi * k * 0.22) / k * std::exp (-t * (1.0 + 0.35 * k) / decay) * std::sin (2.0 * kPi * k * hz * t));
        }
    return s;
}
double loudness (const std::vector<float>& y, size_t from, size_t to) { double s = 0.0; for (size_t i = from; i < to; ++i) s += (double) y[i] * y[i]; return std::sqrt (s / (double) (to - from)); }

void maker (const char* id)
{
    // What the three blocks with this panel share.
    Unit u (id);
    between ("level-unity, dB", level (play (u.defaults().set ({ { "level", 50.0 } }), 220.0, -18.0), -18.0), -3, 3);
    u.defaults().set ({ { "level", 0.0 }, { "direct", 100.0 } });
    for (double f : { 60.0, 1000.0, 9000.0 }) between ("direct at " + std::to_string ((int) f) + " Hz, dB", level (play (u, f, -18.0), -18.0), -0.1, 0.1);
    const auto tonal = [&u] (double hz, double tone) { return db (play (u.defaults().set ({ { "tone", tone } }), hz, -30.0).h[1]); };
    near ("Tone +50 at 60 Hz against 0, dB", tonal (60.0, 50.0) - tonal (60.0, 0.0), -12, 0.8);
    near ("Tone +50 at 9 kHz against 0, dB", tonal (9000.0, 50.0) - tonal (9000.0, 0.0), 12, 0.8);
    near ("Tone -50 at 9 kHz against 0, dB", tonal (9000.0, -50.0) - tonal (9000.0, 0.0), -12, 0.8);
    const auto solo = [&u] (double hz, double on) { return db (play (u.defaults().set ({ { "solo", on }, { "level", 50.0 }, { "soloLevel", 50.0 } }), hz, -30.0).h[1]); };
    near ("Solo at 1.2 kHz, dB", solo (1200.0, 1.0) - solo (1200.0, 0.0), 4, 0.2);
    near ("Solo at 100 Hz, dB", solo (100.0, 1.0) - solo (100.0, 0.0), 0, 0.3);
    const double low = play (u.defaults().set ({ { "solo", 1.0 }, { "soloLevel", 50.0 } }), 220.0, -20.0).level;
    near ("Solo Level 100 against 50, dB", db (play (u.set ({ { "soloLevel", 100.0 } }), 220.0, -20.0).level / low), 12, 0.2);
}

void wisp()
{
    title ("fuzz.wisp");
    Unit u ("fuzz.wisp");
    Tone t = play (u.defaults().set ({ { "drive", 60.0 } }), 330.0, -30.0);
    between ("octave-share, dB", db (t.h[2] / t.h[1]), -6, 9);
    between ("fundamental-kept, dB", db (t.h[1] / *std::max_element (t.h.begin(), t.h.end())), -12, 0);
    for (double drive : { 20.0, 90.0, 120.0 })
    {
        t = play (u.set ({ { "drive", drive } }), 330.0, -30.0);
        between ("Drive " + std::to_string ((int) drive) + ": fundamental against the loudest partial, dB", db (t.h[1] / *std::max_element (t.h.begin(), t.h.end())), -12, 0);
        between ("  and an octave in it, dB", db (t.h[2] / t.h[1]), -14, 9);
    }
    // Bottom works ahead of the fuzz: with little drive it is a plain shelf.
    const auto shelf = [&u] (double b) { return db (play (u.defaults().set ({ { "drive", 0.0 }, { "bottom", b } }), 40.0, -60.0).h[1]); };
    near ("Bottom +50 at 40 Hz, dB", shelf (50.0) - shelf (0.0), 12, 0.7);
    maker ("fuzz.wisp");
}

void trench()
{
    title ("fuzz.trench");
    Unit u ("fuzz.trench");
    between ("low-kept, dB", db (play (u.defaults().set ({ { "drive", 120.0 } }), 41.0, -18.0).h[1]) + 18.0, -3, 3);
    u.defaults().set ({ { "drive", 60.0 } });
    const double upper = thd (play (u, 400.0, -18.0)), lower = thd (play (u, 41.0, -18.0));
    between ("upper-fuzz, %", 100.0 * upper, 25, 60);
    between ("low-thd, dB", db (upper / lower), 6, 60);
    for (double hz : { 30.0, 41.0, 60.0, 82.0, 120.0, 200.0 }) between ("fundamental of " + std::to_string ((int) hz) + " Hz against bypass, dB", db (play (u, hz, -18.0).h[1]) + 18.0, -6, 3);
    const auto weight = [&u] (double b) { return db (play (u.defaults().set ({ { "drive", 0.0 }, { "bottom", b } }), 35.0, -40.0).h[1]); };
    near ("Bottom +50 at 35 Hz, dB", weight (50.0) - weight (0.0), 12, 1.2);
    near ("Bottom -50 at 35 Hz, dB", weight (-50.0) - weight (0.0), -12, 1.2);
    maker ("fuzz.trench");
}

void workbench()
{
    title ("fuzz.workbench");
    Unit u ("fuzz.workbench");
    const auto third = [&u] (double b) { const Tone t = play (u.defaults().set ({ { "drive", 30.0 }, { "preBottom", b } }), 100.0, -18.0); return db (t.h[3]); };
    between ("pre-bottom, dB", third (50.0) - third (-50.0), 6, 40);
    const auto after = [&u] (double b) { u.defaults().set ({ { "drive", 0.0 }, { "postLow", b } }); return db (play (u, 60.0, -50.0).h[1] / play (u, 1000.0, -50.0).h[1]); };
    between ("post-low, dB", after (50.0) - after (0.0), 10, 13);
    const auto fifth = [&u] (double c) { return db (play (u.defaults().set ({ { "drive", 30.0 }, { "character", c } }), 1000.0, -18.0).h[5]); };
    between ("character, dB", fifth (50.0) - fifth (-50.0), 6, 40);
    const Tone o = play (u.defaults().set ({ { "octave", 100.0 } }), 330.0, -18.0);
    between ("octave, dB", db (o.h[2] / o.h[1]), 0, 60);
    const auto small = [&u] (const char* id, double v, double hz) { return db (play (u.defaults().set ({ { "drive", 0.0 }, { id, v } }), hz, -50.0).h[1]); };
    near ("Custom Bottom +50 at 40 Hz, dB", small ("preBottom", 50.0, 40.0) - small ("preBottom", 0.0, 40.0), 15, 0.7);
    near ("Custom Top +50 at 12 kHz, dB", small ("preTop", 50.0, 12000.0) - small ("preTop", 0.0, 12000.0), 15, 0.7);
    near ("Custom High -50 at 14 kHz, dB", small ("postHigh", -50.0, 14000.0) - small ("postHigh", 0.0, 14000.0), -12, 0.7);
    near ("Bottom -50 at 30 Hz, dB", small ("bottom", -50.0, 30.0) - small ("bottom", 0.0, 30.0), -12, 0.7);
    // The gate takes quiet notes away and leaves loud ones.
    u.defaults().set ({ { "gate", 6.0 } });
    const double loud = level (play (u, 220.0, -12.0), -12.0), quiet = level (play (u, 220.0, -36.0), -36.0);
    u.defaults();
    between ("Gate 6, change of a -12 dBFS note, dB", loud - level (play (u, 220.0, -12.0), -12.0), -4, 1);
    between ("Gate 6, change of a -36 dBFS note, dB", quiet - level (play (u, 220.0, -36.0), -36.0), -200, -20);
    maker ("fuzz.workbench");
}

void fork()
{
    title ("fuzz.fork");
    Unit u ("fuzz.fork");
    Tone t = play (u.defaults().set ({ { "duality", 0.0 }, { "filter", 10.0 } }), 82.0, -18.0);
    between ("saw-h2, dB", db (t.h[2] / t.h[1]), -8, -4.5);
    between ("saw-h3, dB", db (t.h[3] / t.h[1]), -12, -7.5);
    for (size_t k = 4; k < 9; ++k) near ("harmonic " + std::to_string (k) + " of the sawtooth, ideal " + std::to_string (db (1.0 / (double) k)) + ", dB", db (t.h[k] / t.h[1]), db (1.0 / (double) k), 0.7);
    between ("the ramp ends as far below zero as it starts above it: offset against level", std::abs (t.dc) / t.level, 0, 0.01);
    // The same height at any level above the threshold.
    const double strong = play (u, 82.0, -10.0).level, soft = play (u, 82.0, -40.0).level;
    near ("level of the sawtooth at -40 against -10 dBFS, dB", db (soft / strong), 0, 0.2);
    u.defaults().set ({ { "duality", 0.0 }, { "gate", -52.0 } });
    between ("gate, dBFS", db (play (u, 82.0, -62.0).level * std::sqrt (2.0)), -200, -80);
    between ("open 4 dB above the threshold, dBFS", db (play (u, 82.0, -48.0).level * std::sqrt (2.0)), -30, 0);
    between ("no-gate, dBFS", db (play (u.set ({ { "duality", 10.0 } }), 82.0, -62.0).level * std::sqrt (2.0)), -40, 0);
    t = play (u.defaults().set ({ { "duality", 10.0 }, { "filter", 10.0 } }), 82.0, -18.0);
    between ("even, dB", db (t.h[2] / t.h[1]), -200, -30);
    near ("third harmonic of the high-gain side, square -9.5, dB", db (t.h[3] / t.h[1]), -9.5, 1);
    const double b = play (u.defaults().set ({ { "duality", 10.0 }, { "filter", 5.0 } }), 82.0, -18.0).level, a = play (u.set ({ { "duality", 0.0 } }), 82.0, -18.0).level;
    near ("both sides of Duality are equally loud, dB", db (a / b), 0, 2);
    u.defaults().set ({ { "blend", 0.0 } });
    for (double f : { 41.0, 1000.0, 9000.0 }) between ("blend 0 at " + std::to_string ((int) f) + " Hz, dB", level (play (u, f, -18.0), -18.0), -0.05, 0.05);
    // The note stops dead: a decaying string is cut within a few milliseconds.
    u.defaults();
    const auto y = u.play (pluck (48000.0, 3.0, 82.4, -18.0, 0.35));
    size_t last = 0;
    for (size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > 0.02) last = i;
    between ("last loud sample of a decaying note, s", (double) last / 48000.0, 0.3, 2.5);
    between ("10 ms after it, dBFS", db (loudness (y, last + 480, last + 1440)), -400, -60);
}

void kelp()
{
    title ("fuzz.kelp");
    Unit u ("fuzz.kelp");
    u.defaults().set ({ { "gain", 7.0 } });
    between ("dynamics, dB", db (play (u, 110.0, -18.0).level / play (u, 110.0, -30.0).level), 9, 13);
    Tone t = play (u.defaults().set ({ { "harmonics", 1.0 }, { "high", 10.0 } }), 82.0, -18.0);
    between ("saw, dB", db (t.h[2] / t.h[1]), -9, -4);
    const Tone full = play (u.set ({ { "harmonics", 0.0 } }), 82.0, -18.0);
    between ("Full has more octave than Deep, dB", db (full.h[2] / full.h[1]) - db (t.h[2] / t.h[1]), 2, 30);
    double ring[2];
    for (int k = 0; k < 2; ++k)
    {
        u.defaults().set ({ { "harmonics", (double) k } });
        const auto y = u.play (tones (48000.0, 2.0, { 220.0, 330.0 }, -24.0));
        const double products = std::hypot (partial (y, 48000, 96000, 110.0, 48000.0), partial (y, 48000, 96000, 550.0, 48000.0));
        ring[k] = db (products / std::hypot (partial (y, 48000, 96000, 220.0, 48000.0), partial (y, 48000, 96000, 330.0, 48000.0)));
    }
    between ("ring, dB", ring[0] - ring[1], 6, 40);
    const auto clean = [&u] (double p) { return level (play (u.defaults().set ({ { "blend", 0.0 }, { "lowPath", p } }), 2000.0, -18.0), -18.0); };
    between ("lowpath, dB", clean (1.0) - clean (0.0), -60, -30);
    near ("clean path, full range, dB", clean (0.0), 0, 0.05);
    const auto small = [&u] (const char* id, double v, double hz) { return db (play (u.defaults().set ({ { "gain", 0.0 }, { "harmonics", 1.0 }, { "high", 10.0 }, { id, v } }), hz, -70.0).h[1]); };
    between ("mid, dB", small ("mid", 10.0, 600.0) - small ("mid", 5.0, 600.0), 10, 13);
    near ("Bass 0 at 41 Hz, dB", small ("bass", 0.0, 41.0) - small ("bass", 5.0, 41.0), -12, 1.8);
    between ("High 0 takes 3 kHz down, dB", small ("high", 0.0, 3000.0) - small ("high", 10.0, 3000.0), -30, -15);
    t = play (u.defaults().set ({ { "gain", 0.0 }, { "harmonics", 1.0 } }), 110.0, -50.0);
    between ("Gain 0, quiet note: second harmonic, dB", db (t.h[2] / t.h[1]), -200, -20);
}

void siren()
{
    title ("fuzz.siren");
    Unit u ("fuzz.siren");
    // The oscillator alone: a very quiet note opens the gain cell just enough.
    u.defaults().set ({ { "minFreq", 100.0 }, { "maxFreq", 800.0 }, { "oscLevel", 10.0 }, { "level", 10.0 }, { "gain", 0.0 }, { "sense", 0.0 }, { "oscTone", 10.0 } });
    auto y = u.play (tones (48000.0, 4.0, { 3000.0 }, -70.0));
    between ("osc-min, Hz", pitch (y, 96000, 192000, 100.0, 48000.0), 98, 102);
    u.defaults().set ({ { "maxFreq", 1000.0 }, { "sense", 10.0 }, { "oscLevel", 10.0 }, { "gain", 0.0 } });
    y = u.play (tones (48000.0, 4.0, { 220.0 }, -6.0));
    between ("osc-max, Hz", pitch (y, 96000, 192000, 1000.0, 48000.0), 950, 1050);
    // Harder picking, higher pitch.
    double last = 0.0;
    bool rising = true;
    for (double d : { -40.0, -28.0, -18.0 })
    {
        u.defaults().set ({ { "minFreq", 100.0 }, { "maxFreq", 1600.0 }, { "sense", 5.0 }, { "oscLevel", 10.0 }, { "shape", 0.0 }, { "gain", 0.0 } });
        y = u.play (tones (48000.0, 2.0, { 3000.0 }, d));
        double best = 0.0, at = 0.0;
        for (double f = 90.0; f < 1700.0; f *= 1.004) if (const double p = partial (y, 72000, 96000, f, 48000.0); p > best) { best = p; at = f; }
        std::printf ("      %.0f dBFS: oscillator at %.0f Hz\n", d, at);
        rising = rising && at > last * 1.05; last = at;
    }
    yes ("a stronger input drives the oscillator higher", rising);
    u.defaults();
    y = u.play (std::vector<float> (96000, 0.0f));
    between ("silence, dBFS", db (loudness (y, 0, y.size())), -400, -90);
    const Tone t = play (u.defaults().set ({ { "oscLevel", 0.0 }, { "tone", 10.0 } }), 110.0, -18.0);
    between ("square, dB", db (t.h[3] / t.h[1]), -11, -8);
    between ("symmetric clipping: second harmonic, dB", db (t.h[2] / t.h[1]), -400, -30);
    const Tone v = play (u.set ({ { "clipping", 1.0 } }), 110.0, -18.0);
    between ("uneven clipping: second harmonic, dB", db (v.h[2] / v.h[1]), -20, 0);
    // One second from -12 to -80 dBFS and on into silence: no step in the level.
    double lengths[2];
    for (int k = 0; k < 3; ++k)
    {
        u.defaults().set ({ { "sustain", k == 0 ? 6.0 : (k == 1 ? 2.0 : 9.0) } });
        std::vector<float> note (144000);
        for (size_t i = 0; i < note.size(); ++i) { const double s = (double) i / 48000.0; note[i] = (float) (s < 1.0 ? fromDb (-12.0 - 68.0 * s) * std::sin (2.0 * kPi * 440.0 * s) : 0.0); }
        y = u.play (note);
        std::vector<double> e;
        for (size_t i = 0; i + 240 <= y.size(); i += 240) e.push_back (db (loudness (y, i, i + 240)));
        double drop = 0.0; size_t end = 0;
        for (size_t i = 20; i + 1 < e.size(); ++i) { if (e[i + 1] > -80.0) { drop = std::max (drop, e[i] - e[i + 1]); end = i; } }
        if (k == 0) between ("fade, dB", drop, 0, 6); else lengths[k - 1] = (double) end * 0.005;
    }
    between ("Sustain 9 rings longer than 2 by, s", lengths[1] - lengths[0], 0.2, 3);
}

void tinder()
{
    title ("fuzz.tinder");
    Unit u ("fuzz.tinder");
    // Small signal: the notch alone, by comparing with the notch set flat.
    const auto depth = [&u] (double hz, double f, double g) { const double a = u.defaults().set ({ { "drive", 0.0 }, { "notchFreq", f }, { "notchGain", g } }).gain (hz, 1.0e-3), b = u.set ({ { "notchGain", 0.0 } }).gain (hz, 1.0e-3); return a - b; };
    double least = 0.0, at = 0.0;
    for (double f = 560.0; f < 860.0; f *= 1.01) if (const double g = depth (f, 700.0, -24.0); g < least) { least = g; at = f; }
    between ("notch-hz, Hz", at, 665, 735);
    between ("notch-gain, dB", depth (700.0, 700.0, -12.0), -13, -11);
    near ("Notch Gain +12, dB", depth (1500.0, 1500.0, 12.0), 12, 0.5);
    u.defaults().set ({ { "drive", 0.0 }, { "notchGain", 0.0 } });
    between ("band, dB", u.gain (10000.0, 1.0e-3) - u.gain (1000.0, 1.0e-3), -20, -8);
    const auto low = [&u] (double t) { return u.defaults().set ({ { "drive", 0.0 }, { "notchGain", 0.0 }, { "thick", t } }).gain (45.0, 1.0e-3) - u.gain (1000.0, 1.0e-3); };
    between ("Thick opens the lows at 45 Hz, dB", low (10.0) - low (0.0), 6, 14);
    const Tone t = play (u.defaults().set ({ { "drive", 5.0 } }), 220.0, -18.0);
    between ("even, dB", db (t.h[2] / t.h[1]), -20, -3);
    // A hard note charges the coupling. With a slow Attack a quiet note right behind it is
    // still choked and blooms, with a fast one it is there at once.
    double hole[2];
    for (int k = 0; k < 2; ++k)
    {
        u.defaults().set ({ { "drive", 6.0 }, { "attack", k == 0 ? 0.0 : 10.0 } });
        std::vector<float> in (48000);
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (fromDb (i < 24000 ? 0.0 : -40.0) * std::sin (2.0 * kPi * 440.0 * (double) i / 48000.0));
        const auto y = u.play (in);
        hole[k] = db (partial (y, 24480, 25200, 440.0, 48000.0) / partial (y, 43000, 47800, 440.0, 48000.0));
    }
    between ("Attack 0: a quiet note 10 to 25 ms after a loud one, dB", hole[0], -60, -3);
    between ("Attack 10: the same, dB", hole[1], -2, 2);
}

void fjord()
{
    title ("fuzz.fjord");
    Unit u ("fuzz.fjord");
    u.defaults().set ({ { "split", 0.0 }, { "fundamental", 0.0 } });
    auto y = u.play (tones (48000.0, 6.0, { 220.0 }, -18.0));
    between ("div2, Hz", pitch (y, 48000, 288000, 110.0, 48000.0), 109.99, 110.01);
    between ("nothing at the played pitch with Fundamental at 0, dB", db (partial (y, 48000, 288000, 220.0, 48000.0) / partial (y, 48000, 288000, 110.0, 48000.0)), -400, -40);
    u.defaults().set ({ { "split", 10.0 }, { "fundamental", 0.0 } });
    y = u.play (tones (48000.0, 6.0, { 220.0 }, -18.0));
    between ("div4, Hz", pitch (y, 48000, 288000, 55.0, 48000.0), 54.99, 55.01);
    u.defaults().set ({ { "fundamental", 0.0 } });
    const double loud = play (u, 220.0, -18.0).level, quiet = play (u, 220.0, -30.0).level;
    between ("tracking, dB", db (quiet / loud), -14, -10);
    u.defaults();
    y = u.play (std::vector<float> (96000, 0.0f));
    between ("silence, dBFS", db (loudness (y, 0, y.size())), -400, -90);

    // Clean division: nearly all the energy of the sub tone sits on odd multiples of half
    // the played pitch.
    u.defaults().set ({ { "split", 0.0 }, { "fundamental", 0.0 } });
    double worstSine = 100.0, worstString = 100.0;
    for (double hz : { 41.2, 82.4, 146.8, 246.9, 440.0, 659.3, 987.8 })
        for (int k = 0; k < 2; ++k)
        {
            u.fx().reset();
            y = u.play (k == 0 ? tones (48000.0, 1.2, { hz }, -18.0) : pluck (48000.0, 1.2, hz, -12.0));
            const size_t from = 9600, to = 52800;
            double on = 0.0;
            for (int m = 1; m < 40 && m * hz / 2.0 < 20000.0; m += 2) { const double p = partial (y, from, to, m * hz / 2.0, 48000.0); on += 0.5 * p * p; }
            double all = 0.0, sum = 0.0;
            for (size_t i = from; i < to; ++i) { const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) (i - from) / (double) (to - from)); all += w * w * y[i] * y[i]; sum += w; }
            all /= sum * sum / (double) (to - from) ; all /= (double) (to - from);
            const double share = 100.0 * on / all;
            (k == 0 ? worstSine : worstString) = std::min (k == 0 ? worstSine : worstString, share);
            if (share < 80.0) std::printf ("      %.1f Hz, %s: %.0f %%\n", hz, k == 0 ? "sine" : "string", share);
        }
    between ("range, sines from 41 to 988 Hz: energy on the sub tone, %", worstSine, 90, 101);
    between ("range, plucked strings: energy on the sub tone, %", worstString, 80, 101);
    const auto small = [&u] (const char* id, double v, double hz) { return db (play (u.defaults().set ({ { "sub", 0.0 }, { "drive", 0.0 }, { id, v } }), hz, -40.0).h[1]); };
    near ("Bass +12 at 41 Hz, dB", small ("bass", 12.0, 41.0) - small ("bass", 0.0, 41.0), 12, 1.0);
    near ("Treble -12 at 12 kHz, dB", small ("treble", -12.0, 12000.0) - small ("treble", 0.0, 12000.0), -12, 0.8);
    const double soft = db (play (u.defaults().set ({ { "sub", 0.0 }, { "drive", 0.0 } }), 220.0, -18.0).h[3]), hard = db (play (u.set ({ { "drive", 10.0 } }), 220.0, -18.0).h[3]);
    between ("Drive 10 against 0, third harmonic, dB", hard - soft, 6, 80);
}
} // namespace

int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    const std::pair<const char*, void (*)()> all[] { { "wisp", wisp }, { "trench", trench }, { "workbench", workbench }, { "fork", fork }, { "kelp", kelp }, { "siren", siren }, { "tinder", tinder }, { "fjord", fjord } };
    for (const auto& [name, run] : all) if (only.empty() || only == name) run();
    return finish();
}
