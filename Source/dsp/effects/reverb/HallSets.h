#pragma once
// Delay sets that more than one block or a test needs to know, in samples at 48 kHz.
// All of them are our own: primes, spread evenly on a logarithmic scale.

#include "Networks.h"
#include "Walls.h"

namespace mr::reverb
{
inline constexpr DiffuserSet<4> kOpenHallDiffuser { { 227, 173, 613, 449 }, { 0.7, 0.7, 0.6, 0.6 } };
inline constexpr LineSet<16, 0> kOpenHallLines { { 1427, 1553, 1657, 1733, 1867, 2069, 2309, 2521, 2677, 2819, 3023, 3343, 3727, 4091, 4357, 4591 }, {}, {} };
inline constexpr Curve kOpenHallCurve { 2.4, 1.15, 250.0, 0.5, 4000.0 };

inline constexpr DiffuserSet<3> kBrightSheetDiffuser { { 139, 211, 347 }, { 0.7, 0.7, 0.65 } };
inline constexpr LineSet<12, 1> kBrightSheetLines
{
    { 1823, 1973, 2069, 2161, 2333, 2549, 2833, 3061, 3229, 3371, 3593, 3943 },
    { { { 541, 677, 827, 977, 1123, 1277, 1423, 1571, 1721, 1867, 2017, 2179 } } }, { 0.6 }
};
inline constexpr Curve kBrightSheetCurve { 2.1, 0.85, 250.0, 0.6, 7000.0 };

// Bending waves in thin steel are the faster the higher they are. Eight first-order
// all-pass sections in every line smear a pulse a little further on each pass.
class SheetSections
{
public:
    static constexpr bool present = true;
    void prepare (double fs)
    {
        static constexpr double corner[kSections] { 250, 250, 500, 500, 1000, 1000, 2000, 4000 };
        fs_ = fs;
        for (int k = 0; k < kSections; ++k) { const double t = std::tan (kPi * corner[k] / fs); a_[k] = (float) ((1.0 - t) / (1.0 + t)); }
        reset();
    }
    void reset() noexcept { for (auto& s : z_) for (float& v : s) v = 0.0f; }
    void process (float* __restrict v) noexcept
    {
        for (int k = 0; k < kSections; ++k)
        {
            const float a = a_[k]; float* const __restrict z = z_[k];
            for (int i = 0; i < 16; ++i) { const float y = z[i] - a * v[i]; z[i] = settled (v[i] + a * y); v[i] = y; }
        }
    }
    // Delay of all sections together at the frequency with this cosine.
    double seconds (double cosine) const noexcept { double s = 0.0; for (float a : a_) s += (1.0 - a * a) / (1.0 + a * a - 2.0 * a * cosine); return s / fs_; }
private:
    static constexpr int kSections = 8;
    alignas (32) float z_[kSections][16] {};
    float a_[kSections] {};
    double fs_ = 48000.0;
};

// Motion Plate: as many resonances per hertz as two square metres of 0.5 mm steel, and
// how far its lines move, all together and each by itself, in ms.
inline constexpr LineSet<16, 0> kMotionPlateLines { { 2333, 2477, 2591, 2687, 2861, 3137, 3433, 3691, 3877, 4019, 4253, 4637, 5087, 5501, 5783, 6007 }, {}, {} };
inline constexpr double kTensionMs = 1.0, kOwnMotionMs = 0.15;

// The row of all-passes in front of Glint Bloom's tank: once round takes 359 ms.
inline constexpr DiffuserSet<5> kGlintBloomRow { { 1777, 2549, 3413, 4273, 5233 }, { 0.7, 0.7, 0.7, 0.7, 0.7 } };

// The tanks behind Repeat Haze and Grain Pad.
inline constexpr LineSet<8, 1> kRepeatHazeLines
{
    { 1531, 1733, 1907, 2099, 2371, 2729, 3169, 3607 },
    { { { 467, 557, 653, 739, 839, 929, 1013, 1109 } } }, { 0.6 }
};
inline constexpr Curve kRepeatHazeCurve { 2.6, 1.0, 250.0, 0.45, 3500.0 };
inline constexpr DiffuserSet<3> kGrainPadDiffuser { { 439, 719, 1123 }, { 0.68, 0.68, 0.62 } };
inline constexpr LineSet<8, 1> kGrainPadLines
{
    { 2221, 2503, 2731, 2999, 3343, 3833, 4421, 4993 },
    { { { 631, 727, 827, 929, 1031, 1129, 1229, 1361 } } }, { 0.6 }
};
inline constexpr Curve kGrainPadCurve { 3.5, 0.9, 250.0, 0.5, 4000.0 };

// The two furnished rooms.
inline constexpr DiffuserSet<2> kWarmRoomDiffuser { { 101, 157 }, { 0.55, 0.55 } };
inline constexpr Curve kWarmRoomCurve { 0.45, 1.15, 200.0, 0.55, 3500.0 };
inline constexpr float kWarmRoomGain = 0.78f;
inline constexpr RoomSet kSmallRoom
{
    { { 4.7, 3.6, 2.5 }, { 1.4, 1.1, 1.2 }, { { { 3.1, 2.3, 1.5 }, { 3.3, 2.15, 1.5 } } },
      { surface::gypsum, surface::mixed (surface::gypsum, surface::curtain, 0.2), surface::gypsum, surface::panel, surface::carpet, surface::gypsum } },
    { 661, 347, 479, 359, 383, 461, 389, 409, 367, 521, 293, 307, 349, 311, 353 }
};
inline constexpr RoomSet kLargeRoom
{
    { { 8.3, 6.1, 3.3 }, { 2.3, 1.9, 1.2 }, { { { 5.6, 3.9, 1.6 }, { 5.8, 3.75, 1.6 } } },
      { surface::gypsum, surface::mixed (surface::gypsum, surface::curtain, 0.15), surface::panel, surface::panel, surface::mixed (surface::wood, surface::carpet, 0.5), surface::gypsum } },
    { 1171, 593, 811, 563, 653, 821, 673, 677, 641, 877, 431, 509, 541, 521, 467 }
};
} // namespace mr::reverb
