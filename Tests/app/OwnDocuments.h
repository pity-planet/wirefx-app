#pragma once
#if defined(_WIN32) && defined(SAYS_WHERE_IT_FELL)     // set in front of the include: windows.h does not go with every test
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #define NOGDI
 #include <windows.h>
 #undef near
 #undef far
 #include <cstdio>
// A test that falls says where: places in the program, for the map that the linker writes with LINK=/MAP in the environment.
namespace whereItFell
{
inline LONG WINAPI say (EXCEPTION_POINTERS* e)
{
    const auto base = (char*) GetModuleHandleW (nullptr); std::printf ("FELL  %08lx at +%llx, thread %lu\n", e->ExceptionRecord->ExceptionCode, (unsigned long long) ((char*) e->ExceptionRecord->ExceptionAddress - base), GetCurrentThreadId());
    CONTEXT c = *e->ContextRecord; for (int i = 0; i < 40 && c.Rip != 0; ++i) { std::printf ("  +%llx\n", (unsigned long long) ((char*) c.Rip - base)); DWORD64 at = 0; if (auto* f = RtlLookupFunctionEntry (c.Rip, &at, nullptr)) { void* h = nullptr; DWORD64 frame = 0; RtlVirtualUnwind (UNW_FLAG_NHANDLER, at, c.Rip, f, &c, &h, &frame, nullptr); } else { c.Rip = *(DWORD64*) c.Rsp; c.Rsp += 8; } }
    std::fflush (stdout); return EXCEPTION_CONTINUE_SEARCH;
}
inline const bool ready = (SetUnhandledExceptionFilter (say), true);
}
#endif
// For every test that opens a window or saves something: a Documents folder of its own, removed at the end, so that
// the presets, recordings and songs of whoever runs it are never read or written. The first line of main().
#include "../../Source/plugin/Brand.h"

struct OwnDocuments
{
    OwnDocuments() : folder (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("wirefx-test-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()))) { folder.createDirectory(); brand::insteadOfDocuments() = folder; }
    ~OwnDocuments() { brand::insteadOfDocuments() = juce::File(); folder.deleteRecursively(); }
    const juce::File folder;
};
