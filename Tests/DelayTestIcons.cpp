// The echoes that are asked for by name (IconDelays.cpp): first what has to hold for all of them, then what makes each
// one the device it is named after, against published figures where there are some.
#include "DelayTestTools.h"
using namespace delaytest;

namespace
{
constexpr double fs = 48000.0;
// Highest load in percent, highest peak with every control at its end (Level alone gives 12 dB), and how far the colour of a repeat may
// change with the rate; 99 where a transport or an oscillator that never rests moves the tone it is measured with.
struct Entry { const char* id; double cpu, loud, tilt; };
const Entry kAll[] {
    { "delay.sixteen-ways", 3, 4, 99 }, { "delay.button-loop", 4, 12, 2.0 }, { "delay.six-chains", 3, 5, 0.9 }, { "delay.rose-bucket", 6, 5, 0.9 }, { "delay.eight-buckets", 3, 6, 0.9 }, { "delay.walnut-bucket", 3, 5, 0.9 },
    { "delay.elastic-bucket", 3, 8, 0.9 }, { "delay.smeared-repeats", 3, 9, 0.8 }, { "delay.swept-clock", 4, 9, 99 }, { "delay.eight-modes", 3, 12, 0.8 }, { "delay.ten-dials", 3, 5, 0.8 }, { "delay.two-engines", 4, 60, 99 } };

// What a block adds to the dry sound: the output less the input at the height it has in it.
Signal echoes (Unit& u, const Signal& x, bool right = false)
{
    u.settle(); const auto y = u.run (x); const Signal& s = right ? y.r : y.l; double xy = 0, xx = 1e-30; const size_t early = std::min (x.size(), (size_t) (0.012 * fs)); for (size_t i = 0; i < early; ++i) { xy += (double) x[i] * s[i]; xx += (double) x[i] * x[i]; }
    Signal d (s.size()); const double a = xy / xx; for (size_t i = 0; i < d.size(); ++i) d[i] = (float) (s[i] - a * x[i]); return d;
}
// The loudest moment of a burst of 700 Hz that comes back, in ms after the burst began, between two times.
double returns (const Signal& y, double from, double to)
{
    double best = 0, at = 0; const int w = (int) (0.010 * fs); for (int i = (int) (0.001 * from * fs); i + w < (int) std::min ((double) y.size(), 0.001 * to * fs); i += 24) { const double e = rms (y, i, w); if (e > best * 1.0001) { best = e; at = 1000.0 * i / fs; } } return at;
}
Signal knock (double seconds, double amp = 0.1) { return burst ((int) (seconds * fs), fs, 700.0, amp, 0, (int) (0.010 * fs), (int) (0.003 * fs)); }
Unit unit (const char* id) { Unit u (id, fs); u.defaults().maybe ("noise", 0).maybe ("wow", 0).maybe ("moddepth", 0).maybe ("depth", 0).maybe ("amount", 0).maybe ("age", 0); return u; }

void everywhere()
{
    for (const auto& e : kAll)
    {
        Common c; c.cpuLimit = e.cpu; c.loud = e.loud; c.levelDb = 3.0; c.silenceDb = -55.0; c.tiltDb = e.tilt; c.centred = std::string (e.id) != "delay.ten-dials" && std::string (e.id) != "delay.smeared-repeats" && std::string (e.id) != "delay.two-engines"; common (e.id, c);
        // Blocks of any size give the same sound.
        const auto x = noise (24000, 0.2, 5); Unit a (e.id, fs, 64), b (e.id, fs, 37); a.defaults().settle(); b.defaults().settle(); const auto p = a.run (x), q = b.run (x); double d = 0; for (size_t i = 0; i < x.size(); ++i) d = std::max (d, (double) std::abs (p.l[i] - q.l[i])); between (std::string (e.id) + ": blocks of 37 against 64 samples, largest difference", d, 0, 1.0e-4);
    }
}
void lineSix()
{
    const char* id = "delay.sixteen-ways"; std::printf ("--- %s\n", id);
    for (int m : { 0, 1, 4, 5, 7, 8 }) { Unit u = unit (id); u.set ("model", m).set ("time", 400).set ("tweak", m == 0 ? 0 : 5).set ("tweez", m == 5 || m == 8 ? 0 : 5).set ("repeats", 2); near ("model " + std::to_string (m) + ": first echo at 400 ms", returns (echoes (u, knock (1.0)), 200, 700), 400, 6); }
    // Heads at a quarter, a half, three quarters and all of the time; Tweak and Tweez put them down.
    { Unit u = unit (id); u.set ("model", 2).set ("time", 400).set ("repeats", 0).set ("tweak", 2.6).set ("tweez", 0); near ("Multi-Head, head 1 alone, ms", returns (echoes (u, knock (0.8)), 50, 700), 100, 6); u.set ("tweak", 0).set ("tweez", 5.2); near ("Multi-Head, head 4 alone, ms", returns (echoes (u, knock (0.8)), 50, 700), 400, 6); }
    { Unit u = unit (id); u.set ("model", 10).set ("time", 300).set ("tweak", 5).set ("repeats", 0).set ("tweez", 0); near ("Stereo Delays: left, ms", returns (echoes (u, knock (0.8)), 50, 700), 300, 6); near ("right by Tweak, ms", returns (echoes (u, knock (0.8), true), 50, 700), 20 * std::sqrt (125.0), 8); }
    { Unit u = unit (id); u.set ("model", 11).set ("time", 300).set ("tweak", 5).set ("tweez", 10).set ("repeats", 6); near ("Ping Pong: left, ms", returns (echoes (u, knock (0.8)), 50, 420), 300, 6); near ("right half way to the next one, ms", returns (echoes (u, knock (0.8), true), 50, 700), 450, 8); }
    { Unit u = unit (id); u.tempo (120).set ("model", 9).set ("time", 2400).set ("repeats", 0).set ("tweez", 0); near ("Rhythmic Delay, end of the dial at 120 bpm: a quarter, ms", returns (echoes (u, knock (0.8)), 50, 750), 500, 6); }
    // Lo Res: 24 bits at one end, 6 at the other.
    { double rest[2]; for (int k = 0; k < 2; ++k) { Unit u = unit (id); u.set ("model", 6).set ("tweak", 10).set ("tweez", 10 * k).set ("repeats", 0).set ("time", 100).set ("mix", 10); u.settle(); const auto y = u.run (sine (48000, fs, 500, 0.05)).l; const double t = std::abs (tone (y, 12000, 36000, fs, 500)); rest[k] = db (std::sqrt (std::max (1e-14, std::pow (rms (y, 12000, 36000), 2) - 0.5 * t * t)) / (t / std::sqrt (2.0))); } between ("Lo Res at 24 bits: what is not the tone, dB", rest[0], -200, -75); between ("Lo Res at 6 bits, dB", rest[1], -24, -6); }
    { Unit u = unit (id); u.set ("model", 15).set ("transport", 1).set ("mix", 10).set ("tweez", 0).settle(); Signal a = pluck (48000, fs, 220, 0.2), b = a; u.run (a.data(), b.data(), 48000); u.set ("transport", 2); const auto y = u.quiet (48000).l, z = u.quiet (48000).l; double d = 0; for (size_t i = 4000; i < 40000; ++i) d = std::max (d, (double) std::abs (y[i] - z[i])); between ("Loop Sampler: the second round is the first one", d, 0, 1.0e-4); between ("and as loud as it was played, dB", db (rms (y, 2000, 40000) / rms (pluck (48000, fs, 220, 0.2), 2000, 40000)), -1, 1);
      u.set ("half", 1); const auto s = u.quiet (96000).l; near ("Half Speed: an octave down, Hz", pitch (s, 24000, 48000, fs, 110), 110, 0.5); }
}
// The colour of a repeat has to be the same at every rate of the host, nothing moving.
void rates()
{
    const auto colour = [] (double rate, const char* id, const std::vector<std::pair<const char*, double>>& set) { Unit u (id, rate); u.maybe ("mix", 100).maybe ("noise", 0); for (const auto& [p, v] : set) u.set (p, v); double v[2]; int k = 0; for (double hz : { 3000.0, 300.0 }) { u.settle(); const int n = (int) (1.4 * rate); v[k++] = level (u.run (sine (n, rate, hz, 0.01)).l, (int) (0.9 * rate), (int) (0.4 * rate), rate, hz); } return v[0] - v[1]; };
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        const std::string at = ", 3 kHz against 300 Hz at " + std::to_string ((int) rate) + ", dB off"; const auto same = [&] (const char* name, const char* id, const std::vector<std::pair<const char*, double>>& set) { near (name + at, colour (rate, id, set), colour (48000, id, set), 0.8); };
        same ("DL4, Digital Delay", "delay.sixteen-ways", { { "model", 7 }, { "time", 200 }, { "repeats", 0 } }); same ("DL4, Analog w/ Mod at rest", "delay.sixteen-ways", { { "model", 5 }, { "tweez", 0 }, { "time", 200 }, { "repeats", 0 } }); same ("PCM 42", "delay.swept-clock", { { "depth", 0 }, { "time", 200 }, { "feedback", 0 } }); same ("Echosystem, Analog", "delay.two-engines", { { "mode", 2 }, { "two", 0 }, { "route", 0 }, { "time", 200 }, { "feedback", 0 } });
    }
}
void greenBox()
{
    const char* id = "delay.six-chains"; std::printf ("--- %s\n", id);
    for (double ms : { 60.0, 300.0 }) { Unit u = unit (id); u.set ("time", ms).set ("regen", 0).set ("mix", 5); near ("delay, ms", returns (echoes (u, knock (0.7)), 0.5 * ms, ms + 200), ms, 5); }
    // The four filters follow the clock: 1.5 to 2.2 kHz at 300 ms, twenty times as high at 15 ms.
    const auto treble = [&] (double ms) { Unit u = unit (id); u.set ("time", ms).set ("regen", 0).set ("mix", 10).set ("input", -12); double v[2]; int k = 0; for (double hz : { 3000.0, 400.0 }) { u.settle(); v[k++] = level (u.run (sine (48000, fs, hz, 0.02)).l, 24000, 24000, fs, hz); } return v[0] - v[1]; };
    const double slow = treble (300), quick = treble (40); between ("300 ms: 3 kHz against 400 Hz, dB", slow, -45, -14); between ("40 ms, dB", quick, -4, 3);
    // Regen at its end: the loop grows and is held by two diodes at some tenths of a volt.
    { Unit u = unit (id); u.set ("regen", 10).set ("time", 200).set ("mix", 10); u.settle(); auto x = knock (20.0, 0.3); const auto y = u.run (x).l; between ("Regen 10, twenty seconds later against the first repeat, dB", db (rms (y, 19 * 48000, 24000) / rms (y, 9600, 9600)), -6, 26); between ("and never louder than, dBFS", db (peak (y)), -60, 3); }
}
void companded()
{
    std::printf ("--- the companded pedals\n");
    for (const char* id : { "delay.rose-bucket", "delay.eight-buckets" })
    {
        const std::string back = Unit (id).has ("repeat") ? "repeat" : "feedback"; Unit u = unit (id); u.set ("time", 250).set (back, 0); near (std::string (id) + ": 250 ms", returns (echoes (u, knock (0.7)), 100, 500), 250, 7);
        Unit v = unit (id); v.set ("time", 200).set (back, 10); v.settle(); const auto y = v.run (knock (12.0, 0.2)).l; between (std::string (id) + ": the end of the dial holds the loop, 11 s later, dB", db (rms (y, 11 * 48000, 24000) / rms (y, 9600, 9600)), -8, 24); between ("without getting out of hand, dBFS", db (peak (y)), -60, 9);
        double got[2]; int k = 0; for (double amp : { 0.01, 0.1 }) { Unit w = unit (id); w.set ("time", 100).set (back, 0); const auto e = echoes (w, sine (24000, fs, 500, amp)); got[k++] = db (rms (e, 14400, 7200) / amp); } near (std::string (id) + ": ten times as loud in, ten times as loud out, dB off", got[1] - got[0], 0, 3.0);
    }
    // The second version of the AD-9 lifts and cuts the treble at another place; what is left over is brighter.
    const auto against = [&] (const char* id, int parts, double hz) { Unit u = unit (id); u.set ("time", 280).maybe ("repeat", 0).maybe ("feedback", 0).maybe ("parts", parts); double v[2]; int j = 0; for (double f : { hz, 500.0 }) v[j++] = level (echoes (u, sine (72000, fs, f, 0.02)), 36000, 32000, fs, f); return v[0] - v[1]; };
    const double first = against ("delay.rose-bucket", 0, 1500), second = against ("delay.rose-bucket", 1, 1500);
    between ("AD-9, first version: a hump at 1.5 kHz, dB", first, 4, 10); between ("second version: half of it, dB", second, 0.5, 4); between ("and next to nothing at 3 kHz, dB", against ("delay.rose-bucket", 0, 3000), -60, -20);
}
void others()
{
    std::printf ("--- what the others are known for\n");
    { Unit u = unit ("delay.button-loop"); u.set ("time", 330).set ("repeat", 0).set ("head1", 1).set ("head2", 0).set ("head3", 0); near ("Copicat: head 1, ms", returns (echoes (u, knock (0.7)), 40, 600), 0.34 * 330, 6); u.set ("head1", 0).set ("head3", 1); near ("head 3, ms", returns (echoes (u, knock (0.7)), 40, 600), 330, 6); u.set ("head3", 0); const auto y = echoes (u, knock (0.7)); between ("no head down: nothing, dBFS", db (peak (y, 4800)), -500, -50); }
    { Unit u = unit ("delay.walnut-bucket"); u.set ("time", 600).set ("feedback", 0).set ("range", 1); near ("MF-104M: Long, ms", returns (echoes (u, knock (1.0)), 100, 900), 600, 8); u.set ("range", 0); near ("Short halves it, ms", returns (echoes (u, knock (1.0)), 100, 900), 300, 8); Unit v = unit ("delay.walnut-bucket"); v.set ("feedback", 10).set ("time", 300); v.settle(); const auto y = v.run (knock (15.0, 0.1)).l; between ("full feedback sings on, dB after 14 s", db (rms (y, 14 * 48000, 24000) / rms (y, 14400, 9600)), -6, 30); between ("and stays below, dBFS", db (peak (y)), -60, 6); }
    {
        Unit u = unit ("delay.elastic-bucket"); u.set ("time", 300).set ("repeats", 0).set ("stretch", 0).set ("pull", 1); u.settle(); u.quiet (96000); const auto y = u.run (knock (2.0)).l; near ("Rubberneck held, left half: four times the time, ms", returns (y, 300, 1900), 1200, 15);
        u.set ("stretch", 10); u.quiet (96000); const auto z = u.run (knock (1.0)).l; near ("right half: a quarter, ms", returns (z, 40, 900), 75, 6); Unit v = unit ("delay.elastic-bucket"); v.set ("repeats", 0).set ("time", 200).set ("regen", 10).set ("push", 1); v.settle(); const auto w = v.run (knock (6.0)).l; between ("Regen held: the loop goes on by itself, dB after 5 s", db (rms (w, 240000, 24000) / rms (w, 9600, 9600)), -10, 30);
    }
    {
        Unit u = unit ("delay.smeared-repeats"); u.set ("mode", 4).set ("bounce", 0).set ("time", 3.6).set ("decay", 5).set ("repeats", 0); int seen[2]; for (int k = 0; k < 2; ++k) { u.set ("repeats", k == 0 ? 0 : 3); const auto y = u.set ("blend", 10).settle().run (knock (4.0, 0.2)); Signal s = y.l; for (size_t i = 0; i < s.size(); ++i) s[i] = s[i] + y.r[i]; int n = 0; bool up = false; for (int i = 1200; i + 480 < (int) s.size(); i += 240) { const bool loud = rms (s, i, 480) > 0.002; n += loud && ! up; up = loud; } seen[k] = n; } near ("Hazarai: Repeats at the left end, repeats heard", seen[0], 1, 0); near ("Repeats at 3, heard", seen[1], 5, 0);
// A plucked note: its echo is loudest at its beginning, turned round it is loudest at its end.
        double late[2]; for (int k = 0; k < 2; ++k) { Unit v = unit ("delay.smeared-repeats"); v.set ("mode", k == 0 ? 1 : 6).set ("blend", 10).set ("decay", 0).set ("repeats", 0).set ("time", k == 0 ? 5.5 : 2.9).set ("bounce", 0); v.settle(); auto x = pluck (48000, fs, 300, 0.3); for (int i = 0; i < 48000; ++i) x[(size_t) i] = i < 9600 ? (float) (x[(size_t) i] * std::exp (-i / 1900.0)) : 0.0f; const auto y = v.run (x).l; int from = 0; const double top = peak (y); while (from < 47000 && std::abs (y[(size_t) from]) < 0.04 * top) ++from; double best = 0; int at = from; for (int i = from; i + 480 < 48000; i += 48) if (const double e = rms (y, i, 480); e > best) { best = e; at = i; } late[k] = 1000.0 * (at - from) / fs; } between ("Hazarai, echo: from its beginning to its loudest moment, ms", late[0], 0, 15); between ("Reverse Echo, ms", late[1], 40, 260);
    }
    {
        for (double s : { 0.5, 1.0, 1.5 }) { Unit u = unit ("delay.swept-clock"); u.set ("time", 300).set ("feedback", 0).set ("sweep", s); near ("PCM 42: Manual Sweep " + std::to_string (s).substr (0, 3) + ", ms", returns (echoes (u, knock (0.8)), 60, 700), 300 * s, 6); }
        const auto top = [] (int twice, double hz) { Unit u = unit ("delay.swept-clock"); u.set ("time", 100).set ("feedback", 0).set ("mix", 100).set ("twice", twice); double v[2]; int k = 0; for (double f : { hz, 500.0 }) { u.settle(); v[k++] = level (u.run (sine (48000, fs, f, 0.05)).l, 24000, 24000, fs, f); } return v[0] - v[1]; }; near ("x1: -3 dB at 16 kHz", top (0, 16000), -3, 1.5); near ("x2: -3 dB at 6 kHz", top (1, 6000), -3, 1.5);
        Unit u = unit ("delay.swept-clock"); u.set ("time", 400).set ("mix", 100).set ("feedback", 90); u.settle(); auto x = pluck (24000, fs, 220, 0.2); u.run (x); u.set ("hold", 1); const auto a = u.quiet (48000).l; u.quiet (48000 * 20); const auto b = u.quiet (48000).l; near ("Infinite Repeat: twenty seconds later, dB", db (rms (b, 0, 48000) / rms (a, 0, 48000)), 0, 1.0);
    }
    { constexpr double low[8] { 1, 50, 200, 800, 0, 20, 20, 300 }, high[8] { 50, 200, 800, 3200, 0, 800, 800, 3200 }; for (int m : { 0, 1, 2, 3, 5, 6, 7 }) for (int k = 0; k < 2; ++k) { Unit u = unit ("delay.eight-modes"); u.set ("mode", m).set ("time", 10 * k); u.settle(); u.quiet (64); near ("DD-7: mode " + std::to_string (m) + (k ? ", right end, ms" : ", left end, ms"), u.fx().readout (0), k ? high[m] : low[m], 0.01 * high[m]); } Unit v = unit ("delay.eight-modes"); v.set ("mode", 2).set ("time", 0).set ("feedback", 0); near ("and heard at 200 ms", returns (echoes (v, knock (0.6)), 60, 500), 200, 5); }
    { Unit u = unit ("delay.ten-dials"); u.set ("mix", 100).set ("timea", 200).set ("timeb", 350).set ("backa", 0).set ("backb", 0).set ("delaymix", 50); u.settle(); const auto y = u.run (knock (0.8)); near ("TimeFactor: A left, ms", returns (y.l, 60, 700), 200, 5); near ("B right, ms", returns (y.r, 60, 700), 350, 5); u.set ("delaymix", 0); u.settle(); const auto z = u.run (knock (0.8)); near ("Delay Mix at 0: A right too, ms", returns (z.r, 60, 700), 200, 5); }
    { double at[2]; for (int k = 0; k < 2; ++k) { Unit u = unit ("delay.two-engines"); u.set ("mode", 0).set ("mode2", 0).set ("one", 0).set ("one2", 0).set ("time", 200).set ("time2", 300).set ("mix", 100).set ("mix2", 100).set ("feedback", 0).set ("feedback2", 0).set ("route", k + 1); u.settle(); at[k] = returns (u.run (knock (0.9)).l, 60, 800); } near ("Echosystem: side by side the first echo comes after, ms", at[0], 250, 60); near ("one after the other after the sum, ms", at[1], 500, 6); }
}
} // namespace

int main (int argc, char** argv)
{
    if (argc > 1) { const std::string id = argv[1]; for (const auto& e : kAll) if (id == e.id) { Common c; c.cpuLimit = e.cpu; c.loud = e.loud; common (e.id, c); } return finish(); }
    everywhere(); rates(); lineSix(); greenBox(); companded(); others();
    return finish();
}
