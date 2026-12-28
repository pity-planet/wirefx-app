// What moves in the reverbs, how far and how fast, heard from outside.
//
// A pulse goes in at many different times. A stretch of the answer that has taken the
// way over one moving delay, and over no other, comes a little earlier or later than
// with the motion switched off; how much is read off the correlation of the two. Laid
// against the time of the pulse this draws the path of the delay itself. Where each
// stretch lies follows from the delays of the specification.
#include "ReverbTestTools.h"

using namespace reverbtest;

namespace
{
using Knobs = std::vector<std::pair<const char*, double>>;

struct Way
{
    std::string id;
    std::function<void (Unit&)> set;                     // everything but the motion
    const char* depth;                                   // the knob for it
    double most;                                         // its end
    int out;                                             // side to listen on; the pulse goes in on the left
    double from, length;                                 // the stretch, ms after the pulse
    std::vector<int> also {};
};

// How much later than `still` a stretch comes, in ms.
double later (const Signal& still, const Signal& h, double fs, double from, double length, double reachMs)
{
    const int a = (int) (0.001 * from * fs), n = (int) (0.001 * length * fs), reach = (int) (0.001 * reachMs * fs) + 2;
    std::vector<double> r; r.reserve ((size_t) (2 * reach + 1));
    for (int lag = -reach; lag <= reach; ++lag)
    {
        double both = 0.0, own = 1.0e-30;
        for (int i = 0; i < n; ++i) { const double v = h[(size_t) (a + i + lag)]; both += still[(size_t) (a + i)] * v; own += v * v; }
        r.push_back (both / std::sqrt (own));
    }
    size_t best = 1;
    for (size_t i = 1; i + 1 < r.size(); ++i) if (r[i] > r[best]) best = i;
    const double l = r[best - 1], m = r[best], u = r[best + 1], bend = l - 2.0 * m + u;
    return 1000.0 * ((double) best - reach + (bend < 0.0 ? 0.5 * (l - u) / bend : 0.0)) / fs;
}

// The path of a delay: its offset in ms for pulses `step` seconds apart.
std::vector<double> path (const Way& w, double amount, int pulses, double step, double reachMs)
{
    const double fs = 48000.0, span = 0.001 * (w.from + w.length + reachMs) + 0.005;
    const auto answer = [&] (double depth, double at)
    {
        Unit u (w.id, fs, 480); u.wet(); w.set (u); u.set (w.depth, depth); u.reset();
        const auto start = (size_t) (at * fs);
        Signal l (start + (size_t) (span * fs), 0.0); const Signal r (l.size(), 0.0);
        l[start] = 0.25;
        // A sound that is not silence keeps the block awake while it waits.
        const Pair p = u.run (l, r);
        const Signal& s = w.out == 0 ? p.l : p.r;
        return Signal (s.begin() + (long long) start, s.end());
    };
    const Signal still = answer (0.0, 0.1);
    std::vector<double> d;
    for (int k = 0; k < pulses; ++k) d.push_back (later (still, answer (amount, 0.1 + k * step), fs, w.from, w.length, reachMs));
    return d;
}

// Size of a sine of known speed in a path, and what is left beside it.
struct Fit { double size, rest; };
Fit sineIn (const std::vector<double>& d, double step, double hz)
{
    // least squares for mean, sine and cosine
    double m[3][4] {};
    for (size_t k = 0; k < d.size(); ++k)
    {
        const double w = 2.0 * kPi * hz * step * (double) k, f[4] { 1.0, std::sin (w), std::cos (w), d[k] };
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 4; ++j) m[i][j] += f[i] * f[j];
    }
    for (int i = 0; i < 3; ++i) for (int r = 0; r < 3; ++r) if (r != i) { const double q = m[r][i] / m[i][i]; for (int j = i; j < 4; ++j) m[r][j] -= q * m[i][j]; }
    const double a = m[0][3] / m[0][0], b = m[1][3] / m[1][1], c = m[2][3] / m[2][2];
    double e = 0.0;
    for (size_t k = 0; k < d.size(); ++k) { const double w = 2.0 * kPi * hz * step * (double) k, x = d[k] - a - b * std::sin (w) - c * std::cos (w); e += x * x / (double) d.size(); }
    return { std::hypot (b, c), std::sqrt (e) };
}

// A sine: `peak` ms at the full depth, `hz` while the rate knob says `rate`.
void sine (const Way& w, const char* rateKnob, double rate, double hz, double peak, double beside = 0.12)
{
    Way way = w;
    if (rateKnob != nullptr) way.set = [w, rateKnob, rate] (Unit& u) { w.set (u); u.set (rateKnob, rate); };
    const double step = 0.123 / hz;                      // a turn and a half in twelve pulses
    const Fit full = sineIn (path (way, w.most, 12, step, 1.3 * peak), step, hz), half = sineIn (path (way, 0.5 * w.most, 12, step, 1.3 * peak), step, hz);
    share (w.id + ": swing at full depth, ms", full.size, peak, 0.10);
    between (w.id + ": what does not fit a sine of " + std::to_string (hz).substr (0, 5) + " Hz, share", full.rest / full.size, 0.0, beside);
    share (w.id + ": swing at half depth against full", half.size / full.size, 0.5, 0.08);
}

// A random path: never beyond `peak`, now and then near it, and it takes its time.
void wander (const Way& w, double peak, double pace)
{
    const auto d = path (w, w.most, 36, 0.35 * pace, 1.3 * peak);
    double top = 0.0, turn = 0.0;
    for (size_t k = 0; k < d.size(); ++k) { top = std::max (top, std::abs (d[k])); if (k > 0) turn += std::abs (d[k] - d[k - 1]) / (double) (d.size() - 1); }
    between (w.id + ": farthest from rest, against the specification", top / peak, 0.75, 1.03);
    // Half a cosine from one random goal to the next, 2/3 apart on average, in one `pace`.
    between (w.id + ": mean way within a third of the time between two goals, share", turn / peak, 0.12, 0.40);
}

void sines()
{
    // 13 ms of gap, four all-passes that only delay at Density 1, then lines 1 and 2.
    sine ({ "reverb.open-hall", [] (Unit& u) { u.set ("density", 1).set ("predelay", 0); }, "moddepth", 100, 1, 13.0 + (227 + 173 + 613 + 449 + 1427 + 1553) / 48.0 - 0.5, 3.0 }, "modrate", 1.0, 1.0, 0.35);
    // Lines 1 and 2 and what goes straight through their all-passes; the first wave stays on its side.
    sine ({ "reverb.bright-sheet", [] (Unit& u) { u.set ("density", 1).set ("predelay", 0); }, "moddepth", 100, 1, (139 + 211 + 347 + 1823 + 1973) / 48.0 + 1.0, 3.5 }, "modrate", 1.0, 1.0, 0.35);
    // The first of three oscillators, on line 1.
    sine ({ "reverb.swirl-hall", [] (Unit& u) { u.set ("density", 0).set ("predelay", 0); }, "moddepth", 100, 0, (257 + 389 + 2129 + 293) / 48.0 - 1.0, 4.5 }, "modrate", 1.5, 0.61 * 1.5, 0.8);
    sine ({ "reverb.twin-voice", [] (Unit& u) { u.set ("density", 1).set ("predelay", 0).set ("level1", 0).set ("level2", 0); }, "moddepth", 100, 0, (257 + 431 + 1823 + 353) / 48.0 - 0.6, 3.5 }, "modrate", 1.0, 1.0, 0.35);
    sine ({ "reverb.two-spaces", [] (Unit& u) { u.set ("type1", 0).set ("time1", 2.4).set ("density1", 1).set ("predelay1", 0).set ("level2", 0); }, "moddepth", 100, 1, (227 + 173 + 613 + 449 + 1427 + 1553) / 48.0 - 0.5, 3.0 }, "modrate", 1.0, 1.0, 0.35);
    // Section 1 into section 2 of the ring, whose delay moves; walls and first taps stay on the left or are over.
    // A weak echo out of section 6, which moves the other way, lies close by.
    sine ({ "reverb.off-mic", [] (Unit& u) { u.set ("density", 1).set ("predelay", 0); }, "moddepth", 100, 1, (97 + 149 + 113 + 347 + 821 + 179 + 283 + 1109) / 48.0 - 0.4, 1.0 }, "modrate", 1.0, 1.0, 0.30, 0.16);
    // One spring, one way.
    sine ({ "reverb.combo-spring", [] (Unit& u) { u.set ("density", 1).set ("predelay", 0); }, "moddepth", 100, 0, 33.0, 12.0 }, "modrate", 1.0, 1.0, 0.30);
    sine ({ "reverb.interval-tank", [] (Unit& u) { u.set ("pitchmix", 0).set ("predelay", 0).set ("tone", 10); }, "modulation", 100, 0, 3217 / 48.0 - 0.8, 5.0 }, nullptr, 0.0, 0.6, 0.80);
    // The shorter spring arrives first.
    sine ({ "reverb.loose-coil", [] (Unit& u) { u.set ("tone", 10); }, "modulation", 10, 0, 25.4, 5.0 }, nullptr, 0.0, 0.37, 0.60);
    // All lines lean together, 0.4 ms at two fifths of the range, two of them in a row on
    // the way to the other side.
    sine ({ "reverb.motion-plate", [] (Unit& u) { u.set ("predelay", 0); }, "motrange", 40, 1, (2333 + 2477) / 48.0 - 0.8, 3.2 }, "motrate", 0.5, 0.5, 0.80);
    // The left output of the first network goes through the odd lines of the second one; line 2 moves, line 4 does not and is later.
    sine ({ "reverb.long-space", [] (Unit& u) { u.set ("hicut", 0); }, "modulation", 10, 1, (839 + 3203) / 48.0 - 0.7, 8.5 }, nullptr, 0.0, 0.43, 0.40);
    // The first reader of section 5, 31 % into its delay. A tenth of the full swing keeps it apart from the next one.
    sine ({ "reverb.orbit-hall", [] (Unit& u) { u.set ("predelay", 0).set ("orbit", 0).set ("tone", 10); }, "modulation", 10, 0, 0.31 * 1777 / 48.0 - 0.45, 1.1 }, "modrate", 1.0, 1.0, 0.30);
    // Six delays in a row, a quarter of a turn from one to the next: four cancel, two are left.
    sine ({ "reverb.sky-wash", [] (Unit& u) { u.set ("predelay", 0).set ("diffusion", 0).set ("modulation", 0).set ("spread", 0).set ("highcut", 20000); }, "intensity", 100, 0, (1109 + 1973 + 3217 + 4657 + 6299 + 8311 + 3011) / 48.0 - 0.6, 2.4 }, "speedrate", 0.1, 0.1, 2.5 * std::sqrt (2.0));
    sine ({ "reverb.sky-wash", [] (Unit& u) { u.set ("predelay", 0).set ("diffusion", 0).set ("intensity", 0).set ("highcut", 20000); }, "modulation", 100, 0, (1109 + 1973 + 3217 + 4657 + 6299 + 8311 + 3011) / 48.0 - 0.6, 3.0 }, "speedrate", 0.5, 0.5, 1.5);
}

void wanderings()
{
    wander ({ "reverb.mellow-hall", [] (Unit& u) { u.set ("density", 1).set ("predelay", 0).set ("modrate", 1.0); }, "moddepth", 100, 0, (2333 + 433 + 727) / 48.0, 12.0 }, 0.5, 1.0);
    wander ({ "reverb.motion-hall", [] (Unit& u) { u.set ("diffusion", 0).set ("predelay", 0); }, "motion", 100, 0, (179 + 283 + 467 + 1283) / 48.0 - 1.0, 6.0 }, 0.6, 0.7);
    wander ({ "reverb.halo", [] (Unit& u) { u.set ("diffusion", 0).set ("predelay", 0).set ("feedback", 0).set ("intensity", 0); }, "motion", 100, 0, (379 + 613 + 919 + 2027) / 48.0 - 1.0, 3.5 }, 0.6, 0.7);
}

// Where moving and resting ways lie on top of each other there is no single stretch to
// follow. There the answers to pulses at different times are taken from each other: what
// is left, against the whole, grows with the square of the depth. Kept to frequencies at
// which the motion is a small part of a wave.
double unrest (const std::string& id, const Knobs& knobs, double top, double fromMs, double toMs)
{
    std::vector<Signal> h;
    double whole = 0.0, rest = 0.0; int n = 0;
    for (int k = 0; k < 9; ++k)
    {
        Unit u (id, 48000.0, 480); u.wet(); for (const auto& [name, v] : knobs) u.set (name, v); u.reset();
        const size_t start = 4800 + (size_t) (48000.0 * 0.37 * k), length = (size_t) (48.0 * toMs);
        Signal x (start + length, 0.0); x[start] = 0.25;
        const Pair p = u.run (x);
        Signal l (p.l.begin() + (long long) start, p.l.end());
        const Signal r (p.r.begin() + (long long) start, p.r.end());
        l.insert (l.end(), r.begin(), r.end()); // both sides one after the other
        for (double q : { 0.541196, 1.306563 }) Biquad::make (Biquad::low, 48000.0, top, q).run (l);
        h.push_back (l);
    }
    const auto from = (size_t) (48.0 * fromMs), length = (size_t) (48.0 * toMs);
    for (size_t a = 0; a < h.size(); ++a) for (size_t b = a + 1; b < h.size(); ++b, ++n) for (int side = 0; side < 2; ++side) for (size_t i = from; i < length; ++i)
    {
        const double x = h[a][side * length + i], y = h[b][side * length + i];
        rest += (x - y) * (x - y); whole += 0.5 * (x * x + y * y);
    }
    return powerDb (rest / whole);
}
void quarrels()
{
    // The numbers were read off when the constants had been compared with the specification;
    // twice the depth gives 4 to 6 dB more.
    struct Case { const char* id; Knobs knobs; double top, from, to, db; };
    const std::vector<Case> cases
    {
        { "reverb.warm-room",   { { "moddepth", 100 }, { "modrate", 1.0 }, { "density", 1 }, { "predelay", 0 } }, 1000, 10, 80, -17.3 },
        { "reverb.tiled-bath",  { { "predelay", 20 } }, 2000, 25, 120, -26.9 },
        { "reverb.small-space", { { "modulation", 10 } }, 1000, 20, 120, -15.3 },
        { "reverb.quick-sheet", { { "modulation", 4 } }, 500, 20, 120, -12.5 },
        { "reverb.twin-loop",   { { "modulation", 40 }, { "rate", 1.0 }, { "predelay", 0 } }, 300, 10, 150, -9.8 },
        { "reverb.overtone",    { { "modulation", 10 } }, 300, 10, 150, -7.6 },
        { "reverb.slow-bloom",  { { "rise", 0 }, { "ducking", 0 }, { "motrate", 1.0 } }, 400, 40, 200, -9.5 },
        { "reverb.glint-bloom", { { "depth", 100 }, { "rate", 1.0 }, { "feedback", 0 }, { "modmix", 0 }, { "predelay", 0 } }, 300, 40, 200, -7.3 },
        { "reverb.glint-bloom", { { "depth", 20 }, { "rate", 1.0 }, { "feedback", 0 }, { "modmix", 100 }, { "xover", 100 }, { "delay", 0 }, { "predelay", 0 } }, 300, 60, 200, -5.9 },
        { "reverb.shaped-tail", { { "mod", 100 }, { "rate", 1.0 }, { "diffusion", 0 }, { "shape", 7 } }, 60, 10, 400, -15.1 }
    };
    for (const auto& c : cases)
    {
        const double got = unrest (c.id, c.knobs, c.top, c.from, c.to);
        char text[96]; std::snprintf (text, sizeof text, "%s: change from pulse to pulse below %.0f Hz, dB", c.id, c.top);
        close (text, got, c.db, 1.5);
    }
}
} // namespace

int main()
{
    sines(); wanderings(); quarrels();
    return finish();
}
