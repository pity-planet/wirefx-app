#pragma once
// What the names of audio devices tell. The same interface has another name with every driver, and the computer's own
// microphone is an input like any other to all of them.
#include <juce_core/juce_core.h>

namespace hardware
{
// Another driver has other names for the same hardware: the one with most words in common. A short
// word like "One" proves nothing, unless a name has no other. known: whether there is such a one.
inline juce::String similar (const juce::StringArray& names, const juce::String& before, int standard, bool& known)
{
    using namespace juce; known = before.isNotEmpty() && names.contains (before); if (known) return before;
    const auto words = [] (const String& s)
    {
        static const auto common = StringArray::fromTokens (String::fromUTF8 ("microphone mic line speaker speakers headphone headphones headset input inputs output outputs in out analog analogue stereo mono channel channels main primary sound audio interface device usb asio driver digital high definition array "
                                                                              "마이크 스피커 헤드폰 헤드셋 라인 배열 입력 출력 스테레오 디지털 오디오 장치"), false);
        StringArray w; w.addTokens (s.toLowerCase(), " ()[]-_,.:/&+", {}); for (int i = w.size(); --i >= 0;) if (w[i].length() < 2 || common.contains (w[i])) w.remove (i);
        w.removeDuplicates (false); return w;
    };
    const auto mine = words (before); int best = -1, most = 0;
    for (int i = 0; i < names.size(); ++i)
    {
        const auto theirs = words (names[i]); int n = 0, longest = 0; for (const auto& w : theirs) if (mine.contains (w)) { ++n; longest = jmax (longest, w.length()); }
        if (n > most && (longest > 3 || n == jmin (mine.size(), theirs.size()))) { most = n; best = i; }
    }
    known = best >= 0; return names[known ? best : isPositiveAndBelow (standard, names.size()) ? standard : 0];
}

// The name of the thing on the table: "Studio One" out of "Line (Studio One)" and "2- Studio One". Empty: it says no more than it did.
inline juce::String inner (const juce::String& n)
{
    using namespace juce; const auto s = n.endsWithChar (')') ? n.fromFirstOccurrenceOf ("(", false, false).dropLastCharacters (1) : String();
    return CharacterFunctions::isDigit (s[0]) && s.contains ("- ") ? s.fromFirstOccurrenceOf ("- ", false, false) : s;     // Windows numbers a second one: "2- Studio One"
}
// Names for a sentence. "Speakers (Studio One)" and "Line (Studio One)" are one thing on
// the table, "Studio One", and a very long name leaves room for the rest of the sentence.
inline juce::String inWords (const juce::StringArray& devices)
{
    using namespace juce; StringArray n (devices); n.removeEmptyStrings(); n.removeDuplicates (false);
    if (n.size() == 2 && inner (n[0]).isNotEmpty() && inner (n[0]) == inner (n[1])) n = StringArray (inner (n[0]));
    const int room = n.size() > 1 ? 24 : 34; for (auto& s : n) { if (s.length() > room && inner (s).isNotEmpty()) s = inner (s); if (s.length() > room) s = s.substring (0, room - 2).trimEnd() + "..."; }
    return n.joinIntoString (" and ");
}

// What is built into the computer, and the drivers that only stand in front of it. No guitar is plugged in there.
inline bool ofComputer (const juce::String& name)
{
    for (const char* w : { "microphone array", "\xeb\xa7\x88\xec\x9d\xb4\xed\x81\xac \xeb\xb0\xb0\xec\x97\xb4", "realtek", "built-in", "builtin", "internal mic", "smart sound", "high definition audio", "macbook", "conexant", "asio4all", "flexasio", "fl studio asio", "generic low latency" }) if (name.containsIgnoreCase (juce::String::fromUTF8 (w))) return true; return false;
}
} // namespace hardware
