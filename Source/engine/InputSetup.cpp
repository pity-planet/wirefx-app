#include "InputSetup.h"
#include "EngineDsp.h"

namespace mr
{
InputHints hintsFor (SourceKind kind) noexcept
{
    switch (kind)
    {
        case SourceKind::guitar:     return { 0.0f, 60.0f, { "Drive", "Amp", "Cab", "Modulation", "Delay", "Reverb" } };
        case SourceKind::bass:       return { 0.0f, 27.5f, { "Dynamics", "Bass Amp", "Drive", "Cab", "Filter", "EQ" } };
        case SourceKind::microphone: return { 80.0f, 60.0f, { "Vocal", "Dynamics", "EQ", "Delay", "Reverb", "Pitch" } };
        case SourceKind::line:       break;
    }
    return { 0.0f, 27.5f, { "EQ", "Dynamics", "Filter", "Modulation", "Delay", "Reverb" } };
}

InputSetup makeInputSetup (InputPreset preset, int numDevice)
{
    enum { guitarL, guitarR, mic, aux, returnL, returnR };
    InputSetup s;
    for (int i : { aux, returnL, returnR }) s[(size_t) i].kind = SourceKind::line;
    s[mic].kind = SourceKind::microphone;
    s[mic].lowCutHz = hintsFor (SourceKind::microphone).lowCutHz;

    const auto connect = [&] (int input, int device) { s[(size_t) input].device = device < numDevice ? device : -1; };
    const auto instrument = [&] (SourceKind kind, int left, int right)
    {
        connect (guitarL, left);
        connect (guitarR, right);
        s[guitarL].kind = s[guitarR].kind = kind;
    };

    switch (preset)
    {
        case InputPreset::guitar:       instrument (SourceKind::guitar, 0, 0); break;
        case InputPreset::bass:         instrument (SourceKind::bass, 0, 0); break;
        case InputPreset::microphone:   connect (mic, 0); break;
        case InputPreset::guitarAndMic: instrument (SourceKind::guitar, 0, 0); connect (mic, 1); break;
        case InputPreset::bassAndMic:   instrument (SourceKind::bass, 0, 0);   connect (mic, 1); break;
        case InputPreset::stereo:       instrument (SourceKind::line, 0, numDevice > 1 ? 1 : 0); break;
        case InputPreset::workstation:  // the order of the workstation's own converters
            instrument (SourceKind::guitar, 0, 1);
            for (int i = mic; i <= returnR; ++i) connect (i, i);
            break;
    }
    return s;
}

InputStage::InputStage() { set (makeInputSetup (InputPreset::guitar, 1)); }

void InputStage::prepare (double sampleRate, int maxBlock)
{
    fs_ = sampleRate;
    for (size_t i = 0; i < channels_.size(); ++i)
    {
        auto& c = channels_[i];
        // Hosts have been seen to hand over more than they announced.
        c.buffer.assign ((size_t) std::max (maxBlock, 4096), 0.0f);
        c.level.prepare (sampleRate, 5.0);
        c.level.snap (0.0);                  // fades in
        c.follow = c.shown = 0.0; c.opened = 1.0; c.hold = 0; c.open = true;
        c.currentDevice = c.device.load();
        setLowCut (c, c.lowCut.load());
        pointers_[i] = c.buffer.data();
    }
}

void InputStage::set (const InputSetup& setup) noexcept
{
    for (size_t i = 0; i < channels_.size(); ++i)
    {
        const auto& in = setup[i];
        const float g = in.mute || in.device < 0 ? 0.0f : (float) dsp::dbToGain (in.gainDb);
        channels_[i].gain.store (in.invert ? -g : g);
        channels_[i].lowCut.store (in.lowCutHz);
        channels_[i].device.store (in.device);
        channels_[i].threshold.store (in.gate ? (float) dsp::dbToGain (in.gateDb) : 0.0f); channels_[i].releaseMs.store (std::clamp (in.gateReleaseMs, 10.0f, 2000.0f));
    }
}

// What the filter remembers belongs to its old frequency. With a new one it would come
// out as a jump, so it is forgotten; the caller sees to it that nothing is heard then.
void InputStage::setLowCut (Channel& c, float hz) noexcept
{
    c.currentLowCut = hz;
    if (hz > 0.0f) c.filter.highpass (fs_, hz, 0.7071); else c.filter.bypass();
    c.filter.reset();
}

const float* const* InputStage::process (const float* const* device, int numDevice, int numSamples) noexcept
{
    const engine::FlushDenormals noDenormals;
    for (auto& c : channels_)
    {
        const int wanted = c.device.load (std::memory_order_relaxed);
        const float cut = c.lowCut.load (std::memory_order_relaxed), gain = c.gain.load (std::memory_order_relaxed);
        const int n = std::min (numSamples, (int) c.buffer.size());
        for (int i = 0; i < n; ++i)
        {
            // Change the channel and the filter only in silence: fade out, switch, fade
            // in. The fade is behind the filter, or its memory would ring on.
            const bool switching = c.currentDevice != wanted || c.currentLowCut != cut;
            c.level.set (switching ? 0.0 : (double) gain);
            const double g = c.level.next();
            if (switching && std::abs (g) < 1.0e-4)
            {
                c.currentDevice = wanted;
                setLowCut (c, cut);
            }
            const bool connected = c.currentDevice >= 0 && c.currentDevice < numDevice && device[c.currentDevice] != nullptr;
            const float x = connected ? device[c.currentDevice][i] : 0.0f;
            // One invalid number would stay in the filter for good and end the input.
            c.buffer[(size_t) i] = (float) (g * c.filter.process (std::isfinite (x) ? x : 0.0f));
        }
    }
    const int n = std::min (numSamples, (int) channels_[0].buffer.size());
    gate (channels_[0], channels_[0].buffer.data(), channels_[1].buffer.data(), n);
    gate (channels_[2], channels_[2].buffer.data(), nullptr, n);
    return pointers_.data();
}

// Opens within a millisecond, so that no pick is softened, holds through the zero crossings of
// a low string and then closes at an even pace in decibels.
void InputStage::gate (Channel& c, float* one, float* other, int numSamples) noexcept
{
    const double threshold = c.threshold.load (std::memory_order_relaxed), fall = std::exp (-1.0 / (0.015 * fs_)), sink = std::exp (-1.0 / (0.25 * fs_));
    const double rise = 1.0 - std::exp (-1.0 / (0.0004 * fs_)), close = std::exp (-6.9 / (0.001 * (double) c.releaseMs.load (std::memory_order_relaxed) * fs_)); const int keep = (int) (0.04 * fs_);
    for (int i = 0; i < numSamples; ++i)
    {
        const double a = std::max (std::abs ((double) one[i]), other != nullptr ? std::abs ((double) other[i]) : 0.0);
        c.follow = std::max (a, c.follow * fall); c.shown = std::max (a, c.shown * sink);
        if (threshold <= 0.0 || c.follow > threshold) { c.open = true; c.hold = keep; }
        else if (c.follow < 0.5 * threshold) { if (c.hold > 0) --c.hold; else c.open = false; }
        c.opened = c.open ? c.opened + (1.0 - c.opened) * rise : c.opened * close; if (c.opened < 1.0e-5) c.opened = 0.0;
        one[i] *= (float) c.opened; if (other != nullptr) other[i] *= (float) c.opened;
    }
    c.shownLevel.store ((float) (20.0 * std::log10 (c.shown + 1.0e-6)), std::memory_order_relaxed); c.shownOpen.store ((float) c.opened, std::memory_order_relaxed);
}
} // namespace mr
