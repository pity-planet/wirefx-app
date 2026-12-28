#pragma once
// The kits: tables of physical sizes, tunings and materials turned into voices.

#include "DrumPattern.h"
#include "DrumVoice.h"

#include <array>
#include <vector>

namespace mr::drums
{
struct KitText { const char* id; const char* name; const char* note; };

struct Kit
{
    std::array<VoiceSpec, kNumDrumSounds> voices;
    double roomScale = 1.0;            // size of the room it stands in, relative
};

constexpr int kNumKits = 10;
const KitText& kitText (int index) noexcept;
Kit buildKit (int index);              // allocates

enum ClickSound { kClickBar, kClickGroup, kClickBeat, kNumClickSounds };
VoiceSpec buildClick (int sound);

// --- how vibrating things are described, also used by the tests ---------------
// Bessel function of the first kind for whole orders. libc++ has no cyl_bessel_j.
double besselJ (int order, double x) noexcept;

struct HeadMode { int m; double zero; };         // nodal diameters, zero of J_m
constexpr int kNumHeadModes = 21;
const HeadMode& headMode (int index) noexcept;   // sorted by frequency; 0 is the lowest

struct Head                            // a round membrane
{
    double hz = 100.0;                 // lowest mode
    double t60 = 0.5;                  // of the lowest mode
    double damping = 1.0;              // how much faster the higher modes die
    double strike = 0.3, mic = 0.55;   // 0 centre .. 1 rim
    double angle = 1.9;                // between the two, seen from the centre
    double contactMs = 0.3;            // as in the VoiceSpec it is for; sets the overall level
    double stretch = 1.0;              // below 1: air and stiffness pull the modes together
    double tilt = 0.0;                 // level = ratio ^ tilt
    double split = 0.006;              // uneven tuning makes every mode a beating pair
    double width = 0.2;
};
std::vector<Partial> head (const Head&);

struct Point { double hz, value; };    // of a curve over frequency
struct Plate                           // cymbals and other sheet metal
{
    int count = 128;
    double low = 300.0, high = 16000.0;
    std::vector<Point> level;          // dB
    std::vector<Point> t60;            // seconds
    double pulse = 0.2, burst = 1.0;   // loudness of what the stick and the burst excite
    double contactMs = 0.06, burstDecay = 0.02;      // as in the VoiceSpec it is for
    double width = 0.5;
    uint32_t seed = 1;
};
std::vector<Partial> plate (const Plate&);
} // namespace mr::drums
