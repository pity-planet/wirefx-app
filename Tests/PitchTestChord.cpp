// The shifter for chords, through the blocks that are fully wet: glide, capo, treadle.
#include "PitchTestTools.h"
using namespace pitchtest;

int main()
{
    const double fs = 48000.0;
    const int sec = 48000;
    const auto ratio = [] (double semis) { return std::pow (2.0, semis / 12.0); };

    // --- engine, through the glide block ------------------------------------------------------------
    {
        Unit u ("pitch.chord-glide");
        u.set ("autoEq", 0).set ("interval", -5).pick ("tracking", "X Stable");
        const auto worst = [&] (std::initializer_list<double> notes)
        {
            const Signal y = u.fresh (chord ((int) (2.5 * sec), fs, notes, 0.08));
            double e = 0.0;
            for (double hz : notes) e = std::max (e, std::abs (error (y, sec / 2, (int) (1.9 * sec), fs, hz * ratio (-5))));
            return e;
        };
        between ("glide -5, X Stable, low E power chord 82.4 123.5 164.8: cents", worst ({ 82.4069, 123.4708, 164.8138 }), 0, 3);
        between ("glide -5, X Stable, 164.8 246.9 329.6: cents", worst ({ 164.8138, 246.9417, 329.6276 }), 0, 3);

        // The four tracking settings: delay as reported, order as published.
        const char* names[4] { "X Fast", "Fast", "Stable", "X Stable" };
        const int want[4] { 512, 1024, 1536, 2048 };
        Signal x = silence (2 * sec);
        for (int k = 0; k < 6; ++k) for (int n : { 45, 52, 57 }) addPluck (x, fs, noteHz (n + k), 0.15, k * sec / 3, sec / 3, (uint32_t) (n * 7 + k));
        for (int m = 0; m < 4; ++m)
        {
            u.pick ("tracking", names[m]).set ("interval", 0);
            const Signal y = u.fresh (x);
            const int late = u.fx().latencySamples();
            near (std::string ("tracking ") + names[m] + ": latency at 48 kHz, samples", late, want[m], 0);
            between (std::string ("tracking ") + names[m] + ", unison: difference to the delayed input, dB", db (apart (y, x, 0, 2 * sec - late, late) / peak (x)), -400, -60);
        }

        // Three clean notes keep their level at every interval.
        double off = 0.0;
        u.pick ("tracking", "X Stable");
        for (int semis : { -24, -12, -5, 3, 12, 24 })
        {
            u.set ("interval", semis);
            Signal s = silence (2 * sec);
            for (double hz : { 220.0, 329.6276, 554.3653 }) { const Signal one = sine (2 * sec, fs, hz, 0.08); for (size_t i = 0; i < s.size(); ++i) s[i] += one[i]; }
            const Signal y = u.fresh (s);
            for (double hz : { 220.0, 329.6276, 554.3653 }) off = std::max (off, std::abs (db (level (y, sec / 2, sec, fs, hz * ratio (semis)) / 0.08)));
        }
        between ("three sines, six intervals: largest change of level, dB", off, 0, 1.0);

        // One sine has to come out as one sine: the side lobes a window makes of it belong
        // to it and move with it.
        double rest = -400.0;
        for (const char* name : names)
            for (double hz : { 220.0, 440.0, 554.3653, 1760.0 })
            {
                u.pick ("tracking", name).set ("interval", 3);
                Signal y = u.fresh (sine (2 * sec, fs, hz, 0.1));
                const double whole = rms (y, sec, sec / 2);
                for (int round = 0; round < 2; ++round) remove (y, line (y, sec / 2, sec, fs, hz * ratio (3)), fs, hz * ratio (3));
                rest = std::max (rest, db (rms (y, sec, sec / 2) / whole));
            }
        between ("one sine, four trackings, +3: everything but the line, dB", rest, -400, -40);

        // An impulse: nothing may come out long before it.
        u.set ("interval", 7).pick ("tracking", "X Stable").settle();
        Signal click = silence (sec);
        click[20000] = 0.5f;
        const Signal y = u.fresh (click);
        const int late = u.fx().latencySamples();
        const double top = peak (y);
        between ("impulse: loudest sample more than half a window early, dB", db (peak (y, 0, 20000 + late - late / 2) / top), -400, -30);
        int at = 0;
        for (int i = 0; i < sec; ++i) if (std::abs (y[(size_t) i]) == (float) top) at = i;
        near ("impulse: loudest sample, samples after the reported latency", at - 20000 - late, 0, 48);
    }

    // Other sample rates: the windows keep their length in time as far as powers of two go.
    for (double rate : { 44100.0, 96000.0 })
    {
        Unit u ("pitch.chord-glide", rate);
        u.set ("autoEq", 0).set ("interval", -5).pick ("tracking", "X Stable");
        const int second = (int) rate;
        const Signal y = u.fresh (chord ((int) (2.5 * second), rate, { 82.4069, 123.4708, 164.8138 }, 0.08));
        double e = 0.0;
        for (double hz : { 82.4069, 123.4708, 164.8138 }) e = std::max (e, std::abs (error (y, second / 2, (int) (1.9 * second), rate, hz * ratio (-5))));
        between (text ("glide -5, X Stable, low E power chord at %.1f kHz: cents", rate / 1000), e, 0, 3);
        near (text ("tracking X Stable at %.1f kHz: latency, samples", rate / 1000), u.fx().latencySamples(), rate > 60000 ? 4096 : 2048, 0);
    }

    // --- glide ----------------------------------------------------------------------------------------
    {
        Unit u ("pitch.chord-glide");
        u.set ("autoEq", 0).set ("interval", 12).set ("shiftTime", 1000).set ("returnTime", 500).set ("engage", 0).settle();
        const int late = u.fx().latencySamples();
        Take t (u, sine (6 * sec, fs, 220.0, 0.1));
        t.play (sec); u.set ("engage", 1); t.play (2 * sec); u.set ("engage", 0); t.play (2 * sec);
        const auto at = [&] (double seconds, double guess) { return cents (momentary (t.l, (int) (seconds * sec) + late, 1200, fs, guess), 220.0); };
        near ("glide of 1000 ms to +12: cents after 500 ms", at (1.5, 311.0), 600, 15);
        near ("glide of 1000 ms to +12: cents after 250 ms", at (1.25, 261.0), 300, 15);
        near ("glide of 1000 ms to +12: cents after 1000 ms and the window", at (2.05, 440.0), 1200, 15);
        near ("release, 500 ms: cents after 250 ms", at (3.25, 311.0), 600, 15);
        near ("release: cents at the end", at (3.6, 220.0), 0, 5);
        // The unison comes back sample for sample once the phases have unwound.
        const Signal x = sine (6 * sec, fs, 220.0, 0.1);
        between ("released for 1.4 s: difference to the delayed input, dB", db (apart (t.l, x, (int) (4.6 * sec), sec / 4, late) / 0.1), -400, -60);

        for (int bend : { 5, -5, 3 })
        {
            u.set ("shiftCurve", bend).set ("engage", 0).settle();
            Take g (u, sine (3 * sec, fs, 220.0, 0.1));
            g.play (sec); u.set ("engage", 1); g.rest();
            double highest = 0.0, before = 220.0;
            for (int ms = 0; ms < 1000; ms += 5) { before = momentary (g.l, sec + 48 * ms + late, 1200, fs, before); highest = std::max (highest, cents (before, 220.0)); }
            const double end = cents (momentary (g.l, 2 * sec + 2400 + late, 2400, fs, 440.0), 220.0);
            if (std::abs (bend) == 5) between (text ("curve %d: overshoot in %% of the interval", bend), 100.0 * (highest - 1200.0) / 1200.0, 1, 5);
            else between (text ("curve %d: overshoot in %% of the interval", bend), 100.0 * (highest - 1200.0) / 1200.0, -1, 0.8);
            near (text ("curve %d: cents at the end", bend), end, 1200, 5);
            const double half = cents (momentary (g.l, sec + sec / 2 + late, 1200, fs, bend > 0 ? 420.0 : 240.0), 220.0);
            if (bend > 0) between (text ("curve %d: starts fast, cents at half time", bend), half, 800, 1260); else between (text ("curve %d: starts slowly, cents at half time", bend), half, 0, 400);
        }
        u.set ("shiftCurve", 0);

        // Fine tuning.
        u.set ("engage", 1).set ("interval", 0).set ("cents", 50);
        near ("cents +50 on interval 0", cents (pitch (u.fresh (sine (2 * sec, fs, 440.0, 0.1)), sec / 2, sec, fs, 452.9), 440.0), 50, 1);
    }

    // --- equaliser ------------------------------------------------------------------------------------
    {
        Unit u ("pitch.chord-glide");
        u.set ("interval", 12).set ("autoEq", 0);
        const Signal x = noise (6 * sec, 0.2, 3);
        const auto third = [&] (const Signal& s, double hz) // power in a third of an octave
        {
            mr::dsp::Biquad a, b; a.bandpass (fs, hz, 4.3); b.bandpass (fs, hz, 4.3);
            double p = 0.0;
            for (int i = 0; i < (int) s.size(); ++i) { const double y = b.process (a.process (s[(size_t) i])); if (i > sec) p += y * y; }
            return 10.0 * std::log10 (p / (s.size() - (size_t) sec));
        };
        const Signal flat = u.fresh (x);
        u.set ("autoEq", 10);
        const Signal bent = u.fresh (x);
        // Without the equaliser the density of the noise is the same everywhere.
        const double low = third (flat, 500) - third (x, 500), high = third (flat, 6000) - third (x, 6000);
        near ("Auto EQ 0: tilt of shifted noise between 0.5 and 6 kHz, dB", high - low, 0, 1.0);
        // An octave of a sound that falls with 12 dB per octave comes out 12 dB brighter.
        near ("Auto EQ 10 on +12: treble at 12 kHz against no equaliser, dB", third (bent, 12000) - third (flat, 12000), -12, 0.6);
        near ("Auto EQ 10 on +12: lows at 100 Hz against no equaliser, dB", third (bent, 100) - third (flat, 100), 0, 0.6);
    }

    // --- capo -------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.capo");
        u.set ("interval", -2).set ("autoEq", 0);
        // Six open strings strummed over 60 ms, long enough to measure the ringing chord.
        const double strings[6] { 82.4069, 110.0, 146.8324, 195.9977, 246.9417, 329.6276 }, wanted[6] { 73.416, 97.999, 130.813, 174.614, 220.0, 293.665 };
        for (const char* mode : { "Stable", "X Stable" })
        {
            u.pick ("tracking", mode);
            Signal x = silence (3 * sec);
            for (int k = 0; k < 6; ++k) addTone (x, fs, strings[k], 0.05, k * 480, -1, 6);
            const Signal y = u.fresh (x);
            double worst = 0.0;
            for (int k = 0; k < 6; ++k) worst = std::max (worst, std::abs (error (y, sec / 2, (int) (2.4 * sec), fs, wanted[k])));
            between (std::string ("capo -2, open strings, ") + mode + ": largest pitch error, cents", worst, 0, 3);
        }
        // One note at a time: where the input was, nothing may be left.
        double worst = 0.0, dry = -400.0;
        for (int semis : { -12, -7, -1, 5, 12 }) for (double hz : { 30.8677, 82.4069, 329.6276, 659.2551 })
        {
            u.set ("interval", semis).pick ("tracking", "X Stable");
            const Signal y = u.fresh (sine (2 * sec, fs, hz, 0.1));
            worst = std::max (worst, std::abs (error (y, sec / 2, (int) (1.4 * sec), fs, hz * ratio (semis))));
            // Lines closer than 6 Hz cannot be told apart in 1.4 s.
            if (std::abs (hz - hz * ratio (semis)) > 6.0) dry = std::max (dry, db (level (y, sec / 2, (int) (1.4 * sec), fs, hz) / 0.1));
        }
        between ("capo, single notes from low B to E5: largest pitch error, cents", worst, 0, 3);
        between ("capo: direct sound in the output, dB", dry, -400, -60);
        u.set ("interval", 0);
        Signal x = silence (2 * sec);
        for (int k = 0; k < 6; ++k) addPluck (x, fs, strings[k], 0.2, 1000 + 480 * k, 2 * sec - 4000, (uint32_t) k + 3);
        const int late = u.fx().latencySamples();
        between ("capo at 0: difference to the delayed input, dB", db (apart (u.fresh (x), x, 0, 2 * sec - late, late) / peak (x)), -400, -60);

        // Left and right stay what they were: a sound on one side only.
        u.set ("interval", 3).settle();
        const Pair p = u.run (chord (2 * sec, fs, { 220.0, 277.1826 }, 0.1), silence (2 * sec));
        between ("capo: the silent side of a one-sided input, dB", db (peak (p.r) / peak (p.l)), -400, -100);
        near ("capo: the other side, cents", error (p.l, sec / 2, sec, fs, 220.0 * ratio (3)), 0, 3);
    }

    // --- treadle ---------------------------------------------------------------------------------------
    {
        Unit u ("pitch.chord-treadle");
        u.set ("autoEq", 0).set ("position", 100);
        const Signal x = chord (3 * sec, fs, { 110.0, 164.8138, 220.0 }, 0.08);
        const Signal y = u.fresh (x);
        near ("chord treadle: latency at Fast, samples", u.fx().latencySamples(), 1024, 0);
        double worst = 0.0;
        for (double hz : { 220.0, 329.6276, 440.0 }) worst = std::max (worst, std::abs (error (y, sec / 2, 2 * sec, fs, hz)));
        between ("chord treadle, toe down: largest pitch error, cents", worst, 0, 3);
        u.set ("position", 0);
        between ("chord treadle, heel: difference to the delayed input, dB", db (apart (u.fresh (x), x, 0, 2 * sec, 1024) / peak (x)), -400, -60);

        // Plucked strings: partials that are not quite harmonic, attacks in their place.
        for (int semis : { -12, -5, 3, 12 })
        {
            u.set ("heel", semis).set ("position", 0);
            const Plucks p = plucks (u, semis, { 40, 47, 52, 59, 64, 71 });
            between (text ("chord treadle %+d, six plucked notes: least share on the partials, %%", semis), 100 * p.share, 97, 100);
            between (text ("chord treadle %+d, six plucked notes: earliest attack, ms", semis), p.earliest, -3, 0);
            between (text ("chord treadle %+d, six plucked notes: latest attack, ms", semis), p.latest, 0, 3);
        }
        u.set ("heel", 0);

        // A fast sweep stays smooth.
        u.set ("position", 0).settle();
        Take t (u, sine (2 * sec, fs, 440.0, 0.1));
        t.play (sec / 2);
        const int sweep = sec / 5;
        for (int i = 0; i < sweep; i += 64) { u.set ("position", 100.0 * i / sweep); t.play (64); }
        u.set ("position", 100); t.rest();
        double largest = 0.0, before = 440.0;
        for (int ms = 0; ms < 260; ++ms) { const double now = momentary (t.l, sec / 2 + 48 * ms, 960, fs, before); largest = std::max (largest, std::abs (cents (now, before))); before = now; }
        between ("chord treadle: largest step in a millisecond of a 200 ms sweep, cents", largest, 2, 25);
        near ("chord treadle: end of the sweep, cents off the octave", cents (before, 880.0), 0, 10);
    }
    return finish();
}
