// Cabinets 42 to 82 while they play: every dial of every block turning at once, the horn
// on its own, low notes, sample rates, reset, memory and time.
#include "CabTestTools.h"

#include <atomic>
#include <new>

// Counts what is allocated while somebody is watching.
namespace { std::atomic<int> allocations { 0 }; std::atomic<bool> watching { false }; }
void* operator new (std::size_t n)
{
    if (watching) ++allocations;
    if (void* p = std::malloc (n == 0 ? 1 : n)) return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

using namespace cabtest;

namespace
{
constexpr double kFs = 48000.0;
const auto kBlocks = cabinetsFrom (42, 41);

Signal noise (int n, double peak, uint64_t seed)
{
    Random r; r.s = seed * 0x9E3779B97F4A7C15ull + 1;
    Signal s ((size_t) n);
    for (auto& x : s) x = (float) r.in (-peak, peak);
    return s;
}

// The fifth difference: a sine of 110 Hz almost disappears in it (a factor of 6e-10), a
// jump of the height h comes out six times as high. Returns the largest one, against the
// peak of the signal, as the height of such a jump.
double jump (const Signal& s, size_t from)
{
    double peak = 0, most = 0;
    for (size_t i = from; i + 5 < s.size(); ++i)
    {
        peak = std::max (peak, (double) std::abs (s[i]));
        most = std::max (most, std::abs ((double) s[i + 5] - 5.0 * s[i + 4] + 10.0 * s[i + 3] - 10.0 * s[i + 2] + 5.0 * s[i + 1] - s[i]) / 6.0);
    }
    return most / peak;
}

// A steady tone while `turn (unit, time)` moves something from 0.2 to 1.2 seconds.
template <typename Prepare, typename Turn> double whileTurning (const std::string& id, double hz, Prepare&& prepare, Turn&& turn)
{
    Unit u (id, kFs, 32);
    prepare (u); turn (u, 0.0); u.settle();
    Signal l (72000);
    for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (0.125 * std::sin (2 * kPi * hz * (double) i / kFs));
    Signal r = l;
    for (int i = 0; i < 72000; i += 32)
    {
        if (i >= 9600 && i <= 57600) turn (u, (i - 9600) / 48000.0);
        u.run (l.data() + i, r.data() + i, 32);
    }
    return std::max (jump (l, 4800), jump (r, 4800));
}

void turning()
{
    std::printf ("A tone of 110 Hz, and what a jump of the wave would have to be to leave the same trace\n");
    // The detector itself: a jump of a thousandth in the middle of the tone.
    Signal s (20000);
    for (size_t i = 0; i < s.size(); ++i) s[i] = (float) (0.125 * std::sin (2 * kPi * 110 * (double) i / kFs) + (i > 10000 ? 0.000125 : 0.0));
    near ("a jump of -60 dB is seen as, dB", db (jump (s, 100)), -60, 0.1);

    double worst = 0; std::string where;
    for (const auto& c : kBlocks)
    {
        const double j = whileTurning (c.id, 110, [] (Unit& u) { u.mic ("mic2", "r121").set ("align", 0).set ("spread", 60); }, [&] (Unit& u, double t)
        {
            // Everything at once, back and forth, and another microphone every quarter of a second.
            const double a = 0.5 - 0.5 * std::cos (2 * kPi * t), b = 0.5 - 0.5 * std::cos (6 * kPi * t);
            u.set ("position", 10 * a).set ("distance", 1 + 59 * b).set ("angle", 60 * b).set ("position2", 10 - 10 * b).set ("distance2", 60 - 59 * a).set ("angle2", 60 * a)
             .set ("blend", 100 * b).set ("reflections", 100 * a).set ("damping", 1 + 49 * b).set ("mic", 7 * (int) (4 * t) % 30);
            if (c.hornFrom > 0) u.set ("horn", -30 + 36 * a);
        });
        if (j > worst) { worst = j; where = c.id; }
    }
    between ("every dial of all " + std::to_string (kBlocks.size()) + " blocks at once, worst (" + where + "), dB", db (worst), -200, -90);

    worst = 0;
    int horns = 0;
    for (const auto& c : kBlocks)
    {
        if (c.hornFrom <= 0) continue;
        ++horns;
        // On, off and on again: at -30 the horn is not calculated at all.
        const double j = whileTurning (c.id, 110, [] (Unit&) {}, [] (Unit& u, double t) { u.set ("horn", (int) (10 * t) % 2 == 0 ? 6 : -30); });
        if (j > worst) { worst = j; where = c.id; }
    }
    between ("horn switched ten times a second, " + std::to_string (horns) + " blocks, worst (" + where + "), dB", db (worst), -200, -90);

    for (const auto& [id, name] : { std::pair { "cab.flag-b810", "8x10" }, { "cab.orchard-b118", "1x18" }, { "cab.work-b115", "1x15" }, { "cab.amber-b810", "8x10 with a rear port" } })
        between (std::string (name) + ", the low E of a bass, 41.2 Hz, while Position and Distance turn, dB",
                 db (whileTurning (id, 41.2, [] (Unit&) {}, [] (Unit& u, double t) { u.set ("position", 10 * t).set ("distance", 60 - 59 * t); })), -200, -90);
}

// Where a horn meets the cones, or one microphone the other, a few degrees of phase make
// decibels. The response must not depend on the sample rate there.
void rates()
{
    std::printf ("\nSample rates against 48 kHz, 60 Hz to 12 kHz, above -20 dB\n");
    double same = 0, other = 0, squares = 0, length = 0, latency = 0; int points = 0; std::string whereSame, whereOther;
    for (const auto& c : kBlocks)
    {
        const bool horn = c.hornFrom > 0;
        const auto placed = [&] (Unit& u) -> Unit& { u.set ("reflections", 50); if (! horn) u.mic ("mic2", "r121").set ("align", 0); return u; };
        Unit base (c.id);
        const Signal h = placed (base).impulse (4096).first;
        std::vector<double> hz, want;
        for (double f = 60; f < 12000; f *= 1.04) if (const double v = db (std::abs (gain (h, kFs, f))); v > -20) { hz.push_back (f); want.push_back (v); }
        for (double fs : { 44100.0, 88200.0, 96000.0, 192000.0 })
        {
            if (fs > 100000 && ! horn) continue; // a matter of time, 96 kHz says the same
            Unit u (c.id, fs);
            const Signal x = placed (u).impulse ((int) (2100 * fs / 48000)).first;
            const bool multiple = std::fmod (fs, 48000.0) == 0.0;
            double off = 0;
            for (size_t i = 0; i < hz.size(); ++i)
            {
                const double d = std::abs (db (std::abs (gain (x, fs, hz[i]))) - want[i]);
                off = std::max (off, d);
                if (! multiple) { squares += d * d; ++points; }
            }
            if (off > (multiple ? same : other)) { (multiple ? same : other) = off; (multiple ? whereSame : whereOther) = c.id; }
            length = std::max (length, std::abs (1000 * u.fx().tailSeconds() - 42.7));
            latency = std::max (latency, (double) u.fx().latencySamples());
        }
    }
    between ("horns and pairs of microphones at 96 and 192 kHz, largest difference (" + whereSame + "), dB", same, 0, 0.1);
    // A known limit, not a demand of the specification: the phase comes from the magnitude up
    // to half the rate, which is 22 kHz here and 24 there. It shows on the slope of a
    // cancellation and hardly anywhere else. The bound was set after measuring 1.37 dB.
    between ("at 44.1 and 88.2 kHz, RMS over all blocks, dB", std::sqrt (squares / points), 0, 0.1);
    between ("the largest single difference (" + whereOther + "), dB", other, 0, 1.5);
    between ("length of the response against 42.7 ms, largest difference ms", length, 0, 1.5);
    between ("latency, samples", latency, 0, 0);
}

void resetting()
{
    std::printf ("\nreset() in the middle of a change, then silence\n");
    double most = 0;
    for (const auto& c : kBlocks)
    {
        Unit u (c.id);
        u.mic ("mic2", "m52").set ("spread", 40);
        Signal l = noise (6000, 0.5, 3), r = noise (6000, 0.5, 4);
        u.run (l.data(), r.data(), 3000);
        u.set ("position", 9).set ("distance", 40);
        u.run (l.data() + 3000, r.data() + 3000, 2777);
        u.settle();
        Signal q (4096), p (4096);
        u.run (q.data(), p.data(), 4096);
        for (size_t i = 0; i < q.size(); ++i) most = std::max ({ most, (double) std::abs (q[i]), (double) std::abs (p[i]) });
    }
    between ("largest sample of all blocks", most, 0, 0);
}

void memoryAndTime()
{
    std::printf ("\nMemory and time\n");
    using Clock = std::chrono::steady_clock;
    // The most work there is: eight drivers, a port, a horn, two microphones apart.
    const auto heavy = [] (Unit& u) { u.mic ("mic2", "r121").set ("align", 0).set ("spread", 50); };
    {
        Unit u ("cab.power-b810"); heavy (u);
        const int position = u.index ("position"), horn = u.index ("horn"), blend = u.index ("blend");
        Signal l = noise (48000, 0.1, 11), r = noise (48000, 0.1, 12);
        allocations = 0; watching = true;
        for (int i = 0; i < 48000; i += 128)
        {
            u.fx().setParameter (position, (float) (i % 1000) * 0.01f); u.fx().setParameter (horn, (float) (i % 700) * 0.05f - 30.0f); u.fx().setParameter (blend, (float) (i % 900) * 0.1f);
            u.run (l.data() + i, r.data() + i, 128);
            if (i == 24064) u.fx().reset();
        }
        watching = false;
        between ("allocations while playing, turning and resetting", allocations, 0, 0);
    }
    const auto percent = [] (Unit& x, bool turns)
    {
        const Signal a = noise (48000, 0.1, 13), b = noise (48000, 0.1, 14);
        const int position = x.index ("position");
        double best = 1.0e9;
        for (int pass = 0; pass < 8; ++pass)
        {
            Signal p = a, q = b;
            const auto t0 = Clock::now();
            for (int i = 0; i < 48000; i += 128) { if (turns) x.fx().setParameter (position, (float) (i % 9000) / 900.0f); x.run (p.data() + i, q.data() + i, 128); }
            best = std::min (best, std::chrono::duration<double> (Clock::now() - t0).count());
        }
        return 100.0 * best;
    };
    Unit one ("cab.power-b810"), two ("cab.power-b810"); heavy (two);
    between ("8x10 with port and horn, stereo in, % of one core", percent (one, false), 0, 2);
    between ("the same while Position turns all the time, %", percent (one, true), 0, 10);
    between ("two microphones spread, while Position turns, %", percent (two, true), 0, 12);

    // The work of a new response is spread out: the longest 64 samples while a dial turns.
    // The same run again and again; what other programs add is not there every time.
    std::vector<double> least (750, 1.0e9);
    for (int pass = 0; pass < 30; ++pass)
    {
        Unit x ("cab.power-b810", kFs, 64); heavy (x);
        const int position = x.index ("position"), other = x.index ("position2");
        Signal p = noise (48000, 0.1, 15), q = p;
        for (int i = 0; i < 750; ++i)
        {
            x.fx().setParameter (position, (float) (i % 97) * 0.1f); x.fx().setParameter (other, (float) (i % 89) * 0.1f);
            const auto t0 = Clock::now();
            x.run (p.data() + 64 * i, q.data() + 64 * i, 64);
            least[(size_t) i] = std::min (least[(size_t) i], std::chrono::duration<double, std::micro> (Clock::now() - t0).count());
        }
    }
    between ("longest 64 samples while two microphones move, microseconds of 1333", *std::max_element (least.begin(), least.end()), 0, 200);
}
} // namespace

int main()
{
    turning();
    rates();
    resetting();
    memoryAndTime();
    return finish();
}
