#pragma once
// The name of the app and the places where it keeps things.
//
// It is called ".wirefx". Files and folders are "wirefx": macOS and Linux hide whatever begins with a dot, and then
// neither the player nor a DAW finds the plug-in. Until test14 the app was called "Modular Rig". Whoever has used it
// under that name keeps the folder with the presets where it is; settings are copied once and the old ones stay.
#include <juce_core/juce_core.h>

namespace brand
{
inline constexpr const char* name = ".wirefx";
inline constexpr const char* file = "wirefx";
inline constexpr const char* before = "Modular Rig";
inline constexpr const char* version = "0.1.0 test15l";

inline juce::String rights() { return juce::String::fromUTF8 ("\xc2\xa9 2026 yhk."); }

// Tests set this to a folder of their own, so that they never write among the player's files.
inline juce::File& insteadOfDocuments() { static juce::File folder; return folder; }

// Presets, sounds, recordings, songs.
inline juce::File documents()
{
    if (insteadOfDocuments() != juce::File()) return insteadOfDocuments();
    const auto all = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    const auto old = all.getChildFile (before), now = all.getChildFile (file);
    return old.isDirectory() && ! now.isDirectory() ? old : now;
}
// What the app remembers for itself, such as favourites. `now` is made from `old` the first time.
inline juce::File carriedOver (const juce::File& now, const juce::File& old)
{
    if (! now.existsAsFile() && old.existsAsFile() && now.getParentDirectory().createDirectory().wasOk()) old.copyFileTo (now);
    return now;
}
} // namespace brand
