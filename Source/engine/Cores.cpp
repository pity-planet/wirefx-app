#include "Cores.h"
#include "EngineDsp.h"

#include <algorithm>
#include <chrono>

#if defined(_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#elif defined(__APPLE__)
 #include <pthread.h>
 #include <sys/qos.h>
#elif defined(__linux__)
 #include <pthread.h>
 #include <sched.h>
#endif
#if defined(_M_X64) || defined(__x86_64__)
 #include <immintrin.h>
#endif

namespace mr::engine
{
namespace
{
inline void breathe() noexcept
{
   #if defined(_M_X64) || defined(__x86_64__)
    _mm_pause();
   #elif defined(__aarch64__) && ! defined(_MSC_VER)
    __asm__ volatile ("yield");
   #endif
}

// As urgent as the audio thread itself: Windows has a class of its own for such threads, which keeps the rest of the computer from getting in between.
struct Urgent
{
   #if defined(_WIN32)
    HMODULE lib = nullptr; HANDLE task = nullptr;
    Urgent() noexcept
    {
        lib = LoadLibraryW (L"avrt.dll"); DWORD index = 0; using Set = HANDLE (WINAPI*) (LPCWSTR, LPDWORD); using Rank = BOOL (WINAPI*) (HANDLE, int);
        if (lib != nullptr) if (const auto set = reinterpret_cast<Set> (reinterpret_cast<void*> (GetProcAddress (lib, "AvSetMmThreadCharacteristicsW")))) { task = set (L"Pro Audio", &index); if (task != nullptr) if (const auto rank = reinterpret_cast<Rank> (reinterpret_cast<void*> (GetProcAddress (lib, "AvSetMmThreadPriority")))) rank (task, 1); }
        if (task == nullptr) SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    }
    ~Urgent()
    {
        using Leave = BOOL (WINAPI*) (HANDLE); if (task != nullptr) if (const auto leave = reinterpret_cast<Leave> (reinterpret_cast<void*> (GetProcAddress (lib, "AvRevertMmThreadCharacteristics")))) leave (task); if (lib != nullptr) FreeLibrary (lib);
    }
   #elif defined(__APPLE__)
    Urgent() noexcept { pthread_set_qos_class_self_np (QOS_CLASS_USER_INTERACTIVE, 0); }
   #elif defined(__linux__)
    Urgent() noexcept { sched_param p {}; p.sched_priority = 60; pthread_setschedparam (pthread_self(), SCHED_FIFO, &p); }
   #endif
};
} // namespace

int Cores::suggested() noexcept
{
    // Half of what the system counts are real cores as a rule; one stays with the audio thread and one with everything else.
    const int all = (int) std::thread::hardware_concurrency(); return std::clamp (all / 2 - 1, 0, 3);
}

Cores::Cores (int helpers) { threads_.reserve ((size_t) std::max (0, helpers)); for (int i = 0; i < helpers; ++i) threads_.emplace_back ([this] { help(); }); }
Cores::~Cores()
{
    quit_.store (true); awake_.store (false); signal_.fetch_add (1); signal_.notify_all(); for (auto& t : threads_) t.join();
}

void Cores::begin() noexcept { awake_.store (true); signal_.fetch_add (1); if (asleep_.load() > 0) signal_.notify_all(); }
void Cores::end() noexcept   { awake_.store (false); }

void Cores::post (Group& g, Work work, void* what, int index) noexcept
{
    const uint32_t at = posted_.load (std::memory_order_relaxed); g.left.fetch_add (1, std::memory_order_relaxed);
    // Never more than the ring holds: what is too much is done at once.
    if (at - taken_.load (std::memory_order_acquire) >= kRing - 1) { work (what, index); g.left.fetch_sub (1, std::memory_order_release); return; }
    auto& j = ring_[at % kRing]; j.work.store (work, std::memory_order_relaxed); j.what.store (what, std::memory_order_relaxed); j.index.store (index, std::memory_order_relaxed); j.group.store (&g, std::memory_order_relaxed);
    posted_.store (at + 1); signal_.fetch_add (1); if (asleep_.load() > 0) signal_.notify_one();
}

bool Cores::one() noexcept
{
    uint32_t at = taken_.load (std::memory_order_acquire);
    for (;;)
    {
        if (at == posted_.load (std::memory_order_acquire)) return false;
        const auto& j = ring_[at % kRing]; const auto work = j.work.load (std::memory_order_relaxed); auto* const what = j.what.load (std::memory_order_relaxed); const int index = j.index.load (std::memory_order_relaxed); auto* const group = j.group.load (std::memory_order_relaxed);
        if (! taken_.compare_exchange_weak (at, at + 1, std::memory_order_acq_rel, std::memory_order_acquire)) continue;      // somebody else has it: what was read does not count
        work (what, index); group->left.fetch_sub (1, std::memory_order_release); return true;
    }
}

void Cores::wait (int& turns) noexcept { breathe(); if (++turns > 20000) { turns = 0; std::this_thread::yield(); } }
void Cores::finish (Group& g) noexcept { for (int turns = 0; g.left.load (std::memory_order_acquire) > 0;) if (one()) turns = 0; else wait (turns); }

void Cores::help() noexcept
{
    const Urgent urgent; const FlushDenormals same;       // the same arithmetic as on the audio thread, to the last bit
    while (! quit_.load (std::memory_order_relaxed))
    {
        const auto seen = signal_.load(); if (one()) continue;
        // Within a block the next piece comes soon: getting up again would take longer than waiting for it.
        if (awake_.load (std::memory_order_relaxed))
        {
            const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds (600); bool more = false;
            while (awake_.load (std::memory_order_relaxed) && ! more) { for (int i = 0; i < 32; ++i) breathe(); more = taken_.load (std::memory_order_relaxed) != posted_.load (std::memory_order_relaxed); if (std::chrono::steady_clock::now() > until) break; }
            if (more) continue;
        }
        asleep_.fetch_add (1); if (! quit_.load()) signal_.wait (seen); asleep_.fetch_sub (1);
    }
}
} // namespace mr::engine
