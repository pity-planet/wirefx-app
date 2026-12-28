// The bass preamplifiers and direct boxes of LaneTwoBoosts.cpp (Sadowsky Outboard), LaneStill.cpp (Alembic F-2B), LaneHarvest.cpp (Demeter VTBP-201S),
// LaneSixCurves.cpp (Avalon U5): held against what their makers print and what builders measured, then what holds
// for every block. None of the originals was at hand.
//
//   BassPreampsTest           the checks
//   BassPreampsTest --cost    time to play each one, and the level of its default against bypass
#define main laneAmpMain
#include "LaneAmpTest.cpp"
#undef main

#include <complex>

namespace
{
const amp::lane::LaneData* const kFive[] { &amp::lane::twoBoosts(), &amp::lane::stillHouse(), &amp::lane::harvestBass(), &amp::lane::sixCurves() };
Set with (Set a, const Set& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
std::vector<float> dials (const EffectDef& d, const Set& set) { std::vector<float> v; for (const auto& p : d.info.params) v.push_back (p.def); for (const auto& [n, x] : set) { const int i = at (d, n); check (d.info.id + ": has " + n, i >= 0, 1, 1); if (i >= 0) v[(size_t) i] = x; } return v; }
std::vector<float> sine (double hz, double peak, size_t n = 24000) { std::vector<float> x (n); for (size_t i = 0; i < n; ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kFs) * std::min (1.0, (double) i / 2400.0)); return x; }
double line (const std::vector<float>& y, double hz) { std::complex<double> z = 0; const size_t half = y.size() / 2; double sum = 0; for (size_t i = half; i < y.size(); ++i) { const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) (i - half) / (double) half); sum += w; z += w * (double) y[i] * std::polar (1.0, -2.0 * kPi * hz * (double) i / kFs); } return 2.0 * std::abs (z) / sum; }
double tone (const EffectDef& d, const Set& set, double hz, double peak = 0.001) { return 20.0 * std::log10 (line (through (d, dials (d, set), sine (hz, peak)), hz) / peak + 1e-12); }
double bend (const EffectDef& d, const Set& set, double hz, double peak, int harmonic) { const auto y = through (d, dials (d, set), sine (hz, peak)); return 20.0 * std::log10 (line (y, harmonic * hz) / line (y, hz) + 1e-9); }

// The circuit by itself, in volts.
struct Circuit
{
    const amp::lane::LaneData& d; amp::Network n; std::vector<double> rest;
    Circuit (const amp::lane::LaneData& data, const Set& set, std::vector<std::string> watch = {}) : d (data)
    {
        amp::Network::Options o; o.watch = { d.amp.speaker }; for (auto& w : watch) o.watch.push_back (w); o.fluxLimit = d.core; n.prepare (d.amp, 192000.0, o);
        std::vector<float> front, inner ((size_t) (d.amp.numKnobs - d.shown)); for (int i = 0; i < d.shown; ++i) { float v = d.amp.knobs[i].def; for (const auto& [k, x] : set) if (std::strcmp (k, d.amp.knobs[i].id) == 0) v = x; front.push_back (v); }
        if (d.derive != nullptr) d.derive (front.data(), inner.data()); front.insert (front.end(), inner.begin(), inner.end());
        for (int i = 0; i < d.amp.numKnobs; ++i) if (d.amp.knobs[i].choices != nullptr) n.setSwitch (i, (int) front[(size_t) i]); else n.setPosition (i, front[(size_t) i] / 10.0);
        n.refresh(); check (std::string (d.amp.id) + ": comes to rest", n.solveDc (rest), 1, 1);
    }
    double volts (const char* node) const { return rest[(size_t) n.node (node)]; }
    // Lowest and highest volts at a node for a tone at the jack.
    std::pair<double, double> swing (const char* node, double peak, double hz) { n.start (rest); const int k = n.node (node); double low = 1e9, high = -1e9; for (int i = 0; i < 57600; ++i) { n.step (peak * std::sin (2.0 * kPi * hz * i / 192000.0) * std::min (1.0, i / 19200.0)); if (i > 38400) { low = std::min (low, n.voltage (k)); high = std::max (high, n.voltage (k)); } } return { low, high }; }
    double gainDb (const char* node, double peak, double hz) { const auto [a, b] = swing (node, peak, hz); return 20.0 * std::log10 (0.5 * (b - a) / peak); }
};

void sadowsky (const EffectDef& d)
{
    const Set flat { { "bass", 0.0f }, { "treble", 0.0f } }; const double middle = tone (d, flat, 700.0);
    for (const double hz : { 31.0, 50.0, 200.0, 4000.0, 15000.0 }) check ("Sadowsky: flat with both dials at 0, dB at " + std::to_string ((int) hz), tone (d, flat, hz) - middle, -1.5, 1.5);
    check ("Sadowsky: 18 dB at 40 Hz", tone (d, with (flat, { { "bass", 10.0f } }), 40.0) - tone (d, flat, 40.0), 16.5, 20.0); check ("Sadowsky: 18 dB at 4 kHz", tone (d, with (flat, { { "treble", 10.0f } }), 4000.0) - tone (d, flat, 4000.0), 16.5, 20.0);
    check ("Sadowsky: Bass leaves 4 kHz alone", tone (d, with (flat, { { "bass", 10.0f } }), 4000.0) - tone (d, flat, 4000.0), -0.7, 0.7); check ("Sadowsky: Treble leaves 40 Hz alone", tone (d, with (flat, { { "treble", 10.0f } }), 40.0) - tone (d, flat, 40.0), -0.7, 1.0);
    Circuit c (amp::lane::twoBoosts(), {}); check ("Sadowsky: the first transistor stands in the middle of its nine volts", c.volts ("d1"), 4.0, 6.0); check ("Sadowsky: one divider for both gates", c.volts ("g2"), 0.7, 0.9);
    Circuit hot (amp::lane::twoBoosts(), { { "bass", 10.0f }, { "treble", 0.0f } }, { "d2" }); const auto [low, high] = hot.swing ("d2", 0.5, 60.0); check ("Sadowsky: the second transistor cannot leave the nine volts", high - low, 4.0, 9.0);
}
void alembic (const EffectDef& d)
{
    const Set all { { "volumeA", 10.0f }, { "bassA", 10.0f }, { "middleA", 10.0f }, { "trebleA", 10.0f } }; Circuit c (amp::lane::stillHouse(), with (all, { { "into", 1.0f } })); check ("F-2B: 8 mV for 1 V at 1 kHz into a line input, dB", c.gainDb ("out", 0.0005, 1000.0), 42.0 - 3.5, 42.0 + 3.5);
    { Circuit open (amp::lane::stillHouse(), all); const auto [low, high] = open.swing ("out", 0.4, 1000.0); check ("F-2B: 150 V from peak to peak", high - low, 135.0, 165.0); }
    // The curves of the data sheet, as read from it, against their own value at 1 kHz: bass, middle, treble
    const struct { float b, m, t; double db[5]; } sheet[] { { 10, 10, 10, { 6.7, 3.7, -4.0, 5.8, 5.6 } }, { 0, 10, 10, { -12.6, -9.3, -3.5, 6.3, 5.3 } }, { 10, 10, 3, { 15.1, 10.2, 2.6, 0.7, 0.9 } }, { 3, 10, 3, { 0.5, 2.1, 1.4, 1.9, 1.4 } } }; const double at5[] { 31.0, 100.0, 400.0, 4000.0, 8000.0 };
    for (const auto& s : sheet) { const Set v { { "volumeA", 10.0f }, { "bassA", s.b }, { "middleA", s.m }, { "trebleA", s.t } }; const double one = tone (d, v, 1000.0, 0.0001); for (int i = 0; i < 5; ++i) check ("F-2B: curve " + std::to_string ((int) s.b) + "-" + std::to_string ((int) s.m) + "-" + std::to_string ((int) s.t) + " at " + std::to_string ((int) at5[i]) + " Hz against the data sheet, dB", tone (d, v, at5[i], 0.0001) - one - s.db[i], s.b == 10 && s.t == 10 ? -6.0 : -3.0, 3.0); }
    check ("F-2B: jack 2 takes 6 dB", tone (d, {}, 400.0) - tone (d, { { "jackA", 1.0f } }, 400.0), 5.5, 7.5); check ("F-2B: Bright lifts 6 kHz with the Volume low, dB", tone (d, { { "volumeA", 3.0f }, { "brightA", 1.0f } }, 6000.0) - tone (d, { { "volumeA", 3.0f } }, 6000.0), 8.0, 18.0);
    check ("F-2B: B is another A", tone (d, { { "route", 1.0f } }, 400.0) - tone (d, {}, 400.0), -0.1, 0.1); check ("F-2B: both on the mono output are as loud as one", tone (d, { { "route", 2.0f } }, 400.0) - tone (d, {}, 400.0), -1.0, 1.0);
    const Set low { { "volumeA", 4.0f }, { "volumeB", 4.0f } }; check ("F-2B: A into B is much louder, dB", tone (d, with (low, { { "route", 3.0f } }), 400.0, 0.0002) - tone (d, low, 400.0, 0.0002), 8.0, 30.0);
    check ("F-2B: and bends, third harmonic against that of A alone, dB", bend (d, with (low, { { "route", 3.0f } }), 110.0, 0.1, 3) - bend (d, low, 110.0, 0.1, 3), 15.0, 100.0);
    check ("F-2B: a low B keeps its fundamental, dB against 100 Hz", tone (d, {}, 31.0) - tone (d, {}, 100.0), -1.0, 1.0); check ("F-2B: a line input takes it", tone (d, { { "into", 1.0f } }, 31.0) - tone (d, { { "into", 1.0f } }, 100.0), -6.0, -2.5);
}
void demeter (const EffectDef& d)
{
    const auto reach = [&] (const char* what, const char* dial, float to, Set set, double hz, double lo, double hi) { check (std::string ("Demeter: ") + what + ", dB", tone (d, with (set, { { dial, to } }), hz) - tone (d, set, hz), lo, hi); };
    reach ("Treble up at 4 kHz", "treble", 10.0f, {}, 4000.0, 5.0, 8.0); reach ("Treble down", "treble", 0.0f, {}, 4000.0, -8.0, -5.0); reach ("Middle up at 500 Hz", "middle", 10.0f, {}, 500.0, 5.0, 8.0); reach ("Middle down", "middle", 0.0f, {}, 500.0, -8.0, -3.5);
    reach ("Bass up at 60 Hz", "bass", 10.0f, {}, 60.0, 7.5, 10.5); reach ("Bass down", "bass", 0.0f, {}, 60.0, -10.5, -6.0); const Set wide { { "bassEq", 1.0f } }; reach ("Bass up at 120 Hz", "bass", 10.0f, wide, 120.0, 7.0, 10.5); reach ("Bass down at 120 Hz", "bass", 0.0f, wide, 120.0, -10.5, -6.0);
    const auto lift = [&] (float eq) { return tone (d, { { "bassEq", eq }, { "bass", 10.0f } }, 240.0) - tone (d, { { "bassEq", eq } }, 240.0); }; check ("Demeter: at 120 Hz the Bass reaches higher, dB at 240 Hz", lift (1.0f) - lift (0.0f), 2.5, 7.0);
    reach ("Presence at most", "presence", 10.0f, {}, 18000.0, 9.0, 13.0); reach ("Presence from 2 kHz", "presence", 10.0f, {}, 2000.0, 1.8, 4.5); reach ("Presence from 4 kHz", "presence", 10.0f, { { "presenceEq", 1.0f } }, 4000.0, 1.8, 4.5); reach ("Bright", "bright", 1.0f, {}, 8000.0, 6.0, 14.0); reach ("the Low input", "input", 1.0f, {}, 400.0, -7.5, -5.5);
    const Set studio { { "output", 1.0f } }, flat { { "output", 2.0f } }; for (const double hz : { 31.0, 1000.0, 15000.0 }) check ("Demeter: the transformer changes little while it is not full, dB", tone (d, studio, hz) - tone (d, {}, hz), -0.8, 0.8);
    check ("Demeter: the flat output does not know the tone controls", tone (d, with (flat, { { "bass", 10.0f }, { "treble", 0.0f }, { "volume", 2.0f } }), 60.0) - tone (d, flat, 60.0), -1.5, 1.5);
    check ("Demeter: 22 dBu at 20 Hz are the end of its core: third harmonic, dB", bend (d, with (studio, { { "volume", 9.5f }, { "bass", 10.0f } }), 24.0, 0.3, 3) - bend (d, { { "volume", 9.5f }, { "bass", 10.0f } }, 24.0, 0.3, 3), 3.0, 60.0);
}
void avalon (const EffectDef& d)
{
    const Set off { { "tone", 0.0f } }; Circuit c (amp::lane::sixCurves(), with (off, { { "boost", 0.0f } })); check ("U5: +2 dB at least", c.gainDb ("out", 0.1, 1000.0), 1.6, 2.4); double before = tone (d, with (off, { { "boost", 0.0f } }), 1000.0);
    for (int i = 1; i < 11; ++i) { const double now = tone (d, with (off, { { "boost", (float) i } }), 1000.0); check ("U5: step " + std::to_string (i) + " of Boost, dB", now - before, 2.7, 3.3); before = now; }
    // Page 3 of the manual, as read from it: Hz and dB, each against their own mean
    const struct { int curve; std::vector<std::pair<double, double>> at; double most; } page[] { { 1, { { 34, 0.5 }, { 100, -2.5 }, { 300, -6.0 }, { 700, -7.0 }, { 2000, -5.8 }, { 5000, -3.2 }, { 10000, -1.4 } }, 1.5 }, { 2, { { 30, 1.0 }, { 100, -1.5 }, { 300, -8.0 }, { 500, -14.0 }, { 1000, -14.0 }, { 3000, -4.0 }, { 10000, 0.3 } }, 2.0 },
        { 3, { { 34, 0.6 }, { 100, -0.4 }, { 300, -2.6 }, { 1000, -4.0 }, { 3000, -3.4 }, { 5000, -2.4 }, { 10000, -0.8 } }, 1.2 }, { 4, { { 34, 0.8 }, { 100, 1.5 }, { 500, 1.4 }, { 1000, 1.0 }, { 3000, -2.3 }, { 6000, -4.2 }, { 10000, -1.0 } }, 1.5 },
        { 5, { { 100, -6.0 }, { 300, 0.0 }, { 1000, 2.2 }, { 5000, 2.5 }, { 15000, 2.5 } }, 1.5 }, { 6, { { 100, -6.0 }, { 300, 0.0 }, { 1000, 2.2 }, { 5000, 2.0 }, { 10000, 0.8 }, { 18000, -2.8 } }, 2.0 } };
    for (const auto& p : page) { std::vector<double> got; double mean = 0.0; for (const auto& [hz, db] : p.at) { got.push_back (tone (d, { { "curve", (float) (p.curve - 1) } }, hz) - db); mean += got.back() / (double) p.at.size(); } for (size_t i = 0; i < got.size(); ++i) check ("U5: curve " + std::to_string (p.curve) + " at " + std::to_string ((int) p.at[i].first) + " Hz against page 3, dB", got[i] - mean, -p.most, p.most); }
    check ("U5: the hole of curve 2, dB", tone (d, { { "curve", 1.0f } }, 700.0) - tone (d, { { "curve", 1.0f } }, 30.0), -28.0, -18.0);
    for (const auto& [place, hz] : { std::pair<float, double> { 1.0f, 1800.0 }, { 2.0f, 8000.0 } }) check ("U5: High cut, 3 dB down where it says", tone (d, with (off, { { "highCut", place } }), hz) - tone (d, off, hz), -3.6, -2.4);
    Circuit full (amp::lane::sixCurves(), with (off, { { "boost", 10.0f } })); const auto [low, high] = full.swing ("out", 1.2, 200.0); check ("U5: 28 dBu at most, volts", 0.5 * (high - low), 25.0, 29.0); check ("U5: clean at the default, dB at the third", bend (d, {}, 98.0, 0.5, 3), -200.0, -90.0);
}

// A finger on a bass, low B to a high one, half a second each.
std::vector<float> fingers (double seconds, double peak) { std::vector<float> x ((size_t) (seconds * kFs)); double top = 0; const double notes[] { 30.87, 41.2, 55.0, 98.0 }; for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs, u = std::fmod (t, 0.5), f = notes[(size_t) (t / 0.5) % 4]; double y = 0; for (int k = 1; k < 24; ++k) y += std::exp (-(1.5 + 0.35 * k) * u) * std::sin (2.0 * kPi * f * k * t + k) / (k < 4 ? 2.0 : (double) k * k / 6.0); x[i] = (float) (y * std::min (1.0, u * 200.0)); top = std::max (top, std::abs (y)); } for (float& v : x) v = (float) (v * peak / top); return x; }

void every (const EffectDef& d)
{
    const auto& id = d.info.id; const auto phrase = fingers (2.0, 0.18), loud = fingers (2.0, 0.6); check (id + ": stands in bass amps, preamplifiers", kindOf (id).name == "Preamp" && forBass (id), 1, 1); check (id + ": asks for no cabinet", cabinetFor (id).empty(), 1, 1);
    const auto y = through (d, dials (d, {}), phrase); check (id + ": default against bypass, dB", rmsDb (y) - rmsDb (phrase), -1.0, 1.0);
    // every dial and switch, end to end; a little noise on the strings for those that work above them
    auto bright = phrase; { unsigned seed = 5; for (float& v : bright) { seed = seed * 1664525u + 1013904223u; v += 0.02f * ((float) (seed >> 8) / 8388608.0f - 1.0f); } }
    for (size_t p = 0; p < d.info.params.size(); ++p)
    {
        const auto& s = d.info.params[p]; double most = 0.0; for (const float route : { 0.0f, 3.0f }) { auto v = dials (d, {}); if (id == "amp.still-house" && s.id != "route") v[0] = route; if (s.id == "presenceEq") v[(size_t) at (d, "presence")] = 6.0f; if (s.id == "brightA") v[(size_t) at (d, "volumeA")] = 3.0f; std::vector<std::vector<double>> seen; for (float x = s.min; x <= s.max; x += s.choices.empty() ? s.max - s.min : 1.0f) { v[p] = x; seen.push_back (bands (through (d, v, bright))); } for (size_t i = 0; i < seen.size(); ++i) for (size_t k = 0; k < i; ++k) most = std::max (most, apart (seen[i], seen[k])); if (id != "amp.still-house") break; }
        check (id + ": " + s.id + " does something, dB", most, 0.5, 300.0);
    }
    // what comes back from above 24 kHz
    for (const float route : { 0.0f, 3.0f })
    {
        if (route > 0.0f && id != "amp.still-house") break; auto v = dials (d, {}); if (route > 0.0f) v[0] = route; constexpr double hz = 997.0; std::vector<float> t (48000 + 14400); for (size_t i = 0; i < t.size(); ++i) t[i] = (float) (0.25 * std::sin (2.0 * kPi * hz * (double) i / kFs)); const auto z = through (d, v, t); double power = 0.0, most = 0.0; std::vector<double> part (48000);
        for (size_t i = 0; i < part.size(); ++i) { const double a = 2.0 * kPi * (double) i / (double) part.size(); part[i] = z[i + 14400] * (0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2.0 * a) - 0.01168 * std::cos (3.0 * a)); power += part[i] * part[i]; }
        for (int n = 25; n < 170; ++n) { double f = std::fmod (n * hz, kFs); if (f > 0.5 * kFs) f = kFs - f; if (f < 100.0 || f > 20000.0 || std::abs (f - hz * std::round (f / hz)) < 25.0) continue; std::complex<double> s; for (size_t i = 0; i < part.size(); ++i) s += part[i] * std::polar (1.0, -2.0 * kPi * f * (double) i / kFs); most = std::max (most, std::norm (s) * 2.0 * 2.0044 / (double) part.size()); }
        check (id + ": the loudest that came back from above 24 kHz, dB", 10.0 * std::log10 (std::max (most, 1e-20) / power), -300.0, -60.0); std::printf ("%-20s alias %.0f dB\n", id.c_str(), 10.0 * std::log10 (std::max (most, 1e-20) / power));
    }
    // anything at the input, everything up; then silence; then the same as fresh
    auto fx = d.create(); fx->prepare (kFs, 240); for (size_t i = 0; i < d.info.params.size(); ++i) { const auto& s = d.info.params[i]; fx->setParameter ((int) i, s.unit == Unit::decibel ? s.def : s.max); } fx->reset();
    std::vector<float> l ((size_t) (1.2 * kFs)); unsigned seed = 9; for (size_t i = 0; i < l.size(); ++i) { seed = seed * 1664525u + 1013904223u; const double t = (double) i / kFs; l[i] = t < 0.3 ? ((int) (t * 200.0) % 2 ? 4.0f : -4.0f) : t < 0.6 ? (float) (seed >> 8) / 8388608.0f - 1.0f : t < 0.9 ? 2.0f : 0.0f; } l[5000] = std::numeric_limits<float>::quiet_NaN(); l[9000] = std::numeric_limits<float>::infinity(); auto r = l; for (float& x : r) x *= -0.5f;
    play (*fx, l, r); double top = 0.0; bool finite = true; for (const auto* s : { &l, &r }) for (const float x : *s) { finite = finite && std::isfinite (x); top = std::max (top, (double) std::abs (x)); } check (id + ": numbers all the way", finite, 1, 1); check (id + ": bounded", top, 0.05, 8.0);
    std::vector<float> still ((size_t) (4.0 * kFs), 0.0f), other = still; play (*fx, still, other); check (id + ": falls quiet, dBFS", rmsDb (still, 3.0), -300.0, -100.0);
    auto a = phrase, b = phrase; for (size_t i = 0; i < d.info.params.size(); ++i) fx->setParameter ((int) i, d.info.params[i].def); fx->reset(); play (*fx, a, b); double off = 0.0; for (size_t i = 0; i < a.size(); ++i) off = std::max (off, (double) std::abs (a[i] - y[i])); check (id + ": after reset() as fresh", off, 0.0, 1.0e-4);
    check (id + ": a loud bass keeps its lows, dB at 31 Hz against a soft one", rmsDb (through (d, dials (d, {}), sine (30.87, 0.35))) - rmsDb (through (d, dials (d, {}), sine (30.87, 0.035))), 14.0, 20.5);
}
} // namespace

int main (int argc, char** argv)
{
#if defined (_M_X64) || defined (__x86_64__)
    _mm_setcsr (_mm_getcsr() | 0x8040u);
#endif
    Registry all; registerAll (all);
    if (argc > 1 && std::strcmp (argv[1], "--cost") == 0)
    {
        for (const auto* lane : kFive) for (int route = 0; route < (lane == &amp::lane::stillHouse() ? 4 : 1); ++route)
        {
            const auto& d = *all.find (lane->amp.id); auto v = dials (d, {}); if (lane == &amp::lane::stillHouse()) v[0] = (float) route; const auto x = fingers (2.0, 0.18); const auto y = through (d, v, x); auto fx = d.create(); fx->prepare (kFs, 240); for (size_t i = 0; i < v.size(); ++i) fx->setParameter ((int) i, v[i]); fx->reset();
            double best = 1e9; for (int k = 0; k < 8; ++k) { auto a = fingers (0.5, 0.18), b = a; const auto t = std::chrono::steady_clock::now(); play (*fx, a, b); best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count()); } std::printf ("%-18s %d  %.1f %% of a core, default against bypass %.2f dB\n", lane->amp.id, route, 200.0 * best, rmsDb (y) - rmsDb (x));
        }
        return 0;
    }
    sadowsky (*all.find ("amp.two-boosts")); alembic (*all.find ("amp.still-house")); demeter (*all.find ("amp.harvest-bass")); avalon (*all.find ("amp.six-curves")); for (const auto* lane : kFive) every (*all.find (lane->amp.id));
    std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
