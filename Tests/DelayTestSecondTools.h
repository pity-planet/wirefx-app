#pragma once
// For the DelayTestSecond programs: the checks every block has to pass, for blocks
// that only sound while a switch is held or whose repeats have another pitch.
#include "DelayTestTools.h"

#include <functional>

namespace delaytest
{
using Setup = std::function<void (Unit&)>;

// One repeat, wet only, nothing moving, no filter; what a block does not have is left out.
inline Unit& single (Unit& u)
{
    return u.maybe ("mix", 100).maybe ("feedback", 0).maybe ("feedback2", 0).maybe ("moddepth", 0).maybe ("movement", 0).maybe ("filter", 0).maybe ("highcut", 20000).maybe ("lowcut", 20).maybe ("duckpre", 0).maybe ("duckpost", 0);
}

struct Health
{
    Setup play = [] (Unit&) {};         // what has to be switched on before the block does anything
    Setup steady = [] (Unit& u) { single (u); }; // a setting that returns a steady tone at its own pitch
    double cpuLimit = 2.0, levelDb = 3.0, silenceDb = -90.0, loud = 8.0, tiltDb = 0.7;
    bool centred = true;
    std::vector<std::string> rough = {};         // controls that bend or roughen the sound by nature
};

// Sharpest edge in a stretch: largest second difference against that of a steady tone of the same peak.
inline double clickiness (const Signal& s, int from, int n, double fs, double hz, double amp)
{
    double most = 0;
    for (int i = from + 2; i < from + n; ++i) most = std::max (most, (double) std::abs (s[(size_t) i] - 2 * s[(size_t) i - 1] + s[(size_t) i - 2]));
    return most / (amp * std::pow (2 * std::sin (kPi * hz / fs), 2));
}

// A digital line: the time moves under a tone, and nothing appears next to the tone but the
// spread of a fade of 40 ms. 60 ms later the new time is reached.
inline void fades (const std::string& id, const Setup& setup)
{
    const double fs = 48000.0;
    Unit u (id); setup (u); u.set ("time", 400).settle();
    const int second = (int) fs;
    Signal l = sine (3 * second, fs, 1000, 0.1), r = l;
    u.run (l.data(), r.data(), second); u.set ("time", 600); u.run (l.data() + second, r.data() + second, 2 * second);
    double other = -300;
    for (double f = 1010; f <= 2000; f += 9.7) other = std::max (other, level (l, (int) (1.05 * fs), 24000, fs, f) - level (l, (int) (1.05 * fs), 24000, fs, 1000));
    between (id + ": 400 to 600 ms under a tone, anything beside it after the fade, dB", other, -400, -50);
    u.settle(); // what is in the line arrives with the new time
    Signal p = pulse (2 * second, 0.2, second / 2), q = p;
    u.set ("time", 400); u.run (p.data(), q.data(), second / 4); u.set ("time", 600); u.run (p.data() + second / 4, q.data() + second / 4, 7 * second / 4);
    near (id + ": and the next pulse comes with the new time, ms", centre (p, second / 2 + 960, second) * 1000 / fs - 500, 600, 1);
}
// Ducking behind the line: 40 dB less while the input is loud, back after it. `ms`: the delay of the setting.
inline void ducksPost (const std::string& id, const Setup& setup, double ms)
{
    const double fs = 48000.0;
    Unit u (id); setup (u);
    const int n = (int) (4 * fs), late = (int) (0.001 * ms * fs);
    auto x = burst (n, fs, 1000, 0.1, 0, late * 3 / 4, 100);
    const auto more = burst (n, fs, 150, 0.25, late, late / 2, 100); // above the threshold of -35 dBFS while the echo comes
    for (size_t i = 0; i < x.size(); ++i) x[i] += more[i];
    const auto wet = [&] (double post) { u.set ("ducksens", 50).set ("duckpost", post).settle(); return u.run (x).l; };
    const auto open = wet (0), shut = wet (100);
    const auto at = [&] (int from, int length) { return level (shut, from, length, fs, 1000) - level (open, from, length, fs, 1000); };
    near (id + ": Duck Post 100 under a loud input, dB", at (late + late / 4, late / 5), -40, 3);
}

inline void health (const std::string& id, const Health& h = {})
{
    std::printf ("--- %s: health\n", id.c_str());
    const double fs = 48000.0;
    const int second = (int) fs;
    Unit u (id, fs);
    const auto& ps = u.info().params;
    h.play (u);

    u.settle();
    const auto quiet = u.quiet (2 * second);
    between (id + ": silence in, dBFS out", db (std::max (peak (quiet.l), peak (quiet.r))), -500, h.silenceDb);
    const auto phrase = noise (second, 0.3, 7), other = noise (second, 0.3, 8);
    u.settle(); const auto first = u.run (phrase, other);
    u.settle(); const auto again = u.run (phrase, other);
    yes (id + ": two runs after reset() are identical", first.l == again.l && first.r == again.r);
    u.settle();
    const auto after = u.quiet (second);
    yes (id + ": reset() forgets", after.l == Signal (quiet.l.begin(), quiet.l.begin() + second) && after.r == Signal (quiet.r.begin(), quiet.r.begin() + second));
    {
        // One host may send whole buffers, another single samples.
        Unit one (id, fs, 1), many (id, fs, 1024);
        for (auto* v : { &one, &many }) { h.play (*v); v->settle(); }
        const auto a = one.run (phrase, other), b = many.run (phrase, other);
        double most = 0;
        for (size_t i = 0; i < a.l.size(); ++i) most = std::max ({ most, (double) std::abs (a.l[i] - b.l[i]), (double) std::abs (a.r[i] - b.r[i]) });
        between (id + ": blocks of 1 against blocks of 1024 samples, largest difference", most, 0, 0);
    }

    Signal notes;
    for (double hz : { 110.0, 164.8, 220.0, 293.7, 196.0, 146.8 }) { const auto p = pluck (second / 2, fs, hz, 0.126 / 0.7); notes.insert (notes.end(), p.begin(), p.end()); }
    const int all = (int) notes.size();
    const auto against = [&] (const Pair& o) { return db (std::sqrt (0.5 * (std::pow (rms (o.l, 0, all), 2) + std::pow (rms (o.r, 0, all), 2))) / rms (notes, 0, all)); };
    u.defaults().settle();
    auto out = u.run (notes);
    if (h.centred) yes (id + ": mono stays in the middle", out.l == out.r);
    between (id + ": default setting against bypass, dB", against (out), -h.levelDb, h.levelDb);
    h.play (u); u.settle();
    out = u.run (notes);
    between (id + ": the same with the block at work, dB", against (out), -6, 6);
    between (id + ": CPU share of one core at 48 kHz, mono, %", cpuPercent (u, notes, notes), 0, h.cpuLimit);

    // The colour of a repeat does not depend on the host's sample rate.
    const auto tilt = [&] (double rate)
    {
        Unit v (id, rate);
        h.play (v); h.steady (v);
        double got[2]; int k = 0;
        for (double hz : { 3000.0, 300.0 })
        {
            v.settle();
            const int n = (int) (1.4 * rate);
            got[k++] = level (v.run (sine (n, rate, hz, 0.01)).l, (int) (0.9 * rate), (int) (0.4 * rate), rate, hz);
        }
        return got[0] - got[1];
    };
    const double here = tilt (fs);
    for (double rate : { 44100.0, 96000.0 }) near (id + ": 3 kHz re 300 Hz of a repeat, " + std::to_string ((int) rate) + " Hz against 48000, dB", tilt (rate), here, h.tiltDb);

    // Without ducking: it would hide what the loop does.
    for (size_t i = 0; i < ps.size(); ++i) u.fx().setParameter ((int) i, ps[i].max);
    u.maybe ("duckpre", 0).maybe ("duckpost", 0).maybe ("ducking", 0).settle();
    double top = 0.0, late = 0.0;
    bool finite = true;
    for (int s = 0; s < 20; ++s)
    {
        const auto in = s < 4 ? noise (second, 0.5, (uint32_t) s + 11) : Signal ((size_t) second);
        const auto o = u.run (in);
        for (const auto* side : { &o.l, &o.r }) for (float x : *side) finite = finite && std::isfinite (x);
        const double p = std::max (peak (o.l), peak (o.r));
        top = std::max (top, p); if (s > 16) late = std::max (late, p);
    }
    yes (id + ": 20 s with every control at its maximum, finite", finite);
    between (id + ": the same, largest peak", top, 0, h.loud);
    between (id + ": the same, last 3 s against the peak", late / std::max (top, 1.0e-9), 0, 1.0001);

    // Knobs turned while it plays: no jump louder than what is played.
    u.defaults(); h.play (u); u.settle();
    Signal l = noise (3 * second, 0.1, 21), r = l;
    for (int i = 0, step = 0; i + 480 <= 3 * second; i += 480, ++step)
    {
        const size_t p = (size_t) step % ps.size();
        const double x = std::fmod (0.31 + 0.618 * step, 1.0);
        if (ps[p].id != "trigger" && ps[p].id != "level" && ps[p].id != "headroom") u.fx().setParameter ((int) p, (float) (ps[p].min + x * (ps[p].max - ps[p].min)));
        u.run (l.data() + i, r.data() + i, 480);
    }
    between (id + ": every control moved a hundred times a second, largest peak", std::max (peak (l), peak (r)), 0, 2.0);

    // Each control moved in big steps under a tone of 200 Hz. What the block makes of the tone may
    // hold a few of its harmonics; a click would bend a hundred times as sharply as the tone.
    double worst = 0; std::string which = "none";
    for (size_t p = 0; p < ps.size(); ++p)
    {
        if (std::find (h.rough.begin(), h.rough.end(), ps[p].id) != h.rough.end()) continue;
        u.defaults(); if (ps[p].id != "trigger") h.play (u);
        u.settle();
        const int n = 6 * second, step = (int) (0.31 * fs);
        l = sine (n, fs, 200, 0.2); r = l;
        for (int i = 0, k = 0; i < n; i += step, ++k)
        {
            const float range = ps[p].max - ps[p].min;
            const bool steps = ! ps[p].choices.empty() || ps[p].unit == mr::Unit::onOff;
            if (k > 3) u.fx().setParameter ((int) p, ps[p].min + (steps ? (float) ((k * 5 + 1) % ((int) range + 1)) : range * (float) std::fmod (0.13 + 0.618 * k, 1.0)));
            u.run (l.data() + i, r.data() + i, std::min (step, n - i));
        }
        for (const auto* s : { &l, &r }) if (const double c = clickiness (*s, 4 * step, n - 4 * step, fs, 200, std::max (0.2, peak (*s))); c > worst) { worst = c; which = ps[p].id; }
    }
    between (id + ": sharpest bend when a control moves (" + which + ")", worst, 0, 45);
}
} // namespace delaytest
