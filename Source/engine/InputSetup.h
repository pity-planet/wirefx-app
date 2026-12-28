#pragma once
// What is plugged in where: guitar, bass, microphone or a line source.
//
// The plugin processor owns one InputStage and runs it in front of
// Engine::process(). It maps the channels of the audio interface (or of the
// DAW) to the engine's six inputs, and gives each its own gain, low cut and
// polarity. The settings belong to the machine, not to a preset: the processor
// saves them with the global settings, and the interface shows them on the
// audio page and as a chooser on first start ("guitar", "bass", "guitar + mic",
// "bass + mic").

#include "../dsp/core/Dsp.h"
#include "Engine.h"

namespace mr
{
enum class SourceKind { guitar, bass, microphone, line };

struct InputChannel
{
    int device = -1;            // channel of the interface, -1: not connected
    SourceKind kind = SourceKind::guitar;
    float gainDb = 0.0f;
    float lowCutHz = 0.0f;      // 0: off. Second order.
    bool invert = false;
    bool mute = false;
    bool gate = false;          // closes in the pauses, before any effect. The two sides of an instrument share theirs
    float gateDb = -70.0f;      // opens above this level, closes 6 dB below it
    float gateReleaseMs = 200.0f; // until it is silent
    bool operator== (const InputChannel&) const = default;
};

using InputSetup = std::array<InputChannel, kNumInputs>; // guitar L/R, mic, aux, return L/R

enum class InputPreset { guitar, bass, microphone, guitarAndMic, bassAndMic, stereo, workstation };

// A single instrument channel feeds both sides of the stereo instrument input,
// so that a mono guitar or bass is heard in the middle.
InputSetup makeInputSetup (InputPreset, int numDeviceChannels);

struct InputHints
{
    float lowCutHz;             // sensible starting point for this source
    float tunerLowestHz;        // a five-string bass reaches 30.9 Hz
    std::array<const char*, 6> categories; // what the library shows first
};
InputHints hintsFor (SourceKind) noexcept;

class InputStage
{
public:
    InputStage();
    void prepare (double sampleRate, int maxBlock);
    void set (const InputSetup&) noexcept;                       // control thread
    // Audio thread. The result has kNumInputs channels and stays valid until the next call.
    // At most maxBlock() samples; a longer block has to be handed over in parts, each
    // followed by its own Engine::process().
    int maxBlock() const noexcept { return (int) channels_[0].buffer.size(); }
    const float* const* process (const float* const* device, int numDevice, int numSamples) noexcept;

    // For the display, any thread: what arrives at the gate (dB, falling slowly) and how far it is open, 0..1.
    float gateLevel (int input) const noexcept { return channels_[(size_t) input].shownLevel.load (std::memory_order_relaxed); }
    float gateOpen (int input) const noexcept  { return channels_[(size_t) input].shownOpen.load (std::memory_order_relaxed); }

private:
    struct Channel
    {
        std::atomic<float> threshold { 0.0f }, releaseMs { 200.0f }, shownLevel { -120.0f }, shownOpen { 1.0f };   // threshold 0: no gate
        double follow = 0.0, shown = 0.0, opened = 1.0; int hold = 0; bool open = true;
        std::atomic<int> device { -1 };
        std::atomic<float> gain { 0.0f }, lowCut { 0.0f };       // gain carries mute and polarity
        int currentDevice = -1;
        float currentLowCut = -1.0f;
        dsp::Smoother level;
        dsp::Biquad filter;
        std::vector<float> buffer;
    };
    void setLowCut (Channel&, float hz) noexcept;
    void gate (Channel&, float* one, float* other, int numSamples) noexcept;

    double fs_ = 48000.0;
    std::array<Channel, kNumInputs> channels_;
    std::array<const float*, kNumInputs> pointers_ {};
};
} // namespace mr
