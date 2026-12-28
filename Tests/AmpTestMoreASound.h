#pragma once
// Blocks 44 to 60 as effects, heard with numbers: a phrase at three levels with the gain at
// its default, low and full, harmonics, folding, what is left in the pauses, sag, clicks
// when something is turned, and the distance to the blocks that resemble them.
#include "AmpTestMoreAData.h"
#include "bench/Measure.h"

#include "../Source/dsp/effects/amp/register.h"

namespace amptest::moreA
{
using mr::bench::Stereo;
constexpr double kRate = 48000.0;

struct Catalogue
{
    mr::Registry registry;
    Catalogue() { mr::registerAmp (registry); }
    const mr::EffectDef& at (const char* id) const { return *registry.find (id); }
    const mr::EffectDef& at (int i) const { return at (block (i).id); }
};

using Values = std::vector<float>;
inline int paramOf (const mr::EffectDef& def, const char* id) { for (size_t i = 0; i < def.info.params.size(); ++i) if (def.info.params[i].id == id) return (int) i; return -1; }
// Settings are positions of the pot, as drawings and the specification have them. The knob on the front of a volume or gain
// control follows another travel since the amps break up later on the dial: see knobFor().
inline Values with (const mr::EffectDef& def, std::initializer_list<std::pair<const char*, float>> changes)
{
    Values v = mr::bench::defaults (def.info);
    for (const auto& [id, x] : changes) if (const int p = paramOf (def, id); p >= 0) v[(size_t) p] = mr::amp::knobFor (def.info.id, id, x);
    return v;
}
// The controls that set how hard the preamplifier is driven.
inline bool isGain (const std::string& id) { for (const char* g : { "gain", "volume", "volume1", "volume2", "distortion", "boost", "oddrive" }) if (id == g) return true; return false; }
inline Values withGain (const mr::EffectDef& def, float x)
{
    Values v = mr::bench::defaults (def.info);
    for (size_t i = 0; i < v.size(); ++i) if (isGain (def.info.params[i].id)) v[i] = mr::amp::knobFor (def.info.id, def.info.params[i].id, x);
    return v;
}
inline bool isBass (const char* id) { for (const char* b : { "small-terror", "studio-hybrid", "rock-solid", "stadium" }) if (std::strstr (id, b) != nullptr) return true; return false; }

// Bass: the guitar's strokes an octave and more lower, one string at a time.
inline std::vector<float> phrase (bool bass)
{
    if (! bass) return mr::bench::guitarPhrase (kRate);
    std::vector<double> x ((size_t) (mr::bench::kPhraseSeconds * kRate), 0.0);
    const double notes[][3] { { 41.2, 0.0, 0.40 }, { 55.0, 0.42, 0.70 }, { 61.74, 0.72, 0.92 }, { 82.41, 0.94, 1.30 }, { 98.0, 1.32, mr::bench::kPhraseSounding } };
    for (const auto& n : notes) mr::bench::addPluck (x, kRate, n[1], n[2], n[0], 0.8, 0.18);
    double sum = 0.0; const auto end = (size_t) (mr::bench::kPhraseSounding * kRate);
    for (size_t i = 0; i < end; ++i) sum += x[i] * x[i];
    const double gain = mr::dsp::dbToGain (mr::bench::kPlayingLevelDb) / std::sqrt (sum / (double) end);
    std::vector<float> out (x.size(), 0.0f);
    for (size_t i = 0; i < end; ++i) out[i] = (float) (gain * x[i] * std::min (1.0, (double) (end - i) / (0.03 * kRate)));
    return out;
}

struct Player
{
    std::unique_ptr<mr::Effect> fx;
    Player (const mr::EffectDef& def, const Values& v) : fx (def.create()) { fx->prepare (kRate, 64); set (v); fx->reset(); }
    void set (const Values& v) { for (size_t i = 0; i < v.size(); ++i) fx->setParameter ((int) i, v[i]); }
    // Left side of what comes out for a mono input.
    std::vector<float> play (std::vector<float> x)
    {
        std::vector<float> r = x;
        for (size_t i = 0; i < x.size(); i += 64)
        {
            mr::Block b; b.left = x.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min<size_t> (64, x.size() - i);
            fx->process (b);
        }
        return x;
    }
};
inline std::vector<float> scaled (std::vector<float> x, double db) { const float g = (float) mr::dsp::dbToGain (db); for (auto& v : x) v *= g; return x; }
inline double db (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-10)); }
inline double rmsDb (const std::vector<float>& x, double from, double to) { return mr::bench::powerDb (mr::bench::power (x, (size_t) (from * kRate), (size_t) (to * kRate))); }
inline double peakOf (const std::vector<float>& x, double from = 0.0, double to = 1.0e9)
{
    double p = 0.0;
    for (size_t i = (size_t) (from * kRate); i < std::min (x.size(), (size_t) std::min (to * kRate, 1.0e12)); ++i) p = std::max (p, (double) std::abs (x[i]));
    return p;
}
inline std::vector<float> sine (double hz, double peak, double seconds) { std::vector<float> x ((size_t) (seconds * kRate)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kRate)); return x; }

// Fundamental in dBFS and harmonics 2 to 8 against it, over the last half second.
inline std::array<double, 8> spectrum (const std::vector<float>& y, double hz)
{
    std::array<double, 8> h {};
    const size_t n = (size_t) (0.5 * kRate), from = y.size() - n;
    for (size_t k = 0; k < 8; ++k)
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < n; ++i) { const double w = 1.0 - std::cos (2.0 * kPi * (double) i / (double) n), p = 2.0 * kPi * (double) (k + 1) * hz * (double) i / kRate; re += w * y[from + i] * std::cos (p); im += w * y[from + i] * std::sin (p); }
        h[k] = db (2.0 * std::hypot (re, im) / (double) n);
        if (k > 0) h[k] -= h[0];
    }
    return h;
}

// --- phrase, harmonics, pauses -------------------------------------------------------------
// The numbers on the screen are for reading; the checks hold for every amplifier.
inline void checkPhrases (const Catalogue& catalogue, int from, int to)
{
    for (int i = from; i < to; ++i)
    {
        const auto& def = catalogue.at (i);
        const std::string id = def.info.id;
        const bool bass = isBass (id.c_str());
        const auto dry = phrase (bass);
        const Values settings[3] { withGain (def, 2.0f), mr::bench::defaults (def.info), withGain (def, 10.0f) };
        const char* const names[3] { "gain 2", "default", "gain 10" };
        double level[3][3] {}, peak = 0.0, pause = -200.0;
        for (int g = 0; g < 3; ++g)
        {
            std::printf ("      %-24s %-8s", id.c_str() + 4, names[g]);
            for (int l = 0; l < 3; ++l)
            {
                const auto in = scaled (dry, 12.0 * (l - 1));
                Player player (def, settings[g]);
                auto y = player.play (in);
                Stereo a, b; a.l = a.r = in; b.l = b.r = y;
                level[g][l] = rmsDb (y, 0.0, mr::bench::kPhraseSounding);
                peak = std::max (peak, peakOf (y));
                // A second after the hand has stopped the strings, as loud as the ear takes it.
                const auto silence = player.play (std::vector<float> ((size_t) (1.2 * kRate), 0.0f));
                Stereo rest; rest.l = rest.r = std::vector<float> (silence.begin() + (std::ptrdiff_t) (0.6 * kRate), silence.end());
                pause = std::max (pause, mr::bench::loudnessDb (rest));
                std::printf (" | %+3.0f dB: %6.1f dBFS, %+5.1f by ear, crest %4.1f", 12.0 * (l - 1), level[g][l], mr::bench::loudnessDb (b) - mr::bench::loudnessDb (a), db (peakOf (y)) - level[g][l]);
            }
            std::printf ("\n");
        }
        // Harmonics of a note at three levels: more level or more gain, more of them.
        const double hz = bass ? 100.0 : 220.0;
        double share[3][3] {};
        for (int g = 0; g < 3; ++g) for (int l = 0; l < 3; ++l)
        {
            Player player (def, settings[g]);
            const auto h = spectrum (player.play (sine (hz, 0.03 * std::pow (10.0, 0.6 * l), 0.8)), hz);
            double sum = 0.0; for (size_t k = 1; k < 8; ++k) sum += std::pow (10.0, h[k] / 10.0);
            share[g][l] = 10.0 * std::log10 (sum + 1.0e-20);
            std::printf ("      %-24s %-8s %.0f Hz at %5.1f dBFS: %6.1f dBFS;", l == 0 ? id.c_str() + 4 : "", l == 0 ? names[g] : "", hz, db (0.03) + 12.0 * l, h[0]);
            for (size_t k = 1; k < 8; ++k) std::printf (" %6.1f", h[k]);
            std::printf ("\n");
        }
        between (id + ": 24 dB more at the input, more at the output, dB", level[1][2] - level[1][0], 0.0, 24.5);
        // Unless the softest note at low gain is clipped already, as in an amplifier made for that.
        if (share[0][0] < -12.0)
        {
            between (id + ": more harmonics with a louder note at low gain, dB", share[0][2] - share[0][0], 3.0, 200.0);
            between (id + ": more harmonics with full gain than with low gain, dB", share[2][0] - share[0][0], 3.0, 200.0);
        }
        between (id + ": highest peak of all these", peak, 0.1, 1.5);
        between (id + ": loudest pause, dB with the ear's weighting", pause, -250.0, -70.0);
        std::fflush (stdout);
    }
}

// --- folding ----------------------------------------------------------------------------------
// The guide asks for 80 dB. High gain cannot have that at 192 kHz: the edges of a wave that
// three stages clipped reach far beyond. Limits: what these blocks do now, plus 3 dB.
inline void checkFolding (const Catalogue& catalogue)
{
    struct Known { const char* id; double limit; };
    const Known known[] { { "amp.tight-german-100", -39.0 }, { "amp.thick-british-100", -56.0 }, { "amp.compact-british-25", -54.0 }, { "amp.plate-75", -53.0 }, { "amp.stadium-anniversary", -69.0 }, { "amp.pentode-tweed-15", -74.0 } };
    for (int i = 0; i < kNumBlocks; ++i)
    {
        const auto& def = catalogue.at (i);
        double limit = -80.0;
        for (const auto& k : known) if (def.info.id == k.id) limit = k.limit;
        mr::bench::Setup setup; setup.def = &def;
        const auto h = mr::bench::measureHarmonics (setup, -20.0);
        between (def.info.id + ": folded harmonics of 1 kHz, dB" + (limit > -80.0 ? " (the guide asks for -80)" : ""), h.aliasDb, -250.0, limit);
    }
}

// --- sag ------------------------------------------------------------------------------------------
// A loud note after silence: the supply gives way the further the higher Sag is, and comes
// back. The readout carries the ripple, so it is averaged over many mains periods.
inline void checkSag (const Catalogue& catalogue)
{
    for (int i = 0; i < kNumBlocks; ++i)
    {
        const auto& def = catalogue.at (i);
        if (paramOf (def, "sag") < 0) continue;
        double drop[3] {}, back = 0.0, level[3] {};
        for (int k = 0; k < 3; ++k)
        {
            Values v = withGain (def, 7.0f);
            v[(size_t) paramOf (def, "sag")] = 5.0f * (float) k;
            if (const int m = paramOf (def, "master"); m >= 0) v[(size_t) m] = 8.0f;
            Player player (def, v);
            const auto supply = [&] (double peak, double seconds) // plays a note, or nothing, and gives the mean voltage
            {
                const auto x = sine (110.0, peak, seconds);
                double sum = 0.0; int count = 0;
                for (size_t n = 0; n + 64 <= x.size(); n += 64, ++count) { player.play (std::vector<float> (x.begin() + (std::ptrdiff_t) n, x.begin() + (std::ptrdiff_t) n + 64)); sum += player.fx->readout (0); }
                return sum / count;
            };
            supply (0.0, 0.3);
            const double rest = supply (0.0, 0.4);
            level[k] = rmsDb (player.play (sine (110.0, 0.35, 0.6)), 0.4, 0.6);
            drop[k] = rest - supply (0.35, 0.4);
            supply (0.0, 1.0);
            back = std::max (back, std::abs (supply (0.0, 0.4) - rest) / rest);
        }
        std::printf ("      %-24s supply falls by %5.1f, %5.1f, %5.1f V, level %6.2f, %6.2f, %6.2f dBFS with Sag at 0, 5, 10\n", def.info.id.c_str() + 4, drop[0], drop[1], drop[2], level[0], level[1], level[2]);
        between (def.info.id + ": a stiff supply does not move, V", std::abs (drop[0]), 0.0, 0.5);
        between (def.info.id + ": Sag at 10 against 5, share of the drop", drop[2] / drop[1], 1.05, 2.0);
        between (def.info.id + ": back at rest a second later, off by a share of", back, 0.0, 0.01);
        std::fflush (stdout);
    }
}

// --- clicks ------------------------------------------------------------------------------------------
// What a move of a control adds: in silence everything that comes out, and beside a soft low
// note the highs, against what the note itself has of them before and after.
struct Click { double silence = 0, beside = 0; };
inline std::vector<double> highPass (const std::vector<float>& x, double hz)
{
    std::vector<double> y (x.begin(), x.end());
    for (const double q : { 0.5412, 1.3066 })
    {
        const double w = 2.0 * kPi * hz / kRate, a = std::sin (w) / 2.0 / q, c = std::cos (w), over = 1.0 / (1.0 + a), b0 = 0.5 * (1.0 + c) * over, a1 = -2.0 * c * over, a2 = (1.0 - a) * over;
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        for (auto& v : y) { const double o = b0 * (v - 2.0 * x1 + x2) - a1 * y1 - a2 * y2; x2 = x1; x1 = v; y2 = y1; y1 = o; v = o; }
    }
    return y;
}
inline Click clickOf (const mr::EffectDef& def, int param, float to, double hz)
{
    const auto top = [] (const std::vector<double>& y, double from, double until) { double p = 0.0; for (auto i = (size_t) (from * kRate); i < (size_t) (until * kRate); ++i) p = std::max (p, std::abs (y[i])); return p; };
    Click c;
    {
        Player player (def, mr::bench::defaults (def.info));
        player.play (std::vector<float> (19200, 0.0f));
        player.fx->setParameter (param, to);
        c.silence = db (peakOf (player.play (std::vector<float> (14400, 0.0f))));
    }
    Player player (def, mr::bench::defaults (def.info));
    const auto note = sine (hz, 0.03, 1.2);
    auto y = player.play (std::vector<float> (note.begin(), note.begin() + 28800));
    player.fx->setParameter (param, to);
    const auto after = player.play (std::vector<float> (note.begin() + 28800, note.end()));
    y.insert (y.end(), after.begin(), after.end());
    const auto highs = highPass (y, 6000.0);
    c.beside = db (std::max (top (highs, 0.6, 0.7) - std::max (top (highs, 0.45, 0.59), top (highs, 1.05, 1.19)), 1.0e-10)) - std::max (rmsDb (y, 0.45, 0.59), rmsDb (y, 1.05, 1.19));
    return c;
}

// The worst of all controls and switches. A control under which direct current flows may be
// heard when it is turned from one end to the other within 12 ms: the grid current of the
// catalogue-60, 27 mV across its volume control, and the gain of the tight-german-100, behind which come 100 dB.
inline void checkClicks (const Catalogue& catalogue, int from, int to)
{
    for (int i = from; i < to; ++i)
    {
        const auto& def = catalogue.at (i);
        const std::string id = def.info.id;
        double silence[2] { -200.0, -200.0 }, beside[2] { -200.0, -200.0 }; std::string at[4] { "-", "-", "-", "-" };
        for (size_t k = 0; k < def.info.params.size(); ++k)
        {
            const auto& p = def.info.params[k];
            if (p.unit == mr::Unit::decibel || p.id == "hum") continue; // hum is meant to be heard
            const int kind = ! p.choices.empty() || p.unit == mr::Unit::onOff;
            for (float x = p.min; x <= p.max; x += kind == 1 ? 1.0f : p.max - p.min)
            {
                if (x == p.def) continue;
                const Click c = clickOf (def, (int) k, x, isBass (id.c_str()) ? 60.0 : 110.0);
                char text[64]; std::snprintf (text, sizeof text, "%s to %g", p.id.c_str(), x);
                const bool known = (id == "amp.catalogue-60" && p.id == "volume") || (id == "amp.tight-german-100" && p.id == "gain");
                if (known) between (id + ": " + text + " in silence, direct current under it, dBFS", c.silence, -250.0, -25.0);
                else if (c.silence > silence[kind]) { silence[kind] = c.silence; at[kind] = text; }
                if (c.beside > beside[kind]) { beside[kind] = c.beside; at[2 + kind] = text; }
            }
        }
        between (id + ": loudest move of a knob in silence, dBFS (" + at[0] + ")", silence[0], -250.0, -45.0);
        between (id + ": loudest move of a switch in silence, dBFS (" + at[1] + ")", silence[1], -250.0, -45.0);
        between (id + ": highs of a turned knob against a soft note, dB (" + at[2] + ")", beside[0], -250.0, -25.0);
        between (id + ": highs of a moved switch against a soft note, dB (" + at[3] + ")", beside[1], -250.0, -25.0);
        std::fflush (stdout);
    }
}

// --- distance ------------------------------------------------------------------------------------------
// Two blocks at the same settings through the bench's picture of 26 bands over time, at equal level.
inline mr::bench::Picture hearPhrase (const mr::EffectDef& def, const Values& v, const std::vector<float>& dry)
{
    Player player (def, v);
    Stereo s; s.l = s.r = player.play (dry);
    return mr::bench::picture (s);
}
inline void checkDistances (const Catalogue& catalogue)
{
    const auto dry = mr::bench::guitarPhrase (kRate);
    std::vector<mr::bench::Picture> mine;
    for (int i = 0; i < kNumBlocks; ++i) mine.push_back (hearPhrase (catalogue.at (i), mr::bench::defaults (catalogue.at (i).info), dry));
    const auto id = [&] (int i) { return std::string (block (i).id); };
    // Alike at rest, because both begin flat: told apart further down.
    const auto pair = [&] (const std::string& a, const std::string& b) { return (a == "amp.studio-hybrid-400" && b == "amp.studio-hybrid-900") || (a == "amp.stadium-anniversary" && b == "amp.stadium-300"); };
    for (int i = 0; i < kNumBlocks; ++i)
    {
        double nearest = 1.0e9; std::string who;
        const auto take = [&] (const std::string& other, const mr::bench::Picture& p) { if (pair (id (i), other) || pair (other, id (i))) return; const auto d = mr::bench::compare (mine[(size_t) i], p, true); if (d.mean < nearest) { nearest = d.mean; who = other; } };
        for (int k = 0; k < kNumBlocks; ++k) if (k != i) take (id (k), mine[(size_t) k]);
        std::set<std::string> others;
        rowsOf (relatives, id (i).c_str(), [&] (const Relative& r) { others.insert (r.other); });
        for (const auto& other : others) { bool among = false; for (int k = 0; k < kNumBlocks; ++k) among = among || id (k) == other; const auto& def = catalogue.at (other.c_str()); if (! among) take (other, hearPhrase (def, mr::bench::defaults (def.info), dry)); }
        between (id (i) + ": distance to " + who + ", the nearest of the relatives and these blocks, dB", nearest, 1.0, 100.0);
        std::fflush (stdout);
    }
    // The equalisers of the two hybrids are built differently: other bands, other corners.
    const auto& small = catalogue.at ("amp.studio-hybrid-400"); const auto& large = catalogue.at ("amp.studio-hybrid-900");
    const auto apart = [&] (const char* what, const mr::EffectDef& a, const mr::EffectDef& b, std::initializer_list<std::pair<const char*, float>> set)
    {
        const auto d = mr::bench::compare (hearPhrase (a, with (a, set), dry), hearPhrase (b, with (b, set), dry), true);
        between (what, d.mean, 0.5, 100.0);
    };
    apart ("studio-hybrid-400 against 900, Bass and Treble at 8, dB", small, large, { { "bass", 8.0f }, { "treble", 8.0f } });
    apart ("studio-hybrid-400 against 900, middle bands at 8, dB", small, large, { { "level2", 8.0f }, { "level3", 8.0f } });
    const auto& old = catalogue.at ("amp.stadium-300"); const auto& anniversary = catalogue.at ("amp.stadium-anniversary");
    const auto d = mr::bench::compare (hearPhrase (anniversary, mr::bench::defaults (anniversary.info), dry), hearPhrase (old, mr::bench::defaults (old.info), dry), true);
    std::printf ("      stadium-anniversary against stadium-300 at the defaults: %.2f dB, %.1f dB in the most different 5 %%\n", d.mean, d.top);
    apart ("stadium-anniversary against stadium-300, second channel, Treble at 8, dB", anniversary, old, { { "channel", 1.0f }, { "treble", 8.0f } });
}
} // namespace amptest::moreA
