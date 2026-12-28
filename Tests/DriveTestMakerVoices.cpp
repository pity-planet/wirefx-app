// The types of one maker from Broad Distortion to Low Iron, Anvil and Forward: responses
// against formulas on paper, and every number the specification gives for them.
#include "DriveTestLate.h"

using namespace drivetest;

namespace
{
constexpr double kMiddle = 50.0 / 120.0;
double frame (double hz, double rumble) { using namespace paper; return db (std::abs (high1 (hz, rumble) * low2 (hz, 7000.0))); }
const std::vector<double> kFrequencies { 41.0, 90.0, 180.0, 400.0, 1000.0, 2500.0, 6000.0 };
} // namespace

int main()
{
    using namespace paper;
    section ("drive.broad");
    {
        Subject s ("drive.broad");
        for (double drive : { 0.0, 50.0, 120.0 })
        {
            s.set ("drive", drive);
            against ("response at Drive " + std::to_string ((int) drive), s, kFrequencies, 0.25, [&] (double hz)
            { return 16.0 + 36.0 * drive / 120.0 + frame (hz, 45.0) + db (std::abs (peak (hz, 180.0, 0.6, 6.0) * low1 (hz, 5000.0, 8.0 * kFs) * low2 (hz, 3800.0))); });
        }
        s.set ("drive", 0.0);
        within ("gain at 180 Hz minus 1 kHz at Drive 0, dB", gainDb (s, 180.0) - gainDb (s, 1000.0), 4.0, 8.0);
        s.set ("drive", 120.0);
        const auto l = play (s, 220.0, -18.0);
        close ("full drive: third harmonic of a square, dBc", l.h[3], db (1.0 / 3.0) + db (std::abs (low2 (660.0, 3800.0) / low2 (220.0, 3800.0))), 0.8);
        within ("even harmonics, dBc", l.h[2], -400.0, -60.0);
    }

    section ("drive.singing");
    {
        Subject s ("drive.singing");
        for (double drive : { 0.0, 50.0, 120.0 })
        {
            s.set ("drive", drive);
            against ("response at Drive " + std::to_string ((int) drive), s, kFrequencies, 0.25, [&] (double hz)
            { return 20.0 + 38.0 * drive / 120.0 + frame (hz, 160.0) + db (std::abs (peak (hz, 950.0, 0.7, 6.0) * high1 (hz, 60.0, 8.0 * kFs) * low1 (hz, 4000.0))); });
        }
        s.set ("drive", 80.0);
        for (double hz : { 220.0, 880.0 }) within ("Drive 80: output from -40 to -10 dBFS in, change at " + std::to_string ((int) hz) + " Hz, dB", play (s, hz, -10.0).level - play (s, hz, -40.0).level, 0.0, 8.0);
        s.set ("drive", 50.0);
        Subject hard ("drive.iron");
        within ("softer than Iron: seventh harmonic of 220 Hz against it, dB", play (hard, 220.0, -30.0).h[7] - play (s, 220.0, -30.0).h[7], 3.0, 100.0);
    }

    section ("drive.register-dist");
    {
        Subject s ("drive.register-dist");
        constexpr double split[3] { 200.0, 700.0, 2200.0 }, base[4] { 20.0, 30.0, 36.0, 32.0 };
        const double fs = 4.0 * kFs;
        for (double drive : { 0.0, 50.0, 120.0 })
        {
            s.set ("drive", drive);
            against ("four bands at Drive " + std::to_string ((int) drive), s, kFrequencies, 0.3, [&] (double hz)
            {
                // Each band through the splits it passes, and through the all-pass of the one it does not.
                const Cx half[2] { low4 (hz, split[1], fs), high4 (hz, split[1], fs) }, upper = low4 (hz, split[2], fs) + high4 (hz, split[2], fs), lower = low4 (hz, split[0], fs) + high4 (hz, split[0], fs);
                const Cx band[4] { half[0] * upper * low4 (hz, split[0], fs), half[0] * upper * high4 (hz, split[0], fs), half[1] * lower * low4 (hz, split[2], fs), half[1] * lower * high4 (hz, split[2], fs) };
                Cx sum = 0.0;
                for (int b = 0; b < 4; ++b) sum += band[b] * std::pow (10.0, (base[b] + 40.0 * (drive / 120.0 - kMiddle)) / 20.0);
                return frame (hz, 60.0) + db (std::abs (sum));
            }, 5.0e-6);
        }
        s.set ("drive", 0.0); const double least = gainDb (s, 1000.0); s.set ("drive", 120.0); const double most = db (std::abs (gains (s, { 1000.0 }, kFs, 5.0e-6)[0]));
        close ("gain change from Drive 0 to 120, dB", most - least, 40.0, 3.0);
        double even = -400.0;
        for (double hz : { 110.0, 440.0, 1500.0 }) for (double drive : { 50.0, 120.0 }) { s.set ("drive", drive); even = std::max (even, play (s, hz, -18.0).h[2]); }
        within ("loudest second harmonic, dBc", even, -400.0, -45.0);

        // Two low notes at once and a third above: what they make of each other, against the
        // same curve with one gain for the whole band.
        s.set ("drive", 50.0); s.reset();
        Samples x (72000); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs; x[i] = (float) (0.09 * (std::sin (2.0 * kPi * 110.0 * t) + std::sin (2.0 * kPi * 165.0 * t)) + 0.05 * std::sin (2.0 * kPi * 990.0 * t)); }
        const Samples y = s.run (x);
        Samples flat (x.size()); { const double g = std::pow (10.0, 30.0 / 20.0) / 0.08; for (size_t i = 0; i < x.size(); ++i) { const double v = g * x[i], a = std::abs (v); flat[i] = (float) (0.08 * std::copysign (a < 0.8 ? a : (a > 1.2 ? 1.0 : a - (a - 0.8) * (a - 0.8) / 0.8), v)); } }
        // 990 Hz with its sidebands from the low notes' harmonics: how clean is the upper voice?
        const auto muddy = [] (const Samples& z) { const double main = std::abs (line (z, 990.0, 36000)); double side = 0.0; for (double hz : { 935.0, 1045.0, 880.0, 1100.0 }) side += std::norm (line (z, hz, 36000)); return db (std::sqrt (side) / main); };
        within ("mud around the upper of three notes, against one band for all, dB", muddy (y) - muddy (flat), -100.0, -6.0);
    }

    section ("drive.iron");
    {
        Subject s ("drive.iron");
        for (double drive : { 0.0, 50.0, 120.0 })
        {
            s.set ("drive", drive);
            against ("response at Drive " + std::to_string ((int) drive), s, kFrequencies, 0.25, [&] (double hz)
            { return 30.0 + 36.0 * drive / 120.0 + db (std::abs (high2 (hz, 220.0) * low2 (hz, 7000.0) * low2 (hz, 6000.0, 8.0 * kFs) * peak (hz, 550.0, 0.8, -8.0) * peak (hz, 2500.0, 0.9, 4.0))); });
        }
        // Behind the clippers, at playing level: the high-pass in front does not show there.
        s.set ("drive", 50.0);
        const double dip = play (s, 550.0, -18.0).level;
        within ("150 Hz above 550 Hz, dB", play (s, 150.0, -18.0).level - dip, 6.0, 12.0);
        within ("2.5 kHz above 550 Hz, dB", play (s, 2500.0, -18.0).level - dip, 6.0, 14.0);
    }

    section ("drive.low");
    {
        Subject s ("drive.low");
        s.set ("drive", 0.0); const double quiet = play (s, 41.0, -18.0).level; s.set ("drive", 120.0); const double loud = play (s, 41.0, -18.0).level;
        within ("41 Hz from Drive 0 to 120, change, dB", std::abs (loud - quiet), 0.0, 4.0);
        s.set ("drive", 120.0);
        close ("gain of a weak 1 kHz at Drive 120, dB", gainDb (s, 1000.0), 36.0 + frame (1000.0, 25.0), 0.25);
        // 2:1 from -24 dBFS: 12 dB more in, 6 more out.
        s.set ("drive", 0.0);
        close ("41 Hz from -18 to -6 dBFS: rise of the output, dB", play (s, 41.0, -6.0).level - play (s, 41.0, -18.0).level, 6.0, 0.4);
        for (double drive : { 0.0, 120.0 })
        {
            // A tone at -18 dBFS peaks 9 dB above the threshold: 4.5 dB of make-up, which a weak signal gets in full.
            s.set ("drive", drive);
            against ("both bands at Drive " + std::to_string ((int) drive), s, kFrequencies, 0.25, [&] (double hz)
            { return frame (hz, 25.0) + db (std::abs (std::pow (10.0, 4.5 / 20.0) * low4 (hz, 180.0, 4.0 * kFs) + std::pow (10.0, 36.0 * drive / 120.0 / 20.0) * high4 (hz, 180.0, 4.0 * kFs) * high1 (hz, 30.0, 4.0 * kFs))); });
        }
        within ("and it stays clean: distortion of 41 Hz at Drive 50, percent", (s.set ("drive", 50.0), play (s, 41.0, -18.0).thd), 0.0, 3.0);
        within ("330 Hz is driven: second harmonic, dBc", play (s, 330.0, -18.0).h[2], -30.0, -5.0);
    }

    section ("drive.register-bass");
    {
        Subject s ("drive.register-bass");
        double least = 1.0e9, most = 0.0;
        for (double hz : { 41.0, 98.0, 220.0 }) { const double thd = play (s, hz, -18.0).thd; std::printf ("      %.0f Hz: %.1f %%\n", hz, thd); least = std::min (least, thd); most = std::max (most, thd); }
        within ("spread of the distortion of 41, 98 and 220 Hz at -18 dBFS, dB", db (most / least), 0.0, 8.0);
        within ("uneven curve: second harmonic of 98 Hz, dBc", play (s, 98.0, -18.0).h[2], -30.0, -6.0);
        s.set ("drive", 0.0); within ("41 Hz at Drive 0 against the input, dB", play (s, 41.0, -30.0).level + 30.0, -2.0, 1.0);
    }

    section ("drive.low-dist");
    {
        Subject s ("drive.low-dist");
        s.set ("drive", 120.0);
        within ("third harmonic of 220 Hz at full drive, dBc", play (s, 220.0, -18.0).h[3], -12.0, -9.0);
        for (double drive : { 0.0, 50.0, 120.0 })
        {
            s.set ("drive", drive);
            against ("clipped path and low band at Drive " + std::to_string ((int) drive), s, kFrequencies, 0.25, [&] (double hz)
            { return frame (hz, 25.0) + db (std::abs (low2 (hz, 3500.0) * (low2 (hz, 120.0, 8.0 * kFs) - std::pow (10.0, (14.0 + 34.0 * drive / 120.0) / 20.0) * high2 (hz, 200.0, 8.0 * kFs)))); });
        }
    }

    section ("drive.split");
    {
        Subject s ("drive.split");
        s.set ("drive", 120.0);
        within ("distortion of 60 Hz at Drive 120, percent", play (s, 60.0, -18.0).thd, 0.0, 0.5);
        within ("distortion of 1 kHz at Drive 120, percent", play (s, 1000.0, -18.0).thd, 20.0, 60.0);
        for (double turn : { -50.0, 0.0, 50.0 })
        {
            s.set ("bottom", turn); s.set ("drive", 0.0);
            const double corner = turn < 0.0 ? 250.0 : (turn > 0.0 ? 630.0 : 400.0);
            against ("split at " + std::to_string ((int) corner) + " Hz", s, kFrequencies, 0.25, [&] (double hz)
            { return frame (hz, 20.0) + db (std::abs (peak (hz, 110.0, 0.7, 0.24 * turn) * (low4 (hz, corner, 4.0 * kFs) + std::pow (10.0, 0.5) * high4 (hz, corner, 4.0 * kFs)))); });
        }
    }

    section ("drive.low-iron");
    {
        Subject s ("drive.low-iron");
        double worst = 0.0;
        for (double drive : { 0.0, 30.0, 60.0, 90.0, 120.0 }) { s.set ("drive", drive); worst = std::max (worst, std::abs (play (s, 55.0, -18.0).level - play (s, 1500.0, -18.0).level)); }
        within ("55 Hz against a clipped 1.5 kHz at every Drive, difference, dB", worst, 0.0, 3.0);
        for (double drive : { 0.0, 120.0 })
        {
            s.set ("drive", drive);
            against ("both bands at Drive " + std::to_string ((int) drive), s, kFrequencies, 0.25, [&] (double hz)
            {
                const double fs = 8.0 * kFs; // 4:1 from -30: 11.25 dB of make-up for a weak signal
                return frame (hz, 25.0) + db (std::abs (peak (hz, 450.0, 0.8, -9.0) * (std::pow (10.0, 11.25 / 20.0) * low4 (hz, 100.0, fs) + std::pow (10.0, (32.0 + 36.0 * drive / 120.0) / 20.0) * high4 (hz, 100.0, fs) * high2 (hz, 78.0, fs, 0.5) * low2 (hz, 5000.0, fs))));
            }, 1.0e-6);
        }
        s.set ("drive", 0.0); const double least = gainDb (s, 1500.0); s.set ("drive", 120.0);
        close ("gain change from Drive 0 to 120, dB", db (std::abs (gains (s, { 1500.0 }, kFs, 1.0e-6)[0])) - least, 36.0, 0.5);
        Subject soft ("drive.low-dist"); soft.set ("drive", 120.0);
        close ("20 dB more gain than Low Distortion at the top, dB", db (std::abs (gains (s, { 1500.0 }, kFs, 1.0e-6)[0])) - gainDb (soft, 1500.0), 20.0, 2.0);
    }

    section ("drive.anvil");
    {
        Subject s ("drive.anvil");
        const auto small = [&s] (double hz) { return db (std::abs (gains (s, { hz }, kFs, 1.0e-6)[0])); };
        s.set ("dist", 0.0); const double least = small (1000.0); s.set ("dist", 100.0); const double most = small (1000.0);
        close ("gain change from Distortion 0 to 100, dB", most - least, 35.0, 2.0);
        s.set ("dist", 0.0);
        std::vector<double> flat; const std::vector<double> grid { 60.0, 80.0, 95.0, 105.0, 115.0, 150.0, 200.0, 250.0, 500.0 };
        for (const auto& g : gains (s, grid, kFs, 1.0e-6)) flat.push_back (db (std::abs (g)));
        const auto lift = [&] (double hz) { s.set ("low", 50.0); const double before = small (hz); s.set ("low", 75.0); return small (hz) - before; };
        close ("Low at 75: its peak, Hz", summit (70.0, 180.0, lift), 105.0, 10.0);
        s.set ("low", 100.0);
        double lowest = 1.0e9, highest = -1.0e9; const auto wide = gains (s, grid, kFs, 1.0e-6);
        for (size_t i = 3; i < 8; ++i) { const double d = db (std::abs (wide[i])) - flat[i]; lowest = std::min (lowest, d); highest = std::max (highest, d); }
        within ("Low at 100: how uneven the lift is from 105 to 250 Hz, dB", highest - lowest, 0.0, 1.5);
        s.set ("low", 0.0); within ("Low at 0: 80 Hz falls by, dB", flat[1] - small (80.0), 10.0, 16.0);
        s.set ("low", 50.0);
        const auto bright = [&] (double hz) { s.set ("high", 50.0); const double before = small (hz); s.set ("high", 100.0); return small (hz) - before; };
        close ("High at 100: its peak, Hz", summit (2000.0, 5000.0, bright), 3200.0, 300.0);
        within ("High at 100 brings the lows along, 80 Hz, dB", bright (80.0), 0.8, 3.0);
        s.set ("high", 50.0); s.set ("dist", 50.0);
        double even = -400.0; for (double hz : { 110.0, 440.0, 1500.0 }) even = std::max (even, play (s, hz, -18.0).h[2]);
        within ("loudest second harmonic, dBc", even, -400.0, -45.0);
    }

    section ("drive.forward");
    {
        Subject s ("drive.forward");
        within ("distortion at -18 dBFS, percent", play (s, 1000.0, -18.0).thd, 0.0, 0.3);
        for (double turn : { 0.0, 50.0, 99.0 })
        {
            s.set ("low", turn); s.set ("high", turn); s.set ("level", 0.0);
            const double shelf = turn < 50.0 ? -10.0 : (turn > 50.0 ? 10.0 : 0.0);
            against ("shelves at " + std::to_string ((int) turn), s, kFrequencies, 0.1, [&] (double hz) { return db (std::abs (lowShelf (hz, 160.0, 0.7071, shelf) * highShelf (hz, 2800.0, 0.7071, shelf) * peak (hz, 850.0, 0.6, 4.0))); });
        }
        s.set ("low", 50.0); s.set ("high", 50.0); s.set ("level", 99.0);
        close ("Level at 99, dB at 41 Hz", gainDb (s, 41.0), 14.0, 0.2);
        s.set ("level", 0.0); s.reset();
        double top = 0.0; for (float v : s.run (tone (1000.0, 6.0, 0.3))) top = std::max (top, (double) std::abs (v));
        within ("the limiter's ceiling with +9 dBFS peaks in, dBFS", db (top), -1.0, 0.3);
    }
    return finish();
}
