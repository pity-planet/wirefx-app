// The first of the two analog octave dividers. Every solved part is compared with its
// transfer function from a nodal analysis done here in complex numbers; the whole block
// with the maker's bench table and with figures calculated from the component values.
#include "PitchTestNet.h"
using namespace pitchtest;

int main()
{
    const double fs = 48000.0;
    const int sec = 48000;

    // --- first circuit, part by part ----------------------------------------------------------------
    {
        mr::pitch::SmallNet front, detector, one, two, mixer;
        parts::stairFront (front); yes ("stair sub: input stage can be solved", front.prepare (192000.0));
        const Net in = Net().V ("in", 1).R ("in", "a", 10.0e3).C ("a", "g", 22.0e-9).R ("g", "0", 1.0e6).O ("g", "s", "s").C ("s", "p", 1.0e-6).R ("p", "0", 1.0e6)
                            .O ("p", "n", "o").R ("n", "o", 10.0e3).R ("n", "l", 2.7e3).C ("l", "0", 10.0e-6);
        compare ("stair sub, input stage", [&] (double f) { return solved (front, f); }, [&] (double f) { return db (std::abs (in.at ("o", f))); }, { 10, 40, 82, 440, 5000 });
        near ("stair sub, input stage at 1 kHz, dB (1 + 10k / 2.7k)", solved (front, 1000), 13.45, 0.25);
        // Lower corner, three high-passes together.
        double corner = 0.0;
        for (double f = 5.0; f < 20.0; f *= 1.01) if (solved (front, f) > 13.45 - 3.01) { corner = f; break; }
        near ("stair sub, input stage: lower corner, Hz", corner, 10.0, 1.0);

        parts::stairDetector (detector); detector.prepare (192000.0);
        const Net det = lowpass (Net().V ("in", 1), "in", 10.0e-9, 2.2e-9, 220.0e-12).R ("o", "s", 33.0e3).C ("s", "0", 330.0e-12).R ("s", "m", 33.0e3).C ("m", "x", 10.0e-9).R ("x", "0", 68.0e3);
        compare ("stair sub, detector filter, node S", [&] (double f) { return solved (detector, f, 0); }, [&] (double f) { return db (std::abs (det.at ("s", f))); }, { 82, 400, 600, 1000, 2000 });
        compare ("stair sub, detector filter, node M", [&] (double f) { return solved (detector, f, 1); }, [&] (double f) { return db (std::abs (det.at ("m", f))); }, { 82, 400, 600, 1000, 2000 });
        near ("stair sub, detector filter alone at 1 kHz by hand, dB", db (std::abs (det.at ("o", 1000))), -8.10, 0.05);

        // Low-pass of each octave: from the multiplier's output to the filter's.
        const int turn1 = parts::stairOctave (one, 1), turn2 = parts::stairOctave (two, 2);
        one.prepare (192000.0); two.prepare (192000.0);
        const Net l1 = lowpass (Net().V ("in", 1), "in", 22.0e-9, 4.7e-9, 470.0e-12), l2 = lowpass (Net().V ("in", 1), "in", 47.0e-9, 10.0e-9, 1.0e-9);
        const double table1[6][2] { { 100, 0.31 }, { 200, 1.33 }, { 300, 1.30 }, { 400, -3.97 }, { 600, -15.20 }, { 1000, -29.00 } };
        const double table2[5][2] { { 50, 0.35 }, { 100, 1.47 }, { 150, 0.64 }, { 200, -5.64 }, { 300, -16.93 } };
        double worst1 = 0.0, worst2 = 0.0;
        for (const auto& t : table1) { worst1 = std::max (worst1, std::abs (solved (one, t[0], 0) - solved (one, t[0], 1) - t[1])); near (text ("  by hand at %.0f Hz, dB", t[0]), db (std::abs (l1.at ("o", t[0]))), t[1], 0.03); }
        for (const auto& t : table2) { worst2 = std::max (worst2, std::abs (solved (two, t[0], 0) - solved (two, t[0], 1) - t[1])); near (text ("  by hand at %.0f Hz, dB", t[0]), db (std::abs (l2.at ("o", t[0]))), t[1], 0.03); }
        between ("stair sub, low-pass of octave 1: largest error, dB", worst1, 0, 0.25);
        between ("stair sub, low-pass of octave 2: largest error, dB", worst2, 0, 0.25);

        // Multiplier, small signal at 100 Hz where the coupling capacitor is out of the way.
        const auto gain = [&] (mr::pitch::SmallNet& c, int turn, bool on) { c.setVariable (turn, on ? parts::kStairSwitch : parts::kOpen); return fromDb (solved (c, 200, 1)); };
        const double plus = (1 + 27.0 / 47) * 100 / 147 - 27.0 / 47, r = 1.0 / (1 / 600.0 + 1 / 100.0e3), minus = (1 + 27.0 / 47) * r / (r + 47.0e3) - 27.0 / 47;
        near ("stair sub, multiplier: gain with the switch open", gain (one, turn1, false), plus, 0.02 * plus);
        near ("stair sub, multiplier: gain with the switch closed, inverted", gain (one, turn1, true), -minus, 0.02 * -minus);
        near ("stair sub, second multiplier: gain with the switch open", gain (two, turn2, false), plus, 0.02 * plus);

        // The same netlists in the project's solver, from a whisper to far into the supply.
        double apart = 0.0;
        for (double v : { 0.02, 1.0, 6.0 })
        {
            int p[3];
            apart = std::max ({ apart, solversApart (1, v, -1, [] (auto& c) { parts::stairFront (c); }), solversApart (1, v, -1, [] (auto& c) { parts::stairDetector (c); }),
                                solversApart (1, v, 0, [] (auto& c) { parts::stairOctave (c, 1); }), solversApart (1, v, 0, [] (auto& c) { parts::stairOctave (c, 2); }),
                                solversApart (3, v, -1, [&p] (auto& c) { parts::stairMixer (c, p); }) });
        }
        between ("stair sub, all parts: two solvers, largest difference, V", apart, 0, 1.0e-4);

        int pots[3];
        parts::stairMixer (mixer, pots); mixer.prepare (192000.0);
        for (int k = 0; k < 3; ++k) { for (int j = 0; j < 3; ++j) mixer.setPot (pots[j], j == k ? 1.0 : 0.0); near (text ("stair sub, mixer: input %d alone at full, dB", k + 1), solved (mixer, 1000, 0, k, 3) - db (100.0 / 101.0), -10.37, 0.25); }
        double worst = 0.0;
        for (double x : { 0.2, 0.7 })
        {
            for (int j = 0; j < 3; ++j) mixer.setPot (pots[j], x);
            Net m; m.V ("d", 1);
            const char *in3[3] { "d", "0", "0" }, *w[3] { "w0", "w1", "w2" };
            for (int j = 0; j < 3; ++j) { m.R (w[j], "0", 1.0e5 * x + 1).R (w[j], "bus", 1.0e5); if (j == 0) m.R (in3[j], w[j], 1.0e5 * (1 - x) + 1); else m.R ("0", w[j], 1.0e5 * (1 - x) + 1); }
            m.C ("bus", "b", 1.0e-6).R ("b", "0", 1.0e6 / 2).C ("b", "q", 47.0e-9).R ("q", "0", 1.0e6).O ("q", "e", "e").C ("e", "c", 1.0e-6).R ("c", "out", 1.0e3).R ("out", "0", 1.0e5);
            for (double f : { 20.0, 200.0, 5000.0 }) worst = std::max (worst, std::abs (solved (mixer, f, 0, 0, 3) - db (std::abs (m.at ("out", f)))));
        }
        between ("stair sub, mixer with all pots up: largest error, dB", worst, 0, 0.25);
    }

    // --- first circuit as a whole ------------------------------------------------------------------------
    {
        Unit u ("pitch.stair-sub");
        u.set ("level", 0);
        const auto knobs = [&] (double direct, double one, double two) { u.set ("direct", direct).set ("oct1", one).set ("oct2", two); };
        const auto out = [&] (double hz, double level_, double part) { return dbm (level (u.fresh (sine (2 * sec, fs, hz, fromDbm (level_))), sec, sec, fs, hz * part)); };
        // The maker's bench table: 600 Hz.
        knobs (10, 0, 0);
        near ("stair sub, Direct, -20 dBm in: dBm out", out (600, -20, 1), -18, 1.5);
        near ("stair sub, Direct, -50 dBm in: dBm out", out (600, -50, 1), -48, 1.5);
        knobs (0, 10, 0);
        near ("stair sub, Octave 1, -20 dBm in: dBm out at 300 Hz", out (600, -20, 0.5), -21, 2);
        near ("stair sub, Octave 1, -50 dBm in: dBm out at 300 Hz", out (600, -50, 0.5), -54.5, 2);
        const double tab1[4][2] { { 82.4, -21.0 }, { 110, -20.9 }, { 220, -20.7 }, { 440, -20.3 } }, tab2[4][2] { { 82.4, -24.6 }, { 110, -24.3 }, { 220, -23.3 }, { 440, -23.1 } };
        double worst = 0.0;
        for (const auto& t : tab1) worst = std::max (worst, std::abs (out (t[0], -20, 0.5) - t[1]));
        between ("stair sub, Octave 1 from 82 to 440 Hz: largest distance to the calculated level, dB", worst, 0, 2);
        knobs (0, 0, 10);
        near ("stair sub, Octave 2, -20 dBm in: dBm out at 150 Hz", out (600, -20, 0.25), -24.5, 2.5);
        near ("stair sub, Octave 2, -50 dBm in: dBm out at 150 Hz", out (600, -50, 0.25), -61, 4);
        worst = 0.0;
        for (const auto& t : tab2) worst = std::max (worst, std::abs (out (t[0], -20, 0.25) - t[1]));
        between ("stair sub, Octave 2 from 82 to 440 Hz: largest distance to the calculated level, dB", worst, 0, 2);

        // Lowest working input at 250 Hz: -60 dBm, 3 dB either way.
        knobs (0, 10, 0);
        const auto divides = [&] (double d) { return out (250, d, 0.5) - d; };
        between ("stair sub, 250 Hz at -57 dBm: octave 1 against the input, dB", divides (-57), -12, 10);
        between ("stair sub, 250 Hz at -63 dBm: octave 1 against the input, dB", divides (-63), -400, -30);
        // Largest signal. The service notes give -5 dBm in and 0 dBm out without saying by
        // what measure: distortion of 1 % for the input, 1 dB lost for the output.
        knobs (10, 0, 0);
        double clean = 0.0;
        for (double d = -12; d < 5; d += 0.25)
        {
            const Signal y = u.fresh (sine (2 * sec, fs, 600, fromDbm (d)));
            const double first = level (y, sec, sec, fs, 600), rest = std::hypot (level (y, sec, sec, fs, 1200), level (y, sec, sec, fs, 1800));
            if (rest > 0.01 * first) { clean = d; break; }
        }
        near ("stair sub: input at which distortion passes 1 %, dBm", clean, -5, 2);
        const double small = out (600, -30, 1) + 30;
        double limit = 0.0;
        for (double d = -15; d < 10; d += 0.25) if (out (600, d, 1) - d < small - 1.0) { limit = d; break; }
        near ("stair sub: output at which the direct sound is 1 dB down, dBm", out (600, limit, 1), 0, 2);
        // Headroom around 4.893 V on a 9 V supply: 2.51 V up, 3.29 V down.
        Signal hard = u.fresh (sine (2 * sec, fs, 600, fromDbm (15)));
        std::sort (hard.begin() + sec, hard.end());                // the flat parts, without the ringing at the edges
        const double hi = hard[(size_t) (sec + sec * 3 / 4)], lo = hard[(size_t) (sec + sec / 4)];
        const double toOut = fromDb (-10.37) * 0.985;
        near ("stair sub, overdriven: height of the wave at the op-amp, V", (hi - lo) * kVolts / toOut, 5.8, 0.3);

        // Exactly half and a quarter, and one turn of the divider for each wave.
        double cent = 0.0;
        for (double hz : { 41.2034, 82.4069, 220.0, 587.33 })
        {
            knobs (0, 10, 0); cent = std::max (cent, std::abs (error (u.fresh (sine (3 * sec, fs, hz, 0.05)), sec, 2 * sec, fs, 0.5 * hz)));
            knobs (0, 0, 10); cent = std::max (cent, std::abs (error (u.fresh (sine (3 * sec, fs, hz, 0.05)), sec, 2 * sec, fs, 0.25 * hz)));
        }
        between ("stair sub: largest pitch error of both octaves, cents", cent, 0, 0.1);
        // The dividers turn between two samples. If they waited for the next one, the edges
        // would tremble and put lines between the partials.
        u.set ("direct", 7).set ("oct1", 5).set ("oct2", 3);
        double stray = -400.0, alone = -400.0;
        for (double hz : { 1000.37, 313.7 }) for (double d : { -20.0, -6.0 }) stray = std::max (stray, foreign (u.fresh (sine (70000 + 48000, fs, hz, fromDb (d))), 48000, fs, 0.25 * hz));
        between ("stair sub, 314 and 1000 Hz: strongest line that is no partial, dB", stray, -400, -80);
        u.set ("direct", 0);
        for (double hz : { 1000.37, 313.7 }) alone = std::max (alone, foreign (u.fresh (sine (70000 + 48000, fs, hz, 0.1)), 48000, fs, 0.25 * hz));
        between ("stair sub, both octaves alone: strongest line that is no partial, dB", alone, -400, -80);
        knobs (5, 5, 3);
        Signal riff = silence (4 * sec);
        for (int k = 0; k < 8; ++k) addPluck (riff, fs, noteHz (28 + 5 * (k % 4)), 0.4, k * sec / 2, sec / 2, (uint32_t) k + 1);
        u.fresh (riff);
        near ("stair sub: samples without a solution in 4 s of playing", (double) parts::failures (u.fx()), 0, 0);
        std::printf ("      processor time of the first circuit: %.2f %%\n", cpuPercent (u, riff, 2));
        // The extra tone control: a second-order low-pass at 100 Hz on the octave only.
        knobs (0, 10, 0);
        const double open = out (400, -20, 0.5);
        u.set ("tone", 100);
        near ("stair sub, Octave Tone 100 Hz: octave at 200 Hz, dB", out (400, -20, 0.5) - open, -12.3, 0.3);
    }
    return finish();
}
