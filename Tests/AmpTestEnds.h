#pragma once
// Every amplifier at its default settings, with every control at both ends, with every
// switch in every position and with everything turned up: a burst of a low string, then
// silence. It has to sound, to stay within what an output stage can deliver, to fall quiet
// again, and the solver has to find a solution for every sample.
#include "AmpTestTools.h"

#include "../Source/dsp/core/CircuitEffect.h"
#include "../Source/dsp/effects/amp/register.h"

namespace amptest
{
using Settings = std::vector<std::pair<int, float>>;

// Three decaying partials of a low string, about as loud as a guitar.
inline float burst (int i, double rate)
{
    const double t = i / rate;
    return (float) (0.25 * std::exp (-6.0 * t) * (std::sin (2.0 * kPi * 110.0 * t) + 0.5 * std::sin (2.0 * kPi * 221.0 * t) + 0.3 * std::sin (2.0 * kPi * 664.0 * t)));
}

struct Heard { double loud = 0, peak = 0, after = 0; bool finite = true; }; // after: the last tenth of a second of the silence
inline Heard hear (mr::Effect& fx, const mr::EffectDef& def, const Settings& settings, double sounding = 0.3, double silent = 0.45)
{
    constexpr double rate = 48000.0;
    for (size_t p = 0; p < def.info.params.size(); ++p) fx.setParameter ((int) p, def.info.params[p].def);
    for (const auto& [p, v] : settings) fx.setParameter (p, v);
    fx.reset();
    Heard h;
    double sum = 0.0, late = 0.0;
    const int on = (int) (sounding * rate), length = on + (int) (silent * rate), tail = (int) (0.1 * rate);
    float l[64], r[64];
    for (int i = 0; i < length; i += 64)
    {
        for (int k = 0; k < 64; ++k) l[k] = r[k] = i + k < on ? burst (i + k, rate) : 0.0f;
        mr::Block b; b.left = l; b.right = r; b.numSamples = 64;
        fx.process (b);
        for (int k = 0; k < 64; ++k)
        {
            const double x = std::max (std::abs ((double) l[k]), std::abs ((double) r[k]));
            if (! std::isfinite (x)) h.finite = false;
            h.peak = std::max (h.peak, x);
            if (i + k < on) sum += x * x; else if (i + k >= length - tail) late += x * x;
        }
    }
    h.loud = 10.0 * std::log10 (sum / on + 1.0e-20); h.after = 10.0 * std::log10 (late / tail + 1.0e-20);
    return h;
}

// Default, each control at its ends, everything up at last.
inline std::vector<Settings> allEnds (const mr::EffectDef& def)
{
    std::vector<Settings> cases { {} };
    Settings up;
    for (size_t p = 0; p < def.info.params.size(); ++p)
    {
        const auto& s = def.info.params[p];
        const bool steps = ! s.choices.empty() || s.unit == mr::Unit::onOff;
        if (steps) { for (int v = 0; v <= (int) s.max; ++v) if (v != (int) s.def) cases.push_back ({ { (int) p, (float) v } }); continue; }
        cases.push_back ({ { (int) p, s.min } }); cases.push_back ({ { (int) p, s.max } });
        if (s.unit != mr::Unit::decibel && s.id != "hum") up.push_back ({ (int) p, s.max });
    }
    cases.push_back (up);
    return cases;
}
inline std::string caseText (const mr::EffectDef& def, const Settings& c)
{
    if (c.empty()) return "default";
    if (c.size() > 1) return "everything up";
    const auto& s = def.info.params[(size_t) c[0].first];
    return s.id + " " + (s.choices.empty() ? std::to_string ((int) c[0].second) : s.choices[(size_t) c[0].second]);
}

// A volume control at 0 is allowed to be silent.
inline bool silences (const mr::EffectDef& def, const Settings& c)
{
    if (c.size() != 1) return false;
    const auto& s = def.info.params[(size_t) c[0].first];
    if (s.unit == mr::Unit::decibel) return c[0].second < -40.0f;
    if (c[0].second > 0.0f) return false;
    for (const char* id : { "gain", "gain1", "gain2", "volume", "volume1", "volume2", "volumeb", "drive", "level", "master", "masterVolume" }) if (s.id == id) return true;
    return false;
}

inline void checkEnds (mr::amp::Table table, int from, int to)
{
    mr::Registry registry;
    mr::amp::addBlocks (registry, table);
    for (int i = from; i < std::min (to, table.size); ++i)
    {
        const auto& def = *registry.all()[(size_t) i];
        const auto& data = table.blocks[i];
        auto fx = def.create();
        fx->prepare (48000.0, 64);
        Rig rig (data, {}, { 192000.0, false, true, false, true });
        double quietest = 1.0e9, peak = 0.0, after = -1.0e9;
        std::string quietestAt, peakAt, afterAt, failedAt = "none";
        bool finite = true;
        long long failures = 0;
        const auto cases = allEnds (def);
        for (const auto& c : cases)
        {
            const auto name = caseText (def, c);
            const bool longer = c.empty() || c.size() > 1;         // here it is worth waiting for the silence
            const Heard h = longer ? hear (*fx, def, c, 0.3, 2.4) : hear (*fx, def, c, 0.2, 0.0);
            finite = finite && h.finite;
            if (! silences (def, c) && h.loud < quietest) { quietest = h.loud; quietestAt = name; }
            const bool louder = c.size() == 1 && def.info.params[(size_t) c[0].first].unit == mr::Unit::decibel && c[0].second > 0.0f;
            const double top = h.peak * (louder ? std::pow (10.0, -c[0].second / 20.0) : 1.0);
            if (top > peak) { peak = top; peakAt = name; }
            if (longer && h.after > after) { after = h.after; afterAt = name; }

            // The same signal through the bare network, which counts its failures. Like the
            // effect it starts from the steady state of the switches with the knobs turned.
            const auto turn = [&] (bool knobs) { for (const auto& [p, v] : c) if ((data.knobs[p].choices == nullptr && data.knobs[p].unit != mr::Unit::onOff) == knobs) rig.set (p, v); };
            for (int k = 0; k < data.numKnobs; ++k) rig.set (k, data.knobs[k].def);
            turn (false);
            rig.net.clearStats();
            if (! rig.settle()) { ++failures; failedAt = name + ", operating point"; continue; }
            turn (true);
            rig.net.refresh();
            rig.net.start (rig.dc);
            const int length = (int) (0.06 * 192000.0);
            for (int k = 0; k < length; ++k) rig.step (mr::kFullScaleVolts * burst (k, 192000.0));
            if (! rig.net.finite()) finite = false;
            if (rig.net.stats().failures > 0) { failures += rig.net.stats().failures; failedAt = name; }
        }
        const std::string id = data.id;
        std::printf ("      %s: %d settings\n", id.c_str(), (int) cases.size());
        between (id + ": every sample is a number", finite, 1, 1);
        between (id + ": quietest setting, dB (" + quietestAt + ")", quietest, -45.0, 0.0);
        between (id + ": highest peak (" + peakAt + ")", peak, 0.05, 1.6);
        between (id + ": 2.4 s after the note, dB (" + afterAt + ")", after, -400.0, -45.0);
        between (id + ": samples without a solution (" + failedAt + ")", (double) failures, 0, 0);
        std::fflush (stdout);
    }
}
} // namespace amptest
