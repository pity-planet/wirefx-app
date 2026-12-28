#include "Looper.h"

#include "../dsp/core/Dsp.h"
#include "../dsp/effects/delay/Backward.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <new>
#include <thread>
#include <utility>
#include <vector>

namespace mr
{
namespace
{
// Pages are 85 ms at 48 kHz: small enough that copying one for an overdub (32 KB)
// takes a few microseconds, large enough to keep the tables short.
constexpr int kPageBits = 12, kPageFrames = 1 << kPageBits, kPageMask = kPageFrames - 1;
constexpr size_t kPageFloats = (size_t) kPageFrames * 2;
constexpr uint32_t kNoPage = 0xFFFFFFFFu;
constexpr uint32_t kSilentPage = 0;       // always zero, shared by every silent stretch
constexpr double kReadySeconds = 60.0;    // pages the operating system has already backed

constexpr int kUnits = 4;                 // positions count quarter frames, so that every
                                          // speed from 1/4 to 4 is a whole step
constexpr int kNumHeads = 4, kNumWriters = 3;
constexpr int kChunk = 256;
constexpr int kBins = 1024;
constexpr int kFirstBinFrames = 64;
constexpr int kMaxSlices = 64;
constexpr int64_t kNever = INT64_MAX;

constexpr float kSilentDb = -60.0f;

inline float gainFromDb (float db) noexcept { return db <= kSilentDb ? 0.0f : (float) dsp::dbToGain (db); }
inline double wrapped (double x, double length) noexcept { const double y = x - std::floor (x / length) * length; return y < length ? y : 0.0; }
inline int64_t wrapped (int64_t x, int64_t length) noexcept { const int64_t y = x % length; return y < 0 ? y + length : y; }

// --- memory ------------------------------------------------------------------
// Free pages sit in two lock-free stacks. "Fresh" pages come from calloc and have no
// physical memory behind them yet; the control thread backs some of them ahead of time.
// Any thread may take and return pages. The tag keeps a stack safe from a page that
// was taken and returned while another thread was looking at it.
class PagePool
{
public:
    // Halves the request until it fits; returns the number of pages.
    size_t allocate (size_t pages)
    {
        // If this fails, nothing may be left that speaks of the old memory.
        size_ = 0;
        ready_.clear();
        fresh_.clear();
        memory_.reset();
        for (; pages >= 64; pages /= 2)
        {
            memory_.reset (static_cast<float*> (std::calloc (pages, kPageFloats * sizeof (float))));
            if (memory_ != nullptr) break;
        }
        if (memory_ == nullptr) throw std::bad_alloc();

        next_ = std::make_unique<std::atomic<uint32_t>[]> (pages);
        for (size_t i = pages; i-- > 1;) push (fresh_, (uint32_t) i); // page 0 stays silent
        size_ = pages;
        return pages;
    }

    float* data (uint32_t page) const noexcept { return memory_.get() + (size_t) page * kPageFloats; }
    size_t size() const noexcept               { return size_; }
    int available() const noexcept             { return ready_.count.load (std::memory_order_relaxed) + fresh_.count.load (std::memory_order_relaxed); }

    uint32_t acquire() noexcept
    {
        const uint32_t page = pop (ready_);
        return page != kNoPage ? page : pop (fresh_);
    }
    void release (uint32_t page) noexcept { push (ready_, page); }

    // Touches fresh pages until `target` are ready. Not for the audio thread.
    void makeReady (int target) noexcept
    {
        while (ready_.count.load (std::memory_order_relaxed) < target)
        {
            const uint32_t page = pop (fresh_);
            if (page == kNoPage) return;
            volatile float* p = data (page);
            for (size_t i = 0; i < kPageFloats; i += 1024) p[i] = 0.0f;
            push (ready_, page);
        }
    }

private:
    struct Stack
    {
        std::atomic<uint64_t> head { kNoPage };   // tag in the upper half
        std::atomic<int> count { 0 };
        void clear() noexcept { head.store (kNoPage); count.store (0); }
    };
    struct Free { void operator() (float* p) const noexcept { std::free (p); } };

    void push (Stack& s, uint32_t page) noexcept
    {
        uint64_t head = s.head.load (std::memory_order_relaxed);
        do next_[page].store ((uint32_t) head, std::memory_order_relaxed);
        while (! s.head.compare_exchange_weak (head, (((head >> 32) + 1) << 32) | page, std::memory_order_acq_rel, std::memory_order_relaxed));
        s.count.fetch_add (1, std::memory_order_relaxed);
    }

    uint32_t pop (Stack& s) noexcept
    {
        uint64_t head = s.head.load (std::memory_order_acquire);
        for (;;)
        {
            const uint32_t page = (uint32_t) head;
            if (page == kNoPage) return kNoPage;
            const uint32_t next = next_[page].load (std::memory_order_relaxed);
            if (s.head.compare_exchange_weak (head, (((head >> 32) + 1) << 32) | next, std::memory_order_acq_rel, std::memory_order_acquire))
            {
                s.count.fetch_sub (1, std::memory_order_relaxed);
                return page;
            }
        }
    }

    std::unique_ptr<float[], Free> memory_;
    std::unique_ptr<std::atomic<uint32_t>[]> next_;
    Stack ready_, fresh_;
    size_t size_ = 0;
};

// --- interpolation -------------------------------------------------------------
// Windowed-sinc kernels that read between frames and band-limit in one go. They look
// at the loop itself and keep no state, so a head can jump, turn or change its speed
// at any sample, and nothing is shifted in time.
struct Kernels
{
    static constexpr int kMaxTaps = 128;
    // 0: up to normal speed, 1: twice, 2: four times (cut-off at 1, 1/2, 1/4 of Nyquist)
    static constexpr int kTaps[3] { 32, 64, 128 };
    float k[3][kUnits][kMaxTaps] {};

    static const Kernels& get() { static const Kernels kernels; return kernels; }
    static int indexFor (int step) noexcept { const int a = std::abs (step); return a <= 4 ? 0 : (a <= 8 ? 1 : 2); }

    Kernels()
    {
        for (int set = 0; set < 3; ++set)
            for (int phase = 0; phase < kUnits; ++phase)
            {
                const int taps = kTaps[set], half = taps / 2;
                const double cutoff = 1.0 / (1 << set);
                double sum = 0.0, h[kMaxTaps] {};
                for (int i = 0; i < taps; ++i)
                {
                    const double d = i - (half - 1) - phase / (double) kUnits, x = dsp::kPi * cutoff * d, w = d / half;
                    h[i] = std::abs (w) >= 1.0 ? 0.0 : (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (x) / x) * bessel (8.0 * std::sqrt (1.0 - w * w));
                    sum += h[i];
                }
                for (int i = 0; i < taps; ++i) k[set][phase][i] = (float) (h[i] / sum);
            }
    }

    static double bessel (double x) noexcept   // I0, for the Kaiser window
    {
        double sum = 1.0, term = 1.0;
        for (int i = 1; i < 40; ++i) { term *= (x / (2.0 * i)) * (x / (2.0 * i)); sum += term; }
        return sum;
    }

    // `frames` holds interleaved stereo. Four lanes, so that compilers can vectorise it.
    static void apply (const float* kernel, int taps, const float* frames, float& left, float& right) noexcept
    {
        float l[4] {}, r[4] {};
        for (int i = 0; i < taps; i += 4)
            for (int j = 0; j < 4; ++j)
            {
                l[j] += kernel[i + j] * frames[2 * (i + j)];
                r[j] += kernel[i + j] * frames[2 * (i + j) + 1];
            }
        left = (l[0] + l[1]) + (l[2] + l[3]);
        right = (r[0] + r[1]) + (r[2] + r[3]);
    }
};

// Changes the number of frames of a loop. The loop is treated as endless, so its seam
// stays as smooth as it was.
std::vector<float> resampleLoop (const std::vector<float>& in, int64_t inFrames, int64_t outFrames)
{
    constexpr int kSteps = 512;
    const double ratio = (double) inFrames / (double) outFrames, cutoff = std::min (1.0, 1.0 / ratio) * 0.96;
    const int half = (int) std::ceil (32.0 / cutoff);
    std::vector<float> table ((size_t) (half * kSteps + 2), 0.0f);
    for (int i = 0; i < half * kSteps; ++i)
    {
        const double d = i / (double) kSteps, x = dsp::kPi * cutoff * d, w = d / half;
        table[(size_t) i] = (float) ((i == 0 ? 1.0 : std::sin (x) / x) * Kernels::bessel (9.0 * std::sqrt (1.0 - w * w)));
    }

    std::vector<float> out ((size_t) outFrames * 2);
    for (int64_t n = 0; n < outFrames; ++n)
    {
        const double at = (double) n * ratio;
        const int64_t base = (int64_t) std::floor (at);
        const double fraction = at - (double) base;
        double left = 0.0, right = 0.0, sum = 0.0;
        int64_t frame = wrapped (base - half + 1, inFrames);
        for (int k = -half + 1; k <= half; ++k)
        {
            const double place = std::abs (k - fraction) * kSteps;
            const size_t cell = std::min ((size_t) place, table.size() - 2);
            const double h = dsp::lerp (table[cell], table[cell + 1], std::min (place - (double) cell, 1.0));
            left += h * in[(size_t) frame * 2];
            right += h * in[(size_t) frame * 2 + 1];
            sum += h;
            if (++frame == inFrames) frame = 0;
        }
        out[(size_t) n * 2] = (float) (left / sum);
        out[(size_t) n * 2 + 1] = (float) (right / sum);
    }
    return out;
}

// --- WAV -----------------------------------------------------------------------
static_assert (std::endian::native == std::endian::little, "WAV data is written as it lies in memory");

struct LoopFile
{
    std::vector<float> audio;    // interleaved stereo
    int64_t frames = 0;
    double sampleRate = 0.0;
    bool ours = false;           // has our chunk: the seam is known to be good
    double exact = 0.0;          // length before rounding to whole frames
    double quarters = 0.0, phase = 0.0;
};

std::filesystem::path pathFrom (const std::string& utf8) { return std::filesystem::path (std::u8string (utf8.begin(), utf8.end())); }

template <typename T> void put (std::string& out, T value) { char b[sizeof (T)]; std::memcpy (b, &value, sizeof (T)); out.append (b, sizeof (T)); }
template <typename T> T take (const char* in) noexcept { T value; std::memcpy (&value, in, sizeof (T)); return value; }

// Everything in front of the samples: format, loop points that samplers understand,
// and our own chunk with the place in the grid.
std::string wavHeader (int frames, double sampleRate, double exact, double quarters, double phase)
{
    const uint32_t rate = (uint32_t) std::lround (sampleRate), dataBytes = (uint32_t) frames * 8u;
    std::string body = "WAVE";
    body += "fmt "; put<uint32_t> (body, 18); put<uint16_t> (body, 3); put<uint16_t> (body, 2);
    put<uint32_t> (body, rate); put<uint32_t> (body, rate * 8u); put<uint16_t> (body, 8); put<uint16_t> (body, 32); put<uint16_t> (body, 0);
    body += "fact"; put<uint32_t> (body, 4); put<uint32_t> (body, (uint32_t) frames);
    body += "smpl"; put<uint32_t> (body, 60);
    for (uint32_t v : { 0u, 0u, (uint32_t) std::lround (1.0e9 / sampleRate), 60u, 0u, 0u, 0u, 1u, 0u }) put (body, v);
    for (uint32_t v : { 0u, 0u, 0u, (uint32_t) frames - 1u, 0u, 0u }) put (body, v);
    body += "mrlp"; put<uint32_t> (body, 32); put<uint32_t> (body, 1); put<uint32_t> (body, 0); put (body, exact); put (body, quarters); put (body, phase);
    body += "data"; put<uint32_t> (body, dataBytes);
    std::string out = "RIFF";
    put<uint32_t> (out, (uint32_t) body.size() + dataBytes);
    return out + body;
}

bool readWav (const std::string& path, double targetRate, double maxSeconds, LoopFile& file, std::string& error)
{
    std::error_code code;
    const auto where = pathFrom (path);
    const auto size = std::filesystem::file_size (where, code);
    std::ifstream in (where, std::ios::binary);
    if (code || ! in) { error = "The file cannot be opened."; return false; }

    char riff[12];
    if (! in.read (riff, 12) || std::memcmp (riff, "RIFF", 4) != 0 || std::memcmp (riff + 8, "WAVE", 4) != 0) { error = "This is not a WAV file."; return false; }

    int format = 0, channels = 0, bits = 0, align = 0;
    uint64_t dataAt = 0, dataBytes = 0, at = 12;
    while (at + 8 <= size)
    {
        char head[8];
        in.clear();
        in.seekg ((std::streamoff) at);
        if (! in.read (head, 8)) break;
        const uint32_t bytes = take<uint32_t> (head + 4);
        const uint64_t left = size - at - 8;
        if (std::memcmp (head, "fmt ", 4) == 0)
        {
            char f[40] {};
            if (bytes < 16 || ! in.read (f, (std::streamsize) std::min<uint32_t> (bytes, 40))) break;
            format = take<uint16_t> (f); channels = take<uint16_t> (f + 2); align = take<uint16_t> (f + 12); bits = take<uint16_t> (f + 14);
            file.sampleRate = take<uint32_t> (f + 4);
            if (format == 0xFFFE && bytes >= 26) format = take<uint16_t> (f + 24);
        }
        else if (std::memcmp (head, "mrlp", 4) == 0 && bytes >= 32)
        {
            char f[32];
            if (in.read (f, 32) && take<uint32_t> (f) == 1)
            {
                file.exact = take<double> (f + 8);
                file.quarters = take<double> (f + 16);
                file.phase = take<double> (f + 24);
                file.ours = std::isfinite (file.exact) && std::isfinite (file.quarters) && file.quarters >= 0.0 && file.quarters < 1.0e5 && std::isfinite (file.phase) && std::abs (file.phase) < 1.0e10;
            }
        }
        else if (std::memcmp (head, "data", 4) == 0)
        {
            // A program that crashed while writing leaves a wrong size: use what is there.
            dataAt = at + 8;
            dataBytes = std::min<uint64_t> (bytes, left);
        }
        at += 8 + (uint64_t) bytes + (bytes & 1u);
    }

    const bool pcm = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32), real = format == 3 && (bits == 32 || bits == 64);
    if (! (pcm || real) || channels < 1 || align != channels * bits / 8) { error = "This kind of WAV file is not supported. Save it as 16, 24 or 32 bit WAV."; return false; }
    if (! (file.sampleRate >= 8000.0 && file.sampleRate <= 768000.0)) { error = "The sample rate of the file makes no sense."; return false; }
    file.frames = (int64_t) (dataBytes / (uint64_t) align);
    if (file.frames < 1) { error = "The file has no audio in it."; return false; }
    if ((double) file.frames > maxSeconds * file.sampleRate + 0.5) { error = "The file is longer than a track can hold (six minutes)."; return false; }
    if ((double) file.frames / file.sampleRate < Looper::kMinLoopSeconds) { error = "The file is too short for a loop."; return false; }

    file.audio.resize ((size_t) file.frames * 2);
    std::vector<char> raw ((size_t) align * 65536);
    in.clear();
    in.seekg ((std::streamoff) dataAt);
    const int width = bits / 8;
    for (int64_t done = 0; done < file.frames;)
    {
        const int64_t count = std::min<int64_t> (65536, file.frames - done);
        if (! in.read (raw.data(), (std::streamsize) (count * align))) { error = "The file could not be read to its end."; return false; }
        for (int64_t i = 0; i < count; ++i)
            for (int ch = 0; ch < 2; ++ch)
            {
                const char* p = raw.data() + i * align + std::min (ch, channels - 1) * width;
                double v = 0.0;
                if (real)            v = width == 4 ? (double) take<float> (p) : take<double> (p);
                else if (width == 1) v = ((int) (unsigned char) *p - 128) / 128.0;
                else if (width == 2) v = take<int16_t> (p) / 32768.0;
                else if (width == 4) v = take<int32_t> (p) / 2147483648.0;
                else                 v = (int32_t) (((uint32_t) (unsigned char) p[0] << 8) | ((uint32_t) (unsigned char) p[1] << 16) | ((uint32_t) (unsigned char) p[2] << 24)) / 2147483648.0;
                file.audio[(size_t) (done + i) * 2 + (size_t) ch] = std::isfinite (v) ? (float) std::clamp (v, -64.0, 64.0) : 0.0f;
            }
        done += count;
    }

    // Edited in another program since? Then only the length it has now counts.
    if (! file.ours || std::abs (file.exact - (double) file.frames) > 1.0) { file.exact = (double) file.frames; file.quarters = 0.0; }

    // A file that was not cut as a loop would click at every pass. It shows as a jump from
    // the last to the first frame far larger than any step of the signal around it.
    if (! file.ours)
    {
        const int64_t look = std::min<int64_t> (256, file.frames / 2 - 1), soft = std::min<int64_t> ((int64_t) (0.003 * file.sampleRate), file.frames / 4);
        bool jump = false;
        for (size_t ch = 0; ch < 2; ++ch)
        {
            const auto x = [&] (int64_t i) { return file.audio[(size_t) i * 2 + ch]; };
            float usual = 0.0f;
            for (int64_t i = 0; i < look; ++i) usual = std::max ({ usual, std::abs (x (i + 1) - x (i)), std::abs (x (file.frames - 1 - i) - x (file.frames - 2 - i)) });
            jump = jump || std::abs (x (0) - x (file.frames - 1)) > 3.0f * usual + 1.0e-3f;
        }
        for (int64_t i = 0; jump && i < soft; ++i)
        {
            const float g = (float) (0.5 - 0.5 * std::cos (dsp::kPi * (double) i / (double) soft));
            for (size_t ch = 0; ch < 2; ++ch) { file.audio[(size_t) i * 2 + ch] *= g; file.audio[(size_t) (file.frames - 1 - i) * 2 + ch] *= g; }
        }
    }

    if (std::abs (file.sampleRate - targetRate) > 0.5)
    {
        const int64_t frames = std::max<int64_t> (1, std::llround ((double) file.frames * targetRate / file.sampleRate));
        file.audio = resampleLoop (file.audio, file.frames, frames);
        file.phase *= targetRate / file.sampleRate;
        file.exact *= targetRate / file.sampleRate;
        file.frames = frames;
    }
    return true;
}

// --- waveform --------------------------------------------------------------------
// Peaks for the display. A bin covers more frames as the recording grows. Written by
// the audio thread, read by the display.
class Peaks
{
public:
    void clear() noexcept
    {
        for (auto& b : bins_) b.store (0.0f, std::memory_order_relaxed);
        binFrames_.store (kFirstBinFrames, std::memory_order_relaxed);
    }
    void copyFrom (const Peaks& other) noexcept
    {
        for (size_t i = 0; i < kBins; ++i) bins_[i].store (other.bins_[i].load (std::memory_order_relaxed), std::memory_order_relaxed);
        binFrames_.store (other.binFrames(), std::memory_order_relaxed);
    }
    int  binFrames() const noexcept               { return binFrames_.load (std::memory_order_relaxed); }
    float bin (int i) const noexcept              { return bins_[(size_t) i].load (std::memory_order_relaxed); }
    void setBin (int i, float v) noexcept         { bins_[(size_t) i].store (v, std::memory_order_relaxed); }
    void setBinFrames (int frames) noexcept       { binFrames_.store (frames, std::memory_order_relaxed); }

    // For consecutive frames of a recording.
    void append (int frame, float level) noexcept
    {
        int size = binFrames();
        while (frame / size >= kBins)
        {
            for (int i = 0; i < kBins; ++i) setBin (i, i < kBins / 2 ? std::max (bin (2 * i), bin (2 * i + 1)) : 0.0f);
            setBinFrames (size *= 2);
        }
        const int i = frame / size;
        if (level > bin (i)) setBin (i, level);
    }

private:
    std::array<std::atomic<float>, kBins> bins_ {};
    std::atomic<int> binFrames_ { kFirstBinFrames };
};

const char* const kActionNames[] = { "Main switch", "Record", "Record / overdub", "Play", "Stop", "Clear", "Undo", "Redo", "Undo / redo",
                                     "Mute", "Reverse", "Half speed", "Double speed", "One-shot", "Shuffle", "Play all", "Stop all", "Clear all", "Next track", "Start over", "Next part", "Reverse solo" };
static_assert (std::size (kActionNames) == (size_t) Looper::Action::count);
} // namespace

struct Looper::Impl
{
    // What the second table of a track holds: the one that `cur` does not point to.
    enum class Spare { none, undo, redo, dying };
    enum class After { play, overdub, stop };
    enum class Pending { none, play, playAll, overdub, stop };

    struct Table
    {
        std::vector<uint32_t> pages;     // sized once in prepare()
        int count = 0;                   // of pages in use
        Peaks peaks;
    };

    // Plays from a table. A jump starts a new head and lets the old one fade out.
    struct Head
    {
        bool on = false;
        int table = 0, step = kUnits, phase = 0, direction = 1;  // phase: place in the fade
        int64_t pos = 0, end = 1;                                // quarter frames
    };

    // Lays input into a table along its own path. It runs a few samples late where the
    // input has to be resampled, but every frame gets the input of its own moment.
    struct Writer
    {
        bool on = false;
        int table = 0, step = kUnits, phase = 0, lag = 0;
        int64_t pos = 0, end = 1;
        int64_t centre = 0, releaseAt = kNever;                  // on the sample clock
        int bin = -1;                                            // waveform bin being rewritten
        bool wholeBin = false;
        float binPeak = 0.0f;
    };

    struct Slice { int source = 0, parts = 1, direction = 1, octave = 0; };
    struct Goal  { int frames = 0; double exact = 0.0, quarters = 0.0; bool inStep = false; };

    struct Track
    {
        State state = State::empty;
        Waiting waiting = Waiting::nothing;
        Pending pending = Pending::none;
        Pending turn = Pending::none;    // waits for the part that plays to end
        bool ended = false;              // came to its end since somebody began to wait for it
        int passes = 0;                  // since it was started
        TrackSettings want;              // as set by the control thread
        float wantLeft = 1.0f, wantRight = 1.0f;

        std::array<Table, 2> tables;
        int cur = 0;
        Spare spare = Spare::none;
        int length = 0;                  // frames, 0 until a recording is closed

        // The straight position. In step: frame refPos plays at master time refMaster.
        int64_t pos = 0;
        int step = kUnits;               // quarter frames per sample, negative in reverse
        bool oneShot = false, shuffling = false;
        bool inStep = false;
        double exact = 0.0;              // length before rounding to whole frames
        double offset = 0.0;             // master time of frame 0
        double refMaster = 0.0, refPos = 0.0;

        std::array<Head, kNumHeads> heads;
        std::array<Writer, kNumWriters> writers;

        // Recording
        int recorded = 0, target = 0, bake = 0;  // bake: next frame of the loop point's crossfade
        Goal goal;
        After after = After::play;
        int64_t startAt = -1;            // sample clock, -1: not known yet
        bool aligned = false, onGrid = false, hasPpq = false, padded = false;
        double samplesPerBeat = 0.0, beatQuarters = 1.0, ppq = 0.0;
        int unitBeats = 1;
        int latency = 0;                 // set_.latency if there was something to play along with
        bool memoryFull = false;

        // Playing
        double fade = 1.0, fadeStep = 0.0;
        bool fading = false, userStopped = false;
        dsp::Smoother left, right;
        float peak = 0.0f;

        // Shuffling
        Shuffle drawn;
        std::array<Slice, kMaxSlices> order;
        int sliceCount = 0, slot = -1;
        int64_t restartEvery = 0, restartIn = 0;
        int restarts = 0;

        bool running() const noexcept { return state == State::playing || state == State::overdubbing; }
        Table& table() noexcept       { return tables[(size_t) cur]; }
        Table& other() noexcept       { return tables[(size_t) (cur ^ 1)]; }
        int64_t end() const noexcept  { return (int64_t) length * kUnits; }
    };

    // What the control thread sets and the display reads.
    struct Shared
    {
        std::atomic<float> left { 1.0f }, right { 1.0f }, decay { 0.0f }, fadeIn { 0.0f }, fadeOut { 0.0f };
        std::atomic<bool> reverse { false }, oneShot { false };
        std::atomic<int> speed { 1 }, lengthRule { 0 }, multiply { 1 }, divide { 1 };
        std::atomic<bool> shuffleOn { false }, keepOrder { false };
        std::atomic<int> slices { 16 };
        std::atomic<float> sliceReverse { 0.0f }, sliceOctave { 0.0f }, sliceRepeat { 0.0f };

        std::atomic<int> state { 0 }, waiting { 0 }, beatsLeft { 0 }, position { 0 }, playhead { 0 }, length { 0 }, shown { 0 }, speedNow { 1 };
        std::atomic<bool> canUndo { false }, canRedo { false }, reversed { false }, shuffling { false }, fading { false }, inStep { false }, memoryFull { false };
        std::atomic<float> peak { 0.0f };
    };

    // Hands tables between the file thread and the audio thread.
    struct Request
    {
        enum class Kind { pin, unpin, load, reclaim };
        Kind kind = Kind::pin;
        int track = 0, count = 0, length = 0;
        std::vector<uint32_t> pages;
        double exact = 0.0, quarters = 0.0, phase = 0.0;
        bool restore = false, inStep = false;    // prepare() puts a track back as it was
        std::vector<float> bins;
        int binFrames = kFirstBinFrames;
    };
    enum Stage { quiet, posted, served };

    struct Command { std::atomic<int> action { 0 }, track { 0 }; std::atomic<int64_t> sent { 0 }; };
    static int64_t milliseconds() noexcept { return std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count(); }

    // --- control thread --------------------------------------------------------
    std::array<TrackSettings, kTracks> trackSettings_;
    Settings settings_;
    std::atomic<int> selected_ { 0 };
    std::array<Shared, kTracks> shared_;
    std::atomic<int> quantise_ { 0 }, beatsPerBar_ { 4 }, follow_ { 1 }, countInBeats_ { 0 }, latency_ { 0 }, position_ { 1 };
    std::atomic<double> beatQuarters_ { 1.0 };
    std::atomic<bool> overdubAfterRecord_ { false }, autoStart_ { false }, solo_ { false };
    std::atomic<int> turns_ { 0 }, changeAt_ { 0 };
    std::atomic<double> soloBeats_ { 1.0 };
    std::atomic<float> click_ { 0.25f }, threshold_ { 0.01f };

    static constexpr uint32_t kQueue = 256;
    std::array<Command, kQueue> queue_;
    std::atomic<uint32_t> queueIn_ { 0 }, queueOut_ { 0 };

    // --- between the threads ---------------------------------------------------
    std::atomic<bool> busy_ { false };           // held by whoever works on the tracks
    std::atomic<bool> resetWanted_ { false };
    std::atomic<int> stage_ { quiet };
    Request request_;
    std::mutex files_;                           // never taken by the audio thread
    bool quiet_ = false;                         // guarded by files_: no audio when last looked
    uint32_t quietSince_ = 0;
    std::atomic<double> shownExact_ { 0.0 }, shownQuarters_ { 0.0 }, shownRate_ { 0.0 };
    std::atomic<bool> shownLocked_ { false }, shownOnGrid_ { false }, shownRecords_ { false };
    std::atomic<int> freePages_ { 0 }, poolPages_ { 0 };
    std::atomic<uint32_t> blocks_ { 0 };         // counts calls of process()

    // The last events. One writer: whoever holds busy_. A reader that was overtaken leaves out what it can no longer trust.
    struct Slot { std::atomic<int> kind { 0 }, from { -1 }, to { -1 }, passes { 0 }; std::atomic<double> asked { 0.0 }, bar { 0.0 }; std::atomic<int64_t> frame { 0 }; };
    std::array<Slot, 2 * kEvents> events_;
    std::atomic<uint32_t> eventCount_ { 0 };

    std::mutex waking_;                          // guards the two below
    double laterRate_ = 48000.0;
    std::atomic<double> laterSeconds_ { 0.0 };
    std::atomic<bool> later_ { false };          // prepared but for the memory

    // --- audio thread, or the holder of busy_ -----------------------------------
    bool ready_ = false;
    double fs_ = 48000.0, poolSeconds_ = 0.0;
    int maxFrames_ = 0, minFrames_ = 0, fadeFrames_ = 0, graceFrames_ = 0, preRoll_ = 0;
    PagePool pool_;
    std::vector<uint8_t> users_;                 // tables that point to a page
    std::vector<uint32_t> trash_;                // pages on their way back to the pool
    size_t trashCount_ = 0;
    std::vector<float> fade_;                    // raised cosine, 0 to exactly 1
    std::vector<float> ring_;                    // the last input, interleaved
    int64_t ringMask_ = 0;
    std::array<Track, kTracks> tracks_;
    const Kernels& kernels_ = Kernels::get();
    dsp::Noise random_ { 0x5EED1E55u };

    struct { Quantise quantise; double beatQuarters; int beatsPerBar; Follow follow; bool overdubAfterRecord; int countInBeats; float click; bool autoStart; float threshold; int latency; Turns turns; ChangeAt changeAt; } set_ {};

    int64_t clock_ = 0, now_ = 0;                // samples since prepare(): start of the chunk, and of the event
    bool playing_ = false, locked_ = false;
    double bpm_ = 120.0, spb_ = 24000.0;         // samples per beat
    double blockPpq_ = 0.0, nextPpq_ = 0.0;
    int64_t blockClock_ = 0, nextLine_ = 0;      // nextLine_ counts beats

    // The first loop. Master time is clock_ - masterStart_.
    double masterExact_ = 0.0, masterQuarters_ = 0.0, masterStart_ = 0.0, anchorPpq_ = 0.0;
    bool anchored_ = false;

    int countTrack_ = -1, countLeft_ = 0;
    int64_t countTarget_ = 0;                    // beat of the start, when the Transport runs
    double countNext_ = 0.0;                     // sample of the next beat, when it does not
    int clickAge_ = -1;
    double clickHz_ = 0.0;

    // Parts that take turns
    bool someoneWaits_ = false, asParts_ = false;    // asParts_: Next Part was pressed while all tracks may sound together
    int part_ = -1;                              // the one that played last
    double askedBar_ = 0.0;

    // Reverse Solo
    delay::Line tape_[2];
    delay::Backward backward_;
    double soloGain_ = 0.0;
    int soloLength_ = 24000, soloAge_ = 1 << 28;
    bool soloed_ = false, soloWas_ = false;      // soloed_: solo() was called for the coming block

    // === pages ===================================================================
    uint32_t acquire() noexcept
    {
        if (trashCount_ > 0) return trash_[--trashCount_];
        const uint32_t page = pool_.acquire();
        if (page != kNoPage) return page;
        // Undo is the least valuable thing in memory. The track being overdubbed goes last.
        for (int pass = 0; pass < 2; ++pass)
            for (Track& t : tracks_)
                if ((t.spare == Spare::undo || t.spare == Spare::redo) && (pass == 1 || t.state != State::overdubbing))
                {
                    dropSpare (t);
                    if (trashCount_ > 0) return trash_[--trashCount_];
                }
        return kNoPage;
    }

    void unuse (uint32_t page) noexcept
    {
        if (page == kSilentPage || page == kNoPage) return;
        if (--users_[page] == 0) trash_[trashCount_++] = page;
    }

    void emptyTable (Table& table, int from = 0) noexcept
    {
        for (int i = from; i < table.count; ++i) { unuse (table.pages[(size_t) i]); table.pages[(size_t) i] = kNoPage; }
        table.count = std::min (table.count, from);
    }

    float* frameAt (const Table& table, int frame) const noexcept
    {
        return pool_.data (table.pages[(size_t) (frame >> kPageBits)]) + (size_t) (frame & kPageMask) * 2;
    }

    // The frame in a page that belongs to this table alone, or null when memory is full.
    // Also null when this very table had to be given up for the page: an overdub that has
    // just been undone fades out into the table that is kept for redo.
    float* writable (Table& table, int frame) noexcept
    {
        uint32_t& entry = table.pages[(size_t) (frame >> kPageBits)];
        if (entry == kNoPage) return nullptr;
        if (entry == kSilentPage || users_[entry] != 1)
        {
            const uint32_t page = acquire();     // may have given up an undo step
            if (entry == kNoPage)
            {
                if (page != kNoPage) trash_[trashCount_++] = page;
                return nullptr;
            }
            if (page == kNoPage)
            {
                if (entry == kSilentPage || users_[entry] != 1) return nullptr;
            }
            else
            {
                std::memcpy (pool_.data (page), pool_.data (entry), kPageFloats * sizeof (float));
                users_[page] = 1;
                unuse (entry);
                entry = page;
            }
        }
        return frameAt (table, frame);
    }

    void dropSpare (Track& t) noexcept
    {
        const int table = t.cur ^ 1;
        for (Head& h : t.heads) if (h.on && h.table == table) { if (t.spare == Spare::dying) h.on = false; else h.table = t.cur; }
        for (Writer& w : t.writers) if (w.table == table) w.on = false;
        emptyTable (t.other());
        t.spare = Spare::none;
    }

    // Empties a track; what still sounds fades out from its old table.
    void forget (Track& t) noexcept
    {
        dropSpare (t);
        for (Writer& w : t.writers) w.on = false;
        bool sounding = false;
        for (Head& h : t.heads) if (h.on) { h.direction = -1; sounding = true; }
        if (sounding && t.table().count > 0) { t.cur ^= 1; t.spare = Spare::dying; }
        else { emptyTable (t.table()); for (Head& h : t.heads) h.on = false; }
        t.table().peaks.clear();

        t.state = State::empty;
        t.waiting = Waiting::nothing;
        t.pending = Pending::none;
        if (std::exchange (t.turn, Pending::none) != Pending::none) someoneWaits_ = waitingPart() != nullptr;
        t.ended = false;
        t.length = t.recorded = t.target = 0;
        t.pos = 0;
        t.bake = fadeFrames_;
        t.startAt = -1;
        t.inStep = t.fading = t.userStopped = t.memoryFull = false;
        t.sliceCount = 0;
        if (countTrack_ == indexOf (t)) countTrack_ = -1;

        bool any = false;
        for (const Track& o : tracks_) any = any || o.length > 0;
        if (! any) { masterExact_ = masterQuarters_ = 0.0; anchored_ = locked_ = startOver_ = false; }
    }

    int indexOf (const Track& t) const noexcept { return (int) (&t - tracks_.data()); }

    // === heads ===================================================================
    void read (const Table& table, int64_t pos, int64_t end, int step, float& l, float& r) const noexcept
    {
        const int set = Kernels::indexFor (step), phase = (int) (pos & (kUnits - 1));
        const int frame = (int) (pos / kUnits);
        if (set == 0 && phase == 0) { const float* f = frameAt (table, frame); l = f[0]; r = f[1]; return; }

        const int taps = Kernels::kTaps[set], length = (int) (end / kUnits);
        int first = frame - (taps / 2 - 1);
        const float* source;
        float gathered[Kernels::kMaxTaps * 2];
        if (first >= 0 && first + taps <= length && (first >> kPageBits) == ((first + taps - 1) >> kPageBits)) source = frameAt (table, first);
        else
        {
            if (first < 0) first += length;
            for (int i = 0; i < taps; ++i)
            {
                const float* f = frameAt (table, first);
                gathered[2 * i] = f[0]; gathered[2 * i + 1] = f[1];
                if (++first >= length) first = 0;
            }
            source = gathered;
        }
        Kernels::apply (kernels_.k[set][phase], taps, source, l, r);
    }

    void addHead (Track& t, int64_t pos, int step) noexcept
    {
        Head* free = nullptr;
        for (Head& h : t.heads)
        {
            if (h.on) h.direction = -1;
            if (free == nullptr || (free->on && (! h.on || h.phase < free->phase))) free = &h;
        }
        *free = { true, t.cur, step, 0, 1, pos, t.end() };
    }

    // === writers =================================================================
    const float* input (int64_t clock) const noexcept { return ring_.data() + (size_t) (clock & ringMask_) * 2; }

    void addWriter (Track& t) noexcept
    {
        Writer* free = nullptr;
        for (Writer& w : t.writers) if (free == nullptr || (free->on && (! w.on || w.phase < free->phase))) free = &w;
        if (free->on) finishBin (t, *free);
        *free = {};
        free->on = true;
        free->table = t.cur;
        free->step = t.step;
        free->end = t.end();
        free->pos = wrapped (t.pos - (int64_t) set_.latency * t.step, free->end);
        free->centre = now_;
        const int a = std::abs (t.step);
        free->lag = a == kUnits ? 0 : Kernels::kTaps[a > kUnits ? 0 : Kernels::indexFor (kUnits * kUnits / a)] / 2;
    }

    void releaseWriters (Track& t) noexcept { for (Writer& w : t.writers) if (w.on && w.releaseAt == kNever) w.releaseAt = now_; }

    void inputBetween (int64_t clock, int set, int phase, float& l, float& r) const noexcept
    {
        const int taps = Kernels::kTaps[set];
        float gathered[Kernels::kMaxTaps * 2];
        for (int i = 0; i < taps; ++i) { const float* f = input (clock - (taps / 2 - 1) + i); gathered[2 * i] = f[0]; gathered[2 * i + 1] = f[1]; }
        Kernels::apply (kernels_.k[set][phase], taps, gathered, l, r);
    }

    void finishBin (Track& t, Writer& w) noexcept
    {
        if (w.bin < 0) return;
        Peaks& peaks = t.tables[(size_t) w.table].peaks;
        peaks.setBin (w.bin, w.wholeBin ? w.binPeak : std::max (w.binPeak, peaks.bin (w.bin)));
        w.bin = -1;
    }

    void lay (Track& t, Writer& w, int frame, float l, float r, float keep) noexcept
    {
        Table& table = t.tables[(size_t) w.table];
        float* f = writable (table, frame);
        if (f == nullptr) { t.memoryFull = t.memoryFull || w.on; return; }   // off: its table is gone, and nobody misses it
        f[0] = f[0] * keep + l;
        f[1] = f[1] * keep + r;

        const int size = table.peaks.binFrames(), bin = frame / size;
        if (bin != w.bin)
        {
            finishBin (t, w);
            w.bin = bin;
            w.binPeak = 0.0f;
            const int inside = frame - bin * size;
            w.wholeBin = w.step > 0 ? inside < 2 : inside >= size - 2;   // entered at its edge
        }
        w.binPeak = std::max ({ w.binPeak, std::abs (f[0]), std::abs (f[1]) });
    }

    void runWriter (Track& t, Writer& w, int64_t clock) noexcept
    {
        if (w.centre + w.lag > clock) return;
        const float gain = fade_[(size_t) w.phase];
        if (w.phase > 0)
        {
            const float keep = 1.0f - t.want.decay * gain;
            const int a = std::abs (w.step), length = (int) (w.end / kUnits);
            float l, r;
            if (a >= kUnits)
            {
                const int count = a / kUnits;
                int frame = (int) (w.pos / kUnits);
                for (int i = 0; i < count; ++i)
                {
                    if (i == 0) { const float* x = input (w.centre); l = x[0]; r = x[1]; }
                    else inputBetween (w.centre, 0, i * kUnits / count, l, r);
                    lay (t, w, frame, l * gain, r * gain, keep);
                    if (w.step > 0) { if (++frame >= length) frame = 0; } else if (--frame < 0) frame = length - 1;
                }
            }
            else if ((w.pos & (kUnits - 1)) == 0)
            {
                inputBetween (w.centre, Kernels::indexFor (kUnits * kUnits / a), 0, l, r);
                lay (t, w, (int) (w.pos / kUnits), l * gain, r * gain, keep);
            }
        }
        w.pos += w.step;
        if (w.pos >= w.end) w.pos -= w.end; else if (w.pos < 0) w.pos += w.end;
        if (w.centre >= w.releaseAt) { if (--w.phase <= 0) { finishBin (t, w); w.on = false; } }
        else if (w.phase < fadeFrames_) ++w.phase;
        ++w.centre;
    }

    // === the first loop and the grid ==============================================
    double master() const noexcept { return (double) now_ - masterStart_; }

    bool gridActive() const noexcept { return playing_ && set_.quantise != Quantise::off; }
    int  gridBeats() const noexcept  { return set_.quantise == Quantise::bar ? set_.beatsPerBar : 1; }
    double beatNow() const noexcept  { return blockPpq_ / set_.beatQuarters + (double) (now_ - blockClock_) / spb_; }

    // Samples since the last grid line if a command may still count as on it, or -1.
    // Nobody hits a switch exactly on the beat, and the input of that time is still there.
    int lateBy (double* ppqOfLine = nullptr) const noexcept
    {
        if (! gridActive()) return -1;
        const double beat = beatNow(), unit = gridBeats(), line = std::floor ((beat + 0.5 / spb_) / unit) * unit;
        const int late = std::max (0, (int) std::lround ((beat - line) * spb_));
        if (ppqOfLine != nullptr) *ppqOfLine = line * set_.beatQuarters;
        return late <= std::min (graceFrames_, (int) (0.25 * spb_)) ? late : -1;
    }

    bool othersInStep (const Track& t, bool soundingOnly) const noexcept
    {
        for (const Track& o : tracks_)
            if (&o != &t && o.length > 0 && o.inStep && (! soundingOnly || (o.running() && ! o.oneShot))) return true;
        return false;
    }

    double expected (const Track& t) const noexcept
    {
        return wrapped (t.refPos + (master() - t.refMaster) * t.step / kUnits, t.exact);
    }
    void placeAt (Track& t, double frame) noexcept { t.pos = wrapped (std::llround (frame), (int64_t) t.length) * kUnits; }

    bool tempoFits() const noexcept
    {
        return masterQuarters_ > 0.0 && std::abs (masterQuarters_ * 60.0 * fs_ / bpm_ - masterExact_) <= 0.5 + 2.0e-5 * masterExact_;
    }

    void updateLock() noexcept
    {
        locked_ = playing_ && anchored_ && set_.follow != Follow::off && masterExact_ > 0.0 && tempoFits();
        if (locked_) masterStart_ = (double) blockClock_ - (blockPpq_ - anchorPpq_) / masterQuarters_ * masterExact_;
    }

    // Whether the first loop, perhaps played freely, holds a whole number of beats now.
    bool fitsGrid() noexcept
    {
        if (masterQuarters_ > 0.0) return tempoFits();
        const double beats = masterExact_ / spb_, whole = beats >= 0.75 ? std::round (beats) : 1.0 / std::round (1.0 / std::max (beats, 0.01));
        masterQuarters_ = whole * set_.beatQuarters;
        if (tempoFits()) return true;
        masterQuarters_ = 0.0;
        return false;
    }

    // Puts the start of the first loop on the bar line at or before the present place.
    void anchorHere() noexcept
    {
        if (masterExact_ <= 0.0 || (masterQuarters_ <= 0.0 && ! fitsGrid())) return;
        const double bar = set_.beatQuarters * set_.beatsPerBar;
        anchorPpq_ = std::floor (blockPpq_ / bar + 1.0e-6) * bar;
        anchored_ = true;
    }

    // Lets the first loop be at `offset` at the moment `clock`, for tracks that begin while
    // nothing sounds. In step with the Transport it can only be moved by whole bars. When it
    // is not, but starts on a beat and fits the tempo, it is from here on.
    void restartAt (double clock, double offset) noexcept
    {
        if (locked_)
        {
            const double bar = set_.beatQuarters * set_.beatsPerBar, frames = masterExact_ / masterQuarters_ * bar;
            const double bars = std::floor ((clock - offset - masterStart_ + 1.0) / frames);
            masterStart_ += bars * frames;
            anchorPpq_ += bars * bar;
            return;
        }
        masterStart_ = clock - offset;
        if (! playing_ || set_.follow == Follow::off || masterExact_ <= 0.0) return;
        const double beat = blockPpq_ / set_.beatQuarters + (clock - (double) blockClock_) / spb_, line = std::round (beat);
        if (std::abs (beat - line) * spb_ > 1.0 || ! fitsGrid()) return;
        anchorPpq_ = line * set_.beatQuarters - offset / masterExact_ * masterQuarters_;
        anchored_ = true;
        updateLock();
    }

    // Everything in step begins again from the start of the first loop.
    void startOver (int late) noexcept
    {
        startOver_ = false;
        bool sounding = false;
        for (const Track& t : tracks_) sounding = sounding || (t.running() && t.inStep && ! t.oneShot);
        if (! sounding)
        {
            for (Track& t : tracks_) if (t.state == State::stopped) run (t, Pending::playAll, late);
            return;
        }
        locked_ = false;
        restartAt ((double) (now_ - late), 0.0);
        for (Track& t : tracks_)
        {
            if (! t.running() || ! t.inStep || t.oneShot) continue;
            t.refMaster = t.offset;
            t.refPos = t.step > 0 ? 0.0 : t.length - 1.0;
            placeAt (t, expected (t));
            if (t.shuffling) launch (t);
            moved (t);
        }
    }
    bool startOver_ = false;                     // waiting for the grid

    // Corrects a track that has slipped against the first loop or the Transport.
    void keepInStep (Track& t) noexcept
    {
        if (! t.running() || ! t.inStep || t.oneShot) return;
        const double target = expected (t);
        double off = target - (double) t.pos / kUnits;
        off -= t.exact * std::round (off / t.exact);
        if (std::abs (off) < 1.0) return;
        if (t.state == State::overdubbing && std::abs (off) < 0.005 * fs_) return;  // after the overdub
        // Moved over its end it has come to it as well.
        const double was = (double) t.pos / kUnits;
        placeAt (t, target);
        if (std::abs ((double) t.pos / kUnits - was) > 0.5 * t.length) { t.ended = true; ++t.passes; }
        moved (t);
    }

    // The straight position has jumped or turned.
    void moved (Track& t) noexcept
    {
        if (! t.shuffling) addHead (t, t.pos, t.step);
        if (t.state == State::overdubbing) { releaseWriters (t); addWriter (t); }
    }

    // === shuffling ================================================================
    int slicesFor (const Track& t) const noexcept
    {
        int n = std::clamp (t.want.shuffle.slices, 2, kMaxSlices);
        while (n > 2 && t.end() / n / std::abs (t.step) < 4 * fadeFrames_) n /= 2;
        return n;
    }

    bool chance (float probability) noexcept { return (random_.next() + 1.0) * 0.5 < probability; }
    int  below (int n) noexcept              { return std::min (n - 1, (int) ((random_.next() + 1.0) * 0.5 * n)); }

    void drawOrder (Track& t, int n) noexcept
    {
        t.drawn = t.want.shuffle;
        t.sliceCount = n;
        for (int i = 0; i < n; ++i) t.order[(size_t) i].source = i;
        for (int i = n - 1; i > 0; --i) std::swap (t.order[(size_t) i].source, t.order[(size_t) below (i + 1)].source);
        bool same = true;
        for (int i = 0; i < n; ++i) same = same && t.order[(size_t) i].source == i;
        if (same) for (int i = 0; i < n; ++i) t.order[(size_t) i].source = (i + 1) % n;
        for (int i = 0; i < n; ++i)
        {
            Slice& s = t.order[(size_t) i];
            s.direction = chance (t.drawn.reverse) ? -1 : 1;
            s.octave = chance (t.drawn.octave) ? (chance (0.5f) ? 1 : -1) : 0;
            s.parts = chance (t.drawn.repeat) ? 2 + below (3) : 1;
        }
    }

    void playSlice (Track& t) noexcept
    {
        const Slice& s = t.order[(size_t) t.slot];
        const int64_t from = (int64_t) s.source * t.length / t.sliceCount, to = (int64_t) (s.source + 1) * t.length / t.sliceCount;
        const int direction = t.step > 0 ? s.direction : -s.direction;
        const int size = std::abs (t.step), step = s.octave > 0 ? size * 2 : (s.octave < 0 ? size / 2 : size);
        addHead (t, (direction > 0 ? from : to - 1) * kUnits, direction * step);
        // An octave up runs through its slice twice in the same time.
        if (t.restarts < 0)
        {
            const int parts = std::max (s.parts, s.octave > 0 ? 2 : 1);
            t.restarts = parts - 1;
            t.restartEvery = (to - from) * kUnits / size / parts;
        }
        t.restartIn = t.restartEvery;
    }

    void runShuffle (Track& t, bool relaunch) noexcept
    {
        const int n = slicesFor (t), slot = (int) (t.pos * n / t.end());
        if (! relaunch && n == t.sliceCount && slot == t.slot)
        {
            if (t.restarts > 0 && --t.restartIn <= 0) { --t.restarts; playSlice (t); }
            return;
        }
        const bool newPass = slot == (t.step > 0 ? 0 : n - 1) && ! relaunch;
        if (n != t.sliceCount || t.drawn != t.want.shuffle || (newPass && ! t.want.shuffle.keepOrder)) drawOrder (t, n);
        t.slot = slot;
        t.restarts = -1;
        playSlice (t);
    }

    void launch (Track& t) noexcept { if (t.shuffling) runShuffle (t, true); else addHead (t, t.pos, t.step); }

    // === playing ==================================================================
    int wantedStep (const Track& t) const noexcept
    {
        const int size = t.want.speed == Speed::half ? kUnits / 2 : (t.want.speed == Speed::twice ? kUnits * 2 : kUnits);
        return t.want.reverse ? -size : size;
    }

    // Speed, direction, one-shot and shuffle: at once, or on the grid while the track runs.
    void applyWanted (Track& t, bool onLine) noexcept
    {
        const int step = wantedStep (t);
        const bool turned = step != t.step, freed = t.oneShot && ! t.want.oneShot, shuffled = t.shuffling != t.want.shuffle.on;
        if (! turned && ! shuffled && t.oneShot == t.want.oneShot) return;
        if (t.running() && gridActive() && ! onLine && lateBy() < 0) return;

        t.step = step;
        t.oneShot = t.want.oneShot;
        t.shuffling = t.want.shuffle.on;
        if (shuffled) t.sliceCount = 0;
        if (! t.running()) return;
        if (turned || freed)
        {
            t.pos -= t.pos % kUnits;
            t.refMaster = master();
            t.refPos = (double) t.pos / kUnits;
            if (t.inStep && t.step == kUnits && ! t.oneShot)
            {
                // Back to normal: into step with the others, or on from here when it is alone.
                if (locked_ || othersInStep (t, false)) { t.refMaster = t.offset; t.refPos = 0.0; placeAt (t, expected (t)); }
                else { t.offset = wrapped (t.refMaster - t.refPos, t.exact); t.refMaster = t.offset; t.refPos = 0.0; }
            }
        }
        if (t.shuffling || shuffled) launch (t);
        if (turned || freed) moved (t);
    }

    void snapGains (Track& t) noexcept
    {
        for (const Head& h : t.heads) if (h.on) return;
        t.left.snap (t.wantLeft);
        t.right.snap (t.wantRight);
    }

    void resume (Track& t) noexcept
    {
        if (! t.fading) return;
        t.fading = false;
        t.fadeStep = 1.0 / (std::max ((double) t.want.fadeInSeconds, kCrossfadeSeconds) * fs_);
    }

    // `together`: the caller has placed the first loop, for several tracks at once.
    void startPlaying (Track& t, int late, bool together = false) noexcept
    {
        if (t.length == 0 || t.state == State::recording) return;
        t.userStopped = false;
        if (t.running() && ! t.oneShot) { resume (t); return; }

        const bool fresh = ! t.running();
        if (t.state == State::overdubbing) endOverdub (t);
        const double start = t.step > 0 ? 0.0 : t.length - 1.0;
        t.refMaster = master() - late;
        t.refPos = start;
        if (t.inStep && ! t.oneShot)
        {
            // Alone it starts from its beginning; next to others it falls into step.
            if (! together && ! othersInStep (t, true)) restartAt ((double) (now_ - late), t.offset);
            t.refMaster = t.offset;
            placeAt (t, expected (t));
        }
        else placeAt (t, start + (double) late * t.step / kUnits);

        snapGains (t);
        if (fresh)
        {
            t.fading = false;
            t.fade = t.want.fadeInSeconds > 0.0f ? 0.0 : 1.0;
            t.fadeStep = t.want.fadeInSeconds > 0.0f ? 1.0 / (t.want.fadeInSeconds * fs_) : 0.0;
        }
        t.state = State::playing;
        t.sliceCount = 0;
        t.passes = 0;
        t.ended = false;
        launch (t);
    }

    void halt (Track& t) noexcept
    {
        if (t.running()) t.state = State::stopped;
        releaseWriters (t);
        for (Head& h : t.heads) h.direction = -1;
        t.fading = false;
        t.pending = Pending::none;
    }

    void stopPlaying (Track& t) noexcept
    {
        if (! t.running()) return;
        if (t.state == State::overdubbing) endOverdub (t);
        if (t.want.fadeOutSeconds > 0.0f && ! t.fading) { t.fading = true; t.fadeStep = -1.0 / (t.want.fadeOutSeconds * fs_); }
        else halt (t);
    }

    void beginOverdub (Track& t) noexcept
    {
        if (t.state != State::playing) return;
        resume (t);
        t.state = State::overdubbing;
        // While the last overdub is still fading out this is the same one (a switch that
        // bounces): a copy taken now would cut its end off.
        bool ending = false;
        for (const Writer& w : t.writers) ending = ending || (w.on && w.table == t.cur);
        if (! ending || t.spare != Spare::undo) keepForUndo (t);
        addWriter (t);
    }

    // The second table gets the same pages. Whoever writes to one takes a copy first.
    void keepForUndo (Track& t) noexcept
    {
        dropSpare (t);
        Table &now = t.table(), &before = t.other();
        std::memcpy (before.pages.data(), now.pages.data(), sizeof (uint32_t) * (size_t) now.count);
        before.count = now.count;
        for (int i = 0; i < now.count; ++i) if (now.pages[(size_t) i] != kSilentPage) ++users_[now.pages[(size_t) i]];
        before.peaks.copyFrom (now.peaks);
        t.spare = Spare::undo;
        t.memoryFull = false;
    }

    void endOverdub (Track& t) noexcept { releaseWriters (t); t.state = State::playing; }

    void exchange (Track& t, Spare from) noexcept
    {
        if (t.spare != from) return;
        if (t.state == State::overdubbing) endOverdub (t);   // the end of the writing goes to its own table
        t.cur ^= 1;
        t.spare = from == Spare::undo ? Spare::redo : Spare::undo;
        if (! t.running()) return;
        for (const Head& h : t.heads) if (h.on && h.direction > 0) { const Head leading = h; addHead (t, leading.pos, leading.step); return; }
    }

    void run (Track& t, Pending what, int late) noexcept
    {
        t.pending = Pending::none;
        if (what == Pending::stop) { t.userStopped = true; stopPlaying (t); return; }
        if (what == Pending::playAll)
        {
            // Everything starts as it did at the beginning of the first loop.
            bool sounding = false;
            for (const Track& o : tracks_) sounding = sounding || (o.running() && o.inStep && ! o.oneShot);
            if (! sounding) restartAt ((double) (now_ - late), 0.0);
        }
        if (what != Pending::playAll && grouped (t))
        {
            double exact = 0.0; if (gridActive()) { const double beat = beatNow(), unit = gridBeats(); exact = (beat - std::round (beat / unit) * unit) * spb_ - late; }
            startPart (t, what, late, -1, std::abs (exact) < 1.0 ? exact : 0.0); return;
        }
        if (what == Pending::playAll && ! mayJoin (t)) return;
        startPlaying (t, late, what == Pending::playAll);
        if (what == Pending::overdub) beginOverdub (t);
    }

    // === parts that take turns =====================================================
    bool grouped (const Track& t) const noexcept
    {
        if (asParts_) return indexOf (t) > 0;
        return set_.turns == Turns::inTurn || (set_.turns == Turns::overFirst && indexOf (t) > 0);
    }
    Track* playingPart (const Track* but = nullptr) noexcept
    {
        for (Track& o : tracks_) if (&o != but && grouped (o) && ((o.running() && ! o.fading) || o.state == State::recording)) return &o;
        return nullptr;
    }
    // Whose end counts: that of the part that plays, or else of the track that all of them go over.
    Track* clockFor (const Track& t) noexcept
    {
        if (Track* part = playingPart (&t)) return part;
        Track& first = tracks_[0];
        return grouped (first) || &first == &t || ! ((first.running() && ! first.fading) || first.state == State::recording) ? nullptr : &first;
    }
    Track* waitingPart() noexcept { for (Track& t : tracks_) if (t.turn != Pending::none) return &t; return nullptr; }
    void callOff() noexcept
    {
        for (Track& t : tracks_) if (std::exchange (t.turn, Pending::none) != Pending::none && t.state == State::armed) forget (t);
        someoneWaits_ = asParts_ = false;
    }
    double barNow() const noexcept { return playing_ ? 1.0 + std::max (0.0, beatNow()) / set_.beatsPerBar : 0.0; }
    void note (Event::Kind kind, int from, int to, double asked, int passes) noexcept
    {
        const uint32_t n = eventCount_.load (std::memory_order_relaxed); constexpr auto relaxed = std::memory_order_relaxed; Slot& s = events_[n % events_.size()];
        s.kind.store ((int) kind, relaxed); s.from.store (from, relaxed); s.to.store (to, relaxed); s.passes.store (passes, relaxed); s.asked.store (asked, relaxed); s.bar.store (barNow(), relaxed); s.frame.store (now_, relaxed);
        eventCount_.store (n + 1, std::memory_order_release);
    }

    void askTurn (Track& t, Pending what) noexcept
    {
        const bool parts = asParts_; callOff(); asParts_ = parts;
        askedBar_ = barNow();
        Track* const before = clockFor (t);
        if (before == nullptr) { startPart (t, what, 0); return; }
        // One that is still being recorded is closed first. If it is as long as it has to be, the next one follows at once.
        if (before->state == State::recording && before->target == 0)
        {
            finishRecording (*before, After::play);
            if (before->state != State::recording) { if (before->running()) halt (*before); startPart (t, what, 0, indexOf (*before)); return; }
        }
        t.turn = what; someoneWaits_ = true; before->ended = false;
        if (t.length == 0) { t.state = State::armed; t.waiting = Waiting::turn; t.startAt = -1; }
    }

    // Everything of the group gives way to this one, which begins at its beginning, now or `late` samples ago.
    // `from`: the part that has just ended for it, when that can no longer be seen. `over`: how far inside of this sample
    // its place really is, so that a hundred changes do not add up to a hundred roundings.
    void startPart (Track& t, Pending what, int late, int from = -1, double over = 0.0) noexcept
    {
        Track* const before = playingPart (&t); if (before != nullptr) from = indexOf (*before); const int passes = from >= 0 ? tracks_[(size_t) from].passes : 0; const double asked = someoneWaits_ ? askedBar_ : barNow();
        t.turn = Pending::none; someoneWaits_ = false;
        for (Track& o : tracks_)
        {
            if (&o == &t || ! grouped (o)) continue;
            o.turn = o.pending = Pending::none;
            if (o.state == State::recording) finishRecording (o, After::stop); else if (o.state == State::armed) forget (o); else if (! o.fading) stopPlaying (o);
        }
        part_ = indexOf (t); asParts_ = false;
        note (t.length == 0 ? Event::Kind::recorded : Event::Kind::changed, from, part_, asked, passes);
        if (t.length == 0) { beginAt (t, now_ - late + set_.latency, true, false, false, 0.0); return; }
        if (t.running()) halt (t);
        if (t.inStep) t.offset = master() - late - over;
        startPlaying (t, late, true);
        if (what == Pending::overdub) beginOverdub (t);
    }

    // The sample on which the waiting part may begin, if nothing changes until then.
    int64_t turnAt (const Track& before) const noexcept
    {
        if (before.state == State::recording) return before.target > 0 ? now_ + std::max (0, before.target - before.recorded) : kNever;
        return now_ + (before.step > 0 ? (before.end() - before.pos + before.step - 1) / before.step : before.pos / -before.step + 1);
    }
    // True when it has taken place just now.
    bool takeTurn() noexcept
    {
        Track* const t = waitingPart();
        if (t == nullptr) { someoneWaits_ = asParts_ = false; return false; }
        Track* const before = clockFor (*t);
        if (before != nullptr && before->state == State::recording) { if (before->target == 0 || before->recorded < before->target) return false; before->after = After::stop; close (*before); startPart (*t, t->turn, 0, grouped (*before) ? indexOf (*before) : -1); return true; }
        else if (before != nullptr && ! before->ended) return false;
        startPart (*t, t->turn, 0, -1, before != nullptr ? overshoot (*before) : 0.0);
        return true;
    }
    // A loop in step with the others is rarely a whole number of samples long: how long ago it really came round.
    double overshoot (const Track& t) const noexcept
    {
        if (! t.inStep || t.oneShot || ! (t.exact > 0.0)) return 0.0;
        double off = expected (t) - (t.step > 0 ? 0.0 : t.length - 1.0); off -= t.exact * std::round (off / t.exact); off *= (double) kUnits / t.step;
        return std::abs (off) < 2.0 ? off : 0.0;
    }
    // The next track of the group that holds something, after the one that waits or plays.
    void nextPart() noexcept
    {
        asParts_ = set_.turns == Turns::together;
        const Track* now = waitingPart(); if (now == nullptr) for (const Track& t : tracks_) if (grouped (t) && t.pending == Pending::play) now = &t;
        if (now == nullptr) now = playingPart();
        const int from = now != nullptr ? indexOf (*now) : part_;
        for (int k = 1; k <= kTracks; ++k)
        {
            Track& t = tracks_[(size_t) ((from + k + kTracks) % kTracks)];
            if (! grouped (t) || t.length == 0 || &t == now) continue;
            // Round again to the one that plays: it simply goes on.
            if (t.running() && ! t.fading) { for (Track& o : tracks_) if (grouped (o)) o.pending = Pending::none; callOff(); }
            else schedule (t, Pending::play);
            return;
        }
        asParts_ = false;
    }
    // With all together: whether this one belongs to what is meant to sound now.
    bool mayJoin (const Track& t) const noexcept
    {
        if (! grouped (t)) return true;
        int first = -1; for (int i = kTracks; --i >= 0;) if (grouped (tracks_[(size_t) i]) && tracks_[(size_t) i].length > 0) first = i;
        const bool there = part_ >= 0 && tracks_[(size_t) part_].length > 0 && grouped (tracks_[(size_t) part_]);
        return indexOf (t) == (there ? part_ : first);
    }

    void schedule (Track& t, Pending what) noexcept
    {
        if (grouped (t) && (what == Pending::play || what == Pending::overdub) && set_.changeAt == ChangeAt::partEnd)
        {
            // While nothing plays there is no end to wait for: it starts as every loop does.
            if (t.turn != Pending::none) { callOff(); return; }
            if (clockFor (t) != nullptr) { askTurn (t, what); return; }
        }
        const bool again = t.pending == what;
        // Of the parts that take turns only the last one that was asked for comes on the next line.
        if (grouped (t) && ! again && what != Pending::stop && what != Pending::playAll) for (Track& o : tracks_) if (grouped (o)) o.pending = Pending::none;
        t.pending = Pending::none;
        if (again && what != Pending::stop) return;          // pressed again: called off
        const int late = lateBy();
        if (gridActive() && late < 0 && ! again) { t.pending = what; return; }
        run (t, what, std::max (late, 0));
    }

    // === recording ================================================================
    void requestRecording (Track& t, After after) noexcept
    {
        if (grouped (t) && set_.changeAt == ChangeAt::partEnd && clockFor (t) != nullptr) { t.after = after; askTurn (t, Pending::play); return; }
        t.after = after;
        t.startAt = -1;
        t.state = State::armed;
        if (set_.autoStart)            t.waiting = Waiting::signal;
        else if (set_.countInBeats > 0) startCountIn (t);
        else                           startOnGrid (t, now_);
    }

    // `from`: where to begin when there is no grid.
    void startOnGrid (Track& t, int64_t from) noexcept
    {
        double ppq = 0.0;
        const int late = lateBy (&ppq);
        if (! gridActive())  beginAt (t, from, false, false, false, 0.0);
        else if (late >= 0)  beginAt (t, now_ - late + set_.latency, true, true, true, ppq);
        else                 { t.waiting = Waiting::grid; t.startAt = -1; }
    }

    void beginAt (Track& t, int64_t start, bool aligned, bool onGrid, bool hasPpq, double ppq) noexcept
    {
        t.startAt = start;
        t.aligned = aligned;
        t.onGrid = onGrid;
        t.hasPpq = hasPpq;
        t.ppq = ppq;
        t.samplesPerBeat = spb_;
        t.beatQuarters = set_.beatQuarters;
        t.unitBeats = gridBeats();
        t.state = State::armed;
        t.waiting = Waiting::grid;
        if (start <= now_) startRecording (t);
    }

    void startRecording (Track& t) noexcept
    {
        t.state = State::recording;
        t.waiting = Waiting::nothing;
        t.recorded = t.target = 0;
        t.padded = t.memoryFull = false;
        t.table().peaks.clear();
        // One that was not handed over to takes the place of the part that plays.
        if (grouped (t))
        {
            Track* const before = playingPart (&t); if (before != nullptr) note (Event::Kind::recorded, indexOf (*before), indexOf (t), barNow(), before->passes);
            for (Track& o : tracks_) if (&o != &t && grouped (o)) { o.turn = o.pending = Pending::none; if (o.state == State::recording) finishRecording (o, After::stop); else if (o.state != State::armed && ! o.fading) stopPlaying (o); }
            part_ = indexOf (t); someoneWaits_ = false;
        }
        const bool company = othersInStep (t, true);
        t.latency = t.aligned || company || locked_ ? set_.latency : 0;
        // Next to silent tracks the first loop starts over together with the recording.
        if (masterExact_ > 0.0 && ! company) restartAt ((double) (t.startAt - t.latency), 0.0);
        if (masterExact_ > 0.0 && t.want.length == Length::ratio)
        {
            t.goal = goalFor (t, 0, false);
            if (t.goal.inStep) { t.target = t.goal.frames; t.waiting = Waiting::length; }
        }
        for (int64_t c = std::max (t.startAt, now_ - ringMask_ + kChunk); c < now_ && t.state == State::recording; ++c) record (t, input (c));
    }

    void record (Track& t, const float* x) noexcept
    {
        Table& table = t.table();
        if (t.recorded >= maxFrames_) { endAtLimit (t, false); return; }
        if ((t.recorded & kPageMask) == 0)
        {
            const uint32_t page = acquire();
            if (page == kNoPage) { endAtLimit (t, true); return; }
            users_[page] = 1;
            table.pages[(size_t) table.count++] = page;
        }
        float* f = frameAt (table, t.recorded);
        f[0] = x[0];
        f[1] = x[1];
        table.peaks.append (t.recorded, std::max (std::abs (x[0]), std::abs (x[1])));
        ++t.recorded;
    }

    // How long the loop should be when the player ends it after `played` frames.
    Goal goalFor (const Track& t, int played, bool shorterOnly) const noexcept
    {
        Goal best { played, (double) played, 0.0, false };
        if (masterExact_ > 0.0 && t.want.length != Length::free)
        {
            double nearest = 1.0e30;
            const auto consider = [&] (double ratio)
            {
                const double exact = masterExact_ * ratio, distance = std::abs (exact - played);
                const long frames = std::lround (exact);
                if (frames < minFrames_ || frames > maxFrames_ || (shorterOnly && frames > played) || distance >= nearest) return;
                nearest = distance;
                best = { (int) frames, exact, masterQuarters_ * ratio, true };
            };
            if (t.want.length == Length::ratio)
            {
                shorterOnly = false;     // a fixed length is kept, with silence at the end if need be
                consider ((double) t.want.multiply / t.want.divide);
                if (best.inStep) return best;
            }
            for (int pass = 0; pass < 2 && ! best.inStep; ++pass)
            {
                for (double part : { 0.125, 0.25, 0.5 }) consider (part);
                const double times = std::max (1.0, std::floor (played / masterExact_));
                consider (times);
                consider (times + 1.0);
                shorterOnly = false;
            }
            if (best.inStep) return best;
        }
        else if (t.onGrid)
        {
            const double unit = t.unitBeats * t.samplesPerBeat;
            double n = shorterOnly ? std::floor (played / unit + 1.0e-9) : std::max (1.0, std::round (played / unit));
            while (n > 0.0 && std::lround (n * unit) > maxFrames_) n -= 1.0;
            if (n > 0.0) best = { (int) std::lround (n * unit), n * unit, n * t.unitBeats * t.beatQuarters, false };
        }
        return best;
    }

    void finishRecording (Track& t, After after) noexcept
    {
        t.after = after;
        if (t.recorded < minFrames_) { forget (t); return; }
        if (t.target == 0) { t.goal = goalFor (t, t.recorded, false); t.target = t.goal.frames; }
        if (t.recorded < t.target && after != After::stop) { t.waiting = Waiting::length; return; }
        if (t.recorded < t.target) padWithSilence (t);
        close (t);
    }

    void endAtLimit (Track& t, bool memory) noexcept
    {
        t.goal = goalFor (t, t.recorded, true);
        t.target = t.goal.frames;
        if (t.recorded < minFrames_) { forget (t); t.memoryFull = memory; return; }
        if (t.recorded < t.target) padWithSilence (t);
        close (t);
        t.memoryFull = memory;
    }

    void padWithSilence (Track& t) noexcept
    {
        Table& table = t.table();
        const int soft = std::min (fadeFrames_, t.recorded);
        for (int i = 0; i < soft; ++i)
        {
            float* tail = frameAt (table, t.recorded - 1 - i);
            tail[0] *= fade_[(size_t) i]; tail[1] *= fade_[(size_t) i];
        }
        for (int i = 0; i < soft; ++i)
        {
            float* head = frameAt (table, i);
            head[0] *= fade_[(size_t) i]; head[1] *= fade_[(size_t) i];
        }
        if ((t.recorded & kPageMask) != 0) std::memset (frameAt (table, t.recorded), 0, (size_t) (kPageFrames - (t.recorded & kPageMask)) * 2 * sizeof (float));
        while (table.count * kPageFrames < t.target) table.pages[(size_t) table.count++] = kSilentPage;
        table.peaks.append (t.target - 1, 0.0f);     // widens the bins to the full length
        t.recorded = t.target;
        t.padded = true;
    }

    // The loop is complete. now_ is the moment right after its last recorded frame.
    void close (Track& t) noexcept
    {
        Table& table = t.table();
        const int extra = t.recorded - t.target;
        t.length = t.target;
        t.exact = t.goal.exact;
        t.target = 0;
        t.waiting = Waiting::nothing;

        // Loop point: what was played on after the end fades out over the beginning. The
        // part that has not been played yet is added as it comes in (see bakeFrame).
        t.bake = 0;
        while (t.bake < std::min (extra, fadeFrames_)) bakeFrame (t, frameAt (table, t.length + t.bake));
        if (t.padded) t.bake = fadeFrames_;
        emptyTable (table, (t.length + kPageFrames - 1) >> kPageBits);

        const bool first = masterExact_ <= 0.0;
        if (first)
        {
            masterExact_ = t.exact;
            masterQuarters_ = t.goal.quarters;
            masterStart_ = (double) (t.startAt - t.latency);
            anchored_ = t.hasPpq && masterQuarters_ > 0.0;
            anchorPpq_ = t.ppq;
        }
        t.inStep = first || t.goal.inStep;
        t.offset = t.inStep ? wrapped ((double) (t.startAt - t.latency) - masterStart_, t.exact) : 0.0;
        t.startAt = -1;

        t.state = State::stopped;
        t.userStopped = t.after == After::stop;
        t.fading = false;
        t.sliceCount = 0;
        t.step = wantedStep (t);
        t.oneShot = t.want.oneShot;
        t.shuffling = t.want.shuffle.on;
        if (t.after == After::stop || t.oneShot) return;

        // Straight on from where the recording is, or backwards from its end.
        t.refMaster = t.inStep ? t.offset : master() - extra - t.latency;
        t.refPos = 0.0;
        if (t.step == kUnits && t.inStep) placeAt (t, expected (t));
        else
        {
            placeAt (t, (t.step > 0 ? 0.0 : t.length - 1.0) + (extra + t.latency) * (double) t.step / kUnits);
            t.refMaster = master();
            t.refPos = (double) t.pos / kUnits;
        }
        snapGains (t);
        t.fade = 1.0;
        t.fadeStep = 0.0;
        t.state = State::playing;
        launch (t);
        if (t.after == After::overdub) beginOverdub (t);
    }

    // Writes into the table that plays and, when an overdub has already begun, into the
    // one kept for undo: both need a clean loop point.
    void bakeFrame (Track& t, const float* tail) noexcept
    {
        const float in = fade_[(size_t) t.bake], out = 1.0f - in;
        const float l = tail[0] * out, r = tail[1] * out;
        float* now = frameAt (t.table(), t.bake);
        now[0] = now[0] * in + l;
        now[1] = now[1] * in + r;
        if (t.spare == Spare::undo || t.spare == Spare::redo)
            if (float* before = frameAt (t.other(), t.bake); before != now) { before[0] = before[0] * in + l; before[1] = before[1] * in + r; }
        ++t.bake;
    }

    // === count-in =================================================================
    void startCountIn (Track& t) noexcept
    {
        if (countTrack_ >= 0 && countTrack_ != indexOf (t)) forget (tracks_[(size_t) countTrack_]);  // one at a time
        t.waiting = Waiting::countIn;
        countTrack_ = indexOf (t);
        countLeft_ = set_.countInBeats;
        countNext_ = (double) now_;
        if (playing_) aimCountIn();
    }

    void aimCountIn() noexcept
    {
        countTarget_ = nextLine_ + countLeft_;
        if (set_.quantise == Quantise::bar) countTarget_ = (countTarget_ + set_.beatsPerBar - 1 - wrapped (countTarget_ - 1, (int64_t) set_.beatsPerBar));
    }

    void click (bool accent) noexcept { clickAge_ = 0; clickHz_ = accent ? 1760.0 : 1175.0; }

    void countOnLine (int64_t line) noexcept
    {
        if (countTrack_ < 0) return;
        countLeft_ = (int) std::max<int64_t> (0, countTarget_ - line);
        if (countLeft_ > 0) { if (countLeft_ <= set_.countInBeats) click (wrapped (line, (int64_t) set_.beatsPerBar) == 0); return; }
        Track& t = tracks_[(size_t) std::exchange (countTrack_, -1)];
        beginAt (t, now_ + set_.latency, true, set_.quantise != Quantise::off, true, (double) line * set_.beatQuarters);
    }

    void countAlone() noexcept
    {
        if (countLeft_ > 0)
        {
            click (wrapped ((int64_t) (set_.countInBeats - countLeft_), (int64_t) set_.beatsPerBar) == 0);
            --countLeft_;
            countNext_ += spb_;
            return;
        }
        Track& t = tracks_[(size_t) std::exchange (countTrack_, -1)];
        beginAt (t, now_ + set_.latency, true, set_.quantise != Quantise::off, false, 0.0);
    }

    // === commands =================================================================
    void press (Track& t, Action a) noexcept
    {
        const bool overdub = a == Action::overdub || (a == Action::main && set_.overdubAfterRecord);
        switch (t.state)
        {
            case State::empty:       requestRecording (t, overdub ? After::overdub : After::play); break;
            case State::armed:       forget (t); break;
            case State::recording:   finishRecording (t, overdub ? After::overdub : After::play); break;
            case State::playing:     t.pending = Pending::none; beginOverdub (t); break;
            case State::overdubbing: endOverdub (t); break;
            case State::stopped:     schedule (t, a == Action::main ? Pending::play : Pending::overdub); break;
        }
    }

    void command (Track& t, Action a) noexcept
    {
        switch (a)
        {
            case Action::main: case Action::record: case Action::overdub: press (t, a); break;
            case Action::play:
                if (t.state == State::recording) finishRecording (t, After::play);
                else if (t.state == State::overdubbing) endOverdub (t);
                else if (t.state == State::playing && ! t.oneShot) { t.pending = Pending::none; resume (t); }
                else if (t.length > 0) schedule (t, Pending::play);
                break;
            case Action::stop:
                if (t.state == State::armed) forget (t);
                else if (t.state == State::recording) finishRecording (t, After::stop);
                else if (t.running()) { if (grouped (t) && someoneWaits_) callOff(); if (t.fading) halt (t); else schedule (t, Pending::stop); }
                else { t.pending = Pending::none; if (t.turn != Pending::none) callOff(); }
                break;
            case Action::clear:    if (someoneWaits_ && (t.turn != Pending::none || clockFor (*waitingPart()) == &t)) callOff(); forget (t); break;
            case Action::undo:     exchange (t, Spare::undo); break;
            case Action::redo:     exchange (t, Spare::redo); break;
            case Action::undoRedo: exchange (t, t.spare == Spare::redo ? Spare::redo : Spare::undo); break;
            default: break;    // the toggles arrive as settings
        }
    }

    void command (Action a, int track) noexcept
    {
        if (track >= 0) { command (tracks_[(size_t) track], a); return; }
        if (a == Action::startOver)
        {
            // Off the grid at once, but never out of step with the Transport.
            const int late = lateBy();
            if (startOver_) startOver_ = false;
            else if (late >= 0 || ! (gridActive() || locked_)) startOver (std::max (late, 0));
            else startOver_ = true;
            return;
        }
        if (a == Action::nextPart) { nextPart(); return; }
        if ((a == Action::clearAll || a == Action::stopAll) && someoneWaits_) callOff();
        for (Track& t : tracks_)
        {
            if (a == Action::clearAll) command (t, Action::clear);
            else if (a == Action::stopAll) command (t, Action::stop);
            else if (a == Action::playAll && t.state == State::stopped && t.pending != Pending::playAll) schedule (t, Pending::playAll);
        }
    }

    // === the Transport ============================================================
    void beginBlock (int n, const Transport& transport) noexcept
    {
        const bool valid = std::isfinite (transport.bpm) && transport.bpm >= 1.0 && transport.bpm <= 10000.0 && std::isfinite (transport.ppq);
        now_ = blockClock_ = clock_;
        const double beatBefore = std::exchange (set_.beatQuarters, beatQuarters_.load (std::memory_order_relaxed));
        if (valid) bpm_ = transport.bpm;
        spb_ = fs_ * 60.0 / bpm_ * set_.beatQuarters;
        const bool playing = valid && transport.playing;
        if (playing)
        {
            const bool started = ! playing_;
            const double jump = transport.ppq - nextPpq_;
            const bool runsOn = ! started && std::abs (jump) * 60.0 / bpm_ <= 0.002;
            blockPpq_ = transport.ppq;
            playing_ = true;
            if (! runsOn || beatBefore != set_.beatQuarters)
            {
                if (countTrack_ >= 0 && ! started) countLeft_ = (int) (countTarget_ - nextLine_);
                nextLine_ = (int64_t) std::ceil (blockPpq_ / set_.beatQuarters - 0.5 / spb_);
                if (countTrack_ >= 0) aimCountIn();
            }
            // A jump by whole bars (a repeated section) leaves the loops where they are.
            if (! started && ! runsOn)
            {
                const double bar = set_.beatQuarters * set_.beatsPerBar, bars = bar * std::round (jump / bar);
                anchorPpq_ += bars;
                for (Track& t : tracks_) t.ppq += bars;     // of recordings that have yet to end
            }
            nextPpq_ = transport.ppq + n * bpm_ / (60.0 * fs_);
            if (started) transportStarted();
        }
        else if (playing_)
        {
            const double toNextLine = ((double) nextLine_ - nextPpq_ / set_.beatQuarters) * spb_;
            if (countTrack_ >= 0) { countLeft_ = (int) (countTarget_ - nextLine_); countNext_ = (double) clock_ + std::max (0.0, toNextLine); }
            playing_ = false;
            transportStopped();
        }
        updateLock();
        if (playing && startWithTransport_)
            for (Track& t : tracks_) if (t.state == State::stopped && t.length > 0 && ! t.userStopped && ! t.oneShot) run (t, Pending::playAll, 0);
        startWithTransport_ = false;
    }
    bool startWithTransport_ = false;

    void transportStarted() noexcept
    {
        if (set_.follow != Follow::off) anchorHere();
        startWithTransport_ = set_.follow == Follow::startStop;
    }

    void transportStopped() noexcept
    {
        if (startOver_) startOver (0);
        if (someoneWaits_ && set_.follow == Follow::startStop) callOff();
        for (Track& t : tracks_)
        {
            if (t.state == State::armed && t.waiting == Waiting::grid && t.startAt < 0) forget (t);  // there is no beat to wait for
            if (t.pending != Pending::none) run (t, t.pending, 0);
            if (set_.follow == Follow::startStop && t.running()) stopPlaying (t);
        }
    }

    void onLine (int64_t line) noexcept
    {
        countOnLine (line);
        if (startOver_ && wrapped (line, (int64_t) (gridActive() ? gridBeats() : set_.beatsPerBar)) == 0) startOver (0);
        if (gridActive() && wrapped (line, (int64_t) gridBeats()) != 0) return;
        for (Track& t : tracks_)
        {
            if (t.state == State::armed && t.waiting == Waiting::grid && t.startAt < 0) beginAt (t, now_ + set_.latency, true, gridActive(), true, (double) line * set_.beatQuarters);
            applyWanted (t, true);
            if (t.pending != Pending::none) run (t, t.pending, 0);
        }
    }

    // === running ==================================================================
    void readSettings() noexcept
    {
        constexpr auto relaxed = std::memory_order_relaxed;
        set_.quantise = (Quantise) quantise_.load (relaxed);
        set_.beatsPerBar = beatsPerBar_.load (relaxed);
        set_.follow = (Follow) follow_.load (relaxed);
        set_.overdubAfterRecord = overdubAfterRecord_.load (relaxed);
        set_.countInBeats = countInBeats_.load (relaxed);
        set_.click = click_.load (relaxed);
        set_.autoStart = autoStart_.load (relaxed);
        set_.threshold = threshold_.load (relaxed);
        set_.latency = std::min (latency_.load (relaxed), (int) (0.5 * fs_));
        const Turns turns = (Turns) turns_.load (relaxed); const ChangeAt changeAt = (ChangeAt) changeAt_.load (relaxed);
        if (someoneWaits_ && (turns != set_.turns || changeAt != set_.changeAt)) callOff();
        set_.turns = turns; set_.changeAt = changeAt;
        for (size_t i = 0; i < kTracks; ++i)
        {
            Track& t = tracks_[i];
            const Shared& s = shared_[i];
            t.wantLeft = s.left.load (relaxed);
            t.wantRight = s.right.load (relaxed);
            t.want.decay = s.decay.load (relaxed);
            t.want.fadeInSeconds = s.fadeIn.load (relaxed);
            t.want.fadeOutSeconds = s.fadeOut.load (relaxed);
            t.want.reverse = s.reverse.load (relaxed);
            t.want.oneShot = s.oneShot.load (relaxed);
            t.want.speed = (Speed) s.speed.load (relaxed);
            t.want.length = (Length) s.lengthRule.load (relaxed);
            t.want.multiply = s.multiply.load (relaxed);
            t.want.divide = s.divide.load (relaxed);
            t.want.shuffle = { s.shuffleOn.load (relaxed), s.slices.load (relaxed), s.keepOrder.load (relaxed), s.sliceReverse.load (relaxed), s.sliceOctave.load (relaxed), s.sliceRepeat.load (relaxed) };
            t.left.set (t.wantLeft);
            t.right.set (t.wantRight);
        }
    }

    void process (float* left, float* right, int n, const Transport& transport) noexcept
    {
        if (n <= 0 || busy_.exchange (true, std::memory_order_acquire)) return;
        blocks_.fetch_add (1, std::memory_order_relaxed);
        if (ready_)
        {
            now_ = clock_;
            if (resetWanted_.exchange (false, std::memory_order_acquire)) stopEverything();
            serve (false);
            // What faded out has let go of its old table; pages go back a few at a time.
            for (Track& t : tracks_)
            {
                bool used = false;
                for (const Head& h : t.heads) used = used || (h.on && h.table != t.cur);
                if (t.spare == Spare::dying && ! used) dropSpare (t);
                t.peak = 0.0f;
            }
            for (int i = 0; i < 512 && trashCount_ > 0; ++i) pool_.release (trash_[--trashCount_]);

            readSettings();
            beginBlock (n, transport);
            for (Track& t : tracks_) { applyWanted (t, false); keepInStep (t); }
            drainCommands();
            // Next Part borrows the turns for one change.
            if (asParts_ && ! someoneWaits_ && std::none_of (tracks_.begin(), tracks_.end(), [] (const Track& t) { return t.pending == Pending::play; })) asParts_ = false;
            if (! std::exchange (soloed_, false)) turnRound (left, right, n, transport.bpm);

            for (int done = 0; done < n;)
            {
                const int m = std::min (n - done, kChunk);
                chunk (left + done, right + done, m);
                done += m;
            }
            now_ = clock_;
            publish();
        }
        busy_.store (false, std::memory_order_release);
    }

    static constexpr int64_t kStale = 500;       // ms
    bool begins (Action a, int track) const noexcept
    {
        if (a == Action::playAll || a == Action::startOver || a == Action::nextPart) return true;
        if (a != Action::main && a != Action::record && a != Action::overdub && a != Action::play) return false;
        return track < 0 || (tracks_[(size_t) track].state != State::recording && tracks_[(size_t) track].state != State::overdubbing);
    }

    void drainCommands() noexcept
    {
        uint32_t out = queueOut_.load (std::memory_order_relaxed);
        const uint32_t in = queueIn_.load (std::memory_order_acquire);
        const int64_t now = out != in ? milliseconds() : 0;
        for (; out != in; ++out)
        {
            const Command& c = queue_[out % kQueue];
            // Pressed while no audio was running: nothing starts by itself when it comes back.
            if (now - c.sent.load (std::memory_order_relaxed) > kStale && begins ((Action) c.action.load (std::memory_order_relaxed), c.track.load (std::memory_order_relaxed))) continue;
            command ((Action) c.action.load (std::memory_order_relaxed), c.track.load (std::memory_order_relaxed));
        }
        queueOut_.store (out, std::memory_order_release);
    }

    void chunk (float* left, float* right, int m) noexcept
    {
        for (int i = 0; i < m; ++i)
        {
            float* x = ring_.data() + (size_t) ((clock_ + i) & ringMask_) * 2;
            x[0] = std::isfinite (left[i]) ? left[i] : 0.0f;
            x[1] = std::isfinite (right[i]) ? right[i] : 0.0f;
        }
        for (int i = 0; i < m;)
        {
            // Up to the next beat of the Transport or of the count-in without one.
            now_ = clock_ + i;
            int64_t next = clock_ + m;
            if (someoneWaits_)
            {
                if (takeTurn()) continue;
                if (Track* const t = waitingPart(); t != nullptr) if (const Track* const before = clockFor (*t); before != nullptr) next = std::min (next, turnAt (*before));
            }
            if (playing_)
            {
                const int64_t line = blockClock_ + (int64_t) std::floor (((double) nextLine_ - blockPpq_ / set_.beatQuarters) * spb_ + 0.5);
                if (line <= now_) { onLine (nextLine_++); continue; }
                next = std::min (next, line);
            }
            else if (countTrack_ >= 0)
            {
                const int64_t beat = (int64_t) std::floor (countNext_ + 0.5);
                if (beat <= now_) { countAlone(); continue; }
                next = std::min (next, beat);
            }
            const int end = (int) (next - clock_);
            for (Track& t : tracks_) runTrack (t, i, end, left, right);
            runClick (left, right, i, end);
            i = end;
        }
        clock_ += m;
    }

    bool resting (const Track& t) const noexcept
    {
        if (t.running() || t.state == State::recording || t.state == State::armed || (t.length > 0 && t.bake < fadeFrames_)) return false;
        for (const Head& h : t.heads) if (h.on) return false;
        for (const Writer& w : t.writers) if (w.on) return false;
        return true;
    }

    void runTrack (Track& t, int from, int to, float* left, float* right) noexcept
    {
        if (resting (t)) return;
        for (int i = from; i < to; ++i)
        {
            now_ = clock_ + i;
            const float* x = input (now_);
            if (t.state == State::armed)
            {
                if (t.startAt >= 0) { if (now_ >= t.startAt) startRecording (t); }
                else if (t.waiting == Waiting::signal && std::max (std::abs (x[0]), std::abs (x[1])) > set_.threshold) startOnGrid (t, now_ - preRoll_);
            }
            if (t.state == State::recording)
            {
                if (t.target > 0 && t.recorded >= t.target) close (t); else record (t, x);
            }

            // Listen first, then write: the live input must not come back at once.
            float l = 0.0f, r = 0.0f;
            for (Head& h : t.heads)
            {
                if (! h.on) continue;
                if (h.phase > 0)
                {
                    float a, b;
                    read (t.tables[(size_t) h.table], h.pos, h.end, h.step, a, b);
                    const float g = fade_[(size_t) h.phase];
                    l += a * g;
                    r += b * g;
                }
                h.pos += h.step;
                if (h.pos >= h.end) h.pos -= h.end; else if (h.pos < 0) h.pos += h.end;
                if (h.direction > 0) { if (h.phase < fadeFrames_) ++h.phase; }
                else if (--h.phase <= 0) h.on = false;
            }
            if (t.length > 0 && t.bake < fadeFrames_) bakeFrame (t, x);
            for (Writer& w : t.writers) if (w.on) runWriter (t, w, now_);
            if (t.running()) advance (t);

            const float g = (float) (t.fade * t.fade);
            l *= g * (float) t.left.next();
            r *= g * (float) t.right.next();
            left[i] += l;
            right[i] += r;
            t.peak = std::max ({ t.peak, std::abs (l), std::abs (r) });
        }
    }

    void advance (Track& t) noexcept
    {
        if (t.fadeStep != 0.0)
        {
            t.fade += t.fadeStep;
            if (t.fade >= 1.0) { t.fade = 1.0; t.fadeStep = 0.0; }
            if (t.fade <= 0.0) { t.fade = t.fadeStep = 0.0; ++now_; halt (t); return; }
        }
        t.pos += t.step;
        const bool wraps = t.pos >= t.end() || t.pos < 0;
        if (wraps) { t.pos += t.pos < 0 ? t.end() : -t.end(); t.ended = true; ++t.passes; }
        ++now_;                          // what follows takes effect with the next sample
        // Past the loop point lies the crossfaded continuation of the end, so a one-shot
        // fades out over exactly what was played there.
        if (wraps && t.oneShot) { t.userStopped = true; halt (t); }
        else if (t.shuffling) runShuffle (t, false);
    }

    // === Reverse Solo ==============================================================
    static constexpr double kLongestSolo = 4.0;  // seconds
    void turnRound (float* left, float* right, int n, double bpm) noexcept
    {
        const bool on = solo_.load (std::memory_order_relaxed);
        if (std::isfinite (bpm) && bpm >= 1.0) soloLength_ = (int) std::lround (std::clamp (soloBeats_.load (std::memory_order_relaxed) * beatQuarters_.load (std::memory_order_relaxed) * 60.0 / bpm, 0.05, kLongestSolo) * fs_);
        backward_.length (soloLength_);
        const double up = 1.0 / (0.005 * fs_); const bool begins = on && ! soloWas_; soloWas_ = on;
        for (int i = 0; i < n; ++i)
        {
            const double x[2] { std::isfinite (left[i]) ? left[i] : 0.0, std::isfinite (right[i]) ? right[i] : 0.0 };
            backward_.step (tape_[0], tape_[1], begins && i == 0);
            // Only what is played from the press on: the first stretch gathers it.
            if (begins && i == 0) soloAge_ = 0; else if (soloAge_ < (1 << 28)) ++soloAge_;
            const auto turned = [&] (const delay::Line& t) { return backward_.since (t, soloAge_, 0.005 * fs_); };
            for (int c = 0; c < 2; ++c) tape_[c].write (x[c]);
            soloGain_ = on ? std::min (1.0, soloGain_ + up) : std::max (0.0, soloGain_ - up);
            if (soloGain_ <= 0.0) continue;
            const double g = soloGain_ * soloGain_ * (3.0 - 2.0 * soloGain_);
            left[i] = (float) ((1.0 - g) * x[0] + g * turned (tape_[0]));
            right[i] = (float) ((1.0 - g) * x[1] + g * turned (tape_[1]));
        }
    }
    void solo (float* left, float* right, int n, const Transport& transport) noexcept
    {
        if (n <= 0 || busy_.exchange (true, std::memory_order_acquire)) return;
        if (ready_) { turnRound (left, right, n, transport.bpm); soloed_ = true; }
        busy_.store (false, std::memory_order_release);
    }

    void runClick (float* left, float* right, int from, int to) noexcept
    {
        for (int i = from; i < to && clickAge_ >= 0; ++i)
        {
            const double t = clickAge_ / fs_;
            const float y = set_.click * (float) (std::sin (2.0 * dsp::kPi * clickHz_ * t) * std::exp (-t / 0.012));
            left[i] += y;
            right[i] += y;
            if (++clickAge_ > (int) (0.1 * fs_)) clickAge_ = -1;
        }
    }

    void stopEverything() noexcept
    {
        queueOut_.store (queueIn_.load (std::memory_order_acquire), std::memory_order_release);
        countTrack_ = clickAge_ = -1;
        startOver_ = false;
        callOff();
        for (auto& t : tape_) t.clear();
        backward_.clear(); soloGain_ = 0.0; soloWas_ = false;
        for (Track& t : tracks_)
        {
            if (t.state == State::recording) finishRecording (t, After::stop);
            if (t.state == State::armed) forget (t);
            if (t.length > 0 && t.bake < fadeFrames_) finishBake (t);
            halt (t);
            for (Head& h : t.heads) h.on = false;
            for (Writer& w : t.writers) { if (w.on) finishBin (t, w); w.on = false; }
            if (t.spare == Spare::dying) dropSpare (t);
            t.left.snap (t.wantLeft);
            t.right.snap (t.wantRight);
        }
        std::fill (ring_.begin(), ring_.end(), 0.0f);
        playing_ = locked_ = false;
        publish();
    }

    // When no more input will come, the loop point fades from silence.
    void finishBake (Track& t) noexcept
    {
        const float silence[2] {};
        while (t.bake < fadeFrames_) bakeFrame (t, silence);
    }

    void publish() noexcept
    {
        constexpr auto relaxed = std::memory_order_relaxed;
        for (size_t i = 0; i < kTracks; ++i)
        {
            const Track& t = tracks_[i];
            Shared& s = shared_[i];
            const bool recording = t.state == State::recording;
            const Waiting waiting = t.turn != Pending::none ? Waiting::turn : t.pending != Pending::none || (startOver_ && t.running() && t.inStep) ? Waiting::grid : t.waiting;
            int playhead = (int) (t.pos / kUnits);
            for (const Head& h : t.heads) if (h.on && h.direction > 0) playhead = (int) (h.pos / kUnits);
            s.state.store ((int) t.state, relaxed);
            s.waiting.store ((int) waiting, relaxed);
            s.beatsLeft.store (countTrack_ != (int) i ? 0 : std::min (set_.countInBeats, (playing_ ? (int) (countTarget_ - nextLine_) : countLeft_) + 1), relaxed);
            s.position.store (recording ? t.recorded : (t.length > 0 ? (int) (t.pos / kUnits) : 0), relaxed);
            s.playhead.store (recording ? t.recorded : (t.length > 0 ? playhead : 0), relaxed);
            s.shown.store (t.cur, relaxed);
            s.length.store (recording ? t.recorded : t.length, relaxed);
            s.canUndo.store (t.spare == Spare::undo, relaxed);
            s.canRedo.store (t.spare == Spare::redo, relaxed);
            s.reversed.store (t.step < 0, relaxed);
            s.speedNow.store (std::abs (t.step) < kUnits ? 0 : (std::abs (t.step) > kUnits ? 2 : 1), relaxed);
            s.shuffling.store (t.shuffling, relaxed);
            s.fading.store (t.fading, relaxed);
            s.inStep.store (t.inStep, relaxed);
            s.memoryFull.store (t.memoryFull, relaxed);
            s.peak.store (t.peak, relaxed);
        }
        bool onGrid = playing_ && (startOver_ || countTrack_ >= 0);
        for (const Track& t : tracks_)
            onGrid = onGrid || t.pending != Pending::none || (t.state == State::armed && t.waiting == Waiting::grid) || (t.state == State::recording && t.hasPpq)
                  || (locked_ && t.running() && t.inStep && ! t.oneShot);
        shownOnGrid_.store (onGrid, relaxed);
        bool records = false;
        for (const Track& t : tracks_)
        {
            records = records || t.state == State::recording || (t.length > 0 && t.bake < fadeFrames_);
            for (const Writer& w : t.writers) records = records || w.on;
        }
        shownRecords_.store (records, relaxed);
        shownExact_.store (masterExact_, relaxed);
        shownQuarters_.store (masterQuarters_, relaxed);
        shownLocked_.store (locked_, relaxed);
        freePages_.store (pool_.available() + (int) trashCount_, relaxed);
    }

    // === files: audio thread side ==================================================
    void serve (bool alone) noexcept
    {
        if (stage_.load (std::memory_order_acquire) != posted) return;
        Request& q = request_;
        Track& t = tracks_[(size_t) q.track];
        switch (q.kind)
        {
            case Request::Kind::pin:
                q.length = t.length;
                q.count = 0;
                if (t.length == 0) break;
                if (t.bake < fadeFrames_) { if (! alone) return; finishBake (t); }  // done in a moment
                q.count = t.table().count;
                std::memcpy (q.pages.data(), t.table().pages.data(), sizeof (uint32_t) * (size_t) q.count);
                for (int i = 0; i < q.count; ++i) if (q.pages[(size_t) i] != kSilentPage) ++users_[q.pages[(size_t) i]];
                q.exact = t.exact;
                q.quarters = t.inStep && masterExact_ > 0.0 ? masterQuarters_ * t.exact / masterExact_ : 0.0;
                q.phase = t.inStep ? t.offset : 0.0;
                q.inStep = t.inStep;
                note (Event::Kind::saved, q.track, q.track, barNow(), t.passes);
                break;
            case Request::Kind::unpin:
                for (int i = 0; i < q.count; ++i) unuse (q.pages[(size_t) i]);
                break;
            case Request::Kind::load:    adopt (t, q); break;
            case Request::Kind::reclaim: for (int i = 0; i < 2048 && trashCount_ > 0; ++i) pool_.release (trash_[--trashCount_]); break;
        }
        freePages_.store (pool_.available() + (int) trashCount_, std::memory_order_relaxed);
        stage_.store (served, std::memory_order_release);
    }

    void adopt (Track& t, Request& q) noexcept
    {
        forget (t);
        Table& table = t.table();
        std::swap (table.pages, q.pages);        // both have the full size: nothing is allocated
        table.count = std::exchange (q.count, 0);
        for (int i = 0; i < table.count; ++i) users_[table.pages[(size_t) i]] = 1;
        for (int i = 0; i < kBins; ++i) table.peaks.setBin (i, q.bins[(size_t) i]);
        table.peaks.setBinFrames (q.binFrames);

        t.length = q.length;
        t.exact = q.exact;
        t.offset = 0.0;
        t.state = State::stopped;
        if (q.restore)
        {
            t.inStep = q.inStep;
            t.offset = q.phase;
        }
        else if (masterExact_ <= 0.0)
        {
            masterExact_ = t.exact;
            masterQuarters_ = q.quarters;
            masterStart_ = (double) clock_;
            t.inStep = true;
            t.offset = wrapped (q.phase, t.exact);
            if (playing_ && set_.follow != Follow::off) anchorHere();
        }
        else
        {
            const double ratio = t.length >= masterExact_ * 0.75 ? std::round (t.length / masterExact_) : 1.0 / std::round (masterExact_ / t.length);
            t.inStep = std::abs (masterExact_ * ratio - t.length) <= 0.001 * fs_;
            if (t.inStep) { t.exact = masterExact_ * ratio; t.offset = wrapped (q.phase, t.exact); }
        }
        publish();
    }

    // === files: file thread side ===================================================
    // Waits until the audio thread has dealt with request_. When no audio is running,
    // this thread does it itself.
    void submit()
    {
        // The longest block is far shorter than this. Once audio was found to be off, there
        // is no need to wait that long again until it has come back.
        const bool stillQuiet = quiet_ && blocks_.load (std::memory_order_relaxed) == quietSince_;
        const auto patience = std::chrono::steady_clock::now() + std::chrono::milliseconds (stillQuiet ? 0 : 250);
        stage_.store (posted, std::memory_order_release);
        while (stage_.load (std::memory_order_acquire) != served)
        {
            if (std::chrono::steady_clock::now() >= patience && ! busy_.exchange (true, std::memory_order_acquire))
            {
                now_ = clock_;
                serve (true);
                quiet_ = true;
                quietSince_ = blocks_.load (std::memory_order_relaxed);
                busy_.store (false, std::memory_order_release);
                continue;
            }
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
        stage_.store (quiet, std::memory_order_release);
    }

    // Cuts audio into pages for request_. `alone`: the caller holds busy_.
    bool fillRequest (const std::vector<float>& audio, int frames, bool alone)
    {
        Request& q = request_;
        const int count = (frames + kPageFrames - 1) >> kPageBits;
        std::fill (q.pages.begin(), q.pages.end(), kNoPage);
        q.count = 0;
        for (int attempts = 0; q.count < count;)
        {
            const uint32_t page = pool_.acquire();
            if (page == kNoPage)
            {
                // Pages of a track that was just cleared may still be on their way back.
                if (alone || ++attempts > 16)
                {
                    while (q.count > 0) pool_.release (q.pages[(size_t) --q.count]);
                    return false;
                }
                q.kind = Request::Kind::reclaim;
                const int kept = q.count;
                submit();
                q.count = kept;
                continue;
            }
            const size_t from = (size_t) q.count * kPageFloats, size = std::min (kPageFloats, (size_t) frames * 2 - from);
            std::memcpy (pool_.data (page), audio.data() + from, size * sizeof (float));
            std::fill (pool_.data (page) + size, pool_.data (page) + kPageFloats, 0.0f);
            q.pages[(size_t) q.count++] = page;
        }

        q.binFrames = kFirstBinFrames;
        while ((frames - 1) / q.binFrames >= kBins) q.binFrames *= 2;
        std::fill (q.bins.begin(), q.bins.end(), 0.0f);
        for (int i = 0; i < frames; ++i)
        {
            float& bin = q.bins[(size_t) (i / q.binFrames)];
            bin = std::max ({ bin, std::abs (audio[(size_t) i * 2]), std::abs (audio[(size_t) i * 2 + 1]) });
        }
        q.kind = Request::Kind::load;
        q.length = frames;
        return true;
    }

    bool save (int track, const std::string& path, std::string& error)
    {
        const std::lock_guard lock (files_);
        if (! ready_) { error = "The looper is not running yet."; return false; }
        Request& q = request_;
        q.kind = Request::Kind::pin;
        q.track = track;
        submit();
        if (q.length == 0) { error = "Track " + std::to_string (track + 1) + " has no loop to save."; return false; }
        struct Unpin { Impl& impl; ~Unpin() { impl.request_.kind = Request::Kind::unpin; impl.submit(); } } unpin { *this };

        // Written next to the target first, so that a full disk cannot ruin an older file.
        std::error_code code;
        const auto target = pathFrom (path);
        auto partial = target;
        partial += ".part";
        bool ok = false;
        {
            std::ofstream out (partial, std::ios::binary | std::ios::trunc);
            if (! out) { error = "The file cannot be created."; return false; }
            const std::string header = wavHeader (q.length, fs_, q.exact, q.quarters, q.phase);
            out.write (header.data(), (std::streamsize) header.size());
            for (int i = 0; i < q.count && out; ++i)
            {
                const int frames = std::min (kPageFrames, q.length - i * kPageFrames);
                out.write (reinterpret_cast<const char*> (pool_.data (q.pages[(size_t) i])), (std::streamsize) frames * 8);
            }
            out.close();
            ok = ! out.fail();
        }
        if (ok) { std::filesystem::rename (partial, target, code); ok = ! code; }
        if (! ok) { std::filesystem::remove (partial, code); error = "The file could not be written completely."; }
        return ok;
    }

    bool load (int track, const std::string& path, std::string& error, const std::function<bool()>& wanted)
    {
        const std::lock_guard lock (files_);
        if (! ready_) { error = "The looper is not running yet."; return false; }
        LoopFile file;
        if (! readWav (path, fs_, kMaxTrackSeconds, file, error)) return false;
        const int frames = (int) std::min<int64_t> (file.frames, maxFrames_);
        if (! fillRequest (file.audio, frames, false)) { error = "There is not enough looper memory left for this file."; return false; }

        Request& q = request_;
        if (wanted && ! wanted())
        {
            while (q.count > 0) pool_.release (q.pages[(size_t) --q.count]);
            return false;
        }
        q.track = track;
        q.restore = false;
        q.quarters = file.quarters;
        q.phase = file.phase;
        q.exact = file.exact;
        submit();
        return true;
    }

    // === prepare ===================================================================
    void warmUp() noexcept { if (pool_.size() > 0) pool_.makeReady ((int) (kReadySeconds * fs_ / kPageFrames)); }

    // Waits for the audio thread to leave process().
    struct Hold
    {
        explicit Hold (std::atomic<bool>& flag) : flag_ (flag) { while (flag_.exchange (true, std::memory_order_acquire)) std::this_thread::yield(); }
        ~Hold() { flag_.store (false, std::memory_order_release); }
        std::atomic<bool>& flag_;
    };

    void prepare (double sampleRate, double poolSeconds)
    {
        const std::lock_guard lock (files_);
        const Hold hold (busy_);
        if (ready_ && sampleRate == fs_ && poolSeconds == poolSeconds_) return;
        poolSeconds_ = poolSeconds;

        // Keep what was recorded, converted to the new rate.
        struct Kept { std::vector<float> audio; int length; double exact, offset; bool inStep; };
        std::array<Kept, kTracks> kept {};
        const double ratio = sampleRate / fs_, exact = masterExact_ * ratio, quarters = masterQuarters_;
        if (ready_)
        {
            stopEverything();
            for (size_t i = 0; i < kTracks; ++i)
            {
                Track& t = tracks_[i];
                if (t.length == 0) continue;
                std::vector<float> audio ((size_t) t.length * 2);
                for (int f = 0; f < t.length; ++f) std::memcpy (audio.data() + (size_t) f * 2, frameAt (t.table(), f), 2 * sizeof (float));
                const int length = std::clamp ((int) std::lround (t.exact * ratio), 1, (int) (kMaxTrackSeconds * sampleRate));
                kept[i] = { resampleLoop (audio, t.length, length), length, t.exact * ratio, t.offset * ratio, t.inStep };
            }
            for (Track& t : tracks_) forget (t);
        }

        ready_ = false;
        fs_ = sampleRate;
        maxFrames_ = (int) (kMaxTrackSeconds * fs_);
        minFrames_ = (int) std::lround (kMinLoopSeconds * fs_);
        fadeFrames_ = std::max (16, (int) std::lround (kCrossfadeSeconds * fs_));
        graceFrames_ = (int) (0.12 * fs_);
        preRoll_ = (int) (0.005 * fs_);

        const size_t tablePages = (size_t) (maxFrames_ >> kPageBits) + 2;
        // Full tracks, the silent page, and some room for what is played on after an end.
        const size_t wanted = (size_t) std::clamp (poolSeconds * fs_ / kPageFrames, 0.0, (double) (tablePages * kTracks)) + 65;
        const size_t pages = pool_.allocate (wanted);
        users_.assign (pages, 0);
        trash_.assign (pages, 0);
        trashCount_ = 0;
        fade_.resize ((size_t) fadeFrames_ + 1);
        for (size_t i = 0; i < fade_.size(); ++i) fade_[i] = (float) (0.5 - 0.5 * std::cos (dsp::kPi * (double) i / fadeFrames_));
        fade_.back() = 1.0f;
        size_t ring = 1024;
        while (ring < (size_t) (0.15 * fs_) + 2 * kChunk + Kernels::kMaxTaps) ring *= 2;
        ring_.assign (ring * 2, 0.0f);
        ringMask_ = (int64_t) ring - 1;
        for (auto& t : tape_) t.prepare (delay::Backward::reach (kLongestSolo * fs_, fs_) + 64.0);
        backward_.prepare (fs_);
        soloGain_ = 0.0; soloWas_ = false;

        request_.pages.assign (tablePages, kNoPage);
        request_.bins.assign (kBins, 0.0f);
        request_.count = 0;
        for (Track& t : tracks_)
        {
            for (Table& table : t.tables) { table.pages.assign (tablePages, kNoPage); table.count = 0; table.peaks.clear(); }
            t.left.prepare (fs_, 8.0);
            t.right.prepare (fs_, 8.0);
            t.bake = fadeFrames_;
        }
        readSettings();
        for (Track& t : tracks_) { t.left.snap (t.wantLeft); t.right.snap (t.wantRight); }
        clock_ = now_ = 0;
        playing_ = locked_ = false;
        clickAge_ = countTrack_ = -1;

        for (size_t i = 0; i < kTracks; ++i)
        {
            Kept& k = kept[i];
            if (k.length == 0 || ! fillRequest (k.audio, k.length, true)) continue;
            masterExact_ = exact;                // before adopt(), which would make its own
            masterQuarters_ = quarters;
            request_.track = (int) i;
            request_.restore = true;
            request_.exact = k.exact;
            request_.phase = k.offset;
            request_.inStep = k.inStep;
            adopt (tracks_[i], request_);
            masterExact_ = exact;                // forget() clears it for the first one
            masterQuarters_ = quarters;
        }
        warmUp();
        shownRate_.store (fs_, std::memory_order_relaxed);
        poolPages_.store ((int) pool_.size() - 1, std::memory_order_relaxed);
        ready_ = true;
        publish();
    }

    // === control thread =============================================================
    void sendGains (int track) noexcept
    {
        const TrackSettings& s = trackSettings_[(size_t) track];
        const float gain = s.mute ? 0.0f : gainFromDb (s.levelDb) * gainFromDb (settings_.levelDb);
        const auto side = [&s] (float towards) { return (float) std::max (0.0, std::cos (0.5 * dsp::kPi * std::max (0.0f, towards * s.pan))); };
        const float l = side (1.0f), r = side (-1.0f);
        shared_[(size_t) track].left.store (s.pan >= 1.0f ? 0.0f : gain * l, std::memory_order_relaxed);
        shared_[(size_t) track].right.store (s.pan <= -1.0f ? 0.0f : gain * r, std::memory_order_relaxed);
    }

    bool push (Action a, int track) noexcept
    {
        const uint32_t in = queueIn_.load (std::memory_order_relaxed);
        if (in - queueOut_.load (std::memory_order_acquire) >= kQueue) return false;
        queue_[in % kQueue].action.store ((int) a, std::memory_order_relaxed);
        queue_[in % kQueue].track.store (track, std::memory_order_relaxed);
        queue_[in % kQueue].sent.store (milliseconds(), std::memory_order_relaxed);
        queueIn_.store (in + 1, std::memory_order_release);
        return true;
    }
};

Looper::Looper() : impl_ (std::make_unique<Impl>()) { for (int i = 0; i < kTracks; ++i) setTrack (i, {}); setSettings ({}); }
Looper::~Looper() = default;

void Looper::prepare (double sampleRate, int, double poolSeconds) { impl_->prepare (sampleRate, poolSeconds); }

void Looper::prepareLater (double sampleRate, int maxBlock, double poolSeconds)
{
    {
        const std::lock_guard lock (impl_->waking_);
        if (impl_->later_.load() || ! hasMemory())
        {
            impl_->laterRate_ = sampleRate;
            impl_->laterSeconds_.store (poolSeconds);
            impl_->later_.store (true);
            return;
        }
    }
    prepare (sampleRate, maxBlock, poolSeconds);
}

bool Looper::wake() noexcept
{
    if (! impl_->later_.load (std::memory_order_acquire)) return hasMemory();
    try
    {
        const std::lock_guard lock (impl_->waking_);
        if (! impl_->later_.load()) return hasMemory();
        impl_->prepare (impl_->laterRate_, impl_->laterSeconds_.load());
        impl_->later_.store (false, std::memory_order_release);
        return true;
    }
    catch (const std::exception&) { return false; }
}

bool Looper::hasMemory() const noexcept { return impl_->poolPages_.load (std::memory_order_relaxed) > 0; }

void Looper::process (float* left, float* right, int n, const Transport& transport) noexcept { impl_->process (left, right, n, transport); }
void Looper::solo (float* left, float* right, int n, const Transport& transport) noexcept { impl_->solo (left, right, n, transport); }

void Looper::reset() noexcept
{
    // Never waits: when the audio thread is at work, it does this itself in its next block.
    impl_->resetWanted_.store (true, std::memory_order_release);
    if (impl_->busy_.exchange (true, std::memory_order_acquire)) return;
    if (impl_->ready_ && impl_->resetWanted_.exchange (false, std::memory_order_acquire)) { impl_->now_ = impl_->clock_; impl_->stopEverything(); }
    impl_->busy_.store (false, std::memory_order_release);
}

void Looper::idle() noexcept { if (hasMemory()) impl_->warmUp(); }

bool Looper::perform (Action a, int track) noexcept
{
    if (a == Action::selectNext) { selectTrack ((selectedTrack() + 1) % kTracks); return true; }
    if (a == Action::reverseSolo) { if (! wake()) return false; Settings s = impl_->settings_; s.reverseSolo = ! s.reverseSolo; setSettings (s); return true; }
    if (impl_->later_.load (std::memory_order_acquire))
    {
        // Every track is empty. Only a recording changes that, and only it needs memory.
        const bool records = a == Action::main || a == Action::record || a == Action::overdub;
        const bool toggles = a >= Action::mute && a <= Action::shuffle;
        if (records) { if (! wake()) return false; }
        else if (! toggles) return (int) a >= 0 && a < Action::count;
    }
    if (a == Action::playAll || a == Action::stopAll || a == Action::clearAll || a == Action::startOver || a == Action::nextPart) { const bool sent = impl_->push (a, -1); idle(); return sent; }
    if (track < 0 || track >= kTracks) track = selectedTrack();

    TrackSettings s = impl_->trackSettings_[(size_t) track];
    switch (a)
    {
        case Action::mute:        s.mute = ! s.mute; break;
        case Action::reverse:     s.reverse = ! s.reverse; break;
        case Action::halfSpeed:   s.speed = s.speed == Speed::half ? Speed::normal : Speed::half; break;
        case Action::doubleSpeed: s.speed = s.speed == Speed::twice ? Speed::normal : Speed::twice; break;
        case Action::oneShot:     s.oneShot = ! s.oneShot; break;
        case Action::shuffle:     s.shuffle.on = ! s.shuffle.on; break;
        default:
        {
            if ((int) a < 0 || a >= Action::count) return false;
            const bool sent = impl_->push (a, track);
            idle();                      // after the command, which must not wait for it
            return sent;
        }
    }
    setTrack (track, s);
    return true;
}

bool Looper::performCommand (int command) noexcept
{
    if (command < 0 || command >= kNumCommands) return false;
    return perform ((Action) (command / (kTracks + 1)), command % (kTracks + 1) - 1);
}

bool Looper::holdCommand (int command, bool down) noexcept
{
    if (command < 0 || command >= kNumCommands) return false;
    if ((Action) (command / (kTracks + 1)) == Action::reverseSolo) { if (settings().reverseSolo != down) return perform (Action::reverseSolo); return true; }
    return ! down || performCommand (command);
}

std::string Looper::commandName (int command)
{
    if (command < 0 || command >= kNumCommands) return {};
    const Action a = (Action) (command / (kTracks + 1));
    const int track = command % (kTracks + 1);
    const std::string name = kActionNames[(int) a];
    const bool forAll = a >= Action::playAll;
    return track == 0 ? name : (forAll ? std::string() : name + " " + std::to_string (track));
}

void Looper::selectTrack (int track) noexcept { impl_->selected_.store (std::clamp (track, 0, kTracks - 1), std::memory_order_relaxed); }
int Looper::selectedTrack() const noexcept    { return impl_->selected_.load (std::memory_order_relaxed); }

void Looper::setTrack (int track, const TrackSettings& wanted) noexcept
{
    if (track < 0 || track >= kTracks) return;
    constexpr auto relaxed = std::memory_order_relaxed;
    // Written so that a NaN from a damaged preset ends up at the lower limit.
    const auto limit = [] (float v, float lo, float hi) { return v > lo ? std::min (v, hi) : lo; };
    TrackSettings s = wanted;
    s.levelDb = limit (s.levelDb, kSilentDb, 12.0f);
    s.pan = std::isfinite (s.pan) ? std::clamp (s.pan, -1.0f, 1.0f) : 0.0f;
    s.decay = limit (s.decay, 0.0f, 1.0f);
    s.fadeInSeconds = limit (s.fadeInSeconds, 0.0f, 60.0f);
    s.fadeOutSeconds = limit (s.fadeOutSeconds, 0.0f, 60.0f);
    s.multiply = std::clamp (s.multiply, 1, 64);
    s.divide = std::clamp (s.divide, 1, 64);
    s.shuffle.slices = std::clamp (s.shuffle.slices, 2, kMaxSlices);
    s.shuffle.reverse = limit (s.shuffle.reverse, 0.0f, 1.0f);
    s.shuffle.octave = limit (s.shuffle.octave, 0.0f, 1.0f);
    s.shuffle.repeat = limit (s.shuffle.repeat, 0.0f, 1.0f);
    impl_->trackSettings_[(size_t) track] = s;

    auto& a = impl_->shared_[(size_t) track];
    impl_->sendGains (track);
    a.decay.store (s.decay, relaxed);
    a.fadeIn.store (s.fadeInSeconds, relaxed);
    a.fadeOut.store (s.fadeOutSeconds, relaxed);
    a.reverse.store (s.reverse, relaxed);
    a.oneShot.store (s.oneShot, relaxed);
    a.speed.store ((int) s.speed, relaxed);
    a.lengthRule.store ((int) s.length, relaxed);
    a.multiply.store (s.multiply, relaxed);
    a.divide.store (s.divide, relaxed);
    a.shuffleOn.store (s.shuffle.on, relaxed);
    a.keepOrder.store (s.shuffle.keepOrder, relaxed);
    a.slices.store (s.shuffle.slices, relaxed);
    a.sliceReverse.store (s.shuffle.reverse, relaxed);
    a.sliceOctave.store (s.shuffle.octave, relaxed);
    a.sliceRepeat.store (s.shuffle.repeat, relaxed);
}

const Looper::TrackSettings& Looper::track (int track) const noexcept { return impl_->trackSettings_[(size_t) std::clamp (track, 0, kTracks - 1)]; }

void Looper::setSettings (const Settings& wanted) noexcept
{
    constexpr auto relaxed = std::memory_order_relaxed;
    const auto limit = [] (auto v, auto lo, auto hi) { return v > lo ? std::min (v, hi) : lo; };
    Settings s = wanted;
    s.levelDb = limit (s.levelDb, kSilentDb, 12.0f);
    s.beatQuarters = limit (s.beatQuarters, 0.125, 4.0);
    s.beatsPerBar = std::clamp (s.beatsPerBar, 1, 32);
    s.countInBeats = std::clamp (s.countInBeats, 0, 16);
    s.clickDb = limit (s.clickDb, kSilentDb, 0.0f);
    s.thresholdDb = limit (s.thresholdDb, -80.0f, 0.0f);
    s.latencySamples = std::clamp (s.latencySamples, 0, 96000);
    s.soloBeats = limit (s.soloBeats, 0.25, 8.0);
    impl_->settings_ = s;

    for (int i = 0; i < kTracks; ++i) impl_->sendGains (i);
    impl_->quantise_.store ((int) s.quantise, relaxed);
    impl_->beatQuarters_.store (s.beatQuarters, relaxed);
    impl_->beatsPerBar_.store (s.beatsPerBar, relaxed);
    impl_->follow_.store ((int) s.follow, relaxed);
    impl_->overdubAfterRecord_.store (s.overdubAfterRecord, relaxed);
    impl_->countInBeats_.store (s.countInBeats, relaxed);
    impl_->click_.store (gainFromDb (s.clickDb), relaxed);
    impl_->autoStart_.store (s.autoStart, relaxed);
    impl_->threshold_.store ((float) dsp::dbToGain (s.thresholdDb), relaxed);
    impl_->latency_.store (s.latencySamples, relaxed);
    impl_->position_.store ((int) s.position, relaxed);
    impl_->turns_.store ((int) s.turns, relaxed);
    impl_->changeAt_.store ((int) s.changeAt, relaxed);
    impl_->solo_.store (s.reverseSolo, relaxed);
    impl_->soloBeats_.store (s.soloBeats, relaxed);
}

const Looper::Settings& Looper::settings() const noexcept { return impl_->settings_; }
Looper::Position Looper::position() const noexcept        { return (Position) impl_->position_.load (std::memory_order_relaxed); }

Looper::TrackStatus Looper::status (int track) const noexcept
{
    TrackStatus out;
    if (track < 0 || track >= kTracks) return out;
    constexpr auto relaxed = std::memory_order_relaxed;
    const auto& s = impl_->shared_[(size_t) track];
    out.state = (State) s.state.load (relaxed);
    out.waiting = (Waiting) s.waiting.load (relaxed);
    out.beatsLeft = s.beatsLeft.load (relaxed);
    out.position = s.position.load (relaxed);
    out.playhead = s.playhead.load (relaxed);
    out.length = s.length.load (relaxed);
    out.canUndo = s.canUndo.load (relaxed);
    out.canRedo = s.canRedo.load (relaxed);
    out.reverse = s.reversed.load (relaxed);
    out.speed = (Speed) s.speedNow.load (relaxed);
    out.shuffling = s.shuffling.load (relaxed);
    out.fading = s.fading.load (relaxed);
    out.inStep = s.inStep.load (relaxed);
    out.memoryFull = s.memoryFull.load (relaxed);
    out.peak = s.peak.load (relaxed);
    return out;
}

bool Looper::overview (int track, float* out, int points) const noexcept
{
    std::fill (out, out + std::max (points, 0), 0.0f);
    if (track < 0 || track >= kTracks) return false;
    const auto& s = impl_->shared_[(size_t) track];
    const int64_t length = s.length.load (std::memory_order_relaxed);
    if (length <= 0) return false;
    const Peaks& peaks = impl_->tracks_[(size_t) track].tables[(size_t) s.shown.load (std::memory_order_relaxed)].peaks;
    const int64_t size = peaks.binFrames();
    for (int64_t i = 0; i < points; ++i)
    {
        const int64_t from = i * length / points / size, to = std::max (from + 1, ((i + 1) * length / points + size - 1) / size);
        for (int64_t b = from; b < std::min<int64_t> (to, kBins); ++b) out[i] = std::max (out[i], peaks.bin ((int) b));
    }
    return true;
}

Looper::MasterStatus Looper::master() const noexcept
{
    constexpr auto relaxed = std::memory_order_relaxed;
    return { (int) std::lround (impl_->shownExact_.load (relaxed)), impl_->shownQuarters_.load (relaxed), impl_->shownLocked_.load (relaxed) };
}

uint32_t Looper::eventCount() const noexcept { return impl_->eventCount_.load (std::memory_order_acquire); }
int Looper::events (Event* out, int most) const noexcept
{
    constexpr auto relaxed = std::memory_order_relaxed;
    const uint32_t count = eventCount(); const int n = (int) std::min<uint32_t> (count, (uint32_t) std::clamp (most, 0, kEvents));
    for (int i = 0; i < n; ++i)
    {
        const auto& s = impl_->events_[(count - 1 - (uint32_t) i) % impl_->events_.size()];
        out[i] = { (Event::Kind) s.kind.load (relaxed), s.from.load (relaxed), s.to.load (relaxed), s.asked.load (relaxed), s.bar.load (relaxed), s.passes.load (relaxed), s.frame.load (relaxed) };
    }
    // What was written over meanwhile are the oldest ones, and there is room for as many again before one of these is reached.
    std::atomic_thread_fence (std::memory_order_acquire);
    return eventCount() - count > (uint32_t) kEvents ? 0 : n;
}

bool Looper::onGrid() const noexcept       { return impl_->shownOnGrid_.load (std::memory_order_relaxed); }
bool Looper::recordsInput() const noexcept { return impl_->shownRecords_.load (std::memory_order_relaxed); }

double Looper::tempoForLoop() const noexcept
{
    constexpr auto relaxed = std::memory_order_relaxed;
    const double exact = impl_->shownExact_.load (relaxed), quarters = impl_->shownQuarters_.load (relaxed), fs = impl_->shownRate_.load (relaxed);
    if (exact <= 0.0 || fs <= 0.0) return 0.0;
    if (quarters > 0.0) return quarters * 60.0 * fs / exact;
    double bpm = impl_->beatQuarters_.load (relaxed) * impl_->beatsPerBar_.load (relaxed) * 60.0 * fs / exact;
    while (bpm < 80.0) bpm *= 2.0;
    while (bpm >= 160.0) bpm *= 0.5;
    return bpm;
}

double Looper::freeSeconds() const noexcept
{
    if (impl_->later_.load (std::memory_order_relaxed)) return impl_->laterSeconds_.load (std::memory_order_relaxed);
    const double fs = impl_->shownRate_.load (std::memory_order_relaxed);
    return fs > 0.0 ? impl_->freePages_.load (std::memory_order_relaxed) * (double) kPageFrames / fs : 0.0;
}

double Looper::poolSeconds() const noexcept
{
    if (impl_->later_.load (std::memory_order_relaxed)) return impl_->laterSeconds_.load (std::memory_order_relaxed);
    const double fs = impl_->shownRate_.load (std::memory_order_relaxed);
    return fs > 0.0 ? (double) impl_->poolPages_.load (std::memory_order_relaxed) * kPageFrames / fs : 0.0;
}

bool Looper::saveTrack (int track, const std::string& path, std::string& error)
{
    if (track < 0 || track >= kTracks) { error = "There is no such track."; return false; }
    try { return impl_->save (track, path, error); }
    catch (const std::exception&) { error = "The file could not be saved."; return false; }
}

bool Looper::loadTrack (int track, const std::string& path, std::string& error, const std::function<bool()>& wanted)
{
    if (track < 0 || track >= kTracks) { error = "There is no such track."; return false; }
    if (impl_->later_.load (std::memory_order_acquire) && ! wake()) { error = "There is not enough memory for the looper."; return false; }
    try { return impl_->load (track, path, error, wanted); }
    catch (const std::exception&) { error = "The file could not be loaded."; return false; }
}
} // namespace mr
