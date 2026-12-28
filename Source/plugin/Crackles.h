#pragma once
// Hears from the audio device that the sound keeps breaking up, and says what can be done: 2-7, what happened and the next step.
// A single break is nothing: a preset that loads or a window that opens may cause one. Several within a few seconds are.
#include <juce_audio_devices/juce_audio_devices.h>

class Crackles
{
public:
    // breaks: how many the device has counted since it was opened. Asked twice a second. True: now it is time to say it.
    bool heard (int breaks, double seconds) noexcept
    {
        if (seen_ < 0 || breaks < seen_) { seen_ = breaks; weight_ = 0; return false; }
        const int now = breaks - seen_; seen_ = breaks; weight_ = now > 0 ? weight_ + juce::jmin (now, 2) : juce::jmax (0, weight_ - 1);
        if (weight_ < 6 || seconds - said_ < 60.0) return false; weight_ = 0; said_ = seconds; return true;
    }
    void forget() noexcept { seen_ = -1; weight_ = 0; }

    // The next larger buffer the device knows, 0: there is none.
    static int larger (juce::AudioIODevice& d) { int best = 0; const int now = d.getCurrentBufferSizeSamples(); for (const int n : d.getAvailableBufferSizes()) if (n > now && (best == 0 || n < best)) best = n; return best; }
    static juce::String advice (int buffer) { return buffer > 0 ? "The sound broke up. A buffer of " + juce::String (buffer) + " gives the computer more time" : juce::String ("The sound broke up. Switch an effect off, or close other programs"); }
private:
    int seen_ = -1, weight_ = 0; double said_ = -1.0e9;
};
