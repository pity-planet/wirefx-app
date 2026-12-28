#pragma once
// Vowels: the first three resonances of the mouth, two ways to build them from
// filters, and the driver and tube of a talk box. Frequencies and levels are the
// averages for men from Peterson and Barney (1952); the widths are our own.

#include "Attack.h"

namespace mr::filter::voicing
{
constexpr int kFormants = 3;

// A mouth position. Kept as logarithms, because it moves that way.
struct Mouth
{
    std::array<double, kFormants> logHz {}, db {};

    static Mouth of (int vowel) noexcept
    {
        struct Row { double hz[kFormants], db[kFormants]; };
        static constexpr Row table[] {
            { { 730.0, 1090.0, 2440.0 }, { -1.0,  -5.0, -28.0 } },   // a, father
            { { 530.0, 1840.0, 2480.0 }, { -2.0, -17.0, -24.0 } },   // e, bet
            { { 270.0, 2290.0, 3010.0 }, { -4.0, -24.0, -28.0 } },   // i, beet
            { { 570.0,  840.0, 2410.0 }, {  0.0,  -7.0, -34.0 } },   // o, bought
            { { 300.0,  870.0, 2240.0 }, { -3.0, -19.0, -43.0 } },   // u, boot
        };
        // A guitar has less treble than a voice, so each formant is lifted by 6 dB more
        // than the one below it.
        constexpr double lift = 6.0;
        const Row& row = table[std::clamp (vowel, 0, 4)];
        Mouth m;
        for (size_t i = 0; i < (size_t) kFormants; ++i) { m.logHz[i] = std::log (row.hz[i]); m.db[i] = row.db[i] + lift * (double) i; }
        return m;
    }
    Mouth towards (const Mouth& other, double t) const noexcept
    {
        Mouth m;
        for (size_t i = 0; i < (size_t) kFormants; ++i) { m.logHz[i] = dsp::lerp (logHz[i], other.logHz[i], t); m.db[i] = dsp::lerp (db[i], other.db[i], t); }
        return m;
    }
    double hz (int formant) const noexcept { return std::exp (logHz[(size_t) formant]); }
    static constexpr double kWidth[kFormants] { 80.0, 100.0, 150.0 };     // Hz
};

inline std::vector<std::string> vowelNames() { return { "a", "e", "i", "o", "u" }; }

// The two vowels of a word. A newly chosen vowel moves in within a few milliseconds.
class VowelPair
{
public:
    void aim (int first, int second, double share) noexcept { ends_[0] = ends_[0].towards (Mouth::of (first), share); ends_[1] = ends_[1].towards (Mouth::of (second), share); }
    Mouth at (double t) const noexcept { return ends_[0].towards (ends_[1], t); }
private:
    std::array<Mouth, 2> ends_;
};

// Three band-passes side by side: only the formants, nothing between them. Neighbours
// have opposite signs, so that they add up between their centres as in a mouth.
class ParallelMouth
{
public:
    void prepare (double sampleRate) noexcept { for (auto& f : band_) f.prepare (sampleRate); }
    void reset() noexcept { for (auto& f : band_) f.reset(); }
    void aim (const Mouth& m, int samples) noexcept
    {
        for (int i = 0; i < kFormants; ++i)
        {
            const double hz = m.hz (i), gain = dsp::dbToGain (m.db[(size_t) i]);
            band_[(size_t) i].aim ({ hz, hz / Mouth::kWidth[i], 0.0, (i & 1) != 0 ? -gain : gain, 0.0, 0.0 }, samples);
        }
    }
    double process (double x) noexcept { double sum = 0.0; for (auto& f : band_) sum += f.process (x); return sum; }
private:
    std::array<SweptFilter, kFormants> band_;
};

// The same formants as peaks in a row. Each stands kRise above a floor that steps down
// with the level of the formants, so the rest of the spectrum stays audible.
class SerialMouth
{
public:
    static constexpr double kRise = 12.0;       // dB
    void prepare (double sampleRate) noexcept { for (auto& f : peak_) f.prepare (sampleRate); for (auto& f : step_) f.prepare (sampleRate); }
    void reset() noexcept { for (auto& f : peak_) f.reset(); for (auto& f : step_) f.reset(); }
    void aim (const Mouth& m, int samples) noexcept
    {
        std::array<Shape, kFormants> peak;
        std::array<Shape, kFormants - 1> step;
        std::array<double, kFormants> hz, want;
        floor_[1] = dsp::dbToGain (m.db[0] - kRise);
        for (size_t i = 0; i < (size_t) kFormants; ++i)
        {
            hz[i] = m.hz ((int) i); want[i] = dsp::dbToGain (m.db[i]);
            peak[i] = { hz[i], hz[i] / Mouth::kWidth[i], 1.0, dsp::dbToGain (kRise), 1.0, 0.0 };
        }
        for (size_t i = 0; i + 1 < (size_t) kFormants; ++i)
        {
            const double down = want[i + 1] / want[i];
            step[i] = { std::sqrt (hz[i] * hz[i + 1]), 0.5, 1.0, std::sqrt (down), down, 0.0 };
        }
        // Every section reaches into its neighbours: find the peaks that put each formant
        // at its level with all sections in place.
        for (int turn = 0; turn < 4; ++turn)
            for (size_t i = 0; i < (size_t) kFormants; ++i)
            {
                double others = floor_[1] * floor_[1];
                for (size_t j = 0; j < (size_t) kFormants; ++j) if (j != i) others *= std::norm (responseOf (peak[j], hz[i]));
                for (const auto& s : step) others *= std::norm (responseOf (s, hz[i]));
                peak[i].band = std::max (1.0, want[i] / std::sqrt (others));
            }
        for (size_t i = 0; i < peak.size(); ++i) peak_[i].aim (peak[i], samples);
        for (size_t i = 0; i < step.size(); ++i) step_[i].aim (step[i], samples);
        if (samples <= 0) { floor_[0] = floor_[1]; left_ = 0; }
        else left_ = samples;
    }
    double process (double x) noexcept
    {
        if (left_ > 0) floor_[0] += (floor_[1] - floor_[0]) / left_--;
        x *= floor_[0];
        for (auto& f : peak_) x = f.process (x);
        for (auto& f : step_) x = f.process (x);
        return x;
    }
private:
    std::array<SweptFilter, kFormants> peak_;
    std::array<SweptFilter, kFormants - 1> step_;
    double floor_[2] { 0.2, 0.2 };              // now, wanted
    int left_ = 0;
};

// Compression driver and tube of a talk box. The driver passes 250 Hz to 5 kHz and gives
// way softly; one half-wave earlier than the other. The tube is closed by the driver
// and open at the mouth: what comes back from the open end is turned over, so the
// ripples peak at odd multiples of c / 4 l and stand c / 2 l = 171.5 Hz apart.
class DriverAndTube
{
public:
    static constexpr double kLength = 1.0, kSound = 343.0, kReturn = -0.2;     // m, m/s, -14 dB and turned over
    void prepare (double sampleRate)                    // allocates
    {
        over_.setFactor (2);
        low_.highpass (sampleRate, 250.0, 0.7071);
        high_.lowpass (sampleRate, 5000.0, 0.7071);
        edge_.set (sampleRate, 7000.0);
        wall_.set (sampleRate, kWall);
        rest_.set (sampleRate, 60.0);
        // The loss at the open end delays the return a little; the line makes up for it.
        trip_ = 2.0 * kLength / kSound * sampleRate - sampleRate / (2.0 * kPi * kWall);
        line_.prepare ((int) std::ceil (trip_) + 4);
        reset();
    }
    void reset() noexcept { over_.reset(); low_.reset(); high_.reset(); edge_.reset(); wall_.reset(); rest_.reset(); line_.reset(); }
    double process (double x) noexcept
    {
        const double pushed = over_.process (low_.process (x), [] (double v) { return kGive * (std::tanh (v / kGive + kLean) - kRest) / (1.0 - kRest * kRest); });
        const double sound = rest_.high (edge_.low (high_.process (pushed)));     // a membrane does not hold an offset
        const double out = sound + kReturn * wall_.low (line_.read (trip_ - 1.0));
        line_.push (out);
        return out;
    }
private:
    static constexpr double kGive = 0.4, kLean = 0.2, kRest = 0.19737532022490401, kWall = 6000.0;  // kRest = tanh (kLean)
    dsp::Oversampler over_;
    dsp::Biquad low_, high_;
    dsp::OnePole edge_, wall_, rest_;
    dsp::DelayLine line_;
    double trip_ = 280.0;
};
} // namespace mr::filter::voicing
