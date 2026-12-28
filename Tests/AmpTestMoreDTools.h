#pragma once
// Shared by the programs AmpTestMoreD*.cpp, which look at blocks 95 to 110 more closely:
// the shape of their numbers, and an effect that is played and listened to.
#include "AmpTestTables.h"
#include "bench/Measure.h"

#include "../Source/dsp/effects/amp/register.h"

#include <functional>
#include <memory>

namespace amptest::more
{
constexpr int kFirst = 9, kLast = 25;                        // blocks 95 to 110 within the third table

// Expected numbers, see scripts/amp-more-d.js.
struct Driven { const char* block = nullptr; const char* node = ""; Setting set[8]; double hz = 0, volts = 0, low = 0, high = 0; double db[8] {}; };
struct Clip   { const char* block = nullptr; const char* tube = ""; const char* plate = ""; const char* grid = ""; const char* cathode = ""; const char* feed = ""; double plateV = 0, cathodeV = 0, up = 0, down = 0; };
struct Claim  { const char* block = nullptr; const char* relative = ""; double gain = 0, shape = 0, hz = 0; };

inline const mr::amp::BlockData& blockAt (int i) { return mr::amp::tableThree().blocks[i]; }
inline bool isBass (int i) { return i >= 17; }                // from amp.british-bass-master on

// Steady state at these settings. Where the solver for it gets stuck with the knobs turned,
// like the effect: the switches first, then the steady state, then the knobs, which hardly
// move it in these amplifiers.
template <size_t N>
bool arrange (Rig& rig, const mr::amp::BlockData& b, const Setting (&settings)[N])
{
    const auto turn = [&] (bool knobs) { for (const auto& s : settings) if (s.param >= 0 && (b.knobs[s.param].choices == nullptr && b.knobs[s.param].unit != mr::Unit::onOff) == knobs) rig.set (s.param, s.value); };
    rig.set (settings);
    if (rig.settle()) return true;
    for (const auto& s : settings) if (s.param >= 0) rig.set (s.param, b.knobs[s.param].def);
    turn (false);
    if (! rig.settle()) return false;
    turn (true);
    rig.net.refresh();
    rig.net.start (rig.dc);
    return true;
}

// The settings of a row with all their digits: rows with the same text belong together.
template <size_t N>
std::string exactText (const Setting (&s)[N], const mr::amp::BlockData& b)
{
    std::string t;
    for (const auto& x : s) if (x.param >= 0) { char one[64]; std::snprintf (one, sizeof one, "%s%s %g", t.empty() ? "" : ", ", b.knobs[x.param].id, x.value); t += one; }
    return t.empty() ? "default" : t;
}

// As checkResponses() in AmpTestTables.h, with two differences. The plates of the output tubes
// see up to 160 dB of gain and the first grid none, more than one test signal can cover
// between the bends of the tubes and the accuracy of the solver: quiet nodes are measured
// with a louder one. And at 10 kHz, where the steps of 5.2 us begin to show, 0.6 dB
// are allowed.
template <size_t R>
void checkNodes (const Response (&responses)[R], int from, int to, const mr::amp::BlockData& (*blockAt) (int) = &more::blockAt)
{
    for (int i = from; i < to; ++i)
    {
        const auto& b = blockAt (i);
        std::map<std::string, std::vector<const Response*>> runs;
        std::map<std::string, double> top;
        double plates = -200.0;                              // the highest gain to any node with the usual settings
        const std::string usual = exactText (std::find_if (std::begin (responses), std::end (responses), [&] (const Response& r) { return std::strcmp (r.block, b.id) == 0; })->set, b);
        each (responses, b.id, [&] (const Response& r)
        {
            runs[exactText (r.set, b)].push_back (&r);
            if (exactText (r.set, b) == usual) plates = std::max (plates, *std::max_element (r.db, r.db + 5));
            for (double db : r.db) { auto& t = top.emplace (r.node, -200.0).first->second; t = std::max (t, db); }
        });
        double worst = 0.0; std::string where = "-"; int points = 0; long long failures = 0;
        for (const auto& [name, all] : runs)
        {
            const auto gain = [] (const Response* r) { return *std::max_element (r->db, r->db + 5); };
            double loudest = -200.0;
            for (const auto* r : all) loudest = std::max (loudest, gain (r));
            // Nothing may clip, also where nobody looks.
            const double most = 0.5 * std::pow (10.0, -std::max (loudest, plates) / 20.0);
            for (const bool quiet : { false, true })
            {
                std::vector<const Response*> list; double here = -200.0;
                for (const auto* r : all) if ((gain (r) < loudest - 50.0) == quiet && gain (r) > -60.0) { list.push_back (r); here = std::max (here, gain (r)); }
                const double level = std::min ({ (quiet ? 0.004 : 0.5) * std::pow (10.0, -here / 20.0), most, 2.0e-2 });
                // With everything up not even the hiss of the jack would pass the last plates
                // unclipped: too little to see at the first ones.
                if (list.empty() || (quiet && level < 2.0e-7)) continue;
                std::vector<std::string> nodes;
                for (const auto* r : list) nodes.push_back (r->node);
                bool rests = true;
                inBatches (nodes, [&] (size_t start, const std::vector<std::string>& some)
                {
                Rig rig (b, some);
                if (! rests || ! arrange (rig, b, list.front()->set)) { rests = false; return; }
                const std::vector<double> hz (list.front()->hz, list.front()->hz + 5);
                const auto got = response (rig, some, hz, level, 192000.0, 1.0, 0.6);      // at 41 Hz what still moves after the start takes that long to be over
                failures += rig.net.stats().failures;
                for (size_t m = 0; m < some.size(); ++m) for (size_t k = 0; k < 5; ++k)
                {
                    const size_t n = start + m; const double want = list[n]->db[k];
                    if (want < -60.0) continue;              // a shorted cathode: nanovolts
                    if (want < top[list[n]->node] - 80.0) continue;      // a control at zero: 80 dB below the same node at its loudest, nobody hears it
                    // What leaks past a control at zero, and what lies 60 dB and more below the
                    // loudest frequency and node, only has to be right within four times the limit.
                    const bool leak = want < std::max (top[list[n]->node], quiet ? -200.0 : loudest) - 60.0;
                    const double e = std::abs (got[m][k] - want) * (leak ? 0.25 : 1.0) * (hz[k] > 5000.0 ? 0.4 : 1.0);
                    ++points;
                    if (e > 0.25) std::printf ("      %s, %s, %.0f Hz: %.2f dB, reference %.2f dB\n", nodes[n].c_str(), name.c_str(), hz[k], got[m][k], want);
                    if (! (e <= worst)) { worst = e; where = nodes[n] + ", " + name + ", " + std::to_string ((int) hz[k]) + " Hz"; }
                }
                });
                if (! rests) { worst = NAN; where = name; break; }
            }
        }
        between (std::string (b.id) + ": worst of " + std::to_string (points) + " gains in " + std::to_string (runs.size()) + " settings, dB (" + where + ")", worst, 0, 0.25);
        between (std::string (b.id) + ": solver failures", (double) failures, 0, 0);
    }
}

// --- the effect as a player hears it -----------------------------------------------
class Player
{
public:
    explicit Player (const mr::EffectDef& def, double rate = 48000.0, int block = 64) : block_ (block), def_ (&def), fx_ (def.create())
    {
        fx_->prepare (rate, block);
        fx_->reset();
    }
    explicit Player (const char* id, double rate = 48000.0, int block = 64) : Player (*registry().find (id), rate, block) {}
    static const mr::Registry& registry()
    {
        static const std::unique_ptr<mr::Registry> all = [] { auto r = std::make_unique<mr::Registry>(); mr::registerAmp (*r); return r; }();
        return *all;
    }
    const mr::EffectInfo& info() const { return def_->info; }
    int param (const std::string& id) const { for (size_t p = 0; p < info().params.size(); ++p) if (info().params[p].id == id) return (int) p; return -1; }
    bool has (const std::string& id) const { return param (id) >= 0; }
    // Settings are positions of the pot, as drawings and the specification have them. The knob on the front of a volume or
    // gain control follows another travel since the amps break up later on the dial: see knobFor().
    void set (const std::string& id, double value) { if (const int p = param (id); p >= 0) fx_->setParameter (p, mr::amp::knobFor (info().id, id, (float) value)); }
    void defaults() { for (size_t p = 0; p < info().params.size(); ++p) fx_->setParameter ((int) p, info().params[p].def); }
    void reset() { fx_->reset(); }
    mr::Effect& effect() { return *fx_; }

    // `between` is called before every block with the number of the next sample.
    std::vector<double> play (const std::vector<float>& in, const std::function<void (int)>& between = {})
    {
        std::vector<double> out; out.reserve (in.size());
        std::vector<float> l ((size_t) block_), r ((size_t) block_);
        for (size_t i = 0; i < in.size(); i += (size_t) block_)
        {
            if (between) between ((int) i);
            const int n = (int) std::min ((size_t) block_, in.size() - i);
            for (int k = 0; k < n; ++k) l[(size_t) k] = r[(size_t) k] = in[i + (size_t) k];
            mr::Block b; b.left = l.data(); b.right = r.data(); b.numSamples = n;
            fx_->process (b);
            for (int k = 0; k < n; ++k) out.push_back (l[(size_t) k]);
        }
        return out;
    }

private:
    int block_;
    const mr::EffectDef* def_;
    std::unique_ptr<mr::Effect> fx_;
};

inline std::vector<float> sine (double hz, double peak, double seconds, double rate = 48000.0)
{
    std::vector<float> x ((size_t) (seconds * rate));
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / rate));
    return x;
}
inline double rmsDb (const std::vector<double>& x, size_t from, size_t to)
{
    double s = 0.0; for (size_t i = from; i < to; ++i) s += x[i] * x[i];
    return 10.0 * std::log10 (s / (double) (to - from) + 1.0e-20);
}
// Level in dB (sine of amplitude 1: 0 dB) of `hz` over a Hann window from `from` on.
inline double toneDb (const std::vector<double>& x, size_t from, size_t count, double hz, double rate = 48000.0)
{
    double re = 0.0, im = 0.0;
    for (size_t i = 0; i < count; ++i)
    {
        const double p = 2.0 * kPi * hz * (double) i / rate, w = 1.0 - std::cos (2.0 * kPi * (double) i / (double) count);
        re += w * x[from + i] * std::cos (p); im += w * x[from + i] * std::sin (p);
    }
    return 20.0 * std::log10 (2.0 * std::hypot (re, im) / (double) count + 1.0e-12);
}

// Low E, a fifth above it, two single notes and a slide-like run on a bass, 1.75 s, then silence.
inline std::vector<float> bassPhrase (double fs)
{
    std::vector<double> x ((size_t) (mr::bench::kPhraseSeconds * fs), 0.0);
    mr::bench::addPluck (x, fs, 0.0, 0.42, 41.20, 0.9, 0.22);
    mr::bench::addPluck (x, fs, 0.46, 0.70, 61.74, 0.8, 0.22);
    mr::bench::addPluck (x, fs, 0.74, 0.92, 82.41, 0.7, 0.22);
    mr::bench::addPluck (x, fs, 0.96, 1.36, 55.00, 0.8, 0.22);
    mr::bench::addPluck (x, fs, 1.40, 1.55, 110.0, 0.5, 0.22);
    mr::bench::addPluck (x, fs, 1.57, mr::bench::kPhraseSounding, 73.42, 0.3, 0.22);
    double sum = 0.0;
    const size_t end = (size_t) (mr::bench::kPhraseSounding * fs), fade = (size_t) (0.03 * fs);
    for (size_t i = 0; i < x.size(); ++i) { if (i >= end) x[i] = 0.0; else if (i + fade > end) x[i] *= (double) (end - i) / (double) fade; sum += x[i] * x[i]; }
    const double gain = mr::dsp::dbToGain (mr::bench::kPlayingLevelDb) / std::sqrt (sum / (double) end);
    std::vector<float> out (x.size());
    for (size_t i = 0; i < x.size(); ++i) out[i] = (float) (gain * x[i]);
    return out;
}
inline std::vector<float> phraseFor (int block) { return isBass (block) ? bassPhrase (48000.0) : mr::bench::guitarPhrase (48000.0); }
inline std::vector<float> louder (std::vector<float> x, double db) { const float g = (float) std::pow (10.0, db / 20.0); for (auto& v : x) v *= g; return x; }
} // namespace amptest::more
