// A reverb has to be heard as soon as it is added. A plucked phrase goes through every
// block as it comes out of the box; the reverb alone is what is left when the same block
// with its reverb turned down is taken away.
//
//   ReverbTestLoudness            checks, prints failures only
//   ReverbTestLoudness table      one line per block
//   ReverbTestLoudness solve      the setting of the level control that meets the aim
//   ReverbTestLoudness quality    density, resonances, flutter, width, brightness and movement of the tail

#include "ReverbTestTools.h"
#include "../Source/dsp/effects/reverb/Strength.h"

#include <cstring>
#include <map>

using namespace reverbtest;

namespace
{
constexpr double kFs = 48000.0;
constexpr double kPhrase = 4.0, kTotal = 7.5;       // seconds; the last note is damped at kPhrase

// Karplus-Strong notes: a run, two gaps, a chord. -18 dBFS RMS while it plays.
Signal phrase()
{
    Signal x ((size_t) (kTotal * kFs), 0.0);
    struct Note { double at, hz, off; };
    static constexpr Note notes[] { { 0.0, 110.0, 0.55 }, { 0.3, 164.8, 0.85 }, { 0.6, 220.0, 1.0 }, { 1.4, 196.0, 1.75 }, { 1.65, 246.9, 2.0 },
                                    { 2.6, 110.0, 4.0 }, { 2.62, 164.8, 4.0 }, { 2.64, 220.0, 4.0 }, { 2.66, 277.2, 4.0 } };
    uint32_t seed = 0x1234567u;
    for (const Note& n : notes)
    {
        const int length = (int) (kFs / n.hz);
        Signal string ((size_t) length);
        double low = 0.0;
        for (double& v : string) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; low += 0.45 * (seed / 2147483648.0 - 1.0 - low); v = low; }
        size_t k = 0; double last = 0.0, g = 1.0;
        for (size_t i = (size_t) (n.at * kFs); i < x.size(); ++i)
        {
            const double t = (double) i / kFs;
            if (t > n.off) g *= 0.9985;                 // the hand comes down
            const double v = string[k]; string[k] = 0.996 * (0.6 * v + 0.4 * last); last = v; k = (k + 1) % string.size();
            x[i] += g * v;
        }
    }
    // Picks are rounded off as a hand and a pickup do it: the peaks end near -5 dBFS.
    for (int round = 0; round < 3; ++round)
    {
        double p = 0.0; for (size_t i = 0; i < (size_t) (kPhrase * kFs); ++i) p += x[i] * x[i];
        const double k = fromDb (-18.0) / std::sqrt (p / (kPhrase * kFs));
        for (size_t i = 0; i < x.size(); ++i) x[i] = (double) i / kFs > kPhrase + 0.1 ? 0.0 : (round < 2 ? 0.5 * std::tanh (2.0 * k * x[i]) : k * x[i]);
    }
    return x;
}

// The weighting of ITU-R BS.1770: a shelf for the head and a cut below 38 Hz.
Signal weighted (const Signal& x)
{
    struct Q { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0; double run (double v) { const double y = b0 * v + z1; z1 = b1 * v - a1 * y + z2; z2 = b2 * v - a2 * y; return y; } };
    Q a { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 }, b { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
    Signal y; y.reserve (x.size());
    for (double v : x) y.push_back (b.run (a.run (v)));
    return y;
}
double power (const Signal& s, double from, double to)
{
    double p = 0.0; const auto a = (size_t) (from * kFs), b = std::min (s.size(), (size_t) (to * kFs));
    for (size_t i = a; i < b; ++i) p += s[i] * s[i];
    return p / (double) std::max<size_t> (1, b - a);
}

struct Report { double wet, half, late, width, all, peak; };
struct Result { std::string id; double top; Report now; };

// The controls that carry the reverb's level, and what silences it.
std::vector<std::string> levelOf (const Unit& u)
{
    if (u.find ("mixer") >= 0) return { "mixer" };
    if (u.find ("wet") >= 0) return { "wet" };
    if (u.find ("mix") >= 0) return { "mix" };
    if (u.find ("level1") >= 0 && u.find ("level2") >= 0 && u.find ("level") < 0) return { "level1", "level2" };
    return { "level" };
}

Report measure (Unit& u, const Signal& x, const Pair& without)
{
    const Pair with = u.reset().run (x);
    Pair wet = with;
    for (size_t i = 0; i < x.size(); ++i) { wet.l[i] -= without.l[i]; wet.r[i] -= without.r[i]; }
    const Signal d = weighted (x), l = weighted (wet.l), r = weighted (wet.r), al = weighted (with.l), ar = weighted (with.r);
    Signal mid (l.size()), side (l.size());
    for (size_t i = 0; i < l.size(); ++i) { mid[i] = 0.5 * (l[i] + r[i]); side[i] = 0.5 * (l[i] - r[i]); }
    const double dry = 2.0 * power (d, 0, kPhrase);
    const auto both = [&] (const Signal& p, const Signal& q, double a, double b) { return powerDb ((power (p, a, b) + power (q, a, b)) / dry); };
    Report o;
    o.wet = both (l, r, 0, kPhrase + 0.1);
    o.half = both (l, r, kPhrase + 0.4, kPhrase + 0.6); o.late = both (l, r, kPhrase + 1.4, kPhrase + 1.6);
    o.width = powerDb (power (side, kPhrase + 0.15, kPhrase + 0.6) / power (mid, kPhrase + 0.15, kPhrase + 0.6));
    o.all = both (al, ar, 0, kPhrase + 0.1);
    o.peak = 0.0; for (size_t i = 0; i < x.size(); ++i) o.peak = std::max ({ o.peak, std::abs (with.l[i]), std::abs (with.r[i]) });
    return o;
}

// How loud the reverb alone is meant to be, by what the block is.
double aim (const std::string& id)
{
    static const std::map<std::string, double> special {
        { "open-hall", -4.5 }, { "mellow-hall", -4.5 }, { "motion-hall", -4.5 }, { "big-space", -4.5 }, { "long-space", -4.5 }, { "swirl-hall", -4.5 }, { "orbit-hall", -4 }, { "marble-hall", -4.5 },
        { "two-spaces", -5 }, { "repeat-haze", -4.5 }, { "sky-wash", -2.5 }, { "deep-cavern", -4 }, { "slow-bloom", -2.5 }, { "glint-bloom", -2.5 }, { "grain-pad", -2.5 }, { "shaped-tail", -3.5 },
        { "twin-voice", -3.5 }, { "halo", -3 }, { "interval-tank", -3 }, { "octave-haze", -3 }, { "overtone", -3.5 }, { "event-horizon", -1.5 }, { "off-mic", -4.5 }, { "echo-chamber", -4 }, { "combo-spring", -3.5 }, { "brown-tank", -3.2 },
        { "scatter-cave", -2 }, { "cumulus", -2 }, { "vowel-choir", -2.5 }, { "vast-nave", -2.5 }, { "night-drift", -2.5 }, { "gated-burst", -3 }, { "torn-hall", -3 } };
    const auto i = special.find (id.substr (7));
    return i == special.end() ? -6.0 : i->second;
}
} // namespace

// What makes a tail thin, metallic, fluttering, narrow, dull or lifeless, in one line.
void quality (const std::string& id)
{
    Unit u (id, kFs, 512);
    u.wet();
    if (u.find ("predelay") >= 0) for (const auto& p : u.info().params) if (p.id == "predelay") u.set ("predelay", p.min);
    const Pair h = u.impulse (3.0);
    const Flat f = flatness (h.l, kFs, 0.25, 0.5);
    // Flutter: how much the level of the tail, smoothed over 4 ms, repeats itself 25 to 200 ms later.
    Signal level; double s = 0.0, trend = 0.0;
    for (size_t i = (size_t) (0.08 * kFs); i < (size_t) (0.9 * kFs); ++i)
    {
        s += 0.005 * (h.l[i] * h.l[i] + h.r[i] * h.r[i] - s); trend += 0.0004 * (s - trend);
        if (i % 48 == 0) level.push_back (s / (trend + 1.0e-20) - 1.0);
    }
    double most = 0.0, own = 1.0e-20; for (double v : level) own += v * v;
    for (size_t lag = 25; lag < 200; ++lag) { double c = 0.0; for (size_t i = lag; i < level.size(); ++i) c += level[i] * level[i - lag]; most = std::max (most, c / own); }
    const auto band = [&] (double hz) { return energy (octave (h.l, kFs, hz), kFs, 0.1, 0.5) + energy (octave (h.r, kFs, hz), kFs, 0.1, 0.5); };
    // A tone that has stopped: how far the tail spreads around it.
    const Pair tone = u.reset().run (sine (3.0, kFs, 1000.0, 0.1, 1.5));
    const double ms = dense (h.l, kFs);
    std::printf ("%-24s %6.0f %7.1f %6.1f %7.2f %7.2f %7.1f %8.2f\n", id.c_str(), ms > 9999 ? -1 : ms, f.spread, f.peak, most, std::abs (correlation (h, 0.1, 0.6)), powerDb (band (4000) / band (1000)), lineWidth (tone, 1.55, 32768, 1000.0, 40.0));
    std::fflush (stdout);
}

// Every control at both ends, one after the other and all together, with loud noise: finite
// and bounded. And what the block costs on this machine, in percent of one core.
void ends (const std::string& id)
{
    Unit u (id, kFs, 512);
    Signal x ((size_t) (0.7 * kFs)); uint32_t seed = 99u; for (double& v : x) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; v = 0.5 * (seed / 2147483648.0 - 1.0); }
    double worst = 0.0; bool finite = true;
    const auto listen = [&] { const Pair p = u.run (x); for (size_t i = 0; i < p.size(); ++i) { finite = finite && std::isfinite (p.l[i]) && std::isfinite (p.r[i]); worst = std::max ({ worst, std::abs (p.l[i]), std::abs (p.r[i]) }); } };
    const auto& params = u.info().params;
    for (const auto& p : params) { for (double v : { p.min, p.max }) { u.set (p.id, v); listen(); } u.set (p.id, p.def); }
    for (int all = 0; all < 2; ++all) { for (const auto& p : params) u.set (p.id, all ? p.max : p.min); for (int k = 0; k < 6; ++k) listen(); }
    for (const auto& p : params) u.set (p.id, p.def);
    const auto from = std::chrono::steady_clock::now(); for (int k = 0; k < 6; ++k) u.run (x);
    const double cost = std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count() / (6 * 0.7) * 100.0;
    std::printf ("%-24s %s peak %.2f, %.2f %% of a core\n", id.c_str(), finite && worst < 20.0 ? "ok  " : "FAIL", worst, cost);
}

int main (int argc, char** argv)
{
    if (argc > 2 && std::strcmp (argv[1], "ends") == 0) { for (int k = 2; k < argc; ++k) ends (argv[k]); return 0; }
    if (argc > 1 && std::strcmp (argv[1], "quality") == 0)
    {
        std::printf ("%-24s %6s %7s %6s %7s %7s %7s %8s\n", "block", "dense", "spread", "peak", "flutter", "corr", "4k/1k", "movement");
        for (const std::string& id : reverbtest::all()) if (argc < 3 || id.find (argv[2]) != std::string::npos) quality (id);
        return 0;
    }
    const bool table = argc > 1 && std::strcmp (argv[1], "table") == 0, solve = argc > 1 && std::strcmp (argv[1], "solve") == 0;
    const std::string only = argc > 2 ? argv[2] : "";
    const Signal x = phrase();
    mr::Registry all; mr::registerReverb (all);
    if (! solve) std::printf ("%-24s %7s %7s %7s %7s %7s %6s %7s\n", "block", "reverb", "+0.5 s", "+1.5 s", "width", "overall", "peak", "at top");
    for (const auto& def : all.all())
    {
        const std::string id = def->info.id;
        if (! only.empty() && id.find (only) == std::string::npos) continue;
        if (! table && ! mr::reverb::levelled (id)) continue;
        Unit u (id, kFs, 512);
        const auto knobs = levelOf (u);
        if (u.find (knobs[0]) < 0) continue;                 // no level control under a usual name
        std::vector<double> usual, most;
        for (const auto& k : knobs) { usual.push_back (u.get (k)); for (const auto& p : def->info.params) if (p.id == k) most.push_back (p.max); }
        const auto put = [&] (double part) { for (size_t i = 0; i < knobs.size(); ++i) u.set (knobs[i], part * most[i]); };
        put (0.0);
        const Pair without = u.reset().run (x);
        const auto back = [&] { for (size_t i = 0; i < knobs.size(); ++i) u.set (knobs[i], usual[i]); };
        if (solve)
        {
            double lo = 0.0, hi = knobs[0] == "mix" ? 0.5 : 1.0;
            for (int i = 0; i < 9; ++i) { const double m = 0.5 * (lo + hi); put (m); (measure (u, x, without).wet < aim (id) ? lo : hi) = m; }
            std::printf ("%-24s %s from %g to %.1f\n", id.c_str(), knobs[0].c_str(), usual[0], hi * most[0]); std::fflush (stdout);
            continue;
        }
        back();
        const Report o = measure (u, x, without);
        // The top of the control; a Mix knob goes together with the output level behind it.
        if (knobs[0] == "mix" && u.find ("level") >= 0) for (const auto& p : def->info.params) if (p.id == "level") u.set ("level", p.max);
        put (1.0); Pair silence = without; if (knobs[0] == "mix") for (auto* s : { &silence.l, &silence.r }) for (double& v : *s) v = 0.0;
        const Report top = measure (u, x, silence);
        if (table)
        {
            std::printf ("%-24s %7.1f %7.1f %7.1f %7.1f %7.1f %6.2f %7.1f\n", id.c_str(), o.wet, o.half, o.late, o.width, o.all, o.peak, top.wet); std::fflush (stdout);
            continue;
        }
        const auto check = [&] (const char* what, double v, double lo, double hi)
        {
            ++total; if (std::isfinite (v) && v >= lo && v <= hi) return;
            ++failed; std::printf ("FAIL  %s %s: %.2f, range %.1f .. %.1f\n", id.c_str(), what, v, lo, hi);
        };
        check ("reverb alone dB", o.wet, -7.0, 0.5);
        check ("overall dB", o.all, -3.0, 3.0);
        check ("peak", o.peak, 0.0, 1.0);
        check ("width of the tail dB", o.width, -7.5, 6.0);
        check ("top of the control dB", top.wet, id == "reverb.brown-tank" ? 3.5 : 6.0, 30.0);
    }
    return finish();
}
