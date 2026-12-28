#pragma once
// Shared by the DelayTestThird programs.
#include "DelayTestTools.h"

namespace delaytest
{
// Note 1/4 at 150 bpm has to give exactly what 400 ms on the dial give, whatever stands around the delay.
template <typename Fn>
void sameAs400 (const std::string& id, const char* time, const char* note, Fn&& setup)
{
    Unit a (id), b (id);
    setup (a); setup (b);
    a.tempo (150).set (time, 1).set (note, 10).settle(); b.tempo (150).set (time, 400).settle();
    const auto x = noise (48000, 0.2, 3);
    const auto one = a.run (x), two = b.run (x);
    yes (id + ": " + time + ", 1/4 at 150 bpm is 400 ms to the last bit", one.l == two.l && one.r == two.r);
}
// Response in dB of what a pulse, sent so that it arrives at `seconds` after reset(), meets
// there. For filters that move, whose path is the same after every reset().
template <typename Fn>
std::vector<double> snapshot (Unit& u, double delayMs, double seconds, int length, const std::vector<double>& hz, Fn&& pick)
{
    const double rate = u.fs();
    const int arrival = (int) std::lround (seconds * rate), sent = arrival - (int) std::lround (0.001 * delayMs * rate);
    u.settle();
    if (sent > 0) u.quiet (sent);
    const auto p = u.run (pulse (arrival - sent + length, 0.1));
    const Signal& h = pick (p);
    std::vector<double> out;
    for (double f : hz) out.push_back (response (h, arrival - sent - 60, length + 60, rate, f) - db (0.1));
    return out;
}
inline std::vector<double> grid (double from, double to, double ratio) { std::vector<double> f; for (double x = from; x <= to; x *= ratio) f.push_back (x); return f; }
// Place of the largest or smallest value on a grid of ratios, refined by a parabola.
inline double extreme (const std::vector<double>& hz, const std::vector<double>& db, bool top, size_t from = 0, size_t to = 0)
{
    if (to == 0) to = hz.size();
    size_t best = from;
    for (size_t i = from; i < to; ++i) if (top ? db[i] > db[best] : db[i] < db[best]) best = i;
    if (best == 0 || best + 1 >= hz.size()) return hz[best];
    const double a = db[best - 1], b = db[best], c = db[best + 1], bend = a - 2 * b + c;
    return hz[best] * std::pow (hz[1] / hz[0], bend != 0 ? 0.5 * (a - c) / bend : 0);
}
// --- for the blocks with a switch, all at 48 kHz -------------------------------------------------
constexpr double kRate = 48000.0;
// Plays `before`, turns the switch on, goes on with `after`; returns what comes out from the switch on.
inline Pair press (Unit& u, const Signal& before, const Signal& after)
{
    u.set ("hold", 0).settle();
    u.run (before);
    u.set ("hold", 1);
    return u.run (after);
}
inline Signal silence (double seconds) { return Signal ((size_t) (seconds * kRate)); }
inline Signal tones (int n, std::vector<std::pair<double, double>> parts, int from = 0) // Hz and level
{
    Signal s ((size_t) n);
    double turn = 0.3;
    for (const auto& [hz, amp] : parts) { turn += 1.1; for (int i = 0; i < n; ++i) s[(size_t) i] += (float) (amp * std::sin (2 * kPi * hz * (i + from) / kRate + turn)); }
    return s;
}
// The strongest line around a frequency, by a Hann window as long as the stretch.
inline double line (const Signal& s, int from, int n, double guess, double cents_)
{
    double best = -400, at = 0;
    const double span = guess * (std::exp2 (cents_ / 1200) - 1);
    for (double f = guess - span; f <= guess + span; f += 0.1 * kRate / n) if (const double v = level (s, from, n, kRate, f); v > best) { best = v; at = f; }
    return pitch (s, from, n, kRate, at);
}
inline std::vector<double> clicks (const Signal& s, double share = 0.3) // ms, one per 5 ms
{
    std::vector<double> at; const double limit = share * peak (s);
    for (int i = 0; i < (int) s.size(); ++i) if (std::abs (s[(size_t) i]) > limit)
    {
        int top = i; for (int k = i; k < i + 48 && k < (int) s.size(); ++k) if (std::abs (s[(size_t) k]) > std::abs (s[(size_t) top])) top = k;
        at.push_back (top * 1000 / kRate); i += 240;
    }
    return at;
}
} // namespace delaytest
