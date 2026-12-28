#pragma once
// A voice of the DX7 kind as its published data format describes it: six operators, a pitch envelope, one LFO. The instrument
// plays it, the page edits it, a rig keeps what was changed as text (OwnText.h), and a voice can go out again as a file that the
// original reads (one voice, 163 bytes).
#include "OwnText.h"

#include <array>
#include <cstdint>
#include <cstring>

namespace mr::synth
{
constexpr int kFmOps = 6;
struct FmOperator
{
    std::array<uint8_t, 4> rate { 99, 99, 99, 99 }, level { 99, 99, 99, 0 };
    uint8_t breakPoint = 39, leftDepth = 0, rightDepth = 0, leftCurve = 0, rightCurve = 0;  // curves: -line, -bend, +bend, +line
    uint8_t rateScaling = 0, tremolo = 0, velocity = 0, output = 0, fixed = 0, coarse = 1, fine = 0, detune = 7;
    bool operator== (const FmOperator&) const = default;
};
struct FmVoice
{
    std::array<FmOperator, kFmOps> op;                                      // op[0] is operator 1
    std::array<uint8_t, 4> pitchRate { 99, 99, 99, 99 }, pitchLevel { 50, 50, 50, 50 };
    uint8_t algorithm = 0, feedback = 0, sync = 1, lfoSpeed = 35, lfoDelay = 0, lfoPitch = 0, lfoLevel = 0, lfoSync = 1, lfoWave = 0, lfoSense = 3, transpose = 24;
    char name[11] = "";
    // The sound, not the name.
    bool sounds (const FmVoice& o) const noexcept { return op == o.op && pitchRate == o.pitchRate && pitchLevel == o.pitchLevel && algorithm == o.algorithm && feedback == o.feedback && sync == o.sync && lfoSpeed == o.lfoSpeed && lfoDelay == o.lfoDelay && lfoPitch == o.lfoPitch && lfoLevel == o.lfoLevel && lfoSync == o.lfoSync && lfoWave == o.lfoWave && lfoSense == o.lfoSense && transpose == o.transpose; }
};

// Everything an operator has, in the order of the format, with the largest value.
struct FmField { const char* name; uint8_t most; };
constexpr FmField kFmFields[21] { { "Rate 1", 99 }, { "Rate 2", 99 }, { "Rate 3", 99 }, { "Rate 4", 99 }, { "Level 1", 99 }, { "Level 2", 99 }, { "Level 3", 99 }, { "Level 4", 99 }, { "Break point", 99 }, { "Left depth", 99 }, { "Right depth", 99 }, { "Left curve", 3 }, { "Right curve", 3 },
    { "Rate scaling", 7 }, { "Tremolo", 3 }, { "Velocity", 7 }, { "Output level", 99 }, { "Fixed", 1 }, { "Coarse", 31 }, { "Fine", 99 }, { "Detune", 14 } };
inline uint8_t& fieldOf (FmOperator& o, int i) noexcept
{
    uint8_t* const all[21] { &o.rate[0], &o.rate[1], &o.rate[2], &o.rate[3], &o.level[0], &o.level[1], &o.level[2], &o.level[3], &o.breakPoint, &o.leftDepth, &o.rightDepth, &o.leftCurve, &o.rightCurve, &o.rateScaling, &o.tremolo, &o.velocity, &o.output, &o.fixed, &o.coarse, &o.fine, &o.detune }; return *all[std::clamp (i, 0, 20)];
}
// Behind the operators: the pitch envelope and what belongs to all of them.
constexpr FmField kFmCommon[19] { { "Pitch rate 1", 99 }, { "Pitch rate 2", 99 }, { "Pitch rate 3", 99 }, { "Pitch rate 4", 99 }, { "Pitch level 1", 99 }, { "Pitch level 2", 99 }, { "Pitch level 3", 99 }, { "Pitch level 4", 99 }, { "Algorithm", 31 }, { "Feedback", 7 }, { "Key sync", 1 },
    { "LFO speed", 99 }, { "LFO delay", 99 }, { "LFO pitch depth", 99 }, { "LFO level depth", 99 }, { "LFO key sync", 1 }, { "LFO wave", 5 }, { "Pitch sensitivity", 7 }, { "Transpose", 48 } };
inline uint8_t& commonOf (FmVoice& v, int i) noexcept
{
    uint8_t* const all[19] { &v.pitchRate[0], &v.pitchRate[1], &v.pitchRate[2], &v.pitchRate[3], &v.pitchLevel[0], &v.pitchLevel[1], &v.pitchLevel[2], &v.pitchLevel[3], &v.algorithm, &v.feedback, &v.sync, &v.lfoSpeed, &v.lfoDelay, &v.lfoPitch, &v.lfoLevel, &v.lfoSync, &v.lfoWave, &v.lfoSense, &v.transpose }; return *all[std::clamp (i, 0, 18)];
}
inline unsigned printOf (const FmVoice& v) noexcept { FmVoice c = v; unsigned h = 2166136261u; for (auto& o : c.op) for (int i = 0; i < 21; ++i) h = (h ^ fieldOf (o, i)) * 16777619u; for (int i = 0; i < 19; ++i) h = (h ^ commonOf (c, i)) * 16777619u; return h & 0xFFFFFFu; }

// A voice the player has changed. It belongs to the sound it was made of, and to the slot when that came from a file: choosing
// another sound plays that one, coming back brings the changed one again. print: of the voice it was made of, so that it is not
// laid over a stranger when another file is loaded.
struct FmEdit { int sound = 1, slot = 1; unsigned print = 0; FmVoice voice; };

inline std::string toText (const std::vector<FmEdit>& edits)
{
    if (edits.empty()) return {}; std::string s = "voices 1\n";
    for (const auto& e : edits)
    {
        FmVoice v = e.voice; s += ownLine ("voice", e.sound, e.slot, e.print); s.pop_back(); s += std::string (" :") + v.name + "\n";
        for (int o = 0; o < kFmOps; ++o) { s += "op " + std::to_string (o + 1); for (int i = 0; i < 21; ++i) s += " " + std::to_string (fieldOf (v.op[(size_t) o], i)); s += "\n"; }
        s += "all"; for (int i = 0; i < 19; ++i) s += " " + std::to_string (commonOf (v, i)); s += "\n";
    }
    return s;
}
inline bool fromText (const std::string& text, std::vector<FmEdit>& edits, std::string& error)
{
    edits.clear(); if (text.empty()) return true; const auto lines = readOwn (text); if (lines.empty() || lines.front().word != "voices") { error = "These are no voices for six operators."; return false; }
    for (const auto& l : lines)
    {
        if (l.word == "voice" && edits.size() < 128) { FmEdit e; e.sound = l.whole (0, 0, 999); e.slot = l.whole (1, 1, 32, 1); e.print = (unsigned) l.whole (2, 0, 0xFFFFFF); std::snprintf (e.voice.name, sizeof (e.voice.name), "%.10s", l.rest.c_str()); edits.push_back (e); }
        else if (l.word == "op" && ! edits.empty()) { const int o = l.whole (0, 1, kFmOps, 1) - 1; for (int i = 0; i < 21 && i + 1 < (int) l.numbers.size(); ++i) fieldOf (edits.back().voice.op[(size_t) o], i) = (uint8_t) l.whole ((size_t) i + 1, 0, kFmFields[i].most); }
        else if (l.word == "all" && ! edits.empty()) for (int i = 0; i < 19 && i < (int) l.numbers.size(); ++i) commonOf (edits.back().voice, i) = (uint8_t) l.whole ((size_t) i, 0, kFmCommon[i].most);
    }
    return true;
}

// The bulk data of one voice, operator 6 first, as the original sends and takes it.
inline std::vector<uint8_t> toSyx (const FmVoice& voice)
{
    FmVoice v = voice; std::vector<uint8_t> d { 0xF0, 0x43, 0x00, 0x00, 0x01, 0x1B }; const size_t start = d.size();
    for (int o = kFmOps - 1; o >= 0; --o) for (int i = 0; i < 21; ++i) d.push_back (fieldOf (v.op[(size_t) o], i)); for (int i = 0; i < 19; ++i) d.push_back (commonOf (v, i));
    const size_t n = std::strlen (v.name); for (size_t i = 0; i < 10; ++i) d.push_back (i < n && v.name[i] >= 32 && v.name[i] < 127 ? (uint8_t) v.name[i] : (uint8_t) ' ');
    unsigned sum = 0; for (size_t i = start; i < d.size(); ++i) sum += d[i]; d.push_back ((uint8_t) ((128u - (sum & 127u)) & 127u)); d.push_back (0xF7); return d;
}

// For the page. All on the control thread but the loudness.
class HasFmVoices
{
public:
    virtual ~HasFmVoices() = default;
    virtual FmVoice voiceOf (int sound, int slot, bool changed) const = 0;      // sound 0: from the file; changed: with what the player did to it
    virtual std::vector<std::string> voicesOfFile() const = 0;                  // names, empty without a file
    virtual float loudnessOf (int op) const noexcept = 0;                       // 0..1, of the key struck last
    static unsigned wiring (int algorithm, int op) noexcept;                    // bits: who bends operator op (0..5)
    static unsigned heard (int algorithm) noexcept; static std::pair<int, int> loop (int algorithm) noexcept;      // who is heard; where the feedback comes from and goes
};
} // namespace mr::synth
