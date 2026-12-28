#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>

#include "Mac.h"

namespace mac
{
Comfort comfort()
{
    auto* w = [NSWorkspace sharedWorkspace]; return { (bool) w.accessibilityDisplayShouldIncreaseContrast, (bool) w.accessibilityDisplayShouldReduceMotion };
}

bool keyDown (int code) { return CGEventSourceKeyState (kCGEventSourceStateCombinedSessionState, (CGKeyCode) code); }

namespace
{
// The Latin layout that belongs to the input source in use.
UniChar latin (int code, bool shift)
{
    UniChar out[4] {}; UniCharCount n = 0; UInt32 dead = 0;
    if (auto source = TISCopyCurrentASCIICapableKeyboardLayoutInputSource())
    {
        if (auto data = (CFDataRef) TISGetInputSourceProperty (source, kTISPropertyUnicodeKeyLayoutData))
            UCKeyTranslate ((const UCKeyboardLayout*) CFDataGetBytePtr (data), (UInt16) code, kUCKeyActionDown, shift ? (UInt32) (shiftKey >> 8) : 0, LMGetKbdType(), kUCKeyTranslateNoDeadKeysMask, &dead, 4, &n, out);
        CFRelease (source);
    }
    return n == 1 ? out[0] : 0;
}

NSEvent* asLatin (NSEvent* e)
{
    auto* plain = e.charactersIgnoringModifiers; if (plain.length == 0) return e;
    const auto c = [plain characterAtIndex: 0]; if (c < 0x1100 || c >= 0xf700) return e;        // Latin already, or one of the keys without a letter
    auto* focus = juce::Component::getCurrentlyFocusedComponent(); auto* peer = focus != nullptr ? focus->getPeer() : nullptr;
    if (peer == nullptr || e.window == nil || ((NSView*) peer->getNativeHandle()).window != e.window) return e;      // a window of the DAW
    const bool command = (e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) != 0;
    if (! command) if (auto* t = dynamic_cast<juce::TextInputTarget*> (focus); t != nullptr && t->isTextInputActive()) return e;
    const auto to = latin (e.keyCode, (e.modifierFlags & NSEventModifierFlagShift) != 0); if (to == 0) return e;
    auto* s = [NSString stringWithCharacters: &to length: 1];
    return [NSEvent keyEventWithType: e.type location: e.locationInWindow modifierFlags: e.modifierFlags timestamp: e.timestamp windowNumber: e.windowNumber context: nil characters: s charactersIgnoringModifiers: s isARepeat: e.isARepeat keyCode: e.keyCode];
}

struct Latin
{
    Latin() { monitor = [NSEvent addLocalMonitorForEventsMatchingMask: NSEventMaskKeyDown | NSEventMaskKeyUp handler: ^NSEvent* (NSEvent* e) { return asLatin (e); }]; }
    ~Latin() { if (monitor != nil) [NSEvent removeMonitor: monitor]; }     // a plug-in may be unloaded
    id monitor = nil;
};
}

juce::juce_wchar printed (int code) { return (juce::juce_wchar) latin (code, false); }
void latinKeys() { static Latin once; }
} // namespace mac
