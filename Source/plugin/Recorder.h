#pragma once
// Records what is heard, and plays a file: beside the instrument, to play along to, or through
// the rig instead of the instrument, so that an effect can be tried without a guitar at hand.
#include <juce_audio_utils/juce_audio_utils.h>

// A whole sound at another sample rate, with a steep filter; for files, not while playing. Empty when stop() said so.
std::vector<float> resampled (const std::vector<float>&, int from, int to, const std::function<bool()>& stop = {});

class Recorder
{
public:
    Recorder();
    ~Recorder();
    void prepare (double sampleRate, int maxBlock);                                         // off the audio thread

    // Audio thread: no locks, allocation or file access.
    void processInput (juce::AudioBuffer<float>&, int channels, juce::uint32 which = ~0u) noexcept;  // through the rig: replaces these inputs (bits) while the player runs
    void processOutput (juce::AudioBuffer<float>&, int channels) noexcept;                           // beside the rig: adds the file here, so that a recording has both
    void processDry (const float* const* inputs, int n) noexcept;                                    // what goes into the rig: the instrument's two sides and the microphone, in front of it

    // Message thread.
    // 24-bit WAV. Files for the plain instrument and the plain microphone are written beside it, from the same sample on; late: how many
    // samples the rig is behind them, which is noted in each file.
    bool startRecording (const juce::File&, juce::String& error, const juce::File& instrument = {}, const juce::File& microphone = {}, int late = 0);
    void stopRecording();
    bool recording() const noexcept;
    double recordedSeconds() const noexcept;
    bool loadFile (const juce::File&, juce::String& error);                                 // any format JUCE reads, resampled
    // The same in two steps, so that nobody waits for a long file. read() works on any thread and gives up as
    // soon as stop() says so. take() only puts in what was read; false: it was read for another sample rate.
    // The sound then holds what the recorder had before, to be freed wherever that does not matter.
    struct Sound;
    static std::shared_ptr<Sound> read (const juce::File&, double sampleRate, juce::String& error, const std::function<bool()>& stop = {});
    bool take (const std::shared_ptr<Sound>&);
    void setPlaying (bool) noexcept;   bool playing() const noexcept;
    void setLooping (bool) noexcept;   bool looping() const noexcept;
    void setThroughRig (bool) noexcept; bool throughRig() const noexcept;                   // off: the file is heard as it is and the instrument stays alive
    void setGain (float db) noexcept;  float gain() const noexcept;
    double position() const noexcept;  double length() const noexcept;  void seek (double seconds) noexcept;
    juce::String fileName() const;
    std::vector<float> overview (int points) const;                                         // peaks of the loaded file, 0..1
private:
    struct Impl; std::unique_ptr<Impl> impl_;
};
