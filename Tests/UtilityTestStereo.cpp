// utility.width, utility.imager, utility.align
#include "UtilityTestTools.h"

using namespace utilitytest;

namespace
{
constexpr double fs = 48000.0;
constexpr int second = 48000;

Signal negative (Signal s) { for (auto& v : s) v = -v; return s; }
double apartBoth (const Pair& out, const Signal& l, const Signal& r) { return std::max (apart (out.l, l), apart (out.r, r)); }

void width()
{
    std::printf ("\nutility.width\n");
    const Signal a = noise (second / 2, 0.5, 11), b = noise (second / 2, 0.5, 12), one = constant (64, 1.0), none = constant (64, 0.0);
    {
        Unit u ("utility.width");
        between ("defaults: output minus input, dBFS", apartBoth (u.run (a, b), a, b), -400, -120);
        u.set ("width", 50).settle();
        const auto out = u.run (one, none);
        near ("Width 50, input left only: left, dB", db (out.l[63]), -2.5, 0.02);
        near ("  right, dB", db (out.r[63]), -12.04, 0.02);
        u.set ("width", 0).settle();
        const auto mono = u.run (a, b);
        between ("Width 0: left minus right, dBFS", apart (mono.l, mono.r), -400, -120);
        Signal sum = a;
        for (size_t i = 0; i < sum.size(); ++i) sum[i] = 0.5f * (a[i] + b[i]);
        between ("  and it is the mean of both, dBFS", apart (mono.l, sum), -400, -120);
    }
    {
        Unit u ("utility.width");
        u.set ("balance", 50).settle();
        auto out = u.run (one);
        near ("Balance +50: left, dB", db (out.l[63]), -6.02, 0.02);
        near ("  right, dB", db (out.r[63]), 0.0, 0.02);
        u.set ("balance", -50).settle();
        out = u.run (one);
        near ("Balance -50: right, dB", db (out.r[63]), -6.02, 0.02);
        u.set ("balance", 0).set ("level", 6).settle();
        near ("Level +6", db (u.run (one).l[63]), 6.0, 0.01);
        u.set ("level", 0).set ("swap", 1).settle();
        between ("Swap: output minus exchanged input, dBFS", apartBoth (u.run (a, b), b, a), -400, -120);
        u.set ("swap", 0).set ("rightPolarity", 1).settle();
        out = u.run (a);
        for (size_t i = 0; i < a.size(); ++i) out.l[i] += out.r[i];
        between ("Right Polarity: mono sum of equal sides, dBFS", db (peak (out.l)), -400, -120);
        u.set ("rightPolarity", 0).set ("leftPolarity", 1).settle();
        between ("Left Polarity: only the left is turned, dBFS", apartBoth (u.run (a, b), negative (a), b), -400, -120);
    }
    {
        // Fourth-order Linkwitz-Riley high-pass, bilinear: its gain is x^4 / (1 + x^4)
        // with x = tan (pi f / fs) / tan (pi f0 / fs).
        Unit u ("utility.width");
        u.set ("lowMono", 120);
        const double table[5][2] { { 30, -48.2 }, { 60, -24.61 }, { 120, -6.02 }, { 240, -0.53 }, { 480, -0.03 } };
        double worst = 0.0, solved = 0.0;
        for (const auto& [hz, want] : table)
        {
            u.settle();
            const Signal s = sine (2 * second, fs, hz, 0.5);
            const double got = level (u.run (s, negative (s)).l, second, second, fs, hz) - db (0.5);
            const double x = std::tan (kPi * hz / fs) / std::tan (kPi * 120.0 / fs), x4 = x * x * x * x;
            worst = std::max (worst, std::abs (got - want));
            solved = std::max (solved, std::abs (got - db (x4 / (1.0 + x4))));
        }
        between ("Low Mono 120 Hz on the sides, 5 frequencies, error in dB", worst, 0, 0.1);
        between ("  against the closed form", solved, 0, 0.02);
        double centre = 0.0, angle = 0.0;
        for (double hz : { 20.0, 60.0, 120.0, 240.0, 1000.0, 5000.0, 20000.0 })
        {
            u.settle();
            const Signal s = sine (2 * second, fs, hz, 0.5);
            const Complex m = tone (u.run (s).l, second, second, fs, hz);
            u.settle();
            const Complex d = tone (u.run (s, negative (s)).l, second, second, fs, hz);
            centre = std::max (centre, std::abs (db (std::abs (m)) - db (0.5)));
            if (hz >= 60.0) angle = std::max (angle, std::abs (std::arg (d / m)) * 180.0 / kPi);
        }
        between ("  centre stays at 0 dB, 20 Hz to 20 kHz, error in dB", centre, 0, 0.02);
        between ("  phase between sides and centre, degrees", angle, 0, 0.1);
        tail ("  Low Mono 120", u);
        u.set ("lowMono", 40); tail ("  Low Mono 40", u); u.set ("lowMono", 120);

        u.set ("lowMono", 39).settle();
        between ("Low Mono below 40 Hz is off: output minus input, dBFS", apartBoth (u.run (a, b), a, b), -400, -120);
    }
    {
        // Every switch and dial while a chord-like signal plays.
        Unit u ("utility.width");
        Take t (u, sine (second, fs, 200.0, 0.4), sine (second, fs, 300.0, 0.4));
        t.play (4096);
        for (auto [id, v] : { std::pair { "swap", 1.0 }, { "rightPolarity", 1.0 }, { "leftPolarity", 1.0 }, { "lowMono", 200.0 }, { "lowMono", 60.0 }, { "lowMono", 30.0 }, { "width", 0.0 }, { "balance", 100.0 } })
        { u.set (id, v); t.play (4096); }
        between ("switches and dials while playing: largest corner", std::max (corner (t.l, 0, t.at), corner (t.r, 0, t.at)), 0, 0.01);
    }
}

void imager()
{
    std::printf ("\nutility.imager\n");
    const Signal a = noise (second / 2, 0.5, 13), b = noise (second / 2, 0.5, 14), one = constant (64, 1.0);
    Unit u ("utility.imager");
    u.set ("width", 100).settle();
    between ("Width 100: output minus input, dBFS", apartBoth (u.run (a, b), a, b), -400, -120);
    for (auto [w, want] : { std::pair { 130.0, -2.21 }, { 150.0, -4.08 }, { 200.0, -12.04 } })
    {
        u.set ("width", w).settle();
        near ("centre at " + std::to_string ((int) w) + " %, dB", db (u.run (one).l[63]), want, 0.05);
    }
    near ("sides at 200 %, dB", db (u.run (one, negative (one)).l[63]), 0.0, 0.02);
    u.set ("width", 0).settle();
    {
        const auto out = u.run (a, b);
        between ("Width 0: left minus right, dBFS", apart (out.l, out.r), -400, -120);
    }
    {
        u.set ("width", 60).settle();
        const auto out = u.run (one, constant (64, 0.0));
        near ("Width 60, input left only: right, dB", db (out.r[63]), db (0.2), 0.02);
    }

    // Offset: right = left, 12 ms later. Summed to mono, notches at (2 k + 1) / 24 ms.
    u.set ("mode", 1).set ("method", 0).set ("width", 200).set ("time", 12).settle();
    {
        const auto out = u.run (a, b);
        Signal mono = a, late (a.size(), 0.0f);
        for (size_t i = 0; i < a.size(); ++i) mono[i] = 0.5f * (a[i] + b[i]);
        for (size_t i = 576; i < a.size(); ++i) late[i] = mono[i - 576];
        between ("Offset: left is the mono sum, dBFS", apart (out.l, mono), -400, -120);
        between ("  right is the same 576 samples later, dBFS", apart (out.r, late, 576), -400, -120);
        u.set ("time", 12).settle();
        const auto comb = [&] (double hz)
        {
            u.settle();
            const auto x = u.run (sine (second, fs, hz, 0.5));
            Signal sum = x.l;
            for (size_t i = 0; i < sum.size(); ++i) sum[i] = 0.5f * (x.l[i] + x.r[i]);
            return level (sum, second / 4, second / 2, fs, hz) - db (0.5);
        };
        for (double want : { 1.0 / 0.024, 3.0 / 0.024, 5.0 / 0.024 })
        {
            double least = 1.0e9, at = 0.0;
            for (double hz = want - 3.0; hz <= want + 3.0; hz += 0.05) { const double v = comb (hz); if (v < least) { least = v; at = hz; } }
            near ("  notch of the mono sum, Hz", at, want, 0.5);
            between ("    depth, dB", least, -400, -30);
        }
        near ("  between the notches, dB", comb (1.0 / 0.012), 0.0, 0.05);
        u.set ("width", 150).settle();
        const auto half = u.run (a, b);
        Signal sooner (a.size(), 0.0f);
        for (size_t i = 288; i < a.size(); ++i) sooner[i] = mono[i - 288];
        between ("  Width 150: half of Time, 288 samples later, dBFS", apart (half.r, sooner, 288), -400, -120);
        u.set ("width", 200);
    }

    // Mono-safe: two combs that add up to the plain signal.
    u.set ("method", 1).settle();
    {
        double low = 1.0e9, high = -1.0e9, top = -1.0e9, bottom = 1.0e9;
        for (int i = 0; i < 60; ++i)
        {
            const double hz = 40.0 * std::pow (15000.0 / 40.0, i / 59.0);
            u.settle();
            const auto x = u.run (sine (second / 2, fs, hz, 0.5));
            Signal sum = x.l;
            for (size_t k = 0; k < sum.size(); ++k) sum[k] = 0.5f * (x.l[k] + x.r[k]);
            const double v = level (sum, second / 8, second / 4, fs, hz) - db (0.5);
            low = std::min (low, v); high = std::max (high, v);
        }
        near ("Mono-safe: mono sum, lowest of 60 frequencies, dB", low, -1.73, 0.05);
        near ("  highest, dB", high, -1.73, 0.05);
        for (double hz = 990.0; hz < 1080.0; hz += 1.0)
        {
            u.settle();
            const double v = level (u.run (sine (second / 2, fs, hz, 0.5)).l, second / 8, second / 4, fs, hz) - db (0.5);
            top = std::max (top, v); bottom = std::min (bottom, v);
        }
        near ("  peak to dip on the left side, dB", top - bottom, 15.07, 0.2);
        u.settle();
        const auto out = u.run (a);
        between ("  loudness of each side against the input, dB", db (rms (out.r, 6000, 18000) / rms (a, 6000, 18000)), -0.5, 0.5);
        u.set ("width", 100).settle();
        between ("Mono In up to 100 %: output minus input for equal sides, dBFS", apartBoth (u.run (a), a, a), -400, -120);
    }

    u.set ("mode", 1).set ("width", 200).set ("time", 30);
    tail ("Mono-safe, Time 30", u);
    u.set ("method", 0); tail ("Offset, Time 30", u);

    // Moving the dials while a tone plays.
    for (int method = 0; method < 2; ++method)
    {
        u.set ("mode", 1).set ("method", method).set ("width", 200).set ("time", 12).settle();
        Take t (u, sine (second, fs, 220.0, 0.5));
        t.play (4096);
        for (double ms : { 20.0, 3.0, 25.0 }) { u.set ("time", ms); t.play (1024); }
        for (double w : { 120.0, 90.0, 200.0 }) { u.set ("width", w); t.play (4096); }
        // The delayed copy of the tone's beginning has a corner of its own: start after it.
        // Offset glides by up to 960 samples with 50 ms: its tone is bent by 0.4 of its slope at once.
        const double bend = method ? 0.0 : 960.0 / 2400.0 * 2.0 * kPi * 220.0 / fs;
        between (std::string (method ? "Mono-safe" : "Offset") + ", Time and Width moved: largest corner", std::max (corner (t.l, 2048, t.at - 2048), corner (t.r, 2048, t.at - 2048)), 0, bend + 0.005);
    }
    u.set ("mode", 0).set ("width", 100).set ("pan", 50).set ("level", -6).settle();
    {
        const auto out = u.run (one);
        near ("Pan +50, Level -6: left, dB", db (out.l[63]), -12.02, 0.02);
        near ("  right, dB", db (out.r[63]), -6.0, 0.02);
    }
}

void align()
{
    std::printf ("\nutility.align\n");
    const Signal a = noise (second / 2, 0.5, 15), b = noise (second / 2, 0.5, 16);
    Unit u ("utility.align");
    between ("defaults: output minus input, dBFS", apartBoth (u.run (a, b), a, b), -400, -120);
    for (auto [rate, ms, want] : { std::tuple { 48000.0, 10.0, 480 }, { 48000.0, 0.02, 1 }, { 48000.0, 30.0, 1440 }, { 44100.0, 10.0, 441 }, { 96000.0, 7.5, 720 } })
    {
        Unit x ("utility.align", rate);
        x.set ("delay", ms).settle();
        Signal click (4096, 0.0f); click[0] = 1.0f;
        const auto out = x.run (click);
        int at = 0; double rest = 0.0;
        for (size_t i = 0; i < out.l.size(); ++i) { if (std::abs (out.l[i]) > std::abs (out.l[(size_t) at])) at = (int) i; }
        for (size_t i = 0; i < out.l.size(); ++i) if ((int) i != at) rest = std::max (rest, (double) std::abs (out.l[i]));
        char name[96]; std::snprintf (name, sizeof name, "%g ms at %g kHz: sample of the peak", ms, rate / 1000.0);
        near (name, at, want, 0);
        near ("  its level, dB", db (out.l[(size_t) at]), 0.0, 0.001);
        between ("  everything else, dBFS", db (rest), -400, -120);
        near ("  latencySamples()", x.fx().latencySamples(), 0, 0);
    }
    const double table[3][4] { { 45, -9.5, -45, -128.5 }, { 90, -22.6, -90, -157.4 }, { 135, -51.5, -135, -170.5 } };
    u.settle();
    for (const auto& row : table) for (int i = 0; i < 3; ++i)
    {
        const double hz[3] { 100, 500, 2500 };
        u.set ("phase", row[0]).settle();
        const Signal s = sine (second, fs, hz[i], 0.5);
        const double turn = std::arg (tone (u.run (s).l, second / 2, second / 2, fs, hz[i]) / tone (s, second / 2, second / 2, fs, hz[i])) * 180.0 / kPi;
        char name[96]; std::snprintf (name, sizeof name, "Phase %g at %g Hz, degrees", row[0], hz[i]);
        near (name, turn, row[i + 1], i == 2 ? 1.5 : 0.5);
    }
    {
        double worst = 0.0;
        for (double phase : { 0.0, 1.0, 45.0, 90.0, 135.0, 179.0, 180.0 }) for (double ms : { 0.0, 3.3 }) for (double hz : { 20.0, 200.0, 2000.0, 20000.0 })
        {
            u.set ("phase", phase).set ("delay", ms).settle();
            worst = std::max (worst, std::abs (level (u.run (sine (second, fs, hz, 0.5)).l, second / 2, second / 2, fs, hz) - db (0.5)));
        }
        between ("flat from 20 Hz to 20 kHz at 14 settings, error in dB", worst, 0, 0.01);
    }
    u.set ("delay", 0).set ("phase", 180).settle();
    between ("Phase 180 is an inversion, dBFS", apartBoth (u.run (a, b), negative (a), negative (b)), -400, -120);
    u.set ("polarity", 1).settle();
    between ("  and together with Polarity the input again, dBFS", apartBoth (u.run (a, b), a, b), -400, -120);
    u.set ("phase", 0).set ("side", 1).settle();
    between ("Side Left: right untouched, left inverted, dBFS", apartBoth (u.run (a, b), negative (a), b), -400, -120);
    u.set ("side", 2).settle();
    between ("Side Right: left untouched, right inverted, dBFS", apartBoth (u.run (a, b), a, negative (b)), -400, -120);

    // Close to 180 degrees the all-pass rings, first for milliseconds, then for a quarter of a second.
    u.set ("side", 0).set ("polarity", 0);
    for (auto [phase, ms] : { std::pair { 0.0, 0.0 }, { 0.0, 20.0 }, { 90.0, 0.0 }, { 150.0, 0.0 }, { 175.0, 5.0 }, { 179.0, 0.0 }, { 179.0, 30.0 }, { 180.0, 0.0 } })
    {
        u.set ("phase", phase).set ("delay", ms);
        char name[64]; std::snprintf (name, sizeof name, "Phase %g, Delay %g", phase, ms);
        tail (name, u);
    }
    u.set ("delay", 0);

    // The pole of the all-pass meets the unit circle at both ends of Phase.
    u.set ("polarity", 0).set ("side", 0).set ("phase", 90).settle();
    {
        Signal l = noise (2 * second, 0.5, 17), r = l;
        u.run (l.data(), r.data(), second / 2);
        u.set ("phase", 0);
        u.run (l.data() + second / 2, r.data() + second / 2, second / 2);
        Signal quiet (second, 0.0f), quiet2 = quiet;
        u.run (quiet.data(), quiet2.data(), second);
        between ("back to 0 degrees, then silence: what still rings, dBFS", db (peak (quiet, 2048)), -400, -200);
    }
    {
        u.set ("phase", 0).set ("delay", 0).settle();
        Take t (u, sine (second, fs, 220.0, 0.5));
        t.play (2048);
        for (double ms : { 5.0, 30.0, 0.0, 12.0 }) { u.set ("delay", ms); t.play (300); }
        t.play (4096);
        u.set ("phase", 180); t.play (4096);
        u.set ("side", 1); t.play (4096);
        u.set ("polarity", 1); t.play (4096);
        between ("everything moved while a tone plays: largest corner", std::max (corner (t.l, 0, t.at), corner (t.r, 0, t.at)), 0, 0.01);
    }
}

void speed()
{
    std::printf ("\nprocessor time at 48 kHz\n");
    const Signal a = noise (second, 0.3, 18), b = noise (second, 0.3, 19);
    { Unit u ("utility.width"); u.set ("lowMono", 120).settle(); between ("utility.width with Low Mono, % of a core", cpuPercent (u, a, b), 0, 2); }
    { Unit u ("utility.imager"); u.set ("mode", 1).set ("width", 200).settle(); between ("utility.imager with Mono In, % of a core", cpuPercent (u, a, b), 0, 2); }
    { Unit u ("utility.align"); u.set ("delay", 10).set ("phase", 90).settle(); between ("utility.align, % of a core", cpuPercent (u, a, b), 0, 2); }
}
} // namespace

int main()
{
    width();
    imager();
    align();
    speed();
    return finish();
}
