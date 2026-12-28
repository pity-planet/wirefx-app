// The digital choruses and the studio vibrato: delays, sweeps, voices and filters,
// against the dials and against formulas.
#include "ModulationTestTools.h"

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;

// Delay over time of a voice heard alone, in milliseconds, one value per millisecond.
std::vector<double> sweep (Unit& u, double hz, double seconds, double about, bool right = false, double from = 0.1)
{
    u.settle();
    const Stereo y = u.run (sine ((int) ((from + seconds) * kRate), kRate, hz, 0.1));
    std::vector<double> d = delays (follow (right ? y.r : y.l, kRate, hz, 1, 48, (int) (from * kRate)), hz, 0.0, 0.001 * about);
    for (double& v : d) v *= 1000.0;
    return d;
}
// A pulse at `at` seconds, and where the block's answers to it lie: milliseconds and size.
struct Echo { double ms, size; };
std::vector<Echo> echoes (const Signal& y, int from, double threshold)
{
    std::vector<Echo> e;
    for (int i = from; i < (int) y.size();)
    {
        if (std::abs (y[(size_t) i]) < threshold) { ++i; continue; }
        // One answer: everything until eight quiet samples in a row.
        double sum = 0.0, moment = 0.0; int quiet = 0, k = std::max (from, i - 3);
        for (; k < (int) y.size() && quiet < 8; ++k) { const double v = y[(size_t) k]; sum += v; moment += v * (k - from); quiet = std::abs (v) < threshold ? quiet + 1 : 0; }
        e.push_back ({ 1000.0 * moment / sum / kRate, sum });
        i = k;
    }
    return e;
}
std::vector<Echo> pulse (Unit& u, double at, bool right = false, double threshold = 0.005)
{
    u.settle();
    const int from = (int) std::lround (at * kRate);
    Signal s ((size_t) from + 4800); s[(size_t) from] = 0.5f;
    const Stereo y = u.run (s);
    auto e = echoes (right ? y.r : y.l, from, threshold);
    for (auto& v : e) v.size /= 0.5;
    return e;
}
double level (Unit& u, double hz, bool right = false) { return db (std::abs (response (u, hz, 0.01, 0.1, right))); }

void studio()
{
    std::printf ("--- studio-chorus\n");
    for (auto [hz, depth] : { std::pair (0.8, 45.0), std::pair (5.0, 100.0), std::pair (0.25, 80.0) })
    {
        Unit u ("studio-chorus");
        u.set ("mode", 0).set ("direct", 0).set ("level", 0).set ("rate", hz).set ("depth", depth).set ("predelay", 6);
        const double width = 7.0 * depth / 100.0 / (1.0 + hz / 1.2);
        const auto s = swing (sweep (u, 500.0, 20.5 / hz * (hz < 0.5 ? 0.25 : 1.0), 6.0 + 0.7 * width), 0.001); // a delay is known up to 2 ms
        within (text ("Rate %.2f, Hz", hz), s.hz, hz, 0.5);
        within (text ("Rate %.2f, Depth %.0f: whole sweep, ms", hz, depth), s.high - s.low, width, 1.5);
        near (text ("Rate %.2f: shortest delay is the pre-delay, ms", hz), s.low, 6.0, 0.02);
        between (text ("Rate %.2f, Depth %.0f: detuning either way, cents", hz, depth), 1200.0 * std::log2 (1.0 + kPi * hz * 0.001 * (s.high - s.low)), 1.0, 45.0);
    }
    for (double ms : { 0.0, 4.0, 13.37, 40.0 })
    {
        Unit u ("studio-chorus");
        u.set ("mode", 0).set ("direct", 0).set ("level", 0).set ("depth", 0).set ("predelay", ms);
        const auto e = pulse (u, 0.01);
        near (text ("Depth 0: delay at Pre-delay %.2f, ms", ms), e.size() == 1 ? e[0].ms : -1.0, ms, 0.05);
        near (text ("and its size at Pre-delay %.2f", ms), e.at (0).size, 1.0, 0.01);
    }
    {
        // Triangle: straight up and down.
        Unit u ("studio-chorus");
        u.set ("mode", 0).set ("direct", 0).set ("level", 0).set ("rate", 1).set ("depth", 100).set ("wave", 0).set ("predelay", 0);
        const auto d = sweep (u, 500.0, 2.0, 2.0);
        const double w = 7.0 / (1.0 + 1.0 / 1.2); double worst = 0.0;
        for (size_t i = 0; i < d.size(); ++i) { const double t = 0.1 + 0.001 + 0.001 * (double) i, p = t - std::floor (t), tri = p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0); worst = std::max (worst, std::abs (d[i] - 0.5 * w * (1.0 + tri))); }
        between ("triangle: distance from the formula, ms", worst, 0.0, 0.03);
    }
    {
        Unit u ("studio-chorus");
        u.set ("level", 0).set ("mode", 1);
        double worst = 0.0; for (double hz : { 100.0, 1000.0, 10000.0 }) worst = std::max (worst, std::abs (level (u, hz)));
        between ("Direct / Effect: left output against the input, worst dB", worst, 0.0, 0.1);
        u.set ("effect", 0).settle();
        between ("Direct / Effect: no direct sound on the right, dB", db (peak (u.run (noise (4800, 0.5)).r)), -400.0, -100.0);
        u.set ("effect", 100).set ("mode", 0).settle();
        const Stereo m = u.run (noise (24000, 0.5));
        double apart = 0.0; for (size_t i = 0; i < m.l.size(); ++i) apart = std::max (apart, (double) std::abs (m.l[i] - m.r[i]));
        between ("Mono: left minus right, dB", db (apart), -400.0, -100.0);
        u.set ("mode", 2).set ("direct", 0).set ("rate", 1).set ("depth", 100);
        const auto l = sweep (u, 500.0, 2.0, 6.0), r = sweep (u, 500.0, 2.0, 6.0, true);
        double most = 0.0, least = 1.0e9; for (size_t i = 0; i < l.size(); ++i) { most = std::max (most, l[i] + r[i]); least = std::min (least, l[i] + r[i]); }
        between ("Stereo: the sides move against each other, change of their sum in ms", most - least, 0.0, 0.05);
    }
    {
        Unit u ("studio-chorus");
        u.set ("mode", 3).set ("direct", 0).set ("level", 0).set ("rate", 1).set ("rate2", 2.5).set ("depth2", 100).set ("predelay2", 9).set ("lowcut2", 300).set ("wave2", 0);
        within ("Dual: left at Rate, Hz", swing (sweep (u, 1000.0, 6.3, 5.0), 0.001).hz, 1.0, 1.0);
        const auto s = swing (sweep (u, 1000.0, 6.3, 10.0, true), 0.001);
        within ("Dual: right at Rate 2, Hz", s.hz, 2.5, 1.0);
        within ("Dual: right with Depth 2, ms", s.high - s.low, 7.0 / (1.0 + 2.5 / 1.2), 2.0);
        u.set ("depth", 0).set ("depth2", 0);
        near ("Dual: Low Cut 2 at 300 Hz takes 100 Hz down on the right only, dB", level (u, 100.0, true) - level (u, 100.0), -19.1, 1.0);
    }
    {
        Unit u ("studio-chorus");
        u.set ("mode", 0).set ("direct", 0).set ("level", 0).set ("depth", 0).set ("lowcut", 300);
        near ("Low Cut 300: wet level at 100 Hz, dB (specification -19)", level (u, 100.0), -19.1, 0.5);
        near ("Low Cut 300: at 3 kHz, dB", level (u, 3000.0), 0.0, 0.1);
        u.set ("lowcut", 20).set ("highcut", 1000);
        near ("High Cut 1000: at 4 kHz, dB", level (u, 4000.0), -24.1, 1.0);
        u.set ("highcut", 20000);
        near ("filters open: at 25 Hz, dB", level (u, 25.0), 0.0, 0.05);
        near ("filters open: at 15 kHz, dB", level (u, 15000.0), 0.0, 0.05);
        // The bass voicing of the source: the fundamental of a low note stands still.
        u.set ("lowcut", 400).set ("depth", 60).set ("direct", 100).settle();
        std::vector<double> g; for (const auto& v : follow (u.run (sine (96000, kRate, 60.0, 0.1)).l, kRate, 60.0, 2, 480, 9600).v) g.push_back (std::abs (v));
        between ("Low Cut 400: level of 60 Hz over the sweep, dB", db (*std::max_element (g.begin(), g.end()) / *std::min_element (g.begin(), g.end())), 0.0, 0.5);
    }
}

void sweet()
{
    std::printf ("--- sweet-chorus\n");
    Unit u ("sweet-chorus");
    u.set ("output", 0).set ("direct", 0).set ("level", 0).set ("effect", 100).set ("rate", 1).set ("depth", 100).set ("bell", 0).set ("sweet", 0);
    const auto two = pulse (u, 0.25);
    yes ("Sweetness 0: two voices", two.size() == 2);
    // A quarter of a turn in, one stands at its longest and one at its shortest delay.
    near ("they stand a whole sweep apart, ms", two.back().ms - two.front().ms, 7.0 / (1.0 + 1.0 / 1.2), 0.1);
    near ("the shorter one at the pre-delay, ms", two.front().ms, 5.0, 0.05);
    u.set ("sweet", 100);
    const auto four = pulse (u, 0.25);
    yes ("Sweetness 100: four voices", four.size() == 4);
    double a = 0.0, b = 0.0; for (const auto& e : two) a += e.size * e.size; for (const auto& e : four) b += e.size * e.size;
    near ("Sweetness 100 against 0: power of the voices, dB", 10.0 * std::log10 (b / a), 0.0, 0.5);
    u.set ("output", 1).set ("sweet", 0);
    yes ("Stereo: one main voice per side", pulse (u, 0.25).size() == 1 && pulse (u, 0.25, true).size() == 1);
    within ("Rate 1 Hz", swing (sweep (u, 500.0, 20.5, 7.0), 0.001).hz, 1.0, 0.5);
    u.set ("depth", 0);
    double shelf[2][3]; int k = 0;
    for (double bell : { 0.0, 100.0 }) { u.set ("bell", bell); int i = 0; for (double hz : { 500.0, 3000.0, 8000.0 }) shelf[k][i++] = level (u, hz); ++k; }
    near ("Bell 100 against 0 at 8 kHz, dB (specification 8)", shelf[1][2] - shelf[0][2], 8.0, 1.0);
    between ("Bell at 3 kHz, dB", shelf[1][1] - shelf[0][1], 0.5, 4.0);
    near ("Bell at 500 Hz, dB", shelf[1][0] - shelf[0][0], 0.0, 0.2);
    u.set ("direct", 100).set ("effect", 0).set ("bell", 100);
    near ("Bell leaves the direct sound alone: 8 kHz, dB", level (u, 8000.0), 0.0, 0.01);
}

void split()
{
    std::printf ("--- split-chorus\n");
    Unit u ("split-chorus");
    u.set ("direct", 0).set ("level", 0).set ("lowlevel", 100).set ("highlevel", 100).set ("lowdepth", 0).set ("highdepth", 0).set ("lowpre", 5).set ("highpre", 5);
    double worst = 0.0;
    for (double x : { 100.0, 500.0, 4000.0 }) for (double hz : { 40.0, 100.0, 350.0, 500.0, 700.0, 3000.0, 4000.0, 10000.0 }) { u.set ("xover", x); worst = std::max (worst, std::abs (level (u, hz))); }
    between ("both bands at rest: worst dB from flat", worst, 0.0, 0.5);
    u.set ("xover", 500).set ("highlevel", 0);
    near ("low band alone at the crossover, dB", level (u, 500.0), -6.02, 0.1);
    near ("low band alone two octaves above, dB (24 dB per octave)", level (u, 2000.0), -48.2, 0.8);
    u.set ("highlevel", 100).set ("lowlevel", 0);
    near ("high band alone two octaves below, dB", level (u, 125.0), -48.2, 0.8);
    u.set ("lowlevel", 100).set ("xover", 1000).set ("lowrate", 3).set ("highrate", 7).set ("lowdepth", 100).set ("highdepth", 100);
    within ("Crossover 1 kHz: 100 Hz moves at Low Rate, Hz", swing (sweep (u, 100.0, 4.0, 6.0), 0.001).hz, 3.0, 1.0);
    const auto s = swing (sweep (u, 5000.0, 4.0, 5.5), 0.001);
    within ("Crossover 1 kHz: 5 kHz moves at High Rate, Hz", s.hz, 7.0, 1.0);
    within ("High Depth 100 at 7 Hz: whole sweep, ms", s.high - s.low, 7.0 / (1.0 + 7.0 / 1.2), 2.0);
}

void voices()
{
    std::printf ("--- voices-chorus\n");
    for (int n : { 2, 3, 4 })
    {
        Unit u ("voices-chorus");
        u.set ("voices", n - 2).set ("mix", 100).set ("level", 0).set ("width", 0).set ("rate", 1).set ("depth", 100);
        std::vector<double> sums; bool right = true; double power = 0.0;
        for (double at : { 0.0, 0.09, 0.21, 0.38, 0.55, 0.71, 0.9 })
        {
            auto e = pulse (u, at + 0.01, false, 0.01);
            // Two that lie on top of each other count as one: move on a little.
            for (double more = 0.013; (int) e.size() < n && more < 0.05; more += 0.013) e = pulse (u, at + more, false, 0.01);
            right = right && (int) e.size() == n;
            double s = 0.0; power = 0.0; for (const auto& v : e) { s += v.ms; power += v.size * v.size; }
            sums.push_back (s);
        }
        yes (text ("%.0f voices in the wet path", n), right);
        const double most = *std::max_element (sums.begin(), sums.end()), least = *std::min_element (sums.begin(), sums.end());
        between (text ("%.0f voices: sum of their delays over the turn, change in percent", n), 100.0 * (most - least) / most, 0.0, 1.0);
        near (text ("%.0f voices: power, dB", n), 10.0 * std::log10 (power), 0.0, 0.3);
    }
    double dry[2], wet[2]; int k = 0;
    for (double shelf : { 0.0, 12.0 })
    {
        Unit u ("voices-chorus");
        u.set ("shelf", shelf).set ("mix", 30).set ("level", 0).set ("depth", 0);
        dry[k] = pulse (u, 0.01).front().size;
        u.set ("mix", 100).set ("voices", 0).set ("width", 100);
        wet[k++] = level (u, 10000.0);
    }
    near ("High Shelf 12: direct sound, dB", db (dry[1] / dry[0]), 0.0, 0.05);
    near ("High Shelf 12: chorus at 10 kHz, dB", wet[1] - wet[0], 12.0, 0.5);
    Unit u ("voices-chorus");
    u.set ("width", 0).settle();
    const Stereo m = u.run (noise (24000, 0.5));
    double apart = 0.0; for (size_t i = 0; i < m.l.size(); ++i) apart = std::max (apart, (double) std::abs (m.l[i] - m.r[i]));
    between ("Width 0: left minus right, dB", db (apart), -400.0, -100.0);
    u.set ("mix", 100).set ("voices", 0).set ("width", 100).set ("depth", 100).set ("rate", 1);
    yes ("Width 100, two voices: one per side", pulse (u, 0.1).size() == 1 && pulse (u, 0.1, true).size() == 1);
    within ("Rate 1 Hz", swing (sweep (u, 500.0, 20.5, 7.0), 0.001).hz, 1.0, 0.5);
}

// Pitch of a 1 kHz tone in cents, one value per millisecond.
std::vector<double> pitch (Unit& u, double seconds, double from, double carrier = 1000.0)
{
    u.settle();
    const Track t = follow (u.run (sine ((int) ((from + seconds) * kRate), kRate, carrier, 0.1)).l, kRate, carrier, 2, 48, (int) (from * kRate));
    std::vector<double> c;
    for (size_t i = 1; i < t.v.size(); ++i) c.push_back (1200.0 * std::log2 (1.0 + std::arg (t.v[i] / t.v[i - 1]) / (2.0 * kPi * t.step * carrier)));
    return c;
}

void vibrato()
{
    std::printf ("--- studio-vibrato\n");
    for (int wave : { 0, 1 })
        for (auto [hz, cents] : { std::pair (0.5, 100.0), std::pair (4.2, 20.0), std::pair (12.0, 50.0) })
        {
            Unit u ("studio-vibrato");
            u.set ("wave", wave).set ("rate", hz).set ("depth", cents);
            const auto c = pitch (u, std::min (20.5, 20.5 / hz * (hz < 1.0 ? 0.3 : 1.0)), hz < 1.0 ? 4.0 : 1.0);
            const auto s = swing (c, 0.001);
            const std::string name = (wave ? "sine, " : "triangle, ") + text ("%.1f Hz, Depth %.0f: ", hz, cents);
            within (name + "rate, Hz", s.hz, hz, 0.7);
            // Averaging over 2 ms rounds the tip of a fast triangle.
            within (name + "highest pitch, cents", s.high, cents, 5.0);
            within (name + "lowest pitch, cents", -s.low, cents, 5.0);
            double sum = 0.0; for (double v : c) sum += std::abs (v) / (double) c.size();
            within (name + "mean size against peak", sum / cents, wave ? 2.0 / kPi : 0.5, 4.0);
        }
    for (double rise : { 0.5, 3.0 })
    {
        Unit u ("studio-vibrato");
        u.set ("wave", 1).set ("rate", 10).set ("depth", 50).set ("rise", rise);
        const auto c = pitch (u, 1.4 * rise, 0.0);
        // Peak of every tenth of a second.
        double at = -1.0, last = 0.0;
        for (size_t w = 0; (w + 1) * 100 <= c.size(); ++w)
        {
            double p = 0.0; size_t where = 0; for (size_t i = w * 100; i < (w + 1) * 100; ++i) if (std::abs (c[i]) > p) { p = std::abs (c[i]); where = i; }
            if (at < 0.0 && p >= 45.0 * 0.995) { const double t0 = (double) where * 0.001, frac = (45.0 - last) / std::max (1.0e-9, p - last); at = t0 - 0.05 * (1.0 - std::clamp (frac, 0.0, 1.0)); }
            last = p;
        }
        within (text ("Rise Time %.1f: 90 %% of the depth after, s", rise), at, rise, 10.0);
    }
    {
        Unit u ("studio-vibrato");
        u.set ("depth", 100).set ("trigger", 0);
        const auto still = pitch (u, 1.0, 0.2);
        between ("Trigger Off: movement left, cents", std::max (*std::max_element (still.begin(), still.end()), -*std::min_element (still.begin(), still.end())), 0.0, 0.1);
        u.settle(); u.run (Signal (4800)); u.set ("trigger", 1);
        const Track t = follow (u.run (sine (96000, kRate, 1000.0, 0.1)).l, kRate, 1000.0, 2, 48, 48000);
        double most = 0.0; for (size_t i = 1; i < t.v.size(); ++i) most = std::max (most, std::abs (1200.0 * std::log2 (1.0 + std::arg (t.v[i] / t.v[i - 1]) / (2.0 * kPi))));
        within ("Trigger pressed while playing: depth, cents", most, 100.0, 5.0);
        // Nothing may click when it comes on without a fade.
        Unit v ("studio-vibrato"); v.set ("depth", 100).set ("trigger", 0).settle();
        Signal s = sine (24000, kRate, 200.0, 0.5), first (s.begin(), s.begin() + 12000), second (s.begin() + 12000, s.end());
        const Signal a = v.run (first).l; v.set ("trigger", 1); const Signal b = v.run (second).l;
        double bend = 0.0; for (size_t i = 2; i < 600; ++i) bend = std::max (bend, std::abs ((double) b[i] - 2.0 * b[i - 1] + b[i - 2]));
        bend = std::max (bend, std::abs ((double) b[0] - 2.0 * a[11999] + a[11998]));
        between ("Trigger without a fade: sharpest bend of a 200 Hz tone against its own", bend / (0.5 * std::pow (2.0 * kPi * 200.0 / kRate, 2.0)), 0.9, 2.5);
    }
    {
        Unit u ("studio-vibrato");
        u.set ("depth", 60);
        u.settle();
        Signal s (4800); s[0] = 0.5f;
        const Signal y = u.run (s).l;
        between ("Mix 100: direct sound, dB", db (std::max (std::abs (y[0]), std::abs (y[1])) / 0.5), -400.0, -60.0);
        u.set ("mix", 50).settle();
        between ("Mix 50: direct sound, dB", db (u.run (s).l[0] / 0.5), -4.0, -2.0);
    }
    {
        // Colour: no two turns alike, and more movement above the rate.
        double uneven[2], fast[2]; int k = 0;
        for (double colour : { 0.0, 100.0 })
        {
            Unit u ("studio-vibrato");
            u.set ("wave", 1).set ("rate", 4).set ("depth", 40).set ("colour", colour);
            const auto c = pitch (u, 8.2, 1.0);
            double d = 0.0, p = 0.0; for (size_t i = 0; i + 250 < 8000; ++i) { d += std::pow (c[i + 250] - c[i], 2.0); p += c[i] * c[i]; }
            uneven[k] = std::sqrt (d / p);
            Complex own = 0.0; for (size_t i = 0; i < 8000; ++i) own += c[i] * std::polar (1.0, -2.0 * kPi * 4.0 * (double) i * 0.001) * 2.0 / 8000.0;
            fast[k++] = std::sqrt (std::max (0.0, p / 7750.0 - 0.5 * std::norm (own)));
        }
        between ("Colour 0: one turn against the next, share", uneven[0], 0.0, 0.02);
        between ("Colour 100: one turn against the next, share", uneven[1], 0.2, 1.5);
        between ("Colour 100: movement beside the main one, cents rms", fast[1], 5.0, 30.0);
    }
}
} // namespace

int main()
{
    studio();
    sweet();
    split();
    voices();
    vibrato();
    return finish();
}
