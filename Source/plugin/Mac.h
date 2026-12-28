#pragma once
// What only macOS itself can answer. Mac.mm; nothing of it is built elsewhere.
#include <juce_gui_basics/juce_gui_basics.h>

#if JUCE_MAC
namespace mac
{
struct Comfort { bool contrast = false, stillness = false; };
Comfort comfort();                      // Accessibility, Display: Increase contrast, Reduce motion
bool keyDown (int code);                // a place on the keyboard (kVK_...), whatever the input source types
juce::juce_wchar printed (int code);    // the small Latin letter there; 0: none
void latinKeys();                       // with Korean on, short cuts and letters come as Latin ones, except in a text field
}
#endif
