// Tape colour and chewed tape: tone and curve of the first, movement, holes and echo
// of the second.
#include "ModulationTestTools.h"

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;

double low (const std::vector<double>& v) { return *std::min_element (v.begin(), v.end()); }
double high (const std::vector<double>& v) { return *std::max_element (v.begin(), v.end()); }

// Changes of delay in milliseconds, one value per `hop` samples; the resampler's own is constant.
std::vector<double> movement (const Signal& s, double hz, int cycles, int hop, int from)
{
    std::vector<double> d = delays (follow (s, kRate, hz, cycles, hop, from), hz, 0.0, 0.0);
    for (double& v : d) v *= 1000.0;
    return d;
}
// Pitch in cents from the slope of the delay, over `gap` values.
std::vector<double> pitch (const std::vector<double>& ms, double step, size_t gap)
{
    std::vector<double> c; for (size_t i = gap; i < ms.size(); ++i) c.push_back (1200.0 * std::log2 (1.0 - 0.001 * (ms[i] - ms[i - gap]) / ((double) gap * step)));
    return c;
}
// Power of a curve between two frequencies, Hann window.
double power (const std::vector<double>& y, double step, double from, double to)
{
    const size_t n = y.size(); double mean = 0.0; for (double v : y) mean += v / (double) n;
    double sum = 0.0;
    for (int k = std::max (1, (int) std::ceil (from * (double) n * step)); k <= (int) (to * (double) n * step); ++k)
    {
        Complex s = 0.0; for (size_t i = 0; i < n; ++i) s += (y[i] - mean) * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) n)) * std::polar (1.0, -2.0 * kPi * k * (double) i / (double) n);
        sum += std::norm (s);
    }
    return sum;
}

void colour()
{
    std::printf ("--- tape colour\n");
    Unit u ("tape-colour");
    u.set ("wow", 0).set ("saturation", 0).set ("texture", 0).set ("highcut", 20000);
    const double bumps[] { 30.0, 60.0, 120.0 }, tops[] { 6500.0, 11375.0, 19906.0 };
    double found[3] {};
    for (int s = 0; s < 3; ++s)
    {
        u.set ("speed", s);
        double best = -100.0;
        std::vector<double> y;
        for (int k = 0; k < 40; ++k) y.push_back (db (std::abs (response (u, 18.0 * std::exp2 (k / 10.0), 0.01, 0.6))));
        for (size_t k = 1; k + 1 < y.size(); ++k) if (y[k] > best && y[k] > y[k - 1] && y[k] >= y[k + 1]) { best = y[k]; found[s] = 18.0 * std::exp2 (((double) k + 0.5 * (y[k - 1] - y[k + 1]) / (y[k - 1] - 2.0 * y[k] + y[k + 1])) / 10.0); }
        within (text ("Tape Speed %.0f: head bump, Hz", s), found[s], bumps[s], 8.0);
        const double flat = db (std::abs (response (u, 1000.0, 0.01)));
        between (text ("Tape Speed %.0f: height of the bump above 1 kHz, dB", s), best - flat, 2.0, 4.0);
        // Loss of a two-pole low-pass with a Q of 0.6: -4.4 dB at its corner.
        if (s < 2) near (text ("Tape Speed %.0f: loss at %.0f Hz, dB", s, tops[s]), db (std::abs (response (u, tops[s], 0.01))) - flat, db (0.6), 0.6);
    }
    within ("bump at 7.5 against 3.75 ips (specification: an octave per doubling, 10 %)", found[1] / found[0], 2.0, 10.0);
    within ("bump at 15 against 7.5 ips", found[2] / found[1], 2.0, 10.0);

    // Hiss and flicker belong to a recording.
    u.set ("speed", 1);
    const Signal in = noise (96000, 0.3, 5);
    const Stereo plain = u.settle().run (in), textured = u.set ("texture", 100).settle().run (in);
    yes ("Saturation 0: Texture 100 changes nothing, to the last bit (specification: none)", plain.l == textured.l);
    u.set ("saturation", 100);
    const Signal tone1 = sine (96000, kRate, 1000.0, 0.1);
    const Signal rough = u.settle().run (tone1).l, clean = u.set ("texture", 0).settle().run (tone1).l;
    const auto rest = [] (const Signal& s) { const double all = rms (s, 48000, 48000); double harmonics = 0.0; for (int k = 1; k < 20; ++k) harmonics += 0.5 * std::norm (tone (s, 48000, 48000, kRate, 1000.0 * k)); return db (std::sqrt (std::max (0.0, all * all - harmonics)) / all); };
    between ("Saturation 100, Texture 100: what is neither tone nor harmonic, dB", rest (rough), -30.0, -12.0);
    between ("Saturation 100, Texture 0: the same, dB", rest (clean), -400.0, -60.0);
    u.set ("texture", 100).settle();
    between ("Texture 100 without a signal, dBFS", db (peak (u.run (Signal (48000)).l)), -400.0, -200.0);

    // Curve: third harmonic of a loud tone grows with Saturation, and the level stays in reach.
    u.set ("texture", 0); double before = -200.0;
    for (double x : { 0.0, 25.0, 50.0, 100.0 })
    {
        u.set ("saturation", x).settle();
        const Signal s = u.run (sine (72000, kRate, 440.0, 0.25)).l;
        const double first = std::abs (tone (s, 24000, 48000, kRate, 440.0)), third = db (std::abs (tone (s, 24000, 48000, kRate, 1320.0)) / first);
        between (text ("Saturation %.0f: third harmonic of -12 dBFS, dB, more than before", x), third, before + 3.0, x < 1.0 ? -45.0 : -8.0);
        near (text ("Saturation %.0f: level against the input, dB", x), db (first / 0.25), 1.5, 4.5);
        before = third;
    }
    // A treble tone meets the emphasis and is bent sooner than a bass tone.
    u.set ("saturation", 30);
    const auto third = [&u] (double hz) { u.settle(); const Signal s = u.run (sine (72000, kRate, hz, 0.25)).l; return std::abs (tone (s, 24000, 48000, kRate, 3.0 * hz)) / std::abs (tone (s, 24000, 48000, kRate, hz)); };
    between ("third harmonic of 4 kHz against 200 Hz, before the losses above it, dB", db (third (4000.0) / third (200.0)), 0.0, 30.0);

    // Wow and flutter, read from a tone through half a minute of it.
    u.set ("saturation", 0).set ("wow", 100);
    double shake[3] {};
    for (int s = 0; s < 3; ++s)
    {
        u.set ("speed", s).settle();
        // The delay may run half a period of the tone between two looks at it, no more.
        const std::vector<double> fast = movement (u.run (sine ((int) (30.0 * kRate), kRate, 2000.0, 0.1)).l, 2000.0, 8, 96, 9600), c = pitch (fast, 0.002, 2);
        std::vector<double> d; for (size_t i = 0; i < fast.size(); i += 5) d.push_back (fast[i]);
        const double wow = power (d, 0.01, 0.4, 2.1), flutter = power (d, 0.01, 4.8, 12.5), all = power (d, 0.01, 0.0, 45.0);
        between (text ("Tape Speed %.0f: share of the movement between 0.5 and 2 or 5 and 12 Hz (specification), percent", s), 100.0 * (wow + flutter) / all, 98.0, 100.0);
        shake[s] = std::max (high (c), -low (c));
        between (text ("Tape Speed %.0f: flutter against wow in pitch, dB", s), 10.0 * std::log10 (power (c, 0.002, 4.8, 12.5) / power (c, 0.002, 0.4, 2.1)), -10.0, 0.0);
    }
    within ("Wow Flutter 100 at 7.5 ips: largest change of pitch, cents", shake[1], 0.96 * 42.0, 20.0);
    between ("a slower tape is less steady: 3.75 against 7.5 ips", shake[0] / shake[1], 1.3, 2.0);
    between ("a slower tape is less steady: 7.5 against 15 ips", shake[1] / shake[2], 1.3, 2.0);
    { u.set ("wow", 0).settle(); const std::vector<double> d = movement (u.run (sine (96000, kRate, 2000.0, 0.1)).l, 2000.0, 8, 480, 9600); between ("Wow Flutter 0: movement of the delay, microseconds", 1000.0 * (high (d) - low (d)), 0.0, 0.05); }
}

void chewed()
{
    std::printf ("--- chewed tape\n");
    Unit u ("chewed-tape");
    u.set ("feedback", 0).set ("distortion", 0).set ("dropouts", 0).set ("lowcut", 20).set ("highcut", 20000).set ("level", 0);
    for (double speed : { 0.2, 0.5, 2.0 })
    {
        u.set ("speed", speed).set ("flutter", 100).settle();
        const double hz = 1000.0, seconds = 14.0 / speed;
        const std::vector<double> d = movement (u.run (sine ((int) (seconds * kRate), kRate, hz, 0.05)).l, hz, 2, 96, 0), c = pitch (d, 0.002, 2);
        std::vector<double> size; for (double v : c) size.push_back (std::abs (v));
        const size_t turn = (size_t) (500.0 / speed);
        double most = 0.0, least = 1.0e9;
        for (size_t t = 1; t < 13; ++t) { const double top = *std::max_element (size.begin() + (std::ptrdiff_t) (t * turn), size.begin() + (std::ptrdiff_t) ((t + 1) * turn)); most = std::max (most, top); least = std::min (least, top); }
        between (text ("Flutter 100, Speed %.1f: largest change of pitch in twelve turns, cents (specification: 80 to 120)", speed), most, 80.0, 120.0);
        between (text ("Flutter 100, Speed %.1f: and in the mildest of them, cents", speed), least, 78.0, 110.0);
        // The damage comes round: the size of the movement repeats after one turn.
        double mean = 0.0; for (double v : size) mean += v / (double) size.size();
        double best = -1.0e9; size_t at = 0;
        for (size_t lag = turn * 6 / 10; lag < turn * 15 / 10; ++lag) { double sum = 0.0; for (size_t i = 0; i < turn * 11; ++i) sum += (size[i] - mean) * (size[i + lag] - mean); if (sum > best) { best = sum; at = lag; } }
        within (text ("Speed %.1f: period of the damage, s (specification: 10 %%)", speed), 0.002 * (double) at, 1.0 / speed, 10.0);
        // No two turns are the same.
        double same = 0.0, own = 0.0;
        for (size_t i = turn; i < 12 * turn; ++i) { same += std::pow (c[i] - c[i - turn], 2.0); own += 2.0 * c[i] * c[i]; }
        between (text ("Speed %.1f: one turn against the next, difference of their pitch curves (0: equal, 1: unrelated)", speed), same / own, 0.3, 1.5);
    }
    u.set ("speed", 0.5).set ("flutter", 50).settle();
    { const std::vector<double> c = pitch (movement (u.run (sine ((int) (20.0 * kRate), kRate, 1000.0, 0.05)).l, 1000.0, 2, 96, 4800), 0.002, 2); between ("Flutter 50: largest change of pitch, cents", std::max (high (c), -low (c)), 42.0, 55.0); }

    // Holes.
    u.set ("flutter", 0);
    const auto levels = [&u] (double hz) { u.settle(); std::vector<double> g; for (const auto& v : follow (u.run (sine ((int) (20.0 * kRate), kRate, hz, 0.05)).l, kRate, hz, 5, 240, 4800).v) g.push_back (db (std::abs (v) / 0.05)); return g; };
    { const std::vector<double> g = levels (1000.0); between ("Dropouts 0: movement of the level, dB", high (g) - low (g), 0.0, 0.05); }
    u.set ("dropouts", 100);
    const std::vector<double> mid = levels (1000.0), top = levels (5000.0);
    between ("Dropouts 100: deepest hole at 1 kHz, dB", low (mid) - high (mid), -40.0, -12.0);
    between ("Dropouts 100: deeper still in the treble, 5 against 1 kHz, dB", low (top) - high (top) - (low (mid) - high (mid)), -30.0, -4.0);
    int holes = 0; double inside = 0.0; bool was = false; std::vector<double> starts;
    for (size_t i = 0; i < mid.size(); ++i) { const bool is = mid[i] < high (mid) - 6.0; if (is && ! was) { ++holes; starts.push_back (0.005 * (double) i); } inside += is ? 0.005 : 0.0; was = is; }
    between ("Dropouts 100: holes in 20 s at 0.5 turns per second", holes, 15.0, 45.0);
    between ("  and how long one of them lasts on average, ms", 1000.0 * inside / holes, 30.0, 140.0);
    double shortest = 1.0e9, longest = 0.0; for (size_t i = 1; i < starts.size(); ++i) { shortest = std::min (shortest, starts[i] - starts[i - 1]); longest = std::max (longest, starts[i] - starts[i - 1]); }
    between ("  at random: longest gap between two against the shortest", longest / shortest, 4.0, 1000.0);

    // The echo of the head, each time through a low-pass at 3.5 kHz.
    u.set ("dropouts", 0).set ("feedback", 60).settle();
    Signal click (24000, 0.0f); click[0] = 0.1f;
    const Signal s = u.run (click).l, alone = u.set ("feedback", 0).settle().run (click).l;
    double sum[4] {}, reference = 0.0; const int echo = (int) std::lround (0.035 * kRate);
    // Within 6 ms of the place where it belongs.
    for (int i = 0; i < 300; ++i) reference += alone[(size_t) i];
    for (int k = 0; k < 4; ++k) for (int i = 0; i < 300; ++i) sum[k] += s[(size_t) (k * echo + i)];
    const double trim = std::pow (1.0 - 0.36, 0.4);
    for (int k = 0; k < 3; ++k) near (text ("Feedback 60: echo %.0f, area against the click without feedback", k), sum[k] / reference, trim * std::pow (0.6, k), 0.06);
    // Distortion leaves soft sounds alone and rounds loud ones.
    u.set ("feedback", 0); double third[2] {};
    for (int k = 0; k < 2; ++k) { u.set ("distortion", k == 0 ? 0 : 100).settle(); const Signal t = u.run (sine (72000, kRate, 440.0, 0.25)).l; third[k] = db (std::abs (tone (t, 24000, 48000, kRate, 1320.0)) / std::abs (tone (t, 24000, 48000, kRate, 440.0))); }
    between ("Distortion 0: third harmonic at -12 dBFS, dB", third[0], -80.0, -40.0);
    between ("Distortion 100: third harmonic at -12 dBFS, dB", third[1], -20.0, -9.0);
}
} // namespace

int main()
{
    colour();
    chewed();
    return finish();
}
