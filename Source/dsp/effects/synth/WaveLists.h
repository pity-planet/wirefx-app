#pragma once
// The player's own lists of waves for the Wavestation kind: which waves follow each other, how long, at what pitch and level, and
// how they hand over. Four of them in a rig, as text (OwnText.h). The page that edits them and the instrument read them from here.
#include "OwnText.h"

#include <array>

namespace mr::synth
{
constexpr int kOwnWaves = 8, kOwnLists = 4, kMostListSteps = 64;
// wave: the place of a wave of the instrument in its own order, or behind the last of them the player's files 1 to 8.
// length and fade in 24ths of a quarter note.
struct ListStep { int wave = 0, semi = 0, cents = 0; double level = 1.0; int length = 12, fade = 4; bool operator== (const ListStep&) const = default; };
// from below 0: it stays on its last step.
struct WaveList { int from = 0, to = 0; bool turns = false; std::vector<ListStep> steps; bool operator== (const WaveList&) const = default; };
using WaveLists = std::array<WaveList, kOwnLists>;

inline std::string toText (const WaveLists& all)
{
    std::string s; for (size_t i = 0; i < all.size(); ++i) { const auto& l = all[i]; if (l.steps.empty()) continue; s += ownLine ("list", i + 1, l.from, l.to, l.turns ? 1 : 0); for (const auto& p : l.steps) s += ownLine ("step", p.wave, p.semi, p.cents, p.level, p.length, p.fade); } return s.empty() ? s : "wavelists 1\n" + s;
}
inline bool fromText (const std::string& text, WaveLists& all, std::string& error)
{
    all = {}; if (text.empty()) return true; const auto lines = readOwn (text); if (lines.empty() || lines.front().word != "wavelists") { error = "These are no wave lists."; return false; } WaveList* now = nullptr;
    for (const auto& l : lines)
    {
        if (l.word == "list") { const int i = l.whole (0, 0, 1000); now = i >= 1 && i <= kOwnLists ? &all[(size_t) i - 1] : nullptr; if (now != nullptr) { *now = {}; now->from = l.whole (1, -1, kMostListSteps - 1); now->to = l.whole (2, 0, kMostListSteps - 1); now->turns = l.whole (3, 0, 1) != 0; } }
        else if (l.word == "step" && now != nullptr && (int) now->steps.size() < kMostListSteps) { ListStep s; s.wave = l.whole (0, 0, 999); s.semi = l.whole (1, -48, 48); s.cents = l.whole (2, -100, 100); s.level = l.within (3, 0.0, 1.5, 1.0); s.length = l.whole (4, 1, 960, 12); s.fade = l.whole (5, 1, 960, 1); now->steps.push_back (s); }
    }
    for (auto& w : all) { const int last = std::max (0, (int) w.steps.size() - 1); w.from = std::min (w.from, last); w.to = std::clamp (w.to, std::max (0, w.from), last); }
    return true;
}
WaveList builtInList (int);                             // one of the 14 the instrument brings, to begin with
int wavesOfVectorPath();                                // how many waves it has; behind them the player's files
} // namespace mr::synth
