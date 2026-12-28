#pragma once
// What the two file blocks have in common.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#if defined (__SSE2__) || defined (_M_X64)
 #include <xmmintrin.h>
#endif

namespace mr::file
{
// While it lives, results too small for a normal number become zero. Computing with
// them takes a hundred times as long, and every decaying filter ends up there.
class FlushTiny
{
public:
   #if defined (__SSE2__) || defined (_M_X64)
    FlushTiny() noexcept : before_ (_mm_getcsr()) { _mm_setcsr (before_ | 0x8040u); }
    ~FlushTiny() { _mm_setcsr (before_); }
private:
    unsigned int before_;
   #elif defined (__aarch64__)
    FlushTiny() noexcept { asm volatile ("mrs %0, fpcr" : "=r" (before_)); set (before_ | (uint64_t (1) << 24)); }
    ~FlushTiny() { set (before_); }
private:
    static void set (uint64_t v) noexcept { asm volatile ("msr fpcr, %0" : : "r" (v)); }
    uint64_t before_ = 0;
   #else
    FlushTiny() noexcept {} // slower at worst, not wrong
   #endif
public:
    FlushTiny (const FlushTiny&) = delete;
    FlushTiny& operator= (const FlushTiny&) = delete;
};

// Hands objects from the control thread to the audio thread and back, without locks.
// One control thread, one audio thread.
template <typename T>
class Swap
{
public:
    Swap() = default;
    Swap (const Swap&) = delete;
    Swap& operator= (const Swap&) = delete;
    ~Swap() { clear(); }

    // --- control thread ---
    // An object that was published but never picked up is freed here.
    void publish (std::unique_ptr<T> next) { delete incoming_.exchange (next.release(), std::memory_order_acq_rel); }
    void reclaim()                         { for (auto& r : retired_) delete r.exchange (nullptr, std::memory_order_acq_rel); }
    void clear()                           { publish (nullptr); reclaim(); }

    // --- audio thread ---
    // There are a few places for used objects. Check canRetire() before take(): only
    // the caller fills them, so the free one it has seen stays free.
    bool canRetire() const noexcept { for (const auto& r : retired_) if (r.load (std::memory_order_acquire) == nullptr) return true; return false; }
    bool waiting() const noexcept   { return incoming_.load (std::memory_order_acquire) != nullptr; }
    T* take() noexcept              { return incoming_.exchange (nullptr, std::memory_order_acq_rel); }
    void retire (T* used) noexcept
    {
        for (auto& r : retired_)
            if (r.load (std::memory_order_acquire) == nullptr) { r.store (used, std::memory_order_release); return; }
    }

private:
    static_assert (std::atomic<T*>::is_always_lock_free);
    std::atomic<T*> incoming_ { nullptr };
    std::array<std::atomic<T*>, 4> retired_ {};
};

// Straight line between 0 and 1 that really arrives, so that what it fades out can be skipped.
class Ramp
{
public:
    void prepare (double sampleRate, double ms) noexcept { step_ = 1000.0 / (ms * sampleRate); }
    void snap (bool up) noexcept       { up_ = up; at_ = up ? 1.0 : 0.0; }
    void set (bool up) noexcept        { up_ = up; }
    double next() noexcept             { at_ = up_ ? std::min (1.0, at_ + step_) : std::max (0.0, at_ - step_); return at_; }
    double value() const noexcept      { return at_; }
    bool rising() const noexcept       { return up_; }
    bool done() const noexcept         { return at_ == (up_ ? 1.0 : 0.0); }
    int samplesLeft() const noexcept   { return (int) std::ceil ((up_ ? 1.0 - at_ : at_) / step_ - 1.0e-9); }
    // The same line with rounded corners.
    static double smooth (double x) noexcept { return x * x * (3.0 - 2.0 * x); }

private:
    double step_ = 1.0, at_ = 0.0;
    bool up_ = false;
};

// Invalid numbers would stay in a recursive model or a long response for good, and
// the smallest ones make the processor crawl.
inline float clean (float x) noexcept
{
    const float a = std::abs (x);
    return a > 1.0e-20f && a < 1.0e6f ? x : 0.0f; // false for NaN as well
}

// Paths travel as UTF-8. A string that is not valid UTF-8 is taken as it is.
inline std::filesystem::path toPath (const std::string& text)
{
    try { return std::filesystem::path (std::u8string (text.begin(), text.end())); }
    catch (const std::exception&) { return std::filesystem::path (text); }
}

inline std::string toText (const std::filesystem::path& path) { const auto u = path.u8string(); return { u.begin(), u.end() }; }

// Where a file is that is no longer in its place: set once by the app, asked on the control thread. Gets the path as it was
// saved and gives the one where the file is now, or an empty text.
inline std::function<std::string (const std::string& missing)>& finder() { static std::function<std::string (const std::string&)> f; return f; }

inline bool isThere (const std::string& path)
{
    std::error_code failed;
    try { return ! path.empty() && std::filesystem::is_regular_file (toPath (path), failed); } catch (const std::exception&) { return false; }
}

// The path itself while the file is there, otherwise what the finder says; empty when nobody knows.
inline std::string find (const std::string& path)
{
    if (isThere (path)) return path;
    if (! finder()) return {};
    try { const std::string other = finder() (path); return isThere (other) ? other : std::string(); } catch (const std::exception&) { return {}; }
}

inline std::string fileName (const std::string& path)
{
    const auto at = path.find_last_of ("/\\");
    return at == std::string::npos ? path : path.substr (at + 1);
}
} // namespace mr::file
