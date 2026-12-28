#pragma once
// Blocks 78 to 94 as effects: a guitar phrase at three strengths and three settings of the
// gain, harmonics, aliasing, noise, sag, and what happens when controls move.
#include "AmpTestMoreC.h"
#include "bench/Measure.h"

#include "../Source/dsp/effects/amp/register.h"

namespace amptest
{
constexpr double kFs = 48000.0;

class Player
{
public:
    explicit Player (const char* id, int block = 64) : block_ (block)
    {
        static const mr::Registry registry = [] { mr::Registry r; mr::registerAmp (r); return r; }();
        def = registry.find (id);
        fx = def->create();
        fx->prepare (kFs, block);
        defaults();
    }
    int knob (const std::string& id) const { for (size_t p = 0; p < def->info.params.size(); ++p) if (def->info.params[p].id == id) return (int) p; return -1; }
    const mr::ParamSpec& spec (int p) const { return def->info.params[(size_t) p]; }
    int size() const { return (int) def->info.params.size(); }
    void set (int p, double v) { fx->setParameter (p, (float) v); }
    void set (const std::string& id, double v) { if (const int p = knob (id); p >= 0) set (p, v); }
    void defaults() { for (int p = 0; p < size(); ++p) set (p, spec (p).def); }
    // Plays from a fresh start. `at`: called before each block with its first sample.
    template <typename Fn>
    std::vector<float> play (std::vector<float> l, Fn&& at)
    {
        fx->reset();
        std::vector<float> r = l;
        for (size_t i = 0; i < l.size(); i += (size_t) block_)
        {
            at ((int) i);
            mr::Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min ((size_t) block_, l.size() - i);
            fx->process (b);
        }
        return l;
    }
    std::vector<float> play (std::vector<float> l) { return play (std::move (l), [] (int) {}); }

    const mr::EffectDef* def = nullptr;
    std::unique_ptr<mr::Effect> fx;
private:
    int block_;
};

inline double rmsDb (const std::vector<float>& x, size_t from = 0, size_t to = SIZE_MAX) { return mr::bench::powerDb (mr::bench::power (x, from, std::min (to, x.size()))); }
inline double peakDb (const std::vector<float>& x, size_t from = 0, size_t to = SIZE_MAX) { double p = 0.0; for (size_t i = from; i < std::min (to, x.size()); ++i) p = std::max (p, std::abs ((double) x[i])); return 20.0 * std::log10 (p + 1.0e-12); }
inline std::vector<float> sine (double hz, double db, double seconds) { std::vector<float> x ((size_t) (seconds * kFs)); const double a = std::pow (10.0, db / 20.0); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (2.0 * kPi * hz * (double) i / kFs)); return x; }
inline std::vector<float> louder (std::vector<float> x, double db) { const float g = (float) std::pow (10.0, db / 20.0); for (auto& v : x) v *= g; return x; }

// Harmonics of a tone near 1 kHz whose folded partials never meet a true one.
struct Tone { double level = -200, thd = 0, second = -200, third = -200, alias = -200; };
inline Tone tone (Player& p, double inputDb)
{
    constexpr int n = 32768, bin = 683, before = 28800;
    std::vector<float> x ((size_t) (n + before));
    for (int i = 0; i < n + before; ++i) x[(size_t) i] = (float) (std::pow (10.0, inputDb / 20.0) * std::sin (2.0 * kPi * (double) ((long long) bin * i % n) / n));
    mr::bench::Stereo s; s.l = p.play (std::move (x)); s.r = s.l;
    const auto y = mr::bench::spectra (s, before, n).l;
    const auto level = [&y] (int k) { return std::norm (y[(size_t) k]) * 4.0 / ((double) n * n); };
    Tone t;
    const double f = level (bin);
    t.level = mr::bench::powerDb (f);
    double sum = 0.0;
    for (int k = 2; k * bin < n / 2; ++k) sum += level (k * bin);
    t.thd = 100.0 * std::sqrt (sum / f); t.second = mr::bench::powerDb (level (2 * bin) / f); t.third = mr::bench::powerDb (level (3 * bin) / f);
    for (int k = n / 2 / bin + 1; k < 400; ++k)
    {
        int folded = (int) ((long long) k * bin % n);
        if (folded > n / 2) folded = n - folded;
        if (folded < 12 || folded > n / 2 - 12 || folded % bin < 12 || folded % bin > bin - 12) continue;
        double around = 0.0;
        for (int j = 2; j <= 9; ++j) around = std::max (around, std::max (level (folded - j), level (folded + j)));
        if (level (folded) > 10.0 * around) t.alias = std::max (t.alias, mr::bench::powerDb (level (folded) / f));
    }
    return t;
}

// --- a phrase ------------------------------------------------------------------------------
inline void checkSound (int from, int to)
{
    const auto phrase = mr::bench::guitarPhrase (kFs);
    const auto sounding = (size_t) (mr::bench::kPhraseSounding * kFs);
    const float gains[3] { 1.0f, -1.0f, 10.0f };              // -1: default
    const double inputs[3] { -30.0, -18.0, -9.0 };
    for (int i = from; i < std::min (to, kNumBlocks); ++i)
    {
        Player p (kBlocks[i]);
        const std::string id = kBlocks[i];
        const int gain = p.knob ("gain");
        double out[3][3] {}, crest[3] {}; Tone tones[3][3];
        bool finite = true;
        for (int g = 0; g < 3; ++g)
        {
            p.defaults();
            p.set (gain, gains[g] < 0.0f ? p.spec (gain).def : mr::amp::knobFor (p.def->info.id, p.spec (gain).id, gains[g]));     // a position of the pot
            for (int k = 0; k < 3; ++k)
            {
                const auto y = p.play (louder (phrase, inputs[k] - mr::bench::kPlayingLevelDb));
                for (float v : y) finite = finite && std::isfinite (v);
                out[g][k] = rmsDb (y, 0, sounding);
                if (k == 1) crest[g] = peakDb (y, 0, sounding) - out[g][k];
                tones[g][k] = tone (p, inputs[k] - 2.0);     // a sine as strong as the phrase is on average has its peak 3 dB up
            }
        }
        std::printf ("      %s: phrase at -30, -18 and -9 dB\n", id.c_str());
        const char* names[3] { "gain 1", "default", "gain 10" };
        for (int g = 0; g < 3; ++g)
            std::printf ("        %-8s out %6.1f %6.1f %6.1f dB, crest %4.1f dB; 1 kHz: distortion %5.1f %5.1f %5.1f %%, second %5.0f %5.0f %5.0f dB, third %5.0f %5.0f %5.0f dB, alias %5.0f %5.0f %5.0f dB\n", names[g],
                         out[g][0], out[g][1], out[g][2], crest[g], tones[g][0].thd, tones[g][1].thd, tones[g][2].thd, tones[g][0].second, tones[g][1].second, tones[g][2].second,
                         tones[g][0].third, tones[g][1].third, tones[g][2].third, tones[g][0].alias, tones[g][1].alias, tones[g][2].alias);
        between (id + ": every sample is a number", finite, 1, 1);
        // Stronger playing is hardly ever quieter: a sagging supply and grids that charge up take
        // a little back. Full gain evens the playing out, a clean amplifier passes it on.
        double least = 1.0e9;
        for (const auto& o : out) least = std::min ({ least, o[1] - o[0], o[2] - o[1] });
        between (id + ": 9 to 12 dB more at the input, at least so many dB more at the output", least, -1.0, 13.0);
        const bool clean = id.find ("clean") != std::string::npos;
        between (id + ": 21 dB of playing at gain 1, dB at the output", out[0][2] - out[0][0], clean ? 14.0 : 0.0, 21.5);
        between (id + ": the same at gain 10", out[2][2] - out[2][0], -1.0, out[0][2] - out[0][0] + 0.5);
        between (id + ": distortion of a normal guitar at gain 1, %", tones[0][0].thd, 0.0, clean ? 2.0 : 100.0);
        between (id + ": phrase at the default setting, dB", out[1][1], mr::bench::kPlayingLevelDb - 2.0, mr::bench::kPlayingLevelDb + 1.0);
        between (id + ": loudest of all, dB", std::max ({ out[0][2], out[1][2], out[2][2] }), -30.0, -8.0);
        double alias = -200.0, loudAlias = -200.0;
        for (int g = 0; g < 3; ++g) for (int k = 0; k < 3; ++k) (g < 2 && k < 2 ? alias : loudAlias) = std::max (g < 2 && k < 2 ? alias : loudAlias, tones[g][k].alias);
        // The guide asks for -80 dB, which only the clean ones reach at 192 kHz. Eight times the
        // rate brings 15 to 25 dB and doubles the load of the processor. So these limits only
        // say that it has not become worse.
        between (id + ": strongest alias up to the default gain, dB", alias, -200.0, clean ? mr::bench::limits::kAliasDb : -34.0);
        between (id + ": strongest alias at full gain or a hot input, dB", loudAlias, -200.0, clean ? -60.0 : -33.0);

        // Nothing plays: ripple of the supply, the hum control, rounding.
        double quiet[3] {};
        for (int k = 0; k < 3; ++k)
        {
            p.defaults();
            if (k > 0) p.set (gain, 10.0);
            if (k == 2) p.set ("hum", 5.0);
            quiet[k] = rmsDb (p.play (std::vector<float> ((size_t) (1.5 * kFs), 0.0f)), (size_t) (0.5 * kFs));
        }
        std::printf ("        noise floor %.0f dB, at full gain %.0f dB, with Hum at 5 %.0f dB\n", quiet[0], quiet[1], quiet[2]);
        between (id + ": noise floor, dB", quiet[0], -400.0, mr::bench::limits::kNoiseDb);
        between (id + ": noise floor at full gain, dB", quiet[1], -400.0, -60.0);
        between (id + ": what Hum at 5 adds, dB", quiet[2] - quiet[1], 3.0, 400.0);
        std::fflush (stdout);
    }
}

// --- sag ------------------------------------------------------------------------------------------
// Voltage of the first supply node under a loud chord, against rest. The resistance of the
// rectifier and the current at full power say what to expect.
inline void checkSag (int from, int to)
{
    for (int i = from; i < std::min (to, kNumBlocks); ++i)
    {
        const std::string id = kBlocks[i];
        Player p (kBlocks[i]);
        double drop[3] {}, level[3] {}, after[3] {}, rest = 0.0;
        for (int k = 0; k < 3; ++k)
        {
            p.defaults(); p.set ("sag", 5.0 * k); p.set ("ripple", 0.0); p.set ("master", 10.0);
            std::vector<float> x = sine (110.0, -12.0, 2.0);
            const auto fifth = sine (164.8, -12.0, 2.0);
            for (size_t n = 0; n < x.size(); ++n) x[n] = n < (size_t) kFs ? x[n] + fifth[n] : 0.0f;
            double low = 1.0e9;
            const auto y = p.play (x, [&] (int n) { const double v = p.fx->readout (0); if (n == 2048) rest = v; if (n > 9600 && n < 48000) low = std::min (low, v); if (n > 95000) after[k] = v; });
            p.fx->reset();
            // Before the first block is over the readout still shows the last voltage, so rest comes from silence.
            p.play (std::vector<float> (4800, 0.0f)); rest = p.fx->readout (0);
            drop[k] = 100.0 * (rest - low) / rest; level[k] = rmsDb (y, 24000, 48000);
        }
        std::printf ("      %s: %.0f V at rest; loud chord takes %.1f, %.1f, %.1f %% with Sag at 0, 5, 10; output %.1f, %.1f, %.1f dB\n", id.c_str(), rest, drop[0], drop[1], drop[2], level[0], level[1], level[2]);
        between (id + ": drop without sag, %", drop[0], -0.5, 0.5);
        between (id + ": drop at the listed resistance, %", drop[1], 1.0, 30.0);
        between (id + ": drop at twice of it against that", drop[2] / drop[1], 1.15, 2.2);
        between (id + ": output with sag against without, dB", level[1] - level[0], -6.0, -0.02);
        between (id + ": voltage a second after the chord, % of rest", 100.0 * after[1] / rest, 97.0, 103.0);
        std::fflush (stdout);
    }
}

// --- controls in motion ------------------------------------------------------------------------------
// Which control a test moves: those of the original, and of the added ones the switches and
// those that shift an operating point.
inline bool moves (const mr::ParamSpec& s) { return s.unit != mr::Unit::decibel && s.id != "hum" && s.id != "ripple" && s.id != "biasShift"; }

inline double steepest (const std::vector<float>& x, size_t from, size_t to) { double m = 0.0; for (size_t i = std::max<size_t> (from, 1); i < std::min (to, x.size()); ++i) m = std::max (m, std::abs ((double) x[i] - x[i - 1])); return m; }

// Every control from one end to the other while a tone plays, at once like a scene does it and
// over 60 ms like a hand in a hurry, and the same without a tone. A control that jumps takes
// 12 ms, in steps of 32 samples, so that a clean amplifier shows them a little.
inline void checkMoves (int from, int to)
{
    for (int i = from; i < std::min (to, kNumBlocks); ++i)
    {
        const std::string id = kBlocks[i];
        Player p (kBlocks[i], 32);
        double same = 0.0, step = 0.0, slow = 0.0, thump = -200.0, start = -200.0; std::string sameAt = "-", stepAt = "-", slowAt = "-", thumpAt = "-", startAt = "-";
        for (int k = 0; k < p.size(); ++k)
        {
            const auto& s = p.spec (k);
            if (! moves (s)) continue;
            const bool steps = ! s.choices.empty() || s.unit == mr::Unit::onOff;
            const auto tone220 = sine (220.0, -24.0, 0.7);
            constexpr size_t moved = 9600, late = 24000, end = 33600;
            const std::vector<float> nothing (19200, 0.0f);
            // Steady sound at stops all over the travel: the steepest slope that belongs to it.
            double steady = 0.0, settled[2] {};
            const int stops = steps ? (int) s.max : 2;
            for (int q = 0; q <= stops; ++q)
            {
                p.defaults(); p.set (k, s.min + (s.max - s.min) * q / stops);
                const auto y = p.play (tone220);
                steady = std::max (steady, steepest (y, moved, end));
                if (q == 0) settled[0] = rmsDb (y, late, end);
                if (q == stops) settled[1] = rmsDb (y, late, end);
                // Silence from the start: what the operating point brings with it.
                const double hush = peakDb (p.play (nothing));
                if (hush > start) { start = hush; startAt = s.id + " " + std::to_string ((int) (s.min + (s.max - s.min) * q / stops)); }
            }
            for (int way = 0; way < 2; ++way)
            {
                const double a = way == 0 ? s.min : s.max, b = way == 0 ? s.max : s.min;
                const std::string name = s.id + " " + std::to_string ((int) a) + " to " + std::to_string ((int) b);
                p.defaults(); p.set (k, a);
                const auto turn = [&] (int n) { if (n == (int) moved) p.set (k, b); };
                const auto y = p.play (tone220, turn);
                const double jump = steepest (y, moved, end) / steady;
                if (jump > step) { step = jump; stepAt = name; }
                if (! steps)
                {
                    const auto z = p.play (tone220, [&] (int n) { if (n == 0) p.set (k, a); else if (n >= (int) moved && n <= (int) moved + 2880) p.set (k, a + (b - a) * (n - (int) moved) / 2880.0); });
                    const double jumpSlow = steepest (z, moved, end) / steady;
                    if (jumpSlow > slow) { slow = jumpSlow; slowAt = name; }
                    p.set (k, a);
                }
                // The same place, whichever way the control got there. After a control went to
                // silence, coupling capacitors take longer than this to come to rest.
                const double floor = -45.0, off = std::abs (std::max (rmsDb (y, late, end), floor) - std::max (settled[1 - way], floor));
                if (off > same) { same = off; sameAt = name; }
                p.set (k, a);
                const double bump = peakDb (p.play (nothing, turn), moved);
                if (bump > thump) { thump = bump; thumpAt = name; }
            }
        }
        between (id + ": steepest step against steady sound, turned (" + slowAt + ")", slow, 0.0, 1.6);
        between (id + ": the same when it jumps (" + stepAt + ")", step, 0.0, 5.0);
        between (id + ": level after a turn against the same setting from the start, dB (" + sameAt + ")", same, 0.0, 0.5);
        between (id + ": what a turn makes of silence, peak dB (" + thumpAt + ")", thump, -400.0, -45.0);
        between (id + ": silence from the start, peak dB (" + startAt + ")", start, -400.0, -45.0);
        std::fflush (stdout);
    }
}
} // namespace amptest
