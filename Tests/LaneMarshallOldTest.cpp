// What the Marshalls of LaneLoudness, LaneBreaker, LaneEighteen and LaneSplit do beyond LaneAmpTest: the jacks, both tremolos, the figures
// that the makers' handbook of the split channel amplifiers prints for the 2205 and 2210 (page 5), and what gets through from the channel that
// is switched off. No original was at hand.
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/effects/amp/Constants.h"
#include "../Source/dsp/effects/amp/LaneThrob.h"
#include "../Source/dsp/effects/amp/Network.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#if defined (_M_X64) || defined (__x86_64__)
 #include <xmmintrin.h>
#endif

using namespace mr;
namespace
{
constexpr double kFs = 48000.0, kRate = 192000.0, kPi = 3.14159265358979323846;
int total = 0, failed = 0; bool say = false;
void check (const std::string& what, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; if (! ok) ++failed; if (! ok || say) std::printf ("%s  %-92s %.4g, wanted %.4g to %.4g\n", ok ? "ok  " : "FAIL", what.c_str(), got, lo, hi); }
double dB (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-12)); }
using Set = std::vector<std::pair<const char*, float>>;

// The circuit by itself: volts at the jack, volts at a node, a resistor for the loudspeaker, a supply that does not give way.
struct Bare
{
    const amp::lane::LaneData& d; amp::Network n; std::vector<float> dial;
    explicit Bare (const amp::lane::LaneData& data) : d (data)
    {
        amp::Network::Options o; o.watch = { d.amp.speaker, d.amp.preampOut, "j" }; o.speakerOhm = 16.0; o.speakerParameter = d.shown - 1; o.fluxLimit = std::sqrt (2.0 * d.amp.ratedWatts * 16.0) / (2.0 * kPi * 70.0); n.prepare (d.amp, kRate, o);
        for (int i = 0; i < d.amp.numKnobs; ++i) dial.push_back (d.amp.knobs[i].def); set ({ { "load", 1.0f } });
    }
    void set (const Set& s) { for (const auto& [id, v] : s) for (int i = 0; i < d.shown; ++i) if (std::strcmp (id, d.amp.knobs[i].id) == 0) dial[(size_t) i] = v; }
    double tone (double hz, double volts, const char* node, double* distortion = nullptr)
    {
        d.derive (dial.data(), dial.data() + d.shown); for (int i = 0; i < d.amp.numKnobs; ++i) if (d.amp.knobs[i].choices != nullptr) n.setSwitch (i, (int) dial[(size_t) i]); else n.setPosition (i, dial[(size_t) i] / 10.0);
        n.refresh(); std::vector<double> rest; if (! n.solveDc (rest)) return -1.0; n.start (rest); n.setIdleCurrent (1.0);
        const int turn = (int) (kRate / hz + 0.5), settle = std::max (1, (int) (0.3 * kRate / turn)) * turn, whole = std::max (1, (int) (0.06 * kRate / turn)) * turn, at = n.node (node); std::complex<double> z[8] {};
        for (int i = 0; i < settle + whole; ++i) { const double a = 2.0 * kPi * i / turn; n.step (volts * std::sqrt (2.0) * std::sin (a) * std::min (1.0, i / (0.1 * kRate))); if (i >= settle) for (int h = 1; h < 8; ++h) z[h] += n.voltage (at) * std::polar (std::sqrt (2.0) / whole, -a * h); }
        if (distortion != nullptr) { double s = 0.0; for (int h = 2; h < 8; ++h) s += std::norm (z[h]); *distortion = 100.0 * std::sqrt (s) / std::abs (z[1]); }
        return std::abs (z[1]);
    }
    double swing (const char* id, double hz) { set ({ { id, 0.0f } }); const double a = tone (hz, 1.0e-5, d.amp.speaker); set ({ { id, 10.0f } }); return dB (tone (hz, 1.0e-5, d.amp.speaker) / a); }
};

// A quiet tone through a block: the lowest and the highest level it has, and how often it goes up and down.
struct Heard { double low = 1.0e9, high = 0.0, hz = 0.0; double swing() const { return dB (high / low); } };
Heard hear (const EffectDef& d, const Set& set, double hz = 440.0)
{
    auto fx = d.create(); fx->prepare (kFs, 240); for (size_t i = 0; i < d.info.params.size(); ++i) { const auto& p = d.info.params[i]; float v = p.id == "ripple" ? 0.0f : p.def; for (const auto& [n, x] : set) if (p.id == n) v = x; fx->setParameter ((int) i, v); } fx->reset();
    const int n = (int) (3.0 * kFs); std::vector<float> l ((size_t) n), r; for (int i = 0; i < n; ++i) l[(size_t) i] = (float) (0.01 * std::sin (2.0 * kPi * hz * i / kFs)); r = l; for (int i = 0; i < n; i += 240) { Block b; b.left = &l[(size_t) i]; b.right = &r[(size_t) i]; b.numSamples = 240; fx->process (b); }
    std::complex<double> a = 0, b = 0; const double k = 1.0 - std::exp (-2.0 * kPi * 25.0 / kFs); std::vector<double> e; Heard h;
    for (int i = 0; i < n; ++i) { a += k * ((double) l[(size_t) i] * std::polar (2.0, -2.0 * kPi * hz * i / kFs) - a); b += k * (a - b); if (i >= (int) (1.2 * kFs)) { e.push_back (std::abs (b)); h.low = std::min (h.low, e.back()); h.high = std::max (h.high, e.back()); } }
    const double mid = 0.5 * (h.low + h.high); int count = 0; size_t first = 0, last = 0; for (size_t i = 1; i < e.size(); ++i) if (e[i - 1] > mid && e[i] <= mid) { if (count++ == 0) first = i; last = i; } h.hz = count > 1 ? (count - 1) * kFs / (double) (last - first) : 0.0; return h;
}
struct Moved { double low = 1.0e9, high = -1.0e9; };
Moved watch (amp::lane::Sweep& s, int which, double seconds) { Moved m; for (int i = 0; i < (int) (seconds * kFs); ++i) { s.next(); m.low = std::min (m.low, s.volts[which]); m.high = std::max (m.high, s.volts[which]); } return m; }
} // namespace

int main (int argc, char**)
{
    say = argc > 1;                                           // anything behind the name: what holds is printed too
#if defined (_M_X64) || defined (__x86_64__)
    _mm_setcsr (_mm_getcsr() | 0x8040u);
#endif
    namespace lane = amp::lane; Registry all; registerAll (all);

    // --- the other polarity of a field effect transistor is the mirror of the one that was there
    for (const double vds : { -3.0, -0.2, 0.1, 2.0, 9.0 }) for (const double vgs : { -1.0, 0.0, 2.0, 7.0 })
    {
        double i, m, g, i2, m2, g2; amp::jfetCurrent (vgs, vds, -1.4e-3, -6.0, i, m, g); amp::jfetCurrent (-vgs, -vds, 1.4e-3, -6.0, i2, m2, g2); check ("P channel against N channel", std::abs (i + i2) + std::abs (m - m2) + std::abs (g - g2), 0.0, 1.0e-15);
        double up, down, x, y; const double h = 1.0e-5; amp::jfetCurrent (vgs, vds + h, -1.4e-3, -6.0, up, x, y); amp::jfetCurrent (vgs, vds - h, -1.4e-3, -6.0, down, x, y); check ("P channel: its slope is the slope of its current", std::abs ((up - down) / (2.0 * h) - g), 0.0, 1.0e-5);
    }

    // --- the jacks: the low one takes half; the cable from I to II brings the second channel in, a little weaker than its own high jack
    for (const auto& [id, circuit, one, two] : { std::tuple<const char*, const lane::LaneData&, const char*, const char*> { "1959", lane::londonLead(), "volumeI", "volumeII" }, { "1962", lane::londonBreaker(), "volumeI", "volumeII" } })
    {
        Bare b (circuit); double v[5]; for (int c = 0; c < 5; ++c) { b.set ({ { "channel", (float) c } }); v[c] = b.tone (500.0, 1.0e-4, circuit.amp.preampOut); }
        check (std::string (id) + ": low against high jack of I, dB", dB (v[1] / v[0]), -6.3, -5.5); check (std::string (id) + ": low against high jack of II, dB", dB (v[3] / v[2]), -6.3, -5.5);
        b.set ({ { "channel", 4.0f }, { one, 0.0f } }); const double second = b.tone (500.0, 1.0e-4, circuit.amp.preampOut); b.set ({ { "channel", 2.0f } }); check (std::string (id) + ": II through the cable against its own jack, dB", dB (second / b.tone (500.0, 1.0e-4, circuit.amp.preampOut)), -3.0, -0.2);
    }
    { Bare b (lane::londonEighteen()); b.set ({ { "channel", 0.0f } }); const double both = b.tone (500.0, 1.0e-4, "pi"); b.set ({ { "channel", 1.0f } }); check ("1974: one half of the first tube against two, dB", dB (b.tone (500.0, 1.0e-4, "pi") / both), -7.0, -4.0); b.set ({ { "channel", 2.0f } }); const double high = b.tone (500.0, 1.0e-4, "pi"); b.set ({ { "channel", 3.0f } }); check ("1974: low against high jack of the tremolo channel, dB", dB (b.tone (500.0, 1.0e-4, "pi") / high), -6.3, -5.5); }

    // --- the oscillators
    {
        float front[2] { 5.0f, 1.0f }; auto s = lane::makeGateSweep ({ 330.0, 0.0, 0.21, 0, 1 }); s->dials (front); s->prepare (kFs); const auto on = watch (*s, 0, 2.0); check ("1962: the gate comes down far enough to open the transistor, volts", on.low, 3.5, 6.0); check ("1962: and up far enough to shut it", on.high, 10.0, 18.0);
        front[1] = 0.0f; s->dials (front); s->restart(); const auto off = watch (*s, 0, 1.0); check ("1962: shut while the pedal is off, volts", off.low, 10.0, 15.0); check ("1962: and still", off.high - off.low, 0.0, 0.02); front[1] = 1.0f; s->dials (front); watch (*s, 0, 1.5); check ("1962: the pedal starts it, volts", watch (*s, 0, 1.0).high - watch (*s, 0, 1.0).low, 3.0, 12.0);
        s->restart(); const auto a = watch (*s, 0, 1.0); s->restart(); const auto b = watch (*s, 0, 1.0); check ("1962: the same after every start", std::abs (a.low - b.low) + std::abs (a.high - b.high), 0.0, 1.0e-9);
    }
    {
        float front[2] { 5.0f, 1.0f }; auto s = lane::makeBaseSweep ({ 440.0, 0.0, 0.05, 8.0, 60.0, 0, 1 }); s->dials (front); s->prepare (kFs); const auto on = watch (*s, 0, 2.0); check ("1962 of 1965: the transistor opens, volts at its stand-in", on.low, 4.0, 6.8); check ("1962 of 1965: and shuts all the way", on.high, 32.0, 32.0); front[1] = 0.0f; s->dials (front); s->restart(); check ("1962 of 1965: apart from the signal without the pedal", watch (*s, 0, 1.0).low, 32.0, 32.0);
    }
    {
        float front[4] { 5.0f, 5.0f, 1.0f, 2.0f }; auto s = lane::makeCathodeSweep ({ 280.0, 0.0, 0.0, 38.0e3, 0, 1, 2, 3, 12u }); s->dials (front); s->prepare (kFs); const auto plate = watch (*s, 0, 1.0), cathode = watch (*s, 1, 1.0); check ("1974: the plate of V3B swings, volts", plate.high - plate.low, 80.0, 200.0); check ("1974: the cathode, volts", cathode.high - cathode.low, 0.2, 1.5);
        front[2] = 0.0f; s->dials (front); s->restart(); watch (*s, 0, 0.5); const auto off = watch (*s, 0, 1.0); check ("1974: still while the pedal is off, volts", off.high - off.low, 0.0, 0.1); front[2] = 1.0f; s->dials (front); watch (*s, 0, 2.0); const auto again = watch (*s, 0, 1.0); check ("1974: the pedal starts it, volts", again.high - again.low, 80.0, 200.0);
    }
    // A quiet note through channel II stays clean while the transistor is shut: it must not open by the signal
    for (const float build : { 0.0f, 1.0f }) { Bare b (lane::londonBreaker()); b.set ({ { "channel", 2.0f }, { "build", build }, { "volumeII", 6.0f }, { "intensity", 10.0f } }); double bent = 0.0; b.tone (500.0, 2.0e-3, "to", &bent); check ("1962: distortion of 2 mV through channel II, %", bent, 0.0, 0.5); }
    const auto& breaker = *all.find ("amp.london-breaker-45"); const auto& eighteen = *all.find ("amp.london-eighteen");
    {
        struct Is { float build; const char* name; double low, high, slow, slower, fast, faster, one; };
        for (const Is& w : { Is { 0.0f, "1962 of 1965", 9.0, 16.0, 3.0, 5.0, 8.0, 12.0, 1.5 }, Is { 1.0f, "1962 reissue", 7.0, 14.0, 1.6, 2.6, 6.0, 8.0, 3.0 } })
        {
            const std::string name = w.name; const auto with = [&w] (float intensity, float speed, float pedal = 1.0f, float channel = 2.0f) { return Set { { "build", w.build }, { "channel", channel }, { "pedal", pedal }, { "intensity", intensity }, { "speed", speed } }; };
            const auto still = hear (breaker, with (10.0f, 5.0f, 0.0f)), full = hear (breaker, with (10.0f, 5.0f)), half = hear (breaker, with (5.0f, 5.0f)); check (name + ": no tremolo without the pedal, dB", still.swing(), 0.0, 0.1); check (name + ": channel II, all of it, dB", full.swing(), w.low, w.high); check (name + ": half way less, dB", half.swing(), 1.0, 0.6 * full.swing()); check (name + ": it only takes away, dB", dB (full.high / still.high), -2.0, 0.3);
            check (name + ": slowest, a second", hear (breaker, with (10.0f, 0.0f)).hz, w.slow, w.slower); check (name + ": fastest, a second", hear (breaker, with (10.0f, 10.0f)).hz, w.fast, w.faster); check (name + ": channel I moves less, dB", hear (breaker, with (10.0f, 5.0f, 1.0f, 0.0f)).swing(), 0.2, w.one);
        }
    }
    {
        double last = 3.0; for (const float x : { 0.0f, 5.0f, 10.0f }) { const auto h = hear (eighteen, { { "channel", 2.0f }, { "intensity", x } }); check ("1974: deeper with the dial, dB", h.swing(), last + 1.0, 45.0); last = h.swing(); } check ("1974: slowest, a second", hear (eighteen, { { "channel", 2.0f }, { "speed", 0.0f } }).hz, 3.0, 4.8); check ("1974: fastest, a second", hear (eighteen, { { "channel", 2.0f }, { "speed", 10.0f } }).hz, 6.2, 8.5);
        check ("1974: still with the pedal, dB", hear (eighteen, { { "channel", 2.0f }, { "pedal", 0.0f } }).swing(), 0.0, 0.1); check ("1974: not in the Normal channel, dB", hear (eighteen, {}).swing(), 0.0, 0.1);
    }

    // --- 2205 and 2210 against page 5 of the handbook. All controls full unless the line there says otherwise; the other channel turned down
    {
        Bare b (lane::splitLead()); const Set full { { "volumeNormal", 10.0f }, { "trebleNormal", 10.0f }, { "bassNormal", 10.0f }, { "gain", 10.0f }, { "volumeBoost", 10.0f }, { "treble", 10.0f }, { "middle", 10.0f }, { "bass", 10.0f }, { "master", 10.0f }, { "presence", 10.0f }, { "reverb", 0.0f } }, moderate { { "gain", 5.0f }, { "volumeBoost", 5.0f }, { "master", 5.0f } };
        for (const float model : { 0.0f, 1.0f })
        {
            const std::string name = model > 0.5f ? "2210" : "2205"; const double ohms = model > 0.5f ? 8.0 : 16.0, rated = std::sqrt ((model > 0.5f ? 100.0 : 50.0) * ohms); b.set ({ { "model", model } }); b.set (full);
            b.set ({ { "channel", 0.0f } }); check (name + ": sensitivity of Normal, mV (handbook 3.5)", 1.0e3 * rated / (b.tone (1000.0, 5.0e-5, "spk") / 5.0e-5), 2.8, 4.4); check (name + ": level in the loop for that, mV (25)", 1.0e3 * rated / (b.tone (1000.0, 5.0e-5, "spk") / b.tone (1000.0, 5.0e-5, "j")), 18.0, 42.0);
            b.set ({ { "channel", 1.0f }, { "volumeNormal", 0.0f } }); check (name + ": sensitivity of Boost, mV (0.12)", 1.0e3 * rated / (b.tone (1000.0, 2.0e-6, "spk") / 2.0e-6), 0.08, 0.25);
            b.set ({ { "channel", 0.0f }, { "volumeNormal", 5.0f }, { "presence", 0.0f } }); const double wanted = model > 0.5f ? 105.0 : 70.0; double lo = 1.0e-4, hi = 1.0, bent = 0.0; for (int i = 0; i < 12; ++i) { const double mid = std::sqrt (lo * hi), v = b.tone (1000.0, mid, "spk", &bent); (v * v / ohms > wanted ? hi : lo) = mid; } check (name + ": distortion at " + std::to_string ((int) wanted) + " W, % (4)", bent, 0.5, 6.0);
        }
        b.set ({ { "model", 0.0f } }); b.set (full); b.set (moderate); b.set ({ { "channel", 0.0f }, { "volumeNormal", 5.0f } }); check ("2205: bass of Normal at 50 Hz, dB (14)", b.swing ("bassNormal", 50.0), 11.5, 17.0); check ("2205: treble of Normal at 10 kHz, dB (35)", b.swing ("trebleNormal", 10000.0), 23.0, 36.0);
        b.set (full); b.set (moderate); b.set ({ { "channel", 1.0f }, { "volumeNormal", 0.0f } }); check ("2205: middle of Boost at 400 Hz, dB (15)", b.swing ("middle", 400.0), 13.0, 17.0); check ("2205: presence at 4 kHz, dB (6)", b.swing ("presence", 4000.0), 3.5, 7.0);
        b.set ({ { "middle", 0.0f } }); check ("2205: treble of Boost at 5 kHz, dB (28)", b.swing ("treble", 5000.0), 26.0, 30.0); check ("2205: bass of Boost at 50 Hz, dB (23)", b.swing ("bass", 50.0), 20.5, 25.0);
        // What gets through of Normal while Boost is on: only low, only with its volume up
        b.set (moderate); b.set ({ { "gain", 0.0f }, { "volumeNormal", 0.0f } }); const double shut = b.tone (80.0, 1.0e-3, "spk"); b.set ({ { "volumeNormal", 10.0f } }); const double low = b.tone (80.0, 1.0e-3, "spk"), high = b.tone (2000.0, 1.0e-3, "spk"); check ("2205: Normal at 80 Hz with Boost on, dB over silence", dB (low / shut), 20.0, 200.0);
        b.set ({ { "channel", 0.0f } }); const double open = b.tone (80.0, 1.0e-3, "spk"), openHigh = b.tone (2000.0, 1.0e-3, "spk"); check ("2205: against Normal itself at 80 Hz, dB", dB (low / open), -40.0, -10.0); check ("2205: and at 2 kHz", dB (high / openHigh), -90.0, -35.0);
    }
    std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
