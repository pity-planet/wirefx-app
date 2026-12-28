// Where each drive, fuzz and amp begins to break up, and whether the hand can find that point.
//   BreakupMap [threads] [part of an id]      csv: a 220 Hz note at nine strengths and five settings of the gain
//   BreakupMap [threads] [part of an id] edge   the gain at which soft playing is clean and hard playing breaks up, with the
//                                             pad of 6 dB that a pedal or an amp gets when it is put in (EffectInfo::inputDb)
//   BreakupMap [threads] [part of an id] level  the level that brings a drive to the loudness of what goes in, and an amp as it
//                                             comes now to the loudness it had with the values before (ParamSpec::before)
// soft, normal, hard: -36, -24 and -12 dBFS peak, a guitar whose hardest stroke reaches -12 (Settings, "Set the gain from my playing").
#include "dsp/Catalog.h"
#include "dsp/core/Effect.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace mr;
namespace
{
constexpr double kRate = 48000.0; constexpr int kBlock = 240; constexpr double kLevels[] { -48, -42, -36, -30, -24, -18, -12, -6, 0 }, kGains[] { 0.1, 0.3, 0.5, 0.7, 0.9 };
int gainOf (const EffectInfo& i)
{
    static const char* names[] { "gain", "drive", "distortion", "dist", "sustain", "fuzz", "preamp", "volume", "volumeb", "volume1", "brightvolume", "drivea", "attack", "boost", "saturation", "input", "level" };
    for (const auto* n : names) for (size_t k = 0; k < i.params.size(); ++k) if (const auto& p = i.params[k]; p.unit != Unit::choice && p.unit != Unit::onOff) { std::string a; for (const char c : p.id) a += (char) std::tolower ((unsigned char) c); if (a == n) return (int) k; } return -1;
}
float valueAt (const ParamSpec& s, double t) { return s.min + (s.max - s.min) * (float) std::pow (t, 1.0 / std::max (0.01f, s.skew)); }
double thd (const EffectDef& d, int gain, double part, double db)
{
    auto fx = d.create(); fx->prepare (kRate, kBlock); for (size_t p = 0; p < d.info.params.size(); ++p) fx->setParameter ((int) p, d.info.params[p].def); fx->setParameter (gain, valueAt (d.info.params[(size_t) gain], part)); fx->reset();
    std::complex<double> h[9] {}; long t = 0; const double amp = std::pow (10.0, db / 20.0); float l[kBlock], r[kBlock]; Block b; b.left = l; b.right = r; b.numSamples = kBlock;
    for (int k = 0; k < 80; ++k) { for (int i = 0; i < kBlock; ++i) l[i] = r[i] = (float) (amp * std::sin (6.283185307179586 * 200.0 * (double) (t + i) / kRate)); fx->process (b); if (k >= 40) for (int i = 0; i < kBlock; ++i) for (int n = 1; n < 9; ++n) h[n] += (double) l[i] * std::polar (1.0, -6.283185307179586 * 200.0 * n * (double) (t + i) / kRate); t += kBlock; }
    double s = 0.0; for (int n = 2; n < 9; ++n) s += std::norm (h[n]); return 100.0 * std::sqrt (s / (std::norm (h[1]) + 1e-30));
}
// The level at which the distortion passes so many percent, between the measured ones; 99: never, -60: always beyond it.
double crossing (const std::vector<double>& row, double percent) { if (row[0] >= percent) return -60.0; for (size_t i = 1; i < row.size(); ++i) if (row[i] >= percent) return kLevels[i - 1] + (kLevels[i] - kLevels[i - 1]) * std::log (percent / std::max (1e-4, row[i - 1])) / std::log (row[i] / std::max (1e-4, row[i - 1])); return 99.0; }
// A phrase of plucked notes, hardest stroke at -12 dBFS, through a block; its loudness with the weighting of BS.1770.
double loudness (const EffectDef* d, bool before, double pad)
{
    static const std::vector<float> phrase = [] { std::vector<float> x ((size_t) (kRate * 3.0)); float top = 0.0f; for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kRate; double y = 0.0; const double notes[][3] { { 0.0, 110.0, 1.0 }, { 0.0, 164.81, 0.8 }, { 0.0, 220.0, 0.7 }, { 0.7, 146.83, 0.8 }, { 1.1, 329.63, 0.6 }, { 1.5, 440.0, 0.5 }, { 1.9, 196.0, 0.9 }, { 1.92, 246.94, 0.8 }, { 1.94, 392.0, 0.6 } }; for (const auto& n : notes) if (t >= n[0]) { const double a = t - n[0]; for (int h = 1; h < 12; ++h) y += n[2] * std::sin (6.283185307179586 * n[1] * h * a) / h * std::exp (-a * (1.6 + 0.9 * h)) * std::min (1.0, a * 700.0); } x[i] = (float) y; top = std::max (top, std::abs (x[i])); } for (auto& v : x) v *= 0.25f / top; return x; }();
    std::unique_ptr<Effect> fx; if (d != nullptr) { fx = d->create(); fx->prepare (kRate, kBlock); for (size_t p = 0; p < d->info.params.size(); ++p) { const auto& q = d->info.params[p]; fx->setParameter ((int) p, before && ! std::isnan (q.before) ? q.before : q.def); } fx->reset(); }
    const double shelf[] { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 }, high[] { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 }; double z[4] {}, sum = 0.0; const float g = (float) std::pow (10.0, pad / 20.0);
    const auto run = [] (const double* c, double* m, double x) { const double y = c[0] * x + m[0]; m[0] = c[1] * x - c[3] * y + m[1]; m[1] = c[2] * x - c[4] * y; return y; };
    for (size_t at = 0; at + kBlock <= phrase.size(); at += kBlock) { float l[kBlock], r[kBlock]; for (int i = 0; i < kBlock; ++i) l[i] = r[i] = phrase[at + (size_t) i] * g; if (fx != nullptr) { Block b; b.left = l; b.right = r; b.numSamples = kBlock; fx->process (b); } for (int i = 0; i < kBlock; ++i) { const double y = run (high, z + 2, run (shelf, z, (double) l[i] / g)); sum += y * y; } }
    return 10.0 * std::log10 (sum / (double) phrase.size() + 1e-12);
}
}
int main (int argc, char** argv)
{
    Registry reg; registerAll (reg); const int threads = argc > 1 ? std::max (1, std::atoi (argv[1])) : 4; const std::string part = argc > 2 ? argv[2] : ""; std::vector<const EffectDef*> all; for (const auto& d : reg.all()) if ((d->info.id.starts_with ("drive.") || d->info.id.starts_with ("fuzz.") || d->info.id.starts_with ("amp.")) && d->info.id.find (part) != std::string::npos) all.push_back (d.get());
    std::vector<std::string> out (all.size()); std::atomic<size_t> next { 0 }; std::vector<std::thread> crew;
    for (int k = 0; k < threads; ++k) crew.emplace_back ([&] { for (size_t i; (i = next++) < all.size();)
    {
        const auto& d = *all[i]; const int g = gainOf (d.info);
        if (argc > 3 && argv[3][0] == 'l')
        {
            const bool amp = d.info.id.starts_with ("amp."); const double now = loudness (&d, false, d.info.inputDb), goal = amp ? loudness (&d, true, 0.0) : loudness (nullptr, false, 0.0); char s[200]; std::snprintf (s, sizeof s, "%s,%.1f,%.1f,%.1f", d.info.id.c_str(), goal - now, now, goal); out[i] = s; continue;
        }
        if (argc > 3 && g >= 0)
        {
            double best = 1e9, at = -1.0, a = 0, b = 0, c = 0, softest = 1e9; for (int u = 0; u <= 16; ++u) { const double w = u / 16.0, x = thd (d, g, w, -42.0), y = thd (d, g, w, -30.0), z = thd (d, g, w, -18.0); softest = std::min (softest, x); if (x > 3.0 || z < 9.0) continue; const double off = std::abs (std::log (std::max (0.01, y) / 4.0)); if (off < best) { best = off; at = w; a = x; b = y; c = z; } }
            char s[300]; const auto& p = d.info.params[(size_t) g]; std::snprintf (s, sizeof s, "%s,%s,%.4g,%.4g,%.4g,%.1f,%.1f,%.1f,%.1f", d.info.id.c_str(), p.id.c_str(), at < 0 ? -1.0 : (double) valueAt (p, at), (double) p.def, (double) p.max, a, b, c, softest); out[i] = s; continue;
        } if (g < 0) { out[i] = d.info.id + ",\"" + d.info.reference + "\",no gain"; continue; } std::vector<std::vector<double>> m; for (const double u : kGains) { std::vector<double> row; for (const double db : kLevels) row.push_back (thd (d, g, u, db)); m.push_back (row); }
        double best = 0.0, where = 0.0; for (size_t u = 0; u < m.size(); ++u) if (m[u][2] < 3.0) if (const double c = m[u][6]; c > best) { best = c; where = kGains[u]; } const double low = crossing (m[0], 5.0), high = crossing (m[4], 5.0), knee = crossing (m[2], 15.0) - crossing (m[2], 2.0);
        std::string flags; if (m[0][2] > 5.0) flags += "never-clean "; if (m[4][6] < 8.0) flags += "never-breaks "; if (best < 10.0) flags += "no-point "; if (low < 90.0 && high > -59.0 && low - high < 10.0) flags += "gain-does-little ";
        char s[400]; std::snprintf (s, sizeof s, "%s,\"%s\",%s,%.0f,%.0f,%.0f,%.1f,%.1f,%.1f,%.1f,%.1f,%.0f,%s", d.info.id.c_str(), d.info.reference.substr (0, 60).c_str(), d.info.params[(size_t) g].id.c_str(), low, crossing (m[2], 5.0), high, knee, m[0][2], m[4][6], best, m[2][4], 100.0 * where, flags.c_str()); out[i] = s;
    } }); for (auto& t : crew) t.join();
    if (argc > 3 && argv[3][0] == 'l') { std::puts ("id,level dB,loudness now,wanted"); for (const auto& s : out) std::puts (s.c_str()); return 0; }
    if (argc > 3) { std::puts ("id,gain knob,edge,default,most,soft %,normal %,hard %,cleanest when soft %"); for (const auto& s : out) std::puts (s.c_str()); return 0; }
    std::puts ("id,original,gain knob,breaks at gain 10%,at 50%,at 90%,knee 2 to 15 % in dB,soft at 10%,hard at 90%,hard where soft is clean,normal at 50%,best gain,flags"); for (const auto& s : out) std::puts (s.c_str()); return 0;
}
