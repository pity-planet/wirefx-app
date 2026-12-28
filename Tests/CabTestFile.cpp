// The player for response files: what is in the file comes out, whatever its format and
// sample rate; every control; changing the file while sound plays; files that are no good.
#include "CabTestClicks.h"
#include "CabTestPhase.h"

#include "../Source/dsp/blocks/FileBlocks.h"

#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <new>
#include <thread>

// Counts what is allocated and freed while somebody is watching, and what is alive.
namespace { std::atomic<int> touched { 0 }, alive { 0 }; std::atomic<bool> watching { false }; }
void* operator new (std::size_t n)
{
    if (watching) ++touched;
    ++alive;
    if (void* p = std::malloc (n == 0 ? 1 : n)) return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept { if (p != nullptr) { if (watching) ++touched; --alive; std::free (p); } }
void operator delete (void* p, std::size_t) noexcept { operator delete (p); }

using namespace cabtest;

namespace
{
constexpr double kFs = 48000.0;
const char* const kId = "cab.file-loader";

// --- files -------------------------------------------------------------------------------
class Folder
{
public:
    Folder() : at_ (std::filesystem::temp_directory_path() / ("modular-rig-cab-" + std::to_string (std::chrono::steady_clock::now().time_since_epoch().count()))) { std::filesystem::create_directories (at_); }
    ~Folder() { std::error_code ignored; for (const auto& f : written_) std::filesystem::remove (f, ignored); std::filesystem::remove (at_, ignored); }
    Folder (const Folder&) = delete;
    Folder& operator= (const Folder&) = delete;

    std::string write (const std::u8string& name, const std::string& bytes)
    {
        const auto path = at_ / std::filesystem::path (name);
        std::ofstream (path, std::ios::binary).write (bytes.data(), (std::streamsize) bytes.size());
        written_.push_back (path);
        const auto s = path.u8string();
        return { s.begin(), s.end() };
    }
    std::string wav (const std::u8string& name, const std::vector<Signal>& channels, int rate = 48000, int bits = 32, bool real = true)
    {
        std::string b;
        const auto number = [&b] (uint32_t v, int n) { for (int i = 0; i < n; ++i) b.push_back ((char) (v >> (8 * i) & 0xFFu)); };
        const auto frame = (uint32_t) (channels.size() * (size_t) bits / 8), bytes = (uint32_t) channels[0].size() * frame;
        b += "RIFF"; number (36 + bytes, 4); b += "WAVEfmt "; number (16, 4); number (real ? 3 : 1, 2); number ((uint32_t) channels.size(), 2);
        number ((uint32_t) rate, 4); number ((uint32_t) rate * frame, 4); number (frame, 2); number ((uint32_t) bits, 2); b += "data"; number (bytes, 4);
        for (size_t i = 0; i < channels[0].size(); ++i)
            for (const auto& c : channels)
                if (real) { uint32_t v; std::memcpy (&v, &c[i], 4); number (v, 4); }
                else number ((uint32_t) (int32_t) std::llround (std::clamp ((double) c[i], -1.0, 1.0) * (std::ldexp (1.0, bits - 1) - 1)), bits / 8);
        return write (name, b);
    }

private:
    std::filesystem::path at_;
    std::vector<std::filesystem::path> written_;
};

bool load (Unit& u, const std::string& path, std::string* why = nullptr)
{
    std::string error;
    const bool ok = u.fx().loadResource (path, error);
    if (why != nullptr) *why = error;
    return ok;
}
// Everything off that changes the file: what is in it comes out.
Unit& raw (Unit& u) { return u.set ("normalise", 0).set ("trim", 0).set ("length", 170); }

Signal noise (int n, double peak, uint64_t seed) { Random r; r.s = seed * 0x9E3779B97F4A7C15ull + 1; Signal s ((size_t) n); for (auto& x : s) x = (float) r.in (-peak, peak); return s; }
Signal pulse (int at, int n = 0) { Signal s ((size_t) std::max (at + 1, n)); s[(size_t) at] = 1.0f; return s; }
double largest (const Signal& a, const Signal& b) { double e = 0; for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) e = std::max (e, (double) std::abs (a[i] - b[i])); return e; }
double level (const Signal& h, double fs = kFs) { return pinkLevel ([&] (double f) { return std::abs (gain (h, fs, f)); }); }

// Two resonances that die away, at any rate.
Signal ringing (int rate)
{
    Signal h ((size_t) (0.02 * rate));
    for (size_t i = 0; i < h.size(); ++i) { const double t = (double) i / rate; h[i] = (float) (0.1 * std::exp (-t * 900) * std::cos (2 * kPi * 700 * t) + 0.04 * std::exp (-t * 2500) * std::sin (2 * kPi * 3100 * t)); }
    return h;
}

// --- checks ----------------------------------------------------------------------------------
void withoutFile()
{
    std::printf ("Without a file\n");
    Unit u (kId);
    const Signal l = noise (9000, 0.8, 1), r = noise (9000, 0.8, 2);
    Signal a = l, b = r;
    u.settle(); u.run (a.data(), b.data(), 9000);
    between ("the signal passes unchanged", std::max (largest (a, l), largest (b, r)), 0, 0);
    between ("latency, samples", u.fx().latencySamples(), 0, 0);
    yes ("nothing to describe", dynamic_cast<mr::FileEffect&> (u.fx()).describeResource().empty());
}

void contents (Folder& folder)
{
    std::printf ("\nWhat is in the file comes out\n");
    Unit u (kId); raw (u);
    yes ("a file with one sample of 1.0 loads", load (u, folder.wav (u8"one.wav", { pulse (0) })));
    const Signal in = noise (9000, 0.8, 3);
    Signal l = in, r = in;
    u.settle(); u.run (l.data(), r.data(), 9000);
    between ("      and gives the input back, dBFS", db (largest (l, in)), -400, -100);

    load (u, folder.wav (u8"late.wav", { pulse (100, 300) }));
    const Signal h = u.impulse (4096).first;
    between ("a pulse at sample 100 comes 100 samples late, dB", db (largest (h, pulse (100, 4096))), -400, -100);
    const Signal early = u.set ("trim", 1).impulse (4096).first;
    between ("      and at once with Trim Start, dB", db (largest (early, pulse (0, 4096))), -400, -100);
    // -60 dB of the peak: what is quieter in front goes, what is louder stays.
    Signal quiet = pulse (100, 300); quiet[40] = 0.00095f; load (u, folder.wav (u8"quiet.wav", { quiet }));
    near ("61 dB below the peak counts as silence: the peak comes after, samples", (double) (std::max_element (early.begin(), early.end()) - early.begin()), 0, 0);
    const Signal x = u.impulse (4096).first; near ("", (double) (std::max_element (x.begin(), x.end()) - x.begin()), 0, 0);
    quiet[40] = 0.00105f; load (u, folder.wav (u8"louder.wav", { quiet }));
    const Signal y = u.impulse (4096).first; near ("59 dB below does not, samples", (double) (std::max_element (y.begin(), y.end()) - y.begin()), 60, 0);

    // Formats. A response of 170 ms, against the convolution written out.
    const Signal a = noise (8160, 0.25, 4), b = noise (8160, 0.25, 5);
    raw (u);
    struct Case { const char* name; int bits; bool real; double limit; };
    for (const auto& c : { Case { "16 bit", 16, false, -90 }, Case { "24 bit", 24, false, -115 }, Case { "32 bit", 32, false, -115 }, Case { "32 bit float", 32, true, -115 } })
    {
        load (u, folder.wav (u8"noise.wav", { a, b }, 48000, c.bits, c.real));
        const auto [left, right] = u.impulse (9000);
        double e = 0; for (size_t i = 0; i < 8160; ++i) e = std::max ({ e, (double) std::abs (left[i] - a[i]), (double) std::abs (right[i] - b[i]) });
        for (size_t i = 8160; i < left.size(); ++i) e = std::max ({ e, (double) std::abs (left[i]), (double) std::abs (right[i]) });
        between (std::string ("170 ms of stereo noise, ") + c.name + ", largest error dB", db (e), -400, c.limit);
    }
    const Signal inL = noise (12000, 0.2, 6), inR = noise (12000, 0.2, 7);
    std::vector<double> wantL (12000), wantR (12000);
    for (size_t i = 0; i < 12000; ++i) for (size_t t = 0; t <= std::min<size_t> (i, 8159); ++t) { wantL[i] += (double) a[t] * inL[i - t]; wantR[i] += (double) b[t] * inR[i - t]; }
    double worst = 0;
    for (int block : { 1, 37, 64, 500, 4096 })
    {
        Unit v (kId, kFs, block); raw (v); load (v, folder.wav (u8"noise2.wav", { a, b })); v.settle();
        Signal p = inL, q = inR; v.run (p.data(), q.data(), 12000);
        for (size_t i = 0; i < 12000; ++i) worst = std::max ({ worst, std::abs (p[i] - wantL[i]), std::abs (q[i] - wantR[i]) });
    }
    between ("stereo noise through it, host blocks from 1 to 4096, against the sum written out, dBFS", db (worst), -400, -95);
    yes ("a name that is not ASCII", load (u, folder.wav (u8"\uC751\uB2F5 \u00FC.wav", { a })));
    yes ("description", dynamic_cast<mr::FileEffect&> (u.fx()).describeResource().find ("mono, 170 ms") != std::string::npos);
}

// The response starts at once, so half of the filter that changes the rate has nothing to
// stand on; a few hundredths to tenths of a decibel are the price for not adding a delay.
void rates (Folder& folder)
{
    std::printf ("\nSample rates: the response the file has at its own rate, 60 Hz to 8 kHz\n");
    for (const auto& [file, host] : { std::pair<int, int> { 44100, 48000 }, { 96000, 48000 }, { 22050, 48000 }, { 48000, 44100 }, { 48000, 96000 }, { 192000, 88200 }, { 44100, 192000 } })
    {
        const Signal h = ringing (file);
        Unit u (kId, host); raw (u);
        load (u, folder.wav (u8"rate.wav", { h }, file));
        const Signal x = u.impulse (host / 10).first;
        double worst = 0, delay = 0;
        for (double f = 60; f < 8000; f *= 1.05)
        {
            const Complex want = gain (h, file, f), got = gain (x, host, f);
            worst = std::max (worst, std::abs (db (std::abs (got / want))));
            delay = std::max (delay, std::abs (std::arg (got / want)) / (2 * kPi * f) * 1e6);
        }
        between (std::to_string (file) + " in a host at " + std::to_string (host) + ", largest error dB", worst, 0, 0.3);
        between ("      largest shift in time, microseconds", delay, 0, 5);
        between ("      latency, samples", u.fx().latencySamples(), 0, 0);
    }
    // The rate of the host changes while a file is loaded.
    Unit u (kId); raw (u);
    const Signal h = ringing (48000);
    load (u, folder.wav (u8"rate.wav", { h }));
    u.fx().prepare (96000, 512); raw (u);
    Signal l (9600), r (9600); l[0] = r[0] = 1; u.fx().reset(); u.run (l.data(), r.data(), 9600);
    between ("prepare() at another rate keeps the file, dB", std::abs (db (std::abs (gain (l, 96000, 700) / gain (h, 48000, 700)))), 0, 0.05);
}

void controls (Folder& folder)
{
    std::printf ("\nControls\n");
    Signal h = noise (12000, 0.2, 8);
    for (size_t i = 0; i < h.size(); ++i) h[i] *= (float) std::exp (-(double) i / 3000);
    Unit u (kId); raw (u);
    load (u, folder.wav (u8"long.wav", { h })); // 250 ms
    for (double ms : { 10.0, 43.0, 101.7, 170.0 })
    {
        const size_t n = (size_t) std::lround (48 * ms), hold = n - n / 4;
        const Signal x = u.set ("length", ms).impulse (12000).first;
        double e = 0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            const double fade = i < hold ? 1.0 : (i < n ? 0.5 + 0.5 * std::cos (kPi * (double) (i - hold) / (double) (n / 4)) : 0.0);
            e = std::max (e, std::abs (x[i] - (i < h.size() ? fade * h[i] : 0.0)));
        }
        between ("Length " + std::to_string ((int) ms) + " ms: cut, half a cosine over the last quarter, dB", db (e), -400, -100);
        near ("      tail that is reported, ms", 1000 * u.fx().tailSeconds(), ms, 0.02);
    }
    u.set ("length", 43);
    load (u, folder.wav (u8"short.wav", { Signal (h.begin(), h.begin() + 2000) }));
    between ("a file that is shorter than Length keeps its end, dB", db (largest (u.impulse (2000).first, h)), -400, -100);
    near ("      its tail, ms", 1000 * u.fx().tailSeconds(), 2000 / 48.0, 0.02);

    // Normalise: the level of the calculated cabinets, whatever the length, the level of the file and the number of sides.
    double off = 0;
    for (double loud : { 1.0, 0.01, 4.0 })
        for (double ms : { 10.0, 43.0, 170.0 })
        {
            Signal x = h; for (auto& v : x) v *= (float) loud;
            load (u, folder.wav (u8"loud.wav", { x }));
            off = std::max (off, std::abs (db (level (u.set ("normalise", 1).set ("length", ms).impulse (9000).first))));
        }
    between ("Normalise: pink noise as loud as before, files from -40 to +12 dB, dB", off, 0, 0.01);
    Signal quiet = h; for (size_t i = 0; i < quiet.size(); ++i) quiet[i] *= 0.25f * (float) std::cos (0.02 * (double) i);
    load (u, folder.wav (u8"sides.wav", { h, quiet }));
    const auto [left, right] = u.set ("length", 100).impulse (9000);
    near ("      stereo: the mean of both sides, dB", 10 * std::log10 ((level (left) * level (left) + level (right) * level (right)) / 2), 0, 0.01);
    const auto [bareL, bareR] = u.set ("normalise", 0).impulse (9000);
    near ("      and the balance of the sides stays, dB", db (level (left) / level (right)) - db (level (bareL) / level (bareR)), 0, 0.001);

    const Signal up = u.set ("normalise", 1).impulse (9000).first;
    Signal down = u.set ("invert", 1).impulse (9000).first; for (auto& x : down) x = -x;
    between ("Invert turns it over, dB", db (largest (up, down)), -400, -140);
    u.set ("invert", 0);
    const auto against = [&] (const Signal& x, double f) { return db (std::abs (gain (x, kFs, f) / gain (up, kFs, f))); };
    near ("Low Cut 200 Hz: at 200 Hz, dB", against (u.set ("lowcut", 200).impulse (9000).first, 200), -3.01, 0.1); u.set ("lowcut", 20);
    near ("High Cut 3 kHz: at 3 kHz, dB", against (u.set ("highcut", 3000).impulse (9000).first, 3000), -3.01, 0.1); u.set ("highcut", 20000);
    near ("Level -6 dB", against (u.set ("level", -6).impulse (9000).first, 1000), -6, 0.01); u.set ("level", 0);
    const Signal in = noise (3000, 0.4, 9); Signal a = in, b = in;
    u.set ("mix", 0).settle(); u.run (a.data(), b.data(), 3000);
    between ("Mix 0: the input unchanged", largest (a, in), 0, 0);

    // A calculated cabinet written to a file and played from there is the cabinet.
    Unit cabinet ("cab.weave-412m"), player (kId);
    const Signal record = cabinet.impulse (2048).first;
    load (player, folder.wav (u8"cabinet.wav", { record }));
    between ("the response of a cabinet block, played from a file at the default settings, dB", db (largest (player.impulse (2048).first, record)), -400, -100);
}

void badFiles (Folder& folder)
{
    std::printf ("\nFiles that are no good\n");
    Unit u (kId); raw (u);
    const Signal h = noise (700, 0.5, 10);
    load (u, folder.wav (u8"good.wav", { h }));
    const Signal before = u.impulse (4096).first;
    const std::string missing = folder.write (u8"gone.wav", "x") + "x";
    struct Case { const char* name; std::string path, says; };
    for (const auto& c : { Case { "a text file named .wav", folder.write (u8"text.wav", "This is a text and not a recording."), "not a WAV" },
                           Case { "an empty file", folder.write (u8"empty.wav", ""), "not a WAV" },
                           Case { "a file that is not there", missing, "does not exist" },
                           Case { "four channels", folder.wav (u8"four.wav", { h, h, h, h }), "4 channels" },
                           Case { "silence", folder.wav (u8"silent.wav", { Signal (300) }), "silence" },
                           Case { "a header without sound", folder.wav (u8"nothing.wav", { Signal() }), "no audio" },
                           Case { "two paths", folder.wav (u8"a.wav", { h }) + "\n" + folder.wav (u8"b.wav", { h }), "" } })
    {
        std::string why;
        const bool ok = load (u, c.path, &why);
        yes (std::string (c.name) + " is refused: " + why.substr (0, 60), ! ok && ! why.empty() && why.find (c.says) != std::string::npos);
    }
    between ("the response before plays on", largest (u.impulse (4096).first, before), 0, 0);
    yes ("and is still described", dynamic_cast<mr::FileEffect&> (u.fx()).describeResource().rfind ("good.wav", 0) == 0);
    yes ("an empty path takes the file out", load (u, ""));
    between ("      and the signal passes unchanged", largest (u.impulse (4096).first, pulse (0, 4096)), 0, 0);
}

void changing (Folder& folder)
{
    std::printf ("\nChanging the file while sound plays\n");
    Unit first ("cab.weave-412m"), second ("cab.chapel-212");
    const std::string a = folder.wav (u8"first.wav", { first.impulse (2048).first }), b = folder.wav (u8"second.wav", { second.impulse (2048).first, first.impulse (2048).first });

    // What happens when: compared with a block that never changed and one that always had the new file.
    const auto play = [&] (const std::string& before, const std::string& after)
    {
        Unit u (kId, kFs, 64); load (u, before); u.settle();
        Signal l = noise (24000, 0.2, 11), r = l;
        u.run (l.data(), r.data(), 9600);
        if (after != before) load (u, after);
        u.run (l.data() + 9600, r.data() + 9600, 14400);
        return l;
    };
    const Signal old = play (a, a), now = play (b, b), changed = play (a, b);
    int start = 9600; while (start < 24000 && changed[(size_t) start] == old[(size_t) start]) ++start;
    int end = 23999; while (end > 9600 && std::abs (changed[(size_t) end] - now[(size_t) end]) < 1.0e-6f) --end;
    between ("samples until the new file starts to fade in", start - 9600, 31 * 64, 34 * 64);
    between ("ms until only the new file is heard", (end - 9600) / 48.0, 60, 80);

    const Turn files = [&] (Unit& u, double t) { static thread_local int last = -1; const int k = std::min (9, (int) (10 * t)); if (k != last || t == 0) { std::string e; u.fx().loadResource ((k & 1) != 0 ? b : a, e); u.fx().collectGarbage(); last = k; } };
    clicks ("another file ten times in a second", kId, [] (Unit&, double) {}, files, 10);
    const Turn loaded = [&] (Unit& u, double) { std::string e; u.fx().loadResource (a, e); };
    clicks ("Length", kId, loaded, [] (Unit& u, double t) { u.set ("length", 10 + 160 * t); }, 40);
    clicks ("Trim, Normalise and Invert switched", kId, loaded, [] (Unit& u, double t) { const int k = std::min (15, (int) (16 * t)); u.set ("trim", k & 1).set ("normalise", (k >> 1) & 1).set ("invert", (k >> 2) & 1); }, 16);

    // reset() in the middle of everything.
    Unit u (kId); load (u, a); u.settle();
    Signal l = noise (9000, 0.5, 12), r = l;
    u.run (l.data(), r.data(), 5000); load (u, b); u.run (l.data() + 5000, r.data() + 5000, 1500); u.set ("length", 60); u.settle();
    Signal quiet (9000), quietR (9000); u.run (quiet.data(), quietR.data(), 9000);
    double most = 0; for (size_t i = 0; i < quiet.size(); ++i) most = std::max ({ most, (double) std::abs (quiet[i]), (double) std::abs (quietR[i]) });
    between ("silence after reset() in the middle of a change", most, 0, 0);
    Unit fresh (kId); fresh.set ("length", 60); load (fresh, b);
    between ("and the new file at once, with the new length", largest (u.impulse (4096).first, fresh.impulse (4096).first), 0, 0);
}

void memory (Folder& folder)
{
    std::printf ("\nMemory, threads and time\n");
    const std::string a = folder.wav (u8"m1.wav", { noise (8000, 0.05, 13), noise (8000, 0.05, 14) }), b = folder.wav (u8"m2.wav", { noise (3000, 0.05, 15) }, 44100);
    Unit u (kId); load (u, a); u.settle();
    Signal l = noise (4800, 0.1, 16), r = noise (4800, 0.1, 17);
    // What was in use before is freed on the control thread, and only there.
    const auto round = [&] { std::string e; u.fx().loadResource (b, e); u.run (l.data(), r.data(), 4800); u.fx().loadResource (a, e); u.run (l.data(), r.data(), 4800); u.fx().collectGarbage(); };
    round(); round();
    const int before = alive;
    for (int k = 0; k < 20; ++k) round();
    between ("objects left behind by forty files", alive - before, 0, 0);

    std::string e;
    touched = 0;
    for (int k = 0; k < 10; ++k)
    {
        u.fx().loadResource ((k & 1) != 0 ? a : b, e);
        watching = true;
        for (int i = 0; i < 4800; i += 128) { u.fx().setParameter (2, 10.0f + (float) (i % 150)); u.run (l.data() + i, r.data() + i, std::min (128, 4800 - i)); if (i == 2560 && k == 5) u.fx().reset(); }
        watching = false;
    }
    between ("allocations and frees while playing, turning, taking files over and resetting", touched, 0, 0);

    // One thread plays, the other one loads files as fast as it can.
    std::atomic<bool> stop { false }; std::atomic<int> loads { 0 };
    u.settle();
    std::thread control ([&] { std::string why; for (int k = 0; ! stop; ++k) { u.fx().loadResource ((k & 1) != 0 ? a : b, why); u.fx().collectGarbage(); ++loads; } });
    double most = 0;
    for (int k = 0; k < 400 || (loads < 200 && k < 100000); ++k) { Signal p = noise (512, 0.1, 100 + (uint64_t) k), q = p; u.run (p.data(), q.data(), 512); for (size_t i = 0; i < 512; ++i) most = std::max (most, std::isfinite (p[i]) && std::isfinite (q[i]) ? (double) std::max (std::abs (p[i]), std::abs (q[i])) : 1.0e9); }
    stop = true; control.join();
    between ("files loaded meanwhile", loads, 200, 1.0e6);
    between ("largest sample while files change all the time", most, 0, 4);
    u.fx().loadResource (a, e); u.defaults();
    Unit same (kId); load (same, a);
    between ("afterwards the last file plays", largest (u.impulse (8192).first, same.impulse (8192).first), 0, 0);

    using Clock = std::chrono::steady_clock;
    Unit big (kId, kFs, 128); load (big, a); big.settle();
    const Signal x = noise (48000, 0.1, 18), y = noise (48000, 0.1, 19);
    double best = 1.0e9;
    for (int pass = 0; pass < 6; ++pass) { Signal p = x, q = y; const auto t0 = Clock::now(); big.run (p.data(), q.data(), 48000); best = std::min (best, std::chrono::duration<double> (Clock::now() - t0).count()); }
    between ("170 ms, stereo, % of one core", 100 * best, 0, 2);
    std::vector<double> least (750, 1.0e9);
    for (int pass = 0; pass < 25; ++pass)
    {
        Unit v (kId, kFs, 64); load (v, a); v.settle();
        Signal p = x, q = y;
        for (int i = 0; i < 750; ++i)
        {
            v.fx().setParameter (2, (float) (20 + i % 97));
            const auto t0 = Clock::now();
            v.run (p.data() + 64 * i, q.data() + 64 * i, 64);
            least[(size_t) i] = std::min (least[(size_t) i], std::chrono::duration<double, std::micro> (Clock::now() - t0).count());
        }
    }
    between ("longest 64 samples while Length turns, microseconds of 1333", *std::max_element (least.begin(), least.end()), 0, 130);
}
} // namespace

int main()
{
    Folder folder;
    withoutFile();
    contents (folder);
    rates (folder);
    controls (folder);
    badFiles (folder);
    changing (folder);
    memory (folder);
    return finish();
}
