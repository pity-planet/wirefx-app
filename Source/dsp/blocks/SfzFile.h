#pragma once
// Reads SFZ: a text that says which recording is played by which key, how hard, and how it loops. Written from the public
// description of the format. Control thread only; the recordings themselves are read by whoever asks for the map.
//
// Understood: #include, #define, comments, <control>, <global>, <master>, <group>, <region>; keys, velocities, tuning, level,
// place, part of the recording, loops, turns and chance, choke groups, key switches, attack and release.
// Everything else is left out, and named, so that nobody has to guess why a map sounds different.

#include "FileSupport.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <vector>

namespace mr::file
{
struct SfzZone
{
    std::string sample;                                 // as it is written, with the default path in front of it
    int lowKey = 0, highKey = 127, softest = 0, hardest = 127, switchKey = -1;
    double root = 60.0, perKey = 1.0, tune = 0.0;       // key; semitones per key; semitones
    bool rootFromFile = false;
    float gainDb = 0.0f, pan = 0.0f, touch = 1.0f;      // pan -1..1; touch: how much of the velocity is heard as level
    double from = 0.0, to = -1.0;                       // samples; to: behind the last one, below 0 all there is
    enum class Loop { asFile, off, on, held, oneShot } loop = Loop::asFile;
    double loopFrom = -1.0, loopTo = -1.0, crossSeconds = 0.0;      // below 0: what the file says
    float attack = 0.0f, release = -1.0f;               // seconds; release below 0: not said
    int turns = 1, turn = 1; float chanceLow = 0.0f, chanceHigh = 1.0f;
    int group = 0, offBy = 0;
    enum class When { always, first, legato } when = When::always;
};

struct SfzMap
{
    std::vector<SfzZone> zones;
    int switchLow = -1, switchHigh = -1, switchFirst = -1;
    int left = 0;                                       // regions that were left out: a pedal, a release, no recording
    std::set<std::string> unknown;                      // opcodes that are not used
    std::vector<std::string> missing;                   // includes that are not there
};

namespace sfz
{
constexpr size_t kMostText = 16u << 20;                 // of a file with everything it includes
constexpr int kMostFiles = 512, kDeepest = 16;

inline std::string lower (std::string s) { for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }
inline std::string trim (const std::string& s) { size_t a = 0, b = s.size(); while (a < b && std::isspace ((unsigned char) s[a])) ++a; while (b > a && std::isspace ((unsigned char) s[b - 1])) --b; return s.substr (a, b - a); }
inline bool word (char c) { return std::isalnum ((unsigned char) c) || c == '_'; }

// "60", "c4", "F#3", "eb-1"; -2 when it is neither.
inline int key (const std::string& text)
{
    const std::string s = lower (trim (text)); if (s.empty()) return -2;
    if (std::isdigit ((unsigned char) s[0]) || s[0] == '-') { char* end = nullptr; const long v = std::strtol (s.c_str(), &end, 10); return *end == 0 || *end == '.' ? (int) std::clamp (v, -1L, 127L) : -2; }
    static constexpr int steps[] { 9, 11, 0, 2, 4, 5, 7 }; if (s[0] < 'a' || s[0] > 'g') return -2;
    int n = steps[s[0] - 'a']; size_t i = 1; if (i < s.size() && (s[i] == '#' || s[i] == 'b')) n += s[i++] == '#' ? 1 : -1;
    if (i >= s.size()) return -2;
    char* end = nullptr; const long octave = std::strtol (s.c_str() + i, &end, 10); if (end == s.c_str() + i || *end != 0) return -2;
    return (int) std::clamp (12L * (octave + 1) + n, 0L, 127L);
}

struct Reader
{
    std::filesystem::path home;                         // the folder of the first file: includes and samples start there
    std::string text;                                   // all files, one after the other, without comments and defines
    std::map<std::string, std::string> names;           // #define
    std::vector<std::string> missing; int files = 0;

    static bool load (const std::filesystem::path& p, std::string& to)
    {
        std::error_code failed; if (! std::filesystem::is_regular_file (p, failed)) return false; const auto size = std::filesystem::file_size (p, failed); if (failed || size > kMostText) return false;
        std::ifstream in (p, std::ios::binary); if (! in) return false; to.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        if (to.compare (0, 3, "\xEF\xBB\xBF") == 0) to.erase (0, 3); return true;
    }
    static std::filesystem::path inFolder (const std::filesystem::path& folder, std::string name) { std::replace (name.begin(), name.end(), '\\', '/'); return folder / toPath (name); }
    // The longest name that fits counts, so that $A and $AB can stand beside each other.
    std::string filled (const std::string& line) const
    {
        if (line.find ('$') == std::string::npos) return line; std::string out;
        for (size_t i = 0; i < line.size();)
        {
            if (line[i] == '$')
            {
                const std::pair<const std::string, std::string>* best = nullptr; for (const auto& n : names) if (line.compare (i, n.first.size(), n.first) == 0 && (best == nullptr || n.first.size() > best->first.size())) best = &n;
                if (best != nullptr) { out += best->second; i += best->first.size(); continue; }
            }
            out += line[i++];
        }
        return out;
    }
    bool add (const std::filesystem::path& p, int deep)
    {
        std::string raw; if (deep > kDeepest || ++files > kMostFiles || ! load (p, raw)) return false;
        bool within = false;            // of a comment over several lines
        for (size_t from = 0; from < raw.size();)
        {
            size_t to = raw.find_first_of ("\r\n", from); if (to == std::string::npos) to = raw.size(); std::string line = raw.substr (from, to - from), kept; from = to + 1;
            for (size_t i = 0; i < line.size(); ++i)
            {
                if (within) { if (line.compare (i, 2, "*/") == 0) { within = false; ++i; } continue; }
                if (line.compare (i, 2, "/*") == 0) { within = true; ++i; continue; }
                if (line.compare (i, 2, "//") == 0) break;
                kept += line[i];
            }
            const std::string t = trim (kept);
            if (t.compare (0, 8, "#include") == 0)
            {
                const size_t a = t.find ('"'), b = t.rfind ('"'); if (a == std::string::npos || b <= a) continue; const std::string name = filled (t.substr (a + 1, b - a - 1));
                if (! add (inFolder (home, name), deep + 1) && ! add (inFolder (p.parent_path(), name), deep + 1)) missing.push_back (name);
                continue;
            }
            // Several of them may stand on one line.
            std::string rest = kept;
            for (size_t at; (at = rest.find ("#define")) != std::string::npos;)
            {
                size_t i = at + 7; const auto skip = [&] { while (i < rest.size() && std::isspace ((unsigned char) rest[i])) ++i; }; const auto take = [&] { const size_t a = i; while (i < rest.size() && ! std::isspace ((unsigned char) rest[i])) ++i; return rest.substr (a, i - a); };
                skip(); const std::string name = take(); skip(); const std::string value = take(); if (name.size() > 1 && name[0] == '$') names[name] = filled (value); rest = rest.substr (0, at) + rest.substr (i);
            }
            text += filled (rest) + "\n"; if (text.size() > kMostText) return false;
        }
        return true;
    }
};

using Opcodes = std::map<std::string, std::string>;
} // namespace sfz

inline bool readSfz (const std::filesystem::path& path, SfzMap& out, std::string& error)
{
    using namespace sfz;
    out = {}; Reader r; r.home = path.parent_path(); std::error_code failed;
    if (! std::filesystem::is_regular_file (path, failed)) { error = "The file does not exist."; return false; }
    if (! r.add (path, 0)) { error = "The file cannot be read, or it includes more than can be read."; return false; }
    out.missing = r.missing;

    Opcodes control, global, master, group, region; bool any = false, inRegion = false; Opcodes* to = nullptr;
    const auto finish = [&]
    {
        if (! inRegion) return; inRegion = false; Opcodes all = global; for (const auto* o : { &master, &group, &region }) for (const auto& [k, v] : *o) all[k] = v; region.clear();
        SfzZone z; bool plays = true, hasSample = false; const int shift = [&] { int s = 0; if (const auto i = control.find ("note_offset"); i != control.end()) s += std::atoi (i->second.c_str()); if (const auto i = control.find ("octave_offset"); i != control.end()) s += 12 * std::atoi (i->second.c_str()); return s; }();
        const auto toKey = [&] (const std::string& v, int& k) { const int n = key (v); if (n == -2) return; k = n < 0 ? -1 : std::clamp (n + shift, 0, 127); };
        const auto number = [] (const std::string& v) { const double d = std::strtod (v.c_str(), nullptr); return std::isfinite (d) ? d : 0.0; };
        for (const auto& [k, v] : all)
        {
            if (k == "sample") { hasSample = true; std::string s = v; if (! s.empty() && s[0] == '*') plays = false; else if (const auto i = control.find ("default_path"); i != control.end()) s = i->second + s; z.sample = s; }
            else if (k == "lokey") toKey (v, z.lowKey); else if (k == "hikey") toKey (v, z.highKey);
            else if (k == "lovel") z.softest = std::clamp ((int) number (v), 0, 127); else if (k == "hivel") z.hardest = std::clamp ((int) number (v), 0, 127);
            else if (k == "pitch_keycenter") { if (lower (v) == "sample") z.rootFromFile = true; else { int n = -1; toKey (v, n); if (n >= 0) z.root = n; } }
            else if (k == "pitch_keytrack") z.perKey = std::clamp (0.01 * number (v), -12.0, 12.0);
            else if (k == "tune" || k == "pitch") z.tune += 0.01 * std::clamp (number (v), -9600.0, 9600.0); else if (k == "transpose") z.tune += std::clamp (number (v), -127.0, 127.0);
            else if (k == "volume" || k == "group_volume" || k == "master_volume" || k == "global_volume") z.gainDb += (float) std::clamp (number (v), -144.0, 24.0);
            else if (k == "amplitude") z.gainDb += (float) (20.0 * std::log10 (std::clamp (0.01 * number (v), 1.0e-6, 16.0)));
            else if (k == "pan") z.pan = (float) std::clamp (0.01 * number (v), -1.0, 1.0); else if (k == "amp_veltrack") z.touch = (float) std::clamp (0.01 * number (v), -1.0, 1.0);
            else if (k == "offset") z.from = std::max (0.0, number (v)); else if (k == "end") { const double e = number (v); if (e < 0.0) plays = false; z.to = e + 1.0; }
            else if (k == "loop_mode" || k == "loopmode") { const auto m = lower (v); z.loop = m == "no_loop" ? SfzZone::Loop::off : m == "one_shot" ? SfzZone::Loop::oneShot : m == "loop_continuous" ? SfzZone::Loop::on : m == "loop_sustain" ? SfzZone::Loop::held : z.loop; }
            else if (k == "loop_start" || k == "loopstart") z.loopFrom = std::max (0.0, number (v)); else if (k == "loop_end" || k == "loopend") z.loopTo = number (v) + 1.0;
            else if (k == "loop_crossfade") z.crossSeconds = std::clamp (number (v), 0.0, 10.0);
            else if (k == "ampeg_attack") z.attack = (float) std::clamp (number (v), 0.0, 100.0); else if (k == "ampeg_release") z.release = (float) std::clamp (number (v), 0.001, 100.0);
            else if (k == "seq_length") z.turns = std::clamp ((int) number (v), 1, 128); else if (k == "seq_position") z.turn = std::clamp ((int) number (v), 1, 128);
            else if (k == "lorand") z.chanceLow = (float) number (v); else if (k == "hirand") z.chanceHigh = (float) number (v);
            else if (k == "group" || k == "polyphony_group") z.group = (int) number (v); else if (k == "off_by" || k == "offby") z.offBy = (int) number (v);
            else if (k == "trigger") { const auto t = lower (v); if (t == "first") z.when = SfzZone::When::first; else if (t == "legato") z.when = SfzZone::When::legato; else if (t != "attack") plays = false; }
            else if (k == "sw_last") toKey (v, z.switchKey); else if (k == "sw_lokey") toKey (v, out.switchLow); else if (k == "sw_hikey") toKey (v, out.switchHigh); else if (k == "sw_default") toKey (v, out.switchFirst);
            else if (k.compare (0, 4, "locc") == 0 || k.compare (0, 4, "hicc") == 0)
            {
                // As it stands before anybody has moved the wheel or the pedal.
                const std::string n = k.substr (4); double rest = 0.0; if (const auto i = control.find ("set_cc" + n); i != control.end()) rest = number (i->second); else if (n == "7") rest = 100.0; else if (n == "10") rest = 64.0; else if (n == "11") rest = 127.0;
                if (k[0] == 'l' ? rest < number (v) : rest > number (v)) plays = false;
            }
            else if (k != "sw_label" && k != "region_label" && k != "group_label" && k != "master_label" && k != "global_label") out.unknown.insert (k);
        }
        if (z.lowKey < 0 || z.highKey < z.lowKey || z.hardest < z.softest) plays = false;
        if (hasSample && plays) out.zones.push_back (std::move (z)); else ++out.left;
    };

    const std::string& s = r.text;
    for (size_t i = 0; i < s.size();)
    {
        if (s[i] == '<')
        {
            const size_t end = s.find ('>', i); if (end == std::string::npos) break; const auto name = lower (trim (s.substr (i + 1, end - i - 1))); i = end + 1; finish(); any = true;
            if (name == "control") to = &control; else if (name == "global") { global.clear(); master.clear(); group.clear(); to = &global; } else if (name == "master") { master.clear(); group.clear(); to = &master; }
            else if (name == "group") { group.clear(); to = &group; } else if (name == "region") { region.clear(); inRegion = true; to = &region; } else to = nullptr;
            continue;
        }
        if (! word (s[i])) { ++i; continue; }
        size_t e = i; while (e < s.size() && word (s[e])) ++e;
        if (e >= s.size() || s[e] != '=') { i = e; continue; }
        const std::string name = lower (s.substr (i, e - i)); size_t v = e + 1, last = v;
        // A value goes on to the end of the line, to the next header, or to the next word with a sign of equality: names of files have spaces.
        for (size_t k = v; k <= s.size(); ++k)
        {
            if (k == s.size() || s[k] == '\n' || s[k] == '<') { last = k; break; }
            if (std::isspace ((unsigned char) s[k])) { size_t a = k; while (a < s.size() && s[a] != '\n' && std::isspace ((unsigned char) s[a])) ++a; size_t b = a; while (b < s.size() && word (s[b])) ++b; if (b > a && b < s.size() && s[b] == '=') { last = k; break; } }
        }
        // "key" is three in one, at the level where it stands.
        if (to != nullptr) { const std::string value = trim (s.substr (v, last - v)); if (name == "key") for (const char* k : { "lokey", "hikey", "pitch_keycenter" }) (*to)[k] = value; else (*to)[name] = value; }
        i = last;
    }
    finish();
    if (! any) { error = "This is not an SFZ file: it has no <region>."; return false; }
    if (out.zones.empty()) { error = r.missing.empty() ? "The file has no region that can be played with a key." : "The file includes \"" + r.missing.front() + "\", which is not there."; return false; }
    if (out.zones.size() > 4096) { error = "The file has more than 4096 regions."; return false; }
    return true;
}

// What a WAV says about its own loop and key (its "smpl" part). False when it says nothing.
struct WavMarks { bool loops = false; double from = 0.0, to = 0.0, key = -1.0; };
inline bool readMarks (const std::filesystem::path& path, WavMarks& m)
{
    m = {}; std::error_code failed; const uint64_t size = std::filesystem::file_size (path, failed); std::ifstream in (path, std::ios::binary); if (failed || ! in) return false;
    const auto u32 = [] (const unsigned char* p) { return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24; };
    unsigned char head[8] {}; int guard = 0;
    for (uint64_t at = 12; at + 8 <= size && ++guard < 4096;)
    {
        in.clear(); in.seekg ((std::streamoff) at); in.read ((char*) head, 8); if (! in) break; const uint64_t bytes = u32 (head + 4);
        if (head[0] == 's' && head[1] == 'm' && head[2] == 'p' && head[3] == 'l' && bytes >= 36)
        {
            unsigned char d[60] {}; in.read ((char*) d, (std::streamsize) std::min<uint64_t> (bytes, sizeof (d))); const uint32_t note = u32 (d + 12); if (note <= 127) m.key = note + u32 (d + 16) / 4294967296.0;
            if (u32 (d + 28) > 0 && bytes >= 60) { const double a = u32 (d + 44), b = u32 (d + 48) + 1.0; if (b > a + 1.0) { m.loops = true; m.from = a; m.to = b; } }
            return m.loops || m.key >= 0.0;
        }
        at += 8 + bytes + (bytes & 1);
    }
    return false;
}
} // namespace mr::file
