#pragma once
// One drum sound: a bank of decaying resonators that is struck, not started.
//
//   contact pulse --+--> partials (membrane, plate or bar modes) --+
//   noise burst ----+                                              |
//   noise, grains or detuned pulse waves -> filter -> envelope ----+--> colour --> pan
//
// A stroke only ever adds force to what is already ringing, and every envelope
// starts from where it is, so hitting a sounding drum again cannot click.

#include "../dsp/core/Dsp.h"

#include <array>
#include <cstdint>
#include <vector>

namespace mr::drums
{
constexpr int kMaxPartials = 192;
constexpr int kNumLayers = 3;

// One mode of vibration.
struct Partial
{
    float hz = 100.0f, t60 = 0.5f;     // t60: seconds to fall by 60 dB
    float pulse = 1.0f, burst = 0.0f;  // how strongly the stick and the noise burst drive it
    float left = 1.0f, right = 1.0f;
};

struct LayerSpec
{
    enum class Source { none, noise, grains, metal };
    enum class Shape  { lowpass, bandpass, highpass };
    Source source = Source::none;
    Shape shape = Shape::bandpass;
    float level = 0.0f;                // peak at full velocity, before the kit's trim
    float hz = 1000.0f, q = 0.7f;
    float floorHz = 0.0f;              // second high-pass, 0: off
    float attackMs = 0.3f;
    float decay = 0.1f;                // t60 of the first part of the sound
    float tail = 0.0f, tailDecay = 0.3f; // a second, slower part relative to the first
    float curve = 1.5f;                // level = velocity ^ curve
    float brightness = 0.0f;           // cutoff = hz * velocity ^ brightness
    float buzz = 0.0f;                 // 0..1: how far the drum head modulates it (snare wires)
    float width = 0.0f;                // 0 mono .. 1 unrelated noise on both sides
    int   strokes = 1;                 // several hands
    float strokeMs = 9.0f;
    float density = 2000.0f;           // grains per second
};

struct VoiceSpec
{
    // --- struck body
    std::vector<Partial> partials;
    float body = 1.0f;                 // level of the partials
    float curve = 1.5f;                // amplitude = velocity ^ curve
    float contactMs = 0.3f;            // time constant of the stroke at full velocity
    float contactCurve = 0.45f;        // softer strokes last longer and excite less treble
    float burstAttackMs = 0.5f, burstDecay = 0.02f;  // noise that keeps feeding the partials
    float burstHz = 16000.0f, burstBrightness = 0.8f;
    float tension = 0.0f;              // pitch rise while the head is stretched
    float sweep = 0.0f, sweepMs = 10.0f;             // pitch envelope of an electronic drum
    float scatter = 0.12f;             // no two strokes land on the same spot
    bool  radiates = false;            // heard through the air: pressure follows the acceleration
    // --- everything that is not a resonance
    std::array<LayerSpec, kNumLayers> layers {};
    std::array<float, 6> metalHz {};   // detuned pulse waves for Source::metal
    // --- colour
    float drive = 0.0f;                // 0: clean
    float crushHz = 0.0f;              // sample-and-hold rate, 0: off
    int   crushBits = 0;
    float cutoffHz = 0.0f;             // low-pass after the crusher, 0: off
    // --- place in the kit
    float trimDb = 0.0f, pan = 0.0f, room = 0.3f;
    uint32_t chokes = 0;               // bit per DrumSound that this one silences
};

class DrumVoice
{
public:
    void prepare (double sampleRate, uint32_t seed) noexcept;
    void load (const VoiceSpec&) noexcept;       // allocation-free; for a voice that is silent
    void reset() noexcept;

    void trigger (double velocity) noexcept;     // 0..1
    void choke (double t60) noexcept;            // damps whatever rings, until the next stroke
    void set (double levelGain, double pan, double tuneRatio, double decayScale, double tone) noexcept;

    bool active() const noexcept    { return active_; }
    const VoiceSpec* spec() const noexcept { return spec_; }

    // Adds to the dry and the room bus.
    void render (float* dryL, float* dryR, float* roomL, float* roomR, int n) noexcept;

private:
    static constexpr int kTick = 16;             // samples between pitch and housekeeping updates, also the longest segment

    // Two exponentials behind a short attack. Never jumps.
    struct Decay
    {
        double fast = 0, slow = 0, out = 0, kf = 0.99, ks = 0.99, ka = 1.0;
        void hit (double peak, double tail) noexcept { fast = std::max (fast, peak); slow = std::max (slow, peak * tail); }
        double next() noexcept { out += ka * (fast + slow - out); fast *= kf; slow *= ks; return out; }
        void clear() noexcept { fast = slow = out = 0.0; }
        bool idle() const noexcept { return out < 1.0e-6 && fast + slow < 1.0e-6; }
    };
    struct Layer
    {
        const LayerSpec* spec = nullptr;
        Decay env;
        std::array<dsp::Svf, 2> filter, floor;
        std::array<dsp::OnePole, 2> air;
        double hz = 1000.0, grainChance = 1.0, grainGain = 1.0;
        int strokesLeft = 0, untilStroke = 0;
        double strokePeak = 0.0;
        bool on = false;
        dsp::Noise noise, crowd;                 // its own, so block borders cannot reorder the numbers
    };

    void control() noexcept;
    void lookAround() noexcept;                  // which parts have anything to do
    double ringing() const noexcept;             // energy of the partials, 1 after a full stroke
    void updateDecays() noexcept;
    void updatePitch (double ratio) noexcept;
    void tuneLayers() noexcept;
    void segment (float* l, float* r, int n) noexcept;
    bool renderBody (float* l, float* r, int n) noexcept;
    void renderLayers (float* l, float* r, int n) noexcept;
    void colour (float* l, float* r, int n) noexcept;
    double nextMetal() noexcept;
    double chance() noexcept { return dice_.next(); }

    double fs_ = 48000.0;
    const VoiceSpec* spec_ = nullptr;
    dsp::Noise dice_, burstNoise_;
    bool active_ = false, driven_ = false, noisy_ = false, metal_ = false;
    int tick_ = 0, housekeeping_ = 0;

    // Partials as parallel arrays, sorted by decay so that the bank gets shorter
    // as the fast ones die. total_ is a multiple of eight.
    int total_ = 0, count_ = 0;
    std::array<float, kMaxPartials> re_ {}, im_ {}, c_ {}, s_ {}, pulse_ {}, burst_ {}, hit_ {}, left_ {}, right_ {}, omega_ {}, radius_ {}, t60_ {};

    double pulseA_ = 0, pulseB_ = 0, pulseK_ = 0.1;
    Decay burstEnv_;
    double burstLow_ = 0, burstK_ = 1.0, burstScale_ = 1.0, layerScale_ = 1.0;
    double energyRef_ = 1.0, sweepEnv_ = 0, sweepNow_ = 0, sweepK_ = 0.0, pitch_ = 0.0;
    double damp_ = 1.0;

    std::array<Layer, kNumLayers> layers_;
    bool buzzing_ = false;
    double buzzLow_ = 0, buzzLowK_ = 0.1, buzzPeak_ = 0, buzzFall_ = 0.999;
    std::array<double, 6> metalPhase_ {};
    std::array<float, 6> metalInc_ {};

    double shapeXL_ = 0, shapeXR_ = 0, holdPhase_ = 1.0;
    float heldL_ = 0, heldR_ = 0;
    dsp::Svf cutL_, cutR_;

    // Controls: what was asked for, and what the coefficients were made with.
    double tune_ = 1.0, decay_ = 1.0, madeDecay_ = 0.0;
    double toneMade_ = 0.0, toneUp_ = 1.0, toneDown_ = 1.0;
    dsp::Smoother gainL_, gainR_, tone_;
    dsp::OnePole tiltL_, tiltR_;
    float roomSend_ = 0.0f;
};
} // namespace mr::drums
