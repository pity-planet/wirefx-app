#pragma once
// The control sections that several blocks have in common. Each follows the panel of
// one group of originals; the networks behind them are the blocks' own.
//
//   StudioSection   cut filters and pre-delay in front, tilt behind, a ducker that
//                   can work on either side of the tank, effect and direct level
//   LineSection     pre-delay in front, cut filters, level and one Mix knob behind
//   BassSection     two cut filters without scales in front, dry and wet level

#include "Block.h"
#include "Loops.h"
#include "Parts.h"

namespace mr::reverb
{
namespace knob
{
inline ParamSpec time (float def)                 { return logParam ("time", "Time", Unit::seconds, 0.1f, 10.0f, def); }
inline ParamSpec effectLevel (float def)          { return linear ("level", "Effect Level", Unit::percent, 0, 100, def); }
inline ParamSpec tone()                           { return linear ("tone", "Tone", Unit::none, -50, 50, 0); }
inline ParamSpec density (float def)              { return linear ("density", "Density", Unit::none, 1, 10, def); }
inline ParamSpec preDelay (float max, float def)  { return linear ("predelay", "Pre-Delay", Unit::milliseconds, 0, max, def, true); }
inline ParamSpec modDepth (float def)             { return linear ("moddepth", "Mod Depth", Unit::percent, 0, 100, def); }
inline ParamSpec modRate()                        { return logParam ("modrate", "Mod Rate", Unit::hertz, 0.05f, 5.0f, 0.5f, true); }

inline ParamSpec decay (float min, float max, float def) { return logParam ("decay", "Decay", Unit::seconds, min, max, def); }
inline ParamSpec predelay (float min, float max, float def) { return linear ("predelay", "Predelay", Unit::milliseconds, min, max, def, true); }
inline ParamSpec damping (float def)              { return logParam ("damping", "Damping", Unit::hertz, 500, 16000, def); }
inline ParamSpec mix (float def)                  { return linear ("mix", "Mix", Unit::percent, 0, 100, def); }
inline ParamSpec diffusion (float def)            { return linear ("diffusion", "Diffusion", Unit::percent, 0, 100, def); }
inline ParamSpec lowFreq()                        { return logParam ("lowfreq", "Low Freq", Unit::hertz, 50, 1000, 250); }
inline ParamSpec lowGain()                        { return linear ("lowgain", "Low Gain", Unit::decibel, -12, 12, 0); }
inline ParamSpec outLowCut()                      { return logParam ("lowcut", "Low Cut", Unit::hertz, 20, 2000, 20); }
inline ParamSpec outHighCut()                     { return logParam ("highcut", "High Cut", Unit::hertz, 500, 20000, 12000); }
inline ParamSpec levelDb()                        { return linear ("level", "Level", Unit::decibel, -60, 6, 0); }
inline ParamSpec trails (bool on = true)          { return choices ("trails", "Trails", { "Off", "On" }, on ? 1 : 0); }
inline ParamSpec infinite()                       { return choices ("hold", "Infinite", { "Off", "On" }, 0); }
inline ParamSpec toneKnob (float def)             { return linear ("tone", "Tone", Unit::none, 0, 10, def); }
inline ParamSpec ten (const char* id, const char* name, float def) { return linear (id, name, Unit::none, 0, 10, def); }
inline ParamSpec percent (const char* id, const char* name, float def) { return linear (id, name, Unit::percent, 0, 100, def); }

// What follows the knobs of the first page on every block with a StudioSection.
inline void studioRest (std::vector<ParamSpec>& p)
{
    p.push_back (logParam ("lowcut", "Low Cut", Unit::hertz, 20, 20000, 20));
    p.push_back (logParam ("highcut", "High Cut", Unit::hertz, 20, 20000, 20000));
    p.push_back (linear ("lowdamp", "Low Damp", Unit::none, -50, 50, 0));
    p.push_back (linear ("highdamp", "High Damp", Unit::none, -50, 50, 0));
    p.push_back (percent ("ducksens", "Duck Sens", 50));
    p.push_back (percent ("duckpre", "Duck Pre", 0));
    p.push_back (percent ("duckpost", "Duck Post", 0));
    p.push_back (percent ("direct", "Direct Level", 100));
    p.push_back (choices ("carryover", "Carryover", { "Off", "On" }, 1));
}
} // namespace knob

class StudioSection
{
public:
    struct Ids { int tone, predelay, first; };            // `first`: Low Cut, the other eight follow
    static constexpr int lowcut = 0, highcut = 1, lowdamp = 2, highdamp = 3, sens = 4, pre = 5, post = 6, direct = 7, carry = 8; // after `first`

    void prepare (double fs, double longestMs = 200.0)
    {
        low_.prepare (fs); high_.prepare (fs); tilt_.prepare (fs); delay_.prepare (fs, longestMs);
        ducker_.prepare (fs, 5.0, 180.0); pre_.prepare (fs, 25.0); post_.prepare (fs, 25.0);
        clear();
    }
    void clear() noexcept { low_.clear(); high_.clear(); tilt_.clear(); delay_.clear(); ducker_.clear(); before_.snap (1.0); after_.snap (1.0); }
    void set (const ReverbBlock& b, const Ids& id, bool now) noexcept
    {
        const auto v = [&] (int rest) { return b.value (id.first + rest); };
        low_.set (v (lowcut), ! b.atMin (id.first + lowcut), now);
        high_.set (v (highcut), ! b.atMax (id.first + highcut), now);
        tilt_.set (6.0 / 50.0 * b.value (id.tone), now);
        delay_.set (b.value (id.predelay), now);
        ducker_.threshold (-10.0 - 0.5 * v (sens));
        pre_.set (0.3 * v (pre)); post_.set (0.3 * v (post)); if (now) { pre_.snap(); post_.snap(); }
    }
    void tick() noexcept
    {
        low_.tick(); high_.tick(); tilt_.tick(); ducker_.tick(); pre_.tick(); post_.tick();
        // The ducker has its own time constants, so its gain is passed on as it is.
        before_.set (ducker_.gain (pre_.end())); before_.tick(); after_.set (ducker_.gain (post_.end())); after_.tick();
    }
    void in (const float* l, const float* r, float* xl, float* xr, int n) noexcept
    {
        ducker_.listen (l, r, n);
        for (int i = 0; i < n; ++i) { xl[i] = l[i]; xr[i] = r[i]; }
        low_.process (xl, xr, n); high_.process (xl, xr, n);
        delay_.process (xl, xr, n);
        for (int i = 0; i < n; ++i) { const float g = before_.next(); xl[i] *= g; xr[i] *= g; }
    }
    void out (float* l, float* r, int n) noexcept
    {
        tilt_.process (l, r, n);
        for (int i = 0; i < n; ++i) { const float g = after_.next(); l[i] *= g; r[i] *= g; }
    }
    // The two damping knobs halve and double how long an end of the spectrum lasts.
    static double damped (double ratio, double knob) noexcept { return ratio * std::exp2 (-knob / 50.0); }

private:
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    Tilt tilt_;
    PreDelay delay_;
    Ducker ducker_;
    Glide before_, after_;                                 // not prepared: they follow at once, over one grid step
    Glide pre_, post_;                                     // depths in dB
};

class LineSection
{
public:
    struct Ids { int predelay, lowcut, highcut; };        // predelay below 0: none

    void prepare (double fs, double longestMs = 250.0) { delay_.prepare (fs, longestMs); low_.prepare (fs); high_.prepare (fs); clear(); }
    void clear() noexcept { delay_.clear(); low_.clear(); high_.clear(); }
    void set (const ReverbBlock& b, const Ids& id, bool now) noexcept
    {
        if (id.predelay >= 0) delay_.set (b.value (id.predelay), now);
        low_.set (b.value (id.lowcut), ! b.atMin (id.lowcut), now);
        high_.set (b.value (id.highcut), ! b.atMax (id.highcut), now);
    }
    void wait (double ms, bool now) noexcept { delay_.set (ms, now); }   // for blocks that work out the pre-delay themselves
    static double gain (double db) noexcept { return db <= -59.9 ? 0.0 : dsp::dbToGain (db); }
    void tick() noexcept { low_.tick(); high_.tick(); }
    void in (const float* l, const float* r, float* xl, float* xr, int n) noexcept
    {
        for (int i = 0; i < n; ++i) { xl[i] = l[i]; xr[i] = r[i]; }
        delay_.process (xl, xr, n);
    }
    void out (float* l, float* r, int n) noexcept { low_.process (l, r, n); high_.process (l, r, n); }
private:
    PreDelay delay_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
};

// Cut knobs from 0 (open) to 10. Low Cut goes up to 600 Hz, High Cut down to 1.5 kHz.
class BassSection
{
public:
    void prepare (double fs) { low_.prepare (fs); high_.prepare (fs); clear(); }
    void clear() noexcept    { low_.clear(); high_.clear(); }
    void set (double lowKnob, double highKnob, bool now) noexcept
    {
        low_.set (25.0 * std::pow (24.0, 0.1 * lowKnob), lowKnob > 1.0e-3, now);
        high_.set (18000.0 * std::pow (1.0 / 12.0, 0.1 * highKnob), highKnob > 1.0e-3, now);
    }
    void tick() noexcept     { low_.tick(); high_.tick(); }
    void in (const float* l, const float* r, float* xl, float* xr, int n) noexcept
    {
        for (int i = 0; i < n; ++i) { xl[i] = l[i]; xr[i] = r[i]; }
        low_.process (xl, xr, n); high_.process (xl, xr, n);
    }
private:
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
};

// Low Gain in dB as a factor for how long the bass lasts, against the listed ratio.
// Below 0 the scale is a little steeper: a decibel there has to show in a band that
// still lies partly on the slope of the filter.
inline double bassRatio (double listed, double db) noexcept { return listed * std::exp2 (db / (db < 0.0 ? 3.8 : 6.0)); }

// The Tone knob from 0 to 10 of the plain blocks: how long the treble lasts, 0.25 to
// 1.6 times the listed ratio with 1 at the centre.
inline double trebleRatio (double listed, double knob) noexcept
{
    const double x = 0.1 * knob;
    return listed * (x <= 0.5 ? std::pow (4.0, 2.0 * x - 1.0) : std::pow (1.6, 2.0 * x - 1.0));
}

// The Damping knob from 0 to 10 as a corner: the listed one at the centre.
inline double dampingCorner (double knob, double top, double listed, double bottom) noexcept
{
    const double x = 0.2 * knob - 1.0;
    return listed * (x <= 0.0 ? std::pow (top / listed, -x) : std::pow (bottom / listed, x));
}

// A row of all-passes in front of a tank delays the start of its decay. With a short
// decay the row has to shrink more than the tank, or the end is never reached in time.
inline double rowSize (double tank, double decay) noexcept { return tank * std::min (1.0, std::sqrt (decay / 1.5)); }

// Longer tails hold more energy. Half of that is taken back, so that turning up the
// decay does not turn up the reverb as much.
inline double evened (double decay, double usual) noexcept { return std::pow (usual / std::clamp (decay, 0.05, 60.0), 0.25); }
} // namespace mr::reverb
