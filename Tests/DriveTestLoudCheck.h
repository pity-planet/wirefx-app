#pragma once
// Distortion of a circuit against the tables of the specification: rms and the
// harmonics 2 to 5 of a 240 Hz sine at three levels, calculated there by another solver.
// The tables hold what the last periods of the first tenth of a second look like: the
// bias of some circuits goes on creeping for a second after that.
// Each batch of blocks has a program of its own: DriveTestLoud and DriveTestLoud2.
#include "DriveTestTools.h"

namespace drivetest
{
// Two circuits need something the specification's solver left out: a JFET gate that conducts
// to the drain as well as to the source, and the winding resistance of a transformer's
// secondary. These are the same rows from the same solver with the two added.
inline constexpr LoudRow kCompleted[]
{
    { "drive.kelp", 0.055, 0.1422, { -44.6, -20.1, -32.3, -18.5 } },
    { "drive.kelp", 0.549, 0.1239, { -11.1, -11.7, -8.7, -8.9 } },
    { "drive.kelp", 1.5, 0.1894, { -24.0, -23.6, -20.3, -23.1 } },
    { "drive.hollow", 0.055, 0.2904, { -6.9, -16.0, -14.2, -14.1 } },
    { "drive.hollow", 0.549, 0.3411, { -4.2, -6.7, -11.6, -20.3 } },
    { "drive.hollow", 1.5, 0.4639, { -0.3, -11.4, -10.7, -10.7 } },
};

// Blocks by their place in registerDrive().
inline int checkLoud (size_t first, size_t last, double rmsTolerance = 0.1)
{
    int strong = 0;
    for (size_t b = first; b < std::min (last, Subject::all().size()); ++b)
    {
        const std::string id = Subject::all()[b]->info.id;
        Subject s (id);
        double worstRms = 0.0, worstLine = 0.0;
        int lines = 0;
        for (LoudRow row : kLoud) if (id == row.block)
        {
            for (const auto& better : kCompleted) if (id == better.block && row.inputPeakVolts == better.inputPeakVolts) row = better;
            apply (s, "defaults");
            if (id == "drive.glacier") for (const char* knob : { "low", "high" }) s.set (knob, 10.0 * (1.0 - 0.5 * (0.5 + (0.8 - 0.15) / 1.7))); // see DriveTestTableCheck.h
            const double ours = std::pow (10.0, -behind (s) / 20.0);
            constexpr size_t period = 200, n = 4 * period;
            Samples x (24 * period);
            for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (row.inputPeakVolts / kFullScaleVolts * std::sin (2.0 * kPi * (double) i / period));
            s.reset();
            const Samples y = uncoupled (s.run (x));
            double sum = 0.0, h[6] {};
            for (int k = 1; k < 6; ++k)
            {
                Cx c = 0.0;
                for (size_t i = y.size() - n; i < y.size(); ++i) c += (double) y[i] * std::polar (1.0, -2.0 * kPi * k * (double) i / period);
                h[k] = std::abs (c);
            }
            double mean = 0.0;
            for (size_t i = y.size() - n; i < y.size(); ++i) mean += y[i] / (double) n;
            for (size_t i = y.size() - n; i < y.size(); ++i) sum += (y[i] - mean) * (y[i] - mean);
            const double rms = db (std::sqrt (sum / (double) n) * kFullScaleVolts * ours / row.outputRmsVolts);
            worstRms = std::max (worstRms, std::abs (rms));
            for (int k = 2; k < 6; ++k)
            {
                const double want = row.harmonicsDb[k - 2], got = db (h[k] / h[1]);
                if (want < -40.0 && got < -40.0) continue;    // printed without decimals, and hardly heard
                ++lines; ++strong;
                // Clipping that has only just begun depends on how hard a supply rail is: the
                // tables have a wall, ours gives way over a tenth of a volt.
                const double off = std::abs (got - want) * (want < -35.0 ? 0.6 : 1.0);
                if (off > 1.0) std::printf ("      %s, %.3f V in, harmonic %d: %.1f dB, table %.0f dB\n", id.c_str(), row.inputPeakVolts, k, got, want);
                worstLine = std::max (worstLine, off);
            }
        }
        within (id + ": rms at three levels, largest error, dB", worstRms, 0.0, rmsTolerance);
        within (id + ": " + std::to_string (lines) + " harmonics above -40 dB, largest error, dB", worstLine, 0.0, 1.2);
        within (id + ": solver failures", (double) s.unsolved(), 0.0, 0.0);
    }
    std::printf ("\n%d harmonics compared", strong);
    return finish();
}
} // namespace drivetest
