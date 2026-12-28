// Tracked synthesizers: pitch of every voice, purity of the waves, notes in a run,
// intervals, glide, vibrato, envelopes. Partial levels come from Fourier series.
#include "PitchTestTools.h"
using namespace pitchtest;

namespace
{
const double fs = 48000.0;
const int sec = 48000;

double ratio (double semitones) { return std::pow (2.0, semitones / 12.0); }
// Partial k against the first, dB, for a steady note.
double partial (const Signal& y, double hz, int k, int from = 2 * sec / 5, int n = sec) { return db (level (y, from, n, fs, k * hz) / level (y, from, n, fs, hz)); }
} // namespace

int main()
{
    // --- every voice at the note played -------------------------------------------------------------
    // Block, settings, notes and the frequencies that have to be there.
    {
        const auto check = [] (const std::string& name, Unit& u, std::initializer_list<double> notes, std::initializer_list<double> factors, double seconds = 1.6)
        {
            double worst = 0.0;
            for (double hz : notes)
            {
                const Signal y = u.fresh (tone ((int) (seconds * sec), fs, hz, 0.1));
                for (double f : factors) worst = std::max (worst, std::abs (error (y, sec / 2, (int) ((seconds - 0.6) * sec), fs, hz * f)));
            }
            between (name + ": largest pitch error, cents", worst, 0, 3);
        };
        const std::initializer_list<double> neck { 82.4069, 146.8324, 329.6276, 659.2551, 1318.5102 }, low { 30.8677, 41.2034, 98.0 };
        { Unit u ("pitch.eight-wave"); check ("eight wave, saw, E2 to E6", u, neck, { 1.0 }); u.pick ("instrument", "Bass"); check ("eight wave, saw, low B to G2", u, low, { 1.0 });
          u.pick ("instrument", "Guitar").pick ("wave", "6 Fifth saws"); check ("eight wave, fifth saws, A2", u, { 110.0 }, { 1.0, 1.4983071 }); u.pick ("wave", "2 Saw").set ("pitch", -12); check ("eight wave, Pitch -12", u, { 220.0 }, { 0.5 }); }
        { Unit u ("pitch.interval-lead"); u.pick ("interval1", "Unison").pick ("interval2", "+5th"); check ("interval lead, unison and fifth on A3", u, { 220.0 }, { 1.0, 1.4983071 });
          // The two lists of the original, written down once more.
          const char* one[9] { "-1 oct", "-maj 6th", "-min 6th", "-4th", "Unison", "+min 3rd", "+maj 3rd", "+5th", "+1 oct" }; const int oneSemi[9] { -12, -9, -8, -5, 0, 3, 4, 7, 12 };
          const char* two[9] { "-1 oct", "-5th", "-4th", "-2nd", "Unison", "+4th", "+5th", "+7th", "+1 oct" }; const int twoSemi[9] { -12, -7, -5, -2, 0, 5, 7, 10, 12 };
          double worst = 0.0; const Signal x = tone ((int) (1.6 * sec), fs, 220.0, 0.1);
          for (int k = 0; k < 9; ++k)
          {
              u.pick ("interval1", one[k]).pick ("interval2", two[(k + 4) % 9]);
              const Signal y = u.fresh (x);
              worst = std::max ({ worst, std::abs (error (y, sec / 2, sec, fs, 220.0 * ratio (oneSemi[k]))), std::abs (error (y, sec / 2, sec, fs, 220.0 * ratio (twoSemi[(k + 4) % 9]))) });
          }
          between ("interval lead: all intervals, largest error, cents", worst, 0, 3); }
        { Unit u ("pitch.twin-low"); check ("twin low, E3: 82.4 and 41.2 Hz", u, { 164.8138 }, { 0.5, 0.25 }, 2.2); }
        { Unit u ("pitch.floor-shapes"); u.set ("mix", 100).pick ("instrument", "Bass"); check ("floor shapes, -1 on E1", u, { 41.2034 }, { 0.5 }, 2.6); u.pick ("wave", "-2 Saw"); check ("floor shapes, -2 on E1", u, { 41.2034 }, { 0.25 }, 3.6); }
        { Unit u ("pitch.stop-sweep"); u.set ("pitch", -12); check ("stop sweep, Pitch -12 on E2", u, { 82.4069 }, { 0.5 }); u.set ("pitch", 0); check ("stop sweep, E2 to E6", u, neck, { 1.0 }); }
        // While the sharp filter moves it turns the phase of every partial, so measure with
        // a sweep that is over at once.
        { Unit u ("pitch.peak-sweep"); u.set ("decay", 10); check ("peak sweep, E2 to E6", u, neck, { 1.0 }); }
        { Unit u ("pitch.funk-ladder"); check ("funk ladder, saw and sub", u, { 82.4069, 220.0, 659.2551 }, { 1.0, 0.5 }); }
        { Unit u ("pitch.shaped-lead"); for (const char* w : { "Saw", "Square" }) { u.pick ("wave", w).pick ("instrument", "Guitar"); check (std::string ("shaped lead, ") + w + ", E2 to E5", u, { 82.4069, 146.8324, 329.6276, 659.2551 }, { 1.0 }); u.pick ("instrument", "Bass"); check (std::string ("shaped lead, ") + w + ", low B", u, { 30.8677 }, { 1.0 }, 2.0); } }
        { Unit u ("pitch.basalt"); u.set ("cutoff", 8); check ("basalt, defaults on low B: 30.87 and 61.31 Hz", u, { 30.8677 }, { 1.0, 2.0 * ratio (-0.12) }, 2.6);
          u.pick ("instrument", "Guitar"); check ("basalt, Guitar, E2 to E5", u, { 82.4069, 659.2551 }, { 1.0 }); }
        { Unit u ("pitch.trio"); u.set ("level2", 0); for (int o : { -3, -1, 0, 2 }) { u.set ("octave1", o); check ("trio, oscillator 1, Octave " + std::to_string (o), u, { 220.0 }, { std::pow (2.0, o) }, 2.2); } }
        { Unit u ("pitch.pulse-strings"); u.set ("speed", 1.0).set ("attack", 50).set ("chorus", 0);
          // The two oscillators stand 3 cents to either side; their fifth partial tells them apart.
          Signal y = u.fresh (tone (7 * sec, fs, 440.0, 0.1));
          const double a = cents (pitch (y, sec, 5 * sec, fs, 5 * 440.0 * ratio (-0.03)), 5 * 440.0), b = cents (pitch (y, sec, 5 * sec, fs, 5 * 440.0 * ratio (0.03)), 5 * 440.0);
          near ("pulse strings: middle of the two oscillators, cents off the note", 0.5 * (a + b), 0, 3); near ("pulse strings: distance of the two, cents", b - a, 6, 1); }
        { Unit u ("pitch.ensemble-haze"); u.set ("decay", 10); u.pick ("wave", "Dry section"); check ("ensemble haze, Dry section: note and octave", u, { 220.0 }, { 1.0, 2.0 }, 2.6);
          u.pick ("wave", "Viola"); check ("ensemble haze, Viola through the ensemble", u, { 220.0 }, { 1.0 }, 5.6);
          u.pick ("wave", "Violin"); const Signal y = u.fresh (tone (2 * sec, fs, 220.0, 0.1)); between ("ensemble haze, Violin: the note below its octave, dB", db (level (y, sec / 2, sec, fs, 220.0) / level (y, sec / 2, sec, fs, 440.0)), -300, -50); }
        { Unit u ("pitch.gravel-pulse"); u.set ("speed", 1.0).set ("q", 0.7); double worst = 0.0; for (double hz : { 110.0, 440.0 }) worst = std::max (worst, std::abs (error (u.fresh (tone (6 * sec, fs, hz, 0.1)), sec, 4 * sec, fs, 0.5 * hz)));
          between ("gravel pulse, Pitch -12, averaged over four turns: cents", worst, 0, 5); }
        { Unit u ("pitch.fever-saw"); const double want[8] { 1, 1, 1, 1, 0.5, 0.5, 2, 1 }; double worst = 0.0;
          for (int k = 0; k < 8; ++k) { u.set ("wave", k).set ("depth", 20); worst = std::max (worst, std::abs (error (u.fresh (tone (3 * sec, fs, 220.0, 0.1)), sec / 2, 2 * sec, fs, 220.0 * want[k]))); }
          between ("fever saw, eight settings, averaged over the vibrato: cents", worst, 0, 3); }
    }

    // --- waves ----------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.eight-wave");
        u.set ("frequency", 10000).set ("q", 0.7071).pick ("wave", "2 Saw");
        const Signal saw = u.fresh (sine (2 * sec, fs, 110.0, 0.1));
        double worst = 0.0;
        for (int k = 2; k <= 90; ++k)                                 // up to 9.9 kHz
        {
            // What a second-order low-pass at 10 kHz takes from it, bilinear as any digital one.
            mr::dsp::Biquad lp; lp.lowpass (fs, 10000, 0.7071);
            worst = std::max (worst, std::abs (partial (saw, 110.0, k) + db (k) - db (lp.magnitude (fs, k * 110.0) / lp.magnitude (fs, 110.0))));
        }
        between ("eight wave, saw: partials up to 9.9 kHz against 1/k, largest error, dB", worst, 0, 0.25);
        // Around and above 1 kHz: whatever is no partial has folded.
        for (const char* w : { "2 Saw", "3 Square", "5 Pulse 10" })
        {
            u.pick ("wave", w);
            Signal y = u.fresh (sine (3 * sec, fs, 1000.3, 0.1));
            const double hz = pitch (y, sec, sec, fs, 1000.3), main = level (y, sec, sec, fs, hz);
            for (int k = 1; k * hz < 23900; ++k) remove (y, line (y, sec, sec, fs, k * hz), fs, k * hz);
            between (std::string ("eight wave, ") + w + " at 1 kHz: strongest folded line, dB", db (strongest (y, sec + 4800, sec / 4, fs, 60, 20000) / main), -300, -80);
        }
        u.pick ("wave", "4 Pulse 25"); { const Signal y = u.fresh (sine (2 * sec, fs, 110, 0.1)); between ("eight wave, Pulse 25: partial 4, dB", partial (y, 110, 4), -300, -30); between ("eight wave, Pulse 25: partial 8, dB", partial (y, 110, 8), -300, -30); }
        u.pick ("wave", "5 Pulse 10"); between ("eight wave, Pulse 10: partial 10, dB", partial (u.fresh (sine (2 * sec, fs, 110, 0.1)), 110, 10), -300, -30);

        Unit t ("pitch.trio");
        t.set ("level2", 0).set ("wave1", 10).set ("duty1", 25).pick ("filter", "1 Open");
        { const Signal y = t.fresh (sine (2 * sec, fs, 110, 0.1)); double most = -300; for (int k : { 4, 8, 12 }) most = std::max (most, partial (y, 110, k)); between ("trio, square with Duty 25: partials 4, 8, 12, dB", most, -300, -30);
          // 25 % pulse: sin (pi k / 4) / k.
          near ("trio, square with Duty 25: partial 2 against the first, dB", partial (y, 110, 2), db (std::sin (kPi / 2) / 2 / std::sin (kPi / 4)), 0.3); }
        t.set ("wave1", 0);
        { Signal y = t.fresh (sine (3 * sec, fs, 220, 0.1)); const double main = level (y, sec, sec, fs, 220); remove (y, line (y, sec, sec, fs, 220), fs, 220); between ("trio, sine, FM 0: strongest other line, dB", db (strongest (y, sec + 4800, sec / 4, fs, 30, 5000) / main), -300, -70); }
        t.set ("fm", 1.25).set ("octave3", 0).set ("freq3", 0).set ("wave3", 0);
        {
          // Index 1 with both oscillators at 220 Hz. Where the lines come from both sides of
          // zero they meet with phases the design leaves open, so ask only for what does not
          // depend on them: new lines, and the level of the whole.
          const Signal y = t.fresh (sine (3 * sec, fs, 220, 0.1));
          between ("trio, FM at index 1: second partial, dB", partial (y, 220, 2), -20, 6);
          near ("trio, FM keeps the level of the voice, dB", db (rms (y, sec, sec) / rms (t.set ("fm", 0).fresh (sine (3 * sec, fs, 220, 0.1)), sec, sec)), 0, 1.5);
        }
        t.set ("pan1", -100).settle();
        { const Pair p = t.run (sine (2 * sec, fs, 220, 0.1)); between ("trio, Pan -100: right side, dB", db (rms (p.r, sec, sec / 2) / rms (p.l, sec, sec / 2)), -400, -60); }

        Unit s ("pitch.shaped-lead");
        s.pick ("wave", "Square").set ("cutoff", 8000).set ("depth", 0).set ("resonance", 0);
        { const Signal y = s.fresh (tone (2 * sec, fs, 110, 0.1)); double most = -300; for (int k : { 2, 4, 6, 8 }) most = std::max (most, partial (y, 110, k)); between ("shaped lead, square: even partials, dB", most, -300, -30); }
        s.pick ("wave", "Saw").set ("cutoff", 1500).set ("depth", 60).set ("sens", 0);
        { const Signal loud = s.fresh (tone (2 * sec, fs, 110, 0.2)), soft = s.fresh (tone (2 * sec, fs, 110, 0.02)); double worst2 = 0; for (int k = 2; k < 12; ++k) worst2 = std::max (worst2, std::abs (partial (loud, 110, k) - partial (soft, 110, k))); between ("shaped lead, Sens 0: partials of a note 20 dB softer, largest difference, dB", worst2, 0, 1); }

        Unit f ("pitch.floor-shapes");
        f.set ("mix", 100).pick ("wave", "-1 Sine");
        { const Signal y = f.fresh (tone (3 * sec, fs, 110, 0.1)); double most = -300; for (int k = 2; k < 12; ++k) most = std::max (most, partial (y, 55, k, sec, sec)); between ("floor shapes, sine: partials, dB", most, -300, -50); }

        Unit w ("pitch.twin-low");
        w.set ("oct2", 0).set ("cutoff", 6000).set ("decay", 3000);
        { const Signal y = w.fresh (tone (2 * sec, fs, 164.8138, 0.1)); double worst3 = 0, even = -300; for (int k = 3; k <= 9; k += 2) worst3 = std::max (worst3, std::abs (partial (y, 82.4069, k, sec / 4, sec / 2) + db (k))); for (int k = 2; k <= 8; k += 2) even = std::max (even, partial (y, 82.4069, k, sec / 4, sec / 2));
          between ("twin low, square alone: odd partials against 1/k, dB", worst3, 0, 1); between ("twin low, square alone: even partials, dB", even, -300, -30); between ("twin low, -2 Octaves at 0: 41.2 Hz, dB", db (level (y, sec / 2, sec, fs, 41.2034) / level (y, sec / 2, sec, fs, 82.4069)), -300, -60); }

        Unit l ("pitch.interval-lead");
        l.pick ("interval1", "Unison").pick ("interval2", "+5th").set ("wave", 0);
        const Signal off = l.fresh (tone (3 * sec, fs, 220, 0.1)), on = l.set ("wave", 100).fresh (tone (3 * sec, fs, 220, 0.1));
        near ("interval lead, Saw Level 0 against 100: level of the square, dB", db (level (on, sec, sec, fs, 220) / level (off, sec, sec, fs, 220)), 0, 0.2);
        between ("interval lead, square alone: second partial, dB", partial (off, 220, 2, sec), -300, -30);
    }

    // --- a run over the neck: no wrong note --------------------------------------------------------------------
    for (const char* id : { "pitch.eight-wave", "pitch.stop-sweep" })
    {
        Unit u (id);
        u.set (std::string (id) == "pitch.eight-wave" ? "q" : "speed", 1);
        if (std::string (id) == "pitch.stop-sweep") u.set ("frequency", 10000);
        int wrong = 0, silent = 0, notes = 0;
        double latest = 0.0;
        const int length = (int) (0.12 * fs);
        Signal x = silence (38 * length + sec / 4);
        for (int n = 40; n <= 76; ++n) addPluck (x, fs, noteHz (n), 0.3, (n - 40) * length, length, (uint32_t) n);
        const Signal y = u.fresh (x);
        for (int n = 40; n <= 76; ++n, ++notes)
        {
            const int start = (n - 40) * length;
            const double hz = noteHz (n);
            // The voice has to be on the note by three periods and 12 ms and to stay there.
            const int ready = start + (int) (3.0 * fs / hz + 0.012 * fs), span = start + length - ready - 240;
            if (rms (y, ready, span) < 0.003) { ++silent; continue; }
            // Energy at the note's partials against the whole.
            Signal part (y.begin() + ready, y.begin() + ready + span);
            const double whole = rms (part, 0, span), got = pitch (part, 0, span, fs, hz);
            if (std::abs (cents (got, hz)) > 30.0) { ++wrong; std::printf ("      note %d: %.0f cents off\n", n, cents (got, hz)); }
            double sum = 0.0;
            for (int k = 1; k * hz < 6000; ++k) sum += 0.5 * std::pow (level (part, 0, span, fs, k * got), 2.0);
            if (sum < 0.6 * whole * whole) { ++wrong; std::printf ("      note %d: only %.0f %% of the energy on the note\n", n, 100 * sum / (whole * whole)); }
            // When does it speak?
            const int first = onset (y, 0.25 * peak (y, ready, span), start + 240);
            latest = std::max (latest, 1000.0 * (first - start) / fs - 2000.0 / hz);
        }
        near (std::string (id) + ", chromatic run E2 to E5, 120 ms a note, 37 notes: wrong", wrong, 0, 0);
        near (std::string (id) + ", chromatic run: silent", silent, 0, 0);
        between (std::string (id) + ", chromatic run: latest start after two periods, ms", latest, -30, 15);
    }

    // --- lead ------------------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.solo-synth");
        u.set ("vibrato", 0).set ("glide", 200).pick ("wave", "Single saw");
        Signal x = silence (3 * sec);
        double p = 0.0;
        for (int i = 0; i < 3 * sec; ++i) { p += (i < sec ? 220.0 : 329.6276) / fs; x[(size_t) i] = (float) (0.1 * std::sin (2 * kPi * p)); }
        const Signal y = u.fresh (x);
        // The step is noticed after about two periods; the way is measured from where it starts.
        int start = sec; while (start < 2 * sec && std::abs (cents (momentary (y, start, 1400, fs, 225), 220)) < 25) start += 48;
        const double after = cents (momentary (y, start + (int) (0.2 * fs), 1400, fs, 320), 220);
        near ("solo flight, Glide 200 ms, A3 to E4: share of the way after 200 ms", after / 700.0, 0.9, 0.135);
        near ("solo flight: end of the glide, cents off E4", error (y, 2 * sec, sec / 2, fs, 329.6276), 0, 3);

        u.set ("vibrato", 35).set ("vibratoDelay", 400).set ("vibratoRate", 5.5).set ("glide", 0);
        const Signal v = u.fresh (sine (3 * sec, fs, 440, 0.1));
        double early = 0, hi = -99, lo = 99; int turns = 0; double last = 0;
        for (int i = (int) (0.06 * fs); i < (int) (0.38 * fs); i += 240) early = std::max (early, std::abs (cents (momentary (v, i, 1200, fs, 440), 440)));
        for (int i = sec; i < 3 * sec - 2400; i += 120) { const double c = cents (momentary (v, i, 1200, fs, 440), 440); hi = std::max (hi, c); lo = std::min (lo, c); if (last < 0 && c >= 0) ++turns; last = c; }
        between ("solo flight, Vibrato Delay 400 ms: movement before, cents", early, 0, 2);
        near ("solo flight, Vibrato 35 %: depth either way, cents", 0.5 * (hi - lo), 17.5, 2);
        near ("solo flight, Vibrato Rate 5.5 Hz: turns in 1.95 s", turns, 10.7, 1);
        u.set ("vibrato", 0).pick ("wave", "Two saws");
        const Signal t = u.fresh (sine (12 * sec, fs, 220, 0.1));
        // Partials of the two saws: their distance is the beat.
        near ("solo flight, Two saws on 220 Hz: beat, Hz", (pitch (t, sec, 10 * sec, fs, 5 * 220 * ratio (0.035)) - pitch (t, sec, 10 * sec, fs, 5 * 220 * ratio (-0.035))) / 5, 220 * (std::pow (2.0, 7.0 / 1200) - 1), 0.0445);
    }
    // --- fast vibrato --------------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.fever-saw");
        const double rates[4] { 5.5, 7, 9, 12 };
        u.set ("depth", 50).set ("filter", 500);
        for (int k = 0; k < 4; ++k)
        {
            u.set ("wave", k);
            const Signal y = u.fresh (sine (5 * sec, fs, 880, 0.1));
            // Zero crossings of the pitch curve, first to last.
            std::vector<double> at; double last = 0;
            for (int i = sec; i < 4 * sec; i += 48) { const double c = cents (momentary (y, i, 720, fs, 880), 880); if (last < 0 && c >= 0) at.push_back (i - 48.0 * c / (c - last)); last = c; }
            near (text ("fever saw, setting %d: vibrato, Hz", k + 1), at.size() > 1 ? (double) (at.size() - 1) * fs / (at.back() - at.front()) : 0, rates[k], 0.02 * rates[k]);
        }
        // Filter 1000 Hz: 3 dB down there. The voice with the filter open is the reference.
        u.set ("wave", 0).set ("depth", 0);
        const Signal open = u.set ("filter", 12000).fresh (sine (2 * sec, fs, 200, 0.1)), shut = u.set ("filter", 1000).fresh (sine (2 * sec, fs, 200, 0.1));
        near ("fever saw, Filter 1000 Hz: loss at 1000 Hz, dB", db (level (shut, sec, sec / 2, fs, 1000) / level (open, sec, sec / 2, fs, 1000)), -3.01, 0.25);
    }
    // --- pads -------------------------------------------------------------------------------------------------------------
    {
        const auto rise = [] (Unit& u, double hz, int w) // ms from the start of the voice to 63 %, looked at through w samples
        {
            Signal x = silence (4 * sec); addTone (x, fs, hz, 0.1, sec / 4);
            const Signal y = u.fresh (x);
            const double full = rms (y, 3 * sec, 2 * w);
            const int begin = onset (y, 0.002);
            int at = -1;
            for (int i = sec / 4; i < 3 * sec && at < 0; i += 24) if (rms (y, i - w / 2, w) > 0.632 * full) at = i;
            return 1000.0 * (at - begin) / fs;
        };
        Unit u ("pitch.pulse-strings");
        // Width and beats change the power all the time. The same note with the shortest
        // attack has the same width and the same beats; the ratio is the climb alone.
        u.set ("speed", 0.69).set ("chorus", 0);
        Signal start = silence (3 * sec); addTone (start, fs, 440, 0.1, sec / 4);
        const Signal slow = u.set ("attack", 400).fresh (start), quick = u.set ("attack", 5).fresh (start);
        int at = -1;
        const int begin = onset (quick, 0.005);
        for (int i = begin + 480; i < 2 * sec && at < 0; i += 24) if (rms (slow, i - 218, 436) > 0.632 * rms (quick, i - 218, 436)) at = i;
        near ("pulse strings, Attack 400 ms: 63 % reached after, ms", 1000.0 * (at - begin) / fs, 400, 40);
        // The second partial of a pulse is sin (2 pi width) / 2, zero at 50 %. A width that
        // swings around 50 % makes two lines of it, one turn of the swing to either side.
        u.set ("speed", 0.69).set ("attack", 5).set ("frequency", 10000);
        const Signal y = u.fresh (sine (15 * sec, fs, 880, 0.1));
        const double second = 2 * 880 * ratio (-0.03), under = pitch (y, sec, 13 * sec, fs, second - 0.69), over = pitch (y, sec, 13 * sec, fs, second + 0.69);
        near ("pulse strings, Speed 0.69 Hz: rate of the width of oscillator 1, Hz", 0.5 * (over - under), 0.69, 0.014);

        Unit h ("pitch.ensemble-haze");
        h.pick ("wave", "Dry section");
        for (double ms : { 10.0, 300.0 }) { h.set ("decay", ms); near (text ("ensemble haze, Attack %.0f ms: 63 %% reached after, ms", ms), rise (h, 660, 291), ms, 0.1 * ms + 1.5); }
        const auto bright = [&] (double level_) { Signal x = silence (2 * sec); addPluck (x, fs, 220, level_, sec / 4, 3 * sec / 2, 3); const Signal s = h.fresh (x); return 10 * std::log10 (powerAbove (s, sec / 2, sec / 2, fs, 2000) / std::pow (level (s, sec / 2, sec / 2, fs, 220), 2.0)); };
        h.set ("decay", 10);
        between ("ensemble haze: treble of a pick at -10 against -30 dBFS, dB", bright (fromDb (-10)) - bright (fromDb (-30)), 6, 40);
    }
    // --- frequency modulation -------------------------------------------------------------------------------------------------
    {
        // Carrier and modulator at the same pitch: every sideband falls on a partial. What
        // lies between them is folded or comes from tables that change during the swing.
        Unit u ("pitch.trio");
        u.set ("level2", 0).set ("filter", 0).set ("highCut", 20000).set ("octave3", 0).set ("freq3", 0);
        double stray = -400.0, bare = -400.0;
        for (double hz : { 220.0, 1000.37 })
            for (double wave : { 0.0, 7.0 })
            {
                u.set ("wave1", wave).set ("fm", 0); bare = std::max (bare, foreign (u.fresh (sine (70000 + sec, fs, hz, 0.1)), sec, fs, hz));
                for (double amount : { 3.0, 10.0 }) { u.set ("fm", amount); stray = std::max (stray, foreign (u.fresh (sine (70000 + sec, fs, hz, 0.1)), sec, fs, hz)); }
            }
        between ("trio without FM: strongest line that is no partial, dB", bare, -400, -80);
        between ("trio, FM 3 and 10: strongest line that is no partial, dB", stray, -400, -80);
    }

    // --- arpeggio ------------------------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.basalt");
        u.set ("osc2Level", 0).set ("cutoff", 9).pick ("instrument", "Guitar").set ("arp", 1).set ("tempo", 120).set ("decay", 8);
        const Signal y = u.fresh (tone (3 * sec, fs, 110, 0.1));
        // The first step begins with the voice; find it, then look at each.
        const int start = onset (y, 0.02);
        const double want[7] { 110, 138.5913, 164.8138, 110, 138.5913, 164.8138, 110 };
        double worst = 0;
        for (int k = 0; k < 7; ++k) worst = std::max (worst, std::abs (cents (pitch (y, start + 6000 * k + 1000, 4600, fs, want[k]), want[k])));
        between ("basalt, arpeggio Major Up on A2 at 120: largest error of seven steps, cents", worst, 0, 3);
        // Step length: the moment the pitch passes half way from 110 to 138.6 Hz.
        const auto change = [&] (int about) { int i = about + 1500; while (i > about - 1500 && momentary (y, i, 1800, fs, 124.0) > 124.3) i -= 6; return i; };
        near ("basalt, arpeggio at 120: three steps, ms", 1000.0 * (change (start + 6000 * 7) - change (start + 6000 * 4)) / fs, 375, 2);
        u.pick ("arpScale", "Minor 7").pick ("arpPattern", "Down").set ("arpOctaves", 2).pick ("arpKey", "D");
        const Signal z = u.fresh (tone (3 * sec, fs, 146.8324, 0.1));
        const int begin = onset (z, 0.02);
        const int down[9] { 22, 19, 15, 12, 10, 7, 3, 0, 22 };
        worst = 0; for (int k = 0; k < 9; ++k) worst = std::max (worst, std::abs (cents (pitch (z, begin + 6000 * k + 1000, 4600, fs, 146.8324 * ratio (down[k])), 146.8324 * ratio (down[k]))));
        between ("basalt, arpeggio Minor 7 Down, 2 octaves, key D: largest error of nine steps, cents", worst, 0, 3);
        // The five chords, one octave up, and the pattern that turns round without repeating its ends.
        const struct { const char* name; int notes[5]; } chords[5] { { "Major", { 0, 4, 7, 12, 16 } }, { "Minor", { 0, 3, 7, 12, 15 } }, { "Major 7", { 0, 4, 7, 11, 12 } }, { "Minor 7", { 0, 3, 7, 10, 12 } }, { "Minor Maj7", { 0, 3, 7, 11, 12 } } };
        worst = 0;
        u.pick ("arpPattern", "Up").pick ("arpKey", "No Key");
        for (const auto& c : chords)
        {
            u.pick ("arpScale", c.name);
            const Signal q = u.fresh (tone (3 * sec, fs, 146.8324, 0.1));
            const int first = onset (q, 0.02);
            for (int k = 0; k < 5; ++k) worst = std::max (worst, std::abs (cents (pitch (q, first + 6000 * k + 1000, 4600, fs, 146.8324 * ratio (c.notes[k])), 146.8324 * ratio (c.notes[k]))));
        }
        between ("basalt, arpeggio: five chords over two octaves, largest error, cents", worst, 0, 3);
        u.pick ("arpScale", "Major 7").pick ("arpPattern", "Up/Down").set ("arpOctaves", 1);
        {
            const Signal q = u.fresh (tone (3 * sec, fs, 146.8324, 0.1));
            const int first = onset (q, 0.02), round[8] { 0, 4, 7, 11, 7, 4, 0, 4 };
            worst = 0; for (int k = 0; k < 8; ++k) worst = std::max (worst, std::abs (cents (pitch (q, first + 6000 * k + 1000, 4600, fs, 146.8324 * ratio (round[k])), 146.8324 * ratio (round[k]))));
        }
        between ("basalt, arpeggio Up/Down: largest error of eight steps, cents", worst, 0, 3);

        // The sub: a square an octave below, alone.
        u.set ("arp", 0).set ("osc1Level", 0).set ("sub", 10);
        const Signal under = u.fresh (tone (3 * sec, fs, 220, 0.1));
        near ("basalt, Sub alone on A3: cents off 110 Hz", error (under, sec, sec, fs, 110), 0, 3);
        between ("basalt, Sub alone: second partial of the square, dB", partial (under, 110, 2, sec), -300, -30);
        u.set ("blend", 0);
        const Signal n = noise (sec, 0.3, 4);
        between ("basalt, Blend 0 against the input, dB", db (apart (u.fresh (n), n, 0, sec)), -400, -100);
    }
    return finish();
}
