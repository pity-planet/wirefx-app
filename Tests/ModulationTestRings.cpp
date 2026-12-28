// The products: carrier ring, tracking ring, ramp ring and frequency shift. Sidebands
// against sum and difference, Bessel functions and Fourier series worked out here.
#include "ModulationTestTools.h"
#include "bench/Signals.h"

#include "../Source/dsp/effects/modulation/Movement.h"
#include "../Source/dsp/effects/modulation/NoteFinder.h"

using namespace modulationtest;
namespace mod = mr::modulation;

namespace
{
constexpr double kRate = 48000.0;
constexpr int kSize = 1 << 17;                                  // 0.366 Hz per bin

double onBin (double hz) { return std::round (hz * kSize / kRate) * kRate / kSize; } // the nearest frequency with whole cycles
// Amplitude of every bin after half a second.
std::vector<double> lines (const Signal& s, int from = 24000)
{
    std::vector<Complex> d ((size_t) kSize); for (int i = 0; i < kSize; ++i) d[(size_t) i] = (double) s[(size_t) (from + i)];
    mr::bench::Fft::of (kSize).forward (d);
    std::vector<double> a; for (int k = 0; k <= kSize / 2; ++k) a.push_back (2.0 * std::abs (d[(size_t) k]) / kSize);
    return a;
}
size_t bin (double hz) { return (size_t) std::lround (std::abs (hz) * kSize / kRate); }
Signal through (Unit& u, double hz, double amp = 0.1) { u.settle(); return u.run (sine (24000 + kSize, kRate, hz, amp)).l; }
// Largest line below 20 kHz that is not one of `wanted`. Above it lies the transition of
// the resampler, which lets a little of what is just over half the sample rate through.
double loudestOther (std::vector<double> a, const std::vector<double>& wanted, double* where = nullptr)
{
    for (double f : wanted) if (std::abs (f) < 0.5 * kRate) a[bin (f)] = 0.0;
    const auto top = std::max_element (a.begin() + 1, a.begin() + (std::ptrdiff_t) bin (20000.0));
    if (where != nullptr) *where = (double) (top - a.begin()) * kRate / kSize;
    return *top;
}
double bessel (int n, double x) { double sum = 0.0, term = 1.0; for (int k = 1; k <= n; ++k) term *= 0.5 * x / k; for (int k = 0; k < 40; ++k) { sum += term; term *= -0.25 * x * x / ((k + 1.0) * (k + 1.0 + n)); } return sum; }

void carrier()
{
    std::printf ("--- carrier ring\n");
    Unit u ("carrier-ring");
    u.set ("mix", 100).set ("level", 0);
    const double in = onBin (1000.0), fc = onBin (220.0);
    u.set ("freq", fc);
    {
        const std::vector<double> a = lines (through (u, in));
        for (double side : { in - fc, in + fc })
        {
            // Between the bins, from the neighbours of the line: how far it is off its place.
            within (text ("sine carrier: line at %.0f Hz, share of the line in its own bin, percent", side), 100.0 * a[bin (side)] / (a[bin (side) - 1] + a[bin (side)] + a[bin (side) + 1]), 100.0, 0.1);
            near (text ("sine carrier: sideband at %.0f Hz against the input, dB (specification)", side), db (a[bin (side)] / 0.1), -6.02, 0.2);
        }
        between ("leakage of the input, dB (specification: below -60)", db (a[bin (in)] / 0.1), -400.0, -60.0);
        between ("leakage of the carrier, dB (specification: below -60)", db (a[bin (fc)] / 0.1), -400.0, -60.0);
        between ("anything else, dB", db (loudestOther (a, { in - fc, in + fc }) / 0.1), -400.0, -90.0);
    }
    // Depth 50 is a tremolo with the speed of the carrier: 0.5 + 0.5 sin.
    u.set ("depth", 50);
    { const std::vector<double> a = lines (through (u, in)); near ("Depth 50: input against the untouched one, dB", db (a[bin (in)] / 0.1), db (0.5), 0.1); near ("Depth 50: sidebands, dB", db (a[bin (in + fc)] / 0.1), db (0.25), 0.1); }
    u.set ("depth", 100).set ("mix", 50);
    { const std::vector<double> a = lines (through (u, in)); near ("Mix 50: input, dB", db (a[bin (in)] / 0.1), -3.01, 0.1); near ("Mix 50: sidebands, dB", db (a[bin (in + fc)] / 0.1), -9.03, 0.1); }

    // Square carrier: odd partials of size 4 / pi / n, and nothing folded.
    u.set ("mix", 100).set ("shape", 1);
    for (auto [tone, square] : { std::pair (1000.0, 220.0), std::pair (997.0, 1234.5), std::pair (3001.0, 4987.0), std::pair (6000.0, 5000.0) })
    {
        const double f = onBin (tone), c = onBin (square); u.set ("freq", c);
        const std::vector<double> a = lines (through (u, f));
        std::vector<double> wanted; double worst = 0.0;
        for (int n = 1; n * c < 80.0e3; n += 2) for (double side : { n * c - f, n * c + f })
        {
            wanted.push_back (side);
            // The edges are spread over four samples of 192 kHz: sinc to the fourth.
            const double x = kPi * n * c / 192.0e3, soft = std::pow (std::sin (x) / x, 4.0);
            if (side < 18.0e3) worst = std::max (worst, std::abs (db (a[bin (side)] / 0.1) - db (2.0 / kPi / n * soft)));
        }
        double where = 0.0; const double other = loudestOther (a, wanted, &where);
        between (text ("square carrier of %.1f Hz on %.0f Hz: sidebands against the Fourier series, dB", square, tone), worst, 0.0, 0.25);
        between (text ("square carrier of %.1f Hz on %.0f Hz: loudest line that does not belong, at %.0f Hz, dB (specification: below -80)", square, tone, where), db (other / 0.1), -400.0, -80.0);
    }
    // FM: a delay swept by the sine. 0.55 s/s at most, so the index is 0.55 times input over carrier.
    u.set ("shape", 0).set ("amfm", 100).set ("freq", onBin (400.0));
    {
        const double c = onBin (400.0), index = 0.55 * in / c; const std::vector<double> a = lines (through (u, in));
        for (int n = 0; n <= 3; ++n) near (text ("FM: sideband %.0f against the Bessel function, dB", n), db (a[bin (in + n * c)] / 0.1), db (bessel (n, index)), 0.3);
    }
    u.set ("depth", 50);
    { const double c = onBin (400.0), index = 0.275 * in / c; const std::vector<double> a = lines (through (u, in)); near ("FM at Depth 50: first sideband, dB", db (a[bin (in + c)] / 0.1), db (bessel (1, index)), 0.3); }

    // The LFO moves the carrier an octave either way; a square one holds each end for half a turn.
    u.set ("depth", 100).set ("amfm", 0).set ("lfo", 100).set ("lfoshape", 2).set ("lforate", 1).set ("freq", 400).settle();
    const Signal moved = u.run (sine (96000, kRate, 5000.0, 0.1)).l;
    near ("LFO square, first half: sideband at 5000 + 800 Hz, dB", db (std::abs (tone (moved, 4800, 14400, kRate, 5800.0)) / 0.1), -6.02, 0.1);
    near ("LFO square, second half: sideband at 5000 + 200 Hz, dB", db (std::abs (tone (moved, 28800, 14400, kRate, 5200.0)) / 0.1), -6.02, 0.1);
    // Sum of the sidebands' phases shows the turn of the LFO: here by where 800 and 200 Hz take over.
    for (auto [rate, note] : { std::pair (4.0, 0), std::pair (1.0, 10) })
    {
        u.set ("lforate", rate).set ("note", note).tempo (120.0, note != 0).settle();
        const Signal s = u.run (sine ((int) (6.0 * kRate), kRate, 5000.0, 0.1)).l;
        std::vector<double> g; for (const auto& v : follow (s, kRate, 5800.0, 58, 48, 0).v) g.push_back (std::abs (v));
        within (note == 0 ? "LFO Rate 4, Hz" : "LFO on quarter notes at 120 bpm, Hz", swing (g, 0.001).hz, note == 0 ? 4.0 : 2.0, 1.0);
    }
    // Extra tremolo on the wet sound.
    u.tempo (120.0, false).set ("note", 0).set ("lfo", 0).set ("am", 60).set ("amfreq", 5).settle();
    std::vector<double> g; for (const auto& v : follow (u.run (sine ((int) (3.0 * kRate), kRate, 5000.0, 0.1)).l, kRate, 5400.0, 54, 48, 4800).v) g.push_back (std::abs (v) / 0.05);
    const Swing s = swing (g, 0.001);
    within ("AM Freq 5: Hz", s.hz, 5.0, 1.0); near ("AM 60: lowest gain", s.low, 0.4, 0.02); near ("AM 60: highest gain", s.high, 1.0, 0.02);
}

// A plucked-like tone: many partials, the first not the strongest.
Signal rich (int n, double hz, double amp)
{
    Signal s ((size_t) n, 0.0f);
    for (int k = 1; k * hz < 6000.0; ++k) for (int i = 0; i < n; ++i) s[(size_t) i] += (float) (amp * std::sin (kPi * k * 0.23) / k * std::sin (2.0 * kPi * k * hz * i / kRate + 0.7 * k));
    return s;
}
double cents (double a, double b) { return 1200.0 * std::log2 (a / b); }
// Frequency of a strong line near `about`, by its turning phase. The first looks are close
// together, so that a line hundreds of hertz away is not taken for this one.
double measure (const Signal& s, int from, double about)
{
    for (int apart : { 40, 300, 2400, 2400 })
    {
        const int n = 9600; const Complex a = tone (s, from, n, kRate, about), b = tone (s, from + apart, n, kRate, about);
        about += std::arg (b / a) / (2.0 * kPi) * kRate / apart;
    }
    return about;
}

void tracking()
{
    std::printf ("--- tracking ring\n");
    double worst = 0.0;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        mod::NoteFinder f; f.prepare (fs);
        for (double hz : { 31.0, 41.2, 82.41, 110.0, 196.0, 329.6, 440.0, 740.0, 1046.5 })
        {
            f.reset();
            for (int i = 0; i < (int) fs; ++i) { double x = 0.0; for (int k = 1; k <= 12; ++k) x += 0.1 / k * std::sin (2.0 * kPi * k * hz * i / fs + 0.7 * k); f.push (x); }
            worst = std::max (worst, std::abs (cents (std::max (f.hertz(), 1.0), hz)));
        }
    }
    between ("note finder, 31 to 1047 Hz at three sample rates: largest error, cents", worst, 0.0, 2.5);
    // Plucked strings with decaying, slightly sharp partials, a pick and some noise.
    for (double hz : { 41.2, 82.41, 146.8, 329.6, 659.3 })
    {
        std::vector<double> x (72000, 0.0); mr::bench::addPluck (x, kRate, 0.1, 1.5, hz, 0.3, 0.12);
        mr::dsp::Noise n (77); mod::NoteFinder f; f.prepare (kRate);
        double found = -1.0; int wrong = 0;
        for (int i = 0; i < 72000; ++i)
        {
            f.push (x[(size_t) i] + 1.0e-4 * n.next());
            const bool right = f.hertz() > 0.0 && std::abs (cents (f.hertz(), hz)) < 25.0;
            if (right && found < 0.0) found = 1000.0 * (i / kRate - 0.1);
            if (i > 9600) wrong += ! right;
        }
        between (text ("plucked string at %.1f Hz: ms until it is named", hz), found, 1.0, 2.1e3 / hz + 8.0);
        near (text ("plucked string at %.1f Hz: samples with a wrong name in the 1.3 s after that", hz), wrong, 0.0, 0.0);
    }

    Unit u ("tracking-ring");
    u.set ("direct", 0).set ("level", 0);
    double ratio[2] {};
    for (int k = 0; k < 2; ++k)
    {
        const double hz = k == 0 ? 110.0 : 220.0; u.settle();
        const Signal s = u.run (sine (96000, kRate, hz, 0.1)).l;
        ratio[k] = measure (s, 48000, hz * (1.0 + std::exp2 (0.5))) / hz;
        near (text ("Intelligent, %.0f Hz: carrier over note", hz), ratio[k] - 1.0, std::exp2 (0.5), 0.004);
    }
    near ("Intelligent: sum sideband of 110 against 220 Hz, cents apart (specification: 5)", cents (ratio[0], ratio[1]), 0.0, 5.0);
    for (double knob : { 0.0, 100.0 }) { u.set ("freq", knob).settle(); u.run (sine (48000, kRate, 220.0, 0.1)); within (text ("Frequency %.0f: carrier for 220 Hz, Hz", knob), u.fx().readout (0), 220.0 * (knob < 50.0 ? 0.25 : 8.0), 0.3); }
    u.set ("freq", 50);

    // Time from the first sound of a note until the carrier has arrived for good.
    const auto arrival = [&u] (const Signal& before, double hz, double reach)
    {
        u.settle(); u.run (before);
        const Signal s = rich (24000, hz, 0.15); int last = 0;
        for (int i = 0; i < 24000; i += 24) { const Signal part (s.begin() + i, s.begin() + i + 24); u.run (part); if (std::abs (cents (u.fx().readout (0), hz * std::exp2 (0.5))) > reach) last = i + 24; }
        return 1000.0 * last / kRate;
    };
    between ("82 Hz after silence: ms until the carrier is within 20 cents (specification: below 30)", arrival (Signal (4800), 82.41, 20.0), 1.0, 30.0);
    between ("82 Hz after a ringing 196 Hz: ms", arrival (rich (24000, 196.0, 0.15), 82.41, 20.0), 1.0, 45.0);
    between ("330 Hz after silence: ms", arrival (Signal (4800), 329.6, 20.0), 1.0, 15.0);

    u.set ("intelligent", 0);
    double fixed[2] {};
    for (int k = 0; k < 2; ++k) { const double hz = k == 0 ? 110.0 : 220.0; u.settle(); fixed[k] = measure (u.run (sine (96000, kRate, hz, 0.1)).l, 48000, 500.0 + hz) - hz; }
    near ("Off: carrier for 110 Hz, Hz", fixed[0], 500.0, 0.05);
    near ("Off: carrier for 220 against 110 Hz, Hz apart (specification: independent)", fixed[1] - fixed[0], 0.0, 0.01);
    // Unison: the difference tone would be a constant.
    u.set ("intelligent", 1).set ("freq", 40).settle();
    { const Signal s = u.run (sine (120000, kRate, 220.0, 0.5)).l; double mean = 0.0; for (int i = 72000; i < 120000; ++i) mean += s[(size_t) i] / 48000.0; between ("carrier in unison: constant part, dBFS", db (mean), -400.0, -40.0); near ("carrier in unison: the octave, dB", db (std::abs (tone (s, 72000, 48000, kRate, 440.0)) / 0.5), -6.02, 0.5); }
    // Modulation: one octave either way at the rate of the dial.
    u.set ("intelligent", 0).set ("freq", 50).set ("moddepth", 100).set ("modrate", 3).settle();
    std::vector<double> c; for (int i = 0; i < 2000; ++i) { u.run (Signal (48, 0.0f)); c.push_back (std::log2 (u.fx().readout (0) / 500.0)); }
    const Swing s = swing (c, 0.001); within ("Mod Rate 3: Hz", s.hz, 3.0, 1.0); near ("Mod Depth 100: octaves from end to end", s.high - s.low, 2.0, 0.01);
}

void ramp()
{
    std::printf ("--- ramp ring\n");
    Unit u ("ramp-ring");
    const Signal in = noise (48000, 0.3, 5), other = noise (48000, 0.3, 6);
    { const Stereo o = u.settle().run (in, other); yes ("silent until held: the output is the input", o.l == in && o.r == other); }
    // Direct at zero and nothing else: a constant input shows how far the ramp has come.
    u.set ("ring", 0).set ("octave", 0).set ("direct", 0);
    for (auto [rise, fall] : { std::pair (0.8, 0.5), std::pair (0.05, 2.0), std::pair (5.0, 0.05) })
    {
        u.set ("hold", 0).set ("rise", rise).set ("fall", fall).settle();
        u.set ("hold", 1);
        const Signal up = u.run (Signal ((size_t) (1.4 * rise * kRate), 0.5f)).l;
        size_t i = 0; while (i < up.size() && up[i] > 0.05f) ++i;
        within (text ("Rise %.2f: seconds from Hold to 90 %% (specification: 10 %%)", rise), (double) i / kRate, rise, 3.0);
        u.set ("hold", 0);
        u.run (Signal ((size_t) (fall * kRate) + 16, 0.5f));
        const Stereo o = u.run (in, other);
        yes (text ("Fall %.2f: afterwards the output is the input (specification: within 0.1 dB)", fall), o.l == in && o.r == other);
    }
    // The ring at the top of the ramp.
    u.set ("ring", 100).set ("rise", 0.02).set ("hold", 1);
    for (double knob : { 0.0, 50.0, 100.0 })
    {
        u.set ("freq", knob).settle();
        const Signal s = u.run (sine (96000, kRate, 5000.0, 0.1)).l; const double want = 60.0 * std::pow (50.0, knob / 100.0);
        within (text ("Frequency %.0f: carrier, Hz", knob), measure (s, 48000, 5000.0 + want) - 5000.0, want, 0.1);
        near (text ("Frequency %.0f: sideband, dB", knob), db (std::abs (tone (s, 48000, 48000, kRate, 5000.0 + want)) / 0.1), -6.02, 0.1);
    }
    // While it climbs, the carrier passes every frequency from 20 Hz up.
    u.set ("rise", 2).set ("freq", 100).settle();
    {
        u.set ("ring", 100);
        const Signal in10k = sine (120000, kRate, 10000.0, 0.1);
        Signal s = u.run (in10k).l;
        const Signal direct = u.set ("ring", 0).settle().run (in10k).l; // what is left of the direct sound on the way up
        for (size_t i = 0; i < s.size(); ++i) s[i] -= direct[i];
        double before = 0.0; bool climbs = true;
        for (double t : { 0.6, 1.0, 1.4, 1.8 })
        {
            // Position on an S-shaped ramp that is at 90 % after 2 s, taken as an exponent.
            const double q = 0.8042 * t / 2.0, a = q * q * (3.0 - 2.0 * q), want = 20.0 * std::pow (150.0, a);
            // Turns of the carrier while 0.1 s pass, from the sign of the product against its input.
            const std::vector<Complex> v = follow (s, kRate, 10000.0, 10, 4, (int) (t * kRate) - 2400).v;
            const Complex turn = std::polar (1.0, std::arg (v[600] * v[600]) / 2.0);
            int turns = 0; size_t first = 0, last = 0;
            for (size_t i = 1; i < 1200; ++i) if ((v[i - 1] / turn).real() < 0.0 && (v[i] / turn).real() >= 0.0) { if (turns++ == 0) first = i; last = i; }
            const double hz = turns > 1 ? (turns - 1) / ((double) (last - first) * 4.0 / kRate) : 0.0;
            within (text ("%.1f s into a rise of 2 s: carrier, Hz", t), hz, want, 6.0);
            climbs = climbs && hz > before; before = hz;
        }
        yes ("the carrier climbs all the way", climbs);
    }
    // Octave.
    u.set ("ring", 0).set ("octave", 100).set ("rise", 0.02);
    for (double hz : { 82.41, 220.0, 660.0 })
    {
        u.settle();
        const Signal s = u.run (sine (96000, kRate, hz, 0.1)).l;
        near (text ("octave voice for %.0f Hz, cents from twice as much (specification: 5)", hz), cents (measure (s, 48000, 2.0 * hz), 2.0 * hz), 0.0, 0.5);
        near (text ("octave voice for %.0f Hz: level, dB", hz), db (std::abs (tone (s, 48000, 48000, kRate, 2.0 * hz)) / 0.1), 0.0, hz < 500.0 ? 0.3 : 1.0);
        between (text ("octave voice for %.0f Hz: what is left of the note itself, dB", hz), db (std::abs (tone (s, 48000, 48000, kRate, hz)) / 0.1), -400.0, -50.0);
    }
}

void shift()
{
    std::printf ("--- frequency shift\n");
    // The pair itself.
    mod::movement::Quadrature pair;
    double worst = 0.0, uneven = 0.0;
    for (int k = 0; k <= 70; ++k)
    {
        const double hz = 80.0 * std::exp2 (k / 10.0); if (hz > 10000.0) break;
        pair.reset();
        Signal a, b; for (int i = 0; i < 48000; ++i) { const auto p = pair.process (std::sin (2.0 * kPi * hz * i / kRate)); a.push_back ((float) p.i); b.push_back ((float) p.q); }
        const Complex x = tone (a, 24000, 24000, kRate, hz), y = tone (b, 24000, 24000, kRate, hz);
        worst = std::max (worst, std::abs (std::arg (x / y) * 180.0 / kPi - 90.0)); uneven = std::max (uneven, std::abs (db (std::abs (x / y))));
    }
    between ("pair, 80 Hz to 10 kHz: phase error, degrees (specification: below 0.4)", worst, 0.0, 0.4);
    between ("pair, 80 Hz to 10 kHz: difference in level, dB", uneven, 0.0, 0.01);

    Unit u ("frequency-shift");
    u.set ("mix", 100);
    const double by = onBin (100.0);
    u.set ("freq", by);
    for (int direction = 0; direction < 2; ++direction)
    {
        u.set ("direction", direction);
        const double in = onBin (1000.0), sign = direction == 0 ? 1.0 : -1.0;
        const Signal s = through (u, in);
        near (direction == 0 ? "1 kHz, 100 Hz up: Hz (specification: 1100 within 0.1)" : "1 kHz, 100 Hz down: Hz", measure (s, 24000, 1000.0 + sign * 100.0), in + sign * by, 0.005);
        double image = 0.0, off = 0.0;
        for (double f : { 80.0, 120.0, 200.0, 440.0, 1000.0, 2500.0, 5000.0, 10000.0 })
        {
            const double hz = onBin (f); const std::vector<double> a = lines (through (u, hz));
            image = std::max (image, a[bin (hz - sign * by)] / 0.1); off = std::max (off, std::abs (db (a[bin (hz + sign * by)] / 0.1)));
        }
        between (direction == 0 ? "up: the other sideband, 80 Hz to 10 kHz, dB (specification: below -50)" : "down: the other sideband, 80 Hz to 10 kHz, dB", db (image), -400.0, -60.0);
        between ("  and the level of the shifted tone, dB from the input", off, 0.0, 0.02);
    }
    u.set ("direction", 2).settle();
    { const Stereo o = u.run (sine (96000, kRate, 1000.0, 0.1)); near ("Stereo: left goes up, Hz", measure (o.l, 48000, 1100.0), 1000.0 + by, 0.01); near ("Stereo: right goes down, Hz", measure (o.r, 48000, 900.0), 1000.0 - by, 0.01);
      near ("Stereo: level of 1100 Hz on the left, dB", db (std::abs (tone (o.l, 48000, 48000, kRate, 1000.0 + by)) / 0.1), 0.0, 0.05); near ("Stereo: level of 900 Hz on the right, dB", db (std::abs (tone (o.r, 48000, 48000, kRate, 1000.0 - by)) / 0.1), 0.0, 0.05); }
    // In a loop the tone is moved again and again, by the same number of hertz.
    u.set ("direction", 0).set ("feedback", 50);
    const std::vector<double> a = lines (through (u, onBin (1000.0)));
    for (int k = 1; k <= 5; ++k) near (text ("Feedback 50: line %.0f, dB", k), db (a[bin (onBin (1000.0) + k * by)] / 0.1), db (std::sqrt (0.75) * std::pow (0.5, k - 1)), 0.05);
}
} // namespace

int main()
{
    carrier();
    tracking();
    ramp();
    shift();
    return finish();
}
