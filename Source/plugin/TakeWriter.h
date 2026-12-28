#pragma once
// One recording on its way to the disk: the audio thread fills a ring, a thread of its own empties it.
#include <juce_audio_utils/juce_audio_utils.h>

#include "Resample.h"

// After one failed write a FileOutputStream takes nothing more but zeros, and those the writer puts over the
// header of the file: on a full disk the whole recording would be lost. So the file is opened afresh, and the
// header can be written, because it needs no more room. No buffer: what the writer has counted is in the file.
struct Disk final : juce::OutputStream
{
    explicit Disk (const juce::File& f) : file (f), out (std::make_unique<juce::FileOutputStream> (f, 16)) {}
    bool write (const void* data, size_t n) override
    {
        const bool grows = room.load() >= 0 && out->getPosition() + (juce::int64) n > file.getSize(); if (grows && room.fetch_sub ((juce::int64) n) < (juce::int64) n) { room.store (0); return false; }
        if (out->write (data, n)) return true; out = std::make_unique<juce::FileOutputStream> (file, 16); return false;
    }
    void flush() override { out->flush(); }
    bool setPosition (juce::int64 at) override { return out->setPosition (at); }
    juce::int64 getPosition() override { return out->getPosition(); }
    const juce::File file; std::unique_ptr<juce::FileOutputStream> out;

    // For tests: a disk that takes only so many bytes more. Below 0 it is the real one.
    static inline std::atomic<juce::int64> room { -1 };
    static juce::int64 free (const juce::File& f) { const auto r = room.load(); return r >= 0 ? r : f.getBytesFreeOnVolume(); }
    // A text, beside its file first and then in its place. False: the one before stays.
    static bool text (const juce::File& f, const juce::String& s)
    {
        juce::TemporaryFile t (f); { Disk d (t.getFile()); if (d.out->failedToOpen() || ! d.write (s.toRawUTF8(), s.getNumBytesAsUTF8())) return false; } return t.overwriteTargetFileWithTemporary();
    }
};

struct TakeWriter : juce::Thread
{
    TakeWriter (std::unique_ptr<juce::AudioFormatWriter> w, int frames) : Thread ("Recorder"), writer (std::move (w)), fifo (frames), left ((size_t) frames), right ((size_t) frames) {}
    ~TakeWriter() override { stopThread (20000); }
    // 24 bit, two sides. nullptr: the disk does not take it. fileRate: when the file is to have another rate than the sound that comes in.
    static std::unique_ptr<TakeWriter> create (const juce::File& file, double rate, double fileRate = 0.0, const std::map<juce::String, juce::String>& notes = {})
    {
        auto disk = std::make_unique<Disk> (file); if (disk->out->failedToOpen()) return nullptr; std::unique_ptr<juce::OutputStream> stream (std::move (disk)); if (fileRate <= 0.0) fileRate = rate;
        auto w = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (fileRate).withNumChannels (2).withBitsPerSample (24).withMetadataValues ({ notes.begin(), notes.end() })); if (w == nullptr) return nullptr;
        auto t = std::make_unique<TakeWriter> (std::move (w), juce::nextPowerOfTwo ((int) (rate * 8.0))); if (juce::roundToInt (rate) != juce::roundToInt (fileRate)) t->change = std::make_unique<RateStream> (juce::roundToInt (rate), juce::roundToInt (fileRate)); if (! t->startThread (juce::Thread::Priority::high)) return nullptr; return t;
    }
    void push (const float* l, const float* r, int n) noexcept        // the audio thread
    {
        const auto w = fifo.write (n); if (w.blockSize1 + w.blockSize2 < n) lost.store (true);
        if (w.blockSize1 > 0) { std::copy (l, l + w.blockSize1, left.data() + w.startIndex1); std::copy (r, r + w.blockSize1, right.data() + w.startIndex1); }
        if (w.blockSize2 > 0) { std::copy (l + w.blockSize1, l + w.blockSize1 + w.blockSize2, left.data() + w.startIndex2); std::copy (r + w.blockSize1, r + w.blockSize1 + w.blockSize2, right.data() + w.startIndex2); }
        frames.fetch_add (w.blockSize1 + w.blockSize2);
    }
    void run() override
    {
        auto flushed = juce::Time::getMillisecondCounter();
        while (! threadShouldExit())
        {
            drain();
            // The header is brought up to date now and then, so that a crash leaves a file that opens.
            if (const auto now = juce::Time::getMillisecondCounter(); now - flushed > 3000) { writer->flush(); flushed = now; }
            wait (15);
        }
        drain(); if (change != nullptr && ! failed.load() && ! change->finish ([this] (const float* const* d, int n) { return writer->writeFromFloatArrays (d, 2, n); })) failed.store (true); writer->flush(); writer.reset();
    }
    void drain() { while (const int ready = juce::jmin (8192, fifo.getNumReady())) { const auto part = fifo.read (ready); put (part.startIndex1, part.blockSize1); put (part.startIndex2, part.blockSize2); } }
    void put (int start, int n)
    {
        if (n <= 0 || failed.load()) return; const float* data[] { left.data() + start, right.data() + start };
        if (change != nullptr ? ! change->push (data, n, [this] (const float* const* d, int m) { return writer->writeFromFloatArrays (d, 2, m); }) : ! writer->writeFromFloatArrays (data, 2, n)) failed.store (true);
    }
    std::unique_ptr<juce::AudioFormatWriter> writer; std::unique_ptr<RateStream> change; juce::AbstractFifo fifo; std::vector<float> left, right; std::atomic<bool> failed { false }, lost { false }; std::atomic<juce::int64> frames { 0 };
};
