// The single-note shifter through the blocks that use it alone: octaves, treadles,
// the dive. Expected pitches are plain arithmetic on the input frequency.
#include "PitchTestTools.h"
using namespace pitchtest;

int main()
{
    const double fs = 48000.0;
    const int sec = 48000;

    // Six notes from low B to the top of the neck, seven shifts, all with one block.
    {
        double worst = 0.0, worstLevel = 0.0;
        std::string where;
        for (double hz : { 30.8677, 41.2034, 82.4069, 220.0, 659.2551, 1318.5102 })
            for (int semis : { -24, -12, -7, 4, 7, 12, 24 })
            {
                Unit u ("pitch.heel-toe");
                u.pick ("instrument", hz < 80.0 ? "Bass" : "Guitar").set ("pitchMin", semis).set ("position", 0);
                const double want = hz * std::pow (2.0, semis / 12.0);
                const Signal y = u.fresh (tone ((int) (1.5 * sec), fs, hz, 0.1));
                const double e = std::abs (error (y, sec / 4, (int) (1.2 * sec), fs, want));
                if (e > worst) { worst = e; where = text ("%.1f Hz %+d", hz, semis); }
                worstLevel = std::max (worstLevel, std::abs (db (level (y, sec / 4, (int) (1.2 * sec), fs, want) / 0.1)));
            }
        between ("heel-toe: largest pitch error, 42 cases, cents (" + where + ")", worst, 0, 3);
        between ("heel-toe: largest level error of the fundamental, dB", worstLevel, 0, 0.5);
    }

    // The same at other sample rates.
    for (double rate : { 44100.0, 96000.0 })
    {
        double worst = 0.0;
        for (double hz : { 30.8677, 110.0, 1318.5102 }) for (int semis : { -12, 7, 24 })
        {
            Unit u ("pitch.heel-toe", rate);
            u.pick ("instrument", hz < 80.0 ? "Bass" : "Guitar").set ("pitchMin", semis);
            const double want = hz * std::pow (2.0, semis / 12.0);
            const Signal y = u.fresh (tone ((int) (1.3 * rate), rate, hz, 0.1));
            worst = std::max (worst, std::abs (error (y, (int) (0.25 * rate), (int) rate, rate, want)));
        }
        between (text ("heel-toe: largest pitch error at %.1f kHz, cents", rate / 1000), worst, 0, 3);
    }

    // Unison is the input, late by the reported latency.
    {
        Unit u ("pitch.heel-toe");
        Signal x = silence (2 * sec);
        for (int k = 0; k < 8; ++k) addPluck (x, fs, noteHz (40 + 5 * k), 0.4, k * sec / 5, sec / 5, (uint32_t) k + 1);
        const Signal y = u.fresh (x);
        const int late = u.fx().latencySamples();
        near ("heel-toe: latency, samples", late, 240, 0);
        between ("heel-toe at unison: difference to the delayed input, dB", db (apart (y, x, 0, 2 * sec - late, late) / peak (x)), -400, -60);
        u.set ("effect", 0).set ("direct", 100);
        near ("heel-toe: latency with the direct sound up", u.fx().latencySamples(), 0, 0);
        between ("heel-toe: direct sound against the input, dB", db (apart (u.fresh (x), x, 0, 2 * sec)), -400, -100);
        // A burst at 1 kHz arrives when promised.
        Signal burst = silence (sec);
        for (int i = 0; i < 2400; ++i) burst[(size_t) (12000 + i)] = (float) (0.3 * std::sin (2.0 * kPi * 1000.0 * i / fs));
        u.set ("effect", 100).set ("direct", 0);
        near ("heel-toe: arrival of a 1 kHz burst, samples", onset (u.fresh (burst), 0.05) - onset (burst, 0.05), 240, 48);
    }

    // Plucked strings, with partials that are not quite harmonic and die one by one.
    for (int semis : { -12, -5, 3, 12 })
    {
        Unit u ("pitch.heel-toe");
        u.set ("pitchMin", semis);
        const Plucks p = plucks (u, semis, { 40, 47, 52, 59, 64, 71 });
        between (text ("heel-toe %+d, six plucked notes: least share on the note's partials, %%", semis), 100 * p.share, 97, 100);
        between (text ("heel-toe %+d, six plucked notes: earliest attack, ms", semis), p.earliest, -5, 0);
        between (text ("heel-toe %+d, six plucked notes: latest attack, ms", semis), p.latest, 0, 6);
    }

    // Ends and middle of the free pedal.
    {
        Unit u ("pitch.heel-toe");
        u.set ("pitchMin", -12).set ("pitchMax", 12);
        const Signal x = tone ((int) (1.3 * sec), fs, 220.0, 0.1);
        const auto at = [&] (double pedal, double want) { u.set ("position", pedal); return error (u.fresh (x), sec / 4, sec, fs, want); };
        near ("heel-toe -12 to +12, pedal 0, cents off 110 Hz", at (0, 110.0), 0, 3);
        near ("heel-toe -12 to +12, pedal 50, cents off 220 Hz", at (50, 220.0), 0, 10);
        near ("heel-toe -12 to +12, pedal 100, cents off 440 Hz", at (100, 440.0), 0, 3);
        Unit b ("pitch.heel-toe");
        b.pick ("instrument", "Bass").set ("position", 100);
        near ("heel-toe, low B up an octave, cents off 61.74 Hz", error (b.fresh (tone ((int) (1.6 * sec), fs, 30.8677, 0.1)), sec / 3, sec, fs, 61.7354), 0, 3);
    }

    // How soon after the pick the octave of a low note stands: about two periods.
    {
        const auto settled = [&] (const char* instrument, double hz)
        {
            Unit u ("pitch.heel-toe");
            u.pick ("instrument", instrument).set ("pitchMin", -12);
            Signal x = silence (2 * sec);
            addTone (x, fs, hz, 0.1, sec / 2);
            const Signal y = u.fresh (x);
            // Compare with the settled wave: the output repeats with twice the period.
            const double period = 2.0 * fs / hz;
            const int p = (int) std::lround (period);
            const double full = rms (y, 3 * sec / 2, 2 * p);
            int last = sec / 2;
            for (int i = sec / 2; i + p + 48 < 3 * sec / 2; i += 48)
            {
                double d = 0.0;
                for (int k = 0; k < 480; ++k) d += std::pow ((double) y[(size_t) (i + k)] - y[(size_t) (i + k + p)], 2.0);
                if (std::sqrt (d / 480) > 0.3 * full) last = i + 480;
            }
            return 1000.0 * (last - sec / 2) / fs;
        };
        const double b0 = settled ("Bass", 30.8677), e2 = settled ("Guitar", 82.4069);
        between ("low B 30.87 Hz: from the pick to a settled octave, ms", b0, 0, 70);
        between ("low E 82.41 Hz: from the pick to a settled octave, ms", e2, 0, 30);
    }

    // --- treadle with its list ------------------------------------------------------------------
    {
        Unit u ("pitch.treadle");
        const Signal x = tone ((int) (1.3 * sec), fs, 220.0, 0.1);
        const auto play = [&] (const char* mode, double pedal) { u.pick ("mode", mode).set ("position", pedal); return u.fresh (x); };
        struct Case { const char* mode; double heel, toe; bool dry; };
        // The manual's list, written down here a second time.
        const Case cases[] {
            { "Bend +2 oct", 0, 24, false }, { "Bend +1 oct", 0, 12, false }, { "Bend +5th", 0, 7, false }, { "Bend +4th", 0, 5, false }, { "Bend -2nd", 0, -2, false },
            { "Bend -4th", 0, -5, false }, { "Bend -5th", 0, -7, false }, { "Bend -1 oct", 0, -12, false }, { "Bend -2 oct", 0, -24, false }, { "Dive -3 oct", 0, -36, false },
            { "Harmony -1 oct to +1 oct", -12, 12, true }, { "Harmony -5th to -4th", -7, -5, true }, { "Harmony -4th to -3rd", -5, -3, true }, { "Harmony +5th to +7th", 7, 10, true },
            { "Harmony +5th to +6th", 7, 9, true }, { "Harmony +4th to +5th", 5, 7, true }, { "Harmony +3rd to +4th", 4, 5, true }, { "Harmony +min 3rd to +3rd", 3, 4, true }, { "Harmony +2nd to +3rd", 2, 4, true } };
        double worst = 0.0, leak = -400.0, dryLevel = 0.0;
        for (const Case& c : cases)
            for (int end = 0; end < 2; ++end)
            {
                const double semis = end ? c.toe : c.heel, want = 220.0 * std::pow (2.0, semis / 12.0);
                const Signal y = play (c.mode, end ? 100 : 0);
                worst = std::max (worst, std::abs (error (y, sec / 4, sec, fs, want)));
                const double place = 220.0 / want, off = std::abs (place - std::round (place));     // 0: 220 Hz is a partial of the shifted note
                if (c.dry && off > 0.05) dryLevel = std::max (dryLevel, std::abs (db (level (y, sec / 4, sec, fs, 220.0) / 0.1) + 3.01));
                else if (! c.dry && off > 0.05)
                    leak = std::max (leak, db (level (y, sec / 4, sec, fs, 220.0) / 0.1));
            }
        between ("treadle: largest pitch error over 19 settings, both ends, cents", worst, 0, 3);
        between ("treadle: dry sound in the bends, dB", leak, -400, -60);
        between ("treadle: dry note of the harmonies against -3 dB, dB", dryLevel, 0, 0.3);
        near ("treadle +1 oct, pedal 50, cents above 220 Hz", cents (pitch (play ("Bend +1 oct", 50), sec / 4, sec, fs, 311.0), 220.0), 600, 10);
        for (const char* mode : { "Detune shallow", "Detune deep" })
        {
            const Signal dry = play (mode, 0);
            between (std::string ("treadle ") + mode + ", pedal 0: difference to the dry sound, dB", db (apart (dry, x, 0, sec, 240) / peak (x)), -400, -80);
        }
        // Dry and shifted line of the detune beat with each other: 20 cents at 880 Hz are 10.2 Hz.
        u.pick ("mode", "Detune deep").set ("position", 100);
        const Signal y = u.fresh (sine (2 * sec, fs, 880.0, 0.1));
        near ("treadle Detune deep: second line, cents above the note", cents (pitch (y, sec / 2, sec, fs, 880.0 * std::pow (2.0, 20.0 / 1200.0)), 880.0), 20, 3);

        // Heel to toe in 200 ms: no steps.
        u.pick ("mode", "Bend +2 oct").set ("position", 0).settle();
        Take t (u, sine (2 * sec, fs, 220.0, 0.1));
        t.play (sec / 2);
        const int sweep = sec / 5;
        for (int i = 0; i < sweep; i += 64) { u.set ("position", 100.0 * i / sweep); t.play (64); }
        u.set ("position", 100); t.rest();
        double largest = 0.0, before = 220.0;
        for (int ms = 0; ms < 215; ++ms)
        {
            const double now = momentary (t.l, sec / 2 + 48 * ms, 1200, fs, before);
            if (ms > 0) largest = std::max (largest, std::abs (cents (now, before)));
            before = now;
        }
        between ("treadle: largest step between two milliseconds of a 200 ms sweep, cents", largest, 5, 25);
        near ("treadle: end of the sweep, cents off two octaves", cents (before, 880.0), 0, 10);
    }

    // --- clean octaves -----------------------------------------------------------------------------
    {
        Unit u ("pitch.mono-octave");
        u.set ("oct1", 100).set ("oct2", 100).set ("direct", 0);
        const Signal y = u.fresh (tone ((int) (2.4 * sec), fs, 82.4069, 0.1));
        near ("mono octave: cents off 41.20 Hz", error (y, sec / 4, 2 * sec, fs, 41.2034), 0, 3);
        near ("mono octave: cents off 20.60 Hz", error (y, sec / 4, 2 * sec, fs, 20.6017), 0, 3);
        near ("mono octave: latency, samples", u.fx().latencySamples(), 0, 0);
        u.set ("oct1", 0).set ("oct2", 0);
        between ("mono octave: everything down, dBFS", db (peak (u.fresh (tone (sec, fs, 82.4069, 0.1)))), -400, -100);
        Unit b ("pitch.mono-octave");
        b.pick ("instrument", "Bass").set ("oct1", 100).set ("direct", 0);
        near ("mono octave, low B: cents off 15.43 Hz", error (b.fresh (tone ((int) (2.4 * sec), fs, 30.8677, 0.1)), sec / 4, 2 * sec, fs, 15.43385), 0, 3);
    }

    // --- the dive ------------------------------------------------------------------------------------
    {
        const char* names[7] { "-3 oct", "-2 oct", "-1 oct", "+1 oct", "+2 oct", "+3 oct", "+4 oct" };
        const double ratios[7] { 0.125, 0.25, 0.5, 2, 4, 8, 16 };
        double worst = 0.0;
        for (int k = 0; k < 7; ++k)
        {
            Unit u ("pitch.plunge");
            u.pick ("pitch", names[k]).set ("rise", 50).set ("trigger", 1);
            Take t (u, tone (3 * sec, fs, 110.0, 0.1));
            t.rest();
            worst = std::max (worst, std::abs (error (t.l, sec / 2, 2 * sec, fs, 110.0 * ratios[k])));
        }
        between ("plunge: largest pitch error over the seven targets, cents", worst, 0, 3);

        // Four octaves up: whatever does not belong to 1760 Hz has folded.
        Unit u ("pitch.plunge");
        u.pick ("pitch", "+4 oct").set ("trigger", 1);
        Signal y = u.fresh (tone (2 * sec, fs, 110.0, 0.1));
        const double main = level (y, sec / 2, sec, fs, 1760.0);
        for (int k = 1; k * 1760.0 < 24000.0; ++k) remove (y, line (y, sec / 2, sec, fs, k * 1760.0), fs, k * 1760.0);
        between ("plunge +4 oct: strongest line that is no partial, dB against 1760 Hz", db (strongest (y, sec / 2, sec / 8, fs, 100.0, 23500.0) / main), -400, -60);

        // Rise time and the way back.
        Unit v ("pitch.plunge");
        v.pick ("pitch", "-1 oct").set ("rise", 1000).set ("fall", 1000).set ("trigger", 0).settle();
        Take t (v, sine (5 * sec, fs, 440.0, 0.1));
        t.play (sec); v.set ("trigger", 1); t.play (2 * sec); v.set ("trigger", 0); t.rest();
        near ("plunge: half way down after 500 ms, cents", cents (momentary (t.l, sec + sec / 2, 1600, fs, 311.0), 440.0), -600, 25);
        near ("plunge: all the way after 1000 ms, cents", cents (momentary (t.l, 2 * sec + 1200, 2400, fs, 220.0), 440.0), -1200, 25);
        near ("plunge: back at the note, cents", cents (momentary (t.l, 4 * sec + 4000, 2400, fs, 440.0), 440.0), 0, 3);
        // Let go half way: no jump.
        v.settle();
        Take h (v, sine (2 * sec, fs, 440.0, 0.1));
        h.play (sec / 2); v.set ("trigger", 1); h.play (sec / 4); v.set ("trigger", 0); h.rest();
        double largest = 0.0, before = momentary (h.l, sec / 2 + 48 * 200, 1600, fs, 400.0);
        for (int ms = 201; ms < 300; ++ms) { const double now = momentary (h.l, sec / 2 + 48 * ms, 1600, fs, before); largest = std::max (largest, std::abs (cents (now, before))); before = now; }
        between ("plunge: largest step in a millisecond around an early release, cents", largest, 0, 25);
    }
    return finish();
}
