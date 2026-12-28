#pragma once
// Guitar and bass tuner: 27.5 Hz to 1.3 kHz, better than half a cent.
//
// The audio thread only copies samples into a ring. The analysis runs on the
// control thread, so its cost never lands inside an audio block.

#include "Engine.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace mr
{
class Tuner
{
public:
    // Off the audio thread, while push() is not running.
    void prepare (double sampleRate);

    // Audio thread. The two channels are summed, so either input jack works.
    void push (const float* left, const float* right, int numSamples) noexcept;

    // Control thread. restart() ignores everything heard so far.
    void restart() noexcept { start_ = written_.load (std::memory_order_acquire); }
    TunerReading analyse (double referenceHz);

    // Audio the analysis looks at, which is also the time to a first reading.
    double windowSeconds() const noexcept { return rate_ > 0.0 ? needed_ / rate_ : 0.0; }

private:
    bool   fetch();                                      // ring -> x_, decimated
    double similarity (double lag) const noexcept;       // 1 at an exact period
    double refine (double lag, double period) const noexcept;   // nearest maximum of similarity()
    double findPeriod (double& clarity);                 // in decimated samples, 0: none

    double rate_ = 0.0, low_ = 0.0;                      // sample rate, and after decimation
    int decimation_ = 1, window_ = 0, maxLag_ = 0, searchLag_ = 0;
    size_t needed_ = 0;

    std::unique_ptr<std::atomic<float>[]> ring_;         // overwritten endlessly
    size_t mask_ = 0;
    std::atomic<uint64_t> written_ { 0 };
    uint64_t start_ = 0;

    std::vector<float>  raw_;
    std::vector<double> filter_, x_, cross_, energy_, n_;
};
} // namespace mr
