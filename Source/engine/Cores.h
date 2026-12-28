#pragma once
// Helpers for the audio thread: a few threads of the highest priority that take over rows of the rig which do not depend on each other. Nothing is
// ever waited for that has not been begun: the audio thread takes part in the work, and what no helper has taken yet it does itself. So a helper
// that wakes late costs nothing, and without helpers everything runs as on one core. No locks and no allocation after the constructor.
#include <atomic>
#include <array>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

namespace mr::engine
{
class Cores
{
public:
    using Work = void (*) (void* what, int index) noexcept;
    struct Group { std::atomic<int> left { 0 }; };           // work that is waited for together

    explicit Cores (int helpers);
    ~Cores();
    int helpers() const noexcept                             { return (int) threads_.size(); }
    static int suggested() noexcept;                         // how many this computer has to spare; 0: none

    // --- the audio thread only ---
    void begin() noexcept;                                   // a block begins in which there will be work: helpers get up and stay awake
    void end() noexcept;                                     // it is over: they sleep
    void post (Group&, Work, void* what, int index) noexcept;
    void finish (Group&) noexcept;                           // works along until all of the group is done
    static void wait (int& turns) noexcept;                  // any thread: a moment, for a turn of a loop that waits for something already under way

private:
    static constexpr uint32_t kRing = 64;                    // far more than rows and rigs at one time
    struct Job { std::atomic<Work> work { nullptr }; std::atomic<void*> what { nullptr }; std::atomic<int> index { 0 }; std::atomic<Group*> group { nullptr }; };
    bool one() noexcept;                                     // does the next piece of work, if there is any
    void help() noexcept;

    std::array<Job, kRing> ring_;
    alignas (64) std::atomic<uint32_t> posted_ { 0 };
    alignas (64) std::atomic<uint32_t> taken_ { 0 };
    alignas (64) std::atomic<uint32_t> signal_ { 0 };
    std::atomic<int> asleep_ { 0 }; std::atomic<bool> awake_ { false }, quit_ { false };
    std::vector<std::thread> threads_;
};
} // namespace mr::engine
