// Octaves for chords and the blocks built on them, and the deep bass octave.
#include "PitchTestTools.h"
using namespace pitchtest;

int main()
{
    const double fs = 48000.0;
    const int sec = 48000;
    const char* voices[4] { "oct2", "oct1", "up1", "up2" };
    const double times[4] { 0.25, 0.5, 2.0, 4.0 };
    const auto alone = [&] (Unit& u, int voice) { for (int k = 0; k < 4; ++k) u.set (voices[k], k == voice ? 100 : 0); };

    // --- the bank, heard through the organ block -----------------------------------------------------
    {
        Unit u ("pitch.choir-stack");
        u.set ("dry", 0);
        double worst = 0.0, loud = 0.0;
        for (int v = 0; v < 4; ++v)
        {
            alone (u, v);
            for (double hz : { 55.0, 110.0, 440.0, 1000.0 })
                worst = std::max (worst, std::abs (error (u.fresh (sine (2 * sec, fs, hz, 0.1)), sec / 2, sec, fs, hz * times[v])));
            if (v == 1 || v == 2) for (double hz : { 60.0, 82.4069, 150.0, 311.0, 700.0, 1300.0, 2000.0 })
                loud = std::max (loud, std::abs (db (level (u.fresh (sine (2 * sec, fs, hz, 0.1)), sec / 2, sec, fs, hz * times[v]) / 0.1)));
        }
        between ("bank: largest pitch error, four voices of 55, 110, 440, 1000 Hz, cents", worst, 0, 1);
        between ("bank: largest level error of an octave voice, 60 Hz to 2 kHz, dB", loud, 0, 1.5);

        // Two notes a fifth apart: the octave below each and nothing much between.
        const auto products = [&] (std::vector<double> notes)
        {
            alone (u, 1);
            Signal x = silence (3 * sec);
            for (double hz : notes) { const Signal one = sine (3 * sec, fs, hz, 0.1); for (size_t i = 0; i < x.size(); ++i) x[i] += one[i]; }
            Signal y = u.fresh (x);
            double e = 0.0, weakest = 1.0;
            for (double hz : notes) { e = std::max (e, std::abs (error (y, sec / 2, 2 * sec, fs, 0.5 * hz))); weakest = std::min (weakest, level (y, sec / 2, 2 * sec, fs, 0.5 * hz)); }
            for (int round = 0; round < 2; ++round) for (double hz : notes) remove (y, line (y, sec / 2, 2 * sec, fs, 0.5 * hz), fs, 0.5 * hz);
            return std::pair { e, db (strongest (y, sec / 2, 2 * sec, fs, 8.0, 500.0) / weakest) };
        };
        const auto fifth = products ({ 82.4069, 123.4708 });
        between ("bank, 82.4 and 123.5 Hz an octave down: pitch error, cents", fifth.first, 0, 3);
        between ("bank, 82.4 and 123.5 Hz: strongest other line, dB", fifth.second, -200, -25);
        const auto triad = products ({ 164.8138, 207.6523, 246.9417 });
        between ("organ, E3 G#3 B3 with -1 Octave: pitch error, cents", triad.first, 0, 3);
        between ("organ, E3 G#3 B3 with -1 Octave: strongest other line, dB", triad.second, -200, -25);
    }

    // --- organ -------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.choir-stack");
        u.set ("dry", 0);
        double worst = 0.0;
        for (int v = 0; v < 4; ++v) { alone (u, v); worst = std::max (worst, std::abs (error (u.fresh (tone (2 * sec, fs, 220.0, 0.1)), sec / 2, sec, fs, 220.0 * times[v]))); }
        between ("organ, A3: largest error of 55, 110, 440, 880 Hz, cents", worst, 0, 3);

        // No detune, no movement: sidebands of the upper voice.
        alone (u, 2);
        Signal y = u.set ("detune", 0).fresh (sine (4 * sec, fs, 440.0, 0.1));
        const double main = level (y, sec, 2 * sec, fs, 880.0);
        remove (y, line (y, sec, 2 * sec, fs, 880.0), fs, 880.0);
        between ("organ, Detune 0: strongest line near the upper voice, dB", db (strongest (y, sec, 2 * sec, fs, 860.0, 900.0) / main), -200, -60);
        // Full: 12 cents either way, 1.2 turns a second.
        const Signal w = u.set ("detune", 100).fresh (sine (4 * sec, fs, 440.0, 0.1));
        double hi = -100.0, lo = 100.0, crossings = 0.0, last = 0.0;
        for (int i = sec; i < sec + (int) (2.5 * sec); i += 240) { const double c = cents (momentary (w, i, 1600, fs, 880.0), 880.0); hi = std::max (hi, c); lo = std::min (lo, c); if (last < 0 && c >= 0) ++crossings; last = c; }
        near ("organ, Detune 100: highest point, cents", hi, 12, 1); near ("organ, Detune 100: lowest point, cents", lo, -12, 1);
        near ("organ, Detune 100: turns in 2.5 s", crossings, 3, 0);
        // The dry sound in the mode Direct does not care.
        for (const char* v : voices) u.set (v, 0);
        const Signal x = tone (sec, fs, 220.0, 0.1);
        u.set ("dry", 100).set ("attack", 500).set ("cutoff", 200);
        between ("organ, dry in the mode Direct against the input, dB", db (apart (u.fresh (x), x, 0, sec) / peak (x)), -400, -80);
        // ... and the other three modes do.
        u.pick ("dryRoute", "Swell").set ("attack", 1000);
        Signal gap = silence (3 * sec); addTone (gap, fs, 220.0, 0.1, sec / 2);
        const Signal s = u.fresh (gap);
        between ("organ, dry through the swell: level 100 ms after the pick against 1.5 s, dB", db (rms (s, sec / 2 + 4800, 2400) / rms (s, 2 * sec, 2400)), -60, -20);
        u.set ("attack", 0).pick ("dryRoute", "Swell + Filter").set ("cutoff", 440);
        const Signal f = u.fresh (tone (2 * sec, fs, 220.0, 0.1));
        // Two poles at 440 Hz with Q 0.71: partial 8 at 1760 Hz falls by 24.1 dB.
        near ("organ, dry through the filter: partial at 1760 Hz, dB", db (level (f, sec / 2, sec, fs, 1760.0) / (0.1 / 8)), -24.1, 0.4);
        // Resonance steps.
        double before = -100.0; bool rises = true;
        for (const char* q : { "1", "2", "3", "4" }) { u.pick ("q", q); const double p = db (level (u.fresh (tone (2 * sec, fs, 220.0, 0.1)), sec / 2, sec, fs, 440.0) / 0.05); rises = rises && p > before + 3.0; before = p; }
        yes ("organ, Resonance 1 to 4: the peak rises with every step", rises);
        near ("organ, Resonance 4: peak, dB (Q 6)", before, 15.6, 0.5);
    }

    // --- low chord ------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.low-chord");
        u.set ("direct", 0).set ("octave", 100).set ("range", 100);
        const double notes[3] { 110.0, 164.8138, 220.0 };
        const Signal x = chord (3 * sec, fs, { notes[0], notes[1], notes[2] }, 0.08);
        const Signal all = u.fresh (x);
        double worst = 0.0;
        for (double hz : notes) worst = std::max (worst, std::abs (error (all, sec / 2, 2 * sec, fs, 0.5 * hz)));
        between ("low chord, Range 100, A2 E3 A3: error of 55, 82.4, 110 Hz, cents", worst, 0, 3);
        const double fifthBefore = level (all, sec / 2, 2 * sec, fs, 82.4069);
        const Signal one = u.set ("range", 0).fresh (x);
        near ("low chord, Range 0: cents off 55 Hz", error (one, sec / 2, 2 * sec, fs, 55.0), 0, 3);
        between ("low chord, Range 0: 82.4 Hz against 55 Hz, dB", db (level (one, sec / 2, 2 * sec, fs, 82.4069) / level (one, sec / 2, 2 * sec, fs, 55.0)), -200, -20);
        near ("low chord, Range 0: level of 55 Hz against Range 100, dB", db (level (one, sec / 2, 2 * sec, fs, 55.0) / level (all, sec / 2, 2 * sec, fs, 55.0)), 0, 1.5);
        between ("low chord, Range 100: the fifth against the root, dB", db (fifthBefore / level (all, sec / 2, 2 * sec, fs, 55.0)), -6, 6);
        // The limit in between: 90 Hz times 55.6 to the power of the knob, so 671 Hz in the middle.
        u.set ("range", 50);
        const double under = level (u.fresh (sine (2 * sec, fs, 300.0, 0.1)), sec / 2, sec, fs, 150.0);
        Signal two = sine (2 * sec, fs, 110.0, 0.1); { const Signal h = sine (2 * sec, fs, 1500.0 * 1.013, 0.1); for (size_t i = 0; i < two.size(); ++i) two[i] += h[i]; }
        const Signal part = u.fresh (two);
        near ("low chord, Range 50: octave of 300 Hz, dB", db (under / 0.1), 0, 1);
        between ("low chord, Range 50: octave of 1520 Hz above a low note, dB", db (level (part, sec / 2, sec, fs, 0.5 * 1500.0 * 1.013) / 0.1), -200, -40);
        u.set ("octave", 0).set ("oct2", 100).set ("range", 100);
        const Signal deep = u.fresh (x);
        worst = 0.0;
        for (double hz : notes) worst = std::max (worst, std::abs (error (deep, sec / 2, (int) (2.4 * sec), fs, 0.25 * hz)));
        between ("low chord, -2 Octaves: error of 27.5, 41.2, 55 Hz, cents", worst, 0, 3);
    }

    // --- halo -------------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.octave-halo");
        for (const char* k : { "lower", "upper", "unison" }) u.set (k, 0);
        const Signal x = tone (2 * sec, fs, 220.0, 0.1);
        between ("halo, Direct alone against the input, dB", db (apart (u.fresh (x), x, 0, 2 * sec) / peak (x)), -400, -100);
        u.set ("direct", 0).set ("lower", 100);
        near ("halo, Lower: cents off 110 Hz", error (u.fresh (x), sec / 2, sec, fs, 110.0), 0, 3);
        u.set ("lower", 0).set ("upper", 100);
        near ("halo, Upper: cents off 440 Hz", error (u.fresh (x), sec / 2, sec, fs, 440.0), 0, 3);
        u.set ("upper", 0).set ("unison", 100).set ("detune", 100).settle();
        const Pair p = u.run (sine (6 * sec, fs, 220.0, 0.1));
        near ("halo, Detune 100: left unison, cents", cents (pitch (p.l, sec / 2, 5 * sec, fs, 221.3), 220.0), 10, 2);
        near ("halo, Detune 100: right unison, cents", cents (pitch (p.r, sec / 2, 5 * sec, fs, 218.7), 220.0), -10, 2);
        // Both on one side beat with their difference, 8 cents at 40 %.
        u.set ("detune", 40).pick ("output", "Mono");
        const Signal m = u.fresh (sine (12 * sec, fs, 220.0, 0.1));
        std::vector<double> dips;
        double low = 1.0; int at = 0; bool inside = false;
        for (int i = sec / 2; i + 480 < 12 * sec; i += 240)
        {
            const double e = rms (m, i, 480);
            if (e < 0.03) { if (! inside || e < low) { low = e; at = i; } inside = true; }
            else if (inside) { dips.push_back (at); inside = false; low = 1.0; }
        }
        const double beat = dips.size() > 1 ? (double) (dips.size() - 1) * fs / (dips.back() - dips.front()) : 0.0;
        near ("halo, Detune 40: beat of the unison pair at 220 Hz, Hz", beat, 220.0 * (std::pow (2.0, 8.0 / 1200.0) - 1.0), 0.051);
        // Shelves on the added sound only.
        u.set ("unison", 0).set ("lower", 100).set ("low", 12).set ("direct", 0);
        const double lift = db (level (u.fresh (sine (2 * sec, fs, 82.4069, 0.05)), sec / 2, sec, fs, 41.2034) / 0.05);
        near ("halo, Low +12: octave at 41 Hz, dB", lift, 12, 0.5);
    }

    // --- second strings -----------------------------------------------------------------------------------------
    {
        Unit u ("pitch.twelve");
        u.set ("detune", 0).set ("treble", 0).set ("blend", 100).set ("width", 0).pick ("pluck", "Together");
        const auto added = [&] (const Signal& x) { Signal y = u.fresh (x); for (size_t i = 0; i < y.size(); ++i) y[i] -= x[i]; return y; };
        const Signal low = added (sine (2 * sec, fs, 82.4069, 0.1));
        near ("twelve, E2: added line, cents off 164.81 Hz", error (low, sec / 2, sec, fs, 164.8138), 0, 3);
        near ("twelve, E2: level of the octave, dB", db (level (low, sec / 2, sec, fs, 164.8138) / 0.1), 0, 1);
        const Signal high = added (sine (2 * sec, fs, 329.6276, 0.1));
        between ("twelve, E4: octave against unison, dB", db (level (high, sec / 2, sec, fs, 659.2551) / level (high, sec / 2, sec, fs, 329.6276)), -200, -25);
        near ("twelve, E4: level of the unison, dB", db (level (high, sec / 2, sec, fs, 329.6276) / 0.1), 0, 1);
        // Partials of a low note above the border still get their octave: 5 x 82.4 = 412 Hz.
        const Signal rich = added (tone (2 * sec, fs, 82.4069, 0.1, 8));
        near ("twelve, E2 with partials: octave of the fifth partial, dB", db (level (rich, sec / 2, sec, fs, 824.069) / (0.1 / 5) ), 0, 2.5);
        // Pick spread.
        u.pick ("pluck", "Down stroke").set ("spread", 20);
        Signal x = silence (sec); addPluck (x, fs, 329.6276, 0.3, sec / 4, sec / 2, 5);
        const Signal y = added (x);
        // Both onsets at the same share of their own peak.
        const double late = 1000.0 * (onset (y, 0.25 * peak (y, 0, sec / 4 + 2400)) - onset (x, 0.25 * peak (x, 0, sec / 4 + 2400))) / fs;
        near ("twelve, Down stroke, Pick Spread 20 ms: added onset, ms later", late, 20, 3);
        // Steady detune beats with the string: 5 cents at 329.63 Hz.
        u.pick ("pluck", "Together").set ("detune", 5);
        const Signal d = added (sine (10 * sec, fs, 329.6276, 0.1));
        near ("twelve, Detune 5: beat of the unison at 329.63 Hz, Hz", pitch (d, sec, 8 * sec, fs, 330.58) - 329.6276, 0.953, 0.095);
    }

    // --- deep octave ------------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.deep-range");
        u.set ("normal", 0).set ("octave", 25);
        const auto out = [&] (double hz, double amp = 0.05) { return level (u.fresh (sine (3 * sec, fs, hz, amp)), sec, 2 * sec, fs, 0.5 * hz) / amp; };
        // The published band is that of the octave voice, so an input at 2 f shows the response at f.
        const double mid = out (60.0);
        double lo = 0.0, hi = 0.0;
        for (double f = 7.0; f < 16.0; f *= 1.02) if (out (2 * f) / mid > 0.7079) { lo = f; break; }
        for (double f = 90.0; f < 140.0; f *= 1.02) if (out (2 * f) / mid < 0.7079) { hi = f; break; }
        between ("deep range, Mid: upper -3 dB point of the voice, Hz", hi, 99, 121);
        if (lo > 0.0) between ("deep range, Mid: lower -3 dB point of the voice, Hz", lo, 9, 15.4);
        near ("deep range, Mid: slope between 220 and 440 Hz, dB per octave", db (out (440.0) / out (880.0)), 18, 1);
        u.set ("octave", 100);
        between ("deep range, Octave 100: gain of the voice for 55 Hz, dB", db (out (55.0, 0.02)), 12, 16);
        // Threshold: -70 dBV is 0.447 mV peak, against 4.3629 V full scale.
        const double edge = 0.447e-3 / 4.3629;
        between ("deep range: gain 3 dB above the threshold at 200 Hz, dB", db (out (200.0, edge * fromDb (3))), 0, 20);
        between ("deep range: gain 3 dB below the threshold at 200 Hz, dB", db (out (200.0, edge * fromDb (-3))), -400, -30);
        // Two notes: only the lower one gets an octave.
        u.set ("octave", 50);
        Signal two = chord (4 * sec, fs, { 41.2034, 97.9989 }, 0.08, 6);
        Signal y = u.fresh (two);
        near ("deep range, E1 with G2: cents off 20.60 Hz", error (y, sec, 3 * sec, fs, 20.6017), 0, 3);
        const double main = level (y, sec, 3 * sec, fs, 20.6017);
        between ("deep range, E1 with G2: line at 49 Hz against 20.6 Hz, dB", db (level (y, sec, 3 * sec, fs, 48.99945) / main), -200, -20);
        near ("deep range, A1: cents off 27.5 Hz", error (u.fresh (tone (3 * sec, fs, 55.0, 0.1)), sec, 2 * sec, fs, 27.5), 0, 3);
        u.set ("octave", 0).set ("normal", 100);
        const Signal x = noise (sec, 0.3, 9);
        between ("deep range: normal path against the input, dB", db (apart (u.fresh (x), x, 0, sec)), -400, -100);
        // The switch: Low is darker, High brighter.
        u.set ("normal", 0).set ("octave", 50);
        const auto third = [&] (const char* range) { u.pick ("range", range); const Signal s = u.fresh (sine (3 * sec, fs, 110.0, 0.05)); return db (level (s, sec, sec, fs, 165.0) / level (s, sec, sec, fs, 55.0)); };
        const double a = third ("Low"), b = third ("Mid"), c = third ("High");
        yes ("deep range: third partial of the voice grows from Low to Mid to High", a < b - 3.0 && b < c - 3.0);
    }
    return finish();
}
