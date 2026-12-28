#pragma once
// The steps of the TB-303 kind. The instrument brings sixteen patterns; every one of them can be written over by the player, and
// what was changed is kept in the rig as text (OwnText.h). Choosing another pattern plays that one; taking the change back
// brings the first one again.
#include "OwnText.h"

#include <array>

namespace mr::synth
{
// Notes in semitones from the root. Marks: . plain, a accent, s slides into the next step, b both, ~ the note before is held on, - rest.
struct AcidPattern
{
    std::array<signed char, 16> note {}; std::array<char, 16> mark { '.', '.', '.', '.', '.', '.', '.', '.', '.', '.', '.', '.', '.', '.', '.', '.' };
    bool operator== (const AcidPattern&) const = default;
    bool rests (int i) const noexcept { return mark[(size_t) i] == '-'; } bool holds (int i) const noexcept { return mark[(size_t) i] == '~'; }
    bool accent (int i) const noexcept { return mark[(size_t) i] == 'a' || mark[(size_t) i] == 'b'; } bool slides (int i) const noexcept { return mark[(size_t) i] == 's' || mark[(size_t) i] == 'b'; }
    void set (int i, bool hard, bool slide) noexcept { mark[(size_t) i] = hard ? (slide ? 'b' : 'a') : slide ? 's' : '.'; }
};
constexpr int kAcidPatterns = 16;
struct AcidEdits { std::array<AcidPattern, kAcidPatterns> pattern; std::array<bool, kAcidPatterns> changed {}; };

AcidPattern acidPattern (int);                          // as the instrument brings it

inline std::string toText (const AcidEdits& e)
{
    std::string s; for (int p = 0; p < kAcidPatterns; ++p) if (e.changed[(size_t) p]) { s += "pattern " + std::to_string (p + 1); for (const auto n : e.pattern[(size_t) p].note) s += " " + std::to_string ((int) n); s += " :" + std::string (e.pattern[(size_t) p].mark.begin(), e.pattern[(size_t) p].mark.end()) + "\n"; }
    return s.empty() ? s : "acid 1\n" + s;
}
inline bool fromText (const std::string& text, AcidEdits& e, std::string& error)
{
    e = {}; if (text.empty()) return true; const auto lines = readOwn (text); if (lines.empty() || lines.front().word != "acid") { error = "These are no steps for this instrument."; return false; }
    for (const auto& l : lines)
    {
        if (l.word != "pattern") continue; const int p = l.whole (0, 0, 999) - 1; if (p < 0 || p >= kAcidPatterns) continue; auto& a = e.pattern[(size_t) p]; a = {}; e.changed[(size_t) p] = true;
        for (size_t i = 0; i < 16; ++i) { a.note[i] = (signed char) l.whole (i + 1, -24, 36); if (i < l.rest.size() && std::string (".asb~-").find (l.rest[i]) != std::string::npos) a.mark[i] = l.rest[i]; }
    }
    return true;
}
} // namespace mr::synth
