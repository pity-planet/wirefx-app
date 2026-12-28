#pragma once
// Clipping, stage by stage: a sine drives the amplifier at four strengths and at every
// position of its switches. The highest and the lowest voltage at the plate of every tube,
// and eight harmonics at the output of the preamplifier and at the loudspeaker, against
// scripts/amp-driven.js, which solves the undivided parts list in time.
#include "AmpTestMoreDData.h"

namespace amptest::more
{
inline void checkDriven (int from, int to)
{
    for (int i = from; i < to; ++i)
    {
        const auto& b = blockAt (i);
        std::map<std::string, std::vector<const Driven*>> runs;
        each (driven, b.id, [&] (const Driven& d) { char level[32]; std::snprintf (level, sizeof level, ", %.2f V", d.volts); runs[exactText (d.set, b) + level].push_back (&d); });
        double worstVolts = 0.0, worstDb = 0.0; std::string atVolts = "-", atDb = "-"; long long failures = 0;
        for (const auto& [name, list] : runs)
        {
            std::vector<std::string> nodes;
            for (const auto* d : list) nodes.push_back (d->node);
            const Options options;                          // the filters of the supply behind an ideal rectifier
            Rig rig (b, nodes, options);
            if (! arrange (rig, b, list.front()->set)) { worstDb = NAN; atDb = name; break; }
            const double rate = options.rate, hz = list.front()->hz, volts = list.front()->volts;
            const int before = (int) std::lround (0.03 * rate), count = (int) std::lround (4.0 * rate / hz);
            struct Heard { int node; double last = 0.0, low = 1.0e9, high = -1.0e9, re[8] {}, im[8] {}; };
            std::vector<Heard> heard;
            for (const auto& n : nodes) heard.push_back ({ rig.net.node (n) });
            for (int k = 0; k < before + count; ++k)
            {
                const double phase = 2.0 * kPi * hz * k / rate;
                rig.step (volts * std::sin (phase));
                for (auto& h : heard)
                {
                    const double v = rig.net.voltage (h.node), two = 0.5 * (v + h.last); // see amp-driven.js
                    h.last = v;
                    if (k < before) continue;
                    h.low = std::min (h.low, two); h.high = std::max (h.high, two);
                    for (int m = 0; m < 8; ++m) { h.re[m] += v * std::cos ((m + 1) * phase); h.im[m] += v * std::sin ((m + 1) * phase); }
                }
            }
            failures += rig.net.stats().failures;
            for (size_t n = 0; n < list.size(); ++n)
            {
                const auto& want = *list[n]; const auto& got = heard[n];
                // Against what this node swings, or a volt when it hardly does.
                const double swing = std::max (want.high - want.low, 1.0);
                for (const auto& [g, w] : { std::pair<double, double> { got.low, want.low }, { got.high, want.high } })
                {
                    const double e = std::abs (g - w) / swing;
                    if (e > 0.01) std::printf ("      %s, %s: ends at %.2f V, reference %.2f V, swing %.1f V\n", want.node, name.c_str(), g, w, swing);
                    if (! (e <= worstVolts)) { worstVolts = e; atVolts = std::string (want.node) + ", " + name; }
                }
                // Harmonics that can be heard beside the strongest one.
                const double top = *std::max_element (want.db, want.db + 8);
                for (int m = 0; m < 8; ++m)
                {
                    if (want.db[m] < top - 45.0) continue;
                    const double db = 20.0 * std::log10 (2.0 * std::hypot (got.re[m], got.im[m]) / count + 1.0e-12);
                    // As a share of the strongest harmonic: a tenth of a decibel of a weak one is nothing.
                    const double share = std::abs (std::pow (10.0, db / 20.0) - std::pow (10.0, want.db[m] / 20.0)) / std::pow (10.0, top / 20.0);
                    if (share > 0.02) std::printf ("      %s, %s, harmonic %d: %.2f dB, reference %.2f dB\n", want.node, name.c_str(), m + 1, db, want.db[m]);
                    if (! (share <= worstDb)) { worstDb = share; atDb = std::string (want.node) + ", " + name + ", harmonic " + std::to_string (m + 1); }
                }
            }
        }
        const std::string id = b.id;
        between (id + ": ends of the swing over " + std::to_string (runs.size()) + " drives (" + atVolts + ")", worstVolts, 0, 0.01);
        between (id + ": harmonics against the strongest (" + atDb + ")", worstDb, 0, 0.02);
        between (id + ": solver failures", (double) failures, 0, 0);
    }
}
} // namespace amptest::more
