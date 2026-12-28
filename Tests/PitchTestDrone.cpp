// Generators, ring modulators, the oscillator that follows loudness, effect sounds.
#include "PitchTestTools.h"
using namespace pitchtest;

namespace
{
const double fs = 48000.0;
const int sec = 48000;
double worstLine (Signal y, std::initializer_list<double> known, double reference)
{
    for (int round = 0; round < 3; ++round) for (double hz : known) remove (y, line (y, sec, sec, fs, hz), fs, hz);
    return db (strongest (y, sec + 2400, sec / 2, fs, 25, 20000) / reference);
}
} // namespace

int main()
{
    // --- three notes --------------------------------------------------------------------------------
    {
        Unit u ("pitch.triad-drone");
        Signal y = u.fresh (silence (3 * sec));
        double worst = 0;
        for (double hz : { 110.0, 164.8138, 220.0 }) worst = std::max (worst, std::abs (error (y, sec / 2, 2 * sec, fs, hz)));
        between ("triad drone, notes 45 52 57: largest error, cents", worst, 0, 0.5);
        // One sine alone: 60 % at -18 dB.
        u.set ("shape1", 0).set ("level2", 0).set ("level3", 0);
        y = u.fresh (silence (2 * sec));
        near ("triad drone: level of one sine, dBFS", db (level (y, sec, sec / 2, fs, 110)), -18 + db (0.6), 0.1);
        u.set ("reference", 432);
        near ("triad drone, Reference 432 Hz: note 45, cents off 108 Hz", error (u.fresh (silence (2 * sec)), sec / 2, sec, fs, 108), 0, 0.5);
        u.set ("reference", 440).set ("glide1", 1000).settle();
        Take t (u, silence (3 * sec));
        t.play (sec); u.set ("note1", 57); t.rest();
        near ("triad drone, Glide 1000 ms, 45 to 57: cents after 500 ms", cents (momentary (t.l, sec + sec / 2, 3000, fs, 155), 110), 600, 60);
        near ("triad drone, Glide 1000 ms: cents after 1000 ms", cents (momentary (t.l, 2 * sec + 1600, 3000, fs, 220), 110), 1200, 5);
        near ("triad drone, Glide 1000 ms: cents after 900 ms", cents (momentary (t.l, sec + 43200, 3000, fs, 207), 110), 1080, 54);
        // With and without an instrument.
        Unit v ("pitch.triad-drone"); v.set ("dry", 0);
        const Signal alone = v.fresh (silence (2 * sec)), with = v.fresh (noise (2 * sec, 0.3, 5));
        between ("triad drone: the drone does not depend on the input, dB", db (apart (alone, with, 0, 2 * sec)), -400, -100);
        // Off: silence after the decay, and the input as it was.
        Unit w ("pitch.triad-drone"); w.set ("decay", 200).settle();
        const Signal x = noise (3 * sec, 0.3, 6);
        Take o (w, x);
        o.play (sec); w.set ("play", 0); o.rest();
        between ("triad drone, Play off: input after the decay, dB", db (apart (o.l, x, sec + 10000, 2 * sec - 10000)), -400, -100);
    }
    // --- four frequencies ------------------------------------------------------------------------------
    {
        Unit u ("pitch.quad-drone");
        for (const char* p : { "pan1", "pan2", "pan3", "pan4" }) u.set (p, 0);
        for (const char* p : { "shape1", "shape2", "shape3", "shape4" }) u.set (p, 0);
        u.set ("freq1", 55).set ("freq2", 311.7).set ("freq3", 82.4).set ("freq4", 1234.5);
        const Signal y = u.fresh (silence (3 * sec));
        double worst = 0;
        for (double hz : { 55.0, 311.7, 82.4, 1234.5 }) worst = std::max (worst, std::abs (error (y, sec / 2, 2 * sec, fs, hz)));
        between ("quad drone: largest error of four frequencies, cents", worst, 0, 0.5);
        u.set ("freq2", 55.3).set ("level3", 0).set ("level4", 0);
        const Signal beat = u.fresh (silence (12 * sec));
        // Two equal sines: the envelope is zero once per beat.
        std::vector<int> dips; double low = 1; int at = 0; bool inside = false;
        for (int i = sec / 4; i + 1746 < 12 * sec; i += 48) { const double e = rms (beat, i, 1746); if (e < 0.02) { if (! inside || e < low) { low = e; at = i; } inside = true; } else if (inside) { dips.push_back (at); inside = false; low = 1; } }
        near ("quad drone, 55.0 and 55.3 Hz: beat, Hz", dips.size() > 1 ? (double) (dips.size() - 1) * fs / (dips.back() - dips.front()) : 0, 0.30, 0.006);
        u.set ("dry", 0);
        near ("quad drone: level with and without an instrument, dB", db (rms (u.fresh (noise (2 * sec, 0.3, 5)), 0, 2 * sec) / rms (u.fresh (silence (2 * sec)), 0, 2 * sec)), 0, 0.1);
        u.set ("level2", 0).set ("freq1", 440).set ("drift", 100);
        const Signal d = u.fresh (silence (20 * sec));
        double most = 0; for (int i = sec; i < 19 * sec; i += 4800) most = std::max (most, std::abs (cents (momentary (d, i, 2400, fs, 440), 440)));
        between ("quad drone, Drift 100: farthest from the frequency, cents", most, 10, 50);
    }
    // --- ring with fixed carriers --------------------------------------------------------------------------
    {
        Unit u ("pitch.fixed-ring");
        u.pick ("wave", "A3 sine").set ("mix", 100).set ("sustain", 0).set ("level", 0);
        const Signal y = u.fresh (sine (3 * sec, fs, 440, 0.1));
        near ("fixed ring, A3 with A4: cents off 220 Hz", error (y, sec / 2, 2 * sec, fs, 220), 0, 1);
        near ("fixed ring, A3 with A4: cents off 660 Hz", error (y, sec / 2, 2 * sec, fs, 660), 0, 1);
        near ("fixed ring, A3 with A4: level of a product, dB", db (level (y, sec, sec, fs, 660) / 0.1), -6.02, 0.2);
        between ("fixed ring: everything else, dB", worstLine (y, { 220, 660 }, 0.05), -300, -70);
        // Eight carriers from their note names, and the level of the string changes none.
        const char* names[8] { "A2 sine", "E3 sine", "A3 sine", "E4 sine", "A2 square", "D3 square", "G3 square", "C4 square" };
        const int midi[8] { 45, 52, 57, 64, 45, 50, 55, 60 };
        double worst = 0, moved = 0;
        for (int k = 0; k < 8; ++k)
        {
            u.pick ("wave", names[k]);
            const double want = 1000.0 + noteHz (midi[k]);
            const double a = pitch (u.fresh (sine (2 * sec, fs, 1000, 0.01)), sec / 2, sec, fs, want), b = pitch (u.fresh (sine (2 * sec, fs, 1000, 0.316)), sec / 2, sec, fs, want);
            worst = std::max (worst, std::abs (a - want)); moved = std::max (moved, std::abs (a - b));
        }
        between ("fixed ring: carriers against their note names, largest error, Hz", worst, 0, 0.1);
        between ("fixed ring: carrier between -40 and -10 dBFS, largest change, Hz", moved, 0, 0.1);
        u.pick ("wave", "A3 sine").set ("tune", 7);
        near ("fixed ring, Tune +7: carrier, cents off E4", cents (pitch (u.fresh (sine (2 * sec, fs, 1000, 0.1)), sec / 2, sec, fs, 1329.63) - 1000, 329.6276), 0, 1);
        // Sustain holds up a note that has faded.
        u.set ("tune", 0);
        const auto drop = [&] (double s) { u.set ("sustain", s); return db (rms (u.fresh (sine (sec, fs, 440, 0.003)), sec / 2, sec / 4) / rms (u.fresh (sine (sec, fs, 440, 0.1)), sec / 2, sec / 4)); };
        between ("fixed ring, Sustain 100: 30 dB of decay become, dB", drop (100), -14, -5);
        near ("fixed ring, Sustain 0: 30 dB stay, dB", drop (0), -30.5, 0.5);
    }
    // --- ring tuned like a note ---------------------------------------------------------------------------------
    {
        Unit u ("pitch.tuned-clang");
        u.set ("mix", 100).set ("level", 0);
        const Signal y = u.fresh (sine (3 * sec, fs, 440, 0.1));
        near ("tuned clang, 220 Hz with 440 Hz: difference, dB", db (level (y, sec, sec, fs, 220) / 0.1), -6.02, 0.2);
        near ("tuned clang, 220 Hz with 440 Hz: sum, dB", db (level (y, sec, sec, fs, 660) / 0.1), -6.02, 0.2);
        near ("tuned clang: sum, cents off 660 Hz", error (y, sec / 2, 2 * sec, fs, 660), 0, 1);
        between ("tuned clang, FM 0: everything else, input and carrier included, dB", worstLine (y, { 220, 660 }, 0.05), -300, -70);
        between ("tuned clang: leak of the input, dB", db (level (y, sec, sec, fs, 440) / 0.1), -400, -60);
        u.set ("octave", 1).set ("pitch", 7);
        near ("tuned clang, Octave 1, Pitch 7: carrier, cents off 659.26 Hz", cents (pitch (u.fresh (sine (2 * sec, fs, 2000, 0.1)), sec / 2, sec, fs, 2659.26) - 2000, 659.2551), 0, 1);
        // The right side a quarter of a carrier period later.
        u.set ("octave", 0).set ("pitch", 0).settle();
        const Pair q = u.run (sine (2 * sec, fs, 3000, 0.1));
        const double turn = std::arg (line (q.r, sec, sec / 2, fs, 3220) / line (q.l, sec, sec / 2, fs, 3220));
        near ("tuned clang: carrier of the right side against the left, periods", turn / (2 * kPi), -0.25, 0.01);
        // FM: index 2, modulator at the carrier's fifth, 329.63 Hz: Carson's lines around the sum.
        u.set ("fmAmount", 2.5);
        const Signal f = u.fresh (sine (3 * sec, fs, 3000, 0.1));
        // The modulator bends the frequency: lines at 3220 + n 329.63 Hz with J_n (2).
        const double j0 = 0.22389, j1 = 0.57672, j2 = 0.35283, a = level (f, sec, sec, fs, 3220), b = level (f, sec, sec, fs, 3549.6276), c = level (f, sec, sec, fs, 3879.2551);
        near ("tuned clang, FM index 2: first line against J1 (2), dB", db (b / 0.05), db (j1), 0.3);
        near ("tuned clang, FM index 2: centre against J0 (2), dB", db (a / 0.05), db (j0), 0.6);
        near ("tuned clang, FM index 2: second line against J2 (2), dB", db (c / 0.05), db (j2), 0.4);
        // Square carrier, modulator at the same pitch, input an octave up: all lines on 220 Hz.
        u.set ("fmPitch", 0).set ("shape", 10).set ("highCut", 20000);
        double stray = -400.0;
        for (double amount : { 0.0, 3.0, 10.0 }) { u.set ("fmAmount", amount); stray = std::max (stray, foreign (u.fresh (sine (70000 + sec, fs, 440, 0.1)), sec, fs, 220)); }
        between ("tuned clang, square, FM 0, 3 and 10: strongest line that is no partial, dB", stray, -400, -80);
    }
    // --- oscillator that listens to loudness -------------------------------------------------------------------------
    {
        Unit u ("pitch.nerve");
        u.set ("mix", 100).set ("depth", 0);
        const auto height = [&] (double dbfs, double hz)
        {
            // The products lie to either side of the oscillator by the note. The strongest
            // line is one of them; the other one tells which.
            const Signal y = u.fresh (sine (3 * sec, fs, hz, fromDb (dbfs)));
            double where = 0;
            strongest (y, sec, sec, fs, 25, 6000, &where);
            const double one = pitch (y, sec, sec, fs, where);
            double best = 0, osc = 0;
            for (double f : { one, one - hz, one + hz, hz - one })       // itself, upper, lower, lower folded at zero
            {
                if (f < 25) continue;
                const double both = std::min (level (y, sec, sec, fs, f + hz), level (y, sec, sec, fs, std::abs (f - hz)));
                if (both > best) { best = both; osc = f; }
            }
            return osc;
        };
        const double a = height (-40, 220), b = height (-30, 220), c = height (-20, 220);
        std::printf ("      nerve: oscillator at -40, -30, -20 dBFS: %.1f, %.1f, %.1f Hz\n", a, b, c);
        yes ("nerve: louder is higher, step by step", b > 1.05 * a && c > 1.05 * b);
        between ("nerve: factor over 20 dB", c / a, 2, 8);
        near ("nerve: the same level at 440 Hz against 220 Hz", height (-30, 440) / b, 1, 0.02);
        near ("nerve: readout of the oscillator against the sound", u.fx().readout (1) / height (-30, 440), 1, 0.02);
        u.set ("depth", 100).set ("speed", 4).set ("sens", 0);
        const Signal y = u.fresh (sine (4 * sec, fs, 440, 0.0316));
        const double osc = height (-30, 440);
        u.set ("depth", 100);
        std::vector<double> up; double last = 0;
        for (int i = sec; i < 4 * sec - 1200; i += 60) { const double v = momentary (y, i, 1440, fs, 440 + osc) - 440 - osc; if (last < 0 && v >= 0) up.push_back (i - 60 * v / (v - last)); last = v; }
        near ("nerve, Speed 4 Hz: vibrato, Hz", up.size() > 1 ? (double) (up.size() - 1) * fs / (up.back() - up.front()) : 0, 4, 0.08);
    }
    // --- effect sounds -----------------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.lab-noises");
        u.set ("mix", 100).set ("range", 100).set ("filter", 12000).set ("decay", 800);
        const Signal x = [&] { Signal s = silence (3 * sec); addTone (s, fs, 220, 0.2, sec / 4, 2 * sec); return s; }();
        const Signal y = u.fresh (x);
        const int start = onset (y, 0.01);
        // Four octaves at the start fall with the square of the time left: at the end, 220 Hz.
        const int end = start + (int) (0.8 * fs);
        const double close = 1200 * 4.0 * std::pow (0.035, 2.0);         // cents above the note 28 ms before the end
        near ("lab noises, falling zap: 28 ms before the end, cents above A3", cents (momentary (y, end - 1344, 1300, fs, 221), 220), close, 10);
        const double third = 220 * std::pow (2.0, 4 * std::pow (0.5, 2.0));
        near ("lab noises, falling zap: half way, cents off one octave up", cents (momentary (y, start + (int) (0.4 * fs), 900, fs, third), 440), 0, 60);
        const double first = momentary (y, start + 480, 240, fs, 3300);
        near ("lab noises, falling zap: 10 ms after the start, octaves above A3", std::log2 (first / 220), 4 * std::pow (1 - 0.0125, 2.0), 0.15);
        const auto lasts = [&] (double ms) { u.set ("decay", ms); const Signal s = u.fresh (x); int last = 0; for (int i = 0; i < (int) s.size(); ++i) if (std::abs (s[(size_t) i]) > 0.003) last = i; return (last - onset (s, 0.003)) / fs; };
        near ("lab noises: Decay 400 against 800 ms, length of the program", lasts (400) / lasts (800), 0.5, 0.025);
        double loudest = 0;
        for (int k = 0; k < 8; ++k) { u.set ("wave", k); loudest = std::max (loudest, peak (u.fresh (silence (sec)))); }
        between ("lab noises, eight programs without a pick, dBFS", db (loudest), -400, -90);
        // Every program says something, and no two say the same.
        std::vector<std::array<double, 72>> pictures;
        u.set ("decay", 800);
        bool all = true;
        for (int k = 0; k < 8; ++k)
        {
            u.set ("wave", k);
            const Signal s = u.fresh (x);
            all = all && rms (s, start, (int) (0.7 * fs)) > 0.01;
            std::array<double, 72> p {};
            for (int t = 0; t < 12; ++t) for (int band = 0; band < 6; ++band) p[(size_t) (t * 6 + band)] = 10 * std::log10 (powerAbove (s, start + t * 3000, 3000, fs, 200 * std::pow (2.0, band)) + 1.0e-9);
            pictures.push_back (p);
        }
        yes ("lab noises: all eight programs sound", all);
        double nearest = 1.0e9;
        for (size_t a = 0; a < 8; ++a) for (size_t b = a + 1; b < 8; ++b) { double d = 0; for (size_t k = 0; k < 72; ++k) d += std::abs (pictures[a][k] - pictures[b][k]) / 72; if (d < 4) std::printf ("      programs %d and %d: %.1f dB apart\n", (int) a + 1, (int) b + 1, d); nearest = std::min (nearest, d); }
        between ("lab noises: smallest mean difference between two programs, dB", nearest, 3, 100);
    }
    return finish();
}
