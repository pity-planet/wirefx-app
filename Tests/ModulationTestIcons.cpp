// The well-known modulation pedals of registerIcons.cpp: the contract every block keeps, every
// dial and switch thrown while it plays, and for each one what is published or follows from its
// parts: speeds, delays, notches, what its jacks carry.
#include "ModulationTestTools.h"

#include <limits>

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;
struct Row { const char* id; const char* name; bool circuit; const char* dials; const char* noteDial; const char* prepare; };
const Row kRows[] {
    { "tide-chorus",          "Tide Chorus",          true,  "rate depth mix level spread note", "note", "" },
    { "apricot-phaser",       "Apricot Phaser",       true,  "speed mix level spread note", "note", "" },
    { "tangerine-phaser",     "Tangerine Phaser",     true,  "speed intensity mix level spread note", "note", "" },
    { "shingle-phaser",       "Shingle Phaser",       true,  "rate feedback manual sweep mix level spread note", "note", "" },
    { "single-tower-phaser",  "Single Tower Phaser",  true,  "rate depth feedback mix level spread note", "note", "" },
    { "three-speed-phaser",   "Three Speed Phaser",   true,  "speed depth mix level spread note", "note", "" },
    { "clover-phaser",        "Clover Phaser",        true,  "rate depth res mix level spread note", "note", "" },
    { "marina-chorus",        "Marina Chorus",        false, "rate depth mode output mix level spread note", "note", "" },
    { "second-self-chorus",   "Second Self Chorus",   true,  "blend rate depth edge mix level spread note", "note", "" },
    { "four-way-chorus",      "Four Way Chorus",      true,  "rate width tune feedback mode blend mix level spread note", "note", "mode=1" },
    { "skerry-chorus",        "Skerry Chorus",        false, "speed width intensity gain mode output mix level spread note", "note", "" },
    { "cornflower-chorus",    "Cornflower Chorus",    true,  "speed width output mix level spread note", "note", "width=10" },
    { "mustard-flanger",      "Mustard Flanger",      true,  "speed regen width delay mix level spread note", "note", "" },
    { "walnut-phaser",        "Walnut Phaser",        false, "amount sweep rate resonance stages range drive level output mix spread note", "note", "" },
    { "crossed-lamps-phaser", "Crossed Lamps Phaser", false, "blend colour high low rate1 rate2 second mode level spread note note2", "note", "second=0" },
    { "porchlight-tremolo",   "Porchlight Tremolo",   true,  "speed depth mix level spread note", "note", "" },
    { "lighthouse-tremolo",   "Lighthouse Tremolo",   false, "speed amount volume wave range mix spread note", "note", "" },
    { "tradewind-tremolo",    "Tradewind Tremolo",    false, "speed space depth level attack wave divide mix trim spread note", "note", "" },
    { "undertow-chorus",      "Undertow Chorus",      false, "rate depth lag blend shape level spread note", "note", "" },
    { "rotary-stage",         "Stage Rotary",         false, "speed fast balance drive low high slow acceleration mode level", "", "" },
    { "rotary-four",          "Four Sound Rotary",    false, "speed mode rise balance overdrive slow fast effect direct", "", "" },
    { "eleven-shores",        "Eleven Shores",        false, "program rate depth blend variable volume divide ramp feedback software", "", "" },
};

// Period of whatever a block does to a tone, between 0.7 and 1.4 times the guess.
double repeatHz (Unit& u, double guess, double toneHz = 700.0)
{
    u.settle();
    const Track t = follow (u.run (sine ((int) ((2.0 + 2.6 / guess) * kRate), kRate, toneHz, 0.05)).l, kRate, toneHz, 2, 48, (int) (2.0 * kRate));
    const auto& y = t.v;
    const int lo = (int) (0.7e3 / guess), hi = (int) (1.4e3 / guess), n = (int) (1.1e3 / guess);
    double best = 1.0e30; int at = 1; std::vector<double> miss;
    for (int lag = lo; lag <= hi; ++lag) { double e = 0.0; for (int i = 0; i < n && i + lag < (int) y.size(); ++i) e += std::norm (y[(size_t) i] - y[(size_t) (i + lag)]); miss.push_back (e); if (e < best) { best = e; at = lag; } }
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
void prepare (Unit& u, const std::string& pairs) { std::istringstream s (pairs); for (std::string w; s >> w;) u.set (w.substr (0, w.find ('=')), std::stod (w.substr (w.find ('=') + 1))); }

void contract (const Row& row)
{
    const std::string name = row.id;
    Unit u (name);
    const auto& info = u.info();
    std::string ids; for (const auto& p : info.params) ids += (ids.empty() ? "" : " ") + p.id;
    yes (name + ": its own dials in their order, ours at the end", ids == row.dials);
    yes (name + ": name, reference, note and method", info.name == row.name && ! info.reference.empty() && ! info.note.empty() && (info.method == mr::Method::circuit) == row.circuit);
    if (*row.noteDial != 0)
    {
        prepare (u, row.prepare);
        u.set (row.noteDial, 10).tempo (120.0, true);
        within (name + ": sweep on quarter notes at 120 bpm, Hz", repeatHz (u, 2.0), 2.0, 1.0);
    }
    Unit a (name), b (name, kRate, 480);
    const Signal l = noise (24000, 0.2, 3), r = noise (24000, 0.2, 4);
    a.settle(); b.settle();
    const Stereo first = a.run (l, r), other = b.run (l, r);
    a.settle();
    between (name + ": repeats after reset(), dB", difference (first, a.run (l, r)), -400.0, -120.0);
    between (name + ": blocks of 64 against 480, dB", difference (first, other), -400.0, -100.0);
    a.settle();
    between (name + ": nothing left after reset(), dBFS", db (peak (a.run (Signal (4800)).l)), -400.0, -50.0);

    Unit c (name), d (name);
    c.settle(); d.settle();
    const Stereo joined = c.run (l);
    Signal nudged = l; nudged[0] += 1.0e-6f;
    const Stereo split = d.run (l, nudged);
    double worst = 0.0; for (size_t i = 0; i < l.size(); ++i) worst = std::max (worst, (double) std::abs (joined.l[i] - split.l[i]));
    between (name + ": left alone or with a right side of its own, dB", db (worst), -400.0, -70.0);

    bool ok = true; double loudest = 0.0;
    for (double fs : { 44100.0, 96000.0 })
    {
        Unit e (name, fs, 32);
        for (int round = 0; round < 10; ++round)
        {
            int k = 0;
            for (const auto& p : info.params) { e.fx().setParameter (k, round == 0 ? p.min : (round == 1 ? p.max : ((round * 7919 + k * 104729) % 3 == 0 ? p.min : ((round + k) % 2 == 0 ? p.max : p.def)))); ++k; }
            Signal s (8820); for (size_t i = 0; i < s.size(); ++i) s[i] = (i / 110) % 2 == 0 ? 1.0f : -1.0f;
            const Stereo out = e.run (s);
            ok = ok && finite (out); loudest = std::max (loudest, std::max (peak (out.l), peak (out.r)));
        }
        // Everything up, and the string is damped: nothing goes on by itself.
        Signal quiet (4 * (size_t) fs);
        { int k = 0; for (const auto& p : info.params) { if (p.unit != mr::Unit::choice) e.fx().setParameter (k, p.id == "spread" ? 0.0f : p.max); ++k; } }
        e.run (noise ((int) fs / 2, 0.5)); const Stereo rest = e.run (quiet);
        between (name + text (": at %.0f Hz, all dials up, two seconds after the last note, dBFS", fs), db (peak (rest.l, 2 * (int) fs)), -400.0, -40.0);
    }
    yes (name + ": finite at every end of every dial, 44.1 and 96 kHz", ok);
    between (name + ": loudest output there, dBFS", db (loudest), -20.0, 40.0);
    Signal bad (4800, 0.1f); bad[100] = std::numeric_limits<float>::quiet_NaN();
    a.settle(); a.run (bad);
    yes (name + ": recovers from a NaN at the input", finite (a.run (Signal (4800, 0.1f))));
}

// --- dials and switches thrown under a tone, as in ModulationTestHandling ---------------------
// The click is held against what one hears then: the tone, or the louder one a dial makes of it.
double click (const char* name, const std::string& dial, double from, double to)
{
    Unit u (name);
    u.set (dial, from).settle();
    const Signal in = sine (43200, kRate, 200.0, 0.1);
    const Stereo a = u.run (Signal (in.begin(), in.begin() + 24000));
    u.set (dial, to);
    const Stereo b = u.run (Signal (in.begin() + 24000, in.end()));
    const double heard = std::max (0.1, std::min (std::max (peak (a.l, 12000), peak (a.r, 12000)), std::max (peak (b.l, 9600), peak (b.r, 9600))));
    double worst = 0.0, usual = 0.0;
    for (int side : { 0, 1 })
    {
        mr::dsp::Biquad f[2]; f[0].highpass (kRate, 5000.0, 0.54); f[1].highpass (kRate, 5000.0, 1.31);
        const auto high = [&f] (float x) { return std::abs (f[1].process (f[0].process (x))); };
        int i = 0;
        for (float x : side == 0 ? a.l : a.r) if (const double h = high (x); ++i > 12000) usual = std::max (usual, h);
        for (float x : side == 0 ? b.l : b.r) { const double h = high (x); if (++i <= 28800) worst = std::max (worst, h); else if (i > 33600) usual = std::max (usual, h); }
    }
    return worst > 2.0 * usual ? db (worst / heard) : -200.0;
}
void handling (const char* name)
{
    Unit any (name);
    double worst = -400.0; std::string which; int tried = 0;
    for (const auto& p : any.info().params)
    {
        std::vector<double> others;
        if (p.unit == mr::Unit::choice) { for (float v = p.min; v <= p.max && others.size() < 4; v += 1.0f) if (v != p.def) others.push_back (v); }
        else for (float v : { p.min, p.max }) if (v != p.def) others.push_back (v);
        for (double v : others) for (bool back : { false, true })
        {
            const double c = click (name, p.id, back ? v : p.def, back ? p.def : v);
            ++tried; if (c > worst) { worst = c; which = p.id + text (" from %g to %g", back ? v : p.def, back ? p.def : v); }
        }
    }
    between (std::string (name) + text (": %.0f sudden changes, loudest click in dB, ", tried) + which, worst, -400.0, -45.0);
}

// --- looking into a sweep ------------------------------------------------------------------------
// What a small impulse makes `seconds` into the sweep: short against it, so it stands still.
Signal pulse (Unit& u, double seconds, int length = 4096, bool right = false)
{
    u.settle();
    const int at = (int) (seconds * kRate);
    Signal in ((size_t) (at + length)); in[(size_t) at] = 0.05f;
    const Stereo hit = u.run (in); u.settle(); const Stereo idle = u.run (Signal (in.size()));       // less the hiss of the delay line
    Signal out ((size_t) length); const auto& y = right ? hit.r : hit.l; const auto& z = right ? idle.r : idle.l;
    for (int i = 0; i < length; ++i) out[(size_t) i] = y[(size_t) (at + i)] - z[(size_t) (at + i)];
    return out;
}
double arrival (Unit& u, double seconds) // milliseconds to the highest point
{
    const Signal y = pulse (u, seconds); size_t top = 0;
    for (size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > std::abs (y[top])) top = i;
    return 1000.0 * (double) top / kRate;
}
struct Range { double low, high; };
Range arrivals (Unit& u, double period, int steps = 24) { Range r { 1.0e9, 0.0 }; for (int i = 0; i < steps; ++i) { const double d = arrival (u, 0.3 + period * i / steps); r.low = std::min (r.low, d); r.high = std::max (r.high, d); } return r; }
std::vector<double> spectrum (const Signal& y, double low, double high, int points)
{
    std::vector<double> s; for (int k = 0; k < points; ++k) { const double hz = low * std::pow (high / low, (double) k / (points - 1)); Complex sum = 0.0; for (size_t i = 0; i < y.size(); ++i) sum += (double) y[i] * std::polar (1.0, -2.0 * kPi * hz * (double) i / kRate); s.push_back (db (std::abs (sum) / 0.05)); }
    return s;
}
// Dips at least `deep` dB below the hills on both sides, between two frequencies; where they are.
std::vector<double> dips (Unit& u, double seconds, double deep = 6.0, double low = 40.0, double high = 20000.0)
{
    constexpr int kPoints = 700;
    const auto s = spectrum (pulse (u, seconds, 8192), low, high, kPoints); std::vector<double> found; double hill = s[0]; double pit = 1.0e9; int where = 0;
    for (int k = 1; k < kPoints; ++k)
    {
        if (s[(size_t) k] < pit) { pit = s[(size_t) k]; where = k; }
        if (pit > hill - deep) { if (s[(size_t) k] > hill) { hill = s[(size_t) k]; } pit = std::min (pit, s[(size_t) k]); if (s[(size_t) k] >= hill) pit = s[(size_t) k]; }
        else if (s[(size_t) k] > pit + deep) { found.push_back (low * std::pow (high / low, (double) where / (kPoints - 1))); hill = s[(size_t) k]; pit = hill; }
    }
    return found;
}
double level (Unit& u, double hz, double amp, bool right = false) { return db (std::abs (response (u, hz, amp, 0.5, right))); }

void facts()
{
    // Small Clone: oscillator and clock worked out from the parts, treble lift and cut cancel.
    { Unit u ("tide-chorus"); u.set ("rate", 0); within ("tide-chorus: slowest sweep from 1.047M and 2.2 uF, Hz", repeatHz (u, 0.42), 0.422, 3.0); u.set ("rate", 10); within ("tide-chorus: fastest, Hz", repeatHz (u, 9.4), 9.4, 3.0); }
    { Unit u ("tide-chorus"); u.set ("mix", 100).set ("rate", 0); const Range r = arrivals (u, 2.37); near ("tide-chorus: shortest delay, Depth High, ms", r.low, 8.75, 0.5); near ("tide-chorus: longest, ms", r.high, 13.2, 0.6);
      u.set ("depth", 0); const Range q = arrivals (u, 2.37, 12); near ("tide-chorus: Depth Low moves it by, ms", q.high - q.low, 1.0, 0.4); }
    { Unit u ("tide-chorus"); u.set ("mix", 0).set ("level", 0);
      const Nodal n ("V in\nC in a 33n\nR a 0 220k\nO a m o\nR m o 33k\nR m g 6.8k\nC g 0 10n\nR o x 22k\nR x w 20k\nR w 0 220k\nR w s 1\nC s 0 1u\nR x v 10k\nR v z 33k\nR v q 6.8k\nC q z 10n\nO 0 v z\nR z r 1k\nC r t 1u\nR t 0 100k");
      for (double hz : { 100.0, 1000.0, 5000.0 }) near (text ("tide-chorus: dry path against its netlist at %.0f Hz, dB", hz), level (u, hz, 1.0e-3), n.gain (hz, "t"), 0.25); }
    // Phase 45: one notch, speeds of 7.5k and 507.5k with 10 uF.
    { Unit u ("apricot-phaser"); u.set ("speed", 0); within ("apricot-phaser: slowest sweep, Hz", repeatHz (u, 0.142), 0.1421, 3.0); u.set ("speed", 5); near ("apricot-phaser: notches", (double) dips (u, 0.7).size(), 1.0, 0.0); }
    // Phase 100: ten stages give five, the still ones keep some of them where they are.
    { Unit u ("tangerine-phaser"); u.set ("intensity", 2).set ("speed", 0); near ("tangerine-phaser: notches of ten stages", (double) dips (u, 2.0, 5.0).size(), 5.0, 0.0); within ("tangerine-phaser: slowest sweep, Hz", repeatHz (u, 0.0953), 0.0953, 3.0);
      u.set ("speed", 5); const auto width = [&] (int k) { u.set ("intensity", k); double lo = 1.0e9, hi = 0.0; for (int i = 0; i < 10; ++i) { const auto d = dips (u, 2.0 + 0.22 * i, 5.0); if (d.size() > 1) { lo = std::min (lo, d[1]); hi = std::max (hi, d[1]); } } return hi / lo; };
      const double narrow = width (0), wide = width (2); between ("tangerine-phaser: second notch wanders further in the wide positions, times", std::log (wide) / std::log (narrow), 1.5, 20.0); }
    // Bad Stone: in Manual the servo sets the corners by current, 342 Hz to 15 kHz.
    { Unit u ("shingle-phaser"); u.set ("sweep", 1).set ("feedback", 0).set ("manual", 0); const auto low = dips (u, 0.5, 5.0); u.set ("manual", 10); const auto high = dips (u, 0.5, 5.0); yes ("shingle-phaser: notches in Manual", ! low.empty() && ! high.empty());
      if (! low.empty() && ! high.empty()) { between ("shingle-phaser: first notch, Manual Shift down, Hz", low[0], 60.0, 200.0); between ("shingle-phaser: and up, Hz", high[0], 1000.0, 6000.0); }
      u.set ("sweep", 0).set ("rate", 0); within ("shingle-phaser: slowest sweep, 4.5 times 1 uF and 1.0027M, Hz", repeatHz (u, 0.221), 0.2213, 3.0); u.set ("rate", 9); within ("shingle-phaser: Rate at 9 of 10 is still slow, Hz", repeatHz (u, 2.16), 2.161, 3.0); }
    // Phasor II and PH-1R: half as many notches as stages.
    { Unit u ("single-tower-phaser"); u.set ("feedback", 0).set ("rate", 0).set ("depth", 5); near ("single-tower-phaser: notches of six stages", (double) dips (u, 0.6, 5.0).size(), 3.0, 0.0); u.set ("rate", 10); within ("single-tower-phaser: fastest sweep, Hz", repeatHz (u, 19.7), 19.73, 3.0); }
    { Unit u ("clover-phaser"); u.set ("res", 0).set ("rate", 0); near ("clover-phaser: notches of four stages", (double) dips (u, 2.0, 5.0).size(), 2.0, 0.0); u.set ("rate", 10); within ("clover-phaser: fastest sweep, 4.7k and 15 uF, Hz", repeatHz (u, 14.36), 14.36, 3.0);
      const auto top = [&] (double k) { u.set ("res", k).set ("rate", 0); const auto s = spectrum (pulse (u, 2.0, 8192), 100.0, 15000.0, 400); return *std::max_element (s.begin(), s.end()); }; between ("clover-phaser: Res lifts its peak by, dB", top (10) - top (0), 5.0, 18.0); }
    // PS-1: three speeds, and a capacitor of 220 uF between them.
    { Unit u ("three-speed-phaser"); u.set ("speed", 1); within ("three-speed-phaser: Medium, Hz", repeatHz (u, 0.9), 0.90, 5.0); u.set ("speed", 2); within ("three-speed-phaser: Fast, Hz", repeatHz (u, 6.47), 6.47, 5.0); near ("three-speed-phaser: notches of six stages", (double) dips (u, 0.4, 5.0).size(), 3.0, 1.0);
      u.set ("speed", 1).settle(); u.run (Signal (48000)); u.set ("speed", 2); const auto t = follow (u.run (sine ((int) (4 * kRate), kRate, 700.0, 0.02)).l, kRate, 700.0, 2, 48); std::vector<double> y; for (const auto& v : t.v) y.push_back (std::abs (v));
      const auto crossings = [&y] (size_t from, size_t to) { double m = 0; for (size_t i = from; i < to; ++i) m += y[i] / (double) (to - from); int n = 0; for (size_t i = from + 1; i < to; ++i) n += (y[i - 1] < m) != (y[i] < m); return n; };
      between ("three-speed-phaser: it runs up, crossings in the first half second against a later one", (double) crossings (3000, 3500) / std::max (1, crossings (0, 500)), 1.5, 20.0); }
    // CE-3 and CS-9: what the two jacks carry.
    for (const char* id : { "marina-chorus", "cornflower-chorus", "skerry-chorus" })
    {
        Unit u (id), dry (id); u.set ("output", 1); dry.set ("mix", 0); u.settle(); dry.settle(); const Signal in = noise (48000, 0.05); const Stereo o = u.run (in), d = dry.run (in);
        double e = 0, p = 0; for (size_t i = 12000; i < in.size(); ++i) { e += std::pow (0.5 * (o.l[i] + o.r[i]) - d.l[i], 2.0); p += std::pow ((double) d.l[i], 2.0); }
        between (std::string (id) + ": both sides of Stereo summed leave the dry sound, dB", 10.0 * std::log10 (e / p), -400.0, std::string (id) == "skerry-chorus" ? 60.0 : -18.0);
    }
    { Unit u ("marina-chorus"), dry ("marina-chorus"); u.set ("output", 1).set ("mode", 1); dry.set ("mix", 0); u.settle(); dry.settle(); const Signal in = noise (48000, 0.05); const Stereo o = u.run (in), d = dry.run (in); Stereo a { o.r, o.r }, b { d.l, d.l }; for (auto* c : { &a.l, &a.r, &b.l, &b.r }) c->erase (c->begin(), c->begin() + 12000); between ("marina-chorus: mode II, the right side is dry, dB", difference (a, b), -400.0, -60.0); }
    { Unit u ("cornflower-chorus"); u.set ("speed", 0).set ("width", 10); within ("cornflower-chorus: slowest sweep, Hz", repeatHz (u, 0.32), 0.321, 4.0); u.set ("speed", 10); within ("cornflower-chorus: fastest, Hz", repeatHz (u, 3.56), 3.56, 3.0);
      Unit g ("cornflower-chorus"); g.set ("mix", 100).settle(); g.run (sine (24000, kRate, 400.0, 0.1)); const Stereo o = g.run (Signal (48000)); between ("cornflower-chorus: the gate takes the hiss away in a pause, dB", db (rms (o.l, 24000, 24000) / std::max (1.0e-9, rms (o.l, 1500, 1200))), -400.0, -12.0); }
    // Clone Theory: 43 kHz at rest, 1024 stages.
    { Unit u ("second-self-chorus"); u.set ("mix", 100).set ("depth", 0).set ("blend", 10); near ("second-self-chorus: delay at rest, ms", arrival (u, 0.5), 512.0 / 43.0, 0.4); u.set ("rate", 0).set ("depth", 3); within ("second-self-chorus: slowest sweep, Hz", repeatHz (u, 0.937), 0.937, 3.0); u.set ("rate", 10); within ("second-self-chorus: fastest, Hz", repeatHz (u, 4.61), 4.61, 3.0);
      Unit v ("second-self-chorus"); v.set ("mix", 0).set ("blend", 10); Unit w ("second-self-chorus"); w.set ("mix", 0).set ("blend", 0); between ("second-self-chorus: Vibrato takes the dry sound away, dB", level (v, 500.0, 0.01) - level (w, 500.0, 0.01), -400.0, -25.0);
      const double on = level (w, 5000.0, 0.01); w.set ("edge", 0); between ("second-self-chorus: Edge lifts 5 kHz by, dB", on - level (w, 5000.0, 0.01), 3.0, 8.0); }
    // Polychorus: a third of the stages and a smaller capacitor for the flanger; two modes stand still.
    { Unit u ("four-way-chorus"); u.set ("mix", 100).set ("feedback", 0).set ("width", 0).set ("mode", 1); const double flange = arrival (u, 0.5); u.set ("mode", 2); const double chorus = arrival (u, 0.5); between ("four-way-chorus: delay of the flanger, ms", flange, 0.8, 3.0); within ("four-way-chorus: chorus, ms", chorus, 1000.0 * 768.0 * 2.0 * 209.0e-12 * 6.9 / 100.0e-6 + 0.25, 8.0);
      for (int m : { 0, 3 }) { u.set ("mode", m).set ("width", 10).set ("rate", 8); const Range r = arrivals (u, 1.0, 8); between (text ("four-way-chorus: mode %.0f stands still, ms", m), r.high - r.low, 0.0, 0.05); }
      Unit c ("four-way-chorus"); c.set ("mode", 3).set ("mix", 100).set ("feedback", 0); near ("four-way-chorus: compressor and expander undo each other, 30 dB less in, dB less out", level (c, 440.0, 0.1) - level (c, 440.0, 0.1 / std::pow (10.0, 1.5)), 0.0, 1.0); }
    // SCF: the published 15 ms and 0.1 to 10 Hz.
    { Unit u ("skerry-chorus"); u.set ("mode", 1).set ("width", 10).set ("speed", 0); const Range r = arrivals (u, 10.0, 16); between ("skerry-chorus: longest delay, ms", r.high, 11.0, 15.5); u.set ("speed", 10); within ("skerry-chorus: fastest sweep, Hz", repeatHz (u, 10.0), 10.0, 3.0); }
    // FL-9: 40 to 550 kHz at the ends of Delay Time.
    { Unit u ("mustard-flanger"); u.set ("mix", 100).set ("width", 0).set ("regen", 0).set ("delay", 0); near ("mustard-flanger: Delay Time down, 40 kHz, ms", arrival (u, 0.5), 12.8, 0.3); u.set ("delay", 10); near ("mustard-flanger: and up, 550 kHz, ms", arrival (u, 0.5), 0.93, 0.25); }
    // MF-103: three dips and six.
    { Unit u ("walnut-phaser"); u.set ("resonance", 0).set ("amount", 0).set ("sweep", 5); u.set ("stages", 0); near ("walnut-phaser: dips of six stages", (double) dips (u, 0.3, 5.0).size(), 3.0, 0.0); u.set ("stages", 1); near ("walnut-phaser: dips of twelve", (double) dips (u, 0.3, 5.0).size(), 6.0, 0.0); u.set ("amount", 5).set ("rate", 10); within ("walnut-phaser: end of the slow range, Hz", repeatHz (u, 5.0), 5.0, 3.0); }
    { Unit u ("crossed-lamps-phaser"); u.set ("colour", 0).set ("rate1", 0).set ("second", 0); near ("crossed-lamps-phaser: notches of four stages", (double) dips (u, 0.5, 5.0).size(), 2.0, 0.0); }
    // Tremulator: the loud half is the amplifier of two, the quiet one the cell in full light.
    { Unit u ("porchlight-tremolo"); u.set ("depth", 10).set ("speed", 0); const auto t = follow (u.run (sine ((int) (3 * kRate), kRate, 1000.0, 0.05)).l, kRate, 1000.0, 4, 48, 48000); double lo = 1.0e9, hi = 0.0; for (const auto& v : t.v) { lo = std::min (lo, std::abs (v)); hi = std::max (hi, std::abs (v)); }
      near ("porchlight-tremolo: loud half, dB", db (hi / 0.05), 6.0 - 0.3, 0.6); between ("porchlight-tremolo: quiet half below it, dB", db (hi / lo), 22.0, 34.0); u.set ("speed", 10); within ("porchlight-tremolo: fastest, Hz", repeatHz (u, 19.66), 19.66, 3.0); }
    { Unit u ("lighthouse-tremolo"); u.set ("speed", 8); const double full = repeatHz (u, 0.6 * std::pow (20.0, 0.8)); u.set ("range", 1); near ("lighthouse-tremolo: Half is half the speed", repeatHz (u, 0.5 * full) / full, 0.5, 0.01); }
    { Unit u ("undertow-chorus"); u.set ("depth", 0).set ("blend", 100).set ("lag", 0); near ("undertow-chorus: shortest Lag, ms", arrival (u, 0.5), 2.6, 0.4); u.set ("lag", 10); near ("undertow-chorus: longest, ms", arrival (u, 0.5), 20.1, 0.6); }
    // Ventilator: the printed speeds and times. Its fast 6.5 and 6.8 Hz stand at three quarters of the knob, its slow 0.76 and 0.8 Hz at ten o'clock.
    { Unit u ("rotary-stage"); u.set ("speed", 1).settle(); u.run (Signal (4800)); within ("rotary-stage: horn fast, rpm", u.fx().readout (0), 6.8 * 60, 1.0); within ("rotary-stage: drum fast, rpm", u.fx().readout (1), 6.5 * 60, 1.0);
      u.set ("speed", 0).settle(); u.run (Signal (4800)); within ("rotary-stage: horn slow, rpm", u.fx().readout (0), 0.8 * 60, 2.0); within ("rotary-stage: drum slow, rpm", u.fx().readout (1), 0.76 * 60, 2.0);
      const auto seconds = [&u] (int rotor, double from, double to) { const double goal = from + 0.9 * (to - from); int blocks = 0; while (blocks < 1500 && (to > from ? u.fx().readout (rotor) < goal : u.fx().readout (rotor) > goal)) { u.run (Signal (480)); ++blocks; } return 0.01 * blocks; };
      u.set ("speed", 1); near ("rotary-stage: horn runs up in, s", seconds (0, 48, 408), 1.0, 0.15); near ("rotary-stage: drum in, s", 1.0 + seconds (1, 45.6, 390), 5.5, 0.5); u.run (Signal (480000)); u.set ("speed", 0); near ("rotary-stage: horn slows down in, s", seconds (0, 408, 48), 1.6, 0.2); }
    { Unit u ("rotary-four"); u.set ("speed", 0).settle(); u.run (Signal (4800)); within ("rotary-four: slow, rpm", u.fx().readout (0), 48.0, 1.0); u.set ("effect", 0).set ("direct", 10); near ("rotary-four: Direct Level alone is the guitar, dB", level (u, 1000.0, 0.01), 1.6, 0.2); }
}
} // namespace

int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    if (only != "facts") for (const Row& row : kRows) if (only.empty() || only == row.id) { contract (row); handling (row.id); }
    if (only.empty() || only == "facts") facts();
    return finish();
}
