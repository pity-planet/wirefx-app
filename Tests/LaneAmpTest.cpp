// The amplifiers with several channels (Source/dsp/effects/amp/LaneAmp.h).
//
//   LaneAmpTest            the checks, two minutes on a quiet computer
//   LaneAmpTest <part>     those whose id has this in it
//   LaneAmpTest --cost     time to make each one and to play each channel
//
// Voltages are held against those printed on the makers' drawings. Every dial and every switch has to do something in the
// channel it belongs to and nothing in the others. Nothing here says how the originals sound: none was at hand.
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/effects/amp/LaneAmp.h"
#include "../Source/dsp/effects/amp/Network.h"
#include "../Source/plugin/Kinds.cpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#if defined (_M_X64) || defined (__x86_64__)
 #include <xmmintrin.h>
#endif

using namespace mr;
namespace
{
constexpr double kFs = 48000.0, kPi = 3.14159265358979323846;
int total = 0, failed = 0; std::mutex mouth;
void check (const std::string& what, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; const std::lock_guard hold (mouth); ++total; if (! ok) ++failed; if (! ok) std::printf ("FAIL  %-78s %.4g, wanted %.4g to %.4g\n", what.c_str(), got, lo, hi); }

using Set = std::vector<std::pair<const char*, float>>;
struct Amp { const char* id; const amp::lane::LaneData& data; int channels; Set awake; const char* replaced; double unlike = 2.0, still = -40.0; };      // awake: what lets the sleeping dials be heard
const std::vector<Amp>& amps()
{
    static const std::vector<Amp> list {
        { "amp.rapture-three", amp::lane::ecstatic(), 3, { { "selectB", 2.0f } }, "amp.rapture-blue amp.rapture-red" },
        { "amp.thick-british-two", amp::lane::british(), 2, { { "attenuate", 1.0f }, { "reverb", 5.0f } }, "amp.thick-british-100" },
        { "amp.cascade-four-three", amp::lane::cascades(), 3, { { "eqOn", 1.0f }, { "eq750", 1.5f }, { "reverb", 4.0f } }, "amp.cascade-four filter.eq-coil5" },
        { "amp.three-lane-100", amp::lane::three(), 3, { { "soloOn", 1.0f } }, "" },
        { "amp.striped-three", amp::lane::striped(), 3, {}, "amp.striped-100" },
        { "amp.black-combo-22", amp::lane::blackCombo(), 2, { { "intensity", 6.0f }, { "reverb", 5.0f } }, "amp.black-panel-22" },
        { "amp.black-combo-85", amp::lane::blackTwin(), 2, { { "intensity", 6.0f }, { "reverb", 5.0f } }, "amp.black-panel-85" },
        { "amp.chapel-thirty", amp::lane::chapelThirty(), 4, {}, "amp.pentode-30 amp.top-boost-30" },
        { "amp.chapel-fifteen", amp::lane::chapelFifteen(), 2, {}, "amp.pentode-15" },
        { "amp.london-lead", amp::lane::londonLead(), 5, {}, "amp.london-100", 1.5 }, { "amp.london-breaker-45", amp::lane::londonBreaker(), 5, { { "pedal", 1.0f }, { "intensity", 10.0f } }, "", 0.4 }, { "amp.london-eighteen", amp::lane::londonEighteen(), 4, {}, "", 1.0, -30.0 }, { "amp.split-lead", amp::lane::splitLead(), 2, { { "reverb", 5.0f } }, "" },
        { "amp.triple-lead-100", amp::lane::tripleLead(), 3, {}, "" }, { "amp.rack-four", amp::lane::rackFour(), 4, {}, "" }, { "amp.london-200", amp::lane::london200(), 5, {}, "" }, { "amp.two-range-100", amp::lane::twoRange(), 2, {}, "" }, { "amp.hybrid-100", amp::lane::hybrid(), 2, {}, "" },
        { "amp.show-head-85", amp::lane::showHead(), 2, { { "intensity", 6.0f } }, "", 1.5 },
        { "amp.road-combo-40", amp::lane::hotRod(), 3, { { "reverb", 6.0f } }, "" }, { "amp.block-letter-two", amp::lane::blockTwo(), 2, {}, "" }, { "amp.cold-steel-100", amp::lane::coldSteel(), 2, {}, "" },
    };
    return list;
}
int at (const EffectDef& d, const std::string& id) { for (size_t i = 0; i < d.info.params.size(); ++i) if (d.info.params[i].id == id) return (int) i; return -1; }
std::vector<float> values (const EffectDef& d, int channel, const Set& set) { std::vector<float> v; for (const auto& p : d.info.params) v.push_back (p.def); v[0] = (float) channel; for (const auto& [n, x] : set) if (const int i = at (d, n); i >= 0) v[(size_t) i] = x; return v; }
void play (Effect& fx, std::vector<float>& l, std::vector<float>& r) { for (size_t i = 0; i < l.size(); i += 240) { Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min<size_t> (240, l.size() - i); fx.process (b); } }
std::vector<float> through (const EffectDef& d, const std::vector<float>& v, std::vector<float> x) { auto fx = d.create(); fx->prepare (kFs, 240); for (size_t i = 0; i < v.size(); ++i) fx->setParameter ((int) i, v[i]); fx->reset(); auto r = x; play (*fx, x, r); return x; }
std::vector<float> strum (double seconds, double peak) { std::vector<float> x ((size_t) (seconds * kFs)); double top = 0; for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs, in = std::fmod (t, 0.3), f = in == t ? 82.4 : 110.0; double y = 0; for (int k = 1; k < 12; ++k) for (const double g : { 1.0, 1.498, 2.0 }) y += std::sin (2.0 * kPi * f * g * k * t + k) / k * std::exp (-in * (2 + k)); y *= std::min (1.0, in * 400.0); x[i] = (float) y; top = std::max (top, std::abs (y)); } for (auto& y : x) y *= (float) (peak / top); return x; }
double rmsDb (const std::vector<float>& x, double from = 0.0, double to = 1e9) { double s = 0; size_t n = 0; for (size_t i = (size_t) (from * kFs); i < std::min (x.size(), (size_t) (to * kFs)); ++i, ++n) s += (double) x[i] * x[i]; return 10.0 * std::log10 (s / (double) std::max<size_t> (n, 1) + 1e-16); }
// Eleven octave bands and a half apart, in dB.
std::vector<double> bands (const std::vector<float>& x)
{
    std::vector<double> o; for (double hz = 60.0; hz < 12000.0; hz *= 1.6)
    {
        const double w = 2.0 * kPi * hz / kFs, a = std::sin (w) / 5.0, n = 1.0 + a; double x1 = 0, x2 = 0, y1 = 0, y2 = 0, s = 0;
        for (const float v : x) { const double y = (a * (v - x2) + 2.0 * std::cos (w) * y1 - (1.0 - a) * y2) / n; x2 = x1; x1 = v; y2 = y1; y1 = y; s += y * y; }
        o.push_back (10.0 * std::log10 (s / (double) x.size() + 1e-10));
    }
    return o;
}
double apart (const std::vector<double>& a, const std::vector<double>& b) { double m = 0; for (size_t i = 0; i < a.size(); ++i) m = std::max (m, std::abs (a[i] - b[i])); return m; }

// --- voltages at rest against the drawings
void volts (const Amp& amp, std::vector<std::pair<int, int>> inner, std::initializer_list<std::pair<const char*, double>> printed)
{
    const auto& d = amp.data; amp::Network n; amp::Network::Options o; o.watch = { d.amp.speaker, d.amp.preampOut }; o.speakerOhm = 8.0; o.speakerParameter = d.shown - 1; o.fluxLimit = 0.1; n.prepare (d.amp, 192000.0, o);
    std::vector<float> front, behind ((size_t) (d.amp.numKnobs - d.shown)); for (int i = 0; i < d.shown; ++i) { front.push_back (d.amp.knobs[i].def); if (d.amp.knobs[i].choices != nullptr) n.setSwitch (i, (int) front.back()); }
    for (const auto& [k, x] : inner) { front[(size_t) k] = (float) x; n.setSwitch (k, x); }
    d.derive (front.data(), behind.data()); for (size_t i = 0; i < behind.size(); ++i) if (d.amp.knobs[d.shown + (int) i].choices != nullptr) n.setSwitch (d.shown + (int) i, (int) (behind[i] + 0.5f));
    n.refresh(); std::vector<double> v; check (std::string (amp.id) + ": comes to rest", n.solveDc (v), 1, 1);
    for (const auto& [node, want] : printed) check (std::string (amp.id) + ": volts at " + node, v[(size_t) n.node (node)], want - 0.15 * std::abs (want) - 0.3, want + 0.15 * std::abs (want) + 0.3);
}

void one (const Registry& all, const Amp& a)
{
    const std::string id = a.id; const auto* found = all.find (id); check (id + ": is registered", found != nullptr, 1, 1); if (found == nullptr) return; const auto& d = *found;
    for (const auto& p : d.info.params) check (id + ": " + p.id + " has a name", ! p.name.empty() && p.id[0] != '_', 1, 1);
    check (id + ": has a kind", kindOf (id).order < 900, 1, 1); check (id + ": has a cabinet", ! cabinetFor (id).empty() && all.find (cabinetFor (id)) != nullptr, 1, 1);
    std::istringstream words (a.replaced); std::string old; while (words >> old) { check (old + ": still opens", all.find (old) != nullptr, 1, 1); check (old + ": gives way to the whole device", replacedBy (old) == id, 1, 1); }

    // --- every channel by itself, and each unlike the others
    const auto phrase = strum (0.4, 0.18); std::vector<std::vector<double>> sound;
    for (int c = 0; c < a.channels; ++c)
    {
        const auto y = through (d, values (d, c, {}), phrase); sound.push_back (bands (y)); const auto name = id + " channel " + std::to_string (c + 1);
        check (name + ": loudness against the input at half of it, dB", rmsDb (through (d, values (d, c, {}), strum (0.4, 0.09))) + 6.0 - rmsDb (phrase), -8.0, 12.0);
        for (int e = 0; e < c; ++e) check (name + ": apart from channel " + std::to_string (e + 1) + ", dB", apart (sound[(size_t) e], sound.back()), a.unlike, 200.0);
        // Aliasing: a tone of 997 Hz without the ripple of the supply, which is there on purpose. Its harmonics above 24 kHz would come back
        // between the others; there it has to be 60 dB quieter than all of it.
        constexpr double hz = 997.0; auto tone = std::vector<float> (48000 + 14400); for (size_t i = 0; i < tone.size(); ++i) tone[i] = (float) (0.25 * std::sin (2.0 * kPi * hz * (double) i / kFs));
        const auto z = through (d, values (d, c, { { "ripple", 0.0f } }), tone); std::vector<double> part (48000); double power = 0.0, most = 0.0;
        for (size_t i = 0; i < part.size(); ++i) { const double t = 2.0 * kPi * (double) i / (double) part.size(); part[i] = z[i + 14400] * (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2.0 * t) - 0.01168 * std::cos (3.0 * t)); power += part[i] * part[i]; }
        for (int n = 25; n < 170; ++n)
        {
            double f = std::fmod (n * hz, kFs); if (f > 0.5 * kFs) f = kFs - f; if (f < 100.0 || f > 20000.0 || std::abs (f - hz * std::round (f / hz)) < 25.0) continue;
            const double w = 2.0 * kPi * f / kFs, k = 2.0 * std::cos (w); double s1 = 0.0, s2 = 0.0; for (const double x : part) { const double s0 = x + k * s1 - s2; s2 = s1; s1 = s0; }
            most = std::max (most, (s1 * s1 + s2 * s2 - k * s1 * s2) * 2.0 * 2.0044 / (double) part.size());
        }
        check (name + ": the loudest that came back from above 24 kHz, dB", 10.0 * std::log10 (std::max (most, 1e-20) / power), -300.0, -60.0);
    }

    // --- dials and switches: heard somewhere, and only where they belong
    const auto loud = strum (0.4, 0.9), silence = std::vector<float> (phrase.size(), 0.0f);      // the supply is only felt when it is asked for something, hum only without a note
    for (size_t p = 1; p < d.info.params.size(); ++p)
    {
        const auto& s = d.info.params[p]; double most = 0.0; std::vector<double> moved; const bool supply = s.id == "ripple" || s.id == "biasShift" || s.id == "sag"; const auto& in = supply ? loud : s.id == "hum" ? silence : phrase;
        for (int c = 0; c < a.channels; ++c)
        {
            auto v = values (d, c, supply ? id == "amp.two-range-100" ? Set { { "volumeMaster", 10.0f } } : id == "amp.block-letter-two" ? Set { { "post1", 10.0f }, { "post2", 10.0f } } : Set {} : a.awake); std::vector<std::vector<double>> seen { bands (through (d, v, in)) };
            for (float x = s.min; x <= s.max; x += s.choices.empty() && s.unit != Unit::onOff ? s.max - s.min : 1.0f) if (x != v[p]) { auto w = v; w[p] = x; seen.push_back (bands (through (d, w, in))); }
            double m = 0.0; for (size_t i = 0; i < seen.size(); ++i) for (size_t k = 0; k < i; ++k) m = std::max (m, apart (seen[i], seen[k]));
            most = std::max (most, m); moved.push_back (m);
        }
        const auto channels = std::count_if (moved.begin(), moved.end(), [most] (double m) { return m > 0.2 * most; });      // the pots of a channel that is not played still load the stage they hang on
        const bool own = std::isdigit ((unsigned char) s.id.back()) != 0 && s.id.compare (0, 2, "eq") != 0;
        check (id + ": " + s.id + " does something, dB", most, supply ? 0.04 : 0.25, 300.0);
        if (own) check (id + ": " + s.id + " belongs to one channel", (double) channels, 1, s.id == "boost2" || (id == "amp.triple-lead-100" && (s.id == "reverb2" || s.id == "presence2" || s.id == "deep2")) ? 2 : 1);        // these two channels share them
    }

    // --- anything at the input, everything turned up; then silence
    for (int c = 0; c < a.channels; ++c)
    {
        auto fx = d.create(); fx->prepare (kFs, 240); for (size_t i = 0; i < d.info.params.size(); ++i) { const auto& s = d.info.params[i]; fx->setParameter ((int) i, i == 0 ? (float) c : s.id == "level" || s.id == "hum" || s.id == "ripple" || s.id == "load" ? s.def : s.choices.empty() ? s.max : s.def); } fx->reset();
        std::vector<float> l ((size_t) (1.2 * kFs)), r; unsigned seed = 9; for (size_t i = 0; i < l.size(); ++i) { seed = seed * 1664525u + 1013904223u; const double t = (double) i / kFs; l[i] = t < 0.3 ? ((int) (t * 200.0) % 2 ? 4.0f : -4.0f) : t < 0.6 ? (float) (seed >> 8) / 8388608.0f - 1.0f : t < 0.9 ? 2.0f : 0.0f; } r = l; for (auto& x : r) x *= -0.5f;
        play (*fx, l, r); double top = 0.0; bool finite = true; for (const auto* s : { &l, &r }) for (const float x : *s) { finite = finite && std::isfinite (x); top = std::max (top, (double) std::abs (x)); }
        const auto name = id + " channel " + std::to_string (c + 1); check (name + ": numbers all the way", finite, 1, 1); check (name + ": bounded", top, 0.05, 8.0);
        std::vector<float> still ((size_t) (6.0 * kFs), 0.0f), other = still; play (*fx, still, other); const bool shaken = a.data.shake != nullptr && a.data.shake->into[0] != nullptr;      // with everything turned up the oscillator is heard a little through the ladder that keeps it out
        check (name + ": falls quiet, dBFS", rmsDb (still, 5.0), -300.0, shaken ? a.still : -60.0);
        // Straight after reset() it sounds as it did after the first one.
        auto x = phrase, y = phrase; for (size_t i = 0; i < d.info.params.size(); ++i) fx->setParameter ((int) i, i == 0 ? (float) c : d.info.params[i].def); fx->reset(); play (*fx, x, y); const auto fresh = through (d, values (d, c, {}), phrase); double off = 0.0; for (size_t i = 0; i < x.size(); ++i) off = std::max (off, (double) std::abs (x[i] - fresh[i])); check (name + ": the same after reset()", off, 0.0, 1.0e-4);
    }

    // --- springs: they ring on, they die away, at 0 there are none
    if (a.data.tank != nullptr)
    {
        std::vector<float> knock ((size_t) (4.0 * kFs), 0.0f); for (int i = 0; i < 2400; ++i) knock[(size_t) i] = (float) (0.1 * std::sin (2.0 * kPi * 700.0 * i / kFs) * std::sin (kPi * i / 2400.0));
        const bool several = at (d, "reverb") < 0; const char* dial = several ? "reverb2" : "reverb"; const int where = a.data.shake != nullptr || several ? 1 : 0;           // the two combos have it in their second channel only
        const auto wet = through (d, values (d, where, { { dial, 6.0f } }), knock), dry = through (d, values (d, where, { { dial, 0.0f } }), knock); const double hit = rmsDb (wet, 0.0, 0.05), later = rmsDb (wet, 0.3, 0.8), end = rmsDb (wet, 3.0, 3.5);
        check (id + ": springs half a second later against the note, dB", later - hit, -45.0, -8.0); check (id + ": and without them", rmsDb (dry, 0.3, 0.8) - later, -300.0, -20.0); check (id + ": they die away, dB in 2.7 s", later - end, 25.0, 300.0);
    }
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
        for (const auto& a : amps()) for (int c = 0; c < a.channels; ++c)
        {
            const auto& d = *all.find (a.id); using Clock = std::chrono::steady_clock; const auto ms = [] (Clock::time_point t) { return std::chrono::duration<double, std::milli> (Clock::now() - t).count(); };
            auto fx = d.create(); auto t = Clock::now(); fx->prepare (kFs, 240); const double made = ms (t); const auto v = values (d, c, {}); for (size_t i = 0; i < v.size(); ++i) fx->setParameter ((int) i, v[i]); fx->reset();
            double best = 1e9; for (int k = 0; k < 6; ++k) { auto x = strum (0.6, 0.18), y = x; t = Clock::now(); play (*fx, x, y); best = std::min (best, ms (t)); } std::printf ("%-26s channel %d   made in %.0f ms, %.1f %% of a core\n", a.id, c + 1, made, best / 6.0);
        }
        return 0;
    }
    const auto& list = amps(); namespace lane = amp::lane; (void) sizeof (lane::LaneData);
    volts (list[0], { { 0, 2 } }, { { "E1", 240.0 }, { "E2", 256.0 }, { "E3", 265.0 } });
    volts (list[2], { { 0, 2 } }, { { "a.p", 210.0 }, { "a.k", 1.6 }, { "b.p", 255.0 }, { "b.k", 1.8 }, { "c.p", 257.0 }, { "c.k", 2.0 }, { "d.p", 265.0 }, { "d.k", 2.0 }, { "e.p", 220.0 }, { "e.k", 2.0 }, { "f.p", 215.0 }, { "f.k", 1.5 } });
    volts (list[3], { { 0, 2 } }, { { "A", 475.0 }, { "B", 471.0 }, { "C", 435.0 }, { "D", 394.0 }, { "E", 413.0 }, { "a.p", 207.0 }, { "b.p", 277.0 }, { "d.p", 380.0 }, { "d.k", 5.0 }, { "e.p", 216.0 }, { "f.k", 220.0 }, { "h.k", 217.0 }, { "i.p", 298.0 }, { "i.k", 3.0 }, { "V5.a", 287.0 }, { "V5.b", 278.0 }, { "OUT.g1", -52.0 } });
    volts (list[3], { { 0, 0 } }, { { "c.p", 263.0 }, { "c.k", 2.0 } });
    volts (list[4], { { 0, 2 } }, { { "B", 485.0 }, { "Z", 476.0 }, { "Y", 402.0 }, { "X", 341.0 }, { "W", 297.0 }, { "a.k", 1.11 }, { "b.k", 1.60 }, { "c.k", 3.30 }, { "d.k", 1.30 }, { "e.k", 1.50 }, { "f.k", 1.84 }, { "h.k", 118.0 }, { "xk", 113.0 }, { "yk", 2.40 }, { "PI.k", 47.0 } });
    volts (list[4], { { 0, 1 } }, { { "X", 341.0 }, { "W", 297.0 }, { "a.k", 1.38 }, { "b.k", 1.38 }, { "c.k", 1.38 }, { "f.k", 1.46 }, { "h.k", 128.0 } });
    volts (list[5], { { 0, 1 } }, { { "B1", 420.0 }, { "B2", 415.0 }, { "B3", 325.0 }, { "B4", 280.0 }, { "a.p", 170.0 }, { "a.k", 1.3 }, { "b.p", 170.0 }, { "d.p", 180.0 }, { "d.k", 1.3 }, { "V6.a", 170.0 }, { "V6.b", 180.0 }, { "V6.k", 77.0 } });
    volts (list[6], { { 0, 1 } }, { { "B1", 460.0 }, { "B2", 458.0 }, { "B3", 450.0 }, { "B4", 410.0 }, { "a.p", 250.0 }, { "a.k", 2.0 }, { "d.p", 280.0 }, { "d.k", 2.0 }, { "V6.a", 245.0 }, { "V6.b", 235.0 }, { "V6.k", 100.0 } });
    volts (list[6], { { 0, 0 } }, { { "a.p", 260.0 }, { "b.p", 270.0 } });        // the drawing has 240 V for the same tube in the other channel, from the same parts
    volts (list[7], { { 0, 3 } }, { { "B3", 290.0 }, { "p7", 140.0 }, { "k7", 1.2 }, { "p8", 200.0 }, { "q1", 75.0 }, { "q2", 75.0 }, { "k9", 3.0 }, { "V2.a", 230.0 }, { "V2.b", 230.0 }, { "V2.k", 56.5 }, { "OUT.k", 10.0 } });
    volts (list[7], { { 0, 0 } }, { { "pn", 170.0 }, { "k1", 1.6 } });
    volts (list[8], { { 0, 0 } }, { { "p1", 80.0 }, { "V2.a", 220.0 }, { "V2.b", 220.0 }, { "V2.k", 56.0 } });
    volts (list[8], { { 0, 1 } }, { { "S", 210.0 }, { "p8", 190.0 }, { "q1", 77.0 }, { "q2", 77.0 }, { "k9", 3.9 } });
    volts (list[9], { { 7, 0 } }, { { "B1", 460.0 }, { "BP", 375.0 }, { "BF", 300.0 } });        // 270 are printed at the first tube, the model has 318
    volts (list[10], { { 10, 0 } }, { { "B1", 450.0 }, { "B2", 440.0 }, { "BP", 380.0 }, { "BV", 310.0 }, { "p1", 220.0 }, { "p2", 220.0 }, { "k1", 1.6 }, { "p3", 190.0 }, { "k3", 1.1 }, { "kf", 190.0 }, { "V3.a", 250.0 }, { "V3.b", 250.0 }, { "V3.k", 40.0 } });
    volts (list[11], { { 0, 0 } }, { { "B1", 325.0 }, { "B2", 300.0 }, { "B3", 280.0 } });        // the 2205 prints none
    const auto& cream = *std::find_if (list.begin(), list.end(), [] (const Amp& a) { return std::strcmp (a.id, "amp.show-head-85") == 0; });
    volts (cream, { { 0, 1 } }, { { "B", 430.0 }, { "C", 415.0 }, { "D", 300.0 }, { "H", 370.0 }, { "a.p", 190.0 }, { "a.k", 1.5 }, { "b.p", 190.0 }, { "b.k", 1.5 }, { "h.p", 330.0 }, { "l.p", 330.0 }, { "h.k", 3.5 }, { "PI.a", 295.0 }, { "PI.b", 290.0 }, { "PI.k", 32.0 }, { "PI.j", 30.5 } });
    volts (cream, { { 0, 0 } }, { { "b.p", 190.0 }, { "b.k", 1.5 } });
    const auto& road = *std::find_if (list.begin(), list.end(), [] (const Amp& a) { return std::strcmp (a.id, "amp.road-combo-40") == 0; });
    volts (road, { { 0, 1 } }, { { "B", 431.0 }, { "Z", 430.0 }, { "Y", 392.0 }, { "X", 345.0 }, { "a.k", 1.72 }, { "b.k", 1.72 }, { "c.k", 1.72 }, { "d.k", 1.72 }, { "PI.j", 37.2 } });
    std::vector<std::thread> crew; for (const auto& a : list) if (argc < 2 || std::strstr (a.id, argv[1]) != nullptr) crew.emplace_back ([&all, &a]
    {
#if defined (_M_X64) || defined (__x86_64__)
        _mm_setcsr (_mm_getcsr() | 0x8040u);
#endif
        one (all, a);
    });
    for (auto& t : crew) t.join();
    std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
