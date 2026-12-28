// What the amplifiers of LaneStriped, LaneBlackCombo and LaneChapel do beyond LaneAmpTest: signal levels against those printed on a drawing,
// the oscillators solved beside the signal, how deep the tremolos go, and that the vibrato of the AC30 is one.
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/effects/amp/LaneSweep.h"
#include "../Source/dsp/effects/amp/Network.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#if defined (_M_X64) || defined (__x86_64__)
 #include <xmmintrin.h>
#endif

using namespace mr;
namespace
{
constexpr double kFs = 48000.0, kPi = 3.14159265358979323846;
int total = 0, failed = 0; bool say = false;
void check (const std::string& what, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; if (! ok) ++failed; if (! ok) std::printf ("FAIL  %-86s %.4g, wanted %.4g to %.4g\n", what.c_str(), got, lo, hi); }

// The service drawing of the EVH gives millivolts at the jack and volts at test points, every dial at its middle, two gains at a fifth.
void levels (int channel, double hz, double jack, double gain, std::initializer_list<std::pair<const char*, double>> printed)
{
    const auto& d = amp::lane::striped(); amp::Network n; amp::Network::Options o; o.watch = { d.amp.speaker, d.amp.preampOut }; for (const auto& [node, v] : printed) { (void) v; o.watch.push_back (node); } o.speakerOhm = 8.0; o.speakerParameter = d.shown - 1; o.fluxLimit = 0.1; n.prepare (d.amp, 192000.0, o);
    std::vector<float> dial ((size_t) d.amp.numKnobs, 5.0f); for (int i = 0; i < d.shown; ++i) if (std::strncmp (d.amp.knobs[i].id, "gain", 4) == 0) dial[(size_t) i] = (float) (10.0 * gain); dial[0] = (float) channel; dial[(size_t) d.shown - 1] = 1.0f; d.derive (dial.data(), dial.data() + d.shown);
    for (int i = 0; i < d.amp.numKnobs; ++i) if (d.amp.knobs[i].choices != nullptr) n.setSwitch (i, (int) dial[(size_t) i]); else n.setPosition (i, dial[(size_t) i] / 10.0);
    n.refresh(); std::vector<double> rest; check ("EVH: comes to rest", n.solveDc (rest), 1, 1); n.start (rest); n.setIdleCurrent (1.0);
    const int turn = (int) (192000.0 / hz + 0.5), settle = 120 * turn, whole = 40 * turn; std::vector<std::complex<double>> z (printed.size());
    for (int i = 0; i < settle + whole; ++i)
    {
        const double a = 2.0 * kPi * i / turn; n.step (jack * std::sqrt (2.0) * std::sin (a) * std::min (1.0, i / (10.0 * turn)));
        if (i >= settle) { size_t k = 0; for (const auto& [node, v] : printed) { (void) v; z[k++] += n.voltage (n.node (node)) * std::polar (std::sqrt (2.0) / whole, -a); } }
    }
    size_t k = 0; for (const auto& [node, v] : printed) { const double got = std::abs (z[k++]); check ("EVH channel " + std::to_string (channel + 1) + ": level at " + node + ", dB against the drawing", 20.0 * std::log10 (got / v), -2.0, 2.0); if (say) std::printf ("  %d %-5s %.4g V, printed %.4g\n", channel + 1, node, got, v); }
}

struct Swing { double hz = 0.0, low = 1.0e30, high = -1.0e30; };
Swing watch (amp::lane::Sweep& s, bool cell, double seconds)
{
    std::vector<double> x ((size_t) (seconds * kFs)); Swing w; for (auto& v : x) { s.next(); v = cell ? std::log (s.cell) : s.volts[0]; w.low = std::min (w.low, v); w.high = std::max (w.high, v); }
    const double mid = 0.5 * (w.low + w.high); int count = 0; size_t first = 0, last = 0; for (size_t i = 1; i < x.size(); ++i) if (x[i - 1] > mid && x[i] <= mid) { if (count++ == 0) first = i; last = i; }
    w.hz = count > 1 ? (count - 1) * kFs / (double) (last - first) : 0.0; return w;
}

// A tone through a block: how far its level and its phase swing, and how far its pitch goes, in dB, degrees and cents.
struct Heard { double level = 0.0, phase = 0.0, cents = 0.0; };
Heard hear (const EffectDef& d, const std::vector<std::pair<const char*, float>>& set, double hz)
{
    auto fx = d.create(); fx->prepare (kFs, 240); for (size_t i = 0; i < d.info.params.size(); ++i) { const auto& p = d.info.params[i]; float v = p.id == "ripple" || p.id == "reverb" ? 0.0f : p.def; for (const auto& [n, x] : set) if (p.id == n) v = x; fx->setParameter ((int) i, v); } fx->reset();
    const int n = (int) (3.0 * kFs); std::vector<float> l ((size_t) n), r; for (int i = 0; i < n; ++i) l[(size_t) i] = (float) (0.02 * std::sin (2.0 * kPi * hz * i / kFs)); r = l; for (int i = 0; i < n; i += 240) { Block b; b.left = &l[(size_t) i]; b.right = &r[(size_t) i]; b.numSamples = 240; fx->process (b); }
    std::complex<double> a = 0, b = 0; const double k = 1.0 - std::exp (-2.0 * kPi * 25.0 / kFs); double lo = 1e9, hi = 0, last = 0, turn = 0, p0 = 0, p1 = 0; Heard h;
    for (int i = 0; i < n; ++i) { a += k * ((double) l[(size_t) i] * std::polar (1.0, -2.0 * kPi * hz * i / kFs) - a); b += k * (a - b); if (i < (int) kFs) { last = std::arg (b); continue; } lo = std::min (lo, std::abs (b)); hi = std::max (hi, std::abs (b)); double step = std::arg (b) - last; step -= 2.0 * kPi * std::round (step / (2.0 * kPi)); last = std::arg (b); turn += step; p0 = std::min (p0, turn); p1 = std::max (p1, turn); h.cents = std::max (h.cents, 1731.2 * std::abs (step) * kFs / (2.0 * kPi * hz)); }
    h.level = 20.0 * std::log10 (hi / std::max (lo, 1e-9)); h.phase = (p1 - p0) * 180.0 / kPi; return h;
}
} // namespace

int main (int argc, char**)
{
    say = argc > 1;                                           // anything behind the name: the levels are printed too
#if defined (_M_X64) || defined (__x86_64__)
    _mm_setcsr (_mm_getcsr() | 0x8040u);
#endif
    levels (0, 1000.0, 10.7e-3, 0.5, { { "k.b", 0.442 }, { "b.p", 0.737 }, { "c.p", 2.39 }, { "f.p", 22.3 }, { "h.k", 5.68 }, { "r.o", 1.10 }, { "xk", 95e-3 }, { "yp", 1.29 } });
    levels (1, 1000.0, 17.0e-3, 0.2, { { "k.b", 0.709 }, { "b.p", 0.408 }, { "c.p", 3.72 }, { "f.p", 34.5 }, { "h.k", 8.80 }, { "r.o", 1.10 }, { "xk", 95e-3 }, { "yp", 1.29 } });
    levels (2, 400.0, 5.0e-3, 0.2, { { "a.p", 0.284 }, { "d.p", 7.02 }, { "e.p", 24.2 }, { "f.p", 21.7 }, { "h.k", 5.94 }, { "r.o", 0.83 }, { "xk", 78e-3 }, { "yp", 1.06 } });

    // --- the lamp: from about four to about twelve turns a second, dark most of the time; the pedal stops it and starts it with a jolt
    {
        float front[2] { 0.0f, 1.0f }; auto s = amp::lane::makeLampSweep ({ 415.0, -55.0, 0, 1 }); s->dials (front); s->prepare (kFs); s->restart(); double last = 0.0;
        for (const float x : { 0.0f, 5.0f, 10.0f }) { front[0] = x; s->dials (front); watch (*s, true, 1.0); const auto w = watch (*s, true, 3.0); check ("lamp: faster to the right, turns a second", w.hz, last + 1.0, 14.0); last = w.hz; check ("lamp: ohms lit", std::exp (w.low), 1500.0, 5000.0); check ("lamp: ohms dark", std::exp (w.high), 1.0e5, 3.0e6); }
        front[0] = 5.0f; front[1] = 0.0f; s->dials (front); watch (*s, true, 1.0); check ("lamp: dark while the pedal is off, ohms", std::exp (watch (*s, true, 1.0).low), 5.0e5, 3.0e6);
        front[1] = 1.0f; s->dials (front); check ("lamp: lit within half a second of the pedal, ohms", std::exp (watch (*s, true, 0.5).low), 1500.0, 6000.0);
        s->restart(); const auto a = watch (*s, true, 1.0); s->restart(); const auto b = watch (*s, true, 1.0); check ("lamp: the same after every start", std::abs (a.hz - b.hz) + std::abs (a.low - b.low), 0.0, 1.0e-9);
    }
    // --- the splitter: the three speeds of the drawing, plate and cathode against each other
    {
        float front[4] { 0.0f, 4.0f, 1.0f, 3.0f }; auto s = amp::lane::makeSplitterSweep ({ 215.0, 750e3, 22e-9, 0, 1, 2, 3, 3 }); s->dials (front); s->prepare (kFs); double last = 5.0;
        for (const float x : { 0.0f, 1.0f, 2.0f }) { front[0] = x; s->dials (front); watch (*s, false, 1.0); const auto w = watch (*s, false, 3.0); check ("splitter: turns a second", w.hz, last + 0.5, 10.0); last = w.hz; }
        double same = 0.0, both = 0.0; for (int i = 0; i < 48000; ++i) { s->next(); same += s->volts[0] * s->volts[1]; both += s->volts[0] * s->volts[0]; } check ("splitter: one up, the other down", same / both, -1.2, -0.8);
        front[1] = 0.0f; s->dials (front); watch (*s, false, 1.0); const double small = watch (*s, false, 1.0).high; front[1] = 10.0f; s->dials (front); watch (*s, false, 1.0); check ("splitter: the preset, times", watch (*s, false, 1.0).high / small, 1.8, 6.0);
    }
    Registry all; registerAll (all);
    for (const char* id : { "amp.black-combo-22", "amp.black-combo-85" })
    {
        const auto& d = *all.find (id); check (std::string (id) + ": still at Intensity 0, dB", hear (d, { { "intensity", 0.0f } }, 440.0).level, 0.0, 0.2); check (std::string (id) + ": tremolo at 5, dB", hear (d, { { "intensity", 5.0f } }, 440.0).level, 5.0, 12.0); check (std::string (id) + ": and at 10", hear (d, { { "intensity", 10.0f } }, 440.0).level, 12.0, 30.0);
        check (std::string (id) + ": not in the Normal channel, dB", hear (d, { { "channel", 0.0f }, { "intensity", 10.0f } }, 440.0).level, 0.0, 0.2); check (std::string (id) + ": nor with the pedal off, dB", hear (d, { { "intensity", 10.0f }, { "vibratoPedal", 0.0f } }, 440.0).level, 0.0, 0.2);
    }
    for (const auto& [id, channel] : { std::pair<const char*, float> { "amp.chapel-thirty", 3.0f }, { "amp.chapel-fifteen", 1.0f } })
    {
        const auto& d = *all.find (id); const auto v = hear (d, { { "channel", channel } }, 440.0), t = hear (d, { { "channel", channel }, { "vibTrem", 1.0f } }, 440.0), off = hear (d, { { "channel", channel }, { "pedal", 0.0f } }, 440.0);
        check (std::string (id) + ": vibrato, the phase swings, degrees", v.phase, 30.0, 150.0); check (std::string (id) + ": the pitch wavers, cents", v.cents, 8.0, 60.0); check (std::string (id) + ": and the level little, dB", v.level, 0.0, 5.0);
        check (std::string (id) + ": tremolo, dB", t.level, 6.0, 30.0); check (std::string (id) + ": with little phase, degrees", t.phase, 0.0, 30.0); check (std::string (id) + ": pedal off, dB", off.level, 0.0, 0.2);
    }
    std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
