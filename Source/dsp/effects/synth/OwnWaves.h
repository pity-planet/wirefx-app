#pragma once
// Recordings of the player's as waves of an instrument that otherwise computes its own: the attack of the D-50 kind, a source of
// the Wavestation kind. One file per line in BlockState::resource; the number of the line is the number of the wave, and an empty
// line leaves its place free. Control thread only; what is made here is read by the audio thread and never changed.
#include "KeyOfSample.h"

#include "../../blocks/SfzFile.h"
#include "../../blocks/WavFile.h"

#include <memory>

namespace mr::synth
{
struct OwnWave
{
    bool there = false, loops = false;
    double root = 261.6255653;                          // hertz of the recording, as it would be at 48 kHz
    double from = 0.0, to = 0.0;                        // the loop, in samples of the first level
    std::vector<std::vector<float>> levels;             // every one an octave lower; one sample in front, and some behind the end
    std::vector<int> size;                              // without those
    std::string name, path, why; double seconds = 0.0, key = 60.0; bool pitched = false;
};

// What the page shows of them.
struct OwnFile { std::string name, path, why; bool there = false, loops = false, pitched = false; double seconds = 0.0, key = 60.0; std::vector<float> outline; };
class HasOwnFiles
{
public:
    virtual ~HasOwnFiles() = default;
    virtual std::vector<OwnFile> ownFiles (int points) const = 0;       // control thread; outline: lowest and highest of so many pieces
};

enum class Short { hit, cycle };                        // what a file of a few milliseconds without marks is: a hit, or one period of a wave

inline std::vector<OwnWave> readOwnWaves (const std::string& lines, int most, int octaves, double longest, Short brief, std::string& remarks)
{
    constexpr double kTo = 48000.0; constexpr int kBeyond = 4096; std::vector<OwnWave> all; remarks.clear();
    for (size_t at = 0; at <= lines.size() && (int) all.size() < most;)
    {
        const size_t end = std::min (lines.find ('\n', at), lines.size()); const std::string line = lines.substr (at, end - at); at = end + 1; OwnWave& w = all.emplace_back(); if (line.empty()) continue;
        w.path = line; w.name = file::fileName (line); const std::string here = file::find (line); const auto refuse = [&] (const std::string& why) { w.why = why; remarks += (remarks.empty() ? "" : "\n") + w.name + ": " + why; }; if (here.empty()) { refuse ("the file is not where it was."); continue; }
        file::Recording r; std::string why; if (! file::readWav (file::toPath (here), longest, r, why)) { refuse (why); continue; } const int n = (int) r.length(); if (n < 16) { refuse ("the recording is too short to be played."); continue; }
        std::vector<double> x ((size_t) n, 0.0); for (const auto& c : r.channels) for (int i = 0; i < n; ++i) x[(size_t) i] += c[(size_t) i] / (double) r.channels.size(); double top = 0.0; for (const double v : x) top = std::max (top, std::abs (v)); if (top < 1.0e-5) { refuse ("the file contains only silence."); continue; }
        if (r.shortened) remarks += (remarks.empty() ? "" : "\n") + w.name + ": only the first " + std::to_string ((int) longest) + " seconds are used.";
        file::WavMarks m; file::readMarks (file::toPath (here), m); w.loops = m.loops && std::min (m.to, (double) n) - m.from >= 8.0; if (w.loops) { w.from = m.from; w.to = std::min (m.to, (double) n); }
        const auto part = [&] (int a, int b) { double s = 0.0; for (int i = a; i < b; ++i) s += x[(size_t) i] * x[(size_t) i]; return s / std::max (1, b - a); };
        double period = 0.0; if (! w.loops && brief == Short::cycle && n <= 4096 && part (3 * n / 4, n) > 0.05 * part (0, n / 4)) { w.loops = true; w.from = 0.0; w.to = n; period = n; }
        if (period <= 0.0)
        {
            // The search needs no more than 24 kHz.
            int step = 1; while (r.sampleRate / step > 24000) step *= 2; std::vector<float> slow; for (int i = 0; i + step <= n; i += step) { double v = 0.0; for (int k = 0; k < step; ++k) v += x[(size_t) (i + k)]; slow.push_back ((float) (v / step)); }
            period = findKey (slow, (double) r.sampleRate / step).period * step; if (period <= 0.0 && w.loops && w.to - w.from < 2400.0) period = w.to - w.from;
        }
        w.pitched = period > 0.0; const double hz = w.pitched ? r.sampleRate / period : m.key >= 0.0 ? hertz (m.key) : hertz (60.0); w.key = 69.0 + 12.0 * std::log2 (hz / 440.0); w.root = hz * kTo / r.sampleRate; w.seconds = (double) n / r.sampleRate;
        // As loud as the instrument's own: hits by their peak, loops by their power. A hit that is cut off fades at its end.
        if (w.loops) { const double g = std::min (0.25 / std::sqrt (part ((int) w.from, (int) w.to) + 1.0e-12), 1.4 / top); for (auto& v : x) v *= g; }
        else { const double g = 0.85 / top; const int fade = std::min (n / 8, 480); for (int i = 0; i < n; ++i) x[(size_t) i] *= g * std::min (1.0, (double) (n - 1 - i) / std::max (1, fade)); }
        // The loop goes on behind its end, and once around in front of its start where there is nothing before it, so that no level has a seam.
        if (w.loops)
        {
            const int a = (int) w.from, length = std::max (1, (int) (w.to - w.from)), passes = a < 2048 ? 1 + 2048 / length : 0, last = (int) w.to + passes * length + kBeyond; x.resize ((size_t) last); for (int i = (int) w.to; i < last; ++i) x[(size_t) i] = x[(size_t) (a + (i - a) % length)]; w.from += passes * (double) length; w.to += passes * (double) length;
        }
        std::array<double, 63> kernel {}; double sum = 0.0; for (int j = -31; j <= 31; ++j) { const double u = 3.14159265358979 * 0.46 * j, q = 3.14159265358979 * j / 32.0; sum += kernel[(size_t) (j + 31)] = (j == 0 ? 1.0 : std::sin (u) / u) * (0.42 + 0.5 * std::cos (q) + 0.08 * std::cos (2.0 * q)); } for (auto& k : kernel) k /= sum;
        for (int l = 0; l < octaves && x.size() >= 8; ++l)
        {
            const int size = (int) x.size(); std::vector<float> d ((size_t) size + 8, 0.0f); for (int i = 0; i < size; ++i) d[(size_t) i + 1] = (float) x[(size_t) i]; w.levels.push_back (std::move (d)); w.size.push_back (size); if (l + 1 == octaves) break;
            std::vector<double> half ((size_t) size / 2); for (int i = 0; i < size / 2; ++i) { double s = 0.0; for (int j = std::max (-31, -2 * i), to = std::min (31, size - 1 - 2 * i); j <= to; ++j) s += kernel[(size_t) (j + 31)] * x[(size_t) (2 * i + j)]; half[(size_t) i] = s; } x = std::move (half);
        }
        w.there = true;
    }
    return all;
}

inline std::vector<OwnFile> filesOf (const std::vector<OwnWave>& waves, int points)
{
    std::vector<OwnFile> all;
    for (const auto& w : waves)
    {
        OwnFile f { w.name, w.path, w.why, w.there, w.loops, w.pitched, w.seconds, w.key, {} };
        if (w.there && points > 0) { const auto& d = w.levels[0]; const int n = (int) (w.loops ? std::min ((double) w.size[0], w.to) : w.size[0]); for (int p = 0; p < points; ++p) { const int a = (int) ((long long) n * p / points), b = std::max (a + 1, (int) ((long long) n * (p + 1) / points)), step = std::max (1, (b - a) / 48); float lo = 9.0f, hi = -9.0f; for (int i = a; i < b; i += step) { lo = std::min (lo, d[(size_t) i + 1]); hi = std::max (hi, d[(size_t) i + 1]); } f.outline.push_back (lo); f.outline.push_back (hi); } }
        all.push_back (std::move (f));
    }
    return all;
}
// The text of the block's resource with another file in one place; an empty one frees the place.
inline std::string withFile (const std::string& lines, int place, const std::string& path)
{
    std::vector<std::string> all; for (size_t at = 0; at <= lines.size();) { const size_t end = std::min (lines.find ('\n', at), lines.size()); all.push_back (lines.substr (at, end - at)); at = end + 1; } if ((int) all.size() <= place) all.resize ((size_t) place + 1); all[(size_t) place] = path;
    while (! all.empty() && all.back().empty()) all.pop_back(); std::string s; for (size_t i = 0; i < all.size(); ++i) s += (i > 0 ? "\n" : "") + all[i]; return s;
}
} // namespace mr::synth
