// What everything costs: how much of one core the audio thread needs at 48 kHz in blocks of 64, in percent. Run it while the machine is idle.
//   LoadMap effects            every effect as it is added, played with a strummed noise: middle and worst block
//   LoadMap presets [part] [n] every scene of every preset, the whole rig through the engine: middle, 99th percentile and worst block, then the
//                              worst stretch of 128 and of 256 samples. Played n times, of every block the least counts: what other programs took goes out
#include "../Source/dsp/Catalog.h"
#include "../Source/engine/Engine.h"
#include "../Source/plugin/RigMaker.h"
#include "../Tests/AllRigs.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <xmmintrin.h>

using namespace mr;
namespace
{
constexpr double kRate = 48000.0; constexpr int kBlock = 64;
struct Cost { double middle = 0, high = 0; };
// The dearest stretch of so many blocks one after the other: with a larger buffer the work of a peak has more time.
double worst (const std::vector<double>& t, size_t blocks) { double most = 0; for (size_t i = 0; i + blocks <= t.size(); i += blocks) { double s = 0; for (size_t k = 0; k < blocks; ++k) s += t[i + k]; most = std::max (most, s); } return 100.0 * most / ((double) blocks * kBlock / kRate); }
Cost costOf (std::vector<double>& t) { if (t.empty()) return {}; std::sort (t.begin(), t.end()); const double whole = kBlock / kRate; return { 100.0 * t[t.size() / 2] / whole, 100.0 * t[t.size() * 99 / 100] / whole }; }
// Six strums in two seconds: strings that ring out, not a tone that never ends.
std::vector<float> strum()
{
    std::vector<float> x ((size_t) (2.0 * kRate)); std::mt19937 dice (3); std::uniform_real_distribution<float> d (-1.0f, 1.0f);
    for (size_t i = 0; i < x.size(); ++i) { const double t = std::fmod ((double) i / kRate, 1.0 / 3.0), e = std::exp (-4.0 * t); double y = 0.0; for (const double f : { 110.0, 164.8, 220.0, 277.2, 329.6 }) for (int h = 1; h < 5; ++h) y += std::sin (6.283185307 * f * h * (double) i / kRate) / (h * h); x[i] = (float) (0.045 * e * y) + 0.0004f * d (dice); }
    return x;
}
} // namespace

int main (int argc, char** argv)
{
    _mm_setcsr (_mm_getcsr() | 0x8040); Registry reg; registerAll (reg); const auto x = strum(); using Clock = std::chrono::steady_clock; const auto since = [] (Clock::time_point t) { return std::chrono::duration<double> (Clock::now() - t).count(); };
    if (argc > 1 && std::string (argv[1]) == "effects")
        for (const auto& d : reg.all())
        {
            auto fx = d->create(); fx->prepare (kRate, kBlock); for (size_t i = 0; i < d->info.params.size(); ++i) fx->setParameter ((int) i, d->info.params[i].def); fx->reset(); std::vector<double> times; float l[kBlock], r[kBlock];
            for (size_t at = 0; at + kBlock <= x.size() / 2; at += kBlock) { for (int i = 0; i < kBlock; ++i) l[i] = r[i] = x[at + (size_t) i]; Block b; b.left = l; b.right = r; b.numSamples = kBlock; b.transport = { 120.0, (double) at / kRate * 2.0, true }; const auto t = Clock::now(); fx->process (b); if (at > 4800) times.push_back (since (t)); }
            const auto c = costOf (times); std::printf ("%.2f|%.2f|%s|%s\n", c.middle, c.high, d->info.id.c_str(), d->info.reference.c_str());
        }
    else
    {
        const std::string part = argc > 2 ? argv[2] : ""; const int rounds = argc > 3 ? std::max (1, std::atoi (argv[3])) : 1; std::vector<float> none (kBlock, 0.0f), l (kBlock), r (kBlock), s (kBlock), in (kBlock);
        for (const auto& rig : starterRigs (reg))
        {
            if (! part.empty() && rig.name.find (part) == std::string::npos && rig.group != part) continue; std::array<std::vector<double>, 3> least;
            for (int round = 0; round < rounds; ++round)
            {
            Engine e (reg); e.prepare (kRate, kBlock); e.load (rig.rig);
            for (int k = 0; k < 3; ++k)
            {
                if (k > 0) { if (rig.rig.scenes[(size_t) k].entries.empty()) continue; e.recallScene (k); } std::vector<double> times;
                for (size_t at = 0; at + kBlock <= x.size() / 2; at += kBlock)
                {
                    std::copy_n (x.begin() + (std::ptrdiff_t) at, kBlock, in.begin()); const float* ins[] { in.data(), in.data(), in.data(), none.data(), none.data(), none.data() }; float* outs[] { l.data(), r.data(), s.data(), s.data() }; AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock;
                    std::array<NoteEvent, 6> keys {}; if (at == 4800 / kBlock * kBlock && rig.plays == Plays::keys) { size_t n = 0; for (const int note : { 48, 55, 60, 64, 67, 71 }) { keys[n].kind = NoteEvent::Kind::on; keys[n].note = (unsigned char) note; keys[n].value = 0.7f; ++n; } io.notes = keys.data(); io.numNotes = 6; }
                    const auto t = Clock::now(); e.process (io); if (at > 9600) times.push_back (since (t));
                }
                auto& m = least[(size_t) k]; if (m.empty()) m = times; else for (size_t i = 0; i < std::min (m.size(), times.size()); ++i) m[i] = std::min (m[i], times[i]);
            }
            }
            for (int k = 0; k < 3; ++k) if (auto& m = least[(size_t) k]; ! m.empty())
            {
                const double one = worst (m, 1), two = worst (m, 2), four = worst (m, 4); const auto c = costOf (m); std::printf ("%.1f|%.1f|%.1f|%.1f|%.1f|%s|%s|%d\n", c.middle, c.high, one, two, four, rig.group.c_str(), rig.name.c_str(), k + 1);
            }
        }
    }
}
