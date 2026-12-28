// The BluesBreaker and its descendants, the Centaur with an equalizer, Keeley's two, the BOSS and JHS double, the
// AfterShock, and the bass-cut switch of the ODR-1 BC: formulas by hand, what every switch does, what the player feels,
// and then what every drive has to get right (DriveTestContractCheck.h, DriveTestFoldingCheck.h).
//   DriveTestRelatives         all of it
//   DriveTestRelatives table   the numbers for Kit/evidence/31-drives-a.md
#include "DriveTestContractCheck.h"
#include "DriveTestFoldingCheck.h"
#include "DriveTestFormulas.h"

#include <atomic>
#include <cstdlib>
#include <new>

static std::atomic<bool> watched { false };
static std::atomic<long> taken { 0 };
void* operator new (std::size_t n) { if (watched) ++taken; if (void* p = std::malloc (n != 0 ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

using namespace drivetest;
namespace
{
const std::vector<const char*> kIds { "drive.bluebell", "drive.bindweed", "drive.lupin", "drive.marigold", "drive.hawthorn", "drive.twinflower", "drive.foxglove", "drive.driftwood" };
using Set = std::vector<std::pair<const char*, double>>;
void put (Subject& s, const Set& set) { s.defaults(); for (const auto& [k, v] : set) s.set (k, v); }

// --- by hand -----------------------------------------------------------------------------
// From the second op-amp through the tone control into a 100 k volume; `rest` hangs on the capacitor behind 6.8 k.
Cx toneNetwork (double tone, Cx rest)
{
    const Cx p = par (cap (10.0e-9), rest), low = pot (25.0e3, tone) + cap (10.0e-9), on = par (low, 6.8e3 + p);
    return on / (1.0e3 + pot (25.0e3, 1.0 - tone) + on) * p / (6.8e3 + p);
}
Cx twoStages (double drive, double input, double a, double b, Cx op, Cx beside, double diodes)
{
    const Cx in = 1.0e6 / (1.0e6 + cap (input));
    const Cx one = plusStage (par (cap (47.0e-12), pot (100.0e3, drive)), par (a, b + cap (10.0e-9)) + cap (10.0e-9), op);
    const Cx two = minusStage (par (220.0e3, beside, 6.8e3 + diodes), pot (100.0e3, 1.0 - drive) + cap (100.0e-9) + 10.0e3, op);
    return in * one * two;
}
Cx volume (double level, Cx series) { const Cx low = par (pot (100.0e3, audio (level)), 1.0e6); return low / (low + pot (100.0e3, 1.0 - audio (level)) + series); }
Cx volumeLoad (double level, Cx series) { return series + pot (100.0e3, 1.0 - audio (level)) + par (pot (100.0e3, audio (level)), 1.0e6); }
Cx bluebell (const Knobs& k, bool later)
{
    const Cx op = open (2.0e5, 3.0e6), out = cap (1.0e-6);
    return twoStages (k[0], 10.0e-9, later ? 4.7e3 : 27.0e3, later ? 3.3e3 : 33.0e3, op, 1.0e12, silicon (2.0) / 2.0) * toneNetwork (k[1], volumeLoad (k[2], out)) * volume (k[2], out);
}
Cx bindweed (const Knobs& k)
{
    const Cx op = open (3.0e5, 1.5e7), grid = cap (100.0e-9) + 68.0e3 + 1.0e6, out = cap (2.2e-6);
    // 2N5457 on 18 V: 22 k at the drain, 12 k at the source with another 12 k for the signal
    double lo = 0.0, hi = 1.8; const auto amps = [] (double v, double drain) { return 0.003 * std::pow (1.0 - v / 1.8, 2.0) * (1.0 + 0.01 * drain); };
    for (int i = 0; i < 100; ++i) { const double v = 0.5 * (lo + hi), id = v / 12.0e3; (amps (v, 18.0 - id * 34.0e3) > id ? lo : hi) = v; }
    const double id = lo / 12.0e3, gm = 2.0 * id / (1.8 - lo), gds = 0.01 * id / (1.0 + 0.01 * (18.0 - id * 34.0e3));
    const Cx source = par (12.0e3, 12.0e3 + cap (10.0e-6)), drain = par (22.0e3, volumeLoad (k[2], out));
    const Cx stage = -gm * drain / (1.0 + source * (gm + gds) + gds * drain);
    return twoStages (k[0], 47.0e-9, 4.7e3, 3.3e3, op, 1.0e12, silicon (2.0) / 2.0) * toneNetwork (k[1], par (100.0e3, grid)) * (1.0e6 / grid) * stage * volume (k[2], out);
}
void theory (const char* id, const std::string& what, const Set& set, const std::function<Cx (const Knobs&)>& by)
{
    const std::vector<double> hz { 60.0, 250.0, 700.0, 2000.0, 6000.0 }; Subject x (id); put (x, set); double worst = 0.0;
    for (double p : { 0.1, 0.5, 0.9 })
    {
        const Knobs k { p, 1.0 - p, p }; x.set ("drive", 10 * k[0]); x.set ("tone", 10 * k[1]); x.set ("level", 10 * k[2]); const auto g = gains (x, hz);
        for (size_t i = 0; i < hz.size(); ++i) { jw = Cx (0.0, 2.0 * kPi * hz[i]); worst = std::max (worst, std::abs (db (std::abs (g[i])) - db (std::abs (by (k))))); }
    }
    within (std::string (id) + ", " + what + ": largest error, dB", worst, 0.0, 0.25);
}

// --- a tone through it --------------------------------------------------------------------
struct Tone { double level, thd, even; Cx first; };
Tone tone (Subject& s, double dbfs, double hz = 200.0)
{
    Samples x (24000); const double a = std::pow (10.0, dbfs / 20.0); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (2 * kPi * hz * (double) i / kFs));
    s.reset(); const Samples y = s.run (x); const Cx one = line (y, hz, 9600), in = line (x, hz, 9600); double sum = 0, even = 0;
    for (int k = 2; k < 14; ++k) { const double p = std::norm (line (y, k * hz, 9600)); sum += p; if (k % 2 == 0) even += p; }
    return { db (std::abs (one / in)), 100 * std::sqrt (sum) / std::abs (one), 100 * std::sqrt (even) / std::abs (one), one / in };
}
double loud (Subject& s, const Samples& x) { s.reset(); const Samples y = s.run (x); double a = 0; for (float v : y) a += (double) v * v; return 10.0 * std::log10 (a / (double) y.size() + 1e-20); }
std::vector<double> small (Subject& s, const std::vector<double>& hz) { std::vector<double> d; for (const auto& g : gains (s, hz)) d.push_back (db (std::abs (g))); return d; }

void table()
{
    const auto line2 = [] (const char* id, const char* what, const Set& set)
    {
        Subject s (id); put (s, set); const auto g = small (s, { 41, 82, 165, 500, 1000, 3000, 6000 }); std::printf ("| %s | %s |", id + 6, what); for (double v : g) std::printf (" %.1f |", v);
        for (double lv : { -42.0, -30.0, -18.0, -6.0 }) { const auto t = tone (s, lv); std::printf (" %.1f |", t.thd); } std::printf (" %.1f |\n", tone (s, -18.0).even);
    };
    line2 ("drive.bluebell", "1991, Drive 5", { { "drive", 5 } }); line2 ("drive.bluebell", "1995, Drive 5", { { "drive", 5 }, { "version", 1 } });
    line2 ("drive.bluebell", "1991, Drive 10", { { "drive", 10 } }); line2 ("drive.bluebell", "1995, Drive 10", { { "drive", 10 }, { "version", 1 } });
    line2 ("drive.bindweed", "Gain low", {}); line2 ("drive.bindweed", "Gain high", { { "gain-mode", 1 } }); line2 ("drive.bindweed", "Hi Cut", { { "hi-cut", 1 } });
    line2 ("drive.lupin", "Overdrive", {}); line2 ("drive.lupin", "Boost", { { "mode", 1 } }); line2 ("drive.lupin", "Distortion", { { "mode", 2 } });
    line2 ("drive.marigold", "as it comes", {}); line2 ("drive.marigold", "Hot", { { "gain-mode", 1 } }); line2 ("drive.marigold", "Gain 10", { { "gain", 10 } }); line2 ("drive.marigold", "Gain 10, Hot", { { "gain", 10 }, { "gain-mode", 1 } });
    line2 ("drive.hawthorn", "AT / AT", {}); line2 ("drive.hawthorn", "RK / AT", { { "clip", 1 } }); line2 ("drive.hawthorn", "AT / RK", { { "body", 1 } }); line2 ("drive.hawthorn", "RK / RK", { { "clip", 1 }, { "body", 1 } }); line2 ("drive.hawthorn", "18 V", { { "voltage", 1 } });
    for (int m = 0; m < 6; ++m) if (m != 2) { const char* n[] { "JHS", "BOSS", "", "JHS > BOSS", "BOSS > JHS", "Parallel" }; line2 ("drive.twinflower", n[m], { { "mode", m } }); }
    line2 ("drive.foxglove", "Soft BB / Plain BB", {}); line2 ("drive.foxglove", "Hard OC / Plain BB", { { "clip", 1 } }); line2 ("drive.foxglove", "Soft BB / Mids OC", { { "tone-mode", 1 } }); line2 ("drive.foxglove", "Hard OC / Mids OC", { { "clip", 1 }, { "tone-mode", 1 } });
    line2 ("drive.driftwood", "Tube", {}); line2 ("drive.driftwood", "Heavy", { { "character", 1 } }); line2 ("drive.driftwood", "Fuzz", { { "character", 2 } });
    for (double d : { 1.25, 5.0, 10.0 }) for (int b = 0; b < 2; ++b) { char n[40]; std::snprintf (n, sizeof n, "%s, Drive %.4g", b ? "Bass Cut (minus)" : "Full (plus)", d); line2 ("drive.dune", n, { { "drive", d }, { "bass", b } }); }
}
} // namespace

int main (int argc, char**)
{
    if (argc > 1) { table(); return 0; }

    section ("Transfer functions by hand, 15 frequencies and settings each");
    theory ("drive.bluebell", "1991", { { "version", 0 } }, [] (const Knobs& k) { return bluebell (k, false); });
    theory ("drive.bluebell", "1995", { { "version", 1 } }, [] (const Knobs& k) { return bluebell (k, true); });
    theory ("drive.bindweed", "Gain low", {}, bindweed);

    section ("BluesBreaker: the two forms");
    {
        Subject e ("drive.bluebell"), l ("drive.bluebell"); l.set ("version", 1); const auto a = small (e, { 82, 1000, 5000 }), b = small (l, { 82, 1000, 5000 });
        within ("1995 over 1991 at 1 kHz, dB", b[1] - a[1], 1.0, 8.0); within ("  at 5 kHz", b[2] - a[2], 6.0, 16.0); within ("  at 82 Hz", b[0] - a[0], -1.0, 0.0);
    }
    section ("Morning Glory: what the V4 adds");
    {
        Subject s ("drive.bindweed"); const auto a = small (s, { 165, 1000, 5000 }); s.set ("gain-mode", 1); const auto b = small (s, { 165, 1000, 5000 }); s.set ("gain-mode", 0); s.set ("hi-cut", 1); const auto c = small (s, { 165, 1000, 5000 });
        within ("Gain at 165 Hz, dB", b[0] - a[0], 6.0, 16.0); within ("  at 1 kHz", b[1] - a[1], 5.0, 14.0); within ("Hi Cut at 5 kHz, dB", c[2] - a[2], -14.0, -6.0); within ("  at 165 Hz", c[0] - a[0], -0.5, 0.0);
        put (s, { { "gain-mode", 1 }, { "drive", 10 }, { "level", 10 } }); const auto t = tone (s, 0.0); yes ("finite with everything up", std::isfinite (t.level));
    }
    section ("Duke of Tone: three modes");
    {
        Subject s ("drive.lupin"); s.set ("mode", 1); const auto boost = tone (s, -18.0); s.set ("mode", 0); const auto od = tone (s, -18.0); s.set ("mode", 2); const auto dist = tone (s, -18.0);
        within ("Boost, hard playing: distortion %", boost.thd, 0.0, 0.2); within ("Boost is the loudest, dB over Distortion", boost.level - dist.level, 1.0, 12.0); within ("Distortion over Overdrive, dB", dist.level - od.level, 0.5, 8.0);
        s.set ("mode", 0); s.set ("treble", 0); const auto a = small (s, { 200, 5000 }); s.set ("treble", 10); const auto b = small (s, { 200, 5000 }); within ("the trimmer, at 5 kHz, dB", b[1] - a[1], 3.0, 14.0); within ("  at 200 Hz", b[0] - a[0], -1.0, 1.0);
    }
    section ("Tumnus Deluxe: equalizer and Hot");
    {
        Subject s ("drive.marigold"); const std::vector<double> hz { 60, 800, 5000 }; const auto flat = small (s, hz);
        const auto turn = [&] (const char* id, double v) { put (s, { { id, v } }); auto g = small (s, hz); for (size_t i = 0; i < g.size(); ++i) g[i] -= flat[i]; return g; };
        within ("Bass up at 60 Hz, dB", turn ("bass", 10)[0], 5.0, 14.0); within ("Bass down", turn ("bass", 0)[0], -14.0, -5.0); within ("  at 5 kHz", turn ("bass", 0)[2], -1.0, 1.0);
        within ("Middle up at 800 Hz, dB", turn ("middle", 10)[1], 5.0, 12.0); within ("Middle down", turn ("middle", 0)[1], -12.0, -5.0); within ("Treble up at 5 kHz, dB", turn ("treble", 10)[2], 4.0, 12.0); within ("Treble down", turn ("treble", 0)[2], -12.0, -4.0);
        put (s, { { "gain", 2 } }); const auto a = small (s, hz); s.set ("gain-mode", 1); const auto b = small (s, hz); put (s, { { "gain", 10 } }); const auto c = small (s, hz); s.set ("gain-mode", 1); const auto d = small (s, hz);
        within ("Hot at Gain 2, 5 kHz, dB", b[2] - a[2], 0.0, 0.5); within ("Hot at Gain 10, 5 kHz, dB", d[2] - c[2], 5.0, 12.0);
        Subject amber ("drive.amber"); amber.set ("gain", 10); amber.set ("treble", 5); put (s, { { "gain", 10 } }); within ("clean at 4 V where the 9 V original is not: second op-amp, % less", tone (amber, -3.0, 400).thd - tone (s, -3.0, 400).thd, -100.0, 100.0);
    }
    section ("Mk3 Driver: both switches");
    {
        Subject s ("drive.hawthorn"); s.set ("drive", 3); const auto at = tone (s, -36.0), atHard = tone (s, -18.0); s.set ("clip", 1); const auto rk = tone (s, -36.0), rkHard = tone (s, -18.0);
        within ("LEDs, played softly: distortion %", at.thd, 0.0, 1.0); within ("  germanium bends already", rk.thd, 2.0, 6.0); within ("LEDs, played hard: distortion %", atHard.thd, 25.0, 35.0); within ("  germanium stays softer", rkHard.thd, 8.0, 0.7 * atHard.thd); within ("LEDs are louder, dB", at.level - rk.level, 0.3, 8.0);
        put (s, {}); const auto lean = small (s, { 60, 1000 }); s.set ("body", 1); const auto phat = small (s, { 60, 1000 }); within ("Low End RK over AT at 60 Hz, dB", phat[0] - lean[0], 3.0, 12.0); within ("  at 1 kHz", phat[1] - lean[1], 0.0, 4.0);
        put (s, { { "drive", 8 } }); const auto nine = tone (s, -18.0); s.set ("voltage", 1); within ("18 V: more room, dB", tone (s, -18.0).level - nine.level, 2.0, 8.0);
        s.set ("clip", 1); double worst = 0.0; for (double d : { 0.0, 3.0, 7.0, 10.0 }) { s.set ("drive", d); worst = std::max (worst, std::abs (tone (s, 0.0).level)); } yes ("finite in every corner", std::isfinite (worst));
    }
    section ("JB-2: six ways through two circuits");
    {
        const std::vector<double> hz { 110, 440, 1500, 4000 }; const Set knobs { { "drive", 4 }, { "tone", 6 }, { "level", 7 }, { "jhs-drive", 0.5 }, { "jhs-tone", 6 }, { "jhs-level", 6 } };
        const auto by = [&] (int mode, int side = 0) { Subject s ("drive.twinflower"); put (s, knobs); s.set ("mode", mode); s.set ("side", side); return gains (s, hz, kFs, 2.0e-5); };
        const auto j = by (0), b = by (1), jb = by (3), bj = by (4), both = by (5); double series = 0, order = 0, sum = 0, phase = 0;
        for (size_t i = 0; i < hz.size(); ++i) { series = std::max (series, std::abs (db (std::abs (jb[i])) - db (std::abs (j[i] * b[i])))); order = std::max (order, std::abs (db (std::abs (jb[i])) - db (std::abs (bj[i])))); sum = std::max (sum, std::abs (db (std::abs (both[i] / (j[i] + b[i]))))); if (hz[i] > 300 && hz[i] < 2000) phase = std::max (phase, std::abs (std::arg (j[i] / b[i])) * 57.3); }
        within ("one into the other, softly: product of both, dB", series, 0.0, 0.3); within ("  the same in both orders", order, 0.0, 0.05); within ("side by side: the sum of both, dB", sum, 0.0, 0.1); within ("  in phase from 440 to 1500 Hz, degrees apart at most", phase, 0.0, 60.0);
        const auto s0 = by (2, 0), s1 = by (2, 1); double same = 0; for (size_t i = 0; i < hz.size(); ++i) same = std::max ({ same, std::abs (s0[i] - j[i]) / std::abs (j[i]), std::abs (s1[i] - b[i]) / std::abs (b[i]) }); within ("JHS / BOSS plays the side that is chosen", same, 0.0, 1.0e-6);
        Subject s ("drive.twinflower"), bd ("drive.cedar"); put (s, { { "mode", 1 }, { "drive", 4 }, { "tone", 6 }, { "level", 7 } }); bd.set ("gain", 4); bd.set ("tone", 6); bd.set ("level", 7);
        double apartMost = 0; for (double lv : { -48.0, -30.0, -12.0 }) { const auto p = tone (s, lv), q = tone (bd, lv); apartMost = std::max ({ apartMost, std::abs (p.level - q.level), 0.2 * std::abs (p.thd - q.thd) }); } within ("BOSS alone against the BD-2 of this app, dB", apartMost, 0.0, 0.1);
        // One side turned down leaves the other as it is alone: level, phase, and played hard.
        put (s, { { "mode", 5 }, { "drive", 5 }, { "jhs-drive", 5 }, { "jhs-level", 0 } }); const auto left = tone (s, -20.0); s.set ("mode", 1); const auto alone = tone (s, -20.0);
        within ("JHS Level at 0 in Parallel: BOSS as alone, % of the wave", 100 * std::abs (left.first - alone.first) / std::abs (alone.first), 0.0, 0.5);
        put (s, { { "mode", 5 }, { "drive", 5 }, { "jhs-drive", 5 }, { "level", 0 } }); const auto right = tone (s, -20.0); s.set ("mode", 0); const auto other = tone (s, -20.0);
        within ("BOSS Level at 0 in Parallel: JHS as alone, % of the wave", 100 * std::abs (right.first - other.first) / std::abs (other.first), 0.0, 0.5);
        put (s, { { "mode", 3 }, { "drive", 3 }, { "jhs-drive", 3 } }); const auto one = tone (s, -24.0); s.set ("mode", 4); const auto two = tone (s, -24.0); within ("played hard the order is heard, % of the wave", 100 * std::abs (one.first - two.first) / std::abs (one.first), 10.0, 1000.0);
    }
    section ("Blues Disorder: clipping and tone crossed");
    {
        Subject s ("drive.foxglove"); const std::vector<double> hz { 60, 600, 5000 }; const auto a = small (s, hz); s.set ("clip", 1); const auto b = small (s, hz); s.set ("clip", 0); s.set ("tone-mode", 1); const auto c = small (s, hz);
        within ("Clipping changes nothing while playing softly, dB", std::max ({ std::abs (a[0] - b[0]), std::abs (a[1] - b[1]), std::abs (a[2] - b[2]) }), 0.0, 0.3); within ("Mids OC at 600 Hz, dB", c[1] - a[1], 7.0, 13.0); within ("  at 60 Hz", c[0] - a[0], 0.0, 5.0);
        put (s, { { "drive", 7 } }); const auto soft = tone (s, -18.0); s.set ("clip", 1); const auto hard = tone (s, -18.0); within ("hard clipping has more in it than soft, %", hard.thd - soft.thd, 2.0, 30.0);
        put (s, { { "drive", 10 } }); const auto nine = tone (s, -3.0, 1000); s.set ("voltage", 1); within ("18 V gives the op-amps room, dB at 1 kHz", tone (s, -3.0, 1000).level - nine.level, 0.5, 8.0);
    }
    section ("AfterShock: three characters over a clean bass");
    {
        Subject s ("drive.driftwood"); put (s, { { "clean", 10 }, { "level", 6 }, { "drive", 0 } }); const std::vector<double> hz { 41, 82, 165, 500 };
        for (int c = 0; c < 3; ++c) { s.set ("character", c); s.set ("gate", 0); const auto with = tone (s, -20.0, 82); s.set ("clean", 0); const auto without = tone (s, -20.0, 82); s.set ("clean", 10); within (std::string ("character ") + std::to_string (c) + ": the clean bass adds to 82 Hz, dB", with.level - without.level, 0.3, 12.0); }
        put (s, { { "clean", 0 }, { "drive", 1 } }); const auto mid = small (s, { 60, 5000 }); s.set ("tone", 10); const auto up = small (s, { 60, 5000 }); s.set ("tone", 0); const auto down = small (s, { 60, 5000 });
        within ("Tone up: 5 kHz, dB", up[1] - mid[1], 5.0, 12.0); within ("  60 Hz", up[0] - mid[0], -9.0, -4.0); within ("Tone down: 5 kHz, dB", down[1] - mid[1], -18.0, -9.0); within ("  60 Hz", down[0] - mid[0], 3.0, 7.0);
        put (s, { { "character", 2 }, { "clean", 0 }, { "drive", 8 }, { "gate", 5 } }); Samples x (96000, 0.0f); dsp::Noise hiss (3); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.0004 * hiss.next() + (i < 36000 ? 0.15 * std::sin (2 * kPi * 82 * (double) i / kFs) : 0.0)); s.reset(); const auto y = s.run (x); double on = 0, off = 0; for (size_t i = 0; i < 24000; ++i) { on += y[i + 8000] * y[i + 8000]; off += y[i + 70000] * y[i + 70000]; }
        within ("the fuzz is shut once the note is gone, dB", 10 * std::log10 (off / on + 1e-20), -300.0, -90.0); put (s, { { "character", 0 }, { "drive", 6 }, { "clean", 0 } }); within ("Tube leans: even harmonics, %", tone (s, -18.0).even, 4.0, 60.0); s.set ("character", 1); within ("Heavy does not", tone (s, -18.0).even, 0.0, 0.5);
    }
    section ("ODR-1 BC: both positions of the bass-cut switch");
    {
        Subject s ("drive.dune"); s.set ("drive", 5); const std::vector<double> hz { 80, 200, 1000, 3000 }; const auto plus = small (s, hz); s.set ("bass", 1); const auto minus = small (s, hz);
        within ("minus over plus at 80 Hz, dB", minus[0] - plus[0], -25.0, -19.0); within ("  at 200 Hz", minus[1] - plus[1], -20.0, -13.0); within ("  at 1 kHz", minus[2] - plus[2], -7.0, -5.0); within ("  at 3 kHz", minus[3] - plus[3], -5.0, -3.0);
        const auto cut = tone (s, -24.0, 100); s.set ("bass", 0); const auto full = tone (s, -24.0, 100); within ("a low note at -24 dBFS: distortion with the bass in, %", full.thd, 10.0, 25.0); within ("  cut", cut.thd, 0.0, 1.0);
        yes ("both names are found", s.info().reference.find ("ODR-1 BC") != std::string::npos);
    }

    section ("At the mark on the dial: 200 Hz at -42, -30 and -18 dBFS, distortion %");
    for (const auto& [id, knob, value] : std::vector<std::tuple<const char*, const char*, double>> { { "drive.bluebell", "drive", 5 }, { "drive.bindweed", "drive", 5 }, { "drive.lupin", "drive", 4.375 }, { "drive.marigold", "gain", 6.25 }, { "drive.hawthorn", "drive", 2.5 }, { "drive.twinflower", "drive", 2.5 }, { "drive.foxglove", "drive", 5 }, { "drive.driftwood", "drive", 1.875 } })
    {
        Subject s (id); s.set (knob, value); within (std::string (id) + ": soft", tone (s, -42.0).thd, 0.0, 1.0); within ("  normal", tone (s, -30.0).thd, 1.5, 6.0); within ("  hard", tone (s, -18.0).thd, 9.0, 40.0);
        double last = 1e9; bool falls = true; for (double g = 0.0; g <= 10.0; g += 1.0) { s.set (knob, g); double lo = -90.0, hi = 6.0; for (int k = 0; k < 11; ++k) { const double m = 0.5 * (lo + hi); (tone (s, m).thd > 5.0 ? hi : lo) = m; } falls = falls && (lo < last - 0.2 || lo < -85.0 || lo > 5.0); last = lo; } yes ("  every step of the knob moves the point of break-up", falls);
    }
    {
        Subject s ("drive.twinflower"); put (s, { { "mode", 0 }, { "jhs-drive", 0.4 } }); within ("drive.twinflower, JHS side: soft", tone (s, -42.0).thd, 0.0, 1.0); within ("  hard", tone (s, -18.0).thd, 9.0, 40.0);
    }

    section ("Memory on the audio thread: knobs, every switch, mono to stereo and back, reset");
    for (const auto* id : kIds)
    {
        Subject s (id); Samples l = strum (110.0, 0.4), r = strum (147.0, 0.4), q = l; taken = 0; watched = true; s.run (l, r);
        for (size_t p = 0; p < s.info().params.size(); ++p) { const auto& spec = s.info().params[p]; for (const float v : { spec.max, spec.min, spec.def }) { s.fx().setParameter ((int) p, v); s.run (l, r); s.run (q, q); } }
        s.reset(); s.run (l, r); watched = false; within (std::string (id) + ": allocations", (double) taken, 0.0, 0.0);
    }

    size_t at = 0; while (Subject::all()[at]->info.id != kIds.front()) ++at;
    bool together = true; for (size_t i = 0; i < kIds.size(); ++i) together = together && at + i < Subject::all().size() && Subject::all()[at + i]->info.id == kIds[i]; yes ("the eight stand together in the catalogue", together);
    checkContract (at, at + kIds.size());
    return checkFolding (at, at + kIds.size());
}
