// What happens while a cabinet block plays: turning dials without clicks, the way a
// new response takes over, reset, stereo, the two cuts, sample rates, memory and time.
#include "CabTestClicks.h"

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

Signal noise (int n, double peak, uint64_t seed)
{
    Random r; r.s = seed * 0x9E3779B97F4A7C15ull + 1;
    Signal s ((size_t) n);
    for (auto& x : s) x = (float) r.in (-peak, peak);
    return s;
}

void turning()
{
    std::printf ("Turning a dial for one second while 220 Hz plays\n");
    const Turn nothing = [] (Unit&, double) {}, pair = [] (Unit& u, double) { u.mic ("mic2", "r121"); };
    const char* id = "cab.deep-412";
    clicks ("Position",   id, nothing, [] (Unit& u, double t) { u.set ("position", 10 * t); }, 40);
    clicks ("Distance",   id, nothing, [] (Unit& u, double t) { u.set ("distance", 1 + 59 * t); }, 40);
    clicks ("Angle",      id, nothing, [] (Unit& u, double t) { u.set ("angle", 60 * t); }, 20);
    clicks ("Microphone", id, nothing, [] (Unit& u, double t) { u.set ("mic", std::min (29.0, std::floor (30 * t))); }, 60);
    clicks ("Blend",      id, pair,    [] (Unit& u, double t) { u.set ("blend", 100 * t); }, 20);
    clicks ("Position 2 and Distance 2", id, pair, [] (Unit& u, double t) { u.set ("position2", 10 * t).set ("distance2", 60 - 59 * t); }, 40);
    clicks ("Spread",     id, pair,    [] (Unit& u, double t) { u.set ("spread", 100 * t); }, 10);
    clicks ("Second Mic, Align and Invert switched", id, pair, [] (Unit& u, double t) { const int k = (int) (8 * t) % 8; u.set ("mic2", k < 4 ? 0 : 10).set ("align", k & 1).set ("invert2", (k >> 1) & 1); }, 8);
    clicks ("Early Reflections and Amp Damping", id, nothing, [] (Unit& u, double t) { u.set ("reflections", 100 * t).set ("damping", 50 - 49 * t); }, 40);
    clicks ("Low Cut",    id, nothing, [] (Unit& u, double t) { u.set ("lowcut", 20 + 480 * t); }, 40);
    clicks ("High Cut",   id, nothing, [] (Unit& u, double t) { u.set ("highcut", 20000 - 19000 * t); }, 40);
    clicks ("Speaker",    "cab.cross-412", nothing, [] (Unit& u, double t) { u.set ("speaker", (int) (6 * t) % 3); }, 6);
    clicks ("Front",      "cab.modern-412t", nothing, [] (Unit& u, double t) { u.set ("front", (int) (5 * t) % 2); }, 5);
}

// A setting changes while noise plays. Compared with a block that never changed and
// with one that always had the new setting.
void takeOver()
{
    std::printf ("\nHow a new response takes over\n");
    const int n = 24000, at = 9600;
    for (const bool two : { false, true })
    {
        const auto play = [&] (double before, double after)
        {
            Unit u ("cab.weave-412m");
            if (two) u.mic ("mic2", "c87");
            u.set ("position", before).set ("damping", before == 1 ? 5 : 10).settle();
            Signal l = noise (n, 0.2, 1), r = l;
            u.run (l.data(), r.data(), at);
            u.set ("position", after).set ("damping", after == 1 ? 5 : 10);
            u.run (l.data() + at, r.data() + at, n - at);
            return l;
        };
        const Signal old = play (1, 1), now = play (6, 6), changed = play (1, 6);
        int first = at; while (first < n && changed[(size_t) first] == old[(size_t) first]) ++first;
        int last = n - 1; while (last > at && std::abs (changed[(size_t) last] - now[(size_t) last]) < 1.0e-6f) --last;
        const std::string name = two ? "two microphones: " : "one microphone: ";
        // 32 portions of 64 samples: the first one starts at the end of the partition being played.
        between (name + "samples until the sound starts to change", first - at, 31 * 64, 34 * 64);
        between (name + "ms from the change to the pure new sound", 1000.0 * (last - at) / kFs, 60, 80);
    }
    // Turned again and again, the block ends at the last setting.
    Unit a ("cab.weave-412m"), b ("cab.weave-412m");
    Signal l = noise (n, 0.2, 2), r = l, l2 = l, r2 = l;
    for (int i = 0; i < n; i += 96)
    {
        if (i < 12000) a.set ("position", (i / 96 * 7) % 11).set ("mic", (i / 480) % 30);
        else if (i == 12000) a.set ("position", 4).set ("mic", 8);
        a.run (l.data() + i, r.data() + i, 96);
    }
    b.set ("position", 4).set ("mic", 8).settle();
    b.run (l2.data(), r2.data(), n);
    double off = 0;
    for (int i = n - 4000; i < n; ++i) off = std::max (off, (double) std::abs (l[(size_t) i] - l2[(size_t) i]));
    between ("after a chain of changes: distance from the last setting, dBFS", db (off), -400, -120);
}

void resetting()
{
    std::printf ("\nreset()\n");
    Unit u ("cab.chapel-212");
    u.mic ("mic2", "m421").set ("spread", 60).set ("lowcut", 90).set ("highcut", 6000);
    Signal l = noise (20000, 0.5, 3), r = noise (20000, 0.5, 4);
    u.run (l.data(), r.data(), 9999);
    u.set ("position", 8);                       // one change being calculated,
    u.run (l.data() + 9999, r.data() + 9999, 2600);
    u.set ("angle", 30);                         // one fading in, one waiting
    u.settle();
    Signal quiet (8192), quietR (8192);
    u.run (quiet.data(), quietR.data(), 8192);
    double most = 0;
    for (int i = 0; i < 8192; ++i) most = std::max ({ most, (double) std::abs (quiet[(size_t) i]), (double) std::abs (quietR[(size_t) i]) });
    between ("silence after reset() in the middle of a change", most, 0, 0);

    // And the block sounds like a fresh one with the same settings, sample by sample.
    Unit fresh ("cab.chapel-212");
    fresh.mic ("mic2", "m421").set ("spread", 60).set ("lowcut", 90).set ("highcut", 6000).set ("position", 8).set ("angle", 30).settle();
    u.settle();
    Signal a = noise (9000, 0.3, 5), b = noise (9000, 0.3, 6), a2 = a, b2 = b;
    u.run (a.data(), b.data(), 9000); fresh.run (a2.data(), b2.data(), 9000);
    double off = 0;
    for (size_t i = 0; i < a.size(); ++i) off = std::max ({ off, (double) std::abs (a[i] - a2[i]), (double) std::abs (b[i] - b2[i]) });
    between ("after reset() against a fresh block", off, 0, 0);
}

// Against a convolution written out, with the impulse responses of the block itself.
void convolution()
{
    std::printf ("\nConvolution against the sum written out, noise that is mono, stereo and silent in turn\n");
    const int n = 14000;
    Signal l = noise (n, 0.3, 7), r = l;
    { const Signal other = noise (n, 0.3, 8); for (int i = 3000; i < 6100; ++i) r[(size_t) i] = other[(size_t) i]; }
    for (int i = 7000; i < 10500; ++i) l[(size_t) i] = r[(size_t) i] = 0;
    for (int i = 11000; i < 12000; ++i) l[(size_t) i] = 0;
    for (const bool spread : { false, true })
    {
        const auto fresh = [&] (int block) { auto u = std::make_unique<Unit> ("cab.birch-212", kFs, block); if (spread) u->mic ("mic2", "r84").set ("spread", 100); u->settle(); return u; };
        const auto [hl, hr] = fresh (64)->impulse (2048);
        std::vector<double> wantL ((size_t) n), wantR ((size_t) n);
        for (int i = 0; i < n; ++i) for (int t = 0; t <= std::min (i, 2047); ++t) { wantL[(size_t) i] += (double) hl[(size_t) t] * l[(size_t) (i - t)]; wantR[(size_t) i] += (double) hr[(size_t) t] * r[(size_t) (i - t)]; }
        double worst = 0;
        for (int block : { 1, 7, 64, 100, 512, 4096 })
        {
            auto u = fresh (block);
            Signal a = l, b = r;
            u->run (a.data(), b.data(), n);
            for (int i = 0; i < n; ++i) worst = std::max ({ worst, std::abs (a[(size_t) i] - wantL[(size_t) i]), std::abs (b[(size_t) i] - wantR[(size_t) i]) });
        }
        between (std::string (spread ? "a response for each side" : "one response") + ", host blocks from 1 to 4096 samples, dBFS", db (worst), -400, -115);
    }
    Unit u ("cab.birch-212");
    const auto [only, silent] = u.impulse (4096, true, false);
    double most = 0; for (float x : silent) most = std::max (most, (double) std::abs (x));
    between ("sound on the left only: the right side stays silent, dBFS", db (most), -400, -140);
    (void) only;
}

void controls()
{
    std::printf ("\nCuts, Mix and Level\n");
    Unit u ("cab.weave-412m");
    const Signal plain = u.impulse (8192).first;
    const auto against = [&] (const Signal& h, double f) { return db (std::abs (gain (h, kFs, f) / gain (plain, kFs, f))); };
    const Signal low = u.set ("lowcut", 200).impulse (8192).first;
    near ("Low Cut 200 Hz: at 200 Hz, dB", against (low, 200), -3.01, 0.1);
    near ("Low Cut 200 Hz: at 100 Hz, dB", against (low, 100), -12.3, 0.2);
    near ("Low Cut 200 Hz: at 2 kHz, dB", against (low, 2000), 0, 0.05);
    u.defaults();
    const Signal high = u.set ("highcut", 3000).impulse (8192).first;
    near ("High Cut 3 kHz: at 3 kHz, dB", against (high, 3000), -3.01, 0.1);
    between ("High Cut 3 kHz: at 6 kHz, dB", against (high, 6000), -14, -12.2);
    near ("High Cut 3 kHz: at 300 Hz, dB", against (high, 300), 0, 0.05);

    u.defaults();
    const Signal in = noise (4000, 0.3, 9);
    Signal l = in, r = in;
    u.set ("mix", 0).settle(); u.run (l.data(), r.data(), 4000);
    double off = 0; for (size_t i = 0; i < in.size(); ++i) off = std::max (off, (double) std::abs (l[i] - in[i]));
    between ("Mix 0: the input unchanged", off, 0, 0);
    const Signal half = u.set ("mix", 50).impulse (4096).first;
    off = 0; for (size_t i = 0; i < half.size(); ++i) off = std::max (off, std::abs (half[i] - 0.5 * ((i == 0 ? 1.0 : 0.0) + plain[i])));
    between ("Mix 50: half and half, without a delay between them, dB", db (off), -400, -120);
    u.defaults();
    near ("Level +12 dB", db (std::abs (gain (u.set ("level", 12).impulse (4096).first, kFs, 1000) / gain (plain, kFs, 1000))), 12, 0.01);
    near ("Level -12 dB", db (std::abs (gain (u.set ("level", -12).impulse (4096).first, kFs, 1000) / gain (plain, kFs, 1000))), -12, 0.01);

    // Spread: both sides added stay the same, and at the end each side has one microphone.
    u.defaults();
    u.mic ("mic2", "r121").set ("distance2", 30);
    const Signal together = u.impulse (4096).first;
    const auto [left, right] = u.set ("spread", 100).impulse (4096);
    off = 0; for (size_t i = 0; i < together.size(); ++i) off = std::max (off, std::abs (0.5 * ((double) left[i] + right[i]) - together[i]));
    between ("Spread 100: both sides added against Spread 0, dB", db (off), -400, -120);
    const auto level = [] (const Signal& h) { return pinkLevel ([&] (double f) { return std::abs (gain (h, kFs, f)); }); };
    u.defaults(); const Signal one = u.impulse (4096).first;
    u.mic ("mic", "r121").set ("position", 5).set ("distance", 30); const Signal two = u.impulse (4096).first;
    double worst = 0;
    for (double f : kLevelHz) worst = std::max ({ worst, std::abs (db (std::abs (gain (left, kFs, f)) / level (left) / std::abs (gain (one, kFs, f)))), std::abs (db (std::abs (gain (right, kFs, f)) / level (right) / std::abs (gain (two, kFs, f)))) });
    between ("Spread 100: left is microphone 1, right is microphone 2, dB", worst, 0, 0.01);

    // Values outside the range and nonsense.
    u.defaults(); u.set ("position", 99).set ("distance", -5).set ("mic", 1000);
    u.fx().setParameter (-1, 1); u.fx().setParameter (1000, 1); u.set ("angle", std::nan (""));
    const Signal wild = u.impulse (4096).first;
    bool finite = true; for (float x : wild) finite = finite && std::isfinite (x);
    yes ("settings outside their range are limited", finite && std::abs (db (level (wild))) < 0.5);
}

void rates()
{
    std::printf ("\nSample rates, against 48 kHz from 60 Hz to 10 kHz\n");
    const char* id = "cab.weave-412m";
    Unit base (id);
    const Signal h = base.impulse (4096).first;
    for (double fs : { 44100.0, 88200.0, 96000.0, 192000.0 })
    {
        Unit u (id, fs);
        const Signal x = u.impulse ((int) (4096 * fs / 48000)).first;
        double worst = 0;
        for (double f = 60; f < 10000; f *= 1.05) { const double want = db (std::abs (gain (h, kFs, f))); if (want > -30) worst = std::max (worst, std::abs (db (std::abs (gain (x, fs, f))) - want)); }
        between (std::to_string ((int) fs) + " Hz, largest difference dB", worst, 0, 0.3);
        near ("      length of the response, ms", 1000 * u.fx().tailSeconds(), 42.7, 1.5);
        between ("      latency, samples", u.fx().latencySamples(), 0, 0);
        bool ends = true; for (size_t i = (size_t) std::ceil (u.fx().tailSeconds() * fs); i < x.size(); ++i) ends = ends && std::abs (x[i]) < 1.0e-7f;
        yes ("      nothing after that", ends);
    }
}

void memoryAndTime()
{
    std::printf ("\nMemory and time\n");
    using Clock = std::chrono::steady_clock;
    Unit u ("cab.mixed-212");
    u.mic ("mic2", "r121").set ("align", 0).set ("spread", 50);
    Signal l = noise (48000, 0.1, 11), r = noise (48000, 0.1, 12);
    allocations = 0; watching = true;
    const int position = 1, blend = 5; // as in the list of parameters
    for (int i = 0; i < 48000; i += 128)
    {
        u.fx().setParameter (position, (float) (i % 1000) * 0.01f); u.fx().setParameter (blend, (float) (i % 700) * 0.1f);
        u.run (l.data() + i, r.data() + i, 128);
        if (i == 24064) u.fx().reset();
    }
    watching = false;
    between ("allocations while playing, turning and resetting", allocations, 0, 0);

    const auto percent = [] (Unit& x, bool stereo, bool turning)
    {
        const Signal a = noise (48000, 0.1, 13), b = stereo ? noise (48000, 0.1, 14) : a;
        double best = 1.0e9;
        for (int pass = 0; pass < 6; ++pass)
        {
            Signal p = a, q = b;
            const auto t0 = Clock::now();
            for (int i = 0; i < 48000; i += 128) { if (turning) x.fx().setParameter (1, (float) (i % 9000) / 900.0f); x.run (p.data() + i, q.data() + i, 128); }
            best = std::min (best, std::chrono::duration<double> (Clock::now() - t0).count());
        }
        return 100.0 * best;
    };
    Unit quad ("cab.weave-412m");
    between ("4x12, mono in, % of one core", percent (quad, false, false), 0, 2);
    between ("4x12, stereo in, % of one core", percent (quad, true, false), 0, 2);
    between ("4x12, stereo in, while Position turns all the time, %", percent (quad, true, true), 0, 8);
    Unit both ("cab.mixed-212");
    between ("two driver types, stereo in, while Position turns, %", percent (both, true, true), 0, 12);

    // The work of a new response is spread out: the longest 64 samples while a dial turns.
    // The same run again and again; what other programs add is not there every time.
    std::vector<double> least (750, 1.0e9);
    for (int pass = 0; pass < 25; ++pass)
    {
        Unit x ("cab.weave-412m", kFs, 64);
        Signal p = noise (48000, 0.1, 15), q = p;
        for (int i = 0; i < 750; ++i)
        {
            x.fx().setParameter (1, (float) (i % 97) * 0.1f);
            const auto t0 = Clock::now();
            x.run (p.data() + 64 * i, q.data() + 64 * i, 64);
            least[(size_t) i] = std::min (least[(size_t) i], std::chrono::duration<double, std::micro> (Clock::now() - t0).count());
        }
    }
    double whole = 1.0e9;
    for (int k = 0; k < 40; ++k) { quad.set ("position", 0.2 * k); const auto t0 = Clock::now(); quad.settle(); whole = std::min (whole, std::chrono::duration<double, std::micro> (Clock::now() - t0).count()); }
    between ("a whole new response at once, microseconds", whole, 0, 5000);
    between ("longest 64 samples while a dial turns, microseconds of 1333", *std::max_element (least.begin(), least.end()), 0, 100);
}
} // namespace

int main()
{
    turning();
    takeOver();
    resetting();
    convolution();
    controls();
    rates();
    memoryAndTime();
    return finish();
}
