#pragma once
// The partials of the K5000S kind as the player has drawn them: how strong each of the 64 is in both sources, and how it comes
// and goes. A change belongs to the sound it was drawn in; only what differs from that sound is kept, as text (OwnText.h).
#include "OwnText.h"

#include <array>

namespace mr::synth
{
constexpr int kDrawn = 64;
// A partial waits, rises, falls towards `first` and then goes on towards `second`; in a loop it wanders between the two.
// Seconds; a fall is within 5 % of its goal after its time.
struct PartialCourse
{
    float wait = 0.0f, rise = 0.005f, fall = 1.0f, first = 1.0f, go = 1.0f, second = 1.0f; bool loop = false; bool operator== (const PartialCourse&) const = default;
    // How strong it is at a time after the key was struck, 0..1: the same steps as in the instrument, for the page.
    float at (float seconds) const noexcept
    {
        if (seconds < wait) return 0.0f; float t = seconds - wait; if (t < rise) return t / std::max (1.0e-4f, rise); t -= rise; float e = 1.0f, to = first, long_ = fall; for (int guard = 0; guard < 64; ++guard) { if (t < long_ || (guard > 0 && ! loop)) return to + (e - to) * std::exp (-3.0f * t / std::max (1.0e-3f, long_)); e = to + (e - to) * 0.0498f; t -= long_; const bool back = guard % 2 == 0; to = back ? second : first; long_ = back ? go : fall; } return e;
    }
};
struct PartialRow { std::array<float, kDrawn> level {}; std::array<PartialCourse, kDrawn> course; };      // level: amplitude
using PartialSound = std::array<PartialRow, 2>;
struct PartialEdit { int sound = 0, source = 0, partial = 0; float level = 0.0f; PartialCourse course; bool operator== (const PartialEdit&) const = default; };

inline std::string toText (const std::vector<PartialEdit>& edits)
{
    std::string s; for (const auto& e : edits) s += ownLine ("partial", e.sound + 1, e.source + 1, e.partial + 1, 20.0 * std::log10 (std::max (e.level, 1.0e-6f)), e.course.wait, e.course.rise, e.course.fall, e.course.first, e.course.go, e.course.second, e.course.loop ? 1 : 0); return s.empty() ? s : "partials 1\n" + s;
}
inline bool fromText (const std::string& text, std::vector<PartialEdit>& edits, std::string& error)
{
    edits.clear(); if (text.empty()) return true; const auto lines = readOwn (text); if (lines.empty() || lines.front().word != "partials") { error = "These are no partials."; return false; }
    for (const auto& l : lines)
    {
        if (l.word != "partial" || l.numbers.size() < 4) continue; PartialEdit e; e.sound = l.whole (0, 0, 999) - 1; e.source = l.whole (1, 0, 99) - 1; e.partial = l.whole (2, 0, 999) - 1; if (e.sound < 0 || e.source < 0 || e.source > 1 || e.partial < 0 || e.partial >= kDrawn) continue;
        const double db = l.within (3, -120.0, 6.0); e.level = db <= -119.0 ? 0.0f : (float) std::pow (10.0, 0.05 * db); auto& c = e.course; c.wait = (float) l.within (4, 0.0, 20.0); c.rise = (float) l.within (5, 0.0005, 20.0, 0.005); c.fall = (float) l.within (6, 0.005, 60.0, 1.0); c.first = (float) l.within (7, 0.0, 1.0, 1.0); c.go = (float) l.within (8, 0.005, 60.0, 1.0); c.second = (float) l.within (9, 0.0, 1.0, 1.0); c.loop = l.whole (10, 0, 1) != 0; edits.push_back (e);
    }
    return true;
}
class HasPartials
{
public:
    virtual ~HasPartials() = default;
    virtual PartialSound partials (int sound, bool changed) const = 0;                  // control thread; changed: with what the player has drawn
    virtual float partialNow (int source, int partial) const noexcept = 0;              // amplitude of the key struck last
};
} // namespace mr::synth
