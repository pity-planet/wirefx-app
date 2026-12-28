// The transistor combo with two channels and two loudspeakers (TwoCone.cpp): its circuits at rest, how much it makes of the level on its data
// plate, the dials against the ranges printed for the older one, the wandering delay of the right side, the vibrato, the springs, and that it
// stays clean, finite and the same after reset().
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/effects/amp/Network.h"
#include "../Source/dsp/effects/amp/TwoCone.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <limits>
#include <map>
#include <string>
#include <vector>
#if defined (_M_X64) || defined (__x86_64__)
 #include <xmmintrin.h>
#endif

using namespace mr;
namespace
{
constexpr double kPi = 3.14159265358979323846;
int total = 0, failed = 0; bool say = false;
void check (const std::string& what, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; if (! ok) ++failed; if (! ok || say) std::printf ("%s  %-92s %.4g, wanted %.4g to %.4g\n", ok ? "ok  " : "FAIL", what.c_str(), got, lo, hi); }

struct Circuit
{
    amp::Network net; std::vector<double> rest;
    Circuit (const amp::BlockData& d, std::vector<std::string> watch) { amp::Network::Options o; o.watch = std::move (watch); net.prepare (d, 192000.0, o); net.refresh(); check (std::string (d.id) + ": comes to rest", net.solveDc (rest), 1, 1); net.start (rest); }
    double volts (const char* node) const { return rest[(size_t) net.node (node)]; }
    void set (const std::map<int, double>& dials) { for (const auto& [i, v] : dials) net.setPosition (i, v); net.refresh(); net.start (rest); }
    double gain (double hz, double volts, const char* node = "out")
    {
        net.start (rest); const int turn = (int) (192000.0 / hz + 0.5), whole = std::max (8, (int) (0.02 * hz)) * turn, settle = std::max (whole, 38400 / turn * turn), k = net.node (node); std::complex<double> h;
        for (int i = 0; i < settle + whole; ++i) { const double a = 2.0 * kPi * i / turn; net.step (volts * std::sin (a)); if (i >= settle) h += (net.voltage (k) - rest[(size_t) k]) * std::polar (2.0 / whole, -a); }
        return 20.0 * std::log10 (std::abs (h) / volts);
    }
};

using Dials = std::map<std::string, float>;
struct Sound { std::vector<float> l, r; };
const EffectDef& def (const char* id = "amp.two-cone-120") { static Registry all = [] { Registry r; registerAll (r); return r; }(); return *all.find (id); }
void put (Effect& e, const Dials& dials) { const auto& p = def().info.params; for (const auto& [id, v] : dials) for (size_t i = 0; i < p.size(); ++i) if (p[i].id == id) e.setParameter ((int) i, v); }
std::unique_ptr<Effect> make (const Dials& dials, double fs = 48000.0) { auto e = def().create(); e->prepare (fs, 256); const auto& p = def().info.params; for (size_t i = 0; i < p.size(); ++i) e->setParameter ((int) i, p[i].def); put (*e, dials); e->reset(); return e; }
Sound play (Effect& e, const std::vector<float>& in) { Sound s { in, in }; for (size_t i = 0; i < in.size(); i += 256) { Block b; b.left = s.l.data() + i; b.right = s.r.data() + i; b.numSamples = (int) std::min<size_t> (256, in.size() - i); e.process (b); } return s; }
Sound play (const Dials& dials, const std::vector<float>& in, double fs = 48000.0) { auto e = make (dials, fs); return play (*e, in); }
std::vector<float> sine (double hz, double db, double seconds, double fs = 48000.0) { std::vector<float> v ((size_t) (seconds * fs)); const double a = std::pow (10.0, db / 20.0); for (size_t i = 0; i < v.size(); ++i) v[i] = (float) (a * std::sin (2.0 * kPi * hz * (double) i / fs)); return v; }
double level (const std::vector<float>& v, size_t from, size_t to) { double s = 0.0; for (size_t i = from; i < to; ++i) s += (double) v[i] * v[i]; return 10.0 * std::log10 (s / (double) (to - from) + 1.0e-30); }

// How far `later` lies behind `first`, in ms, all along two sines of the same tone: zero crossings, taken together over whole turns.
std::vector<double> behind (const std::vector<float>& first, const std::vector<float>& later, double hz)
{
    const auto rises = [] (const std::vector<float>& v) { std::vector<double> at; for (size_t i = 2400; i < v.size(); ++i) if (v[i - 1] < 0.0f && v[i] >= 0.0f) at.push_back ((double) i - v[i] / (v[i] - v[i - 1])); return at; };
    const auto a = rises (first), b = rises (later); std::vector<double> d; double last = 1.2; const double turn = 1000.0 / hz;
    for (size_t k = 0; k < std::min (a.size(), b.size()); ++k) { double x = (b[k] - a[k]) / 48.0; while (x - last > 0.5 * turn) x -= turn; while (last - x > 0.5 * turn) x += turn; d.push_back (x); last = x; }
    return d;
}
// Turns a second of what goes up and down, from its crossings of the middle.
double turns (const std::vector<double>& d, double hz)
{
    const auto [lo, hi] = std::minmax_element (d.begin() + (long) d.size() / 3, d.end()); const double mid = 0.5 * (*lo + *hi); int n = 0; double first = 0, last = 0;
    for (size_t i = d.size() / 3 + 1; i < d.size(); ++i) if (d[i - 1] < mid && d[i] >= mid) { if (n++ == 0) first = (double) i; last = (double) i; } return n > 1 ? (n - 1) / ((last - first) / hz) : 0.0;
}
// The loudest tone that is no harmonic, against the fundamental: 1 kHz, over one second.
double foreign (const std::vector<float>& v, double hz)
{
    const size_t n = 48000, from = v.size() - n; std::vector<double> w (n); for (size_t i = 0; i < n; ++i) { const double a = 2.0 * kPi * (double) i / (double) n; w[i] = v[from + i] * (0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2.0 * a) - 0.01168 * std::cos (3.0 * a)); }
    const auto at = [&] (double f) { const double c = 2.0 * std::cos (2.0 * kPi * f / 48000.0); double s1 = 0, s2 = 0; for (const double x : w) { const double s = x + c * s1 - s2; s2 = s1; s1 = s; } return std::sqrt (std::max (0.0, s1 * s1 + s2 * s2 - c * s1 * s2)); };
    const double base = at (hz); double worst = 0.0; for (double f = 60.0; f < 20000.0; f += 1.0) if (std::abs (std::remainder (f, hz)) > 8.0) { if ((int) f % 7 && f > 4000.0) continue; worst = std::max (worst, at (f)); } return 20.0 * std::log10 (worst / base + 1.0e-12);
}

void circuits()
{
    Circuit a (amp::cone::firstChannel(), { "d1", "s1", "d2", "s2", "out" }), b (amp::cone::secondChannel(), { "d1", "s1", "d2", "s2", "d6", "s6", "vt", "out" }), m (amp::cone::mixer(), { "outL", "outR", "pa", "pb" });
    // Every stage rests where it can swing both ways.
    for (const char* n : { "d1", "d2" }) check (std::string ("channel 1, volts at ") + n, a.volts (n), 9.0, 20.0);
    for (const char* n : { "d1", "d2", "d6" }) check (std::string ("channel 2, volts at ") + n, b.volts (n), 9.0, 17.0);
    // Service notes, September 2000: -30 dBu (24.5 mV) is the nominal level at the jack. With everything up that is enough for 21.9 V, 60 W into 8 ohm.
    m.set ({ { 0, 5.0e-6 }, { 1, 1.0 } }); const double rest = m.gain (1000.0, 0.1, "pa") + 20.0 * std::log10 (0.909 * 21.61 * 15.47); b.set ({ { 0, 1.0 }, { 1, 1.0 }, { 2, 1.0 }, { 3, 1.0 }, { 4, 1.0 }, { 5, 0.0 }, { 6, 1.0 } });
    check ("channel 2 all up: mV at the jack for 60 W, 1 kHz", 21.9 / std::pow (10.0, (b.gain (1000.0, 0.001) + rest) / 20.0) * 1000.0, 8.0, 24.5);
    // Fifth edition, volume in the middle: Treble 17 dB at 10 kHz, Middle 13 dB at 350 Hz, Bass 14 dB at 50 Hz, Bright 5 dB at 10 kHz. This one has other
    // capacitors (150 and 330 pF for 120 and 220, 47 nF), so near them and not at them; what the others stood at is not printed.
    const auto range = [&] (int dial, double hz, double from, double to) { std::map<int, double> d { { 0, 1.0 }, { 1, 0.5 }, { 2, 0.5 }, { 3, 0.5 }, { 4, 0.5 }, { 6, 1.0 } }; d[dial] = from; b.set (d); const double lo = b.gain (hz, 0.001); d[dial] = to; b.set (d); return b.gain (hz, 0.001) - lo; };
    check ("Treble, dB at 10 kHz", range (2, 10000.0, 0.0, 1.0), 14.0, 26.0); check ("Middle, dB at 350 Hz", range (3, 350.0, 0.0, 1.0), 6.0, 16.0); check ("Bass, dB at 50 Hz", range (4, 50.0, 0.0, 1.0), 11.0, 22.0); check ("Bright, dB at 10 kHz", range (0, 10000.0, 1.0, 1.0e-7), 3.5, 7.0);
    // A low B stays where the lows are
    b.set ({ { 0, 1.0 }, { 1, 0.5 }, { 2, 0.5 }, { 3, 0.5 }, { 4, 0.5 } }); check ("31 Hz against 62 Hz, dB", b.gain (31.0, 0.001) - b.gain (62.0, 0.001), -3.0, 1.0);
    // Distortion: more gain for soft notes with the dial, and an end for loud ones
    for (const double d : { 0.0, 0.5, 1.0 }) { b.set ({ { 5, d }, { 6, 5.0e-6 } }); check ("distortion at " + std::to_string (d) + ": 0.3 V against 1 mV, dB", b.gain (1000.0, 0.3, "vt") - b.gain (1000.0, 0.001, "vt"), d < 0.1 ? -14.0 : -30.0, d < 0.1 ? -4.0 : -10.0); }
    check ("no step without a solution", (double) (a.net.stats().failures + b.net.stats().failures + m.net.stats().failures), 0, 0);
    // Off: both sides alike. Chorus: the plain sound of the right side is shut.
    const double l = m.gain (1000.0, 0.1, "pa"), r = m.gain (1000.0, 0.1, "pb"); check ("chorus off: right against left, dB", r - l, -0.6, 0.1); m.set ({ { 0, 1.0 }, { 1, 5.0e-6 } }); check ("chorus on: plain sound on the right against left, dB", m.gain (1000.0, 0.1, "pb") - m.gain (1000.0, 0.1, "pa"), -200.0, -45.0);
}

void chorus()
{
    const auto tone = sine (400.0, -24.0, 9.0); const auto off = play ({ { "chorus", 1 }, { "reverb", 0 } }, tone), on = play ({ { "chorus", 2 }, { "reverb", 0 } }, tone);
    double most = 0.0; for (size_t i = 0; i < tone.size(); ++i) most = std::max (most, (double) std::abs (off.l[i] - on.l[i])); check ("chorus: the left side stays as it is, largest difference in dB", 20.0 * std::log10 (most + 1.0e-12), -300.0, -60.0);
    check ("chorus: right as loud as left, dB", level (on.r, 96000, tone.size()) - level (on.l, 96000, tone.size()), -3.0, 3.0);
    const auto d = behind (off.r, on.r, 400.0); const auto [lo, hi] = std::minmax_element (d.begin() + (long) d.size() / 3, d.end());
    check ("chorus: shortest delay, ms", *lo, 0.9, 1.7); check ("chorus: longest delay, ms", *hi, 6.0, 8.5); check ("chorus: turns a second", turns (d, 400.0), 0.45, 0.80);
    // Not a triangle: the short end is passed slowly in time, the way out is long
    int brief = 0, all = 0; for (size_t i = d.size() / 3; i < d.size(); ++i) { ++all; if (d[i] < 0.5 * (*lo + *hi)) ++brief; } check ("chorus: share of the time in the shorter half of the delay", (double) brief / all, 0.52, 0.80);
    // The dials of the vibrato leave it alone, as the manual says
    const auto other = play ({ { "chorus", 2 }, { "reverb", 0 }, { "speed", 9 }, { "depth", 9 } }, tone); double apart = 0.0; for (size_t i = 0; i < tone.size(); ++i) apart = std::max (apart, (double) std::abs (on.r[i] - other.r[i])); check ("chorus: Speed and Depth do nothing", apart, 0, 0);
    for (const auto& [speed, from, to] : { std::tuple { 0.0f, 1.6, 2.6 }, std::tuple { 10.0f, 6.5, 11.5 } })
    { const auto v = play ({ { "chorus", 0 }, { "reverb", 0 }, { "speed", speed }, { "depth", 10 } }, tone); check ("vibrato at " + std::to_string ((int) speed) + ": turns a second (printed for the older one: 500 to 120 ms)", turns (behind (off.r, v.r, 400.0), 400.0), from, to); }
    const auto still = play ({ { "chorus", 0 }, { "reverb", 0 }, { "depth", 0 } }, tone); const auto s = behind (off.r, still.r, 400.0); const auto [a, z] = std::minmax_element (s.begin() + (long) s.size() / 3, s.end()); check ("vibrato at depth 0 does not move, ms", *z - *a, 0.0, 0.02);
    double left = 0.0; for (size_t i = 0; i < tone.size(); ++i) left = std::max (left, (double) std::abs (off.l[i] - still.l[i])); check ("vibrato: the left side stays plain, dB", 20.0 * std::log10 (left + 1.0e-12), -300.0, -60.0);
    // Far below the 100 mV at which it starts the delay stands at its short end
    const auto soft = sine (400.0, -76.0, 6.0); const auto w = behind (play ({ { "chorus", 1 }, { "reverb", 0 } }, soft).r, play ({ { "chorus", 2 }, { "reverb", 0 } }, soft).r, 400.0); const auto [p, q] = std::minmax_element (w.begin() + (long) w.size() / 3, w.end()); check ("a sound below the threshold does not start the chorus, ms", *q - *p, 0.0, 0.05);
    // What comes back between the harmonics. With a depth of 0 the clock stands still, so that the right side can be measured as well
    const auto clean = sine (1000.0, -18.0, 3.0); const auto x = play ({ { "chorus", 0 }, { "depth", 0 } }, clean); check ("1 kHz, left: between the harmonics, dB", foreign (x.l, 1000.0), -300.0, -60.0); check ("1 kHz, right through the delay: between the harmonics, dB", foreign (x.r, 1000.0), -300.0, -60.0);
    const auto dirt = play ({ { "chorus", 1 }, { "distortion", 8 } }, clean); check ("1 kHz, distortion at 8: between the harmonics, dB", foreign (dirt.l, 1000.0), -300.0, -60.0); const auto one = play ({ { "channel", 0 } }, clean); check ("1 kHz, channel 1: between the harmonics, dB", foreign (one.l, 1000.0), -300.0, -60.0);
}

void whole()
{
    const auto tone = sine (440.0, -30.0, 2.0);
    for (const auto& [channel, input] : { std::pair { 0.0f, "input1" }, std::pair { 1.0f, "input2" } }) { const auto h = play ({ { "channel", channel }, { "reverb", 0 }, { "chorus", 1 } }, tone), l = play ({ { "channel", channel }, { "reverb", 0 }, { "chorus", 1 }, { input, 1 } }, tone); check (std::string (input) + ": Low against High, dB (33k against 68k)", level (l.l, 48000, 96000) - level (h.l, 48000, 96000), -9.9, -9.5); }
    // Both channels at once add up, and channel 1 has neither reverb nor chorus
    const auto one = play ({ { "channel", 0 } }, tone), two = play ({ { "channel", 1 }, { "chorus", 1 } }, tone), both = play ({ { "channel", 2 }, { "chorus", 1 } }, tone); double apart = 0.0, sides = 0.0; for (size_t i = 0; i < tone.size(); ++i) { apart = std::max (apart, (double) std::abs (one.l[i] + two.l[i] - both.l[i])); sides = std::max (sides, (double) std::abs (one.l[i] - one.r[i])); }
    check ("both channels: the sum of each, largest difference in dB", 20.0 * std::log10 (apart + 1.0e-12), -300.0, -60.0); check ("channel 1: both sides alike, difference in dB of full scale", 20.0 * std::log10 (sides + 1.0e-12), -300.0, -50.0);
    // Springs: medium decay, 1.75 to 3 s
    std::vector<float> hit (48000 * 5, 0.0f); for (int i = 0; i < 480; ++i) hit[(size_t) i] = (float) (0.05 * std::sin (2.0 * kPi * 500.0 * i / 48000.0)); const auto wet = play ({ { "reverb", 6 }, { "chorus", 1 } }, hit); const double at1 = level (wet.l, 24000, 33600), at2 = level (wet.l, 72000, 81600); check ("springs: seconds for 60 dB", 60.0 / std::max (0.1, at1 - at2), 1.6, 3.1); double both1 = 0.0; for (size_t i = 24000; i < 81600; ++i) both1 = std::max (both1, (double) std::abs (wet.l[i] - wet.r[i])); check ("springs: on both sides alike, dB against the loudest", 20.0 * std::log10 (both1 + 1.0e-12) - at1, -300.0, -10.0);
    // Two amplifiers, one pair of capacitors
    { auto e = make ({ { "volume2", 10 }, { "chorus", 1 } }); play (*e, sine (110.0, -10.0, 0.5)); check ("supply in volts, both sides at full power (40 at rest; the head's drawing: 33.5 at 3.2 A)", e->readout (0), 29.0, 37.5); }
    // Anything at the input stays finite and falls quiet, everything up included
    for (const Dials& d : { Dials {}, Dials { { "channel", 2 }, { "volume1", 10 }, { "volume2", 10 }, { "treble1", 10 }, { "treble2", 10 }, { "bass1", 10 }, { "bass2", 10 }, { "middle1", 10 }, { "middle2", 10 }, { "bright1", 1 }, { "bright2", 1 }, { "distortion", 10 }, { "reverb", 10 } } })
    {
        auto bad = sine (90.0, 12.0, 7.0); bad[1000] = std::numeric_limits<float>::infinity(); bad[2000] = std::numeric_limits<float>::quiet_NaN(); for (size_t i = 24000; i < 30000; ++i) bad[i] = i % 100 < 50 ? 8.0f : -8.0f; for (size_t i = 48000; i < bad.size(); ++i) bad[i] = 0.0f;
        const auto s = play (d, bad); double most = 0.0; bool finite = true; for (size_t i = 0; i < bad.size(); ++i) { finite = finite && std::isfinite (s.l[i]) && std::isfinite (s.r[i]); most = std::max (most, (double) std::max (std::abs (s.l[i]), std::abs (s.r[i]))); } check ("wild input: finite", finite, 1, 1); check ("wild input: bounded", most, 0.0, 3.0); check ("wild input: quiet afterwards, dB", std::max (level (s.l, bad.size() - 24000, bad.size()), level (s.r, bad.size() - 24000, bad.size())), -400.0, -80.0);
    }
    // The same after reset(), and at other rates
    { auto e = make ({}); const auto a = play (*e, tone); e->reset(); const auto b = play (*e, tone); double off = 0.0; for (size_t i = 0; i < tone.size(); ++i) off = std::max (off, (double) std::max (std::abs (a.l[i] - b.l[i]), std::abs (a.r[i] - b.r[i]))); check ("the same after reset()", off, 0, 0); }
    const double here = level (play ({ { "chorus", 1 }, { "reverb", 0 } }, tone).l, 48000, 96000); for (const double fs : { 44100.0, 88200.0, 96000.0, 192000.0 }) { const auto s = play ({ { "chorus", 1 }, { "reverb", 0 } }, sine (440.0, -30.0, 2.0, fs), fs); check ("level at " + std::to_string ((int) fs) + " Hz against 48 kHz, dB", level (s.l, (size_t) fs, 2 * (size_t) fs) - here, -0.2, 0.2); }
}
} // namespace

int main (int argc, char**)
{
#if defined (_M_X64) || defined (__x86_64__)
    _mm_setcsr (_mm_getcsr() | 0x8040u);
#endif
    say = argc > 1; circuits(); chorus(); whole();
    std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
