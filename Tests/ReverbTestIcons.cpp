// The reverbs that are asked for by name (IconReverbs.cpp): finite and quiet, decays that are what the display says, tails
// that are dense and do not ring, low load, and the ranges of the devices where they are published.
#include "ReverbTestTools.h"
using namespace reverbtest;

namespace
{
constexpr double fs = 48000.0;
const char* const kIds[] { "reverb.one-knob", "reverb.slider-hall", "reverb.wandering-hall", "reverb.matrix-chamber", "reverb.hung-steel", "reverb.lever-room", "reverb.preset-ninety", "reverb.ninety-nine", "reverb.four-in-a-row", "reverb.pocket-hall", "reverb.swaying-hall", "reverb.dozen-spaces", "reverb.clear-evening" };
using Set = std::vector<std::pair<const char*, double>>;

// The reverb alone. Two of them never let go of the dry sound: Unit takes it away.
Unit alone (const char* id, const Set& set, double rate = fs) { Unit u (id, rate); u.wet(); if (u.find ("effect") >= 0) u.set ("effect", 10).set ("level", 0); for (const auto& [p, v] : set) u.set (p, v); return u; }

void everywhere()
{
    for (const std::string id : kIds)
    {
        Unit u (id); const auto& ps = u.info().params; u.reset(); const Pair none = u.run (Signal (48000, 0.0)); double hush = 0; for (double v : none.l) hush = std::max (hush, std::abs (v)); between (id + ": silence in, silence out", hush, 0, 1e-9);
        const Signal x = noise (1.0, fs, 0.1, 11); u.reset(); const Pair a = u.run (x); u.reset(); const Pair b = u.run (x); yes (id + ": reset() forgets", a.l == b.l && a.r == b.r);
        for (int size : { 1, 37, 512 }) { Unit v (id, fs, size); v.reset(); const Pair c = v.run (x); double d = 0; for (size_t i = 0; i < x.size(); ++i) d = std::max ({ d, std::abs (c.l[i] - a.l[i]), std::abs (c.r[i] - a.r[i]) }); between (id + ": blocks of " + std::to_string (size) + ", largest difference", d, 0, 1e-4); }
        // Any setting, a square at full scale, then silence.
        uint64_t s = 99; const auto dice = [&s] { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (double) (s >> 40) / 16777216.0; }; double top = 0; bool finite = true, falls = true;
        for (int trial = 0; trial < 14; ++trial)
        {
            Unit v (id, trial % 3 == 2 ? 96000.0 : fs); for (const auto& p : ps) { double r = trial == 0 ? 1.0 : trial == 1 ? 0.0 : dice(); if (p.unit == mr::Unit::choice || p.unit == mr::Unit::onOff) r = std::round (r * p.max) / std::max (1.0f, p.max); v.set (p.id, p.min + r * (p.max - p.min)); if (p.id == "level") v.set ("level", 0); if (p.id == "hold") v.set ("hold", 0); }
            v.reset(); Signal q ((size_t) (v.fs() * 9.0), 0.0); for (size_t i = 0; i < q.size() / 6; ++i) q[i] = (i / 240) % 2 ? 1.0 : -1.0; const Pair y = v.run (q); double early = 0, late = 0; for (size_t i = 0; i < y.size(); ++i) { finite = finite && std::isfinite (y.l[i]) && std::isfinite (y.r[i]); const double p = std::max (std::abs (y.l[i]), std::abs (y.r[i])); top = std::max (top, p); if (i > q.size() / 6 && i < q.size() / 3) early = std::max (early, p); if (i > q.size() * 5 / 6) late = std::max (late, p); } falls = falls && late <= (id == "reverb.matrix-chamber" ? 2.0 : 1.05) * early + 1e-6;
        }
        yes (id + ": fourteen settings, full-scale square: finite", finite); yes (id + ": and nothing grows afterwards", falls); between (id + ": highest peak", top, 0, id == "reverb.four-in-a-row" ? 40 : 14);
        // Load, twelve seconds of noise at the defaults.
        Unit w (id, fs, 256); w.reset(); const Signal n = noise (3.0, fs, 0.1, 5); double best = 1e9; for (int k = 0; k < 4; ++k) { const auto t = std::chrono::steady_clock::now(); w.run (n); best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count()); } between (id + ": load, % of a core", 100.0 * best / 3.0, 0, 6);
        // As it comes: behind the dry sound, and about as loud as the bypass.
        Unit m (id); m.reset(); const Signal dry = sine (0.2, fs, 440.0, 0.2); Signal phrase; for (int k = 0; k < 20; ++k) for (size_t i = 0; i < dry.size(); ++i) phrase.push_back (dry[i] * std::exp (-9.0 * (double) i / fs) * (k % 2 ? 1.0 : 0.7)); const Pair y = m.run (phrase); between (id + ": default against bypass, dB", powerDb (energy (y, 1.0, 4.0) / (2.0 * energy (phrase, fs, 1.0, 4.0))), -2.5, 3.5);
    }
}
// Decay against the display, density, colour of the late tail, sides.
void tail (const char* id, const Set& set, const std::string& name, double tolerance = 0.13, double densest = 320, double spread = 8.2)
{
    Unit u = alone (id, set); const double t = u.fx().readout (3); const Pair h = u.impulse (std::clamp (1.4 * t + 0.8, 1.5, 14.0));
    for (int b : { 1, 2, 3, 4 }) if (0.7071 * kBand[b] * t > 60.0) share (name + ", " + std::to_string ((int) kBand[b]) + " Hz: decay against the display, s", bandDecay (h, kBand[b]), u.fx().readout (b), tolerance);
    double first = 0; for (size_t i = 0; i < h.size(); ++i) if (std::abs (h.l[i]) > 1e-4) { first = 1000.0 * (double) i / fs; break; }
    between (name + ": dense after, ms", dense (h.l, fs) - first, 0, densest); const Flat f = flatness (h.l, fs, std::min (0.8, 0.1 + 0.15 * t), std::clamp (0.35 * t, 0.17, 0.68)); between (name + ": spread of the late spectrum, dB (noise has 5.6)", f.spread, 0, spread); between (name + ": highest line in it, dB", f.peak, 0, 16.5);
}
void tails()
{
    for (int m : { 1, 2 }) tail ("reverb.one-knob", { { "mode", m } }, m == 1 ? "Holy Grail, Hall" : "Holy Grail, Flerb", 0.18);
    for (int p = 0; p < 8; ++p) tail ("reverb.slider-hall", { { "program", p } }, "224, program " + std::to_string (p + 1), 0.15);
    for (double t : { 1.0, 2.2, 6.0 }) tail ("reverb.wandering-hall", { { "rtmid", t }, { "shape", 30 } }, "480L, " + std::to_string (t).substr (0, 3) + " s", 0.14);
    for (int p = 0; p < 3; ++p) tail ("reverb.matrix-chamber", { { "program", p } }, "PCM 70, program " + std::to_string (p + 1), 0.18);
    for (double d : { 0.0, 5.0, 10.0 }) tail ("reverb.hung-steel", { { "damper", d } }, "EMT 140, damper " + std::to_string (d).substr (0, 2), 0.13);
    for (double t : { 0.8, 2.0, 4.5 }) tail ("reverb.lever-room", { { "decay", t } }, "EMT 250, " + std::to_string (t).substr (0, 3) + " s");
    for (int p = 0; p < 4; ++p) tail ("reverb.preset-ninety", { { "program", p }, { "high", 1.0 }, { "lpf", 12000 }, { "hpf", 20 } }, "SPX90, Rev " + std::to_string (p + 1));
    for (int p : { 12, 18, 24, 27 }) tail ("reverb.ninety-nine", { { "program", p } }, "MidiVerb II, program " + std::to_string (p + 1), 0.30, 320, 9.0);
    for (int p = 0; p < 4; ++p) tail ("reverb.four-in-a-row", { { "type", p }, { "pitch", 0 } }, "QuadraVerb, type " + std::to_string (p + 1), 0.14, 320, 9.0);
    for (int m = 0; m < 4; ++m) tail ("reverb.pocket-hall", { { "mode", m } }, "RV-2, mode " + std::to_string (m + 1), 0.19, 320, 9.0);
    for (int m : { 1, 2, 3, 5 }) tail ("reverb.swaying-hall", { { "mode", m } }, "RV-5, mode " + std::to_string (m + 1), 0.13, 320, m == 3 ? 10.5 : 8.2);
    for (int a : { 0, 2, 7 }) tail ("reverb.dozen-spaces", { { "algorithm", a } }, "Space, algorithm " + std::to_string (a + 1), 0.16);
    for (int t : { 0, 1, 2 }) tail ("reverb.clear-evening", { { "type", t }, { "mode", 0 } }, "blueSky, type " + std::to_string (t + 1));
}
void ranges()
{
    const auto t60 = [] (const char* id, const Set& set, double hz) { Unit u = alone (id, set); const double t = std::max ((double) u.fx().readout (3), 0.2); return bandDecay (u.impulse (std::clamp (1.4 * t + 0.8, 1.5, 16.0)), hz); };
    // EMT 140: some 5.5 s at 500 Hz with the damper away, 1 s with it close; less than 1 s at 10 kHz always, so little more than that at 8.
    share ("EMT 140, damper away, 500 Hz, s", t60 ("reverb.hung-steel", { { "damper", 0 } }, 500), 5.5, 0.15); share ("damper close, s", t60 ("reverb.hung-steel", { { "damper", 10 } }, 500), 1.0, 0.18); between ("damper away, 8 kHz, s", t60 ("reverb.hung-steel", { { "damper", 0 } }, 8000), 0.3, 1.2);
    // Treble comes first: the first sound at 4 kHz is ahead of that at 300 Hz.
    { Unit u = alone ("reverb.hung-steel", { { "lowcut", 20 } }); const Pair h = u.impulse (0.4); const auto rise = [&] (double hz) { const Signal s = octave (h.l, fs, hz); double top = 0; for (size_t i = 0; i < 1200; ++i) top = std::max (top, std::abs (s[i])); for (size_t i = 0; i < 1200; ++i) if (std::abs (s[i]) > 0.5 * top) return 1000.0 * (double) i / fs; return 0.0; }; between ("chirp: 300 Hz behind 4 kHz, ms", rise (300) - rise (4000), 1.0, 12.0); }
    // EMT 250: four pre-delays, sixteen decays, ten seconds of Space.
    for (int k = 0; k < 4; ++k) { Unit u = alone ("reverb.lever-room", { { "predelay", k } }); const Pair h = u.impulse (0.5); double at = 0; for (size_t i = 0; i < h.size(); ++i) if (std::abs (h.l[i]) > 2e-3) { at = 1000.0 * (double) i / fs; break; } close ("EMT 250, pre-delay " + std::to_string (20 * k) + " ms", at, 20.0 * k + 0.6, 2.0); }
    share ("EMT 250, first notch, s", t60 ("reverb.lever-room", { { "decay", 0.4 }, { "high", 3 } }, 1000), 0.4, 0.16); share ("last notch, s", t60 ("reverb.lever-room", { { "decay", 4.5 } }, 1000), 4.3, 0.15); share ("bass twice as long, 125 Hz against 1 kHz", t60 ("reverb.lever-room", { { "low", 3 } }, 125) / t60 ("reverb.lever-room", { { "low", 3 } }, 1000), 1.8, 0.2);
    // The clocks: nothing above their bandwidth.
    const auto top = [] (const char* id, const Set& set, double hz) { Unit u = alone (id, set); u.reset(); const Pair p = u.run (sine (1.2, fs, hz, 0.2)); return powerDb (energy (p, 0.4, 1.2) / (0.8 * fs * 0.04)); };
    for (const auto& [id, hz] : { std::pair { "reverb.slider-hall", 12500.0 }, std::pair { "reverb.lever-room", 14500.0 }, std::pair { "reverb.preset-ninety", 16500.0 }, std::pair { "reverb.ninety-nine", 16500.0 }, std::pair { "reverb.pocket-hall", 17000.0 } }) between (std::string (id) + ": " + std::to_string ((int) hz) + " Hz, above its clock, dB", top (id, {}, hz) - top (id, {}, 1000), -200, -30);
    // 480L: Shape puts the loudest moment off, Size spreads the tail; PCM 70: Hold keeps for good; Space: the reverse row rises.
    { double up[2]; for (int k = 0; k < 2; ++k) { Unit u = alone ("reverb.wandering-hall", { { "shape", k ? 230 : 0 }, { "spread", 220 }, { "rtmid", 0.8 } }); up[k] = buildUp (u.impulse (1.5), 0.02).peak; } between ("480L: the loudest moment comes later with Shape, ms", up[1] - up[0], 80, 400); }
    { Unit u = alone ("reverb.matrix-chamber", {}); u.reset(); u.run (noise (1.0, fs, 0.1, 3)); u.set ("hold", 1); u.run (Signal (48000, 0.0)); const Pair a = u.run (Signal (48000, 0.0)); u.run (Signal (48000 * 20, 0.0)); const Pair b = u.run (Signal (48000, 0.0)); close ("PCM 70: Hold twenty seconds later, dB", powerDb (energy (b, 0, 1) / energy (a, 0, 1)), 0.0, 2.5); }
    for (const auto& [name, id, set] : std::vector<std::tuple<std::string, const char*, Set>> { { "Space, Reverse", "reverb.dozen-spaces", { { "algorithm", 5 }, { "size", 0 }, { "delay", 0 }, { "seven", 0 }, { "decay", 30 } } }, { "SPX90, Reverse Gate", "reverb.preset-ninety", { { "program", 7 }, { "size", 15 } } }, { "MidiVerb II, program 44", "reverb.ninety-nine", { { "program", 43 } } }, { "QuadraVerb, Reverse", "reverb.four-in-a-row", { { "type", 4 }, { "pitch", 0 } } } })
    { Unit u = alone (id, set); const Pair h = u.impulse (1.5); const double end = buildUp (h, 0.02).peak; between (name + ": rises, last third against first third of the way, dB", powerDb (energy (h, 0.00067 * end, 0.001 * end) / energy (h, 0, 0.00033 * end)), 6, 90); between (name + ": and stops, 150 ms later, dB", powerDb (energy (h, 0.001 * end + 0.15, 0.001 * end + 0.17) / energy (h, 0.001 * end - 0.02, 0.001 * end)), -500, -14); }
    // Bloom rises, then rings.
    { Unit u = alone ("reverb.ninety-nine", { { "program", 44 } }); const Pair h = u.impulse (3.0); between ("Bloom: half of its height comes after, ms", buildUp (h, 0.05).half, 60, 500); between ("and it rings on for, s at 1 kHz", bandDecay (h, 1000), 2.5, 6.0); }
    // Gates close.
    for (const auto& [name, id, set] : std::vector<std::tuple<std::string, const char*, Set>> { { "SPX90, Gate Reverb", "reverb.preset-ninety", { { "program", 6 }, { "hold", 250 }, { "release", 20 } } }, { "RV-2, Gate", "reverb.pocket-hall", { { "mode", 4 }, { "time", 4 } } }, { "RV-5, Gate", "reverb.swaying-hall", { { "mode", 4 }, { "time", 4 } } } }) { Unit u = alone (id, set); u.reset(); Signal x = noise (1.2, fs, 0.2, 8, 0.02); const Pair p = u.run (x); between (name + ": 0.7 s after a stroke against 0.1 s, dB", powerDb (energy (p, 0.7, 0.75) / energy (p, 0.1, 0.15)), -500, -40); }
    // Shimmer: 440 Hz in, 880 Hz grows out of it.
    for (const auto& [name, id, set] : std::vector<std::tuple<std::string, const char*, Set>> { { "blueSky", "reverb.clear-evening", { { "mode", 2 }, { "decay", 7 }, { "highdamp", 9 } } }, { "Space", "reverb.dozen-spaces", { { "algorithm", 11 }, { "seven", 50 }, { "eight", 50 }, { "nine", 100 }, { "decay", 60 } } } }) { Unit u = alone (id, set); u.reset(); const Pair p = u.run (sine (3.0, fs, 440.0, 0.2, 1.5)); const double an = toneDb (p.l, fs, 1.6, 32768, 880) - toneDb (p.l, fs, 1.6, 32768, 440); between (name + ": the octave against the note, dB", an, -30, 15); }
    // MidiVerb II: 99 programs, all of them sound, none is much louder than the others.
    { double lo = 99, hi = -99; for (int p = 0; p < 99; ++p) { Unit u = alone ("reverb.ninety-nine", { { "program", p } }); u.reset(); const Pair q = u.run (noise (2.5, fs, 0.1, 4, 2.0)); const double e = powerDb (energy (q, 1.0, 2.0) / (2.0 * 0.01 * fs)); lo = std::min (lo, e); hi = std::max (hi, e); } between ("MidiVerb II: the softest of 99, dB against in", lo, -14, 6); between ("the loudest, dB", hi, -14, 6); }
}
// The same height and decay at every rate of the host.
void rates()
{
    for (const char* id : kIds) for (double rate : { 44100.0, 96000.0 })
    {
        const auto level = [&] (double r) { Unit u = alone (id, {}, r); for (const char* p : { "moddepth", "wander", "chorus" }) if (u.find (p) >= 0) u.set (p, 0); u.reset(); Pair p = u.run (noise (2.0, r, 0.02 * std::sqrt (r / 48000.0), 6)); for (Signal* y : { &p.l, &p.r }) { Biquad::make (Biquad::low, r, 3000.0, 0.7).run (*y); Biquad::make (Biquad::high, r, 200.0, 0.7).run (*y); } return powerDb ((energy (p.l, r, 0.6, 2.0) + energy (p.r, r, 0.6, 2.0)) / r); };
        close (std::string (id) + ": level at " + std::to_string ((int) rate) + " Hz against 48000, dB", level (rate) - level (fs), 0.0, 1.6);
    }
}
} // namespace

int main (int argc, char** argv)
{
    const std::string part = argc > 1 ? argv[1] : "";
    if (part.empty() || part == "all") everywhere(); if (part.empty() || part == "tails") tails(); if (part.empty() || part == "ranges") ranges(); if (part.empty() || part == "rates") rates();
    return finish();
}
