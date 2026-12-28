#pragma once
// Studio Tank: the engine of Deep Room (StudioRoom.cpp) and of nothing else.
// Early reflections of a box and a tail that can be set apart. Our own design, sixteen moving lines around a Hadamard matrix.
//
//   in -> colour -> pre-delay -+-> early reflections (image sources of a box) -> early out
//                              +-> onset: 1 to 40 taps under an envelope, sudden to blooming
//                                    -> six all-passes per side
//                                         -> 16 x [ line, loss, all-pass, all-pass ] around the matrix
//                                              -> 32 output taps -> late out
//
// Every line and the first all-pass behind it move on two slow sines of their own and are read
// with an eight-point windowed sinc: long tails shimmer, but highs are not lost pass by pass.
// Every delay in the loop, the ones inside the all-passes too, has a loss filter that takes just
// what its length asks for, so that all resonances fade together.
//
// Use: prepare() off the audio thread; set() whenever a control moves, as often as you like, from
// the audio thread (cheap when nothing changed; every change is faded, no clicks); process() with
// any block size. The output is the wet sound alone. It goes to sleep, and costs nothing, once
// input and tail are silent.

#include <memory>

namespace mr::reverb
{
enum class StudioColour { now, eighties, seventies };      // clean and wide; 10 kHz, converter noise, coarse movement; dark, strong wild movement
enum class StudioWalls { concert, chamber, room, scatter }; // proportions of the box behind the early reflections; scatter: no box, an even spray

inline constexpr double kEndless = 1.0e9;                   // a decay without end

struct StudioTankSettings
{
    double size = 28.0;          // m, 2 .. 90. Mean distance between two walls: 3 ms of line per metre, 0.08 s of delay in all
    double decay = 2.4;          // s for 60 dB at 1 kHz, 0.1 .. 60, or kEndless
    double lowDecay = 1.2;       // decay below lowHz against the middle, 0.2 .. 3
    double lowHz = 260.0;
    double highDecay = 0.45;     // decay above highHz against the middle, 0.05 .. 1
    double highHz = 4500.0;
    double preDelayMs = 12.0;    // 0 .. 1000
    double attackMs = 0.0;       // 0 .. 2000: time over which the energy enters the tail
    double shape = 0.5;          // envelope of that time: -1 falling, 0 even, 1 rising. Even and a short decay: a gated reverb
    double diffusion = 0.8;      // 0 .. 1, all-passes in front of the tail: 0 single echoes, 1 a cloud at once
    double density = 0.7;        // 0 .. 1, all-passes inside the loop
    double modRate = 0.5;        // Hz, 0.02 .. 8, mean of the movements
    double modDepth = 0.4;       // 0 .. 1; 0 stands still
    double early = 0.6;          // gain of the early reflections, 0 .. 2
    double earlySize = 20.0;     // m, 1 .. 80, length of the box they come from
    StudioWalls walls = StudioWalls::concert;
    double late = 1.0;           // gain of the tail, 0 .. 2
    double lowCutHz = 40.0;      // 10 .. 2000, tail and reflections
    double highCutHz = 16000.0;  // 500 .. 20000, tail only: the first reflections stay clear
    double width = 1.0;          // 0 mono .. 1 .. 1.5
    StudioColour colour = StudioColour::now;
    bool hold = false;           // freeze: nothing enters, nothing fades

    bool operator== (const StudioTankSettings&) const = default;
};

class StudioTank
{
public:
    StudioTank();
    ~StudioTank();
    StudioTank (StudioTank&&) noexcept;
    StudioTank& operator= (StudioTank&&) noexcept;

    void prepare (double sampleRate);                       // allocates, a few MB
    void reset() noexcept;                                  // forgets all sound and jumps to the settings
    void set (const StudioTankSettings&) noexcept;

    // Wet sound. In and out may be the same buffers. In stereo, or the same buffer twice.
    void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples) noexcept;

    // The same with reflections and tail apart (with their gains). `loopL/R`, if given, goes straight
    // into the network, past colour, pre-delay and onset: for what an effect sends round again
    // (pitch shifters, echoes). It may point to last block's output. May not share memory with outputs.
    void process (const float* inL, const float* inR, float* earlyL, float* earlyR, float* lateL, float* lateR, int numSamples,
                  const float* loopL = nullptr, const float* loopR = nullptr) noexcept;

    double tailSeconds() const noexcept;                    // until 60 dB down, everything included
    double level() const noexcept;                          // rms of what goes round, about that of the tail, for displays and duckers
    bool   asleep() const noexcept;
    const StudioTankSettings& settings() const noexcept;

private:
    struct Core;
    std::unique_ptr<Core> core_;
};
} // namespace mr::reverb
