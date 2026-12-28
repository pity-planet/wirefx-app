// The second analog octave divider: its parts against a nodal analysis done here, its
// timing against figures calculated from the component values.
#include "PitchTestNet.h"
using namespace pitchtest;

int main()
{
    const double fs = 48000.0;
    const int sec = 48000;

    // --- second circuit, part by part ------------------------------------------------------------------------
    {
        mr::pitch::SmallNet front, multiplier, base, rectifier, mixer;
        parts::lockFront (front); front.prepare (192000.0);
        const Net in = Net().V ("in", 1).C ("in", "a", 100.0e-9).R ("a", "p", 4.7e3).R ("p", "0", 390.0e3).C ("p", "0", 1.0e-9).O ("p", "n", "o").R ("n", "o", 390.0e3).C ("n", "o", 20.0e-12).R ("n", "l", 100.0e3).C ("l", "0", 100.0e-9);
        compare ("lockstep, input stage", [&] (double f) { return solved (front, f); }, [&] (double f) { return db (std::abs (in.at ("o", f))); }, { 20, 82.4, 440, 1000, 5000 });
        const double want[4][2] { { 1000, 13.60 }, { 20, 11.43 }, { 82.4, 13.45 }, { 5000, 13.28 } };
        for (const auto& w : want) near (text ("lockstep, input stage at %.0f Hz, dB", w[0]), solved (front, w[0]), w[1], 0.25);

        const int turn = parts::lockMultiplier (multiplier);
        multiplier.prepare (192000.0);
        const auto gain = [&] (double ohms) { multiplier.setVariable (turn, ohms); return fromDb (solved (multiplier, 60, 2)); };
        near ("lockstep, multiplier: gain with the switch open", gain (parts::kOpen), 1.0, 0.03);
        const double k = 5.2 / 27.2, minus = k * (1 + 22.0 / 12) - 22.0 / 12;
        near ("lockstep, multiplier: gain with the switch closed", -gain (parts::kLockSwitch), minus, 0.04);
        multiplier.setVariable (turn, parts::kOpen);

        Net f; f.V ("m", 1).R ("m", "d", 2.2e3).R ("d", "0", 4.7e3).R ("d", "e", 47.0e3).C ("e", "0", 10.0e-9).R ("e", "f", 130.0e3).R ("f", "g", 51.0e3).C ("g", "0", 390.0e-12).C ("f", "o1", 15.0e-9).O ("g", "o1", "o1")
                .R ("o1", "h", 51.0e3).R ("h", "k", 180.0e3).C ("k", "0", 2.2e-9).C ("h", "o2", 22.0e-9).O ("k", "o2", "o2");
        compare ("lockstep, first octave filter", [&] (double hz) { return solved (multiplier, hz, 0) - solved (multiplier, hz, 2); }, [&] (double hz) { return db (std::abs (f.at ("o1", hz))); }, { 50, 200, 600, 1000, 2000 });
        compare ("lockstep, both octave filters", [&] (double hz) { return solved (multiplier, hz, 1) - solved (multiplier, hz, 2); }, [&] (double hz) { return db (std::abs (f.at ("o2", hz))); }, { 50, 200, 300, 600 });

        int tone = 0, mix = 0;
        parts::lockMixer (mixer, tone, mix); mixer.prepare (192000.0);
        double worst = 0.0;
        for (double t : { 0.0, 0.5, 1.0 }) for (double x : { 0.0, 0.5, 1.0 })
        {
            mixer.setPot (tone, t); mixer.setPot (mix, x);
            for (int source = 0; source < 4; ++source)
            {
                const auto from = [&] (int s, const char* name) { return s == source ? name : "0"; };
                Net m; m.V ("v", 1);
                m.C (source == 0 ? "v" : from (0, "v"), "c", 1.0e-6).R ("c", "0", 12.2e3).C (from (1, "v"), "t1", 1.0e-6).C (from (2, "v"), "t2", 1.0e-6)
                 .R ("t2", "w", 1.0e4 * t + 1).R ("w", "t1", 1.0e4 * (1 - t) + 1).R ("w", "q", 33.0e3).R ("q", "0", 6.8e3).R ("w", "mw", 5.0e4 * x + 1).R ("mw", "c", 5.0e4 * (1 - x) + 1)
                 .C ("mw", "z", 100.0e-9).R ("z", "n", 220.0e3).R (from (3, "v"), "n", 82.0e3).O ("0", "n", "s").R ("n", "s", 68.0e3).C ("n", "s", 33.0e-12).C ("s", "l", 10.0e-6).R ("l", "0", 22.0e3).R ("l", "out", 560.0).R ("out", "0", 1.0e6);
                for (double hz : { 50.0, 400.0, 4000.0 })
                {
                    const double a = db (std::abs (m.at ("out", hz)));
                    if (a > -80.0) worst = std::max (worst, std::abs (solved (mixer, hz, 0, source, 4) - a));
                }
            }
        }
        between ("lockstep, mixer: 9 positions, 4 inputs, 3 frequencies: largest error, dB", worst, 0, 0.25);

        double apart = 0.0;
        for (double v : { 0.02, 1.0, 6.0 })
        {
            int a, b;
            apart = std::max ({ apart, solversApart (1, v, -1, [] (auto& c) { parts::lockFront (c); }), solversApart (1, v, -1, [] (auto& c) { parts::lockClamp (c); }), solversApart (1, v, -1, [] (auto& c) { parts::lockHolder (c); }),
                                solversApart (1, v, 0, [] (auto& c) { parts::lockMultiplier (c); }), solversApart (1, v, -1, [] (auto& c) { parts::lockBase (c); }), solversApart (2, v, -1, [] (auto& c) { parts::lockRectifier (c); }),
                                solversApart (4, v, -1, [&a, &b] (auto& c) { parts::lockMixer (c, a, b); }) });
        }
        between ("lockstep, all parts: two solvers, largest difference, V", apart, 0, 1.0e-4);

        // Octave up: full-wave rectification doubles the frequency.
        parts::lockBase (base); parts::lockRectifier (rectifier);
        yes ("lockstep, octave up can be solved", base.prepare (192000.0) && rectifier.prepare (192000.0));
        const Net b = Net().V ("in", 1).R ("in", "a", 4.7e3).C ("a", "0", 33.0e-9).C ("a", "b", 470.0e-9).R ("b", "0", 22.0e3).R ("b", "0", 47.0e3).R ("b", "0", 3.0e6);
        compare ("lockstep, octave up, input network", [&] (double hz) { return solved (base, hz); }, [&] (double hz) { return db (std::abs (b.at ("b", hz))); }, { 30, 100, 1000, 5000 });
        base.reset(); rectifier.reset();
        Signal y ((size_t) (2 * 192000));
        for (int i = 0; i < (int) y.size(); ++i)
        {
            const auto wave = parts::lockTransistor (base.process (0.7 * std::sin (2.0 * kPi * 220.0 * i / 192000.0)));
            const double u[2] { wave.emitter, wave.collector };
            rectifier.processMulti (u);
            y[(size_t) i] = (float) rectifier.out (0);
        }
        const double one = level (y, 192000, 192000, 192000.0, 220.0), two = level (y, 192000, 192000, 192000.0, 440.0);
        between ("lockstep, octave up: 440 Hz against 220 Hz for a sine of 220 Hz, dB", db (two / one), 10, 200);
        double strongestOther = 0.0;
        for (int h = 3; h < 12; ++h) strongestOther = std::max (strongestOther, level (y, 192000, 192000, 192000.0, 220.0 * h));
        yes ("lockstep, octave up: 440 Hz is the strongest partial", two > strongestOther && two > one);
    }

    // --- second circuit as a whole --------------------------------------------------------------------------------
    {
        Unit u ("pitch.lockstep");
        const double amp = 0.14 / kVolts;                                       // 140 mV peak
        u.set ("mix", 10);
        near ("lockstep, Mix 10: clean gain at 1 kHz, dB", db (level (u.fresh (sine (2 * sec, fs, 1000, amp)), sec, sec, fs, 1000) / amp), 3.4, 0.4);
        u.set ("mix", 0).set ("bassOnly", 1).set ("tone", 0);
        // Bright or dark, against the two filters by hand: ratio of the tone pot's ends for the octave of 440 Hz.
        near ("lockstep, Bass Only, 110 Hz: octave against the input, dB", db (level (u.fresh (sine (3 * sec, fs, 110, amp)), sec, 2 * sec, fs, 55) / amp), -0.2, 1.5);

        const auto halves = [&] (double hz, bool stable) { u.set ("stabilize", stable); return std::abs (error (u.fresh (sine ((int) (3.5 * sec), fs, hz, amp)), sec, (int) (2.4 * sec), fs, 0.5 * hz)); };
        double off = 0.0, on = 0.0;
        for (double hz : { 55.0, 82.4069, 220.0, 440.0, 880.0 }) { off = std::max (off, halves (hz, false)); on = std::max (on, halves (hz, true)); }
        between ("lockstep, 55 to 880 Hz, free: error of the octave, cents", off, 0, 0.1);
        between ("lockstep, 55 to 880 Hz, stabilised: error of the octave, cents", on, 0, 0.1);
        between ("lockstep, low B 30.87 Hz, free: error of the octave, cents", halves (30.8677, false), 0, 0.1);
        // Below about 54 Hz the ramp saturates and the stabiliser stops counting.
        const auto runs = [&] (double hz) { u.set ("stabilize", 1); const Signal y = u.fresh (sine (4 * sec, fs, hz, amp)); return level (y, 2 * sec, 2 * sec, fs, 0.5 * hz) > 0.3 * amp; };
        double lowest = 0.0;
        for (double hz = 70.0; hz > 35.0; hz *= 0.985) { if (! runs (hz)) break; lowest = hz; }
        near ("lockstep, stabilised: lowest note that is still divided, Hz", lowest, 54, 8);

        // One false wave inside a cycle: its peak passes the held one and its trough
        // reaches ground. The free divider counts it, and from then on the octave is
        // upside down. The stabiliser, which does not expect the next cycle before 0.795
        // of the last one, does not.
        const auto turnedOver = [&] (bool stable, double seconds)
        {
            u.set ("stabilize", stable);
            const double period = fs / 110.0;
            Signal x = silence (2 * sec);
            const int start = sec / 4;
            for (int i = start; i < 2 * sec; ++i) x[(size_t) i] = (float) (amp * std::sin (2.0 * kPi * (i - start) / period));
            const Signal plain = u.fresh (x);
            const double trough = start + (std::round (seconds * 110.0) - 0.25) * period;
            for (int i = (int) std::ceil (trough); i < trough + period / 3; ++i) x[(size_t) i] += (float) (1.3 * amp * std::sin (2.0 * kPi * (i - trough) / (period / 3)));
            const Signal hit = u.fresh (x);
            return std::abs (std::arg (line (hit, sec + sec / 2, sec / 3, fs, 55) / line (plain, sec + sec / 2, sec / 3, fs, 55))) > 0.5 * kPi;
        };
        yes ("lockstep, free: a false wave in the middle of a cycle is counted", turnedOver (false, 0.6));
        yes ("lockstep, stabilised: the same wave is not counted", ! turnedOver (true, 0.6));
        // The same wave at another time after the pick shows when the stabiliser took over.
        near ("lockstep: calculated wait of the stabiliser, ms", -1000.0 * 110.0e3 * 4.7e-6 * std::log (1.0 - 2.0 * 2.2 / 17.2), 152.8, 0.1);
        int lastFree = 0;
        for (int n = 8; n < 26; ++n) if (turnedOver (true, n / 110.0)) lastFree = n;
        // Between the last cycle still fooled and the next one; 167 ms calculated for 110 Hz.
        near ("lockstep, 110 Hz: time from the pick until the stabiliser takes over, ms", 1000.0 * (lastFree + 0.5) / 110.0, 167, 16.7);

        // Edges that wait for the next sample would put lines between the partials.
        u.set ("bassOnly", 0).set ("mix", 5).set ("tone", 5).set ("stabilize", 0);
        double stray = -400.0;
        for (int ring = 0; ring < 2; ++ring) for (double hz : { 1000.37, 313.7 }) { u.set ("ringer", ring); stray = std::max (stray, foreign (u.fresh (sine (70000 + 48000, fs, hz, 0.1)), 48000, fs, 0.5 * hz)); }
        between ("lockstep, 314 and 1000 Hz: strongest line that is no partial, dB", stray, -400, -79);

        u.set ("bassOnly", 0).set ("mix", 5).set ("tone", 5).set ("ringer", 1).set ("stabilize", 1);
        Signal riff = silence (4 * sec);
        for (int k = 0; k < 8; ++k) addPluck (riff, fs, noteHz (33 + 5 * (k % 4)), 0.4, k * sec / 2, sec / 2, (uint32_t) k + 1);
        const Signal with = u.fresh (riff);
        near ("lockstep: samples without a solution in 4 s of playing", (double) parts::failures (u.fx()), 0, 0);
        std::printf ("      processor time of the second circuit, ringer on: %.2f %%\n", cpuPercent (u, riff, 2));
        u.set ("ringer", 0);
        std::printf ("      processor time of the second circuit: %.2f %%\n", cpuPercent (u, riff, 2));
    }
    return finish();
}
