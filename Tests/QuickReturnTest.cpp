// The Flashback, back with an engine of its own: what its maker prints has to hold, and every type has to have the trait by which it is told from the block
// that is nearest to it. Where that is a movement in time and not a colour, both are measured in the same way.
#include "../Source/dsp/core/Dsp.h"
#include "../Source/dsp/core/Effect.h"
#include "../Source/dsp/effects/delay/register.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace mr;

namespace
{
constexpr double kFs = 48000.0; using Signal = std::vector<float>; struct Pair { Signal l, r; }; using Set = std::vector<std::pair<const char*, double>>;
constexpr const char* kId = "delay.quick-return";
int total = 0, failed = 0;
void within (const std::string& name, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; failed += ok ? 0 : 1; std::printf ("%s  %-92s %-9.4g range %.4g .. %.4g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi); }
void yes (const std::string& name, bool ok) { ++total; failed += ok ? 0 : 1; std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", name.c_str()); }
const Registry& registry() { static const Registry* const r = [] { auto* all = new Registry; registerDelay (*all); return all; }(); return *r; }

class Box
{
public:
    Box (const char* id, const Set& to, double fs = kFs) : def (registry().find (id)), fx (def->create()) { fx->prepare (fs, 128); for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def); for (const auto& [n, v] : to) put (n, v); fx->reset(); }
    void put (const std::string& id, double v) { for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) { fx->setParameter ((int) i, (float) v); return; } yes ("no control " + id, false); }
    Pair run (Signal l, Signal r) { for (size_t i = 0; i < l.size(); i += 128) { Block b; b.left = &l[i]; b.right = &r[i]; b.numSamples = (int) std::min<size_t> (128, l.size() - i); fx->process (b); } return { std::move (l), std::move (r) }; }
    Pair run (const Signal& x) { return run (x, x); }
    const EffectDef* def; std::unique_ptr<Effect> fx;
};
double level (const Signal& x, double from, double to) { double s = 1.0e-30; const auto a = (size_t) (from * kFs), b = std::min (x.size(), (size_t) (to * kFs)); for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return 10.0 * std::log10 (s / (double) std::max<size_t> (1, b - a)); }
Signal passed (const Signal& x, double hz, bool high) { dsp::Biquad p, q; if (high) { p.highpass (kFs, hz, 0.7); q.highpass (kFs, hz, 0.7); } else { p.lowpass (kFs, hz, 0.7); q.lowpass (kFs, hz, 0.7); } Signal z (x.size()); for (size_t i = 0; i < x.size(); ++i) z[i] = (float) q.process (p.process (x[i])); return z; }
double tilt (const Signal& x, double from, double to) { return level (passed (x, 2500.0, true), from, to) - level (passed (x, 400.0, false), from, to); }       // highs against lows, dB
double at (const Signal& x, double seconds) { double top = 0; for (auto i = (size_t) ((seconds - 0.0012) * kFs); i < std::min (x.size(), (size_t) ((seconds + 0.0012) * kFs)); ++i) top = std::max (top, (double) std::abs (x[i])); return top; }
Signal click (double seconds) { Signal x ((size_t) (seconds * kFs), 0.0f); x[0] = 1.0f; return x; }
Signal sine (double hz, double peak, double seconds, double until = 1.0e9) { Signal x ((size_t) (seconds * kFs)); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs; x[i] = (float) (peak * std::sin (2.0 * dsp::kPi * hz * t) * std::min (1.0, t / 0.01) * std::clamp ((until - t) / 0.01, 0.0, 1.0)); } return x; }
Signal burst (double seconds, double noise, double peak = 0.2) { Signal x ((size_t) (seconds * kFs), 0.0f); dsp::Noise dice (5); for (size_t i = 0; i < (size_t) (noise * kFs); ++i) x[i] = (float) (peak * dice.next()); return x; }
// The largest and the smallest level of stretches of 50 ms, dB apart.
double swing (const Signal& x, double from, double to) { double lo = 1.0e9, hi = -1.0e9; for (double t = from; t + 0.05 <= to; t += 0.05) { const double v = level (x, t, t + 0.05); lo = std::min (lo, v); hi = std::max (hi, v); } return hi - lo; }
// How far the pitch of a tone goes from its own, in cents: the times between its rising zeros, over eight waves.
double cents (const Signal& x, double hz, double from, double to) { std::vector<double> z; for (auto i = (size_t) (from * kFs); i + 1 < std::min (x.size(), (size_t) (to * kFs)); ++i) if (x[i] < 0.0f && x[i + 1] >= 0.0f) z.push_back ((double) i + (double) x[i] / ((double) x[i] - x[i + 1])); double most = 0.0; for (size_t i = 8; i < z.size(); ++i) most = std::max (most, std::abs (1200.0 * std::log2 (8.0 * kFs / hz / (z[i] - z[i - 8])))); return most; }
const Set kBare { { "feedback", 0 }, { "level", 100 }, { "killdry", 1 }, { "time", 400 } };
Set with (Set more) { Set s = kBare; for (const auto& m : more) s.push_back (m); return s; }

void printed()
{
    std::puts ("\nWhat the maker prints: times, the switch, the types, the loop");
    const auto x = click (7.3);
    { const auto a = Box (kId, with ({ { "time", 7000 } })).run (x).l; yes ("7 s are possible", at (a, 7.0) > 0.8 && level (a, 0.0, 6.99) < -180.0); const auto b = Box (kId, with ({ { "time", 7000 }, { "type", 7 } })).run (x).l; yes ("Slap ends at 300 ms, and its room soon after", at (b, 0.3) > 0.6 && level (b, 0.36, 7.2) < -120.0); }
    { const auto d = Box (kId, with ({ { "subdivision", 1 }, { "type", 4 } })).run (x).l, b = Box (kId, with ({ { "subdivision", 2 }, { "type", 4 } })).run (x).l; yes ("dotted eighth: at three quarters of the time", at (d, 0.3) > 0.5 && at (d, 0.4) < 1.0e-3); yes ("both: at three quarters and at the whole", at (b, 0.3) > 0.5 && at (b, 0.4) > 0.5); }
    { const auto y = Box (kId, with ({ { "type", 6 }, { "feedback", 70 } })).run (x); yes ("Ping Pong: left, right, left", at (y.l, 0.4) > 0.5 && at (y.r, 0.4) < 1.0e-6 && at (y.r, 0.8) > 0.1 && at (y.l, 0.8) < 1.0e-6 && at (y.l, 1.2) > 0.2); }
    { Box b (kId, { { "level", 0 } }); const auto n = burst (0.5, 0.5); const auto y = b.run (n).l; double most = 0.0; for (size_t i = 0; i < n.size(); ++i) most = std::max (most, (double) std::abs (y[i] - n[i])); yes ("the dry sound passes untouched", most < 1.0e-7); }
    std::puts ("\nAt the default the first echo is some 7 dB below the note, and every repeat below the one before");
    static const char* const names[] { "2290", "Analog", "Tape", "LoFi", "Dynamic", "Modulated", "Ping Pong", "Slap", "Reverse" };
    for (int k = 0; k < 9; ++k)
    {
        Box b (kId, { { "killdry", 1 }, { "type", k }, { "time", k == 7 ? 140 : 460 } }); const auto n = burst (3.0, 0.1); Signal low = passed (n, 3000.0, false); const auto y = b.run (low); const double T = k == 7 ? 0.14 : 0.46, in = level (low, 0.0, T); const auto part = [&] (int e) { const double a = (k == 8 ? e - 1 : e) * T; return 10.0 * std::log10 (0.5 * (std::pow (10.0, 0.1 * level (y.l, a, a + T)) + std::pow (10.0, 0.1 * level (y.r, a, a + T)))) - in; };
        within (std::string (names[k]) + ": first echo, dB against the note", part (1), k == 8 ? -14.0 : -10.5, -5.0); if (k != 8) within ("  the second against the first", part (2) - part (1), -20.0, -3.0);
    }
}

void traits()
{
    std::puts ("\nEvery type against the block that is nearest to it");
    const char* const plain = "delay.eight-modes";      // a compact digital echo with the same types: BOSS DD-7
    const Set theirs { { "direct", 0 }, { "echo", 7 } };
    const auto other = [&] (Set more) { Set s = theirs; for (const auto& m : more) s.push_back (m); return s; };
    {
        // One note after the other for two seconds, then silence: the echo while one plays against the echo behind the last note.
        const auto yields = [&] (Box b) { Signal x ((size_t) (4.0 * kFs), 0.0f); for (int n = 0; n < 10; ++n) for (size_t i = 0; i < 9600; ++i) x[(size_t) n * 9600 + i] = (float) (0.25 * std::exp (-(double) i / 6000.0) * std::sin (2.0 * dsp::kPi * 300.0 * (double) i / kFs)); const auto y = b.run (x).l; return level (y, 2.45, 2.60) - level (y, 1.45, 1.60); };
        within ("2290: the echo comes forward when one stops, dB", yields (Box (kId, with ({ { "time", 600 } }))), 2.5, 6.0); within ("  that of the DD-7 does not", yields (Box (plain, other ({ { "feedback", 0 }, { "time", 7.5 } }))), -1.5, 1.5);
        within ("Dynamic: it comes forward farther", yields (Box (kId, with ({ { "time", 600 }, { "type", 4 } }))), 12.0, 24.0);
        const auto sways = [&] (Box b) { return swing (b.run (sine (1300.0, 0.02, 5.0)).l, 1.5, 5.0); };
        Box quiet (kId, kBare); within ("2290: a faint movement behind a held note, dB from top to bottom", sways (std::move (quiet)), 2.0, 7.0); within ("  that of the DD-7 stands still", sways (Box (plain, other ({ { "feedback", 0 } }))), 0.0, 0.2);
    }
    {
        const auto n = burst (3.0, 0.1); const auto grey = [&] (double ms) { return tilt (Box (kId, with ({ { "type", 1 }, { "time", ms } })).run (n).l, 0.001 * ms, 0.001 * ms + 0.1); };
        within ("Analog: 200 ms are brighter than 1 s, dB of the highs", grey (200) - grey (1000), 5.0, 30.0);
        const auto y = Box (kId, with ({ { "type", 1 }, { "feedback", 80 } })).run (n).l; within ("  and every repeat is greyer: the fourth against the first", tilt (y, 1.6, 1.7) - tilt (y, 0.4, 0.5), -60.0, -4.0);
    }
    {
        const auto top = [&] (double peak) { return level (Box (kId, with ({ { "type", 2 } })).run (sine (5000.0, peak, 1.5)).l, 0.8, 1.4) - 20.0 * std::log10 (peak); }; const auto middle = [&] (double peak) { return level (Box (kId, with ({ { "type", 2 } })).run (sine (400.0, peak, 1.5)).l, 0.8, 1.4) - 20.0 * std::log10 (peak); };
        within ("Tape: what a loud note loses more of its highs than of its middle, dB", (top (0.02) - top (0.25)) - (middle (0.02) - middle (0.25)), 3.0, 20.0);
        within ("  its motor warbles, cents", cents (Box (kId, with ({ { "type", 2 } })).run (sine (440.0, 0.1, 4.0)).l, 440.0, 1.0, 4.0), 2.0, 20.0);
    }
    {
        // The dirt of the two clocks: the same tone at two times. Where one clock runs, its folded tones stay where they are.
        const auto y = Box (kId, with ({ { "type", 3 } })).run (sine (700.0, 0.2, 6.0)).l; const auto lines = [&] (double from) { std::vector<double> v; for (double f = 900.0; f < 2600.0; f += 20.0) { double c = 0.0, s = 0.0; for (int i = 0; i < 9600; ++i) { const double p = 2.0 * dsp::kPi * f * i / kFs, h = 0.5 - 0.5 * std::cos (2.0 * dsp::kPi * i / 9600.0); c += h * y[(size_t) (from * kFs) + (size_t) i] * std::cos (p); s += h * y[(size_t) (from * kFs) + (size_t) i] * std::sin (p); } v.push_back (20.0 * std::log10 (std::hypot (c, s) + 1.0e-3)); } return v; };
        const auto a = lines (1.0), b = lines (3.0), c = lines (5.0); double d = 0.0; for (size_t i = 0; i < a.size(); ++i) d += 0.5 * (std::abs (a[i] - b[i]) + std::abs (b[i] - c[i])) / (double) a.size(); within ("LoFi: its dirt wanders, dB in the mean between two and two seconds", d, 2.0, 40.0);
    }
    {
        const auto x = sine (110.0, 0.25, 3.0); auto both = x; const auto h = sine (2000.0, 0.02, 3.0); for (size_t i = 0; i < both.size(); ++i) both[i] += h[i]; Signal rest ((size_t) (1.0 * kFs), 0.0f); both.insert (both.end(), rest.begin(), rest.end());
        const auto y = Box (kId, with ({ { "type", 4 } })).run (both).l; within ("Dynamic: thin while one plays, highs against lows, dB more than behind the last note", tilt (y, 1.0, 2.8) - tilt (y, 3.25, 3.38), 5.0, 24.0);
    }
    {
        const auto y = Box (kId, with ({ { "type", 5 }, { "feedback", 90 }, { "time", 900 } })).run (sine (440.0, 0.3, 6.0, 0.8)).l; const double one = cents (y, 440.0, 1.0, 1.6), three = cents (y, 440.0, 2.8, 3.4);
        within ("Modulated: the third repeat swims farther than the first, times", three / one, 1.5, 6.0); within ("  the first, cents", one, 3.0, 25.0);
    }
    { const auto y = Box (kId, with ({ { "type", 6 }, { "feedback", 90 } })).run (burst (2.0, 0.1)); within ("Ping Pong: the left side is brighter than the right one, dB", tilt (y.l, 0.4, 0.5) - tilt (y.r, 0.8, 0.9), 8.0, 30.0); }
    {
        const auto room = [&] (Box b, double t) { const auto y = b.run (click (1.0)).l; return level (y, t + 0.003, t + 0.050) - level (y, t - 0.002, t + 0.003) + 10.0 * std::log10 (47.0 / 5.0); };
        within ("Slap: what comes back from the walls, dB against the slap itself", room (Box (kId, with ({ { "type", 7 }, { "time", 120 } })), 0.12), -9.0, 3.0); within ("  2290 has none", room (Box (kId, with ({ { "type", 4 }, { "time", 120 } })), 0.12), -400.0, -60.0);
    }
    {
        // A steady tone: the pieces rise and fall, and there is never a hole. And one note that dies away comes back the wrong way round.
        const auto y = Box (kId, with ({ { "type", 8 }, { "time", 600 } })).run (sine (300.0, 0.2, 4.0)); within ("Reverse: pieces swell, dB from top to bottom on one side", swing (y.l, 1.5, 4.0), 2.0, 12.0); within ("  and the sides take turns", swing (y.r, 1.5, 4.0), 2.0, 12.0);
        Signal x (96000, 0.0f); for (size_t i = 0; i < 16000; ++i) x[i] = (float) (0.3 * std::exp (-(double) i / 4000.0) * std::sin (2.0 * dsp::kPi * 500.0 * (double) i / kFs)); const auto z = Box (kId, with ({ { "type", 8 }, { "time", 1000 } })).run (x).l; double rise = 0.0, fall = 0.0; size_t top = 0; for (size_t i = 0; i < z.size(); ++i) if (std::abs (z[i]) > std::abs (z[top])) top = i; for (size_t i = 0; i < 6000 && i < top; ++i) rise += z[top - i] * z[top - i]; for (size_t i = 0; i < 6000 && top + i < z.size(); ++i) fall += z[top + i] * z[top + i];
        within ("  a note rises and then stops, energy before against behind its top, dB", 10.0 * std::log10 (rise / std::max (fall, 1.0e-12)), 4.0, 100.0);
    }
}

void loops()
{
    std::puts ("\nThe looper");
    Box l (kId, { { "type", 9 }, { "level", 100 }, { "killdry", 1 } }); const auto quiet = [] (double s) { return Signal ((size_t) (s * kFs), 0.0f); }; const auto tone = sine (300.0, 0.2, 3.0, 1.03); l.put ("transport", 1); (void) l.run (Signal (tone.begin(), tone.begin() + 48000)); l.put ("transport", 2); const auto first = l.run (Signal (tone.begin() + 48000, tone.end())).l;
    within ("one second is one second", l.fx->readout (0), 0.99, 1.01); within ("it goes round: the second round against the first, dB", level (first, 1.1, 1.9) - level (first, 0.1, 0.9), -0.01, 0.01);
    double seam = 0.0; const auto high = passed (first, 6000.0, true); for (size_t i = 24000; i < 90000; ++i) seam = std::max (seam, (double) std::abs (high[i])); within ("no click where it begins again", seam, 0.0, 0.003);
    l.put ("transport", 3); (void) l.run (sine (900.0, 0.2, 1.0)); l.put ("transport", 2); const auto y = l.run (quiet (1.0)).l; within ("Overdub: the older layer steps back, dB", level (passed (y, 420.0, false), 0.2, 0.9) - level (passed (first, 420.0, false), 0.2, 0.9), -2.2, -0.8);
    l.put ("transport", 0); (void) l.run (quiet (0.05)); within ("Stop is silence", level (l.run (quiet (0.5)).l, 0.0, 0.5), -400.0, -200.0); l.put ("transport", 2); within ("Play brings it back from its beginning", level (l.run (quiet (1.0)).l, 0.0, 1.0) - level (y, 0.0, 1.0), -0.5, 0.5);
}

void anywhere()
{
    std::puts ("\nAll dials anywhere, four sample rates, noise at full scale and then silence");
    double top = 0.0, idle = 0.0; bool finite = true; dsp::Noise dice (77);
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) for (int k = 0; k < 24; ++k)
    {
        Box b (kId, {}, fs); for (const auto& p : b.def->info.params) { double v = p.min + (p.max - p.min) * (0.5 + 0.5 * dice.next()); if (k == 0) v = p.max; if (k == 1) v = p.min; if (p.id == "type") v = k % 10; if (p.id == "time" && k % 2) v = 20.0 + 300.0 * std::abs (dice.next()); if (p.unit == Unit::choice || p.unit == Unit::onOff) v = std::round (v); b.put (p.id, v); } b.fx->reset();
        for (float v : b.run (Signal ((size_t) (0.2 * fs), 0.0f)).l) idle = std::max (idle, (double) std::abs (v));
        Signal x ((size_t) (1.5 * fs)); for (size_t i = 0; i < x.size(); ++i) x[i] = i < x.size() / 2 ? (float) dice.next() : 0.0f; if (k % 3 == 2) x[200] = 40.0f;
        const auto y = b.run (x, Signal (x.rbegin(), x.rend())); for (size_t i = 0; i < x.size(); ++i) { finite = finite && std::isfinite (y.l[i]) && std::isfinite (y.r[i]); if (k % 3 != 2) top = std::max ({ top, (double) std::abs (y.l[i]), (double) std::abs (y.r[i]) }); }
    }
    yes ("it stays finite", finite); within ("highest wave", top, 0.2, 14.0); within ("it makes no sound by itself", idle, 0.0, 1.0e-6);
}
} // namespace

int main() { printed(); traits(); loops(); anywhere(); std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }
