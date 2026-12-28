// Loose double and still detune: how the takes move, and whether a shifted chord
// comes out in tune, at an even level and without a direct sound that is late.
#include "ModulationTestTools.h"

#include <tuple>

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;

double low (const std::vector<double>& v) { return *std::min_element (v.begin(), v.end()); }
double high (const std::vector<double>& v) { return *std::max_element (v.begin(), v.end()); }
double cents (double ratio) { return 1200.0 * std::log2 (ratio); }

// Delay in ms of a steady tone, one value per hop.
std::vector<double> delayTrack (const Signal& s, double hz, int cycles, int hop, int from, double about)
{
    std::vector<double> d = delays (follow (s, kRate, hz, cycles, hop, from), hz, 0.0, 0.001 * about);
    for (double& v : d) v *= 1000.0;
    return d;
}

void doubler()
{
    std::printf ("--- loose double\n");
    Unit u ("take-doubler");
    u.set ("dry", -60).set ("wet", 0).set ("highcut", 20000).set ("sense", 0);

    // One take of one endless note: where it is and how it strays.
    for (double timing : { 5.0, 18.0, 50.0 })
    {
        u.set ("timing", timing).set ("slop", 100).settle();
        const double hz = 100.0; // its period is longer than the scatter to look for
        const std::vector<double> d = delayTrack (u.run (sine ((int) (100.0 * kRate), kRate, hz, 0.1)).l, hz, 2, 960, 9600, timing);
        between (text ("Timing %.0f, Slop 100: shortest delay, ms (specification: within 25 %%)", timing), low (d), 0.745 * timing, timing);
        between (text ("Timing %.0f, Slop 100: longest delay, ms", timing), high (d), timing, 1.255 * timing);
        double fastest = 0.0; for (size_t i = 5; i < d.size(); ++i) fastest = std::max (fastest, std::abs (cents (1.0 - (d[i] - d[i - 5]) / 100.0)));
        between (text ("Timing %.0f, Slop 100: largest change of pitch, cents (specification: below 10)", timing), fastest, 1.5, 10.0);

        // Spectrum of the movement: mean over stretches of 16 s, half overlapping. A line would
        // stand out of its neighbours.
        const size_t n = 800; std::vector<double> p (60, 0.0); int count = 0;
        for (size_t at = 0; at + n <= d.size(); at += n / 4, ++count)
        {
            double mean = 0.0; for (size_t i = 0; i < n; ++i) mean += d[at + i] / (double) n;
            for (size_t k = 1; k < p.size(); ++k) { Complex s = 0.0; for (size_t i = 0; i < n; ++i) s += (d[at + i] - mean) * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / n)) * std::polar (1.0, -2.0 * kPi * (double) (k * i) / n); p[k] += std::norm (s); }
        }
        double line = 0.0;
        for (size_t k = 5; k + 4 < p.size(); ++k)
        {
            // Against the mean of its neighbours beyond the width of the window.
            double around = 0.0; for (size_t m : { k - 4, k - 3, k + 3, k + 4 }) around += 0.25 * std::log (p[m]);
            line = std::max (line, 10.0 * std::log10 (p[k]) - 10.0 / std::log (10.0) * around);
        }
        between (text ("Timing %.0f: strongest line of the movement above its surroundings, dB (specification: 6)", timing), line, 0.0, 6.0);
    }
    u.set ("timing", 18).set ("slop", 0).settle();
    { const std::vector<double> d = delayTrack (u.run (sine ((int) (5.0 * kRate), kRate, 100.0, 0.1)).l, 100.0, 2, 960, 9600, 18.0); near ("Slop 0: delay, ms", 0.5 * (low (d) + high (d)), 18.0, 0.03); between ("Slop 0: movement, ms", high (d) - low (d), 0.0, 0.005); }

    // A melody of clicks: each new note draws a new timing, a soft one does so only with Sensitivity.
    const auto scatter = [&u] (double accent)
    {
        u.settle();
        const int gap = 24000, notes = 24; Signal s ((size_t) (gap * (notes + 1)), 0.0f);
        // Under a drone of -30 dBFS, notes that stand above it by `accent` dB.
        for (size_t i = 0; i < s.size(); ++i) s[i] = (float) (0.0316 * std::sin (2.0 * kPi * 100.0 * (double) i / kRate));
        const double top = 0.0316 * (fromDb (accent) - 1.0);
        for (int k = 1; k <= notes; ++k) for (int i = 0; i < 9600; ++i) s[(size_t) (k * gap - 12000 + i)] += (float) (top * std::exp (-i / 2400.0) * std::sin (2.0 * kPi * 100.0 * (k * gap - 12000 + i) / kRate));
        const std::vector<double> d = delayTrack (u.run (s).l, 100.0, 2, 480, 0, 18.0);
        // Straying moves a take by 0.19 ms in 40 ms at most: whatever is faster is a new timing.
        std::pair<int, std::vector<double>> found { 0, {} }; size_t last = 0;
        for (int k = 1; k <= notes; ++k) found.second.push_back (d[(size_t) (k * 50 - 3)]);
        for (size_t i = 20; i + 4 < d.size(); ++i) if (std::abs (d[i + 4] - d[i]) > 0.3 && i > last + 20) { ++found.first; last = i; }
        return found;
    };
    u.set ("slop", 100).set ("sense", 50);
    const auto [fresh, drawn] = scatter (20.0);
    between ("24 loud notes: new timings seen", fresh, 17.0, 24.0);
    between ("24 loud notes: earliest, ms", low (drawn), 18.0 * 0.745, 16.5);
    between ("24 loud notes: latest, ms", high (drawn), 19.5, 18.0 * 1.255);
    u.set ("slop", 40); { const std::vector<double> d = scatter (20.0).second; between ("Slop 40: spread of the timings, ms, two fifths of 25 % either way", high (d) - low (d), 1.0, 0.8 * 0.25 * 18.0 + 0.05); }
    u.set ("slop", 100);
    const auto redraws = [&] (double sense) { u.set ("sense", sense); return scatter (6.0).first; };
    const int shy = redraws (0.0), keen = redraws (100.0);
    between ("notes 6 dB above a drone: new timings at Sensitivity 100", keen, 15.0, 24.0);
    between ("notes 6 dB above a drone: new timings at Sensitivity 0", shy, 0.0, 0.0);

    // Places: energy of a noise on both sides.
    u.set ("sense", 50).set ("slop", 40).set ("timing", 18);
    const Signal in = noise (96000, 0.2, 8);
    for (int voices = 0; voices < 4; ++voices)
    {
        u.set ("voices", voices).set ("width", 100).settle();
        const Stereo o = u.run (in);
        near (text ("%.0f takes: left against right, dB", voices + 1.0), db (rms (o.l, 9600, 86400) / rms (o.r, 9600, 86400)), 0.0, 0.6);
        double both = 0.0, l = 0.0, r = 0.0; for (size_t i = 9600; i < 96000; ++i) { both += (double) o.l[i] * o.r[i]; l += (double) o.l[i] * o.l[i]; r += (double) o.r[i] * o.r[i]; }
        const double alike = both / std::sqrt (l * r);
        if (voices == 0) between ("1 take: both sides are the same", alike, 0.9999, 1.0001); else between (text ("%.0f takes: likeness of the sides at Width 100", voices + 1.0), alike, -0.3, 0.7);
        near (text ("%.0f takes: level against the input, dB", voices + 1.0), 10.0 * std::log10 (0.5 * (l + r) / 86400.0) - db (rms (in, 0, 96000)), 0.0, 1.2);
        u.set ("width", 0).settle();
        const Stereo narrow = u.run (in);
        double worst = 0.0; for (size_t i = 0; i < in.size(); ++i) worst = std::max (worst, (double) std::abs (narrow.l[i] - narrow.r[i])); between (text ("%.0f takes: difference of the sides at Width 0", voices + 1.0), worst, 0.0, 1.0e-6);
    }
    u.set ("wet", -60).set ("dry", 0).settle();
    yes ("Wet Level -60: off, the direct sound passes untouched", u.run (in).l == in);
}

// Frequency of a tone near `about`, from the turn of its phase over the whole stretch. Half a
// second at a time keeps neighbours 5 Hz away out of it.
double measure (const Signal& s, int from, int to, double about)
{
    double last = 0.0, turned = 0.0; bool first = true; int n = 0;
    for (int at = from; at + 24000 <= to; at += 2400) { const double p = std::arg (tone (s, at, 24000, kRate, about)); if (! first) { turned += std::remainder (p - last, 2.0 * kPi); ++n; } last = p; first = false; }
    return about + turned / (2.0 * kPi) / (n * 2400.0 / kRate);
}
// Level of a tone over time, windows of `cycles` periods or 20 ms, whichever is more.
std::vector<double> levels (const Signal& s, double hz, int from) { std::vector<double> g; for (const auto& v : follow (s, kRate, hz, (int) std::ceil (std::max (2.0, 0.02 * hz)), 240, from).v) g.push_back (db (std::abs (v))); return g; }

void detune()
{
    std::printf ("--- still detune\n");
    Unit u ("still-detune");
    u.set ("mix", 100).set ("voices", 0).set ("level", 0);
    for (double by : { 8.0, 50.0, -8.0, -50.0, 1.0 })
        for (double hz : { 110.0, 440.0, 1760.0 })
        {
            u.set ("detune", by).settle();
            const Signal s = u.run (sine ((int) (12.0 * kRate), kRate, hz, 0.1)).l;
            const double got = cents (measure (s, 24000, (int) s.size(), hz * std::exp2 (by / 1200.0)) / hz);
            near (text ("Detune %+.0f at %.0f Hz: cents (specification: within 0.5)", by, hz), got, by, 0.5);
            const std::vector<double> g = levels (s, hz * std::exp2 (by / 1200.0), 9600);
            between (text ("Detune %+.0f at %.0f Hz: ripple of the level, dB (specification: below 1)", by, hz), high (g) - low (g), 0.0, 1.0);
        }
    // Two voices: one up, one down, as far.
    u.set ("voices", 1).set ("detune", 20).set ("width", 100).settle();
    {
        const Stereo o = u.run (sine ((int) (8.0 * kRate), kRate, 440.0, 0.1));
        near ("two voices at Width 100: left, cents", cents (measure (o.l, 24000, (int) o.l.size(), 440.0 * std::exp2 (20.0 / 1200.0)) / 440.0), 20.0, 0.5);
        near ("two voices at Width 100: right, cents", cents (measure (o.r, 24000, (int) o.r.size(), 440.0 * std::exp2 (-20.0 / 1200.0)) / 440.0), -20.0, 0.5);
    }
    // Chords: every note stays in tune and nearly even, less so where strings are 20 Hz apart. `share` is the
    // part of the time in which a note is more than 3 dB away from its level at the input.
    for (auto [name, a, b, c] : { std::tuple ("E major", 164.81, 207.65, 246.94), std::tuple ("low fifth and tenth", 82.41, 123.47, 207.65), std::tuple ("close seconds", 293.66, 329.63, 349.23), std::tuple ("bass fifth and octave", 41.20, 61.74, 82.41) })
        for (double by : { 8.0, 50.0 })
        {
            u.set ("voices", 0).set ("width", 0).set ("detune", by).settle();
            const int n = (int) (15.0 * kRate); Signal in ((size_t) n);
            for (int i = 0; i < n; ++i) { double x = 0.0; int note = 0; for (double f : { a, b, c }) { ++note; for (int k = 1; k <= 3; ++k) x += 0.08 / k * std::sin (2.0 * kPi * k * f * i / kRate + note * k); } in[(size_t) i] = (float) x; }
            const Signal s = u.run (in).l;
            double off = 0.0, share = 0.0, most = 0.0, up = std::exp2 (by / 1200.0);
            for (double f : { a, b, c })
            {
                off = std::max (off, std::abs (cents (measure (s, 24000, n, f * up) / f) - by));
                std::vector<double> g; for (const auto& v : follow (s, kRate, f * up, (int) (0.12 * f), 480, 9600).v) g.push_back (db (std::abs (v) / 0.08));
                for (double v : g) { share += std::abs (v) > 3.0 ? 100.0 / (3.0 * (double) g.size()) : 0.0; most = std::max (most, std::abs (v)); }
            }
            between (std::string (name) + text (", Detune %.0f: largest error of a note, cents", by), off, 0.0, 0.5);
            between (std::string (name) + text (", Detune %.0f: time a note is off its level by 3 dB, percent", by), share, 0.0, a > 100.0 && b - a > 40.0 ? 1.0 : 25.0);
            between (std::string (name) + text (", Detune %.0f: farthest a note gets from its level, dB", by), most, 0.0, b - a > 40.0 ? 2.5 : 10.0);
        }

    // A tone that glides an octave in four seconds: the voice stays beside it without a jump
    // of its phase, also where it moves on from one bin of the spectrum to the next.
    u.set ("voices", 0).set ("detune", 50).settle();
    {
        const int n = (int) (4.0 * kRate); const double rise = 110.0, ratio = std::exp2 (50.0 / 1200.0);
        const auto phase = [&] (double t) { return 2.0 * kPi * (440.0 * t + 0.5 * rise * t * t); };
        Signal in ((size_t) n); for (int i = 0; i < n; ++i) in[(size_t) i] = (float) (0.1 * std::sin (phase (i / kRate)));
        const Signal s = u.run (in).l; const double late = 0.001 * u.fx().readout (0);
        double step = 0.0, last = 0.0, least = 1.0e9, most = 0.0;
        for (int at = 24000; at + 960 <= n; at += 480)
        {
            Complex sum = 0.0; for (int i = at; i < at + 960; ++i) sum += (double) s[(size_t) i] * (0.5 - 0.5 * std::cos (2.0 * kPi * (i - at + 0.5) / 960.0)) * std::polar (1.0, -ratio * phase (i / kRate - late));
            const double p = std::arg (sum) * 180.0 / kPi; if (at > 24000) step = std::max (step, std::abs (std::remainder (p - last, 360.0))); last = p;
            least = std::min (least, std::abs (sum)); most = std::max (most, std::abs (sum));
        }
        between ("gliding tone, Detune 50: largest change of phase in 10 ms, degrees", step, 0.0, 8.0);
        between ("gliding tone, Detune 50: ripple of the level, dB", db (most / least), 0.0, 0.5);
    }

    // Latency: none for the direct sound, and that is what the block reports.
    u.set ("mix", 50).set ("voices", 1).set ("detune", 8).settle();
    Signal click (9600, 0.0f); click[100] = 0.5f;
    const Signal out = u.run (click).l;
    size_t first = 0; while (std::abs (out[first]) < 0.05f) ++first;
    near ("samples from the input to the first sound, against latencySamples()", (double) first - 100.0, u.fx().latencySamples(), 0.0);
    u.set ("mix", 100).set ("voices", 0).set ("detune", -8).settle();
    // The voices alone: when the click comes, against what the readout says.
    for (double later : { 0.0, 30.0 })
    {
        u.set ("delay", later).set ("detune", 0).settle();
        const Signal s = u.run (click).l; const size_t at = (size_t) (std::max_element (s.begin(), s.end()) - s.begin());
        near (text ("Delay %.0f, Detune 0: ms until the voice, against the readout", later), 1000.0 * ((double) at - 100.0) / kRate, u.fx().readout (0), 0.03);
        between (text ("Delay %.0f, Detune 0: and the click is whole, dB", later), db (s[at] / 0.5), -0.1, 0.1);
        between (text ("Delay %.0f: the voice is late by, ms", later), u.fx().readout (0) - later, 10.0, 32.0);
    }
    // A click detuned by 50 cents is spread over a few milliseconds and no more.
    u.set ("delay", 0).set ("detune", 50).settle();
    { const Signal s = u.run (click).l; double all = 0.0, close = 0.0; for (size_t i = 0; i < s.size(); ++i) { all += std::pow (s[i], 2.0); if (std::abs ((double) i - 100.0 - 1535.0) < 240.0) close += std::pow (s[i], 2.0); } between ("Detune 50: energy of a click within 5 ms of its place, percent", 100.0 * close / all, 70.0, 100.0); between ("Detune 50: energy of a click against the input, dB", 10.0 * std::log10 (all / 0.25), -3.0, 0.5); }
    u.set ("detune", 0).set ("lowcut", 400).set ("highcut", 3000).set ("voices", 0);
    near ("Low Cut 400: level there, dB", db (std::abs (response (u, 400.0))), -3.01, 0.3); near ("High Cut 3000: level there, dB", db (std::abs (response (u, 3000.0))), -3.01, 0.4);
}
} // namespace

int main()
{
    doubler();
    detune();
    return finish();
}
