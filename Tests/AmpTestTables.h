#pragma once
// Compares the blocks of one table with the numbers of the specification. The programs
// AmpTest<number>*.cpp each do a part of it, so that every one of them is done in a few
// seconds.
#include "AmpTestTools.h"

namespace amptest
{
template <typename Row, size_t N, typename Fn>
void each (const Row (&rows)[N], const char* block, Fn&& fn) { for (const auto& r : rows) if (r.block != nullptr && std::strcmp (r.block, block) == 0) fn (r); }

// --- without signal ------------------------------------------------------------------
// Operating voltages, plate currents, the idle current and what the supply has to give.
template <size_t V, size_t S, size_t O>
void checkRest (mr::amp::Table table, const Volt (&volts)[V], const Stage (&stages)[S], const Output (&outputs)[O])
{
    for (int i = 0; i < table.size; ++i)
    {
        const auto& b = table.blocks[i];
        double worst = 0.0, worstPrinted = 0.0; std::string where = "-", wherePrinted = "-"; int points = 0;
        const auto take = [&] (double got, double want, double slack, const std::string& what)
        {
            const double e = std::abs (got - want) / std::max (std::abs (want), slack);
            ++points;
            if (! (e <= worst)) { worst = e; where = what; }
        };
        Rig rig (b);
        between (std::string (b.id) + ": operating point found", rig.settle(), 1, 1);
        each (stages, b.id, [&] (const Stage& s)
        {
            const double plate = rig.net.plateCurrent (s.tube, rig.dc);
            take (rig.net.gridVoltage (s.tube, rig.dc), s.grid, 0.2, std::string (s.tube) + " grid");
            take (1000.0 * plate, s.milliamps, 0.05, std::string (s.tube) + " current");
        });
        each (volts, b.id, [&] (const Volt& v)
        {
            Rig other (b); other.set (v.set);
            if (! other.settle()) { take (NAN, 1.0, 1.0, "no operating point"); return; }
            const double got = other.dc[(size_t) other.net.node (v.node)];
            take (got, v.computed, 0.3, v.node);
            const double p = std::abs (got - v.printed) / std::max (std::abs (v.printed), 0.3);
            if (p > worstPrinted) { worstPrinted = p; wherePrinted = v.node; }
        });
        between (std::string (b.id) + ": voltages and currents against the reference (" + where + ")", worst, 0, 0.02);
        if (wherePrinted != "-") std::printf ("      farthest from a voltage printed on the drawing: %.0f %% at %s\n", 100.0 * worstPrinted, wherePrinted.c_str());

        each (outputs, b.id, [&] (const Output& o)
        {
            const double tubes = rig.parallel ("OUT.V1");
            between (std::string (b.id) + ": idle current of an output tube, mA", 1000.0 * rig.net.plateCurrent ("OUT.V1", rig.dc) / tubes, 0.95 * o.milliamps, 1.05 * o.milliamps);
            between (std::string (b.id) + ": its grid voltage", rig.net.gridVoltage ("OUT.V1", rig.dc), o.grid - 0.02 * std::abs (o.grid), o.grid + 0.02 * std::abs (o.grid));
            if (o.supplyMilliamps <= 0.0) return;
            for (int k = 0; k < 8; ++k) rig.net.step (0.0, true);
            double amps[16] {}, sum = 0.0;
            rig.net.supplyCurrents (amps);
            for (int k = 0; k < rig.net.numSupplies(); ++k) sum += amps[k];
            between (std::string (b.id) + ": idle current of the supply, mA", 1000.0 * sum, 0.95 * o.supplyMilliamps, 1.05 * o.supplyMilliamps);
        });
    }
}

// --- small signals ---------------------------------------------------------------------
// Every response of the specification, measured with sines through the running network
// against the reference solver, which works in the frequency domain on the undivided parts list.
template <size_t R>
void checkResponses (mr::amp::Table table, const Response (&responses)[R], int from, int to, double limitDb = 0.25)
{
    for (int i = from; i < std::min (to, table.size); ++i)
    {
        const auto& b = table.blocks[i];
        std::map<std::string, std::vector<const Response*>> runs; // everything with the same settings in one run
        std::set<std::string> watch;
        std::map<std::string, double> top;                  // highest gain to each node
        each (responses, b.id, [&] (const Response& r)
        {
            runs[settingText (r.set, b)].push_back (&r); watch.insert (r.node);
            for (int k = 0; k < 5; ++k) if (r.hz[k] > 0.0) { auto& t = top.emplace (r.node, -200.0).first->second; t = std::max (t, r.db[k]); }
        });
        const std::vector<std::string> nodes (watch.begin(), watch.end());
        double worst = 0.0; std::string where = "-"; int points = 0; long long failures = 0;
        for (const auto& [name, list] : runs)
        {
            std::vector<double> hz; double loudest = -200.0; bool rests = true;
            for (const auto* r : list) for (int k = 0; k < 5; ++k) if (r->hz[k] > 0.0) { loudest = std::max (loudest, r->db[k]); if (std::find (hz.begin(), hz.end(), r->hz[k]) == hz.end()) hz.push_back (r->hz[k]); }
            // Loud enough to stand clear of rounding, small enough to stay linear.
            const double amplitude = std::clamp (0.02 * std::pow (10.0, -loudest / 20.0), 2.0e-6, 2.0e-2);
            const bool slow = *std::min_element (hz.begin(), hz.end()) < 60.0;
            std::vector<std::vector<double>> got (nodes.size());
            inBatches (nodes, [&] (size_t start, const std::vector<std::string>& some)
            {
                Rig rig (b, some);
                rig.set (list.front()->set);
                if (! rests || ! rig.settle()) { rests = false; return; }
                const auto part = response (rig, some, hz, amplitude, 192000.0, slow ? 1.0 : 0.5, slow ? 0.5 : 0.2);
                for (size_t n = 0; n < some.size(); ++n) got[start + n] = part[n];
                failures += rig.net.stats().failures;
            });
            if (! rests) { worst = NAN; where = name; break; }
            for (const auto* r : list) for (int k = 0; k < 5; ++k)
            {
                if (r->hz[k] <= 0.0) continue;
                const auto n = (size_t) (std::find (nodes.begin(), nodes.end(), r->node) - nodes.begin()), f = (size_t) (std::find (hz.begin(), hz.end(), r->hz[k]) - hz.begin());
                // What leaks past a volume control at zero, 60 dB and more below the loudest
                // setting, only has to be right within four times the limit.
                const bool leak = r->db[k] < top[r->node] - 60.0;
                const double e = std::abs (got[n][f] - r->db[k]) * (leak ? 0.25 : 1.0);
                ++points;
                if (e > limitDb) std::printf ("      %s, %s, %.0f Hz: %.2f dB, reference %.2f dB\n", r->node, name.c_str(), r->hz[k], got[n][f], r->db[k]);
                if (! (e <= worst)) { worst = e; where = std::string (r->node) + ", " + name + ", " + std::to_string ((int) r->hz[k]) + " Hz"; }
            }
        }
        between (std::string (b.id) + ": worst of " + std::to_string (points) + " gains, dB (" + where + ")", worst, 0, limitDb);
        between (std::string (b.id) + ": solver failures", (double) failures, 0, 0);
    }
}

// --- feedback and printed levels -----------------------------------------------------------
template <size_t F>
void checkFeedback (mr::amp::Table table, const Feedback (&feedbacks)[F])
{
    for (int i = 0; i < table.size; ++i) each (feedbacks, table.blocks[i].id, [&] (const Feedback& f)
    {
        const auto& b = table.blocks[i];
        const std::vector<double> hz { 100.0, 1000.0, 5000.0 };
        Changed open (b);
        for (const char* s = f.parts; *s != 0;) { const char* e = std::strchr (s, ','); const std::string ref = e != nullptr ? std::string (s, e) : std::string (s); open.scale (ref.c_str(), 1.0e9); s = e != nullptr ? e + 1 : s + ref.size(); }
        double worst = 0.0;
        std::vector<double> gain[2];
        for (int k = 0; k < 2; ++k) { Rig rig (k == 0 ? b : open.data, { "spk" }); rig.settle(); gain[k] = response (rig, { "spk" }, hz, 2.0e-6, 192000.0, 0.2, 0.2)[0]; }
        for (size_t k = 0; k < 3; ++k) worst = std::max (worst, std::abs (gain[1][k] - gain[0][k] - f.db[k]));
        between (std::string (b.id) + ": what the feedback takes away, error in dB", worst, 0, 0.5);
    });
}

template <size_t L>
void checkLevels (mr::amp::Table table, const Level (&levels)[L])
{
    for (int i = 0; i < table.size; ++i) each (levels, table.blocks[i].id, [&] (const Level& l)
    {
        const auto& b = table.blocks[i];
        Rig rig (b, { l.node });
        rig.set (l.set); rig.settle();
        const double gain = response (rig, { l.node }, { l.hz }, 2.0e-6, 192000.0, 0.1, 0.2)[0][0], want = 20.0 * std::log10 (l.computed / l.input);
        std::printf ("      %s at %s: %.3g V, printed on the drawing %.3g V\n", b.id, l.node, l.input * std::pow (10.0, gain / 20.0), l.printed);
        between (std::string (b.id) + ": level at " + l.node + " against the reference, dB", gain - want, -0.3, 0.3);
    });
}

// --- power ------------------------------------------------------------------------------------
// Sine power at the loudspeaker where the grids of the output tubes begin to draw current,
// with stiff supplies for plates and screens, as the specification computed it from the load
// line of one side, and with the best of the default settings and of little gain with the
// controls behind it turned up, so that the preamplifier does not clip first. The computed
// power follows from the swing of one side. Where the cathodes rise under load the real one
// is lower, down to the rated power. Where the plates bottom first the wave has flat tops
// and a stronger fundamental: up to 1.62 times the power of the sine, when it is a square.
template <size_t O>
void checkOutputStage (mr::amp::Table table, const Output (&outputs)[O], int from, int to)
{
    for (int i = from; i < std::min (to, table.size); ++i) each (outputs, table.blocks[i].id, [&] (const Output& o)
    {
        const auto& b = table.blocks[i];
        double best = 0.0;
        for (const float gain : { -1.0f, 4.0f, 10.0f })
        {
            double lo = 1.0e-5, hi = 4.0;
            for (int round = 0; round < 9; ++round)
            {
                const double level = std::sqrt (lo * hi);
                Options options; options.supply = false;
                Rig rig (b, { "spk" }, options);
                rig.settle();                                 // like the effect: the knobs turn afterwards
                if (gain >= 0.0f)
                {
                    bool first = true;                        // the first of these controls sits before the others
                    for (const char* id : { "gain", "volume1", "volumeb", "volume", "level", "master" }) if (rig.knob (id) >= 0) { rig.set (id, first ? gain : 10.0f); first = false; }
                    rig.net.refresh();
                    rig.net.start (rig.dc);
                }
                const Swing s = swing (rig, level, 400.0);
                if (s.grid > 0.0) hi = level; else { lo = level; best = std::max (best, s.watts (o.load)); }
            }
        }
        std::printf ("      %s: rated %.0f W\n", b.id, o.ratedWatts);
        between (std::string (b.id) + ": clean power with a stiff supply, W", best, 0.75 * std::min (o.watts, o.ratedWatts), 1.62 * std::max (o.watts, o.ratedWatts));
    });
}
} // namespace amptest
