// What every modulation block has to do whatever it models: the dials of the
// specification, tempo, repeatable output, silence after reset, one circuit for two
// equal sides, and no harm from any setting.
#include "ModulationTestTools.h"

#include <limits>

using namespace modulationtest;

namespace
{
struct Row { const char* id; const char* name; const char* method; const char* dials; const char* noteDial; double quarter; const char* prepare; };

// Dials in the order of the specification, additions of ours behind the semicolon.
// `prepare` makes the sweep easy to see: name=value pairs.
const Row kRows[] {
    { "compact-chorus",     "Harbour Chorus",         "circuit",     "rate depth blend lowcut level;note", "note", 2.0, "depth=10" },
    { "ensemble-chorus",    "Ensemble Two-Way",       "circuit",     "mode intensity rate depth level input direct output preamp trim tone spread note headroom", "note", 2.0, "" },
    { "tone-chorus",        "Lantern Chorus",         "circuit",     "rate depth tone mix output level spread headroom;note", "note", 2.0, "depth=10" },
    { "pitch-vibrato",      "Heron Vibrato",          "circuit",     "rate depth rise mix trigger level spread headroom;note", "note", 2.0, "depth=10 rise=0 mix=50" },
    { "slate-flanger",      "Slate Flanger",          "circuit",     "manual width speed regen mix level spread headroom;note", "note", 2.0, "" },
    { "long-range-flanger", "Long Range Flanger",     "circuit",     "manual range speed enhance harmonics threshold mix level spread headroom;note", "note", 2.0, "" },
    { "glass-flanger",      "Glass Flanger",          "circuit",     "rate range color matrix volume blend spread headroom;note", "note", 2.0, "" },
    { "battery-flanger",    "Flint Flanger",          "circuit",     "rate range feedback matrix blend lowcut level;note", "note", 2.0, "" },
    { "paired-chorus",      "Paired Current Chorus",  "circuit",     "mode mix output level noise;note", "note", 2.0, "" },
    { "amber-phaser",       "Amber Phaser",           "circuit",     "speed depth mix level spread;note", "note", 2.0, "" },
    { "amber-twin-phaser",  "Amber Twin Phaser",      "circuit",     "speed voice script level mix;note", "note", 2.0, "" },
    { "current-phaser",     "Current Phaser",         "circuit",     "rate color mix level spread;note", "note", 2.0, "" },
    { "lamplight-vibe",     "Lamplight Vibe",         "circuit",     "speed intensity mode volume mix feedback lampbias follow trim spread;note", "note", 2.0, "" },
    { "two-tower-phaser",   "Two Tower Phaser",       "circuit",     "rateA depthA feedbackA depthB feedbackB routing rateB shapeA shapeB sourceB sync pedal mix noteA noteB level", "noteA", 2.0, "" },
    { "swing-phaser",       "Swing Door Phaser",      "behavioural", "speed feedback panspeed output depth mix pandepth level;note", "note", 2.0, "" },
    { "neon-tremolo",       "Neon Tremolo",           "circuit",     "speed intensity level shape follow mix spread;note", "note", 2.0, "" },
    { "valve-bias-tremolo", "Valve Bias Tremolo",     "circuit",     "speed intensity level mode stages trem drive shape follow mix spread;note", "note", 2.0, "" },
    { "square-tremolo",     "Square Deal Tremolo",    "circuit",     "rate wave depth phase level range;note", "note", 2.0, "" },
};

// Period of whatever the block does to a tone, between 0.7 and 1.4 times the guess.
double repeatHz (Unit& u, double guess)
{
    const double fs = 48000.0;
    u.settle();
    const Track t = follow (u.run (sine ((int) ((2.0 + 2.6 / guess) * fs), fs, 700.0, 0.01)).l, fs, 700.0, 2, 48, (int) (2.0 * fs));
    std::vector<Complex> y = t.v;
    const int lo = (int) (0.7e3 / guess), hi = (int) (1.4e3 / guess), n = (int) (1.1e3 / guess);
    double best = 1.0e30, scale = 0.0; int at = 1; std::vector<double> miss;
    for (int i = 1; i < n; ++i) scale += std::norm (y[(size_t) i] - y[(size_t) i - 1]);
    for (int lag = lo; lag <= hi; ++lag) { double e = 0.0; for (int i = 0; i < n && i + lag < (int) y.size(); ++i) e += std::norm (y[(size_t) i] - y[(size_t) (i + lag)]); miss.push_back (e); if (e < best) { best = e; at = lag; } }
    if (scale <= 0.0) return 0.0;
    double lag = at; const size_t k = (size_t) (at - lo);
    if (k > 0 && k + 1 < miss.size()) lag += 0.5 * (miss[k - 1] - miss[k + 1]) / (miss[k - 1] - 2.0 * miss[k] + miss[k + 1]);
    return 1000.0 / lag;
}
double difference (const Stereo& a, const Stereo& b)
{
    double e = 0.0, p = 1.0e-30;
    for (size_t i = 0; i < a.l.size(); ++i) { e += std::pow ((double) a.l[i] - b.l[i], 2.0) + std::pow ((double) a.r[i] - b.r[i], 2.0); p += std::pow ((double) a.l[i], 2.0) + std::pow ((double) a.r[i], 2.0); }
    return 10.0 * std::log10 (e / p + 1.0e-30);
}
bool finite (const Stereo& s) { for (const auto* c : { &s.l, &s.r }) for (float v : *c) if (! std::isfinite (v)) return false; return true; }
} // namespace

int main()
{
    mr::Registry all; mr::registerModulation (all);
    between ("blocks registered, 53 or more", (double) all.all().size(), 53, 1000);
    for (const Row& row : kRows)
    {
        const std::string name = row.id;
        Unit u (name);
        const auto& info = u.info();
        std::string ids, wanted = row.dials;
        for (char& c : wanted) if (c == ';') c = ' ';
        for (const auto& p : info.params) ids += (ids.empty() ? "" : " ") + p.id;
        yes (name + ": dials as specified", ids == wanted);
        yes (name + ": name, reference and method", info.name == row.name && ! info.reference.empty() && ! info.note.empty() && (info.method == mr::Method::circuit) == (std::string (row.method) == "circuit"));

        // A quarter note at 120 bpm is half a second.
        { std::istringstream s (row.prepare); for (std::string w; s >> w;) u.set (w.substr (0, w.find ('=')), std::stod (w.substr (w.find ('=') + 1))); }
        u.set (row.noteDial, 10).tempo (120.0, true);
        within (name + ": sweep on quarter notes at 120 bpm, Hz", repeatHz (u, row.quarter), row.quarter, 1.0);

        // The same again after reset(), and in blocks of another length.
        Unit a (name), b (name, 48000.0, 480);
        const Signal l = noise (24000, 0.2, 3), r = noise (24000, 0.2, 4);
        a.settle(); b.settle();
        const Stereo first = a.run (l, r), other = b.run (l, r);
        a.settle();
        const Stereo again = a.run (l, r);
        between (name + ": repeats after reset(), dB", difference (first, again), -400.0, -120.0);
        between (name + ": blocks of 64 against 480, dB", difference (first, other), -400.0, -100.0);
        // A tremolo that moves the bias of a valve thumps a little by itself, the more the higher its Level comes. What was
        // played before must not be in it: one that never heard a note makes the same.
        a.settle(); Unit never (name); never.settle();
        const Signal quiet = a.run (Signal (4800)).l, untouched = never.run (Signal (4800)).l;
        double left = 0.0; for (size_t i = 0; i < quiet.size(); ++i) left = std::max (left, (double) std::abs (quiet[i] - untouched[i]));
        between (name + ": nothing left after reset(), dBFS", db (left), -400.0, -120.0);
        double own = 0.0; for (const auto& p : info.params) if (p.id == "level" && p.unit == mr::Unit::decibel) own = p.def;
        between (name + ": without input, at Level 0 dB, dBFS", db (peak (quiet)) - own, -500.0, -50.0);

        // Equal sides stay equal, and the shared circuit gives what two would.
        Unit c (name), d (name);
        c.settle(); d.settle();
        const Stereo joined = c.run (l);
        Signal nudged = l; nudged[0] += 1.0e-6f; // enough to keep the sides apart
        const Stereo split = d.run (l, nudged);
        double worst = 0.0; for (size_t i = 0; i < l.size(); ++i) worst = std::max (worst, (double) std::abs (joined.l[i] - split.l[i]));
        between (name + ": left alone or with a right side of its own, dB", db (worst), -400.0, -70.0);

        // Every dial at either end, with a full-scale square wave.
        Unit e (name, 44100.0, 32);
        bool ok = true; double loudest = 0.0;
        for (int round = 0; round < 10; ++round)
        {
            int k = 0;
            for (const auto& p : info.params) { e.fx().setParameter (k, round == 0 ? p.min : (round == 1 ? p.max : ((round * 7919 + k * 104729) % 3 == 0 ? p.min : ((round + k) % 2 == 0 ? p.max : p.def)))); ++k; }
            Signal s (8820); for (size_t i = 0; i < s.size(); ++i) s[i] = (i / 110) % 2 == 0 ? 1.0f : -1.0f;
            const Stereo out = e.run (s);
            ok = ok && finite (out); loudest = std::max (loudest, std::max (peak (out.l), peak (out.r)));
        }
        yes (name + ": finite at every end of every dial", ok);
        between (name + ": loudest output there, dBFS", db (loudest), -20.0, 40.0);
        // Something not finite at the input does not stay inside.
        Signal bad (4800, 0.1f); bad[100] = std::numeric_limits<float>::quiet_NaN();
        e.settle(); e.run (bad);
        yes (name + ": recovers from a NaN at the input", finite (e.run (Signal (4800, 0.1f))));
    }
    return finish();
}
