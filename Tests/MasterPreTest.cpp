// The preamplifier of the output, and an empty place that is deleted. Off it changes nothing; on it is as loud as before, however hard it is driven, and each of
// its three kinds has overtones of its own.
#include "../Source/dsp/Catalog.h"
#include "../Source/engine/Engine.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace mr;
namespace
{
int total = 0, failed = 0;
void check (const std::string& what, bool ok, const std::string& found = {}) { ++total; failed += ! ok; std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what.c_str(), found.empty() ? "" : "   ", found.c_str()); }
double db (double x) { return 20.0 * std::log10 (std::max (1.0e-9, x)); }
using Samples = std::vector<float>;
struct Rig
{
    Engine e; double fs; explicit Rig (const Registry& r, double rate = 48000.0) : e (r), fs (rate) { GlobalSettings g; g.limiter = false; e.setGlobals (g); e.prepare (fs, 128); RigState s; s.rows[0].source = RowSource::guitarStereo; s.rows[0].sink = RowSink::main; e.load (s); std::vector<float> none ((size_t) fs, 0.0f); run (none); }
    void pre (bool on, int type, float drive, float tone = 0.0f, float level = 0.0f) { auto g = e.globals(); g.mainPre = { on, type, drive, tone, level }; e.setGlobals (g); }
    Samples run (const Samples& x) { Samples y; y.reserve (x.size()); for (size_t at = 0; at + 128 <= x.size(); at += 128) { float l[128], r[128], a[128], b[128], none[128] {}; for (int i = 0; i < 128; ++i) l[i] = x[at + (size_t) i]; const float* ins[] { l, l, none, none, none, none }; float* outs[] { r, a, b, none }; AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = 128; e.process (io); y.insert (y.end(), r, r + 128); } return y; }
};
Samples sine (double hz, double amp, double seconds, double fs = 48000.0) { Samples x ((size_t) (seconds * fs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (amp * std::sin (6.283185307179586 * hz * (double) i / fs)); return x; }
Samples chord (double seconds) { Samples x ((size_t) (seconds * 48000.0)); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / 48000.0, s = std::fmod (t, 0.5); double v = 0.0; for (const double f : { 110.0, 164.8, 220.0, 277.2, 329.6 }) v += std::sin (6.283185307179586 * f * t) + 0.4 * std::sin (6.283185307179586 * 2.0 * f * t); x[i] = (float) (0.045 * std::exp (-2.0 * s) * v); } return x; }
double rms (const Samples& x, double from) { double s = 0; size_t n = 0; for (size_t i = (size_t) (from * (double) x.size()); i < x.size(); ++i, ++n) s += (double) x[i] * x[i]; return std::sqrt (s / (double) std::max<size_t> (1, n)); }
double line (const Samples& x, double hz, double fs = 48000.0) { double a = 0, b = 0, w = 0; const size_t from = x.size() / 2; for (size_t i = from; i < x.size(); ++i) { const double h = 0.5 - 0.5 * std::cos (6.283185307179586 * (double) (i - from) / (double) (x.size() - from)), p = 6.283185307179586 * hz * (double) i / fs; a += h * x[i] * std::cos (p); b += h * x[i] * std::sin (p); w += h; } return 2.0 * std::hypot (a, b) / w; }
}

int main()
{
    Registry reg; registerAll (reg); const char* const names[] { "Console", "Tube", "Tape" }; const auto x = chord (2.0);
    { Rig a (reg), b (reg); b.pre (false, 1, 9.0f, 4.0f, 6.0f); const auto p = a.run (x), q = b.run (x); check ("off, not one bit is changed, wherever its dials are", p == q); b.pre (true, 0, 5.0f); b.run (x); b.pre (false, 0, 5.0f); b.run (sine (100, 0, 1.0)); a.run (x); a.run (sine (100, 0, 1.0)); check ("  and again once it has been switched off", a.run (x) == b.run (x)); }
    for (int type = 0; type < 3; ++type)
    {
        double loud = 0.0; for (const float d : { 0.0f, 3.0f, 6.0f, 10.0f }) { Rig r (reg); r.pre (true, type, d); r.run (x); const double v = db (rms (r.run (x), 0.0)) - db (rms (x, 0.0)); if (std::abs (v) > std::abs (loud)) loud = v; } check (std::string (names[type]) + ": as loud as without it at every Drive", std::abs (loud) < 2.5, std::to_string (loud) + " dB at most");
        const auto grit = [&] (float d, double hz, double amp) { Rig r (reg); r.pre (true, type, d); const auto s = sine (hz, amp, 1.0); r.run (s); const auto y = r.run (s); double h = 0; for (int k = 2; k < 8; ++k) h += std::pow (line (y, k * hz), 2); return std::array<double, 3> { db (std::sqrt (h)) - db (line (y, hz)), db (line (y, 2 * hz)) - db (line (y, hz)), db (line (y, 3 * hz)) - db (line (y, hz)) }; };
        const auto soft = grit (0.0f, 220.0, 0.25), mid = grit (4.0f, 220.0, 0.25), hard = grit (10.0f, 220.0, 0.25); check (std::string (names[type]) + ": nearly clean at the start, full at the end", soft[0] < -28.0 && mid[0] > soft[0] + 3.0 && hard[0] > mid[0] + 3.0, std::to_string (soft[0]) + ", " + std::to_string (mid[0]) + ", " + std::to_string (hard[0]) + " dB");
        if (type == 0) { const auto low = grit (4.0f, 50.0, 0.25); check ("  its iron: a low note has more of them than a high one", low[2] > mid[2] + 3.0, std::to_string (low[2]) + " against " + std::to_string (mid[2])); } if (type == 1) check ("  even ones above all", mid[1] > mid[2] + 6.0, std::to_string (mid[1]) + " against " + std::to_string (mid[2])); if (type == 2) { const auto top = grit (6.0f, 3000.0, 0.25), low = grit (6.0f, 300.0, 0.25); check ("  odd ones, and the highs are full first", low[2] > low[1] + 6.0 && top[2] > low[2] + 2.0, std::to_string (top[2]) + " at 3 kHz, " + std::to_string (low[2]) + " at 300 Hz"); }
        const auto at = [&] (float tone, double hz) { Rig r (reg); r.pre (true, type, 1.0f, tone); const auto s = sine (hz, 0.1, 1.0); r.run (s); return db (rms (r.run (s), 0.0)) - db (rms (s, 0.0)); }; const double bright = at (5.0f, 8000.0) - at (5.0f, 100.0), dark = at (-5.0f, 8000.0) - at (-5.0f, 100.0); check ("  Tone turns it bright and dark", bright > 5.0 && dark < -5.0, std::to_string (bright) + ", " + std::to_string (dark) + " dB");
        for (const double fs : { 44100.0, 96000.0, 192000.0 }) { Rig r (reg, fs); r.pre (true, type, 10.0f, 5.0f, 12.0f); auto s = sine (60.0, 1.0, 1.0, fs); for (size_t i = 0; i < s.size(); i += 997) s[i] = 20.0f; const auto y = r.run (s); float most = 0; bool good = true; for (float v : y) { good = good && std::isfinite (v); most = std::max (most, std::abs (v)); } if (! good || most > 60.0f) check ("  stays in bounds at " + std::to_string (fs), false, std::to_string (most)); }
    }
    {
        // Switched, turned and changed while a tone plays: the band above 5 kHz stays empty.
        const auto s = sine (150.0, 0.25, 0.25); double worst = 0; Rig r (reg); r.pre (true, 0, 1.0f); r.run (sine (150.0, 0.25, 1.0)); double k = 1.0 - std::exp (-6.283185307179586 * 5000.0 / 48000.0), a = 0, b = 0, c = 0; int step = 0; Samples y; double phase = 0; const auto play = [&] (double seconds) { Samples in ((size_t) (seconds * 48000.0) / 128 * 128); for (float& v : in) { v = (float) (0.25 * std::sin (phase)); phase += 6.283185307179586 * 150.0 / 48000.0; } const auto o = r.run (in); y.insert (y.end(), o.begin(), o.end()); }; play (0.5);
        for (const auto& [on, type, drive] : { std::tuple (false, 0, 1.0f), std::tuple (true, 0, 1.0f), std::tuple (true, 2, 1.0f), std::tuple (true, 1, 1.0f), std::tuple (true, 1, 3.0f), std::tuple (true, 0, 0.0f), std::tuple (false, 0, 0.0f) }) { r.pre (on, type, drive); play (0.3); ++step; }
        for (size_t i = 0; i < y.size(); ++i) { double v = y[i]; a += k * (v - a); v -= a; b += k * (v - b); v -= b; c += k * (v - c); v -= c; if (i > 9600) worst = std::max (worst, std::abs (v)); } check ("no click when it is switched, turned or changed", db (worst) < -46.0, std::to_string (db (worst)) + " dBFS above 5 kHz");
    }
    {
        // An empty place.
        Engine e (reg); e.prepare (48000.0, 128); RigState s; s.rows[0].source = RowSource::guitarStereo; s.rows[0].sink = RowSink::main; e.load (s); const auto a = e.addBlock ("drive.moss", { 0, 1 }), b = e.addBlock ("delay.clear", { 0, 4 }), c = e.addBlock ("reverb.open-hall", { 0, 6 }); const auto col = [&] (BlockId id) { for (const auto& x : e.state().blocks) if (x.id == id) return x.cell.column; return -1; };
        check ("three empty places in a row can go", e.emptyAt ({ 0, 3 }) == 2 && e.emptyAt ({ 0, 1 }) == 0 && e.emptyAt ({ 0, 9 }) == 0 && e.emptyAt ({ 1, 2 }) == 0); check ("  what stands behind them moves up, together", e.closeGap ({ 0, 2 }) && col (a) == 1 && col (b) == 2 && col (c) == 4); e.undo(); check ("  one undo brings them back", col (b) == 4 && col (c) == 6);
        Link l; l.boundary = 5; l.fromRow = 0; l.toRow = 1; e.setLink (l); check ("nothing passes a split: only what stands in front of it moves", e.closeGap ({ 0, 2 }) && col (b) == 2 && col (c) == 6); check ("  behind it a gap reaches to the split at most", e.emptyAt ({ 0, 5 }) == 1);
    }
    std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
