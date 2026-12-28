// utility.touch-split, utility.pedal-voice, utility.exit-eq
#include "UtilityTestTools.h"

using namespace utilitytest;

namespace
{
constexpr double fs = 48000.0;
constexpr int second = 48000;

// --- touch split --------------------------------------------------------------
// The gain is read from a constant on the side that does not steer the detector.
// It sits far below the threshold, on the right; the steering tone is on the left.
constexpr float kProbe = 1.0e-4f;

struct Lane
{
    Unit u { "utility.touch-split" };
    Lane (double threshold, double attack, double decay, int pass) { u.set ("threshold", threshold).set ("attack", attack).set ("decay", decay).set ("pass", pass).settle(); }
    Signal gain (const Signal& steering)
    {
        auto out = u.run (steering, constant ((int) steering.size(), kProbe)).r;
        for (auto& v : out) v /= kProbe;
        return out;
    }
};

int firstBelow (const Signal& s, int from, double v) { for (size_t i = (size_t) from; i < s.size(); ++i) if (s[i] < v) return (int) i; return -1; }
int firstAbove (const Signal& s, int from, double v) { for (size_t i = (size_t) from; i < s.size(); ++i) if (s[i] > v) return (int) i; return -1; }

void touchSplit()
{
    std::printf ("\nutility.touch-split\n");
    {
        Signal in = noise (4 * second, 1.0, 21), other = noise (4 * second, 1.0, 22);
        for (size_t i = 0; i < in.size(); ++i) { const float g = (float) fromDb ((i / 9600) % 2 ? -45.0 : -8.0); in[i] *= g; other[i] *= g; }
        Lane loud (-24, 50, 200, 0), soft (-24, 50, 200, 1);
        auto a = loud.u.run (in, other), b = soft.u.run (in, other);
        double most = 0.0, least = 1.0;
        for (size_t i = 0; i < in.size(); ++i)
        {
            if (std::abs (in[i]) > 0.001f) { most = std::max (most, (double) a.l[i] / in[i]); least = std::min (least, (double) a.l[i] / in[i]); }
            a.l[i] += b.l[i]; a.r[i] += b.r[i];
        }
        between ("Loud plus Soft minus input, dBFS", std::max (apart (a.l, in), apart (a.r, other)), -400, -120);
        between ("  and Loud did open meanwhile", most, 0.999, 1.001);
        between ("  and close", least, -0.001, 0.2);
    }
    {
        Signal in = sine (3 * second, fs, 1000.0, 1.0);
        const int up = second, down = 2 * second;
        for (int i = 0; i < (int) in.size(); ++i) in[(size_t) i] *= (float) fromDb (i >= up && i < down ? -10.0 : -40.0);
        Lane lane (-24, 50, 200, 0);
        const Signal g = lane.gain (in);
        near ("loud after the step, half way after ms", (firstAbove (g, up, 0.5) - up) / 48.0, 25.0, 1.0);
        near ("  all the way after ms", (firstAbove (g, up, 0.99999) - up) / 48.0, 50.0, 1.0);
        near ("soft again, starts back after ms", (firstBelow (g, down, 0.9999) - down) / 48.0, 78.7, 2.0);
        near ("  back after another ms", (firstBelow (g, down, 1.0e-5) - firstBelow (g, down, 0.9999)) / 48.0, 200.0, 2.0);
        Lane other (-24, 50, 200, 1);
        const Signal h = other.gain (in);
        between ("Soft is shut while loud", h[(size_t) (down - 100)], 0, 1.0e-6);
        near ("  and open before", h[(size_t) (up - 100)], 1.0, 1.0e-6);
    }
    {
        // Fading by 4 dB per second: slow against the 30 ms of the detector.
        Signal in = sine (3 * second, fs, 1000.0, 1.0);
        const auto at = [] (int i) { return -20.0 - 4.0 * i / fs; };
        for (int i = 0; i < (int) in.size(); ++i) in[(size_t) i] *= (float) fromDb (at (i));
        Lane lane (-24, 1, 1, 0);
        near ("fading down: lets go at, dBFS", at (firstBelow (lane.gain (in), second / 2, 0.5)), -27.0, 0.3);
        Signal back (in.rbegin(), in.rend());
        Lane again (-24, 1, 1, 0);
        const int n = (int) in.size();
        near ("fading up: takes over at, dBFS", at (n - 1 - firstAbove (again.gain (back), 0, 0.5)), -24.0, 0.3);
    }
    for (double hz : { 31.0, 41.2, 82.4 })
    {
        Lane lane (-24, 1, 1, 0);
        const Signal g = lane.gain (sine (2 * second, fs, hz, fromDb (-23.0)));
        int turns = 0; bool open = false;
        for (float v : g) if ((v > 0.5f) != open) { open = ! open; ++turns; }
        near (std::to_string ((int) hz) + " Hz, 1 dB above the threshold: transitions in 2 s", turns, 1, 0);
    }
    for (int pass = 0; pass < 2; ++pass)
    {
        Signal in = sine (2 * second, fs, 1000.0, fromDb (-25.5));
        Lane below (-24, 1, 1, pass);
        near (std::string (pass ? "Soft" : "Loud") + ", 1.5 dB below the threshold from below", below.gain (in)[in.size() - 1], pass, 1.0e-6);
        for (int i = 0; i < second / 2; ++i) in[(size_t) i] *= 4.0f;
        Lane above (-24, 1, 1, pass);
        near ("  and from above", above.gain (in)[in.size() - 1], 1 - pass, 1.0e-6);
    }
}

// --- vowels ---------------------------------------------------------------------
struct Vowel { double hz[5], db[5], width[5]; };
// A, E, I, O, U, typed in again from the published table.
const Vowel kTenor[5] {
    { { 650, 1080, 2650, 2900, 3250 }, { 0, -6, -7, -8, -22 }, { 80, 90, 120, 130, 140 } },
    { { 400, 1700, 2600, 3200, 3580 }, { 0, -14, -12, -14, -20 }, { 70, 80, 100, 120, 120 } },
    { { 290, 1870, 2800, 3250, 3540 }, { 0, -15, -18, -20, -30 }, { 40, 90, 100, 120, 120 } },
    { { 400, 800, 2600, 2800, 3000 }, { 0, -10, -12, -12, -26 }, { 70, 80, 100, 130, 135 } },
    { { 350, 600, 2700, 2900, 3300 }, { 0, -20, -17, -14, -26 }, { 40, 60, 100, 120, 120 } } };
const Vowel kBass[5] {
    { { 600, 1040, 2250, 2450, 2750 }, { 0, -7, -9, -9, -20 }, { 60, 70, 110, 120, 130 } },
    { { 400, 1620, 2400, 2800, 3100 }, { 0, -12, -9, -12, -18 }, { 40, 80, 100, 120, 120 } },
    { { 250, 1750, 2600, 3050, 3340 }, { 0, -30, -16, -22, -28 }, { 60, 90, 100, 120, 120 } },
    { { 400, 750, 2400, 2600, 2900 }, { 0, -11, -21, -20, -40 }, { 40, 80, 100, 120, 120 } },
    { { 350, 600, 2400, 2675, 2950 }, { 0, -20, -32, -28, -36 }, { 40, 80, 100, 120, 120 } } };
const double kMakeUp[2][5] { { 12.3, 10.4, 5.6, 10.4, 9.5 }, { 11.9, 8.2, 8.1, 8.2, 9.4 } };

// Five analogue band-passes after the bilinear transform, summed with alternating signs.
double vowelDb (const Vowel& v, double f, double wide)
{
    Complex sum = 0.0;
    for (int k = 0; k < 5; ++k)
    {
        const Complex s (0.0, std::tan (kPi * f / fs) / std::tan (kPi * v.hz[k] / fs));
        const double q = v.hz[k] / (wide * v.width[k]);
        sum += (k % 2 ? -1.0 : 1.0) * fromDb (v.db[k]) * (s / q) / (s * s + s / q + 1.0);
    }
    return db (std::abs (sum));
}

double response (Unit& u, double hz) // dB against the input
{
    u.settle();
    return level (u.run (sine (second, fs, hz, 0.25)).l, second / 2, second / 2, fs, hz) - db (0.25);
}
double highest (Unit& u, double from, double to) // the frequency between them that comes out loudest
{
    double best = -1.0e9, at = 0.0;
    for (double hz = from; hz <= to; hz *= 1.002) { const double v = response (u, hz); if (v > best) { best = v; at = hz; } }
    return at;
}

void pedalVoice()
{
    std::printf ("\nutility.pedal-voice\n");
    Unit u ("utility.pedal-voice");
    const double hz[7] { 120, 350, 650, 1080, 1700, 2650, 5000 };
    const double table[3][7] { { -21.49, -0.03, -18.14, -23.43, -27.51, -21.17, -39.11 }, { -24.82, -9.58, -7.55, -23.88, -27.25, -13.81, -36.22 }, { -28.36, -16.18, -0.08, -6.06, -44.4, -7.76, -34.34 } };
    const double makeUp[3] { 9.4, 10.65, 11.9 }; // tenor U, half way in dB, tenor A
    for (int p = 0; p < 3; ++p)
    {
        u.set ("pedal", 50.0 * p);
        double strong = 0.0, weak = 0.0;
        for (int i = 0; i < 7; ++i)
        {
            const double error = std::abs (response (u, hz[i]) - makeUp[p] - table[p][i]);
            (table[p][i] > -30.0 ? strong : weak) = std::max (table[p][i] > -30.0 ? strong : weak, error);
        }
        between ("pedal " + std::to_string (50 * p) + ", U to A: error above -30 dB, in dB", strong, 0, 0.25);
        between ("  below -30 dB", weak, 0, 1.5);
    }
    {
        // All ten vowels and both ends of Focus against the sum of five band-passes.
        double worst = 0.0;
        for (int voice = 0; voice < 2; ++voice) for (int v = 0; v < 5; ++v) for (double focus : { 0.0, 50.0, 100.0 })
        {
            u.set ("voice", voice).set ("from", v).set ("pedal", 0).set ("focus", focus);
            const Vowel& t = (voice ? kTenor : kBass)[v];
            for (double f : { 100.0, 300.0, 500.0, 900.0, 2500.0, 4000.0 })
                worst = std::max (worst, std::abs (response (u, f) - kMakeUp[voice][v] - vowelDb (t, f, 4.0 * std::pow (0.5, focus / 50.0))));
        }
        between ("ten vowels, three settings of Focus, six frequencies: error in dB", worst, 0, 0.25);
    }
    u.set ("voice", 1).set ("focus", 50).set ("from", 4).set ("to", 0);
    double first[3] {};
    for (auto [p, want, i] : { std::tuple { 0.0, 350.0, 0 }, { 50.0, 477.0, 1 }, { 100.0, 650.0, 2 } })
    {
        u.set ("pedal", p);
        first[i] = highest (u, want * 0.85, want * 1.12);
        near ("first formant at pedal " + std::to_string ((int) p) + ", Hz", first[i], want, 0.015 * want);
    }
    u.set ("pedal", 0).set ("from", 2);
    const double i = highest (u, 200.0, 420.0);
    near ("first formant of I, Hz", i, 290.0, 0.015 * 290.0);
    yes ("  I below U below A", i < first[0] && first[0] < first[2]);

    {
        // Noise with equal power per octave from 80 Hz to 6 kHz, falling by 6 dB per
        // octave above 400 Hz, as a sum of 400 sines.
        const int n = 2 * second, sines = 400;
        std::vector<double> sum ((size_t) n, 0.0);
        const Signal turn = noise (sines, kPi, 23);
        for (int k = 0; k < sines; ++k)
        {
            const double f = 80.0 * std::pow (6000.0 / 80.0, (k + 0.5) / sines), amp = 0.01 / std::sqrt (1.0 + f * f / 160000.0), w = 2.0 * kPi * f / fs;
            for (int s = 0; s < n; ++s) sum[(size_t) s] += amp * std::sin (w * s + turn[(size_t) k]);
        }
        Signal in ((size_t) n);
        for (size_t s = 0; s < in.size(); ++s) in[s] = (float) sum[s];
        double low = 1.0e9, high = -1.0e9;
        for (int voice = 0; voice < 2; ++voice) for (int v = 0; v < 5; ++v)
        {
            u.set ("voice", voice).set ("from", v).set ("pedal", 0).settle();
            const double got = db (rms (u.run (in).l, second / 2, n - second / 2) / rms (in, second / 2, n - second / 2));
            low = std::min (low, got); high = std::max (high, got);
        }
        between ("loudness of the ten vowels against bypass, lowest, dB", low, -1, 1);
        between ("  highest, dB", high, -1, 1);
    }
    u.set ("voice", 1).set ("from", 4).set ("to", 0).set ("pedal", 0).settle();
    {
        Take t (u, sine (second, fs, 200.0, 0.5));
        t.play (second / 2);
        for (int k = 1; k <= 100; ++k) { u.set ("pedal", k); t.play (48); }
        t.rest();
        const double w = 2.0 * kPi * 200.0 / fs;
        between ("pedal down in 100 ms on a 200 Hz tone: largest corner", corner (t.l, 4800, second - 4800), 0, 0.01 + w * w);
        double beyond = 0.0;
        for (int s = 4800; s + 240 < second; s += 60)
        {
            // Largest step against the steepest slope of a sine of the same height.
            double step = 0.0;
            for (int k = s; k < s + 240; ++k) step = std::max (step, (double) std::abs (t.l[(size_t) k + 1] - t.l[(size_t) k]));
            beyond = std::max (beyond, step - w * peak (t.l, s, 240));
        }
        between ("  steps beyond the tone's own slope, share of the peak", beyond / peak (t.l, 4800), -1, 0.01);
    }
    {
        Take t (u, sine (second, fs, 200.0, 0.5));
        t.play (second / 4);
        for (auto [id, v] : { std::pair { "from", 2.0 }, { "to", 3.0 }, { "voice", 0.0 }, { "focus", 100.0 }, { "focus", 0.0 }, { "mix", 30.0 } }) { u.set (id, v); t.play (4800); }
        between ("every other control moved while playing: largest corner", corner (t.l, 4800, t.at - 4800), 0, 0.01);
        const Signal in = noise (second / 4, 0.5, 24);
        u.set ("mix", 0).settle();
        between ("Mix 0: output minus input, dBFS", apart (u.run (in).l, in), -400, -120);
    }
}

// --- exit EQ ------------------------------------------------------------------------
// Second-order shelves and bell as analogue functions of s = j tan (pi f / fs) / tan (pi f0 / fs).
Complex shelfAt (double f, double corner, double gainDb, bool high)
{
    const double a = std::pow (10.0, gainDb / 40.0), root = std::sqrt (a) / std::sqrt (0.5);
    const Complex s (0.0, std::tan (kPi * f / fs) / std::tan (kPi * corner / fs));
    return high ? a * (a * s * s + root * s + 1.0) / (s * s + root * s + a) : a * (s * s + root * s + a) / (a * s * s + root * s + 1.0);
}
Complex bellAt (double f, double centre, double q, double gainDb)
{
    const double a = std::pow (10.0, gainDb / 40.0);
    const Complex s (0.0, std::tan (kPi * f / fs) / std::tan (kPi * centre / fs));
    return (s * s + s * a / q + 1.0) / (s * s + s / (a * q) + 1.0);
}

void exitEq()
{
    std::printf ("\nutility.exit-eq\n");
    Unit u ("utility.exit-eq");
    const auto worst = [&] (std::initializer_list<std::pair<double, double>> table)
    {
        double w = 0.0;
        for (const auto& [f, want] : table) w = std::max (w, std::abs (response (u, f) - want));
        return w;
    };
    u.set ("low", 12);
    between ("Low +12, 5 frequencies, error in dB", worst ({ { 20, 11.99 }, { 60, 11.22 }, { 125, 6.0 }, { 250, 0.9 }, { 1000, 0.0 } }), 0, 0.1);
    u.set ("low", 0).set ("high", 12);
    between ("High +12, 5 frequencies, error in dB", worst ({ { 1000, 0.06 }, { 2000, 0.84 }, { 4000, 6.0 }, { 8000, 11.31 }, { 16000, 11.99 } }), 0, 0.1);
    u.set ("high", 0).set ("mid", 12);
    between ("Mid +12 at 800 Hz, Q 1, 5 frequencies, error in dB", worst ({ { 200, 1.0 }, { 400, 3.96 }, { 800, 12.0 }, { 1600, 3.94 }, { 3200, 0.98 } }), 0, 0.1);
    {
        double error = 0.0, mirror = 0.0;
        for (auto [low, mid, high, centre, q] : { std::tuple { 7.0, -9.0, 5.0, 300.0, 4.0 }, { -20.0, 20.0, -20.0, 2500.0, 0.5 }, { 20.0, 15.0, 20.0, 10000.0, 16.0 } })
            for (double f : { 40.0, 125.0, 300.0, 700.0, 2500.0, 5000.0, 10000.0, 15000.0 })
            {
                u.set ("low", low).set ("mid", mid).set ("high", high).set ("midFreq", centre).set ("midQ", q);
                const double got = response (u, f);
                error = std::max (error, std::abs (got - db (std::abs (shelfAt (f, 125.0, low, false) * shelfAt (f, 4000.0, high, true) * bellAt (f, centre, q, mid)))));
                u.set ("low", -low).set ("mid", -mid).set ("high", -high);
                mirror = std::max (mirror, std::abs (got + response (u, f)));
            }
        between ("three mixed settings against the solved functions, error in dB", error, 0, 0.05);
        between ("  the same with all signs turned: sum of both, dB", mirror, 0, 0.05);
    }
    const Signal a = noise (second / 2, 0.5, 25), b = noise (second / 2, 0.5, 26);
    {
        Unit fresh ("utility.exit-eq");
        const auto out = fresh.run (a, b);
        between ("defaults: output minus input, dBFS", std::max (apart (out.l, a), apart (out.r, b)), -400, -120);
    }
    for (double hz : { 100.0, 1000.0 })
    {
        // Sharp turns of all dials while a tone plays, from one end to the other.
        Unit x ("utility.exit-eq");
        Take t (x, sine (2 * second, fs, hz, 0.1));
        t.play (4800);
        for (double g : { 20.0, -20.0, 20.0, 0.0 })
        {
            for (const char* id : { "low", "mid", "high" }) x.set (id, g);
            t.play (4800);
            for (double f : { 20.0, 10000.0, 800.0 }) { x.set ("midFreq", f); t.play (4800); }
        }
        t.rest();
        const double w = 2.0 * kPi * hz / fs;
        between ("all bands from end to end on a tone of " + std::to_string ((int) hz) + " Hz: corner beyond the tone's", corner (t.l, 100) - w * w, -1, 0.01);
        between ("  loudest sample, dBFS", db (peak (t.l)), -40, 40);
    }
    {
        // 60 dB of decay against tailSeconds(), at the sharpest setting there is.
        u.set ("low", 0).set ("high", 0).set ("mid", 20).set ("midFreq", 100).set ("midQ", 16).settle();
        const double tail = u.fx().tailSeconds();
        Signal s = sine ((int) (4.0 * fs), fs, 100.0, 0.1);
        for (size_t i = 2 * second; i < s.size(); ++i) s[i] = 0.0f;
        const auto out = u.run (s);
        const double before = peak (out.l, 2 * second - 4800, 4800);
        int last = 0;
        for (size_t i = 2 * second; i < s.size(); ++i) if (std::abs (out.l[i]) > 0.001 * before) last = (int) i - 2 * second;
        near ("tail of the sharpest boost at 100 Hz, measured, s", last / fs, tail, 0.1 * tail);
    }
}

void tails()
{
    std::printf ("\ntails\n");
    for (auto [voice, focus] : { std::pair { 0.0, 0.0 }, { 1.0, 50.0 }, { 0.0, 100.0 }, { 1.0, 100.0 } })
    {
        Unit u ("utility.pedal-voice");
        u.set ("voice", voice).set ("focus", focus).set ("pedal", 0);
        tail ("vowel U, " + std::string (voice > 0 ? "Tenor" : "Bass") + ", Focus " + std::to_string ((int) focus), u);
    }
    struct Dials { double low, mid, high, hz, q; };
    for (const Dials& d : { Dials { 20, 0, 0, 800, 1 }, { -20, 0, 0, 800, 1 }, { 0, 0, 20, 800, 1 }, { 0, 0, -20, 800, 1 },
                            { 0, 20, 0, 20, 0.5 }, { 0, -20, 0, 20, 0.5 }, { 0, -20, 0, 100, 16 }, { 0, -20, 0, 100, 1.6 }, { 0, 20, 0, 50, 4 }, { 20, -20, 20, 60, 0.5 } })
    {
        Unit u ("utility.exit-eq");
        u.set ("low", d.low).set ("mid", d.mid).set ("high", d.high).set ("midFreq", d.hz).set ("midQ", d.q);
        char name[96]; std::snprintf (name, sizeof name, "Low %g, Mid %g at %g Hz Q %g, High %g", d.low, d.mid, d.hz, d.q, d.high);
        tail (name, u, 3.0, 2.0, d.hz);
    }
}

void speed()
{
    std::printf ("\nprocessor time at 48 kHz\n");
    const Signal a = noise (second, 0.3, 27), b = noise (second, 0.3, 28);
    { Unit u ("utility.touch-split"); between ("utility.touch-split, % of a core", cpuPercent (u, a, b), 0, 2); }
    { Unit u ("utility.pedal-voice"); between ("utility.pedal-voice, % of a core", cpuPercent (u, a, b), 0, 2); }
    { Unit u ("utility.exit-eq"); u.set ("low", 6).set ("mid", 6).set ("high", 6).settle(); between ("utility.exit-eq, % of a core", cpuPercent (u, a, b), 0, 2); }
}
} // namespace

int main()
{
    touchSplit();
    pedalVoice();
    exitEq();
    tails();
    speed();
    return finish();
}
