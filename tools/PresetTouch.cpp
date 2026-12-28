// Finds how far the gains of each guitar preset have to go down so that its scenes are what tools/dev/preset-touch.txt says.
//   PresetTouch tools/dev/preset-touch.txt [part of a name] > Source/plugin/Touch.inc        what was found is told on the other channel
//   PresetTouch --now [group or part of a name]     how driven every scene of the presets for strings is as they stand: at -12 dBFS, at -22
// Two strings, a fifth, are held at -12 dBFS and at -22: everything that is not one of the two, against the two. Only what
// drives plays: a chorus or an octave makes other tones as well and is no dirt.
#include "../Source/dsp/Catalog.h"
#include "../Source/engine/Engine.h"
#include "../Source/plugin/RigMaker.h"
#include "../Tests/AllRigs.h"

#include <atomic>
#include <cmath>
#include <complex>
#include <cstdio>
#include <fstream>
#include <thread>

using namespace mr;
namespace
{
constexpr double kRate = 48000.0; constexpr int kBlock = 256, kLength = 1 << 13;
bool plays (const std::string& id) { for (const char* f : { "amp.", "drive.", "fuzz.", "cab.", "filter.eq", "dynamics.", "utility.", "file." }) if (id.rfind (f, 0) == 0) return true; return false; }
double dirt (const Registry& reg, const RigState& rig, int scene, double db)
{
    Engine e (reg); GlobalSettings g; g.limiter = false; e.setGlobals (g); e.prepare (kRate, kBlock); auto r = rig; for (auto& b : r.blocks) if (! plays (b.effectId)) b.enabled = false; for (auto& s : r.scenes) for (auto& x : s.entries) for (const auto& b : r.blocks) if (b.id == x.block && ! plays (b.effectId)) x.enabled = false;
    e.load (r); if (scene > 0) e.recallScene (scene); constexpr double f1 = 220.0, f2 = 329.8; const double a = 0.5 * std::pow (10.0, db / 20.0); const int before = (int) (0.35 * kRate) / kBlock * kBlock, total = before + kLength;
    std::vector<std::complex<double>> z ((size_t) kLength); std::vector<float> in (kBlock), none (kBlock, 0.0f), l (kBlock), rr (kBlock), s (kBlock);
    for (int at = 0; at < total; at += kBlock)
    {
        for (int i = 0; i < kBlock; ++i) { const double t = (at + i) / kRate; in[(size_t) i] = (float) (a * std::min (1.0, t * 20.0) * (std::sin (6.283185307 * f1 * t) + std::sin (6.283185307 * f2 * t))); }
        const float* ins[] { in.data(), in.data(), none.data(), none.data(), none.data(), none.data() }; float* outs[] { l.data(), rr.data(), s.data(), s.data() }; AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock; e.process (io);
        if (at >= before) for (int i = 0; i < kBlock; ++i) { const int k = at - before + i; const double x = 6.283185307 * k / kLength; z[(size_t) k] = (0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2.0 * x) - 0.01168 * std::cos (3.0 * x)) * (l[(size_t) i] + rr[(size_t) i]); }
    }
    for (int i = 1, j = 0; i < kLength; ++i) { int bit = kLength >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (z[(size_t) i], z[(size_t) j]); }
    for (int len = 2; len <= kLength; len <<= 1) { const auto w = std::polar (1.0, -6.283185307 / len); for (int i = 0; i < kLength; i += len) { std::complex<double> k = 1.0; for (int j = 0; j < len / 2; ++j) { const auto u = z[(size_t) (i + j)], v = z[(size_t) (i + j + len / 2)] * k; z[(size_t) (i + j)] = u + v; z[(size_t) (i + j + len / 2)] = u - v; k *= w; } } }
    double own = 1.0e-20, rest = 0.0; for (int k = (int) (70.0 * kLength / kRate); k < (int) (9000.0 * kLength / kRate); ++k) { const double f = k * kRate / kLength, p = std::norm (z[(size_t) k]); (std::abs (f - f1) < 30.0 || std::abs (f - f2) < 30.0 ? own : rest) += p; } return 100.0 * std::sqrt (rest / own);
}
struct Aim { double hard, soft; };
Aim aimOf (char c) { return c == 'C' ? Aim { 6.5, 5.5 } : c == 'E' ? Aim { 14.0, 7.0 } : c == 'H' ? Aim { 75.0, 52.0 } : c == 'F' ? Aim { 130.0, 110.0 } : Aim { 32.0, 22.0 }; }
} // namespace

int main (int argc, char** argv)
{
    if (argc > 1 && std::string (argv[1]) == "--now")
    {
        Registry reg; registerAll (reg); const auto all = starterRigs (reg); const std::string only = argc > 2 ? argv[2] : ""; std::vector<std::string> rows (all.size()); std::atomic<size_t> next { 0 }; std::vector<std::thread> hands;
        for (unsigned t = 0; t < std::max (1u, std::thread::hardware_concurrency() * 3 / 4); ++t) hands.emplace_back ([&] { for (size_t i; (i = next++) < all.size();)
        {
            const auto& s = all[i]; if ((s.plays != Plays::guitar && s.plays != Plays::bass) || (! only.empty() && s.group != only && s.name.find (only) == std::string::npos)) continue;
            for (int k = 0; k < kNumScenes; ++k) { if (s.rig.scenes[(size_t) k].entries.empty()) continue; char text[260]; std::snprintf (text, sizeof text, "%s|%s|%d %s|%.0f|%.0f\n", s.group.c_str(), s.name.c_str(), k + 1, s.rig.scenes[(size_t) k].name.c_str(), dirt (reg, s.rig, k, -12.0), dirt (reg, s.rig, k, -22.0)); rows[i] += text; }
        } });
        for (auto& h : hands) h.join(); for (const auto& r : rows) std::fputs (r.c_str(), stdout); return 0;
    }
    if (argc < 2) return 1; std::vector<std::pair<std::string, std::string>> wanted; { std::ifstream in (argv[1]); std::string l; while (std::getline (in, l)) { while (! l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back(); const auto at = l.rfind ('|'); if (! l.empty() && l[0] != '#' && at != std::string::npos) wanted.push_back ({ l.substr (0, at), l.substr (at + 1) }); } }
    Registry reg; registerAll (reg); rigs::touchOff = true; const auto all = starterRigs (reg); const std::string only = argc > 2 ? argv[2] : ""; std::vector<std::string> rows (wanted.size()), told (wanted.size()); std::atomic<size_t> next { 0 }; std::vector<std::thread> hands;
    for (unsigned t = 0; t < std::max (1u, std::thread::hardware_concurrency() * 3 / 4); ++t) hands.emplace_back ([&]
    {
        for (size_t i; (i = next++) < wanted.size();)
        {
            const auto& [name, how] = wanted[i]; if (! only.empty() && name.find (only) == std::string::npos) continue; const StarterRig* s = nullptr; for (const auto& r : all) if (r.name == name) s = &r; if (s == nullptr) { told[i] = name + ": not there\n"; continue; }
            // As little less in front of the amp as it takes: a dial stands where a player would put it, and what a scene without a letter
            // plays is not touched at all.
            const bool whole = how.find ('D') == std::string::npos; struct Try { float pad = 0, k[3] { 1, 1, 1 }; std::string said; double worst = 0; bool any = false; }; std::vector<Try> tries;
            for (const float pad : { 0.0f, -6.0f, -12.0f, -18.0f })
            {
                if (pad < 0.0f && ! whole) break; Try y; y.pad = pad; char text[120];
                for (int scene = 0; scene < 3 && (size_t) scene * 2 < how.size(); ++scene)
                {
                    const char c = how[(size_t) scene * 2]; if (c == 'D' || (scene > 0 && s->rig.scenes[(size_t) scene].entries.empty())) continue; const auto aim = aimOf (c); std::string last;
                    const auto off = [&] (float f) { auto r = s->rig; float g[3] { 1, 1, 1 }; g[scene] = f; rigs::touch (r, reg, pad, g); const double h = dirt (reg, r, scene, -12.0), q = dirt (reg, r, scene, -22.0); std::snprintf (text, sizeof text, "%.0f/%.0f", h, q); last = text; return std::max (h / aim.hard, q / aim.soft); };
                    double at = off (1.0f); const std::string was = last; float k = 1.0f; const float least = whole ? 0.45f : 0.25f;
                    if (at > 1.0) { double low = off (least); if (low > 0.85 * at) { k = 1.0f; last = was; low = at; } else { float lo = least, hi = 0.999f; if (low <= 1.0) { if (const double top = off (hi); top <= 1.0) lo = hi; else for (int n = 0; n < 4; ++n) { const float mid = 0.5f * (lo + hi); (off (mid) <= 1.0 ? lo : hi) = mid; } } k = lo; low = off (lo); } at = low; }
                    // A lead that has lost too much with the pad gets it back at its dial.
                    else if (pad < 0.0f && c == 'L' && at < 0.5) { float lo = 1.0f, hi = 1.7f; for (int n = 0; n < 4; ++n) { const float mid = 0.5f * (lo + hi); (off (mid) <= 0.8 ? lo : hi) = mid; } k = lo; at = off (lo); }
                    y.k[scene] = k; y.any = y.any || k != 1.0f; y.worst = std::max (y.worst, at); std::snprintf (text, sizeof text, "  %c %s > %s (%.2f)", c, was.c_str(), last.c_str(), k); y.said += text;
                }
                y.any = y.any || pad != 0.0f; tries.push_back (y); if (y.worst <= 1.0) break;
            }
            // Good enough at the first that is good; where none is, the one that is best by a tenth.
            size_t best = 0; for (size_t n = 1; n < tries.size(); ++n) if (tries[n].worst < 0.9 * tries[best].worst) best = n; const auto& y = tries[best]; char text[200];
            std::snprintf (text, sizeof text, "%s  pad %.0f", y.worst > 1.0 ? "  NOT YET" : "", y.pad); told[i] = name + text + y.said + "\n"; if (y.any) { std::string q; for (const char c : name) { if (c == '"' || c == '\\') q += '\\'; q += c; } std::snprintf (text, sizeof text, "%.1ff, { %.3ff, %.3ff, %.3ff }", y.pad, y.k[0], y.k[1], y.k[2]); rows[i] = "    { \"" + q + "\", " + text + " },\n"; }
        }
    });
    for (auto& h : hands) h.join(); for (const auto& r : rows) std::fputs (r.c_str(), stdout); for (const auto& t : told) std::fputs (t.c_str(), stderr);
}
