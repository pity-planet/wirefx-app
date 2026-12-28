// The bass, reverse and loop blocks of the tester kit: Deep Pulse, Upper Band, Low Floor, Twin Sub, Four Lines, Held Bass,
// Cross Sweep, Talking Pair, Split Motion, Low Control, Split Grain, Bow In, Back Bloom, Vanish, Two Skies, Long Return,
// Held Air, Four Head Rail and Turned Solo. First what must hold for all of them, then what makes each one what it is.
//   KitEffectsTest            prints failures only
//   KitEffectsTest --all      prints every number
//   KitEffectsTest --table    loudness against bypass, peak and load of the defaults
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Dsp.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using mr::dsp::kPi;
using Signal = std::vector<float>;
using Complex = std::complex<double>;

namespace
{
int failed = 0, total = 0;
bool talk = false;
void between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    if (talk || ! ok) std::printf ("%s  %-86s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
}
void yes (const std::string& name, bool ok) { between (name, ok ? 1 : 0, 1, 1); }

const mr::Registry& all() { static const mr::Registry r = [] { mr::Registry x; mr::registerAll (x); return x; }(); return r; }
constexpr const char* kIds[] { "pitch.deep-pulse", "pitch.upper-band", "pitch.low-floor", "pitch.twin-sub", "pitch.four-lines", "pitch.held-bass", "pitch.four-paths", "filter.cross-sweep", "filter.talking-pair", "filter.split-motion",
                               "dynamics.low-control", "dynamics.split-grain", "dynamics.bow-in", "reverb.back-bloom", "reverb.vanish", "reverb.two-skies", "reverb.long-return", "reverb.held-air", "reverb.flip-anchor", "delay.head-rail", "delay.turned-solo" };

struct Stereo { Signal l, r; };
struct Unit
{
    Unit (const std::string& id, double rate = 48000.0, int block = 64) : def (all().find (id)), fs (rate), size (block)
    {
        if (def == nullptr) { std::printf ("missing: %s\n", id.c_str()); std::exit (1); }
        fx = def->create(); fx->prepare (fs, 2048);
    }
    int index (const std::string& id) const { for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) return (int) i; std::printf ("%s has no %s\n", def->info.id.c_str(), id.c_str()); std::exit (1); }
    Unit& set (const std::string& id, double v) { fx->setParameter (index (id), (float) v); return *this; }
    Unit& settle() { fx->reset(); return *this; }
    // `each` is called before every block with the time in seconds.
    template <typename Fn>
    Stereo run (const Signal& in, Fn&& each)
    {
        Stereo y { in, in };
        for (int i = 0; i < (int) in.size(); i += size)
        {
            each (i / fs);
            mr::Block b; b.left = y.l.data() + i; b.right = y.r.data() + i; b.numSamples = std::min (size, (int) in.size() - i);
            fx->process (b);
        }
        return y;
    }
    Stereo run (const Signal& in) { return run (in, [] (double) {}); }
    const mr::EffectDef* def; double fs; int size; std::unique_ptr<mr::Effect> fx;
};

double db (double x) { return 20.0 * std::log10 (std::max (std::abs (x), 1.0e-12)); }
int at (double s, double fs = 48000.0) { return (int) std::lround (s * fs); }
double rms (const Signal& x, double from, double to, double fs = 48000.0)
{
    double s = 0.0; int n = 0;
    for (int i = std::max (0, at (from, fs)); i < std::min ((int) x.size(), at (to, fs)); ++i, ++n) s += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt (s / std::max (1, n));
}
double peak (const Signal& x, double from = 0.0, double to = 1.0e6) { double m = 0.0; for (int i = std::max (0, at (from)); i < (int) std::min ((double) x.size(), to * 48000.0); ++i) m = std::max (m, (double) std::abs (x[(size_t) i])); return m; }
// Size of a partial, Hann window.
double partial (const Signal& x, double hz, double from, double to, double fs = 48000.0)
{
    Complex s = 0.0; double w = 0.0; const int a = at (from, fs), n = at (to, fs) - a;
    for (int i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / n); s += h * (double) x[(size_t) (a + i)] * std::polar (1.0, -2.0 * kPi * hz * i / fs); w += h; }
    return 2.0 * std::abs (s) / w;
}
// The strongest place within some cents of a frequency.
double tuned (const Signal& x, double hz, double from, double to, double most = 60.0) { double best = 0.0, top = -1.0; for (double c = -most; c <= most; c += 1.0) { const double p = partial (x, hz * std::exp2 (c / 1200.0), from, to); if (p > top) { top = p; best = c; } } return best; }

void pluck (Signal& s, double fs, double hz, double amp, double from, double length, double sustain = 1.0, uint32_t seed = 1)
{
    mr::dsp::Noise noise (seed * 77u + 5u); const int a = at (from, fs), n = std::min (at (length, fs), (int) s.size() - a);
    for (int k = 1; k <= 40 && k * hz < 9000.0; ++k)
    {
        const double g = amp * std::abs (std::sin (kPi * k * 0.23)) / std::pow (k, 1.15), fall = std::exp (-(0.7 + 0.28 * k) / (sustain * fs));
        Complex p = std::polar (g, 1.1 * k); const Complex step = std::polar (fall, 2.0 * kPi * k * hz * std::sqrt (1.0 + 0.00006 * k * k) / fs);
        for (int i = 0; i < n; ++i) { const double edge = std::min (1.0, i / (0.0015 * fs)) * std::min (1.0, (n - i) / (0.008 * fs)); s[(size_t) (a + i)] += (float) (edge * p.imag()); p *= step; }
    }
    for (int i = 0; i < std::min (n, at (0.004, fs)); ++i) s[(size_t) (a + i)] += (float) (0.25 * amp * noise.next() * (1.0 - i / (0.004 * fs)));
}
void level (Signal& x, double wantDb) { const double r = rms (x, 0, x.size() / 48000.0); const float g = (float) (std::pow (10.0, wantDb / 20.0) / r); for (float& v : x) v *= g; }
Signal bassLine (double fs)
{
    Signal s ((size_t) at (6.0, fs), 0.0f); const double notes[] { 41.2, 41.2, 55.0, 61.7, 73.4, 55.0, 30.87, 46.2, 98.0, 82.4, 65.4, 41.2 };
    for (int k = 0; k < 12; ++k) pluck (s, fs, notes[k], 0.3, 0.02 + 0.5 * k, 0.47, 1.0, (uint32_t) k + 1);
    level (s, -18.0); return s;
}
Signal guitarLine (double fs)
{
    Signal s ((size_t) at (6.0, fs), 0.0f); const double notes[] { 110, 164.8, 220, 130.8, 196, 261.6, 146.8, 220, 293.7, 98, 146.8, 246.9 };
    for (int k = 0; k < 12; ++k) pluck (s, fs, notes[k], 0.25, 0.02 + 0.45 * k, k == 11 ? 1.0 : 0.6, 1.2, (uint32_t) k + 31);
    level (s, -18.0); return s;
}
Signal middle (const Stereo& y) { Signal m (y.l.size()); for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (y.l[i] + y.r[i]); return m; }
Signal band (const Signal& x, double low, double high) { mr::dsp::Biquad a, b, c, d; a.highpass (48000.0, low, 0.7071); b.highpass (48000.0, low, 0.7071); c.lowpass (48000.0, high, 0.7071); d.lowpass (48000.0, high, 0.7071); Signal y (x.size()); for (size_t i = 0; i < x.size(); ++i) y[i] = (float) d.process (c.process (b.process (a.process (x[i])))); return y; }
// Loudness the way ITU-R BS.1770 weighs it, without gates.
double loudness (const Stereo& y, double fs)
{
    double sum = 0.0;
    for (const Signal* x : { &y.l, &y.r }) { mr::dsp::Biquad a, b; a.highShelf (fs, 1681.97, 0.7072, 4.0); b.highpass (fs, 38.135, 0.5003); for (float v : *x) { const double w = b.process (a.process (v)); sum += w * w; } }
    return 10.0 * std::log10 (sum / (double) y.l.size() + 1.0e-12);
}

void table()
{
    std::printf ("%-24s %7s %7s %7s %7s %7s %7s\n", "id", "bass", "guitar", "rmsB", "peakB", "peakG", "load %");
    const Signal bass = bassLine (48000.0), guitar = guitarLine (48000.0);
    const double plainB = loudness ({ bass, bass }, 48000.0), plainG = loudness ({ guitar, guitar }, 48000.0);
    for (const char* id : kIds)
    {
        Unit a (id), b (id); a.settle(); b.settle();
        const auto start = std::chrono::steady_clock::now(); const Stereo y = a.run (bass), z = b.run (guitar);
        const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        std::printf ("%-24s %+7.1f %+7.1f %+7.1f %7.1f %7.1f %7.2f\n", id, loudness (y, 48000.0) - plainB, loudness (z, 48000.0) - plainG, db (rms (y.l, 0, 6)) + 18.0, db (peak (y.l)), db (peak (z.l)), 100.0 * took / 12.0);
    }
    std::printf ("bypass peaks %.1f %.1f\n", db (peak (bass)), db (peak (guitar)));
}

// ---- what holds for every block ----------------------------------------------------------
double residual (const Signal& y, const Signal& x) { double e = 0.0, p = 1.0e-20; for (size_t i = 0; i < x.size(); ++i) { const double d = (double) y[i] - x[i]; e += d * d; p += (double) x[i] * x[i]; } return 10.0 * std::log10 (e / p + 1.0e-20); }
bool sound (const Stereo& y, double most) { for (const Signal* s : { &y.l, &y.r }) for (float v : *s) if (! std::isfinite (v) || std::abs (v) > most) return false; return true; }
Signal cut (const Signal& x, double seconds, double fs = 48000.0) { return Signal (x.begin(), x.begin() + at (seconds, fs)); }

// The spectrum of a phrase in eight bands and four steps of its envelope, dB.
std::array<double, 12> colourOf (const Signal& y)
{
    std::array<double, 12> c {};
    for (int k = 0; k < 8; ++k) { mr::dsp::Biquad f, g; const double hz = 35.0 * std::pow (2.0, k * 1.05); f.bandpass (48000.0, hz, 1.2); g.bandpass (48000.0, hz, 1.2); double s = 0.0; for (float v : y) { const double w = g.process (f.process (v)); s += w * w; } c[(size_t) k] = 10.0 * std::log10 (s / (double) y.size() + 1.0e-9); }
    for (int k = 0; k < 4; ++k) c[(size_t) (8 + k)] = db (rms (y, 0.52 + 0.12 * k, 0.64 + 0.12 * k) + 1.0e-4);
    return c;
}
double apart (const std::array<double, 12>& a, const std::array<double, 12>& b) { double d = 0.0; for (size_t k = 0; k < 12; ++k) d += (a[k] - b[k]) * (a[k] - b[k]); return std::sqrt (d / 12.0); }

Signal burst (double seconds, double hz = 196.0, double length = 0.06) { Signal s ((size_t) at (seconds), 0.0f); for (int i = 0; i < at (length); ++i) s[(size_t) (at (0.05) + i)] = (float) (0.4 * std::sin (kPi * i / at (length)) * (std::sin (2.0 * kPi * hz * i / 48000.0) + 0.5 * std::sin (2.0 * kPi * 3.1 * hz * i / 48000.0))); return s; }

// Each new block beside the one in the catalogue that is nearest to it, set as near to it as its controls allow.
void neighbours()
{
    const auto name = [] (const std::string& id) { return id.starts_with ("reverb.") || id.starts_with ("delay."); };   // judged below
    struct Pair { const char* id; const char* other; std::vector<std::pair<const char*, double>> set; };
    const std::vector<Pair> pairs {
        { "pitch.deep-pulse", "pitch.basalt", {} }, { "pitch.upper-band", "pitch.interval-lead", { { "instrument", 1 } } }, { "pitch.low-floor", "pitch.deep-range", {} }, { "pitch.twin-sub", "pitch.stair-sub", { { "oct2", 0 } } }, { "pitch.four-lines", "pitch.stop-sweep", { { "instrument", 1 }, { "pitch", -12 } } },
        { "pitch.held-bass", "pitch.shaped-lead", { { "instrument", 1 }, { "direct", 50 } } }, { "pitch.four-paths", "pitch.trio", { { "instrument", 1 } } }, { "filter.cross-sweep", "filter.env-touch", { { "range", 1 }, { "filter", 0 } } }, { "filter.talking-pair", "filter.vowel-pluck", {} }, { "filter.split-motion", "filter.env-rack", {} },
        { "dynamics.low-control", "dynamics.opto-bass", {} }, { "dynamics.split-grain", "drive.strata", {} }, { "dynamics.bow-in", "dynamics.slow-bow-bass", {} }, { "reverb.back-bloom", "reverb.velvet-blur", { { "fuzzon", 0 }, { "mode", 1 } } }, { "reverb.vanish", "reverb.rack-eight", { { "mode", 4 }, { "blend", 100 } } },
        { "reverb.two-skies", "reverb.twin-reversal", {} }, { "reverb.long-return", "reverb.twin-reversal", { { "program", 3 } } }, { "reverb.held-air", "reverb.held-breath", {} }, { "delay.head-rail", "delay.quartet", {} }, { "delay.turned-solo", "delay.rewind", { { "mix", 100 }, { "feedback", 0 } } } };
    const Signal x = cut (bassLine (48000.0), 3.0);
    for (const auto& p : pairs)
    {
        Unit a (p.id), b (p.other); for (const auto& [what, value] : p.set) b.set (what, value); a.settle(); b.settle(); const Stereo y = a.run (x), z = b.run (x);
        auto c = colourOf (y.l), d = colourOf (z.l); const double level = loudness (y, 48000.0) - loudness (z, 48000.0); for (double& v : d) v += level;
        between (std::string (p.id) + ": distance to " + p.other + " at one loudness, dB", apart (c, d), name (p.id) ? 0.0 : 1.5, 1.0e9);
    }
    // Reverbs and delays differ in time more than in colour: a short stroke, wet only, in steps of 50 ms over three seconds.
    struct Wet { const char* id; const char* mix; const char* other; const char* otherMix; std::vector<std::pair<const char*, double>> set; };
    const std::vector<Wet> wets { { "reverb.back-bloom", "mix", "reverb.velvet-blur", "blend", { { "fuzzon", 0 }, { "mode", 1 } } }, { "reverb.vanish", "", "reverb.rack-eight", "blend", { { "mode", 4 } } }, { "reverb.two-skies", "mix", "reverb.twin-reversal", "mix", {} }, { "reverb.two-skies", "mix", "reverb.twin-reversal", "mix", { { "program", 3 } } },
                                  { "reverb.long-return", "mix", "reverb.twin-reversal", "mix", { { "program", 0 } } }, { "reverb.long-return", "mix", "reverb.two-skies", "mix", {} }, { "delay.head-rail", "mix", "delay.quartet", "", {} }, { "delay.turned-solo", "", "delay.rewind", "mix", { { "feedback", 0 } } } };
    for (const auto& p : wets)
    {
        Unit a (p.id), b (p.other); if (*p.mix != 0) a.set (p.mix, 100); if (*p.otherMix != 0) b.set (p.otherMix, 100); for (const auto& [what, value] : p.set) b.set (what, value); a.settle(); b.settle();
        const Signal s = burst (3.1); const Signal y = a.run (s).l, z = b.run (s).l; const double level = db (rms (y, 0.0, 3.1) / rms (z, 0.0, 3.1)); double d = 0.0;
        for (int k = 0; k < 60; ++k) { const double u = std::max (-75.0, db (rms (y, 0.05 + 0.05 * k, 0.1 + 0.05 * k))), v = std::max (-75.0, db (rms (z, 0.05 + 0.05 * k, 0.1 + 0.05 * k)) + level); d += (u - v) * (u - v); }
        between (std::string (p.id) + ": course of a stroke against " + p.other + ", dB", std::sqrt (d / 60.0), 4.0, 1.0e9);
    }
}

void contract()
{
    const Signal bass = bassLine (48000.0), brief = [] { Signal s ((size_t) at (0.7), 0.0f); pluck (s, 48000.0, 41.2, 0.4, 0.01, 0.3); pluck (s, 48000.0, 98.0, 0.5, 0.31, 0.3); return s; }();
    std::vector<std::array<double, 12>> colours;
    for (const char* id : kIds)
    {
        const std::string name = id;
        Unit u (id); u.settle(); const auto& ps = u.def->info.params;
        yes (name + ": has a reference and a note, at least six controls", (! u.def->info.reference.empty() || name == "reverb.flip-anchor") && u.def->info.note.size() > 60 && ps.size() >= 6);
        const Stereo y = u.run (cut (bass, 3.0));
        between (name + ": default against bypass, dB", residual (y.l, cut (bass, 3.0)), -14.0, 12.0);
        between (name + ": default loudness against bypass, bass, dB", loudness (y, 48000.0) - loudness ({ cut (bass, 3.0), cut (bass, 3.0) }, 48000.0), -6.0, 3.5);
        // Forgets: the same again after a reset.
        u.settle(); const Stereo again = u.run (cut (bass, 3.0));
        yes (name + ": reset forgets", again.l == y.l && again.r == y.r);
        for (int size : { 1, 7, 2048 }) { Unit v (id, 48000.0, size); v.settle(); const Stereo z = v.run (cut (bass, 1.0)); double worst = 0.0; for (size_t i = 0; i < z.l.size(); ++i) worst = std::max (worst, std::abs ((double) z.l[i] - y.l[i])); between (name + ": blocks of " + std::to_string (size) + " samples, largest difference", worst, 0.0, name == "reverb.back-bloom" ? 4.0e-3 : 1.0e-3); }    // its cut falls on the next grid step
        // Every control at both ends, alone and all together.
        bool good = true;
        for (size_t p = 0; p < ps.size() + 1 && good; ++p) for (int end = 0; end < 2 && good; ++end)
        {
            Unit v (id); for (size_t q = 0; q < ps.size(); ++q) if (q == p || p == ps.size()) v.fx->setParameter ((int) q, end != 0 ? ps[q].max : ps[q].min);
            v.settle(); if (! sound (v.run (brief), 40.0)) { good = false; std::printf ("      %s: %s at its %s end\n", id, p < ps.size() ? ps[p].id.c_str() : "everything", end != 0 ? "upper" : "lower"); }
        }
        yes (name + ": finite and bounded with every control at either end", good);
        // Turned at random while it plays.
        {
            Unit v (id); v.settle(); mr::dsp::Noise dice (99); int turns = 0;
            const Stereo z = v.run (bass, [&] (double) { if (++turns % 9 == 0) { const size_t q = (size_t) ((dice.next() * 0.5 + 0.5) * 0.9999 * (double) ps.size()); v.fx->setParameter ((int) q, (float) (ps[q].min + (ps[q].max - ps[q].min) * (0.5 + 0.5 * dice.next()))); } });
            yes (name + ": finite and bounded while everything is turned", sound (z, 24.0));
        }
        for (double fs : { 44100.0, 96000.0, 192000.0 }) { Unit v (id, fs); v.settle(); const Signal x = cut (bassLine (fs), 2.0, fs); const Stereo z = v.run (x); between (name + ": loudness at " + std::to_string ((int) fs) + " Hz against 48000 Hz, dB", loudness (z, fs) - [&] { Unit w (id); w.settle(); return loudness (w.run (cut (bass, 2.0)), 48000.0); }(), -1.5, 1.5); }
        // Nothing sounds by itself, and what was played ends.
        { Unit v (id); v.settle(); const Stereo z = v.run (Signal ((size_t) at (2.0), 0.0f)); between (name + ": silence in, dBFS", db (std::max (peak (z.l), peak (z.r))), -240.0, -110.0); }
        {
            Unit v (id); v.settle(); Signal x = cut (bass, 2.0); const double tail = std::min (12.0, v.fx->tailSeconds()); x.resize (x.size() + (size_t) at (tail + 0.6), 0.0f);
            const Stereo z = v.run (x); between (name + ": after its own tail time, dB against the sound", db (peak (z.l, 2.0 + tail)) - db (peak (z.l, 0.0, 2.0)), -300.0, -50.0);
        }
        // A switch or a knob that jumps under a sounding note: no more treble than before and after.
        {
            Signal x ((size_t) at (1.6)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.2 * std::sin (2.0 * kPi * 82.4 * (double) i / 48000.0) * std::min (1.0, (double) i / 2400.0));
            for (size_t p = 0; p < ps.size(); ++p) for (int end = 0; end < 2; ++end)
            {
                Unit v (id); v.settle(); const float from = ps[p].def, to = end == 0 ? ps[p].min : ps[p].max; if (from == to) continue;
                const Stereo z = v.run (x, [&] (double t) { v.fx->setParameter ((int) p, t >= 1.0 && t < 1.3 ? to : from); });
                mr::dsp::Biquad h, k; h.highpass (48000.0, 9000.0, 0.7); k.highpass (48000.0, 9000.0, 0.7); Signal w (z.l.size()); for (size_t i = 0; i < w.size(); ++i) w[i] = (float) k.process (h.process (z.l[i]));
                const double before = std::max (peak (w, 0.7, 0.99), peak (w, 1.2, 1.29)), now = std::max (peak (w, 0.995, 1.06), peak (w, 1.295, 1.36));
                between (name + ": click of " + ps[p].id + (end == 0 ? " to its start" : " to its end") + ", dBFS above 9 kHz", now > 2.0 * before ? db (now) : -200.0, -240.0, -50.0);
            }
        }
        // Colour and shape of what it makes of a phrase: no two alike.
        const auto c = colourOf (y.l);
        double nearest = 1.0e9; size_t which = 0; for (size_t o = 0; o < colours.size(); ++o) if (const double d = apart (c, colours[o]); d < nearest) { nearest = d; which = o; }
        if (! colours.empty()) between (name + ": distance to the nearest other one (" + kIds[which] + "), dB", nearest, 0.9, 1.0e9);
        colours.push_back (c);
    }
}

Signal note (double hz, double seconds, double amp = 0.3, double sustain = 3.0) { Signal s ((size_t) at (seconds), 0.0f); pluck (s, 48000.0, hz, amp, 0.02, seconds - 0.05, sustain); return s; }

// Old sound must not come back: a note, a control moves, silence until the tail is over, the control moves back.
void ghosts()
{
    Signal x = note (110.0, 0.25, 0.3, 3.0); const Signal gap ((size_t) at (0.35), 0.0f);
    for (const char* id : kIds)
    {
        Unit u (id); int late = 0, back = 0; const auto& ps = u.def->info.params;
        for (size_t p = 0; p < ps.size(); ++p)
        {
            if (ps[p].id == "record") continue;                    // a loop is there to come back
            std::vector<std::pair<float, float>> moves; if (ps[p].unit == mr::Unit::choice || ps[p].unit == mr::Unit::onOff) for (float v = ps[p].min; v < ps[p].max; ++v) { moves.push_back ({ v, v + 1 }); moves.push_back ({ v + 1, v }); } else { moves.push_back ({ ps[p].def, ps[p].min }); moves.push_back ({ ps[p].min, ps[p].max }); }
            for (const auto& [from, to] : moves)
            {
                if (from == to) continue;
                u.fx->setParameter ((int) p, from); u.settle(); u.run (x); u.fx->setParameter ((int) p, to); u.run (x); const double tail = u.fx->tailSeconds(); if (tail > 5.0) continue;
                const Stereo a = u.run (Signal ((size_t) at (tail + 0.5), 0.0f)); const double rest = db (std::max (peak (a.l, tail + 0.4), peak (a.r, tail + 0.4))); u.fx->setParameter ((int) p, from); const Stereo b = u.run (gap); const double now = db (std::max (peak (b.l), peak (b.r)));
                if (rest > -60.0) { ++late; std::printf ("      %s: %s at %g, %.0f dBFS after its tail\n", id, ps[p].id.c_str(), to, rest); } else if (now > -60.0) { ++back; std::printf ("      %s: %s from %g to %g and back, %.0f dBFS out of silence\n", id, ps[p].id.c_str(), from, to, now); }
            }
            u.fx->setParameter ((int) p, ps[p].def);
        }
        between (std::string (id) + ": settings that sound longer than their tail", late, 0, 0); between (std::string (id) + ": moves after which old sound comes back", back, 0, 0);
    }
}

// ---- what makes each one what it is -------------------------------------------------------
constexpr double kOpen[] { 30.87, 41.2, 55.0, 73.42, 98.0 };
const char* const kNames[] { "B0", "E1", "A1", "D2", "G2" };

void deepPulse()
{
    // Alone, the synthesizer has the pitch of the string and nearly one level from the open B up.
    double low = 1.0e9, high = -1.0e9;
    for (int k = 0; k < 5; ++k)
    {
        Unit u ("pitch.deep-pulse"); u.set ("direct", 0).set ("voice", 6).set ("sweep", 0).set ("cutoff", 6000).settle();
        const Stereo y = u.run (note (kOpen[k], 1.6)); between (std::string ("Deep Pulse: ") + kNames[k] + ", cents off", tuned (y.l, kOpen[k], 0.5, 1.5, 40.0), -4.0, 4.0);
        const double r = db (rms (y.l, 0.4, 1.4)); low = std::min (low, r); high = std::max (high, r);
    }
    between ("Deep Pulse: open strings B0 to G2, spread of the level, dB", high - low, 0.0, 3.0);
    // Softly hammered, slapped, and long.
    {
        Signal x ((size_t) at (6.2), 0.0f); for (int k = 0; k < 12; ++k) pluck (x, 48000.0, k % 2 == 0 ? 41.2 : 55.0, k % 2 == 0 ? 0.3 : 0.12, 0.05 + 0.5 * k, 0.48);
        Unit u ("pitch.deep-pulse"); u.set ("direct", 0).set ("voice", 6).set ("sweep", 0).set ("cutoff", 6000).settle(); const Stereo y = u.run (x); int missed = 0;
        for (int k = 0; k < 12; ++k) { const double a = 0.05 + 0.5 * k + 0.2, f = k % 2 == 0 ? 41.2 : 55.0, o = k % 2 == 0 ? 55.0 : 41.2; if (partial (y.l, f, a, a + 0.26) < 2.0 * partial (y.l, o, a, a + 0.26)) ++missed; }
        between ("Deep Pulse: notes missed of 12, every other one 8 dB softer", missed, 0, 0);
    }
    {
        Signal x ((size_t) at (4.2), 0.0f); mr::dsp::Noise n (7); for (int k = 0; k < 8; ++k) { const double a = 0.05 + 0.5 * k; pluck (x, 48000.0, 41.2, 0.25, a, 0.48); pluck (x, 48000.0, 82.4, 0.45, a, 0.48); for (int i = 0; i < at (0.012); ++i) x[(size_t) (at (a) + i)] += (float) (0.5 * n.next() * std::exp (-i / 150.0)); }
        Unit u ("pitch.deep-pulse"); u.set ("direct", 0).set ("voice", 6).set ("sweep", 0).set ("cutoff", 6000).settle(); const Stereo y = u.run (x); int wrong = 0;
        for (int k = 0; k < 8; ++k) { const double a = 0.05 + 0.5 * k + 0.2; if (partial (y.l, 41.2, a, a + 0.26) < 0.5 * partial (y.l, 82.4, a, a + 0.26)) ++wrong; }
        between ("Deep Pulse: slaps with a loud second partial taken for the octave, of 8", wrong, 0, 1);
    }
    {
        Unit u ("pitch.deep-pulse"); u.set ("direct", 0).settle(); const Stereo y = u.run (note (30.87, 6.0, 0.3, 6.0)); int gaps = 0; const double whole = rms (y.l, 0.3, 1.0);
        for (double t = 0.3; t < 5.2; t += 0.05) if (rms (y.l, t, t + 0.05) < 0.1 * whole) ++gaps; between ("Deep Pulse: holes in a B0 of six seconds", gaps, 0, 0);
    }
    // The harder, the brighter.
    {
        double bright[2]; for (int k = 0; k < 2; ++k) { Unit u ("pitch.deep-pulse"); u.set ("direct", 0).set ("touch", 100).settle(); const Stereo y = u.run (note (55.0, 1.0, k == 0 ? 0.06 : 0.5)); bright[k] = db (partial (y.l, 440.0, 0.08, 0.3) / partial (y.l, 55.0, 0.08, 0.3)); }
        between ("Deep Pulse: eighth partial of a hard note over that of a soft one, dB", bright[1] - bright[0], 6.0, 60.0);
    }
}
void holds (const char* id, const char* effect)
{
    // Held E1 under a D2 that is played over it; after that the string leads again.
    Signal x ((size_t) at (4.0), 0.0f); pluck (x, 48000.0, 41.2, 0.3, 0.02, 0.9); pluck (x, 48000.0, 73.42, 0.3, 1.0, 1.4); pluck (x, 48000.0, 61.74, 0.3, 2.5, 1.4);
    Unit u (id); u.set ("direct", 0).set (effect, 100); if (std::strcmp (id, "pitch.deep-pulse") == 0) u.set ("voice", 0); u.settle(); const Stereo y = u.run (x, [&] (double t) { u.set ("hold", t > 0.5 && t < 2.45 ? 1 : 0); });
    between (std::string (id) + ": held note against the played one, dB", db (partial (y.l, 41.2, 1.3, 2.3) / partial (y.l, 73.42, 1.3, 2.3)), 26.0, 200.0);
    between (std::string (id) + ": held note one second later, dB", db (partial (y.l, 41.2, 1.8, 2.4) / partial (y.l, 41.2, 1.0, 1.6)), -1.0, 1.0);
    between (std::string (id) + ": let go, the new note against the held one, dB", db (partial (y.l, 61.74, 2.9, 3.7) / partial (y.l, 41.2, 2.9, 3.7)), 26.0, 200.0);
    // Let go in silence: it ends.
    Signal z ((size_t) at (3.0), 0.0f); pluck (z, 48000.0, 41.2, 0.3, 0.02, 0.8); Unit v (id); v.set ("direct", 0).settle(); const Stereo w = v.run (z, [&] (double t) { v.set ("hold", t > 0.4 && t < 2.0 ? 1 : 0); });
    between (std::string (id) + ": sounds while held, dBFS", db (rms (w.l, 1.2, 1.9)), -40.0, 0.0); between (std::string (id) + ": half a second after it was let go, dBFS", db (peak (w.l, 2.5, 3.0)), -300.0, -70.0);
}
void fourPaths()
{
    // Each voice alone has its own pitch; from one pair to the other the loudness does not jump.
    const double want[] { 1.0, 0.5, 2.0, 2.0 };
    for (int k = 0; k < 4; ++k) { Unit u ("pitch.four-paths"); u.set ("direct", 0).set ("steps", 0).set ("morph", k < 2 ? 0 : 100).set ("cutoff", 300).set ("sweep", 0); for (int o = 0; o < 4; ++o) if (o != k) u.set ("level" + std::to_string (o + 1), 0); u.settle(); const Signal y = u.run (note (73.42, 1.4)).l; between ("Four Paths: voice " + std::to_string (k + 1) + " alone, cents off its pitch", tuned (y, want[k] * 73.42, 0.4, 1.2, 40.0), -9.0, 9.0); between ("Four Paths: and it is there, dBFS", db (partial (y, want[k] * 73.42, 0.4, 1.2)), -42.0, -6.0); }
    double last = 0.0, jump = 0.0, first = 0.0; for (int m = 0; m <= 10; ++m) { Unit u ("pitch.four-paths"); u.set ("direct", 0).set ("steps", 0).set ("morph", 10 * m).settle(); const double r = db (rms (u.run (note (73.42, 1.2)).l, 0.3, 1.1)); if (m > 0) jump = std::max (jump, std::abs (r - last)); else first = r; last = r; } between ("Four Paths: largest step of the loudness along Morph, dB", jump, 0.0, 2.0); between ("Four Paths: second pair against the first, dB", last - first, -5.0, 5.0);
    Unit u ("pitch.four-paths"); u.set ("direct", 0).set ("morph", 100).set ("steps", 1).set ("rate", 250).set ("level3", 0).settle(); const Signal y = u.run (note (55.0, 1.2)).l; between ("Four Paths: octaves in the pattern, first step low, dB", db (partial (y, 110.0, 0.1, 0.24) / partial (y, 220.0, 0.1, 0.24)), 12.0, 300.0); between ("Four Paths: second step high, dB", db (partial (y, 220.0, 0.34, 0.5) / partial (y, 110.0, 0.34, 0.5)), 12.0, 300.0);
}
void upperBand()
{
    for (int k = 0; k < 5; ++k)
    {
        const double f = kOpen[k]; Unit u ("pitch.upper-band"); u.set ("direct", 0).set ("lowcut", 50).set ("add", 0).settle(); const Stereo y = u.run (note (f, 1.6));
        between (std::string ("Upper Band: octave over what is left of ") + kNames[k] + ", dB", db (partial (y.l, 2.0 * f, 0.4, 1.4) / partial (y.l, f, 0.4, 1.4)), 25.0, 200.0);
        between (std::string ("Upper Band: octave of ") + kNames[k] + ", cents off", tuned (y.l, 2.0 * f, 0.4, 1.4, 40.0), -4.0, 4.0);
    }
    for (int h = 0; h < 2; ++h)
    {
        const double f = 55.0, want = f * std::exp2 ((h == 0 ? 7.0 : 19.0) / 12.0); double p[2];
        for (int on = 0; on < 2; ++on) { Unit u ("pitch.upper-band"); u.set ("direct", 0).set ("harmony", h).set ("add", on).set ("lowcut", 50).settle(); const Stereo y = u.run (note (f, 1.6)); p[on] = partial (y.l, h == 0 ? want : 2.0 * f + want, 0.4, 1.4); if (on != 0) between (h == 0 ? "Upper Band: fourth below the octave, against the octave, dB" : "Upper Band: fifth above the octave, against the octave, dB", db (partial (y.l, want, 0.4, 1.4) / partial (y.l, 2.0 * f, 0.4, 1.4)), -12.0, 12.0); }
        between ("Upper Band: Add Harmony adds, dB", db (p[1] / p[0]), 15.0, 200.0);
    }
    // Off: the string and nothing else, whatever the distortion does. On: the lows stay as they were.
    const Signal x = cut (bassLine (48000.0), 2.0);
    { Unit u ("pitch.upper-band"); u.set ("on", 0).set ("level", 0).set ("drive", 100).settle(); const Stereo y = u.run (x); between ("Upper Band: Upper Off against the string, dB", residual (y.l, x), -300.0, -120.0); }
    { double low[2]; for (int k = 0; k < 2; ++k) { Unit u ("pitch.upper-band"); u.set ("drive", 100.0 * k).set ("level", 0).settle(); low[k] = partial (u.run (note (41.2, 1.6)).l, 41.2, 0.4, 1.4); } between ("Upper Band: fundamental of E1, Distortion at its end against its start, dB", db (low[1] / low[0]), -0.7, 0.7); }
    { Unit u ("pitch.upper-band"); u.set ("output", 1).set ("level", 0).settle(); const Stereo y = u.run (x); between ("Upper Band: Split, left side against the string, dB", residual (y.l, x), -300.0, -100.0); }
}
void lowFloor()
{
    for (int k = 1; k < 5; ++k)
    {
        const double f = kOpen[k]; Unit u ("pitch.low-floor"); u.set ("direct", 0).set ("sub", 0).set ("octave", 10).set ("low", 0).set ("protect", 0).settle(); const Stereo y = u.run (note (f, 1.6));
        if (f > 50.0) between (std::string ("Low Floor: octave below ") + kNames[k] + " against the string itself, dB", db (partial (y.l, 0.5 * f, 0.4, 1.4) / partial (note (f, 1.6), f, 0.4, 1.4)), -3.0, 9.0);
        if (f > 50.0) between (std::string ("Low Floor: octave below ") + kNames[k] + ", cents off", tuned (y.l, 0.5 * f, 0.4, 1.4, 40.0), -5.0, 5.0);
    }
    // Sub: one level from string to string and along the note, and it is there on the open B.
    double low = 1.0e9, high = -1.0e9;
    for (int k = 0; k < 5; ++k)
    {
        const double f = kOpen[k], s = 0.5 * f < 28.0 ? f : 0.5 * f; Unit u ("pitch.low-floor"); u.set ("direct", 0).set ("octave", 0).set ("low", 0).set ("protect", 0).settle(); const Stereo y = u.run (note (f, 1.8));
        const double p = db (partial (y.l, s, 0.4, 1.0)); low = std::min (low, p); high = std::max (high, p);
        if (k == 0) between ("Low Floor: sub on the open B, 31 Hz, dBFS", p, -22.0, -4.0);
        if (k == 0) between ("Low Floor: what the B's sub has below 20 Hz, dB", db (partial (y.l, 15.4, 0.4, 1.4)) - p, -200.0, -30.0);
    }
    between ("Low Floor: sub of the open strings, spread, dB", high - low, 0.0, 6.0);
    { Unit u ("pitch.low-floor"); u.set ("octave", 10).set ("sub", 10).set ("low", 10).set ("level", 12).settle(); Signal x = note (41.2, 3.0, 0.6); const Stereo y = u.run (x); mr::dsp::Biquad a; a.lowpass (48000.0, 100.0, 0.7); double m = 0.0; for (size_t i = 0; i < y.l.size(); ++i) { const double v = std::abs (a.process (y.l[i])); if (i > 9600) m = std::max (m, v); } between ("Low Floor: lows with everything up and Protect on, dBFS peak", db (m), -14.0, -4.0); }
    { Unit u ("pitch.low-floor"); u.settle(); const Stereo y = u.run (note (41.2, 1.0)); yes ("Low Floor: both sides alike", y.l == y.r); }
}
void twinSub()
{
    double middle[2];
    for (int k = 0; k < 2; ++k)
    {
        Unit u ("pitch.twin-sub"); u.set ("dry", 0).set ("mid", 0).set ("growl", k == 0 ? 10 : 0).set ("girth", k == 0 ? 0 : 10).settle(); const Stereo y = u.run (note (73.42, 1.6)); const double f = 36.71;
        double up = 0.0; for (int n = 5; n < 20; n += 2) up += std::pow (partial (y.l, n * f, 0.4, 1.4), 2); middle[k] = 0.5 * db (up * up) * 0.5 - db (partial (y.l, f, 0.4, 1.4));
        between (k == 0 ? "Twin Sub: Growl an octave below D2, against the string, dB" : "Twin Sub: Girth an octave below D2, against the string, dB", db (partial (y.l, f, 0.4, 1.4) / partial (y.l, 2 * f, 0.4, 1.4)), 6.0, 200.0);
        // The end of a note: the lower octave does not flutter.
        double lo = 1.0e9, hi = -1.0e9; for (double t = 0.4; t < 1.3; t += 0.1) { const double p = db (partial (y.l, f, t, t + 0.12)); lo = std::min (lo, p); hi = std::max (hi, p); } between (k == 0 ? "Twin Sub: Growl along the note, dB" : "Twin Sub: Girth along the note, dB", hi - lo, 0.0, 8.0);
    }
    between ("Twin Sub: Growl has more in the middle than Girth, dB", middle[0] - middle[1], 15.0, 200.0);
}
void fourLines()
{
    const char* const line[] { "sub", "string", "octave", "square" }; const double want[] { 0.5, 1.0, 2.0, 3.0 };
    for (int k = 0; k < 4; ++k)
    {
        Unit u ("pitch.four-lines"); for (const char* o : line) u.set (o, 0); u.set (line[k], 10).set ("start", 5000).set ("stop", 5000).set ("resonance", 0).settle(); const Stereo y = u.run (note (73.42, 1.4)); const double f = 73.42, p = partial (y.l, want[k] * f, 0.4, 1.2);
        double rival = k == 3 ? partial (y.l, 2.0 * f, 0.4, 1.2) : (k == 1 ? partial (y.l, 0.5 * f, 0.4, 1.2) : partial (y.l, f, 0.4, 1.2));
        between (std::string ("Four Lines: ") + line[k] + " alone, its partial against the wrong one, dB", db (p / rival), 8.0, 300.0);
    }
    Unit u ("pitch.four-lines"); u.set ("start", 3000).set ("stop", 120).set ("rate", 600).set ("square", 10).settle(); const Stereo y = u.run (note (55.0, 1.6));
    between ("Four Lines: treble at the start of the sweep over that at its end, dB", db (rms ([&] { mr::dsp::Biquad h; h.highpass (48000.0, 1000.0, 0.7); Signal w (y.l.size()); for (size_t i = 0; i < w.size(); ++i) w[i] = (float) h.process (y.l[i]); return w; }(), 0.04, 0.15) / std::max (1.0e-9, rms ([&] { mr::dsp::Biquad h; h.highpass (48000.0, 1000.0, 0.7); Signal w (y.l.size()); for (size_t i = 0; i < w.size(); ++i) w[i] = (float) h.process (y.l[i]); return w; }(), 0.7, 0.9))), 20.0, 200.0);
}
void crossSweep()
{
    Unit u ("filter.cross-sweep"); u.settle(); Signal x ((size_t) at (1.4), 0.0f); pluck (x, 48000.0, 55.0, 0.3, 0.1, 0.6); pluck (x, 48000.0, 55.0, 0.3, 0.7, 0.6);
    double up[4] {}, down[4] {}; const double when[] { 0.112, 0.5, 0.712, 1.1 };
    u.run (x, [&] (double t) { for (int k = 0; k < 4; ++k) if (std::abs (t - when[k]) < 0.0008) { up[k] = u.fx->readout (0); down[k] = u.fx->readout (1); } });
    between ("Cross Sweep: rising filter, octaves within a note", std::log2 (up[1] / up[0]), 2.0, 8.0); between ("Cross Sweep: falling filter, octaves within a note", std::log2 (down[1] / down[0]), -8.0, -2.0);
    between ("Cross Sweep: the next note starts again, rising filter, octaves off", std::log2 (up[2] / up[0]), -0.8, 0.8); between ("Cross Sweep: the next note starts again, falling filter, octaves off", std::log2 (down[2] / down[0]), -0.8, 0.8);
    double soft = 0.0, hard = 0.0; for (int k = 0; k < 2; ++k) { Unit v ("filter.cross-sweep"); v.settle(); v.run (note (55.0, 0.4, k == 0 ? 0.05 : 0.5), [&] (double t) { if (std::abs (t - 0.12) < 0.0008) (k == 0 ? soft : hard) = v.fx->readout (0); }); }
    between ("Cross Sweep: a hard note is further on its way after 0.1 s, octaves", std::log2 (hard / soft), 0.5, 8.0);
}
void talkingPair()
{
    Unit u ("filter.talking-pair"); u.settle(); double first = 0.0, last = 0.0, apart = 0.0, worst = 0.0;
    u.run (note (55.0, 1.4), [&] (double t) { const double a = u.fx->readout (0), b = u.fx->readout (1); if (apart == 0.0) { apart = b / a; } worst = std::max (worst, std::abs (std::log2 (b / a / apart))); if (t < 0.06) first = std::max (first, a); last = a; });
    between ("Talking Pair: the peaks stay the same distance apart, octaves", worst, 0.0, 0.01); between ("Talking Pair: both fall back while the note dies, octaves", std::log2 (first / last), 0.4, 4.0);
}
void splitMotion()
{
    // One pick: the made sound starts with the string, and the filter goes the way it is told.
    // Compared with the same fuzz behind a filter that stands open.
    const Signal x = note (55.0, 1.2, 0.3, 0.35); double tilt[2]; Unit open ("filter.split-motion"); open.set ("direct", 0).set ("frequency", 4000).set ("sense", 0).set ("octave", 0).settle(); const Signal z = open.run (x).l;
    for (int down = 0; down < 2; ++down)
    {
        Unit u ("filter.split-motion"); u.set ("direct", 0).set ("motion", down).set ("frequency", down == 0 ? 120 : 2400).set ("sense", 100).set ("octave", 0).set ("speed", 250).settle(); const Signal y = u.run (x).l;
        const auto treble = [&] (double from, double to) { return db (partial (y, 660.0, from, to) / partial (y, 55.0, from, to)) - db (partial (z, 660.0, from, to) / partial (z, 55.0, from, to)); }; tilt[down] = treble (0.03, 0.13) - treble (0.7, 1.0);
        if (down == 0) { int a = 0, b = 0; for (int i = 0; i < at (0.2); ++i) { if (a == 0 && std::abs (x[(size_t) i]) > 0.05) a = i; if (b == 0 && std::abs (y[(size_t) i]) > 0.02) b = i; } between ("Split Motion: the made sound starts after the string, ms", (b - a) / 48.0, -2.0, 8.0); }
    }
    between ("Split Motion: Pick Up, treble at the pick over the end, dB", tilt[0], 6.0, 80.0); between ("Split Motion: Pick Down, treble at the pick over the end, dB", tilt[1], -80.0, -6.0);
    std::vector<std::array<double, 12>> c; double least = 1.0e9; for (int o = 0; o < 4; ++o) { Unit u ("filter.split-motion"); u.set ("direct", 0).set ("order", o).settle(); c.push_back (colourOf (u.run (cut (bassLine (48000.0), 1.5)).l)); for (int k = 0; k < o; ++k) least = std::min (least, apart (c[(size_t) k], c.back())); } between ("Split Motion: the two orders that are most alike, dB apart", least, 1.0, 100.0);
}
void splitGrain()
{
    double worst = 0.0; for (int bands = 0; bands < 3; ++bands) for (double hz : { 41.2, 90.0, 150.0, 200.0, 280.0, 500.0, 1000.0, 2500.0, 5000.0 })
    { Unit u ("dynamics.split-grain"); u.set ("drive", 0).set ("squeezelow", 0).set ("squeezehigh", 0).set ("tone", 12000).set ("bands", bands).settle(); Signal x ((size_t) at (0.6)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.1 * std::sin (2.0 * kPi * hz * (double) i / 48000.0)); worst = std::max (worst, std::abs (db (partial (u.run (x).l, hz, 0.2, 0.55) / partial (x, hz, 0.2, 0.55)))); }
    between ("Split Grain: split only, largest error of the sum, 41 Hz to 5 kHz, dB", worst, 0.0, 0.25);
    double low[2]; for (int k = 0; k < 2; ++k) { Unit u ("dynamics.split-grain"); u.set ("drive", 10.0 * k).settle(); low[k] = partial (u.run (note (41.2, 1.4)).l, 41.2, 0.4, 1.2); } between ("Split Grain: fundamental of E1, Drive at its end against its start, dB", db (low[1] / low[0]), -1.0, 1.0);
    // Two notes far apart: with more bands they disturb each other less.
    double mud[2]; for (int k = 0; k < 2; ++k)
    {
        Unit u ("dynamics.split-grain"); u.set ("bands", 2 * k).set ("drive", 7).set ("shape", 30).set ("squeezehigh", 0).settle(); Signal x ((size_t) at (0.8)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.12 * std::sin (2.0 * kPi * 330.0 * (double) i / 48000.0) + 0.12 * std::sin (2.0 * kPi * 1480.0 * (double) i / 48000.0)); const Signal y = u.run (x).l;
        double s = 0.0; for (double hz : { 1480.0 - 330.0, 1480.0 + 330.0, 1480.0 - 660.0, 1480.0 + 660.0, 2960.0 - 330.0, 2960.0 + 330.0 }) s += std::pow (partial (y, hz, 0.3, 0.75), 2); mud[k] = 10.0 * std::log10 (s) - db (partial (y, 1480.0, 0.3, 0.75));
    }
    between ("Split Grain: sum and difference tones with eight bands against two, dB", mud[1] - mud[0], -60.0, -6.0);
}
void lowControl()
{
    const auto steady = [] (double hz, double dbfs, double cutHz, int ratio) { Unit u ("dynamics.low-control"); u.set ("input", 0).set ("output", 0).set ("mix", 100).set ("tone", 1).set ("sclowcut", cutHz).set ("ratio", ratio).set ("attack", 5).settle(); Signal x ((size_t) at (2.0)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (std::pow (10.0, dbfs / 20.0) * std::sin (2.0 * kPi * hz * (double) i / 48000.0)); return db (partial (u.run (x).l, hz, 1.2, 1.9)); };
    const double want[] { 2.0, 4.0, 10.0 }; for (int r = 0; r < 3; ++r) between (std::string ("Low Control: ratio at ") + (r == 0 ? "2:1" : r == 1 ? "4:1" : "10:1") + ", dB in for one dB out", 12.0 / (steady (1000.0, -3.0, 20.0, r) - steady (1000.0, -15.0, 20.0, r)), 0.88 * want[r], 1.12 * want[r]);
    between ("Low Control: a low E held less with the side chain cut at 400 Hz, dB", steady (41.2, -6.0, 400.0, 1) - steady (41.2, -6.0, 20.0, 1), 9.0, 40.0); between ("Low Control: 1 kHz held the same either way, dB", steady (1000.0, -6.0, 400.0, 1) - steady (1000.0, -6.0, 20.0, 1), -0.5, 1.0);
    // The pick gets through a slow attack.
    double first[2]; for (int k = 0; k < 2; ++k) { Unit u ("dynamics.low-control"); u.set ("attack", k == 0 ? 0.05 : 50).set ("mix", 100).set ("tone", 1).set ("input", 12).settle(); const Signal y = u.run (note (98.0, 0.8, 0.4)).l; first[k] = db (peak (y, 0.02, 0.035) / rms (y, 0.3, 0.6)); } between ("Low Control: pick against body, slow attack over fast, dB", first[1] - first[0], 4.0, 40.0);
    { Unit u ("dynamics.low-control"); u.set ("mix", 0).set ("output", 0).set ("tone", 1).settle(); const Signal x = cut (bassLine (48000.0), 1.0); between ("Low Control: Mix at zero, level against the string, dB", db (rms (u.run (x).l, 0, 1) / rms (x, 0, 1)), -0.1, 0.1); }
}
void bowIn()
{
    double old[2]; for (int mode = 0; mode < 2; ++mode)
    {
        Signal x ((size_t) at (2.2), 0.0f); pluck (x, 48000.0, 98.0, 0.3, 0.05, 0.95); pluck (x, 48000.0, 146.8, 0.3, 1.0, 1.1); Unit u ("dynamics.bow-in"); u.set ("mode", mode).set ("attack", 400).set ("carry", 1500).settle(); const Signal y = u.run (x).l;
        old[mode] = db (partial (y, 98.0, 1.05, 1.45) / partial (y, 98.0, 0.6, 0.98)); if (mode == 1) between ("Bow In: a note grows, 0.35 s after its pick over 0.05 s, dB", db (rms (y, 0.38, 0.45) / rms (y, 0.08, 0.13)), 9.0, 60.0);
    }
    between ("Bow In: Each Note, the note before rings on, dB", old[1], -12.0, 1.0); between ("Bow In: Whole, the note before is gone, dB", old[0], -200.0, -30.0);
}

// Level of a short burst's reverb in steps of a part of its length, wet only.
std::vector<double> envelope (const Signal& y, double from, double step, int count) { std::vector<double> e; for (int k = 0; k < count; ++k) e.push_back (db (rms (y, from + k * step, from + (k + 1) * step))); return e; }

void reverses()
{
    {
        Unit u ("reverb.back-bloom"); u.set ("time", 800).set ("mix", 100).settle(); const Signal y = u.run (burst (2.0)).l; const auto e = envelope (y, 0.1, 0.1, 12);
        int up = 0; for (int k = 1; k < 7; ++k) up += e[(size_t) k] > e[(size_t) k - 1] - 1.5 ? 1 : 0; between ("Back Bloom: steps of a tenth of a second that rise, of 6", up, 5, 6);
        between ("Back Bloom: last tenth over the first, dB", e[7] - e[0], 14.0, 60.0); between ("Back Bloom: 0.2 s after its end against the top, dB", e[10] - e[7], -200.0, -28.0);
        // Time is the same for a soft and a loud, a short and a long sound.
        double ends[2]; for (int k = 0; k < 2; ++k) { Unit v ("reverb.back-bloom"); v.set ("time", 800).set ("mix", 100).settle(); const Signal z = v.run (burst (2.4, 196.0, k == 0 ? 0.02 : 0.4)).l; double top = 0.0, last = 0.0; for (double t = 0.05; t < 2.3; t += 0.01) top = std::max (top, rms (z, t, t + 0.01)); for (double t = 0.05; t < 2.3; t += 0.01) if (rms (z, t, t + 0.01) > 0.1 * top) last = t; ends[k] = last - (k == 0 ? 0.02 : 0.4); } between ("Back Bloom: end of a long pad after that of a short stroke, less their lengths, s", ends[1] - ends[0], -0.12, 0.05);
    }
    {
        // A new note cuts the old one, or does not.
        double rest[2]; for (int k = 0; k < 2; ++k) { Signal x ((size_t) at (2.0), 0.0f); pluck (x, 48000.0, 196.0, 0.4, 0.05, 0.15); pluck (x, 48000.0, 330.0, 0.4, 0.5, 0.15); Unit u ("reverb.back-bloom"); u.set ("time", 900).set ("mix", 100).set ("cut", k).settle(); rest[k] = partial (u.run (x).l, 196.0, 0.7, 0.95); } between ("Back Bloom: New Note Cuts takes the old note away, dB", db (rest[1] / rest[0]), -200.0, -18.0);
    }
    {
        // Fully wet means that nothing of the played sound comes straight through.
        for (const char* id : { "reverb.back-bloom", "reverb.vanish", "reverb.two-skies", "reverb.long-return", "reverb.held-air" })
        {
            Unit u (id); if (std::strcmp (id, "reverb.held-air") == 0) u.set ("dry", 0); else if (std::strcmp (id, "reverb.vanish") != 0) u.set ("mix", 100);
            u.settle(); Signal x ((size_t) at (1.2), 0.0f); mr::dsp::Noise n (3); for (int i = 0; i < at (0.02); ++i) x[(size_t) (at (0.1) + i)] = (float) (0.4 * n.next());
            const Stereo y = u.run (x); double c = 0.0, p = 0.0; for (int i = at (0.1); i < at (0.12); ++i) { c += (double) y.l[(size_t) i] * x[(size_t) i]; p += (double) x[(size_t) i] * x[(size_t) i]; } between (std::string (id) + ": the played sound inside the fully wet one, dB", db (c / p), -300.0, -40.0);
        }
        Unit v ("reverb.vanish"); v.set ("level", -24).set ("dry", 1).settle(); const Signal x = cut (bassLine (48000.0), 1.0); between ("Vanish: Dry Sound brings the note back, dB off", residual (v.run (x).l, x), -60.0, -12.0);
    }
    {
        // Notes 0.6 s apart: after the first two, the swell reaches its top where the next one comes, and is then shut.
        Signal x ((size_t) at (4.0), 0.0f); for (int k = 0; k < 6; ++k) pluck (x, 48000.0, 146.8, 0.35, 0.05 + 0.6 * k, 0.2); Unit u ("reverb.vanish"); u.set ("length", 300).settle(); const Signal y = u.run (x).l;
        const auto e = envelope (y, 0.05 + 2.4, 0.06, 10); between ("Vanish: last tenth before the next note over the first tenth, dB", e[9] - e[1], 10.0, 60.0); double top = -200.0; int where = 0; for (int k = 0; k < 10; ++k) if (e[(size_t) k] > top) { top = e[(size_t) k]; where = k; } between ("Vanish: the loudest tenth of the time between two notes", where, 8, 9);
        between ("Vanish: 0.06 s after the last swell against its top, dB", db (rms (y, 3.05 + 0.6 + 0.06, 3.05 + 0.6 + 0.12)) - top, -200.0, -35.0);
    }
    {
        Unit u ("reverb.two-skies"); u.set ("mix", 100).set ("balance", 0).set ("lowcuta", 200).settle(); Unit v ("reverb.two-skies"); v.set ("mix", 100).set ("balance", 0).set ("lowcuta", 20).settle(); const Signal x = note (41.2, 2.0); const double a = rms (u.run (x).l, 0.8, 1.9), b = rms (v.run (x).l, 0.8, 1.9); between ("Two Skies: the reverse side without the lows of E1, dB", db (a / b), -60.0, -8.0);
        double early[2]; for (int k = 0; k < 2; ++k) { Unit w ("reverb.two-skies"); w.set ("mix", 100).set ("balance", 100).set ("route", k).settle(); early[k] = db (rms (w.run (burst (1.5)).l, 0.11, 0.2)); } between ("Two Skies: the hall waits for the reversed sound when it is behind it, dB", early[1] - early[0], -300.0, -10.0);
    }
    {
        Unit u ("reverb.long-return"); u.set ("time", 500).set ("feedback", 60).set ("body", 0).set ("mix", 100).settle(); const Signal y = u.run (burst (2.4)).l; const auto e = envelope (y, 0.08, 0.05, 40); double t1 = -200, t2 = -200; int a = 0, b = 0; for (int k = 0; k < 11; ++k) if (e[(size_t) k] > t1) { t1 = e[(size_t) k]; a = k; } for (int k = 11; k < 21; ++k) if (e[(size_t) k] > t2) { t2 = e[(size_t) k]; b = k; } between ("Long Return: from the top of the first swell to that of the second, s", 0.05 * (b - a), 0.44, 0.56); between ("Long Return: second against first, dB", t2 - t1, -9.0, -1.0);
        Unit v ("reverb.long-return"); v.set ("mix", 100).set ("letgo", 2).set ("decay", 1).settle(); Signal x = cut (guitarLine (48000.0), 1.5); x.resize ((size_t) at (9.0), 0.0f); const Signal z = v.run (x, [&] (double t) { v.set ("infinite", t > 1.4 && t < 6.0 ? 1 : 0); }).l;
        between ("Long Return: Infinite, 5.5 s against 3.5 s, dB", db (rms (z, 5.4, 5.9) / rms (z, 3.4, 3.9)), -1.0, 0.7); between ("Long Return: one second after it was let go, dB", db (rms (z, 6.9, 7.1) / rms (z, 5.4, 5.9)), -40.0, -20.0); between ("Long Return: 2.8 s after it was let go, dB", db (rms (z, 8.7, 8.95) / rms (z, 5.4, 5.9)), -300.0, -50.0);
    }
    {
        // Every Note, one note held by the foot; then it ends.
        Signal x ((size_t) at (9.0), 0.0f); pluck (x, 48000.0, 98.0, 0.35, 0.05, 1.0); Unit u ("reverb.held-air"); u.set ("dry", 0).settle(); const Signal y = u.run (x, [&] (double t) { u.set ("freeze", t > 0.7 && t < 5.5 ? 1 : 0); }).l;
        between ("Held Air: Freeze, 5 s against 1.5 s, dB", db (rms (y, 4.6, 5.4) / rms (y, 1.3, 2.1)), -4.0, 4.0); { double lo = 1.0e9, hi = -1.0e9; Unit k ("reverb.held-air"); k.set ("dry", 0).set ("air", 0).settle(); const Signal h = k.run (x, [&] (double t) { k.set ("freeze", t > 0.7 ? 1 : 0); }).l; for (double t = 1.2; t < 8.8; t += 0.1) { const double r = db (rms (h, t, t + 0.1)); lo = std::min (lo, r); hi = std::max (hi, r); } between ("Held Air: held for eight seconds without Air, unrest, dB", hi - lo, 0.0, 1.5); } between ("Held Air: its pitch, cents off", tuned (y, 98.0, 2.0, 3.0, 40.0), -5.0, 5.0); between ("Held Air: three seconds after it was let go, dB", db (rms (y, 8.4, 8.9) / rms (y, 4.6, 5.4)), -300.0, -45.0);
        Signal b ((size_t) at (4.0), 0.0f); pluck (b, 48000.0, 30.87, 0.35, 0.05, 1.0); Unit w ("reverb.held-air"); w.set ("dry", 0).settle(); const Signal q = w.run (b, [&] (double t) { w.set ("freeze", t > 0.7 ? 1 : 0); }).l; between ("Held Air: the open B held, 31 Hz, against the note itself, dB", db (partial (q, 30.87, 2.0, 3.5) / partial (b, 30.87, 0.25, 0.8)), -6.0, 6.0);
        // From A1 to D2 over 0.8 s: half way there it is between them.
        Signal s ((size_t) at (2.6), 0.0f); pluck (s, 48000.0, 110.0, 0.35, 0.05, 1.0); pluck (s, 48000.0, 146.83, 0.35, 1.05, 1.5); Unit v ("reverb.held-air"); v.set ("dry", 0).set ("slide", 800).set ("air", 0).settle(); const Signal z = v.run (s).l; double best = 0.0, top = 0.0; for (double hz = 100.0; hz < 160.0; hz += 0.5) { const double p = partial (z, hz, 1.54, 1.68); if (p > top) { top = p; best = hz; } } between ("Held Air: half way from 110 to 147 Hz, Hz", best, 117.0, 139.0);
        // Switch: only while the foot is down.
        Signal c = note (98.0, 3.0); Unit t ("reverb.held-air"); t.set ("mode", 0).set ("dry", 0).set ("fall", 100).set ("air", 0).settle(); const Signal o = t.run (c, [&] (double k) { t.set ("freeze", k > 1.0 && k < 2.0 ? 1 : 0); }).l; between ("Held Air: Switch, before the foot is down, dBFS", db (peak (o, 0.0, 0.99)), -300.0, -100.0); between ("Held Air: Switch, while it is down, dBFS", db (rms (o, 1.5, 1.95)), -30.0, -6.0); between ("Held Air: Switch, one second later, dBFS", db (peak (o, 2.9, 3.0)), -300.0, -60.0);
    }
}
void loops()
{
    {
        Signal x ((size_t) at (3.0), 0.0f); for (int i = 0; i < 96; ++i) x[(size_t) (at (0.05) + i)] = (float) (0.5 * std::sin (kPi * i / 96.0) * std::sin (2.0 * kPi * 1500.0 * i / 48000.0));
        const auto place = [&] (const Signal& y, double from, double to) { double top = 0.0; int where = 0; for (int i = at (from); i < at (to); ++i) if (std::abs (y[(size_t) i]) > top) { top = std::abs (y[(size_t) i]); where = i; } return std::pair { where / 48000.0 - 0.051, top }; };
        Unit u ("delay.head-rail"); u.set ("time", 800).set ("mix", 100).set ("flutter", 0).set ("feedback", 50).set ("ratio", 50).set ("damp", 0).settle(); const Signal y = u.run (x).l;
        for (int k = 0; k < 4; ++k) { const auto p = place (y, 0.05 + 0.2 * (k + 1) - 0.05, 0.05 + 0.2 * (k + 1) + 0.05); between ("Four Head Rail: head " + std::to_string (k + 1) + " in the middle of Head Gap, s", p.first, 0.2 * (k + 1) - 0.003, 0.2 * (k + 1) + 0.003); }
        Unit v ("delay.head-rail"); v.set ("time", 800).set ("mix", 100).set ("flutter", 0).set ("feedback", 0).set ("gap", 100).settle(); const auto p = place (v.run (x).l, 0.1, 0.66); between ("Four Head Rail: first head with Head Gap at its end, s", p.first, 0.52, 0.6);
        // Keep: nothing is lost while it is on, and it fades when it is let go.
        Unit w ("delay.head-rail"); w.set ("time", 500).set ("mix", 100).set ("feedback", 40).settle(); Signal z = cut (guitarLine (48000.0), 1.0); z.resize ((size_t) at (14.0), 0.0f); const Signal o = w.run (z, [&] (double t) { w.set ("keep", t > 0.9 && t < 8.0 ? 1 : 0); }).l;
        between ("Four Head Rail: Keep, five seconds later, dB", db (rms (o, 7.0, 7.5) / rms (o, 2.0, 2.5)), -0.5, 0.5); between ("Four Head Rail: 5.5 s after Keep was let go, dB", db (rms (o, 13.4, 13.9) / rms (o, 7.0, 7.5)), -300.0, -50.0);
    }
    {
        // A loop of 1 s of bass, and a solo over it. What the loop does with the switch down and without is the same to the sample.
        Signal x ((size_t) at (5.0), 0.0f); pluck (x, 48000.0, 55.0, 0.3, 0.02, 0.48); pluck (x, 48000.0, 73.42, 0.3, 0.5, 0.48); Signal both = x; pluck (both, 48000.0, 440.0, 0.3, 2.3, 0.8);
        const auto play = [&] (const Signal& in, double soloFrom, double soloTo) { Unit u ("delay.turned-solo"); u.set ("solo", 0).settle(); return u.run (in, [&] (double t) { u.set ("record", t < 0.999 ? 1 : 0); u.set ("solo", t >= soloFrom && t < soloTo ? 1 : 0); }).l; };
        const Signal bare = play (x, 9, 9), turned = play (x, 2.0, 3.5); double worst = 0.0; for (size_t i = (size_t) at (1.2); i < x.size(); ++i) worst = std::max (worst, std::abs ((double) bare[i] - turned[i])); between ("Turned Solo: the loop with the switch down against without, largest difference", worst, 0.0, 1.0e-5);
        between ("Turned Solo: the loop comes round, dB", db (rms (bare, 3.05, 3.95) / rms (bare, 1.05, 1.95)), -0.3, 0.3);
        // The hands alone, without a loop: a decaying note comes back growing.
        Signal solo ((size_t) at (3.0), 0.0f); pluck (solo, 48000.0, 440.0, 0.4, 1.02, 0.45, 0.25); Unit u ("delay.turned-solo"); u.set ("stretch", 500).settle(); const Signal y = u.run (solo).l; const auto e = envelope (y, 1.0, 0.05, 30); double top = -200.0; int where = 0; for (int k = 0; k < 30; ++k) if (e[(size_t) k] > top) { top = e[(size_t) k]; where = k; }
        between ("Turned Solo: the reversed note before its loudest place grows, dB in 0.2 s", where >= 4 ? top - e[(size_t) (where - 4)] : -99.0, 4.0, 100.0); between ("Turned Solo: and is cut off behind it, dB in 0.1 s", where + 2 < 30 ? e[(size_t) (where + 2)] - top : 0.0, -300.0, -15.0);
        // Foot up: the hands are forward again at once.
        Unit v ("delay.turned-solo"); v.settle(); Signal s ((size_t) at (2.0)); for (size_t i = 0; i < s.size(); ++i) s[i] = (float) (0.2 * std::sin (2.0 * kPi * 220.0 * (double) i / 48000.0)); const Signal z = v.run (s, [&] (double t) { v.set ("solo", t < 1.0 ? 1 : 0); }).l; double off = 0.0; for (size_t i = (size_t) at (1.08); i < s.size(); ++i) off = std::max (off, std::abs ((double) z[i] - s[i])); between ("Turned Solo: 80 ms after the foot is up, difference from the string", off, 0.0, 1.0e-3);
        // The seam of a loop cut out of a steady tone.
        Unit w ("delay.turned-solo"); w.set ("solo", 0).settle(); Signal t2 = s; for (size_t i = (size_t) at (1.1); i < t2.size(); ++i) t2[i] = 0.0f; t2.resize ((size_t) at (4.0), 0.0f); const Signal q = w.run (t2, [&] (double t) { w.set ("record", t < 0.7003 ? 1 : 0); }).l; mr::dsp::Biquad h; h.highpass (48000.0, 6000.0, 0.7); double click = 0.0; for (size_t i = 0; i < q.size(); ++i) { const double k = std::abs (h.process (q[i])); if (i > (size_t) at (1.3)) click = std::max (click, k); } between ("Turned Solo: seam of the loop, dBFS above 6 kHz", db (click), -200.0, -60.0);
    }
}
} // namespace

int main (int count, char** words)
{
    for (int i = 1; i < count; ++i) { if (std::strcmp (words[i], "--all") == 0) talk = true; if (std::strcmp (words[i], "--table") == 0) { table(); return 0; } }
    contract(); ghosts(); neighbours(); deepPulse(); holds ("pitch.deep-pulse", "synth"); holds ("pitch.held-bass", "effect"); fourPaths(); upperBand(); lowFloor(); twinSub(); fourLines(); crossSweep(); talkingPair(); splitMotion(); splitGrain(); lowControl(); bowIn(); reverses(); loops();
    std::printf ("KitEffectsTest: %d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
