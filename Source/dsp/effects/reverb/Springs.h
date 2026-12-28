#pragma once
// Reverb springs as waveguides.
//
// A helical spring carries sound as bending waves of its wire. They get slower towards
// a transition frequency, set by the coil's diameter and wire, above which this kind of
// wave does not travel at all. Each pass therefore arrives as a chirp, treble last, and
// every further pass is a longer one: the drip.
//
//   drive --> plain delay --> chain of all-passes --> loss --> pickup, reflection
//     ^                                                              |
//     +---- reflection <-- loss <-- chain <-- plain delay <----------+
//
// Both ways are simulated, at about 12 kHz. A chain of equal second-order all-passes
// plus a plain delay is fitted to the group delay of the coil. The chains of all springs
// are cut into pieces of equal length that run side by side, each piece one sample
// behind the last, which the plain delay makes up for.
//
// Decay. Replacing z by z / g in a whole loop moves each of its resonances inwards by
// the same factor g. The all-passes and the delay are built that way, so every
// frequency gets the same decay however long its waves are on the way, up to the
// transition. Two gentle shelves per pass add what bass and treble are to lose beyond.

#include "Block.h"

namespace mr::reverb
{
// Group delay of the bending wave at f = x times the transition frequency, against
// that at low frequencies. From the dispersion of a thin curved rod,
// w ~ b (1 - b^2) / sqrt (1 + b^2) with b the wave number times the coil radius.
double coilDelay (double x) noexcept;

// Product of one-way delay and transition frequency per turn of a spring.
constexpr double kCoilConstant = 0.3354;

struct Coil
{
    double seconds = 0.033, transition = 4100.0;   // one way at low frequencies, Hz
    bool operator== (const Coil&) const = default;
};

// The chain that stands for one pass through a coil.
struct CoilFit
{
    int sections = 0;
    double radius = 0.0, angle = 0.0, plain = 0.0; // pole of a section; plain delay in samples
    // Group delay in samples at a frequency in radians per sample.
    double delay (double w) const noexcept;
};

class SpringBank
{
public:
    static constexpr int kMost = 4;                // springs
    static constexpr int kLanes = 16, kSteps = 128;

    // `longest` one-way delay in seconds; `most` springs at a time. Above 5 kHz a chain
    // can follow the coil closely up to 0.9 of the transition, or have its slowest
    // frequency exactly there; `exactTransition` asks for the second.
    void prepare (double fs, double longest, int most, bool exactTransition = false);
    void clear() noexcept;

    // Sets the springs. Only while the bank is silent or on its way out.
    void set (const Coil* coils, int count) noexcept;
    // Seconds for 60 dB of every spring, bass and treble (at 4 kHz) against it. A bank
    // that sounds gets there within 20 ms; settle() goes there at once.
    void decay (int spring, double seconds, double low, double high) noexcept;
    void decay (double seconds, double low, double high) noexcept;   // all of them alike
    void settle() noexcept;
    void scatter (bool on) noexcept { scatter_ = on; }
    // Takes the plain delays along, in ms, both ways of a spring alike.
    void sway (int spring, double ms) noexcept;

    // Feeds one sample at the host's rate; the pickups come out, one per spring.
    void process (float drive, float* pickup) noexcept;

    int count() const noexcept { return count_; }
    const Coil& coil (int spring) const noexcept { return springs_[(size_t) spring].coil; }
    const CoilFit& fit (int spring) const noexcept { return springs_[(size_t) spring].fit; }
    double innerRate() const noexcept { return inner_; }
    // Decay of a spring at a frequency, from the losses of the filters in use.
    double shown (int spring, double hz) const noexcept;

private:
    struct Shelves
    {
        double g = 1.0, l0 = 1.0, l1 = 0.0, m1 = 0.0, b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        std::array<double*, 9> all() noexcept { return { &g, &l0, &l1, &m1, &b0, &b1, &b2, &a1, &a2 }; }
    };
    struct Way                                      // one direction
    {
        std::vector<float> line;
        double x1 = 0.0, z1 = 0.0, z2 = 0.0;
        float back = 0.0f;
    };
    struct Spring
    {
        Coil coil;
        CoilFit fit;
        double seconds = 3.0, low = 1.0, high = 0.6;
        Shelves loss, goal, step;               // in use, wanted, and the way there per inner sample
        std::array<Way, 2> way;
        int plain = 1, firstLane[2] {}, lanes = 1;
        double offset = 0.0, offsetStep = 0.0;
        std::array<int, 8> place {};
        std::array<float, 8> turnC {}, turnS {};
    };

    CoilFit fitTo (const Coil&) const noexcept;
    void arrange() noexcept;
    void shelves (Spring&) noexcept;
    void coefficients() noexcept;
    void glide() noexcept;
    float lose (Way&, const Shelves&, float) noexcept;
    void tick (float drive) noexcept;

    double fs_ = 48000.0, inner_ = 12000.0;
    int stages_ = 2, ahead_ = 0,                   // ahead_: delay of the resamplers in inner samples
         count_ = 0, most_ = kMost;
    std::array<Spring, kMost> springs_;
    std::vector<std::array<double, 3>> table_;     // per transition frequency: radius, sections and plain delay per sample of delay
    uint32_t mask_ = 0, at_ = 0;

    // coefficients per run of steps with the same lanes at work
    struct Run { int from, to; };
    std::array<Run, kLanes + 1> run_ {};
    int runs_ = 0;
    alignas (32) float c_[kLanes + 1][5][kLanes] {};
    alignas (32) float goal_[kLanes + 1][5][kLanes] {};
    alignas (32) float step_[kLanes + 1][5][kLanes] {};
    int left_ = 0;                                 // inner samples until the goals are reached
    alignas (32) float z1_[kSteps][kLanes] {};
    alignas (32) float z2_[kSteps][kLanes] {};
    alignas (32) float hand_[kLanes] {};
    std::array<float, kMost> out_ {};
    int steps_ = 1;

    // resampling
    static constexpr int kStages = 5;
    struct Sharp : dsp::HalfBand<12> { Sharp() : HalfBand (0.02) {} };
    struct Soft : dsp::HalfBand<5> { Soft() : HalfBand (0.13) {} };
    std::array<Sharp, 1 + kMost> sharp_;
    std::array<std::array<Soft, kStages>, 1 + kMost> soft_;
    std::array<float, 32> gather_ {};
    std::array<std::array<float, 32>, kMost> play_ {};
    int filled_ = 0;
    bool scatter_ = false;

    double down (const float* x) noexcept;
    void up (int channel, double y, float* x) noexcept;
};

// The weak wave above the transition: faster, nearly without dispersion, at full rate.
class HighPath
{
public:
    void prepare (double fs, double longest);
    void clear() noexcept;
    void set (const Coil&, double decaySeconds) noexcept;
    float process (float x) noexcept;
private:
    double fs_ = 48000.0;
    dsp::DelayLine line_;
    dsp::Biquad edge_;
    std::array<double, 10> z_ {};
    double a_ = 0.0;
    float back_ = 0.0f, gain_ = 0.5f;
    int length_ = 1000;
};

// What a coil driver does when it runs out of current: x / (1 + |x|^n)^(1/n) at four
// times the rate, `limit` its largest output.
class CoilDriver
{
public:
    void prepare() noexcept { over_.setFactor (4); over_.reset(); }
    void clear() noexcept   { over_.reset(); }
    void set (double limit, bool hard) noexcept { limit_ = limit; hard_ = hard; }
    float process (double x) noexcept
    {
        const double k = 1.0 / limit_;
        return (float) over_.process (x, [this, k] (double v)
        {
            const double u = v * k, q = u * u;
            return hard_ ? v / std::sqrt (std::sqrt (1.0 + q * q)) : v / std::sqrt (1.0 + q);
        });
    }
private:
    dsp::Oversampler over_;
    double limit_ = 1.0;
    bool hard_ = false;
};
} // namespace mr::reverb
