// Touch flanger: how long the delay is, what moves it and how fast, and the comb it
// makes, against the published limits and the formula of a comb with a loop.
#include "ModulationTestTools.h"

#include <array>

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;

// Milliseconds of delay along a tone that goes through the wet path only. The tone is
// low enough for `about` to name the right period of it.
std::vector<double> track (const Signal& s, double hz, int cycles, int hop, int from, double about)
{
    std::vector<double> d = delays (follow (s, kRate, hz, cycles, hop, from), hz, std::arg (resampled (hz, { 2 })), 0.001 * about);
    for (double& v : d) v *= 1000.0;
    return d;
}
double steady (Unit& u, double about, double hz = 150.0, double level = 0.01)
{
    u.settle();
    return track (u.run (sine ((int) (2.0 * kRate), kRate, hz, level)).l, hz, 8, 480, (int) (1.5 * kRate), about).back();
}

void limits()
{
    std::printf ("--- delay and oscillator\n");
    Unit u ("dynamic-flanger");
    u.set ("mix", 100).set ("recycle", 0).set ("source", 1);
    u.set ("manual", 0);   within ("Manual 0: delay, ms (published)", steady (u, 0.26), 0.26, 3.0);
    u.set ("manual", 100); within ("Manual 100: delay, ms (published)", steady (u, 6.4), 6.4, 3.0);
    u.set ("manual", 50);  within ("Manual 50: delay, ms, the geometric mean of both", steady (u, 1.3), std::sqrt (0.26 * 6.4), 1.0);
    u.set ("manual", 100).set ("maxdelay", 12); within ("Max Delay 12, Manual 100: delay, ms", steady (u, 12.0), 12.0, 1.0);
    u.set ("manual", 0);   within ("Max Delay 12, Manual 0: delay, ms", steady (u, 0.26), 0.26, 3.0);
    u.set ("maxdelay", 6.4).set ("tracking", 1); within ("Tracking Inverted, Manual 0: delay, ms (published: the reversal works by hand too)", steady (u, 6.4), 6.4, 3.0);
    u.set ("tracking", 0).set ("source", 0).set ("depth", 100);
    for (double hz : { 0.25, 4.0 })
    {
        u.set ("rate", hz).settle();
        const std::vector<double> d = track (u.run (sine ((int) (6.0 / hz * kRate), kRate, 1000.0, 0.05)).l, 1000.0, 2, 48, 240, std::sqrt (0.26 * 6.4));
        const Swing s = swing (d, 0.001);
        within (text ("Rate %.2f: shortest delay, ms (published)", hz), s.low, 0.26, 3.0);
        within (text ("Rate %.2f: longest delay, ms (published)", hz), s.high, 6.4, 3.0);
        std::vector<double> octaves; for (double v : d) octaves.push_back (std::log2 (v));
        within (text ("Rate %.2f: speed of the oscillator, Hz (published limit)", hz), swing (octaves, 0.001).hz, hz, 1.0);
    }
    u.set ("note", 10).tempo (120.0, true).settle();
    { std::vector<double> o; for (double v : track (u.run (sine ((int) (4.0 * kRate), kRate, 1000.0, 0.05)).l, 1000.0, 2, 48, 240, 1.29)) o.push_back (std::log2 (v)); within ("quarter notes at 120 bpm: speed of the oscillator, Hz", swing (o, 0.001).hz, 2.0, 1.0); }
    u.set ("note", 0).tempo (120.0, false).set ("rate", 1).set ("depth", 50).settle();
    { const Swing s = swing (track (u.run (sine ((int) (4.0 * kRate), kRate, 1500.0, 0.05)).l, 1500.0, 2, 48, 2400, 1.29), 0.001); within ("Depth 50: longest against shortest delay, half the octaves", s.high / s.low, std::sqrt (6.4 / 0.26), 3.0); }
}

void envelope()
{
    std::printf ("--- detector\n");
    Unit u ("dynamic-flanger");
    u.set ("mix", 100).set ("recycle", 0).set ("manual", 50).set ("dynamics", 100).set ("lag", 1).set ("decay", 20);
    // Level: 40 dB from nothing to everything. The detector reads the peaks.
    const double rest = std::sqrt (0.26 * 6.4), span = std::log (6.4 / 0.26);
    for (int tracking = 0; tracking < 2; ++tracking)
    {
        u.set ("tracking", tracking);
        double before = rest;
        for (double level : { -60.0, -40.0, -25.0, -12.0 })
        {
            const double heard = std::clamp ((level + 50.0) / 40.0, 0.0, 1.0), place = tracking == 0 ? 0.5 * (1.0 - heard) : 0.5 + 0.5 * heard, want = 0.26 * std::exp (span * place);
            const double got = steady (u, want, 400.0, fromDb (level));
            within (text (tracking == 0 ? "Normal at %.0f dBFS: delay, ms" : "Inverted at %.0f dBFS: delay, ms", level), got, want, 6.0);
            if (level > -60.0) yes (tracking == 0 ? "  louder is shorter (published)" : "  louder is longer: the direction is reversed (published)", tracking == 0 ? got < before : got > before);
            before = got;
        }
    }
    u.set ("tracking", 0).set ("dynamics", 0);
    within ("Dynamics 0: the delay stays at Manual, ms", steady (u, rest, 400.0, 0.3), rest, 1.0);
    // Spectrum: the same loudness, another brightness.
    u.set ("dynamics", 100).set ("detector", 1);
    const double dark = steady (u, 1.2, 200.0, 0.1), quiet = steady (u, 1.2, 200.0, 0.01), bright = steady (u, 0.3, 3000.0, 0.1);
    within ("Spectrum, 200 Hz: same delay 20 dB softer, ms", quiet, dark, 1.0);
    between ("Spectrum: delay for 3 kHz against 200 Hz", bright / dark, 0.15, 0.5);
    // The balance of a tone between two first-order filters at 1 kHz: frequency over 1 kHz, 24 dB off, 30 dB wide.
    within ("Spectrum, 200 Hz: delay from the balance of the filters, ms", dark, 0.26 * std::exp (span * 0.5 * (1.0 - (db (0.2) + 24.0) / 30.0)), 3.0);

    // Time to 63 % of the way, in octaves of delay, when the level jumps between -45 and -12 dBFS.
    u.set ("detector", 0);
    for (auto [lag, decay] : { std::pair (100.0, 400.0), std::pair (400.0, 1500.0) })
    {
        u.set ("lag", lag).set ("decay", decay).settle();
        const int part = (int) (kRate * 5.0 * std::max (lag, decay) / 1000.0), n = 3 * part;
        Signal s = sine (n, kRate, 1000.0, 1.0);
        for (int i = 0; i < n; ++i) s[(size_t) i] *= (float) fromDb (i >= part && i < 2 * part ? -12.0 : -45.0);
        std::vector<double> d = track (u.run (s).l, 1000.0, 1, 48, 0, rest);
        for (double& v : d) v = std::log2 (v);
        const auto reach = [&d] (size_t from, size_t to) { const double a = d[from - 2], b = d[to - 5], mark = a + 0.632 * (b - a); size_t i = from; while (i < to && (d[i] - mark) * (b - a) < 0.0) ++i; return (double) (i - from); };
        const size_t step = (size_t) (part / 48);
        within (text ("Lag %.0f: ms to 63 %% after the sound gets louder", lag), reach (step, 2 * step), lag, 8.0);
        // The peak detector in front takes 25 ms per 8.7 dB on the way down.
        between (text ("Decay %.0f: ms to 63 %% after it gets softer", decay), reach (2 * step, 3 * step), 0.95 * decay, 1.05 * decay + 80.0);
    }
}

void comb()
{
    std::printf ("--- comb\n");
    Unit u ("dynamic-flanger");
    u.set ("source", 1).set ("manual", 50);
    const double delay = 0.001 * std::sqrt (0.26 * 6.4);
    for (auto [mix, recycle, phasing] : { std::array { 50.0, 0.0, 0.0 }, std::array { 50.0, 0.0, 1.0 }, std::array { 50.0, 60.0, 0.0 }, std::array { 100.0, 90.0, 0.0 }, std::array { 30.0, 30.0, 1.0 } })
    {
        u.set ("mix", mix).set ("recycle", recycle).set ("phasing", phasing);
        const double dry = std::min (1.0, 2.0 - 0.02 * mix), wet = std::min (1.0, 0.02 * mix), loop = 0.0095 * recycle, even = 1.0 / std::hypot (dry, wet);
        double worst = 0.0;
        for (double hz : { 100.0, 220.0, 388.0, 700.0, 1163.0, 1551.0, 2500.0, 5000.0 })
        {
            const Complex z = std::polar (1.0, -2.0 * kPi * hz * delay), h = even * (dry + (phasing > 0.5 ? -1.0 : 1.0) * wet * std::pow (1.0 - loop * loop, 0.35) * z / (1.0 - loop * z));
            const double got = std::abs (response (u, hz, 0.005, 1.0)), want = std::abs (h);
            if (want > 0.1) worst = std::max (worst, std::abs (db (got / want))); else worst = std::max (worst, 10.0 * std::abs (got - want));
        }
        between (text ("Mix %.0f, Recycle %.0f, Phasing %.0f: largest distance from the formula, dB", mix, recycle, phasing), worst, 0.0, 0.3);
    }
    // Recycle at its end, at every delay, with the sound of a full-scale burst.
    u.set ("mix", 100).set ("recycle", 100).set ("phasing", 0);
    for (double manual : { 0.0, 50.0, 100.0 })
    {
        u.set ("manual", manual).settle();
        Signal s = noise ((int) (4.0 * kRate), 1.0); std::fill (s.begin() + 24000, s.end(), 0.0f);
        const Stereo o = u.run (s);
        between (text ("Recycle 100, Manual %.0f: level two seconds after the burst, dB (specification: stable)", manual), db (rms (o.l, 24000 + 96000, 24000) / rms (o.l, 12000, 12000)), -400.0, -40.0);
    }
    u.set ("manual", 50).settle();
    { const Stereo o = u.run (sine ((int) (6.0 * kRate), kRate, 1.0 / delay, 1.0)); near ("Recycle 100, a tone on a tooth of the comb: level after 5 s against 2 s, dB", db (rms (o.l, 240000, 24000) / rms (o.l, 96000, 24000)), 0.0, 0.1); between ("  and its peak, dBFS", db (peak (o.l)), -10.0, 20.0); }
}
} // namespace

int main()
{
    limits();
    envelope();
    comb();
    return finish();
}
