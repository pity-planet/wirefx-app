// The filters of the tracked synthesizers: where they stand, how sharp they are, how
// they move after a pick. A filter is read from the partials of a wave whose own
// partials are known, 1/k for the saw.
#include "PitchTestTools.h"
using namespace pitchtest;

namespace
{
const double fs = 48000.0;
const int sec = 48000;
// Level of partial k in a stretch, freed from the 1/k of the saw, dB.
double through (const Signal& y, int from, int n, double hz, int k) { return db (level (y, from, n, fs, k * hz) * k); }

// A sine that starts after a quarter of a second, so that a window may reach back.
Signal held (double seconds, double hz, double amp)
{
    Signal s = silence ((int) (seconds * sec));
    for (int i = sec / 4; i < (int) s.size(); ++i) s[(size_t) i] = (float) (amp * std::sin (2 * kPi * hz * (i - sec / 4) / fs));
    return s;
}

// Two transconductance stages of the original, from the nodal equations by hand:
// i1 = g (in - v1), i2 = g (v1 - b out), 10 nF from v1 to the output, 1 nF to ground.
double sallen (double f, double f0, bool peak)
{
    const double c1 = 10e-9, c2 = 1e-9, g = 2 * kPi * f0 * std::sqrt (c1 * c2);
    const double low = 1.0 / (1 / 1e3 + 1 / 22e3), b = peak ? (low / (low + 47.5e3)) / (1.0 / 48.5) : 1.0;
    const Complex s (0, 2 * kPi * f), v1 = b + s * c2 / g;       // for out = 1
    const Complex in = v1 + s * c1 * (v1 - 1.0) / g;
    return db (1.0 / std::abs (in));
}
} // namespace

int main()
{
    // --- the filter with a stop --------------------------------------------------------------------------
    {
        Unit u ("pitch.stop-sweep");
        u.pick ("instrument", "Bass").pick ("wave", "Ramp").set ("frequency", 2000).set ("speed", 1);
        const double hz = 50.0;
        for (int peakOn = 0; peakOn < 2; ++peakOn)
        {
            u.set ("wah", peakOn);
            const Signal y = u.fresh (sine (3 * sec, fs, hz, 0.1));
            const double ground = through (y, sec, sec, hz, 2);
            double worst = 0, top = -100, where = 0;
            for (int k = 2; k <= 160; ++k)
            {
                const double got = through (y, sec, sec, hz, k) - ground, want = sallen (k * hz, 2000, peakOn) - sallen (2 * hz, 2000, peakOn);
                if (got > top) { top = got; where = k * hz; }
                // The digital filter closes at half the sample rate; two octaves up that is still small.
                if (k * hz <= 6000) worst = std::max (worst, std::abs (got - want));
            }
            const std::string name = peakOn ? "stop sweep, Peak on: " : "stop sweep: ";
            between (name + "response against the drawn stages, 100 Hz to 6 kHz, dB", worst, 0, 0.5);
            near (name + "height of the peak over the passband, dB", top, peakOn ? 14.9 - 0.38 : 10.0, peakOn ? 0.7 : 0.5);
            near (name + "place of the peak against the stop frequency", where / 2000, peakOn ? 0.96 : 0.97, 0.04);
            if (! peakOn)
            {
                near (name + "one octave above, dB", through (y, sec, sec, hz, 80) - ground, -9.85, 0.5);
                near (name + "two octaves above, dB", through (y, sec, sec, hz, 160) - ground, -23.65, 0.8);
            }
        }
        // The peak switch lifts the passband by 0.38 dB as well.
        const double off = level (u.set ("wah", 0).fresh (sine (2 * sec, fs, hz, 0.1)), sec, sec / 2, fs, hz), on = level (u.set ("wah", 1).fresh (sine (2 * sec, fs, hz, 0.1)), sec, sec / 2, fs, hz);
        near ("stop sweep, Peak on: passband, dB", db (on / off), 0.38, 0.1);

        // Rise after the pick: five octaves below the stop, closing with the time constant.
        // The peak passes partial k when 2^(-5 exp (-t / T)) = k f / (0.975 stop).
        u.set ("wah", 0).set ("speed", 1000).set ("frequency", 2000);
        const Signal y = u.fresh (held (6.25, hz, 0.1));
        const int start = onset (y, 0.005);
        std::vector<double> t, o;
        for (int k : { 10, 16, 24, 32 })
        {
            double best = 0; int at = 0;
            for (int i = start; i < start + 5 * sec; i += 120) { const double a = level (y, i - 1920, 3840, fs, k * hz); if (a > best) { best = a; at = i; } }
            t.push_back ((at - start) / fs); o.push_back (-std::log2 (k * hz / (0.975 * 2000)));
        }
        // Slope of the logarithm of the distance.
        double sx = 0, sy = 0, sxx = 0, sxy = 0; const double n = (double) t.size();
        for (size_t i = 0; i < t.size(); ++i) { const double l = std::log (o[i]); sx += t[i]; sy += l; sxx += t[i] * t[i]; sxy += t[i] * l; }
        near ("stop sweep, longest Attack: time constant, s", -1.0 / ((n * sxy - sx * sy) / (n * sxx - sx * sx)), 1.0, 0.1);

        // Longest decay of the amplifier, after the string has stopped.
        u.set ("speed", 1).set ("decay", 4750);
        Signal x = sine (9 * sec, fs, 110, 0.1); for (int i = sec; i < 9 * sec; ++i) x[(size_t) i] = 0;
        const Signal d = u.fresh (x);
        near ("stop sweep, longest Decay: time constant, s", 4.0 / std::log (rms (d, 2 * sec, 8727) / rms (d, 6 * sec, 8727)), 4.75, 0.475);
    }

    // --- four poles that ring --------------------------------------------------------------------------------
    {
        Unit u ("pitch.peak-sweep");
        u.pick ("instrument", "Bass").set ("filter", 1200).set ("decay", 1200).set ("resonance", 80);
        const double hz = 50.0;
        const Signal y = u.fresh (held (4, hz, 0.1));
        const int start = onset (y, 0.002);
        // When does the peak pass a partial? Straight in octaves from 6788 to 212 Hz in 1200 ms.
        const auto passes = [&] (const Signal& s, int begin, int k, double length) { double best = 0; int at = 0; for (int i = begin; i < begin + (int) (length * fs); i += 48) { const double a = level (s, i - 1200, 2400, fs, k * hz); if (a > best) { best = a; at = i; } } return (at - begin) / fs; };
        double worst = 0;
        for (int k : { 12, 24, 48, 80 })
        {
            const double when = passes (y, start, k, 1.3), there = 1200 * std::pow (2.0, 2.5 - 5.0 * when / 1.2);
            worst = std::max (worst, std::abs (there / (k * hz) - 1.0));
        }
        near ("peak sweep, Saw down: peak at 1200 Hz after, ms", 1000 * passes (y, start, 24, 1.3), 600, 30);
        between ("peak sweep, Saw down: peak against the straight line, four partials, largest error", worst, 0, 0.05);
        u.pick ("wave", "Saw up");
        const Signal up = u.fresh (held (4, hz, 0.1));
        near ("peak sweep, Saw up: peak at 2400 Hz after, ms", 1000 * passes (up, onset (up, 0.0005), 48, 1.3), 840, 45);
        // Height at rest: after a sweep down the peak stands at 212 Hz for Filter 1200; put it at 1000 Hz.
        u.pick ("wave", "Saw down").set ("decay", 10).set ("filter", 1000 * std::pow (2.0, 2.5));
        const Signal rest = u.fresh (sine (3 * sec, fs, hz, 0.1));
        double top = -100; for (int k = 10; k <= 30; ++k) top = std::max (top, through (rest, sec, sec, hz, k));
        between ("peak sweep, Resonance 80: peak over the passband, dB", top - through (rest, sec, sec, hz, 2), 15, 40);
        near ("peak sweep: slope from two to three octaves above, dB", through (rest, sec, sec, hz, 80) - through (rest, sec, sec, hz, 160), 24, 2);
        // The free cycle does not start again with a pick.
        u.pick ("wave", "Saw free cycle").set ("decay", 1000).set ("filter", 1200);
        const Signal cycle = u.fresh (sine (5 * sec, fs, hz, 0.1));
        std::vector<double> there; double most = 0; int passed = 0;
        for (int i = sec; i < 5 * sec - 2400; i += 240) { there.push_back (level (cycle, i, 1920, fs, 24 * hz)); most = std::max (most, there.back()); }
        for (size_t i = 1; i < there.size(); ++i) if (there[i] > 0.5 * most && there[i - 1] <= 0.5 * most) ++passed;
        between ("peak sweep, free cycle of 1000 ms: passes at 1200 Hz in 3.95 s", passed, 7, 9);
    }

    // --- ladder -------------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.funk-ladder");
        u.pick ("instrument", "Bass").pick ("wave", "Saw").set ("filter", 250).set ("decay", 10).set ("touch", 0);
        const double hz = 50.0;
        const Signal y = u.fresh (sine (3 * sec, fs, hz, 0.1));
        near ("funk ladder: slope from two to three octaves above the cutoff, dB per octave", through (y, sec, sec, hz, 20) - through (y, sec, sec, hz, 40), 24, 2);
        // Envelope: three octaves up at the start, 1.10 octaves (37 %) left after the decay time.
        // Compared with the filter standing still there.
        u.set ("decay", 180);
        const Signal moving = u.fresh (held (3, hz, 0.1));
        const int start = onset (moving, 0.02);
        double error_ = 1.0e9, at = 0;
        for (double ms = 100; ms < 280; ms += 4)
        {
            // 24 dB per octave: partials 10 to 20 tell where the filter stands.
            u.set ("decay", 10).set ("filter", 250 * std::pow (2.0, 3.0 * std::exp (-1.0)));
            static Signal still; if (still.empty()) still = u.fresh (sine (3 * sec, fs, hz, 0.1));
            double e = 0;
            for (int k = 14; k <= 26; k += 4) e += through (moving, start + (int) (ms * 48) - 960, 1920, hz, k) - through (still, sec, 1920, hz, k);
            if (std::abs (e) < error_) { error_ = std::abs (e); at = ms; }
        }
        near ("funk ladder, Decay 180 ms: three octaves shrink to 37 % after, ms", at, 180, 18);
        // A harder pick starts higher.
        u.set ("filter", 250).set ("decay", 400).set ("touch", 100);
        const auto treble = [&] (double amp) { const Signal s = u.fresh (sine (sec, fs, hz, amp)); const int b = onset (s, 0.1 * peak (s)); return db (std::sqrt (powerAbove (s, b + 480, 2400, fs, 1500)) / rms (s, b + 480, 2400)); };
        between ("funk ladder, Touch 100: treble of a hard pick against a soft one, dB", treble (0.4) - treble (0.06), 6, 60);
    }

    // --- opened by loudness ----------------------------------------------------------------------------------------
    {
        Unit u ("pitch.gravel-pulse");
        u.pick ("instrument", "Bass").set ("pitch", 0).set ("speed", 0.1).set ("q", 4);
        const double hz = 41.2034;
        // The centre is where the partials of the pulse stand out most from their neighbours.
        const auto centre = [&] (double level_)
        {
            const Signal y = u.fresh (sine (2 * sec, fs, hz, fromDb (level_)));
            double a = 0, b = 0;
            for (int k = 2; k < 200; ++k) { const double p = std::pow (level (y, sec, sec / 2, fs, k * hz) * k, 2.0); a += p * p * std::log2 (k * hz); b += p * p; }
            return std::pow (2.0, a / b);
        };
        const double soft = centre (-30), loud = centre (-10);
        std::printf ("      gravel pulse: centre %.0f Hz at -30 dBFS, %.0f Hz at -10 dBFS\n", soft, loud);
        between ("gravel pulse: centre at -10 against -30 dBFS, octaves", std::log2 (loud / soft), 1, 3);
        // Speed: the pitch wobbles once per turn.
        u.set ("speed", 0.84).pick ("instrument", "Guitar").set ("q", 0.7);
        const Signal y = u.fresh (tone (10 * sec, fs, 440, 0.1));
        std::vector<double> up; double last = 0;
        for (int i = sec; i < 9 * sec; i += 240) { const double c = cents (momentary (y, i, 2400, fs, 440), 440); if (last < 0 && c >= 0) up.push_back (i - 240 * c / (c - last)); last = c; }
        near ("gravel pulse, Speed 0.84 Hz: rate of the pitch, Hz", up.size() > 1 ? (double) (up.size() - 1) * fs / (up.back() - up.front()) : 0, 0.84, 0.017);
    }

    // --- shaped string ------------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.shaped-lead");
        u.pick ("instrument", "Bass").pick ("wave", "Saw").set ("resonance", 0).set ("depth", 100).set ("sens", 0).set ("decay", 250).set ("cutoff", 300);
        const double hz = 50.0;
        const Signal moving = u.fresh (held (3, hz, 0.1));
        const int start = onset (moving, 0.01);
        // Four octaves at the start; 37 % of them, 1.47 octaves, are left after the decay time.
        u.set ("depth", 0).set ("cutoff", 300 * std::pow (2.0, 4 * std::exp (-1.0)));
        const Signal still = u.fresh (sine (3 * sec, fs, hz, 0.1));
        double best = 1.0e9, at = 0;
        for (double ms = 150; ms < 380; ms += 4) { double e = 0; for (int k = 20; k <= 44; k += 6) e += through (moving, start + (int) (ms * 48) - 960, 1920, hz, k) - through (still, sec, 1920, hz, k); if (std::abs (e) < best) { best = std::abs (e); at = ms; } }
        near ("shaped lead, Filter Decay 250 ms: lift down to 37 % after, ms", at, 250, 25);
        // Key Follow: an octave for an octave. The resonance shows where the filter stands.
        u.set ("keyFollow", 100).set ("resonance", 100).set ("cutoff", 600).set ("depth", 0);
        const auto stands = [&] (double note) { const Signal y = u.fresh (sine (3 * sec, fs, note, 0.1)); double top = 0, where = 0; for (int k = 2; k < 60; ++k) { const double a = level (y, sec, sec, fs, k * note) * k; if (a > top) { top = a; where = k; } }
            const double a = db (level (y, sec, sec, fs, (where - 1) * note) * (where - 1)), b = db (top), c = db (level (y, sec, sec, fs, (where + 1) * note) * (where + 1)); return note * (where + 0.5 * (a - c) / (a - 2 * b + c)); };
        near ("shaped lead, Key Follow 100: cutoff for E2 against E1", stands (82.4069) / stands (41.2034), 2.0, 0.1);
        // Two notes at once: allowed to be wrong, not to crackle.
        u.set ("keyFollow", 0).set ("resonance", 40).pick ("instrument", "Guitar");
        const Signal two = u.fresh (chord (2 * sec, fs, { 220, 311 }, 0.1));
        between ("shaped lead, two notes: loudest sample against one note", peak (two) / peak (u.fresh (tone (2 * sec, fs, 220, 0.1))), 0, 3);
    }
    return finish();
}
