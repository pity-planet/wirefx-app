// The computer's keyboard, asked key by key. Apart from the strip because Windows has names of its own for many things.
#include "KeyStrip.h"
#include "../Mac.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <imm.h>
 #if JUCE_MSVC
  #pragma comment (lib, "imm32.lib")
 #endif
#endif

namespace device
{
namespace
{
constexpr char kPrinted[] = "awsedftgyhujkolpzxcv";
#if JUCE_WINDOWS
// Where these keys lie on every keyboard: the numbers that the keyboard itself sends.
constexpr unsigned char kPlaces[] { 0x1e, 0x11, 0x1f, 0x12, 0x20, 0x21, 0x14, 0x22, 0x15, 0x23, 0x16, 0x24, 0x25, 0x18, 0x26, 0x19, 0x2c, 0x2d, 0x2e, 0x2f };
UINT codeOf (int i, bool byPlace)
{
    const auto layout = GetKeyboardLayout (0); if (byPlace) return MapVirtualKeyEx (kPlaces[i], MAPVK_VSC_TO_VK, layout);
    const auto k = VkKeyScanExW ((WCHAR) kPrinted[i], layout); return (k & 0xff) != 0xff ? (UINT) (k & 0xff) : (UINT) (kPrinted[i] - 32);      // a layout without Latin letters keeps their old numbers
}
#elif JUCE_MAC
// The same places as the Mac numbers them: kVK_ANSI_A, W, S, E and so on.
constexpr int kPlaces[] { 0, 13, 1, 14, 2, 3, 17, 5, 16, 4, 32, 38, 40, 31, 37, 35, 6, 7, 8, 9 };
int codeOf (int i, bool byPlace)
{
    if (byPlace || mac::printed (kPlaces[i]) == (juce::juce_wchar) kPrinted[i]) return kPlaces[i];
    for (int k = 0; k < 51; ++k) if (mac::printed (k) == (juce::juce_wchar) kPrinted[i]) return k; return kPlaces[i];
}
#endif
}

// An input method takes a key before it is one: with Korean switched on, the window is told only that something was
// typed. JUCE puts it away when a text field loses the focus, but not in a window that has had no text field yet.
void Letters::plain (juce::Component& c)
{
   #if JUCE_WINDOWS
    if (auto* p = c.getPeer()) ImmAssociateContext ((HWND) p->getNativeHandle(), nullptr);      // the next text field gets it back
   #elif JUCE_MAC
    juce::ignoreUnused (c); mac::latinKeys();
   #else
    juce::ignoreUnused (c);
   #endif
}

bool Letters::pedal()
{
    if (testing) return testing (all); return juce::ModifierKeys::getCurrentModifiersRealtime().isShiftDown();
}
bool Letters::command() { if (testing) return false; const auto m = juce::ModifierKeys::getCurrentModifiersRealtime(); return m.isCtrlDown() || m.isAltDown() || m.isCommandDown(); }

bool Letters::down (int i, bool byPlace)
{
    if (testing) return testing (i);
   #if JUCE_WINDOWS
    const auto k = codeOf (i, byPlace); return k != 0 && (GetAsyncKeyState ((int) k) & 0x8000) != 0;
   #elif JUCE_MAC
    return mac::keyDown (codeOf (i, byPlace));
   #else
    juce::ignoreUnused (byPlace); return juce::KeyPress::isKeyCurrentlyDown (kPrinted[i]);
   #endif
}

juce::String Letters::name (int i, bool byPlace)
{
   #if JUCE_WINDOWS
    if (const auto c = MapVirtualKeyEx (codeOf (i, byPlace), MAPVK_VK_TO_CHAR, GetKeyboardLayout (0)) & 0x7fff; c > 32) return juce::String::charToString ((juce::juce_wchar) c).toUpperCase();
   #elif JUCE_MAC
    if (const auto c = mac::printed (codeOf (i, byPlace)); c > 32) return juce::String::charToString (c).toUpperCase();
   #else
    juce::ignoreUnused (byPlace);
   #endif
    return juce::String::charToString ((juce::juce_wchar) (kPrinted[i] - 32));
}

// The code of a key press is the key without Shift and without an input method; the text it types may be anything.
int Letters::find (const juce::KeyPress& k, bool byPlace)
{
    const auto m = k.getModifiers(); if (m.isCtrlDown() || m.isAltDown() || m.isCommandDown()) return -1; const int code = k.getKeyCode();
    for (int i = 0; i < all; ++i)
    {
       #if JUCE_WINDOWS
        if (! testing) { const int c = (int) (MapVirtualKeyEx (codeOf (i, byPlace), MAPVK_VK_TO_CHAR, GetKeyboardLayout (0)) & 0xffff); if (c != 0 && (int) juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) c) == (int) juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) code)) return i; continue; }
       #elif JUCE_MAC
        if (! testing) { if (const auto c = mac::printed (codeOf (i, byPlace)); c != 0 && c == juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) code)) return i; continue; }
       #endif
        juce::ignoreUnused (byPlace); if ((int) juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) code) == kPrinted[i]) return i;
    }
    return -1;
}
} // namespace device
