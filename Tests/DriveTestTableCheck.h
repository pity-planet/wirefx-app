#pragma once
// The comparison with the tables, for the programs DriveTestTables1 to 4. A new batch of
// blocks gets a program of its own.
#include "DriveTestTools.h"

namespace drivetest
{
// Blocks by their place in registerDrive().
inline int checkTables (size_t first, size_t last)
{
    const std::vector<double> hz (std::begin (kTableHz), std::end (kTableHz));
    const auto& all = Subject::all();
    for (size_t b = first; b < std::min (last, all.size()); ++b)
    {
        const std::string id = all[b]->info.id;
        Subject s (id);
        section (id);

        apply (s, "defaults"); s.reset();
        double worst = 0.0; int points = 0;
        for (const auto& p : kRest) if (id == p.block)
        {
            const double off = std::abs (s.pedal().net().voltage (s.pedal().state(), p.node) - p.volts);
            if (! (off <= 0.0075)) std::printf ("      %s: %.3f V, table %.2f V\n", p.what, s.pedal().net().voltage (s.pedal().state(), p.node), p.volts);
            worst = std::max (worst, std::isfinite (off) ? off : 1.0e3); ++points;
        }
        if (points > 0) within ("resting voltages, largest error of " + std::to_string (points) + ", V", worst, 0.0, 0.0075); // printed with two decimals

        double worstDb = 0.0; int rows = 0;
        const double ours = behind (s);
        for (const auto& row : kGains) if (id == row.block)
        {
            apply (s, row.setting);
            // The S-shaped track is our reading; the tables have a straight one, which
            // it meets at 0, 5 and 10.
            if (id == "drive.glacier") for (const char* knob : { "low", "high" })
                if (std::string (row.setting).rfind (knob, 0) != 0) s.set (knob, 10.0 * (1.0 - 0.5 * (0.5 + (0.8 - 0.15) / 1.7)));
            const auto g = gains (s, hz);
            for (size_t i = 0; i < hz.size(); ++i)
            {
                const double got = std::abs (g[i]) * std::pow (10.0, -ours / 20.0), want = std::pow (10.0, row.real[i] / 20.0);
                // Next to nothing may be off by next to nothing: -80 dB of the input.
                const double off = std::abs (got - want) < 1.0e-4 ? 0.0 : db (got) - row.real[i];
                if (! (std::abs (off) <= 0.25)) std::printf ("      %s, %.0f Hz: %.2f dB, table %.2f dB\n", row.setting, hz[i], db (std::abs (g[i])) - ours, row.real[i]);
                worstDb = std::max (worstDb, std::isfinite (off) ? std::abs (off) : 1.0e3);
            }
            ++rows;
        }
        within ("small-signal gain, largest error of " + std::to_string (5 * rows) + ", dB", worstDb, 0.0, 0.25);
        within ("solver failures", (double) s.unsolved(), 0.0, 0.0);
    }
    return finish();
}
} // namespace drivetest
