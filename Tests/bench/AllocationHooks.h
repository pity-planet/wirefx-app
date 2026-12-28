#pragma once
// Counts what the audio thread must not do while an effect is processing: take or
// give back memory, and calls that can make it wait. Include this in exactly one
// .cpp of a program.
//
// On Windows the program's own import table is rewritten, so everything the program
// and the statically linked C++ runtime ask of the system is seen: malloc(), aligned
// memory, mutexes, files, sleeping. Elsewhere the global operator new and delete are
// replaced, which sees only those.

#include "Measure.h"

#include <cstdlib>
#include <new>

#if defined (_WIN32)
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #undef near
 #undef far

namespace mr::bench::hooks
{
// The address a name is imported from, or null when the program does not use it.
inline void** import (const char* wanted) noexcept
{
    auto* const base = reinterpret_cast<unsigned char*> (GetModuleHandleW (nullptr));
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*> (base + reinterpret_cast<const IMAGE_DOS_HEADER*> (base)->e_lfanew);
    const auto& table = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (table.Size == 0) return nullptr;
    for (const auto* library = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*> (base + table.VirtualAddress); library->Name != 0; ++library)
    {
        if (library->OriginalFirstThunk == 0) continue;
        const auto* name = reinterpret_cast<const IMAGE_THUNK_DATA*> (base + library->OriginalFirstThunk);
        auto* slot = reinterpret_cast<IMAGE_THUNK_DATA*> (base + library->FirstThunk);
        for (; name->u1.AddressOfData != 0; ++name, ++slot)
            if (! IMAGE_SNAP_BY_ORDINAL (name->u1.Ordinal)
                && std::strcmp (reinterpret_cast<const IMAGE_IMPORT_BY_NAME*> (base + name->u1.AddressOfData)->Name, wanted) == 0)
                return reinterpret_cast<void**> (&slot->u1.Function);
    }
    return nullptr;
}

template <int Id, typename Function> struct Hook;
template <int Id, typename Result, typename... Args>
struct Hook<Id, Result (WINAPI*) (Args...)>
{
    static inline Result (WINAPI* original) (Args...) = nullptr;
    static inline const char* name = "";
    static inline bool memory = false;

    static Result WINAPI call (Args... args)
    {
        if (memory) AllocationWatch::note(); else AllocationWatch::noteWait (name);
        return original (args...);
    }
    static bool install (const char* function, bool isMemory) noexcept
    {
        void** const slot = import (function);
        DWORD before = 0;
        if (slot == nullptr || ! VirtualProtect (slot, sizeof (void*), PAGE_READWRITE, &before)) return false;
        name = function; memory = isMemory;
        original = reinterpret_cast<Result (WINAPI*) (Args...)> (*slot);
        *slot = reinterpret_cast<void*> (&call);
        VirtualProtect (slot, sizeof (void*), before, &before);
        return true;
    }
};

inline int installAll() noexcept
{
    int n = 0;
   #define MR_HOOK(function, memory) n += Hook<__COUNTER__, decltype (&::function)>::install (#function, memory)
    MR_HOOK (HeapAlloc, true); MR_HOOK (HeapReAlloc, true); MR_HOOK (HeapFree, true); MR_HOOK (VirtualAlloc, true); MR_HOOK (VirtualFree, true);
    MR_HOOK (EnterCriticalSection, false); MR_HOOK (AcquireSRWLockExclusive, false); MR_HOOK (AcquireSRWLockShared, false);
    MR_HOOK (WaitForSingleObject, false); MR_HOOK (WaitForSingleObjectEx, false); MR_HOOK (SleepConditionVariableSRW, false); MR_HOOK (SleepConditionVariableCS, false);
    MR_HOOK (Sleep, false); MR_HOOK (SleepEx, false); MR_HOOK (SwitchToThread, false);
    MR_HOOK (CreateFileW, false); MR_HOOK (ReadFile, false); MR_HOOK (WriteFile, false); MR_HOOK (CloseHandle, false);
    MR_HOOK (GetFileAttributesExW, false); MR_HOOK (FindFirstFileExW, false); MR_HOOK (OutputDebugStringW, false);
   #undef MR_HOOK
    return n;
}
inline const int installed = installAll();
} // namespace mr::bench::hooks

#else

void* operator new (std::size_t size)
{
    mr::bench::AllocationWatch::note();
    if (void* p = std::malloc (size > 0 ? size : 1)) return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept              { if (p != nullptr) mr::bench::AllocationWatch::note(); std::free (p); }
void operator delete (void* p, std::size_t) noexcept { if (p != nullptr) mr::bench::AllocationWatch::note(); std::free (p); }
#endif
