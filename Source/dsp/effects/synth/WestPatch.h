#pragma once
// The cables of the Buchla kind and its five steps, as the player has set them. Two kinds that never meet: control cables carry
// a voltage from what moves to what is moved, sound cables carry what is heard. The instrument has a wiring of its own, whose
// depths are its dials; every one of those can be pulled, and up to 24 cables can be added. Kept in the rig as text (OwnText.h).
#include "OwnText.h"

#include <array>

namespace mr::synth::west
{
enum From { envelope, sequence, randomA, randomB, pulser, pressure, wheel, keyboard, strike, slowMod, numFrom };
enum To { toPitch, toTimbre, toSymmetry, toOrder, toModPitch, toIndex, toGate, toPeriod, toDecay, numTo };
enum Out { sineOut, shapeOut, folderOut, modOut, gateOut, inputOut, noiseOut, numOut };
enum In { folderIn, gateIn, mainOut, pitchIn, modPitchIn, numIn };
constexpr const char* kFromNames[numFrom] { "Envelope", "Sequence", "Random A", "Random B", "Pulser", "Pressure", "Wheel", "Key", "Strike", "Mod osc, slow" };
constexpr const char* kToNames[numTo] { "Pitch", "Timbre", "Symmetry", "Order", "Mod pitch", "Mod index", "Gate", "Period", "Decay" };
constexpr const char* kOutNames[numOut] { "Osc sine", "Osc shape", "Folder", "Mod osc", "Gate", "Input", "Noise" };
constexpr const char* kInNames[numIn] { "Folder", "Gate", "Out", "Osc FM", "Mod osc FM" };

// The wiring it comes with. dial: the parameter that is its depth, empty when it has none.
struct Normal { bool sound; int from, to; const char* dial; };
enum N { nEnvGate, nEnvTimbre, nEnvIndex, nRandomPitch, nRandomTimbre, nPressTimbre, nWheelIndex, nKeyPitch, nStrikeGate, nSineFolder, nFolderGate, nGateOut, nModPitch, numNormal };
constexpr Normal kNormals[numNormal] { { false, envelope, toGate, "gate" }, { false, envelope, toTimbre, "envtimbre" }, { false, envelope, toIndex, "envindex" }, { false, randomA, toPitch, "pitchrandom" }, { false, randomB, toTimbre, "timbrerandom" }, { false, pressure, toTimbre, "touch" },
    { false, wheel, toIndex, "" }, { false, keyboard, toPitch, "" }, { false, strike, toGate, "strength" }, { true, sineOut, folderIn, "timbre" }, { true, folderOut, gateIn, "" }, { true, gateOut, mainOut, "level" }, { true, modOut, pitchIn, "index" } };

constexpr int kMostCables = 24, kSteps = 5;
struct Cable { bool sound = false; int from = 0, to = 0; double amount = 5.0; bool operator== (const Cable&) const = default; };      // amount -10..10
struct Steps
{
    int count = 5; bool byKeys = false;                 // three, four or five of them; stepped by the pulser or by every key
    std::array<double, kSteps> volts { 0.0, 3.0, 5.0, 7.0, 10.0 }; std::array<bool, kSteps> pulse { true, true, true, true, true };      // 0..10; pulse: the step strikes the envelope
    bool operator== (const Steps&) const = default;
};
struct Patch
{
    std::array<bool, numNormal> plugged; std::vector<Cable> cables; Steps steps;
    Patch() { plugged.fill (true); } bool operator== (const Patch&) const = default;
    bool plain() const { return *this == Patch(); }
};

inline std::string toText (const Patch& p)
{
    if (p.plain()) return {}; std::string s = "patch 1\n"; for (int i = 0; i < numNormal; ++i) if (! p.plugged[(size_t) i]) s += ownLine ("pulled", i);
    for (const auto& c : p.cables) s += ownLine (c.sound ? "sound" : "control", c.from, c.to, c.amount);
    if (! (p.steps == Steps())) { s += ownLine ("steps", p.steps.count, p.steps.byKeys ? 1 : 0); for (size_t i = 0; i < kSteps; ++i) s += ownLine ("step", i + 1, p.steps.volts[i], p.steps.pulse[i] ? 1 : 0); }
    return s;
}
inline bool fromText (const std::string& text, Patch& p, std::string& error)
{
    p = {}; if (text.empty()) return true; const auto lines = readOwn (text); if (lines.empty() || lines.front().word != "patch") { error = "This is no patch."; return false; }
    for (const auto& l : lines)
    {
        if (l.word == "pulled") { const int i = l.whole (0, -1, 999, -1); if (i >= 0 && i < numNormal) p.plugged[(size_t) i] = false; }
        else if ((l.word == "sound" || l.word == "control") && (int) p.cables.size() < kMostCables)
        {
            Cable c { l.word == "sound", l.whole (0, -1, 999, -1), l.whole (1, -1, 999, -1), l.within (2, -10.0, 10.0) }; if (c.from < 0 || c.to < 0 || c.from >= (c.sound ? (int) numOut : (int) numFrom) || c.to >= (c.sound ? (int) numIn : (int) numTo)) continue;
            bool twice = false; for (auto& o : p.cables) if (o.sound == c.sound && o.from == c.from && o.to == c.to) { o.amount = c.amount; twice = true; } if (! twice) p.cables.push_back (c);
        }
        else if (l.word == "steps") { p.steps.count = l.whole (0, 3, kSteps, kSteps); p.steps.byKeys = l.whole (1, 0, 1) != 0; }
        else if (l.word == "step") { const int i = l.whole (0, 0, 99) - 1; if (i >= 0 && i < kSteps) { p.steps.volts[(size_t) i] = l.within (1, 0.0, 10.0); p.steps.pulse[(size_t) i] = l.whole (2, 0, 1, 1) != 0; } }
    }
    return true;
}
} // namespace mr::synth::west
