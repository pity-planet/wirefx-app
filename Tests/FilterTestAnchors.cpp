// Low Anchor Chorus and Flanger: delay over time read off the phase of a steady tone,
// notches and peaks read off the response with the sweep standing still.
#include "FilterTestTools.h"

using namespace filtertest;

namespace
{
constexpr double kFs = 48000.0;

// Delay in ms of the one path left in the output, once every 2 ms. The tone's period
// has to be longer than the longest delay if absolute times are wanted.
std::vector<double> delays (const Signal& out, double hz, double windowMs = 10.0)
{
    const int n = (int) (windowMs * kFs / 1000.0);
    std::vector<double> d;
    double last = 0.0, turns = 0.0;
    for (int at = 9600; at + n <= (int) out.size(); at += 96)
    {
        Complex sum = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / n);
            sum += w * (double) out[(size_t) (at + i)] * std::polar (1.0, -2.0 * kPi * std::fmod (hz * (at + i) / kFs, 1.0));
        }
        double p = -std::arg (sum) - 0.5 * kPi;             // a sine, and later means a falling phase
        if (d.empty()) { p -= 2.0 * kPi * std::floor (p / (2.0 * kPi)); turns = p; }
        else turns += (p - last) - 2.0 * kPi * std::round ((p - last) / (2.0 * kPi));
        last = p;
        d.push_back (1000.0 * turns / (2.0 * kPi * hz));
    }
    return d;
}
double lowest (const std::vector<double>& v)  { return *std::min_element (v.begin(), v.end()); }
double highest (const std::vector<double>& v) { return *std::max_element (v.begin(), v.end()); }
// Cycles per second, from the moments the delay rises through a level.
double cycles (const std::vector<double>& d, double level)
{
    std::vector<double> at;
    for (size_t i = 1; i < d.size(); ++i) if (d[i - 1] < level && d[i] >= level) at.push_back (0.002 * ((double) i - 1.0 + (level - d[i - 1]) / (d[i] - d[i - 1])));
    return at.size() < 2 ? 0.0 : (double) (at.size() - 1) / (at.back() - at.front());
}
// Phase of the fundamental at a known rate, in degrees.
double phaseOf (const std::vector<double>& d, double hz, const std::function<double (double)>& bend)
{
    const size_t n = (size_t) std::lround (std::floor (0.002 * (double) d.size() * hz) / hz / 0.002);
    double mean = 0.0; for (size_t i = 0; i < n; ++i) mean += bend (d[i]) / (double) n;
    Complex sum = 0.0; for (size_t i = 0; i < n; ++i) sum += (bend (d[i]) - mean) * std::polar (1.0, -2.0 * kPi * hz * 0.002 * (double) i);
    return std::arg (sum) * 180.0 / kPi;
}

void chorus()
{
    std::puts ("--- filter.bass-chorus");
    Subject u ("filter.bass-chorus");
    u.set ("layout", 1).set ("lowCut", 20.0).set ("depth", 100.0).set ("effect", 100.0).set ("rate", 0.5);
    const Signal low = sine (240000, kFs, 100.0, 0.2);
    Pair out = u.settle().run (low);
    const auto d = delays (out.r, 100.0);
    share ("shortest delay at Depth 100, ms", lowest (d), 4.8, 3.0);
    share ("longest delay at Depth 100, ms", highest (d), 9.2, 3.0);
    double most = 0.0; for (size_t i = 0; i < low.size(); ++i) most = std::max (most, (double) std::abs (out.l[i] - low[i]));
    between ("Stereo 1: anything but the input on the left, dB", db (most / 0.2), -400.0, -80.0);
    for (double rate : { 0.1, 0.8, 8.0 })
    {
        const int n = (int) (kFs * std::max (2.0, 3.2 / rate));
        const auto t = delays (u.set ("rate", rate).settle().run (sine (n, kFs, 400.0, 0.2)).r, 400.0);
        char text[60]; std::snprintf (text, sizeof text, "Rate %.1f, cycles per second", rate);
        share (text, cycles (t, 0.5 * (lowest (t) + highest (t))), rate, 0.5);
    }
    // The turns are round: at a corner the speed would flip within one reading.
    u.set ("rate", 1.0);
    const auto t = delays (u.settle().run (sine (144000, kFs, 400.0, 0.2)).r, 400.0, 5.0);
    double fastest = 0.0, bend = 0.0;
    for (size_t i = 2; i < t.size(); ++i) { fastest = std::max (fastest, std::abs (t[i] - t[i - 1])); bend = std::max (bend, std::abs (t[i] - 2.0 * t[i - 1] + t[i - 2])); }
    share ("steepest part, ms per second", fastest / 0.002, 2.2 * 4.0 / 0.875, 3.0);
    between ("largest change of speed in 2 ms, share of the speed", bend / fastest, 0.0, 0.08);

    out = u.set ("layout", 2).set ("rate", 0.5).settle().run (low);
    // Dry and wet together: take the input off first.
    Signal wetL (low.size()), wetR (low.size());
    for (size_t i = 0; i < low.size(); ++i) { wetL[i] = out.l[i] - low[i]; wetR[i] = out.r[i] - low[i]; }
    const auto left = delays (wetL, 100.0), right = delays (wetR, 100.0);
    double off = 0.0; for (size_t i = 0; i < left.size(); ++i) off = std::max (off, std::abs (left[i] + right[i] - 14.0));
    between ("Stereo 2: left and right delay mirror each other about 7 ms, ms off", off, 0.0, 0.1);

    const Signal wild = noise (48000, 0.4, 5);
    out = u.set ("layout", 0).settle().run (wild);
    double diff = 0.0; for (size_t i = 0; i < wild.size(); ++i) diff = std::max (diff, (double) std::abs (out.l[i] - out.r[i]));
    between ("Mono: left minus right, dB", db (diff), -400.0, -100.0);

    {
        // Both cuts at their outer ends are out of the way: a pure delay is left on the right.
        Subject v ("filter.bass-chorus");
        const Response wet (v.set ("layout", 1).set ("depth", 0.0).set ("effect", 100.0).set ("lowCut", 20.0).set ("highCut", 20000.0), true);
        double worst = 0.0; for (double f = 20.0; f < 20000.0; f *= 1.1) worst = std::max (worst, std::abs (wet.gainDb (f)));
        between ("both cuts at their outer ends: off a flat response by, dB", worst, 0.0, 0.02);
        near ("High Cut a hair below its end is a filter, dB at 19 kHz", Response (v.set ("highCut", 19000.0), true).gainDb (19000.0), -3.0, 0.5);
    }

    // The fundamental holds still under the default low cut, even with everything else up.
    const auto sway = [&] (double lowCut)
    {
        const Signal s = u.set ("lowCut", lowCut).settle().run (sine (240000, kFs, 50.0, 0.2)).l;
        double lo = 1.0e9, hi = 0.0;
        for (int at = 9600; at + 1920 <= (int) s.size(); at += 960) { const double a = amplitude (s, at, 1920, kFs, 50.0); lo = std::min (lo, a); hi = std::max (hi, a); }
        return std::max (std::abs (db (lo / 0.2)), std::abs (db (hi / 0.2)));
    };
    between ("50 Hz over the cycle, Low Cut 180: largest change, dB", sway (180.0), 0.0, 0.7);
    between ("50 Hz over the cycle, Low Cut off: largest change, dB", sway (20.0), 5.0, 40.0);
    // Cuts act on the wet path only, 12 dB per octave.
    u.set ("layout", 1).set ("depth", 0.0).set ("lowCut", 200.0).set ("highCut", 2000.0);
    const Response wet (u, true);
    near ("wet at the low cut, dB", wet.gainDb (200.0), -3.0, 0.2);
    near ("wet two octaves below it, dB", wet.gainDb (50.0), -24.1, 0.3);
    near ("wet at the high cut, dB", wet.gainDb (2000.0), -3.0, 0.2);
    near ("wet two octaves above it, dB", wet.gainDb (8000.0), -24.1, 0.5);
    near ("cuts off: 30 Hz, dB", Response (u.set ("lowCut", 20.0).set ("highCut", 20000.0), true).gainDb (30.0), 0.0, 0.01);
    {
        // Dry Bass shapes the untouched half alone, Treble both; at 0 dB neither is there.
        Subject v ("filter.bass-chorus"); v.set ("layout", 1).set ("depth", 0.0).set ("lowCut", 20.0).set ("highCut", 20000.0).set ("dryBass", 12.0);
        near ("Dry Bass +12: dry side at 40 Hz, dB", Response (v).gainDb (40.0), 12.0, 0.5); near ("  delayed side at 40 Hz, dB", Response (v, true).gainDb (40.0), Response (v, true).gainDb (1000.0), 0.05);
        v.set ("dryBass", 0.0).set ("treble", -12.0); near ("Treble -12: dry side at 10 kHz, dB", Response (v).gainDb (10000.0), -12.0, 0.6); near ("  delayed side against 100 Hz, dB", Response (v, true).gainDb (10000.0) - Response (v, true).gainDb (100.0), -12.0, 0.6);
        // Five strings in mono: the lowest one keeps its level however Treble and Dry Bass stand in the middle.
        Subject b ("filter.bass-chorus"); b.set ("layout", 0); const Signal s = b.settle().run (sine (240000, kFs, 30.87, 0.2)).l; double lo = 1.0e9, hi = 0.0; for (int at = 9600; at + 4800 <= (int) s.size(); at += 2400) { const double a = amplitude (s, at, 4800, kFs, 30.87); lo = std::min (lo, a); hi = std::max (hi, a); }
        between ("B0 in mono over the cycle: largest change, dB", std::max (std::abs (db (lo / 0.2)), std::abs (db (hi / 0.2))), 0.0, 0.3);
    }
}

void flanger()
{
    std::puts ("--- filter.bass-flanger");
    Subject u ("filter.bass-flanger");
    u.set ("direct", 0.0).set ("effect", 100.0).set ("resonance", 0.0).set ("lowCut", 20.0).set ("highDamp", 0.0).set ("depth", 100.0).set ("rate", 0.5).set ("separation", 0.0);
    const auto d = delays (u.settle().run (sine (288000, kFs, 100.0, 0.2)).l, 100.0);
    share ("shortest delay, Depth 100, ms", lowest (d), 0.5, 4.0);
    share ("longest delay, Depth 100, ms", highest (d), 6.5, 4.0);
    for (double rate : { 0.0625, 10.0 })
    {
        // A flat 400 Hz tone; only the movement counts here, so whole turns do not matter.
        const int n = (int) (kFs * std::max (2.0, 2.3 / rate));
        const auto t = delays (u.set ("rate", rate).settle().run (sine (n, kFs, 400.0, 0.2)).l, 400.0, rate > 1.0 ? 5.0 : 10.0);
        share (rate < 1.0 ? "slowest cycle, s" : "fastest cycle, s", 1.0 / cycles (t, 0.5 * (lowest (t) + highest (t))), 1.0 / rate, 1.0);
    }

    // Standing still at both ends of the range.
    u.set ("direct", 100.0).set ("depth", 0.0).set ("rate", 0.25);
    for (double manual : { 0.0, 100.0 })
    {
        const double ms = manual == 0.0 ? 0.5 : 6.5, want = manual == 0.0 ? 1000.0 : 77.0;
        const Response r (u.set ("manual", manual));
        double low = 1.0e9, at = 0.0;
        for (double f = want * 0.6; f < want * 1.5; f *= 1.001) if (const double g = r.gainDb (f); g < low) { low = g; at = f; }
        share ("first notch at " + std::to_string (ms).substr (0, 3) + " ms, Hz", at, want, 3.0);
        between ("  its depth, dB", low, -200.0, -30.0);
        near ("  peak an octave above, dB", r.gainDb (1000.0 / ms), 6.02, 0.2);
    }
    for (double fs : { 44100.0, 96000.0, 192000.0 })
    {
        Subject other ("filter.bass-flanger", fs);
        const Response r (other.set ("resonance", 0.0).set ("lowCut", 20.0).set ("effect", 100.0).set ("depth", 0.0).set ("manual", 100.0));
        double low = 1.0e9, at = 0.0;
        for (double f = 60.0; f < 100.0; f *= 1.001) if (const double g = r.gainDb (f); g < low) { low = g; at = f; }
        share ("first notch at 6.5 ms, " + std::to_string ((int) fs) + ", Hz", at, 77.0, 3.0);
    }
    // Feedback: height of the comb of the delayed path alone, and where its peaks stand.
    u.set ("direct", 0.0).set ("manual", 50.0).set ("resonance", 100.0);
    const double spacing = 1000.0 / std::sqrt (0.5 * 6.5);
    const Response normal (u), turbo (u.set ("turbo", 1));
    near ("Resonance 100: on the multiples of 1 / delay against between them, dB", normal.gainDb (spacing) - normal.gainDb (1.5 * spacing), db (1.7 / 0.3), 0.3);
    near ("Turbo: between them against on them, dB", turbo.gainDb (1.5 * spacing) - turbo.gainDb (2.0 * spacing), db (1.92 / 0.08), 0.5);
    u.set ("turbo", 0);
    // The whole loop against its formula: delay, then the two damping shelves, then back in.
    const auto shelf = [] (double u, double gainDb)     // low shelf; a high shelf is the mirrored one, turned the other way
    {
        const double a = std::pow (10.0, gainDb / 40.0), r = std::sqrt (a) * u / 0.7071;
        return a * Complex (a - u * u, r) / Complex (1.0 - a * u * u, r);
    };
    const auto against = [&] (const std::string& name, double ms, double lowDb, double highDb)
    {
        const Response r (u);
        double most = 0.0, plain = 0.0;
        for (double f = 60.0; f < 5000.0; f *= 1.01)
        {
            const Complex late = std::polar (1.0, -2.0 * kPi * f * 0.001 * ms), damp = shelf (f / 300.0, lowDb) * std::conj (shelf (2500.0 / f, highDb));
            const double want = db (std::abs (late / (1.0 - 0.7 * damp * late)) * std::sqrt (1.0 - 0.49));
            most = std::max (most, std::abs (r.gainDb (f) - want));
            plain = std::max (plain, std::abs (r.gainDb (f) - db (std::abs (late / (1.0 - 0.7 * late)) * std::sqrt (1.0 - 0.49))));
        }
        between (name + " against the formula, 60 Hz to 5 kHz, worst dB", most, 0.0, 0.25);
        if (lowDb + highDb != 0.0) between ("  and against a loop without damping, dB", plain, 4.0, 30.0);
    };
    against ("no damping", 1000.0 / spacing, 0.0, 0.0);
    u.set ("highDamp", -100.0);
    against ("High Damp -100", 1000.0 / spacing, 0.0, -18.0);
    u.set ("highDamp", 0.0).set ("lowDamp", -100.0).set ("manual", 100.0);
    against ("Low Damp -100 at 6.5 ms", 6.5, -18.0, 0.0);

    // Phase between the sides, from the logarithm of the delay, which is what the wave moves.
    u.set ("lowDamp", 0.0).set ("resonance", 0.0).set ("depth", 100.0).set ("rate", 0.5).set ("wave", 1).set ("manual", 50.0);
    for (double apart : { 90.0, 180.0 })
    {
        const Pair out = u.set ("separation", apart).settle().run (sine (432000, kFs, 100.0, 0.2));
        const auto bend = [] (double ms) { return std::log (ms); };
        double turn = phaseOf (delays (out.r, 100.0), 0.5, bend) - phaseOf (delays (out.l, 100.0), 0.5, bend);
        turn -= 360.0 * std::floor (turn / 360.0);
        near ("Separation " + std::to_string ((int) apart) + ": phase between the sides, degrees", turn, apart, 2.0);
    }
    // Triangle and sine: time spent in the outer tenths of the range.
    u.set ("separation", 0.0);
    const auto outer = [&] (int wave)
    {
        const auto t = delays (u.set ("wave", wave).settle().run (sine (288000, kFs, 100.0, 0.2)).l, 100.0);
        int n = 0; for (double x : t) { const double p = std::log (x / 0.5) / std::log (13.0); if (p < 0.1 || p > 0.9) ++n; }
        return 100.0 * n / (double) t.size();
    };
    near ("Triangle: time in the outer tenths, %", outer (0), 20.0, 2.5);
    near ("Sine: time in the outer tenths, %", outer (1), 41.0, 3.0);
    // Steps: the delay rests between eight moves a second.
    u.set ("wave", 0).set ("step", 8.0).set ("rate", 0.25);
    const auto s = delays (u.settle().run (sine (240000, kFs, 100.0, 0.2)).l, 100.0);
    int resting = 0, moves = 0; bool moving = false;
    for (size_t i = 5; i < s.size(); ++i)
    {
        const bool now = std::abs (s[i] - s[i - 5]) > 0.004 * s[i];
        if (! now) ++resting; else if (! moving) ++moves;
        moving = now;
    }
    near ("Step Rate 8: moves per second", moves / (0.002 * (double) s.size()), 8.0, 0.6);
    between ("  time at rest, %", 100.0 * resting / (double) s.size(), 60.0, 95.0);
}
} // namespace

int main()
{
    chorus(); flanger();
    std::puts ("--- contract");
    contract ("filter.bass-chorus"); contract ("filter.bass-flanger");
    return finish();
}
