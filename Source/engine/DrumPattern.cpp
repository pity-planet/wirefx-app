#include "DrumPattern.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace mr
{
namespace
{
constexpr const char* kSoundNames[kNumDrumSounds] { "Kick", "Snare", "Rim", "Clap", "Closed hat", "Open hat", "Pedal hat", "High tom", "Mid tom", "Low tom", "Crash", "Ride", "Bell", "Shaker", "Hand high", "Hand low" };
constexpr const char* kSoundIds[kNumDrumSounds]   { "kick", "snare", "rim", "clap", "closed", "open", "pedal", "tom1", "tom2", "tom3", "crash", "ride", "bell", "shaker", "hand1", "hand2" };
constexpr const char* kSectionIds[kNumDrumSections] { "A", "B", "C", "D", "FillA", "FillB", "FillC", "FillD", "Intro", "Ending" };

struct Level { char letter; int velocity; };
constexpr Level kLevels[] { { 'g', 28 }, { 's', 52 }, { 'm', 78 }, { 'x', 100 }, { 'X', 122 } };

int find (const char* const* list, int n, const std::string& id)
{
    for (int i = 0; i < n; ++i) if (id == list[i]) return i;
    return -1;
}

// Reads digits at `at` and moves on. -1 when there are none.
int number (const std::string& s, size_t& at)
{
    if (at >= s.size() || s[at] < '0' || s[at] > '9') return -1;
    int v = 0;
    while (at < s.size() && s[at] >= '0' && s[at] <= '9') v = std::min (v * 10 + (s[at++] - '0'), 100000);
    return v;
}

// key=value pairs, values with blanks in double quotes, \" and \\ inside them.
struct Field { std::string key, value; };
std::vector<Field> fields (const std::string& line, size_t at)
{
    std::vector<Field> out;
    while (at < line.size())
    {
        while (at < line.size() && line[at] == ' ') ++at;
        const size_t eq = line.find ('=', at);
        if (eq == std::string::npos) break;
        Field f { line.substr (at, eq - at), {} };
        at = eq + 1;
        if (at < line.size() && line[at] == '"')
        {
            for (++at; at < line.size() && line[at] != '"'; ++at)
            {
                if (line[at] == '\\' && at + 1 < line.size()) ++at;
                f.value += line[at];
            }
            ++at;
        }
        else while (at < line.size() && line[at] != ' ') f.value += line[at++];
        out.push_back (std::move (f));
    }
    return out;
}

std::string quoted (const std::string& s)
{
    std::string out = "\"";
    for (char c : s)
    {
        if (c == '"' || c == '\\') out += '\\';
        out += (c == '\n' || c == '\r') ? ' ' : c;
    }
    return out + '"';
}

// Not std::stod: that follows the user's locale and may expect a decimal comma.
double decimal (const std::string& s, double fallback)
{
    size_t at = 0;
    const int whole = number (s, at);
    if (whole < 0) return fallback;
    double v = whole, place = 0.1;
    if (at < s.size() && s[at] == '.')
        for (++at; at < s.size() && s[at] >= '0' && s[at] <= '9'; ++at, place *= 0.1) v += place * (s[at] - '0');
    return v;
}

std::string decimalText (double v, int places)
{
    const double scale = std::pow (10.0, places);
    const long long n = std::llround (std::max (v, 0.0) * scale), unit = (long long) scale;
    std::string out = std::to_string (n / unit);
    long long rest = n % unit;
    if (rest == 0) return out;
    std::string digits = std::to_string (rest);
    digits.insert (0, (size_t) places - digits.size(), '0');
    while (digits.back() == '0') digits.pop_back();
    return out + '.' + digits;
}

std::string trimmed (const std::string& s)
{
    const size_t a = s.find_first_not_of (" \t\r"), b = s.find_last_not_of (" \t\r");
    return a == std::string::npos ? std::string() : s.substr (a, b - a + 1);
}
} // namespace

const char* drumSoundName (int s) noexcept { return s >= 0 && s < kNumDrumSounds ? kSoundNames[s] : ""; }
const char* drumSoundId (int s) noexcept   { return s >= 0 && s < kNumDrumSounds ? kSoundIds[s] : ""; }

bool DrumTrack::silent() const noexcept
{
    for (const auto& s : steps) if (s.velocity > 0) return false;
    return true;
}

DrumMeter DrumMeter::of (int beats, int unit) noexcept
{
    DrumMeter m;
    m.beats = std::clamp (beats, 1, 16);
    m.unit = unit == 2 || unit == 8 || unit == 16 ? unit : 4;
    m.groups.fill (0);
    size_t n = 0;
    int left = m.beats;
    if (m.unit <= 4 && left <= 8)          while (left > 0) { m.groups[n++] = 1; --left; }
    else if (left % 3 == 0)                while (left > 0) { m.groups[n++] = 3; left -= 3; }
    else if (left <= 5)                    { m.groups[n++] = (uint8_t) std::min (left, 3); if (left > 3) m.groups[n++] = (uint8_t) (left - 3); }
    else                                   // twos with the odd one at the end: 2+2+3
    {
        while (left > 3 && n < 7) { m.groups[n++] = 2; left -= 2; }
        m.groups[n++] = (uint8_t) left;
    }
    return m;
}

DrumPattern DrumPattern::blank (const DrumMeter& meter, int stepsPerQuarter)
{
    DrumPattern p;
    p.meter = meter;
    auto& s = p.sections[kVariationA];
    s.bars = 1;
    s.stepsPerQuarter = stepsPerQuarter;
    for (size_t t = 0; t < s.tracks.size(); ++t)
    {
        s.tracks[t].sound = (int) t;
        s.tracks[t].length = (int) std::lround (meter.quarters() * stepsPerQuarter);
    }
    sanitise (p);
    return p;
}

void sanitise (DrumPattern& p)
{
    if (! (p.bpm >= 20.0 && p.bpm <= 400.0)) p.bpm = 120.0;
    if (! (p.swing >= 50.0f && p.swing <= 80.0f)) p.swing = 50.0f;
    if (p.swingUnit != 8) p.swingUnit = 16;

    auto& m = p.meter;
    int sum = 0;
    for (auto g : m.groups) sum += g;
    const bool unitOk = m.unit == 2 || m.unit == 4 || m.unit == 8 || m.unit == 16;
    if (! unitOk || m.beats < 1 || m.beats > 16 || sum != m.beats) m = DrumMeter::of (m.beats, m.unit);

    for (auto& s : p.sections)
    {
        s.bars = std::clamp (s.bars, 0, 64);
        s.stepsPerQuarter = std::clamp (s.stepsPerQuarter, 1, 12);
        for (size_t t = 0; t < s.tracks.size(); ++t)
        {
            auto& track = s.tracks[t];
            if (s.bars == 0) { track = {}; track.sound = (int) t; continue; }
            if (track.sound < 0 || track.sound >= kNumDrumSounds) track.sound = (int) t;
            track.length = std::clamp (track.length, 1, kDrumSteps);
            track.swing = std::clamp (track.swing, 0, 100);
            for (auto& step : track.steps)
            {
                step.velocity = std::min<uint8_t> (step.velocity, 127);
                step.probability = std::min<uint8_t> (step.probability, 100);
                step.ratchet = std::clamp<uint8_t> (step.ratchet, 1, 8);
                step.shift = std::clamp<int8_t> (step.shift, -50, 50);
            }
        }
    }
}

bool drumStepsFromText (const std::string& text, DrumTrack& track, std::string& error)
{
    std::array<DrumStep, kDrumSteps> steps {};
    int n = 0;
    for (size_t at = 0; at < text.size();)
    {
        const char c = text[at++];
        if (c == ' ' || c == '|') continue;
        if (n >= kDrumSteps) { error = "more than 64 steps"; return false; }
        DrumStep step;
        if (c == 'v')
        {
            const int v = number (text, at);
            if (v < 1 || v > 127) { error = "a velocity after v has to be 1..127"; return false; }
            step.velocity = (uint8_t) v;
        }
        else if (c != '.')
        {
            for (const auto& l : kLevels) if (l.letter == c) step.velocity = (uint8_t) l.velocity;
            if (step.velocity == 0) { error = std::string ("unknown step '") + c + "'"; return false; }
        }
        while (at < text.size() && std::string ("*?<>").find (text[at]) != std::string::npos)
        {
            const char what = text[at++];
            const int v = number (text, at);
            const int limit = what == '*' ? 8 : (what == '?' ? 100 : 50);
            if (v < (what == '*' ? 1 : 0) || v > limit) { error = std::string ("bad number after '") + what + "'"; return false; }
            if (what == '*')      step.ratchet = (uint8_t) v;
            else if (what == '?') step.probability = (uint8_t) v;
            else                  step.shift = (int8_t) (what == '<' ? -v : v);
        }
        steps[(size_t) n++] = step;
    }
    if (n == 0) { error = "no steps"; return false; }
    track.steps = steps;
    track.length = n;
    return true;
}

std::string drumStepsToText (const DrumTrack& track)
{
    std::string out;
    for (int i = 0; i < track.length; ++i)
    {
        const auto& s = track.steps[(size_t) i];
        if (i > 0 && i % 4 == 0) out += '|';
        char letter = s.velocity == 0 ? '.' : 0;
        for (const auto& l : kLevels) if (l.velocity == s.velocity) letter = l.letter;
        if (letter) out += letter; else out += 'v' + std::to_string ((int) s.velocity);
        if (s.ratchet != 1)       out += '*' + std::to_string ((int) s.ratchet);
        if (s.probability != 100) out += '?' + std::to_string ((int) s.probability);
        if (s.shift != 0)         out += (s.shift < 0 ? '<' : '>') + std::to_string (std::abs ((int) s.shift));
    }
    return out;
}

bool drumMeterFromText (const std::string& text, DrumMeter& meter)
{
    size_t at = 0;
    const int beats = number (text, at);
    if (beats < 1 || beats > 16 || at >= text.size() || text[at++] != '/') return false;
    const int unit = number (text, at);
    if (unit != 2 && unit != 4 && unit != 8 && unit != 16) return false;
    DrumMeter m = DrumMeter::of (beats, unit);
    if (at < text.size())
    {
        if (text[at++] != ':') return false;
        m.groups.fill (0);
        int sum = 0;
        for (size_t n = 0;; ++n)
        {
            const int g = number (text, at);
            if (g < 1 || g > 15 || n >= m.groups.size()) return false;
            m.groups[n] = (uint8_t) g;
            sum += g;
            if (at == text.size()) break;
            if (text[at++] != '+') return false;
        }
        if (sum != beats) return false;
    }
    meter = m;
    return true;
}

std::string drumMeterToText (const DrumMeter& m)
{
    std::string out = std::to_string (m.beats) + '/' + std::to_string (m.unit);
    if (m == DrumMeter::of (m.beats, m.unit)) return out;
    char next = ':';
    for (auto g : m.groups) if (g > 0) { out += next; out += std::to_string ((int) g); next = '+'; }
    return out;
}

std::string toText (const DrumPattern& p)
{
    std::string out = "pattern id=" + quoted (p.id) + " name=" + quoted (p.name) + " genre=" + quoted (p.genre) + " kit=" + quoted (p.kit)
                    + " meter=" + drumMeterToText (p.meter) + " bpm=" + decimalText (p.bpm, 3) + " swing=" + decimalText (p.swing, 2) + '/' + std::to_string (p.swingUnit) + '\n';
    for (size_t i = 0; i < p.sections.size(); ++i)
    {
        const auto& s = p.sections[i];
        if (s.bars == 0) continue;
        out += std::string ("section ") + kSectionIds[i] + " grid=" + std::to_string (s.stepsPerQuarter) + " bars=" + std::to_string (s.bars) + '\n';
        for (size_t t = 0; t < s.tracks.size(); ++t)
        {
            const auto& track = s.tracks[t];
            DrumTrack plain; plain.sound = (int) t;
            if (track == plain) continue;
            // Steps behind the end of a track are kept too: shortening it is not deleting.
            if (track.sound != (int) t) out += std::to_string (t) + ':';
            out += drumSoundId (track.sound);
            if (track.swing != 100) out += '/' + std::to_string (track.swing);
            out += ' ' + drumStepsToText (track);
            DrumTrack hidden = track; int last = 0;
            for (int k = track.length; k < kDrumSteps; ++k) if (track.steps[(size_t) k] != DrumStep {}) last = k + 1;
            if (last > 0)
            {
                hidden.length = last - track.length;
                std::rotate (hidden.steps.begin(), hidden.steps.begin() + track.length, hidden.steps.end());
                out += " ; " + drumStepsToText (hidden);
            }
            out += '\n';
        }
    }
    return out;
}

std::optional<DrumPattern> drumPatternFromText (const std::string& text, std::string& error)
{
    DrumPattern p;
    for (auto& s : p.sections) for (size_t t = 0; t < s.tracks.size(); ++t) s.tracks[t].sound = (int) t;
    std::istringstream in (text);
    std::string line;
    int number_ = 0, section = -1;
    bool started = false;
    const auto fail = [&] (const std::string& why) { error = "line " + std::to_string (number_) + ": " + why; return std::nullopt; };

    while (std::getline (in, line))
    {
        ++number_;
        line = trimmed (line);
        if (line.empty() || line[0] == '#') continue;
        const size_t blank = line.find (' ');
        const std::string word = line.substr (0, blank);

        if (word == "pattern")
        {
            started = true;
            for (const auto& f : fields (line, word.size()))
            {
                if (f.key == "id") p.id = f.value;
                else if (f.key == "name") p.name = f.value;
                else if (f.key == "genre") p.genre = f.value;
                else if (f.key == "kit") p.kit = f.value;
                else if (f.key == "bpm") p.bpm = decimal (f.value, 120.0);
                else if (f.key == "meter") { if (! drumMeterFromText (f.value, p.meter)) return fail ("bad meter " + f.value); }
                else if (f.key == "swing")
                {
                    p.swing = (float) decimal (f.value, 50.0);
                    const size_t slash = f.value.find ('/');
                    p.swingUnit = slash != std::string::npos && f.value.substr (slash + 1) == "8" ? 8 : 16;
                }
                // Unknown keys are skipped, so a newer file still loads.
            }
            continue;
        }
        if (! started) return fail ("a pattern has to start with the word pattern");

        if (word == "section")
        {
            if (blank == std::string::npos) return fail ("section without a name");
            const std::string rest = trimmed (line.substr (blank));
            const size_t end = rest.find (' ');
            section = find (kSectionIds, kNumDrumSections, rest.substr (0, end));
            if (section < 0) return fail ("unknown section");
            auto& s = p.sections[(size_t) section];
            s.bars = 1;
            if (end != std::string::npos)
                for (const auto& f : fields (rest, end))
                {
                    if (f.key == "bars") s.bars = std::clamp ((int) decimal (f.value, 1.0), 1, 64);
                    if (f.key == "grid") s.stepsPerQuarter = std::clamp ((int) decimal (f.value, 4.0), 1, 12);
                }
            continue;
        }
        if (section < 0) return fail ("a track before the first section");
        if (blank == std::string::npos) return fail ("a track without steps");

        size_t at = 0;
        int index = number (word, at);
        std::string id = word;
        if (index >= 0)
        {
            if (index >= kDrumTracks || at >= word.size() || word[at] != ':') return fail ("bad track number");
            id = word.substr (at + 1);
        }
        int swing = 100;
        if (const size_t slash = id.find ('/'); slash != std::string::npos)
        {
            swing = std::clamp ((int) decimal (id.substr (slash + 1), 100.0), 0, 100);
            id.resize (slash);
        }
        const int sound = find (kSoundIds, kNumDrumSounds, id);
        if (sound < 0) return fail ("unknown sound " + id);
        auto& track = p.sections[(size_t) section].tracks[(size_t) (index >= 0 ? index : sound)];
        track.sound = sound;
        track.swing = swing;
        std::string steps = line.substr (blank), why;
        const size_t cut = steps.find (';');
        if (! drumStepsFromText (steps.substr (0, cut), track, why)) return fail (why);
        if (cut != std::string::npos)
        {
            DrumTrack hidden;
            if (! drumStepsFromText (steps.substr (cut + 1), hidden, why)) return fail (why);
            for (int k = 0; k < hidden.length && track.length + k < kDrumSteps; ++k) track.steps[(size_t) (track.length + k)] = hidden.steps[(size_t) k];
        }
    }
    if (! started) return fail ("empty");
    sanitise (p);
    return p;
}
} // namespace mr
