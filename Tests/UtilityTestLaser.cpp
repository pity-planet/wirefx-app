// utility.laser
//
// The shift is never constant, so the output is turned back by a sweep that is
// integrated here on paper: with x = 1 - t / T the shift D x^2 has turned the phase by
// D T (1 - x^3) / 3 cycles. What is left stands still and can be measured.
#include "UtilityTestTools.h"
#include "bench/Signals.h"

using namespace utilitytest;

namespace
{
constexpr double fs = 48000.0;
constexpr int second = 48000;

// Cycles that the falling sweep has turned after n samples, for a press at n = 0
// with Rise 0. The block adds the shift of a sample before it uses the angle.
double turned (double n, double depthHz, double rate, double rateFs = fs)
{
    const double period = rateFs / rate; // samples
    double cycles = 0.0;
    while (n >= period) { cycles += depthHz * period / 3.0; n -= period; }
    const double x = 1.0 - n / period;
    return (cycles + depthHz * period * (1.0 - x * x * x) / 3.0) / rateFs;
}

// The output turned back: a partial that was shifted by the sweep comes to rest at its
// own frequency. side +1 finds the upper sideband, -1 the lower one.
std::vector<Complex> turnBack (const Signal& s, double depthHz, double rate, int side)
{
    std::vector<Complex> z (s.size());
    for (size_t i = 0; i < s.size(); ++i) z[i] = (double) s[i] * std::polar (1.0, -side * 2.0 * kPi * turned ((double) i, depthHz, rate));
    return z;
}
double strength (const std::vector<Complex>& z, int from, int n, double hz)
{
    Complex sum = 0.0; double weight = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / n);
        sum += w * z[(size_t) (from + i)] * std::polar (1.0, -2.0 * kPi * hz * (from + i) / fs);
        weight += w;
    }
    return 2.0 * std::abs (sum) / weight;
}

// Frequency of the output around sample `at`, from the turn of its analytic signal.
// The input is a single sine, so the output is one, too.
double frequencyAt (const Signal& s, int at, int half, double guess)
{
    // A short transform finds it roughly, the phase step between two halves exactly.
    double best = 0.0, hz = guess;
    for (double f = 200.0; f < 6000.0; f += 10.0) { const double v = std::abs (tone (s, at - half, 2 * half, fs, f)); if (v > best) { best = v; hz = f; } }
    return pitch (s, at - half, 2 * half, fs, hz);
}

void sweep()
{
    std::printf ("\nutility.laser: the sweep\n");
    Unit u ("utility.laser");
    u.set ("depth", 100).set ("rate", 0.5).set ("rise", 0).settle();
    u.set ("trigger", 1);
    auto out = u.run (sine (2 * second, fs, 500.0, 0.1));
    near ("500 Hz, Rate 0.5, one second after the press, Hz", frequencyAt (out.l, second, 240, 1500), 1500.0, 0.02 * 1500.0);
    near ("  after a quarter of the cycle, Hz", frequencyAt (out.l, second / 2, 240, 2750), 500.0 + 2250.0, 0.02 * 2750.0);
    near ("  after three quarters, Hz", frequencyAt (out.l, 3 * second / 2, 240, 750), 750.0, 0.02 * 750.0);

    // Rate: the moments when the shift jumps up again.
    u.set ("trigger", 0).set ("rate", 4).set ("level", 0).settle();
    u.set ("trigger", 1);
    out = u.run (sine (3 * second, fs, 500.0, 0.1));
    {
        // The output is one sine between 500 and 4500 Hz. The distance between its rising
        // zero crossings shows when it leaps from the bottom to the top.
        std::vector<int> jumps;
        double last = 0.0; bool low = false;
        for (size_t i = 481; i < out.l.size(); ++i)
        {
            if (! (out.l[i - 1] < 0.0f && out.l[i] >= 0.0f)) continue;
            const double at = (double) i - out.l[i] / ((double) out.l[i] - out.l[i - 1]), hz = fs / (at - last);
            const bool first = last == 0.0;
            last = at;
            if (first) continue;
            if (hz < 800.0) low = true;
            else if (low && hz > 2500.0) { low = false; jumps.push_back ((int) i); }
        }
        double period = 0.0;
        if (jumps.size() > 2) period = (double) (jumps.back() - jumps[1]) / (double) (jumps.size() - 2) / 48.0;
        near ("Rate 4: sweep period, ms", period, 250.0, 2.5);
        near ("  leaps in 3 s", (double) jumps.size(), 11, 0);
    }

    {
        // The leap is rounded: on its way up during 1 ms the shift is D (0.5 - 0.5 cos)^2, whose
        // mean is 3/8 of D. Against a sweep that leaps at once, 5/8 x 4000 Hz x 1 ms = 2.5 cycles
        // are missing in the next cycle, which shows as half a turn.
        const auto z = turnBack (out.l, 4000.0, 4.0, 1);
        const auto angle = [&z] (int from) { Complex sum = 0.0; for (int i = 0; i < 4800; ++i) sum += z[(size_t) (from + i)] * std::polar (0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / 4800.0), -2.0 * kPi * 500.0 * (from + i) / fs); return std::arg (sum); };
        const double turns = (angle (2400) - angle (14400)) / (2.0 * kPi);
        near ("  cycles lost in the rounded leap, modulo 1", turns - std::floor (turns), 0.5, 0.05);
    }

    // Rise: shift at the start of a cycle.
    u.set ("trigger", 0).set ("rate", 20).set ("rise", 1000).settle();
    u.set ("trigger", 1);
    out = u.run (sine (2 * second, fs, 500.0, 0.1));
    for (auto [at, shift] : { std::pair { 24000, 2000.0 }, { 48000, 4000.0 } })
    {
        // The sweep falls by 8 % of itself in a millisecond: measured over 1.5 ms in its
        // middle, 1 ms of rounding later, and carried back to the start of the cycle.
        const int from = at + 72, n = 144;
        double best = 0.0, hz = 0.0;
        for (double f = 500.0 + 0.5 * shift; f < 500.0 + 1.2 * shift; f += 5.0) { const double v = std::abs (tone (out.l, from, n, fs, f)); if (v > best) { best = v; hz = f; } }
        const double x = 1.0 - (from + n / 2 - at) / 2400.0;
        near ("Rise 1000: shift at the start of the cycle at " + std::to_string (at / 48) + " ms, Hz", (hz - 500.0) / (x * x), shift, 0.03 * shift);
    }
}

void sidebands()
{
    std::printf ("\nutility.laser: the shifter\n");
    for (double hz : { 100.0, 1000.0, 5000.0, 10000.0 })
    {
        Unit u ("utility.laser");
        u.set ("depth", 100).set ("rate", 0.5).set ("rise", 0).settle();
        u.set ("trigger", 1);
        const auto out = u.run (sine (2 * second, fs, hz, 0.1));
        const auto up = turnBack (out.l, 4000.0, 0.5, 1), down = turnBack (out.l, 4000.0, 0.5, -1);
        const double a = strength (up, 9600, 24000, hz), b = strength (down, 9600, 24000, hz);
        between (std::to_string ((int) hz) + " Hz: lower sideband against the upper one, dB", db (b / a), -400, -60);
    }
    {
        // 10 kHz for the first 50 ms after the press, where the shift is close to its largest.
        Unit u ("utility.laser");
        u.set ("depth", 100).set ("rate", 0.5).set ("rise", 0).settle();
        u.set ("trigger", 1);
        const auto out = u.run (sine (second, fs, 10000.0, 0.1));
        const auto up = turnBack (out.l, 4000.0, 0.5, 1);
        // Turned back, the wanted partial stands at 10 kHz, spread a little by the bell that
        // passes by. Its mirror image, which every real signal has, moves between -16 and
        // -19 kHz. All the rest together is what should not be there.
        const int from = 960, n = 8192;
        std::vector<Complex> z ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double p = 2.0 * kPi * (i + 0.5) / n;
            z[(size_t) i] = up[(size_t) (from + i)] * (0.35875 - 0.48829 * std::cos (p) + 0.14128 * std::cos (2 * p) - 0.01168 * std::cos (3 * p));
        }
        mr::bench::Fft::of (n).forward (z);
        double wanted = 0.0, mirror = 0.0, rest = 0.0;
        for (int k = 0; k < n; ++k)
        {
            const double hz = (k < n / 2 ? k : k - n) * fs / n, e = std::norm (z[(size_t) k]);
            (std::abs (hz - 10000.0) < 100.0 ? wanted : (hz > -19000.0 && hz < -16000.0 ? mirror : rest)) += e;
        }
        near ("10 kHz at full shift: mirror image against the wanted part, dB", 10.0 * std::log10 (mirror / wanted), 0.0, 0.1);
        between ("  everything else together, dB", 10.0 * std::log10 (rest / wanted), -400, -60);
    }
}

void behaviour()
{
    std::printf ("\nutility.laser: behaviour\n");
    const Signal a = noise (second, 0.5, 41), b = noise (second, 0.5, 42);
    Unit u ("utility.laser");
    auto out = u.run (a, b);
    between ("idle: output minus input, dBFS", std::max (apart (out.l, a), apart (out.r, b)), -400, -120);
    between ("  tail reported, s", u.fx().tailSeconds(), 0, 0);
    for (double fall : { 0.0, 3000.0 }) for (double depth : { 0.0, 70.0, 100.0 })
    {
        // What still sounds when the input stops is the splitter, whatever Fall Time says.
        Unit x ("utility.laser");
        x.set ("trigger", 1).set ("rise", 0).set ("fall", fall).set ("depth", depth);
        tail ("  held, Depth " + std::to_string ((int) depth) + ", Fall Time " + std::to_string ((int) fall), x, 2.0, 4.0);
    }
    {
        const int down = 9600, up = 33600; // released after 500 ms, Fall 500
        Take t (u, noise (2 * second, 0.5, 43), noise (2 * second, 0.5, 44));
        const Signal l = t.l, r = t.r;
        t.play (down); u.set ("trigger", 1);
        t.play (up - down);
        near ("readout after 500 ms, %", u.fx().readout (0), 100, 0.01);
        u.set ("trigger", 0);
        t.rest();
        between ("  held: output minus input, dBFS", apart (t.l, l, down + 9600, 9600), -20, 20);
        between ("  just before the fall ends it still works, dBFS", apart (t.l, l, up + 24000 - 960, 480), -60, 20);
        between ("  Fall Time + 10 ms after the release: output minus input, dBFS", std::max (apart (t.l, l, up + 24000 + 482), apart (t.r, r, up + 24000 + 482)), -400, -120);
    }
    {
        // Level follows the pedal, and the whole stays near the input's level.
        for (auto [dial, want] : { std::pair { 0.0, 0.0 }, { -12.0, -12.0 } })
        {
            u.set ("level", dial).set ("rise", 0).set ("trigger", 0).settle();
            u.set ("trigger", 1);
            const Signal in = noise (second, 0.3, 45);
            const auto x = u.run (in);
            near ("Level " + std::to_string ((int) dial) + ": against the input, dB", db (rms (x.l, 4800, 43200) / rms (in, 4800, 43200)), want, 3.0);
        }
        u.set ("level", 0).set ("rise", 300);
    }
    {
        u.set ("trigger", 0).set ("depth", 0).set ("rise", 0).settle();
        u.set ("trigger", 1);
        const auto x = u.run (sine (second, fs, 3000.0, 0.1));
        near ("Depth 0: 3 kHz stays where it is, Hz", pitch (x.l, second / 2, second / 2, fs, 3000), 3000, 0.01);
        near ("  the bell stands at 400 Hz, lift there in dB", level (([&] { u.settle(); return u.run (sine (second, fs, 400.0, 0.02)).l; }()), second / 2, second / 2, fs, 400) - db (0.02), 12.0, 0.1);
        for (double hz : { 6000.0, 12000.0, 18000.0 })
        {
            // Treble is taken away before the shift: second order, 12 kHz, Butterworth.
            const double ratio = std::tan (kPi * hz / fs) / std::tan (kPi * 12000.0 / fs), want = -10.0 * std::log10 (1.0 + std::pow (ratio, 4.0));
            u.settle();
            near ("  " + std::to_string ((int) hz) + " Hz, dB", level (u.run (sine (second, fs, hz, 0.1)).l, second / 2, second / 2, fs, hz) - db (0.1), want, 0.1);
        }
        u.set ("depth", 70).set ("rise", 300);
    }
    {
        // A tone under quick feet: no jump at the press, the wrap or the release.
        u.set ("trigger", 0).set ("rate", 6).settle();
        Take t (u, sine (2 * second, fs, 220.0, 0.2));
        t.play (2400);
        for (int i = 0; i < 8; ++i) { u.set ("trigger", i % 2 == 0 ? 1 : 0); t.play (i * 1000 + 700); }
        t.rest();
        const double w = 2.0 * kPi * (220.0 + 0.7 * 4000.0) / fs; // the highest pitch there is
        between ("eight presses and releases: corner beyond that of the highest pitch", corner (t.l) - w * w, -1, 0.05);
    }
    {
        u.set ("trigger", 1).settle();
        Signal l = noise (second / 2, 0.5, 46), r = l;
        u.run (l.data(), r.data(), second / 2);
        u.fx().reset();
        const auto x = u.quiet (second / 2);
        between ("reset() while held, then silence: loudest sample", peak (x.l), 0, 0);
    }
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        // The band of the splitter has to stay in place at other rates.
        Unit x ("utility.laser", rate);
        x.set ("depth", 100).set ("rate", 0.5).set ("rise", 0).settle();
        x.set ("trigger", 1);
        const int n = (int) rate;
        double worst = -400.0;
        for (double hz : { 100.0, 1000.0 })
        {
            x.settle();
            const auto y = x.run (sine (n, rate, hz, 0.1));
            Complex sum[2] {};
            for (int i = n / 5; i < n / 5 + n / 2; ++i)
                for (int k = 0; k < 2; ++k)
                    sum[k] += (0.5 - 0.5 * std::cos (4.0 * kPi * (i - n / 5) / n)) * (double) y.l[(size_t) i] * std::polar (1.0, (k ? 1.0 : -1.0) * 2.0 * kPi * turned (i, 4000.0, 0.5, rate) - 2.0 * kPi * hz * i / rate);
            worst = std::max (worst, db (std::abs (sum[1]) / std::abs (sum[0])));
        }
        between ("lower sideband at " + std::to_string ((int) (rate / 1000)) + " kHz, dB", worst, -400, -60);
    }
}
} // namespace

int main()
{
    sweep();
    sidebands();
    behaviour();
    std::printf ("\nprocessor time at 48 kHz\n");
    const Signal a = noise (second, 0.3, 47), b = noise (second, 0.3, 48);
    Unit u ("utility.laser");
    between ("idle, % of a core", cpuPercent (u, a, b), 0, 2);
    u.set ("trigger", 1);
    between ("held, % of a core", cpuPercent (u, a, b), 0, 2);
    return finish();
}
