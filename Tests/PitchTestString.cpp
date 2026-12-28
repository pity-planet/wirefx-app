// Blocks that change how the string behaves: held note, sitar bridge, fretless neck.
#include "PitchTestTools.h"
using namespace pitchtest;

namespace
{
const double fs = 48000.0;
const int sec = 48000;
} // namespace

int main()
{
    // --- held note ----------------------------------------------------------------------------------------
    for (const char* source : { "Single note", "Chord" })
    {
        const std::string name = std::string ("held note, ") + source + ": ";
        const bool one = std::string (source) == "Single note";
        Unit u ("pitch.hold");
        u.pick ("source", source).set ("direct", 0).set ("rise", 150).settle();
        // A2 rings, the trigger goes down, the string is stopped, the note stays for ten seconds.
        Signal x = silence (12 * sec);
        addPluck (x, fs, 110, 0.3, 1000, sec, 3);
        Take t (u, x);
        t.play (36000); u.set ("trigger", 1); t.play ((int) (10.1 * sec));
        const int on = 36000;
        // The played string itself is a little sharp of 110 Hz with every partial; the first one by 0.035 cents.
        double worst = 0;
        for (int s = 0; s < 10; ++s) worst = std::max (worst, std::abs (error (t.l, on + 9600 + s * sec, sec - 9600, fs, 110)));
        between (name + "pitch in every second of ten, largest error, cents", worst, 0, 3);
        near (name + "pitch over the whole time, cents", error (t.l, on + 9600, 9 * sec, fs, 110), 0, 1.0);
        double lo = 1e9, hi = 0;
        for (int i = on + 9600; i + 4800 < on + 10 * sec; i += 4800) { const double r = rms (t.l, i, 4800); lo = std::min (lo, r); hi = std::max (hi, r); }
        between (name + "loudest against softest 100 ms in ten seconds, dB", db (hi / lo), 0, one ? 1.0 : 2.0);
        near (name + "level against the string at the trigger, dB", db (rms (t.l, on + 9600, 9 * sec) / rms (x, on - 4800, 4800)), 0, 1.5);
        u.set ("trigger", 0); t.rest();
        between (name + "after the release and the fade, dBFS", db (peak (t.l, (int) (11.2 * sec), (int) (0.7 * sec))), -400, -100);

        // Playing on top changes nothing in what is held.
        u.set ("direct", 100);
        const auto play = [&] (bool more)
        {
            u.settle();
            Signal y = x;
            if (more) addPluck (y, fs, 329.6276, 0.3, 3 * sec, 2 * sec, 9);
            Take k (u, y);
            k.play (36000); u.set ("trigger", 1); k.play (5 * sec); u.set ("trigger", 0);
            for (size_t i = 0; i < y.size(); ++i) k.l[i] -= y[i];
            return k.l;
        };
        const Signal a = play (false), b = play (true);
        between (name + "difference made by E4 on top, dB", db (apart (a, b, sec, 4 * sec) / peak (a, sec, 4 * sec)), -400, -50);

        // Hold Level.
        const auto loud = [&] (double p) { u.set ("effect", p).set ("direct", 0).settle(); Take k (u, x); k.play (36000); u.set ("trigger", 1); k.play (3 * sec); u.set ("trigger", 0); return rms (k.l, 2 * sec, sec); };
        near (name + "Hold Level 120 against 100, dB", db (loud (120) / loud (100)), 1.58, 0.2);
        // Rise.
        u.set ("effect", 100).set ("rise", 1000).settle();
        Take r (u, x);
        r.play (36000); u.set ("trigger", 1); r.play (3 * sec);
        near (name + "Rise 1000 ms: level half way, dB", db (rms (r.l, on + sec / 2 - 1309, 2618) / rms (r.l, on + 2 * sec, sec / 2)), -6.02, 1.2);
        u.set ("trigger", 0);
    }
    {
        // Chord: three notes stay three notes.
        Unit u ("pitch.hold");
        u.pick ("source", "Chord").set ("direct", 0).settle();
        Take t (u, chord (6 * sec, fs, { 110, 164.8138, 220 * 1.189207 }, 0.08, 8));
        t.play (sec); u.set ("trigger", 1); t.rest();
        double worst = 0;
        for (double hz : { 110.0, 164.8138, 220 * 1.189207 }) worst = std::max (worst, std::abs (error (t.l, 2 * sec, 4 * sec, fs, hz)));
        between ("held note, Chord: largest error of three notes, cents", worst, 0, 3);
        // The loop repeats no rhythm: no line in the envelope of the single note stands out.
        Unit v ("pitch.hold");
        v.set ("direct", 0).settle();
        Signal x = silence (14 * sec); addPluck (x, fs, 146.8324, 0.3, 1000, 13 * sec, 3);
        Take k (v, x);
        k.play (36000); v.set ("trigger", 1); k.rest();
        Signal env; for (int i = 2 * sec; i + 654 < 14 * sec; i += 327) env.push_back ((float) rms (k.l, i, 654));
        double mean = 0; for (float e : env) mean += e / env.size(); for (float& e : env) e -= (float) mean;
        between ("held note: strongest rhythm in the level of twelve seconds, % of the level", 100 * strongest (env, 0, (int) env.size(), fs / 327, 0.3, 30) / mean, 0, 3);
    }

    // --- sitar ----------------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.sitar");
        u.set ("resonance", 0).set ("depth", 100);
        double worst = 0;
        for (double hz : { 82.4069, 146.8324, 329.6276 }) worst = std::max (worst, std::abs (error (u.fresh (tone (2 * sec, fs, hz, 0.1)), sec / 2, sec, fs, hz)));
        u.set ("resonance", 100).set ("buzz", 100);
        for (double hz : { 82.4069, 146.8324, 329.6276 }) worst = std::max (worst, std::abs (error (u.fresh (tone (3 * sec, fs, hz, 0.1)), sec, 2 * sec, fs, hz)));
        between ("sitar: largest error of the fundamental, cents", worst, 0, 3);

        // Treble against Buzz on a D3 of -18 dBFS.
        u.set ("resonance", 0);
        const auto treble = [&] (double buzz, double dbfs)
        {
            u.set ("buzz", buzz);
            const Signal y = u.fresh (tone (2 * sec, fs, 146.8324, fromDb (dbfs), 40));
            return 10 * std::log10 (powerAbove (y, sec, sec / 2, fs, 2000) / std::pow (level (y, sec, sec / 2, fs, 146.8324), 2.0));
        };
        double before = -1000, first = 0, last = 0; bool rises = true;
        for (int b = 0; b <= 100; b += 20) { const double v = treble (b, -18); std::printf ("      Buzz %3d: %.1f dB above 2 kHz against the note\n", b, v); rises = rises && v > before; before = v; if (b == 0) first = v; last = v; }
        yes ("sitar: every step of Buzz adds treble", rises);
        between ("sitar: treble at Buzz 100 against 0, dB", last - first, 12, 40);
        between ("sitar: treble of the same setting at -38 against -18 dBFS, dB", treble (100, -38) - last, -60, -10);

        // Threshold: 10 % is -15 dBFS.
        u.set ("buzz", 100).set ("sens", 10);
        for (double dbfs : { -40.0, -10.0 })
        {
            Signal x = silence (sec); addPluck (x, fs, 146.8324, 1, 5000, 40000, 2); { const double p = peak (x); for (float& v : x) v *= (float) (fromDb (dbfs) / p); }
            const double change = db (apart (u.fresh (x), x, 0, sec) / peak (x));
            if (dbfs < -20) between ("sitar, Sensitivity 10: change of a pick at -40 dBFS, dB", change, -400, -80);
            else between ("sitar, Sensitivity 10: change of a pick at -10 dBFS, dB", change, -20, 10);
        }
        // Resonance: a comb on the note lifts its partials against what lies between them.
        u.set ("sens", 60).set ("buzz", 0);
        const auto between_ = [&] (double r) { u.set ("resonance", r); Signal x = tone (3 * sec, fs, 146.8324, 0.1); const Signal n = noise (3 * sec, 0.01, 8); for (size_t i = 0; i < x.size(); ++i) x[i] += n[i]; const Signal y = u.fresh (x); double a = 0, c = 0; for (int k = 1; k < 6; ++k) { a += std::pow (level (y, sec, sec, fs, (k + 0.02) * 146.8324), 2.0); for (int j = -3; j <= 3; ++j) c += std::pow (level (y, sec, sec, fs, (k + 0.5) * 146.8324 + j * 3), 2.0) / 7; } return 10 * std::log10 (a / c); };
        between ("sitar, Resonance 100 against 0: noise at the partials against between them, dB", between_ (100) - between_ (0), 6, 60);
        u.set ("effect", 0).set ("direct", 100);
        const Signal n = noise (sec, 0.3, 4);
        between ("sitar: direct sound against the input, dB", db (apart (u.fresh (n), n, 0, sec)), -400, -100);
        near ("sitar: latency, samples", u.fx().latencySamples(), 0, 0);
    }

    // --- fretless -------------------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.fretless");
        double worst = 0;
        for (double hz : { 82.4069, 220.0, 659.2551 }) worst = std::max (worst, std::abs (error (u.fresh (tone (2 * sec, fs, hz, 0.1)), sec / 2, sec, fs, hz)));
        u.pick ("voicing", "Bass");
        for (double hz : { 30.8677, 98.0 }) worst = std::max (worst, std::abs (error (u.fresh (tone (2 * sec, fs, hz, 0.1)), sec / 2, sec, fs, hz)));
        between ("fretless: largest error of the settled note, cents", worst, 0, 3);

        // Legato from A2 to B2, 200 cents.
        u.pick ("voicing", "Guitar").set ("attack", 0).set ("resonance", 0);
        Signal x = silence (3 * sec);
        double p = 0;
        for (int i = 0; i < 3 * sec; ++i) { p += (i < sec ? 110.0 : 123.4708) / fs; x[(size_t) i] = (float) (0.1 * (std::sin (2 * kPi * p) + 0.5 * std::sin (4 * kPi * p + 1) + 0.33 * std::sin (6 * kPi * p + 2))); }
        const auto slide = [&] (double blur, double& highestEarly)
        {
            u.set ("blur", blur);
            const Signal y = u.fresh (x);
            // Track the note itself: window of two and a half periods, on the first partial.
            mr::dsp::Biquad a, b; a.lowpass (fs, 150, 0.5412); b.lowpass (fs, 150, 1.3066);
            Signal low (y.size()); for (size_t i = 0; i < y.size(); ++i) low[i] = (float) b.process (a.process (y[i]));
            std::vector<double> c;
            const int window = blur > 0 ? 1200 : 960;
            double guess = 110;
            for (int i = sec - 4800; i < sec + 24000; i += 24) { guess = momentary (low, i, window, fs, guess); guess = std::clamp (guess, 90.0, 150.0); c.push_back (cents (guess, 110)); }
            int ten = -1, ninety = -1;
            for (int k = (int) c.size() - 1; k >= 0; --k) if (c[(size_t) k] < 180) { ninety = k; break; }
            for (int k = ninety; k >= 0; --k) if (c[(size_t) k] < 20) { ten = k; break; }
            highestEarly = 0; for (int k = 0; k < ten; ++k) highestEarly = std::max (highestEarly, c[(size_t) k]);
            return (ninety - ten) * 0.5;
        };
        double early = 0;
        near ("fretless, Blur +50, A2 to B2: 10 to 90 % of the way, ms", slide (50, early), 150, 30);
        between ("fretless, Blur +50: highest pitch before the slide, cents (no jump ahead)", early, -5, 60);
        // The window alone blurs a jump to about 8 ms, so the short slide can only be bounded.
        between ("fretless, Blur -50: 10 to 90 % of the way, ms", slide (-50, early), 0, 14);

        // The pick loses its edge.
        const auto edge = [&] (double attack)
        {
            u.set ("attack", attack).set ("blur", 0).set ("depth", 100);
            Signal k = silence (sec); addPluck (k, fs, 220, 0.3, 12000, 30000, 6);
            const Signal y = u.fresh (k);
            return 10 * std::log10 (powerAbove (y, 12000 + 240, 480, fs, 3000) + 1e-20);
        };
        between ("fretless, Attack 100 against 0: energy above 3 kHz in the first 10 ms, dB", edge (100) - edge (0), -80, -12);
        // Depth: how fast the partials open.
        const auto opens = [&] (double depth) { u.set ("attack", 0).set ("depth", depth); Signal k = silence (2 * sec); addTone (k, fs, 220, 0.1, sec / 2); const Signal y = u.fresh (k); const double full = powerAbove (y, sec + sec / 2, sec / 4, fs, 1500); for (int i = sec / 2; i < sec + sec / 2; i += 48) if (powerAbove (y, i, 436, fs, 1500) > 0.5 * full) return (i - sec / 2) / 48.0; return 1000.0; };
        const double fast = opens (100), slow = opens (0);
        std::printf ("      fretless: partials open to half their power after %.0f ms at Depth 100, %.0f ms at Depth 0\n", fast, slow);
        between ("fretless: opening at Depth 0 against 100, ms more", slow - fast, 25, 300);

        // Two notes at once: no slur, no crackle.
        u.set ("depth", 50);
        const Signal two = u.fresh (chord (2 * sec, fs, { 220, 311 }, 0.1)), single = u.fresh (tone (2 * sec, fs, 220, 0.1));
        const auto roughest = [] (const Signal& s) { double most = 0; for (int i = sec; i < 2 * sec - 1; ++i) most = std::max (most, std::abs ((double) s[(size_t) i + 1] - 2.0 * s[(size_t) i] + s[(size_t) i - 1])); return most / rms (s, sec, sec); };
        between ("fretless, two notes: sharpest corner against that of one note", roughest (two) / roughest (single), 0, 4);
        u.set ("effect", 0).set ("direct", 100);
        const Signal n = noise (sec, 0.3, 4);
        between ("fretless: direct sound against the input, dB", db (apart (u.fresh (n), n, 0, sec)), -400, -100);
    }
    return finish();
}
