// Breath and Bore: one player, one tube. Something that lets air or a bow act on a column (a reed, two reeds, lips, a
// jet, a bow, a finger) sits at one point of a travelling-wave line, and the two decide together what is heard.
// The line is solved at about 384 kHz: a bow lets go within one sample, and at less than that its folding was heard at C6. Sources of the physics are listed in Kit/evidence/18-synth-breath-and-bore.md.
#include "Instrument.h"

#include <cstring>
#include <memory>

namespace mr::synth
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr int kTick = 8;                                   // the controls are worked out every 8 samples and glide between

enum Kind { singleReed, doubleReed, lips, jet, bow, pluck, numKinds };
enum Shape { cylinder, cone, string, numShapes };
enum Body { plain, woodBell, saxBell, brassBell, openTube, smallFiddle, largeFiddle, guitarBox, gourd, numBodies };

// What acts on the column. Reeds: pressures in units of the pressure that shuts the reed; lips: likewise, that opens them by one.
struct Exciter
{
    Kind kind; double low, high;                           // mouth pressure (bow speed) at the softest and at full breath
    double open;                                           // how much air the opening passes (jet: how far it is steered, bow: force)
    double own, q;                                         // reed: its resonance in Hz; lips: against the note; jet: travel in periods
    double duct, rest, noise;                              // loss in the narrow part; opening at rest (jet: offset of the edge); breath noise
};
// The column. `place` is where the exciter sits, seen from the near end; a cone acts like a tube open at both ends that
// is blown there, a string is bowed there. `loop` is what is left of the note after one round, `ring` its decay in s instead.
struct Column { Shape shape; double place, follow, loop, ring, nearHz, farHz, steep, keep; };   // keep: dB by which the first partial is favoured
struct Pick { double near, bell, inside, junction; };      // where it is heard
struct Voicing { const char* name; Exciter ex; Column col; Pick pick; Body body; double bodyMix, level, tilt, attack, release; };    // level in dB, tilt in dB for each octave above middle C

const Exciter kOwnExciter[numKinds] {
    { singleReed, 0.44, 0.74, 0.42, 2400, 0.8, 0.0, 1.0, 0.010 },
    { doubleReed, 0.46, 0.80, 0.55, 3600, 0.9, 0.9, 1.0, 0.006 },
    { lips,       0.45, 1.30, 0.55, 0.87, 7.0, 0.0, 0.12, 0.004 },
    { jet,        0.22, 0.60, 2.60, 0.46, 1.0, 0.0, 0.30, 0.030 },
    { bow,        0.20, 1.00, 0.34, 0.00, 1.0, 0.0, 0.00, 0.006 },
    { pluck,      0.10, 1.00, 1.00, 1.10, 1.0, 0.0, 0.00, 0.000 } };
const Column kOwnColumn[numShapes] {
    { cylinder, 0.00, 0.0, 0.93, 0.0, 15000, 4200, 0.0, 0.0 },
    { cone,     0.25, 0.1, 0.92, 0.0, 12000, 4600, 0.0, 0.5 },
    { string,   0.145, 0.0, 0.00, 0.8,  8000, 7500, 0.0, 0.0 } };

constexpr Pick kFromBell { 0.0, 1.0, 0.25, 0.0 }, kFromBridge { 1.0, 0.0, 0.0, 0.0 };

//   name               exciter: kind, low, high, open, own, q, duct, rest, noise        column: shape, place, follow, loop, ring, near, far, steep     heard at                 body        mix   level  attack, release
const Voicing kVoicings[] {
    { "Clear Cylinder",  { singleReed, 0.44, 0.72, 0.40, 2300, 0.8, 0.0, 1.00, 0.010 }, { cylinder, 0.00, 0.0, 0.93, 0.0, 15000, 3600, 0.0, 0.0 },   { 0.0, 1.0, 0.35, 0.0 },  woodBell,    1.0,  -3.7, -2.6,  26, 60 },
    { "Wide Cone",       { singleReed, 0.46, 0.80, 0.55, 1900, 0.8, 0.0, 1.00, 0.022 }, { cone,     0.25, 0.1, 0.91, 0.0, 11000, 4200, 0.0, 0.5 },   { 0.0, 1.0, 0.30, 0.0 },  saxBell,     1.0,  -6.2, -4.1,  24, 70 },
    { "Narrow Cone",     { doubleReed, 0.46, 0.80, 0.55, 3600, 0.9, 0.9, 1.00, 0.006 }, { cone,     0.19, 0.1, 0.94, 0.0, 15000, 6500, 0.0, 3.0 },   { 0.0, 1.0, 0.04, 0.0 },  openTube,    1.7,  3.9, -6.8,  20, 60 },
    { "Low Cane",        { doubleReed, 0.46, 0.76, 0.50, 1500, 0.8, 0.7, 1.00, 0.008 }, { cone,     0.28, 0.1, 0.93, 0.0,  9000, 2800, 0.0, 3.0 },   { 0.0, 1.0, 0.40, 0.0 },  woodBell,    0.7,  -6.0, -3.0,  24, 70 },
    { "Bright Lips",     { lips,       0.45, 1.30, 0.55, 0.87, 7.0, 0.0, 0.12, 0.004 }, { cone,     0.22, 0.0, 0.94, 0.0, 15000, 6000, 0.010, 0.0 }, { 0.0, 1.0, 0.20, 0.0 },  brassBell,   1.0,  -11.2, -4.5,  22, 70 },
    { "Round Lips",      { lips,       0.40, 1.00, 0.45, 0.87, 7.0, 0.0, 0.16, 0.004 }, { cone,     0.26, 0.0, 0.94, 0.0,  8000, 2600, 0.006, 0.0 }, { 0.0, 1.0, 0.45, 0.0 },  brassBell,   0.6,  -11.4, -4.2,  34, 90 },
    { "Silver Edge",     { jet,        0.22, 0.60, 2.40, 0.46, 1.0, 0.0, 0.30, 0.030 }, { cylinder, 0.00, 0.0, 0.93, 0.0, 12000, 5000, 0.0, 0.0 },   { 0.0, 0.6, 0.60, 0.0 },  openTube,    0.6,  -29.6, -2.2,  40, 80 },
    { "Bamboo Air",      { jet,        0.20, 0.62, 2.80, 0.42, 1.0, 0.0, 0.45, 0.110 }, { cylinder, 0.00, 0.0, 0.90, 0.0,  9000, 3400, 0.0, 0.0 },   { 0.0, 0.8, 0.60, 0.0 },  openTube,    0.8,  -26.7, -3.3,  60, 120 },
    { "Bowed Gut",       { bow,        0.20, 1.00, 0.34, 0.00, 1.0, 0.0, 0.00, 0.008 }, { string,   0.145, 0.0, 0.00, 0.5,  7000, 8000, 0.0, 0.0 },   kFromBridge,              smallFiddle, 1.0,  -8.6, -3.2,  60, 140 },
    { "Low Bow",         { bow,        0.20, 1.00, 0.44, 0.00, 1.0, 0.0, 0.00, 0.010 }, { string,   0.14, 0.0, 0.00, 0.8,  3800, 5000, 0.0, 0.0 },   kFromBridge,              largeFiddle, 1.0,  -11.2, -1.1,  80, 200 },
    { "Plucked Gut",     { pluck,      0.10, 1.00, 1.00, 1.10, 1.0, 0.0, 0.00, 0.000 }, { string,   0.18, 0.0, 0.00, 5.0,  7000, 9000, 0.0, 0.0 },   { 1.0, 0.0, 0.0, 0.2 },   guitarBox,   1.0,  3.2, 1.1,   1, 180 },
    { "Struck Pipe",     { pluck,      0.10, 1.00, 1.00, 1.60, 1.0, 0.0, 0.00, 0.000 }, { cylinder, 0.00, 0.0, 0.00, 2.4, 12000, 5000, 0.0, 0.0 },   { 0.0, 1.0, 0.60, 0.0 },  gourd,       0.8,  1.4, 0.8,   1, 160 },
    { "Bowed Pipe",      { bow,        0.30, 1.00, 0.18, 0.00, 1.0, 0.0, 0.00, 0.012 }, { cylinder, 0.00, 0.0, 0.00, 0.15, 12000, 3200, 0.0, 0.0 },   { 0.0, 1.0, 0.50, 0.0 },  gourd,       0.8,  -6.3, -2.1,  80, 260 },
    { "Reed on a String",{ singleReed, 0.48, 0.82, 0.60, 2800, 0.8, 0.0, 1.00, 0.010 }, { string,   0.24, 0.0, 0.00, 0.5,  8000, 7000, 0.0, 0.5 },   kFromBridge,              guitarBox,   0.8,  -12.4, -1.3,  20, 240 },
    { "Lips on a String",{ lips,       0.42, 1.20, 0.50, 0.87, 7.0, 0.0, 0.14, 0.004 }, { string,   0.24, 0.0, 0.00, 1.0,  9000, 5000, 0.004, 0.0 }, { 1.0, 0.3, 0.0, 0.0 },   largeFiddle, 0.8,  -17.7, -1.4,  30, 260 },
    { "Wind on a Wire",  { jet,        0.18, 0.55, 2.60, 0.46, 1.0, 0.0, 0.25, 0.040 }, { string,   0.20, 0.0, 0.00, 1.8,  9000, 8000, 0.0, 0.0 },   { 0.8, 0.4, 0.0, 0.0 },   openTube,    0.6,  -33.4, -2.9,  90, 400 } };
constexpr int kNumVoicings = (int) (sizeof (kVoicings) / sizeof (kVoicings[0]));

// Cents by which a note of the bare model is off at keys 28, 34 .. 88 (what filters and phases worked out below do not
// explain: the reed's lag, the lips' own pull), measured with Tests/SynthBreathAndBoreTest --tune, which prints what to add.
constexpr int kFirstKey = 28, kKeyStep = 6, kKeys = 11;
const float kOff[kNumVoicings][kKeys] {
    { -5.8f, -8.3f, -11.7f, -16.6f, -23.5f, -33.3f, -47.3f, -63.9f, -64.1f, -63.6f, -62.9f },
    { -3.0f, -4.1f, -5.3f, -6.8f, -9.5f, -12.9f, -16.1f, -18.8f, -19.4f, -19.8f, -20.0f },
    { 1.2f, -0.8f, -1.6f, -2.6f, -3.3f, -5.3f, -7.0f, -9.1f, -12.3f, -13.4f, -13.8f },
    { -3.7f, -5.0f, -6.6f, -8.8f, -11.9f, -16.0f, -20.0f, -20.6f, -21.1f, -21.3f, -22.7f },
    { 12.1f, 11.8f, 11.8f, 11.7f, 11.9f, 12.1f, 12.4f, 13.3f, 14.0f, 15.6f, 17.9f },
    { 20.1f, 20.3f, 20.3f, 20.4f, 20.6f, 21.0f, 21.7f, 23.1f, 25.3f, 24.0f, 27.0f },
    { 6.8f, 6.7f, 6.7f, 6.7f, 6.9f, 6.9f, 7.1f, 7.4f, 7.5f, 7.7f, 7.6f },
    { 17.2f, 17.4f, 17.5f, 17.5f, 17.6f, 17.6f, 17.6f, 17.6f, 16.9f, 15.4f, 12.6f },
    { 0.0f, 0.0f, -0.1f, 0.1f, -1.2f, -2.0f, -1.4f, 1.5f, 2.0f, 3.0f, 2.7f },
    { -1.1f, -0.5f, -0.6f, -0.2f, 0.6f, 0.8f, 1.2f, 1.9f, 1.6f, 0.2f, 1.1f },
    { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
    { 0.6f, 0.8f, 1.3f, 2.0f, 3.1f, 4.5f, 6.5f, 9.5f, 13.3f, 18.6f, 17.5f },
    { -1.7f, -3.1f, -4.4f, -5.7f, -7.6f, -10.3f, -10.1f, -16.5f, -15.5f, -15.2f, -18.8f },
    { 17.7f, 14.6f, 12.2f, 10.3f, 8.8f, 7.8f, 7.1f, 7.1f, 8.0f, 6.8f, 5.9f },
    { 6.1f, 3.8f, 2.4f, 4.0f, 2.2f, 4.1f, 3.9f, 3.6f, 2.6f, 2.4f, 2.2f } };
const float kOffMixed[numKinds][numShapes][kKeys] {
    { { -5.7f, -8.1f, -11.5f, -16.3f, -23.0f, -32.7f, -46.4f, -65.3f, -65.9f, -65.8f, -65.3f },
      { -2.8f, -4.2f, -5.9f, -4.6f, -6.4f, -8.6f, -11.5f, -16.0f, -16.7f, -17.0f, -17.2f },
      { -0.8f, -2.6f, -3.9f, -5.3f, -7.1f, -6.3f, -8.3f, -11.4f, -14.9f, -11.1f, -11.1f } },
    { { -3.8f, -5.4f, -7.6f, -10.8f, -15.2f, -21.6f, -30.7f, -43.6f, -62.1f, -64.6f, -62.8f },
      { -1.0f, -2.7f, -3.8f, -17.4f, -5.0f, -6.0f, -9.0f, -10.1f, -14.5f, -16.0f, -15.9f },
      { -0.8f, -1.8f, -2.8f, -3.9f, -5.3f, -3.9f, -8.9f, -11.0f, -13.5f, -13.9f, -10.9f } },
    { { 201.5f, 201.4f, 201.3f, 201.1f, 200.8f, 200.4f, 200.1f, 199.9f, 200.1f, 201.0f, 201.4f },
      { 22.5f, 22.6f, 23.0f, 23.9f, 25.7f, 28.2f, 30.6f, 32.6f, 34.0f, 35.3f, 37.5f },
      { 38.6f, 33.1f, 28.1f, 23.6f, 19.9f, 16.9f, 14.6f, 13.0f, 12.1f, 12.7f, 11.2f } },
    { { 6.5f, 6.7f, 6.7f, 6.8f, 6.9f, 7.0f, 7.1f, 7.4f, 7.4f, 7.4f, 7.1f },
      { 16.3f, 9.4f, 9.2f, 9.0f, 8.8f, 8.6f, 8.4f, 8.2f, 7.7f, 6.2f, 6.8f },
      { 14.4f, 12.1f, 10.2f, 8.5f, 7.2f, 6.1f, 5.8f, 5.6f, 5.3f, 4.6f, 4.3f } },
    { { 0.4f, 0.6f, 1.0f, 1.5f, 2.3f, 3.4f, 5.0f, 7.3f, 10.3f, 14.8f, 13.8f },
      { 0.1f, 0.1f, 0.2f, 0.3f, 0.6f, -5.3f, 1.0f, 1.5f, 1.7f, 2.9f, 8.7f },
      { -0.1f, -0.2f, -0.2f, 0.2f, 0.5f, 0.6f, 0.9f, 1.4f, 2.0f, 3.0f, 2.6f } },
    { { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
      { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
      { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } } };

const float kMixedLevel[numKinds][numShapes][2] { { { 2.3f, -3.6f }, { 1.1f, -3.9f }, { -12.9f, -2.5f } }, { { -0.2f, -3.1f }, { -0.5f, -3.6f }, { -13.5f, -2.5f } }, { { -1.4f, -5.5f }, { -4.4f, -5.2f }, { -17.7f, -2.2f } }, { { -21.0f, -4.7f }, { -16.1f, -5.5f }, { -33.1f, -3.6f } }, { { -6.3f, -3.0f }, { -14.3f, -2.0f }, { -13.1f, -2.0f } }, { { -3.2f, -1.4f }, { 3.5f, -0.8f }, { -4.5f, 0.4f } } };

struct Peak { double hz, q, gain; };
struct BodySpec { double lowCut, highCut, direct; Peak peaks[5]; };
const BodySpec kBodies[numBodies] {
    {  20, 20000, 1.0, { { 100, 1, 0 }, { 200, 1, 0 }, { 400, 1, 0 }, { 800, 1, 0 }, { 1600, 1, 0 } } },
    {  90,  9000, 0.9, { { 340, 1.2, 0.5 }, { 1150, 1.6, 0.7 }, { 1500, 2.5, 0.5 }, { 2600, 2.0, 0.3 }, { 3700, 3.0, 0.2 } } },
    {  80, 10000, 0.8, { { 420, 1.3, 0.6 }, { 780, 1.8, 0.9 }, { 1250, 2.0, 0.6 }, { 2300, 2.2, 0.5 }, { 3400, 3.0, 0.4 } } },
    { 180, 12000, 0.8, { { 600, 1.0, 0.4 }, { 1200, 1.3, 1.1 }, { 1800, 1.8, 0.8 }, { 2600, 2.0, 0.5 }, { 4200, 2.5, 0.3 } } },
    { 120, 14000, 0.9, { { 500, 1.2, 0.3 }, { 1050, 2.2, 0.8 }, { 2100, 2.5, 0.3 }, { 2900, 3.0, 0.7 }, { 5200, 2.5, 0.3 } } },
    { 180, 11000, 0.35,{ { 275, 9.0, 1.2 }, { 460, 12.0, 1.4 }, { 550, 12.0, 1.5 }, { 1000, 2.0, 0.6 }, { 2600, 1.6, 1.3 } } },
    {  60,  8000, 0.40,{ { 102, 8.0, 1.3 }, { 185, 10.0, 1.5 }, { 230, 9.0, 1.0 }, { 520, 2.0, 0.7 }, { 1400, 1.6, 1.0 } } },
    {  70, 10000, 0.55,{ { 104, 8.0, 1.2 }, { 205, 11.0, 1.4 }, { 400, 9.0, 0.8 }, { 640, 5.0, 0.5 }, { 2300, 1.5, 0.5 } } },
    {  80,  9000, 0.60,{ { 190, 5.0, 1.0 }, { 480, 5.0, 1.0 }, { 900, 5.0, 0.8 }, { 1650, 6.0, 0.6 }, { 3000, 6.0, 0.4 } } } };

enum P { pSound, pPressure, pEmbouchure, pOverblow, pTonguing, pExciter, pColumn, pPlace, pAttack, pRelease, pDamping, pAbsorption,
         pGrowl, pGrowlRate, pThroat, pThroatTune, pScream, pNoise, pNoiseTone, pVibrato, pVibratoRate, pGlide,
         pEnhancer, pEnhancerDepth, pFilter, pCutoff, pResonance, pFilterBreath, pBody, pBodyMix,
         pBreathFrom, pBreathCurve, pWheel, pVoices, pEar, pLevel, numParams };
enum WheelDoes { toVibrato, toGrowl, toEmbouchure, toOverblow, toThroat, toScream };
enum BreathFrom { fromKey, fromKeyAndTouch, fromBreath, fromWheel };

double softPositive (double v, double e) noexcept { return 0.5 * (v + std::sqrt (v * v + e * e)); }

struct Line      // what was pushed last lies one sample back when it is read before the next push
{
    std::vector<float> d; int mask = 0, w = 0;
    void prepare (int n) { int size = 16; while (size < n) size <<= 1; d.assign ((size_t) size, 0.0f); mask = size - 1; w = 0; }
    void clear() noexcept { std::memset (d.data(), 0, d.size() * sizeof (float)); }
    void push (double x) noexcept { w = (w + 1) & mask; d[(size_t) w] = (float) x; }
    double read (double delay) const noexcept              // third order through four points
    {
        const double at = delay - 1.0; const int i = (int) at; const double f = at - i;
        const double a = d[(size_t) ((w - i + 1) & mask)], b = d[(size_t) ((w - i) & mask)], c = d[(size_t) ((w - i - 1) & mask)], e = d[(size_t) ((w - i - 2) & mask)];
        const double fm = f - 1.0, fp = f + 1.0, f2 = f - 2.0;
        return -f * fm * f2 * a / 6.0 + fp * fm * f2 * 0.5 * b - fp * f * f2 * 0.5 * c + fp * f * fm * e / 6.0;
    }
};

struct Swing     // two poles, solved without a delay inside
{
    double g = 0.1, k = 1.0, d = 1.0, s1 = 0.0, s2 = 0.0, bp = 0.0;
    void set (double rate, double hz, double q) noexcept { g = std::tan (kPi * std::clamp (hz, 5.0, rate * 0.45) / rate); k = 1.0 / q; d = 1.0 / (1.0 + g * (g + k)); }
    void clear() noexcept { s1 = s2 = bp = 0.0; }
    double low (double x) noexcept { const double h = (x - (g + k) * s1 - s2) * d; bp = g * h + s1; const double l = g * bp + s2; s1 = g * h + bp; s2 = g * bp + l; return l; }
    double band (double x) noexcept { low (x); return bp * k; }    // 1 at its centre
};

struct Glide { double v = 0.0, step = 0.0, goal = 0.0; void to (double x, double inv, bool now) noexcept { goal = x; if (now) v = x; step = (x - v) * inv; } double next() noexcept { return v += step; } };

struct Noise { unsigned s = 1u; double next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (double) s / 2147483648.0 - 1.0; } };

struct Dials { double v[numParams] {}; };
struct Hands { double bend = 0.0, wheel = 0.0, touch = 0.0, breath = 0.0; };

class Player
{
public:
    void prepare (double rate, int over, unsigned seed)
    {
        base_ = rate; over_ = over; rate_ = rate * over; seed_ = seed;
        near_.prepare ((int) (rate_ / 13.0)); far_.prepare ((int) (rate_ / 13.0)); past_.prepare ((int) (rate_ / 13.0));
        const int len = over * 28; taps_.assign ((size_t) len, 0.0); bank_.assign ((size_t) len * 2, 0.0);
        double sum = 0.0; const double beta = 7.6, fc = 0.452 / over;
        const auto bessel = [] (double x) { double t = 1.0, s = 1.0; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; };
        for (int i = 0; i < len; ++i) { const double t = i - 0.5 * (len - 1), u = 2.0 * t / len; taps_[(size_t) i] = (std::abs (t) < 1e-9 ? 2.0 * fc : std::sin (2.0 * kPi * fc * t) / (kPi * t)) * bessel (beta * std::sqrt (std::max (0.0, 1.0 - u * u))); sum += taps_[(size_t) i]; }
        for (auto& t : taps_) t /= sum;
        still();
    }
    void still() noexcept
    {
        near_.clear(); far_.clear(); past_.clear(); std::fill (bank_.begin(), bank_.end(), 0.0); at_ = 0; reed_.clear(); throat_.clear(); flow_ = drop_ = sNear_ = sFar_ = sJet_ = sNoise_ = sThin_ = heard_ = loud_ = 0.0; bz1_ = bz2_ = 0.0;
        for (auto& p : body_) p.clear(); filter_.clear(); hp_ = lp_ = hp2_ = 0.0; air1_ = air2_ = 0.0; asleep_ = true; first_ = true; gate_ = false; slipping_ = false; fade_ = 1.0; waiting_ = false; mute_ = 1.0; swap_ = false; noise_.s = seed_; ear_ = 0.0; band_.clear(); lastBand_ = 0.0; since_ = 0; crossings_ = 0; quiet_ = 0; settle_ = 0.0; growlPhase_ = vibPhase_ = 0.0; vibIn_ = 0.0; pulse_ = 1.0; age_ = 1.0e9; wander_ = 0.0; steady_ = calm_ = kick_ = heardAll_ = heardTwo_ = heardThree_ = margin_ = lastRel_ = 0.0; setHole (100.0, 0.0);
    }
    bool asleep() const noexcept { return asleep_; }
    bool gate() const noexcept   { return gate_; }
    double breath() const noexcept { return air2_; }
    double cents() const noexcept { return ear_; }
    double hz() const noexcept { return hz_; }
    bool halfTube() const noexcept { return shape_ == cylinder && ex_.kind != jet; }

    // A key. Bound to the one before it (legato) only the length of the column changes.
    void start (double note, double hard, bool bound) noexcept
    {
        hard_ = hard; gate_ = true;
        if (asleep_) { note_ = goal_ = note; asleep_ = false; first_ = true; fade_ = 1.0; bound = false; ear_ = 0.0; }
        else if (note != goal_) { goal_ = note; waiting_ = true; glideTo_ = -1.0; }
        if (! bound) { age_ = 0.0; vibIn_ = 0.0; settle_ = 1.0; }
        lead_ = firm_ = 0.0;                               // what it took to hold the note before does not count for this one
        if (! bound || ex_.kind == pluck) { pulse_ = 0.0; pulseSize_ = hard * (bound ? 0.5 : 1.0); }
        quiet_ = 0;
    }
    void stop() noexcept { gate_ = false; }

    void awake (const Dials& dial, const Hands& hand, double detuneCents) noexcept { if (! asleep_) tick (dial, hand, detuneCents * 0.01); }
    void tick (const Dials& dial, const Hands& hand, double detune) noexcept
    {
        const auto& v = dial.v; const double inv = 1.0 / (kTick * over_), dt = kTick / base_;
        // Another sound, exciter or column: out in 4 ms, changed in silence, and in again.
        const int want[4] { (int) v[pSound], (int) v[pExciter], (int) v[pColumn], (int) v[pBody] };
        if (std::memcmp (want, have_, sizeof want) != 0) { if (first_ || asleep_) take (want); else swap_ = true; }
        if (swap_) { mute_ = std::max (0.0, mute_ - dt / 0.004); if (mute_ <= 0.0 && std::memcmp (want, have_, 3 * sizeof (int)) == 0) take (want);      // only the body: the column goes on
            else if (mute_ <= 0.0) { const bool g = gate_; const double goal = goal_, hard = hard_; still(); take (want); mute_ = 0.0; if (g) start (goal, hard, false); else return; } }
        else mute_ = std::min (1.0, mute_ + dt / 0.004);
        const auto& sound = kVoicings[have_[0]];

        // Hands
        const int wheelDoes = (int) v[pWheel]; const auto wheel = [&] (int what) { return wheelDoes == what && (int) v[pBreathFrom] != fromWheel ? hand.wheel : 0.0; };
        const double press = v[pPressure] / 100.0, emb = std::clamp (v[pEmbouchure] / 100.0 + wheel (toEmbouchure), -1.0, 1.0), over = std::clamp (v[pOverblow] / 100.0 + wheel (toOverblow), 0.0, 1.0);
        const double growl = std::clamp (v[pGrowl] / 100.0 + wheel (toGrowl), 0.0, 1.0), throat = std::clamp (v[pThroat] / 100.0 + wheel (toThroat), 0.0, 1.0), scream = std::clamp (v[pScream] / 100.0 + wheel (toScream), 0.0, 1.0), tongue = v[pTonguing] / 100.0;

        // Breath: a curve of what plays it, then the inertia of the chest
        double level = 0.0;
        switch ((int) v[pBreathFrom]) { case fromBreath: level = hand.breath; break; case fromWheel: level = hand.wheel; break; case fromKeyAndTouch: level = std::max (hard_, 0.0) + (1.0 - hard_) * hand.touch; break; default: level = hard_; }
        level = std::pow (std::clamp (level, 0.0, 1.0), std::exp2 (-v[pBreathCurve] / 60.0)); if ((int) v[pBreathFrom] <= fromKeyAndTouch) level = 0.12 + 0.88 * level;
        const double aim = gate_ ? level : 0.0, time = (aim > air1_ ? v[pAttack] * sound.attack / 100.0 : v[pRelease] * sound.release / 100.0) * 0.001;
        const double ka = 1.0 - std::exp (-dt / std::max (0.0004, time * 0.35)); air1_ += ka * (aim - air1_); air2_ += ka * (air1_ - air2_); age_ += dt;
        // Tongue: holds the reed while the pressure rises behind it, then lets go
        const double held = 0.002 + 0.010 * tongue, burst = age_ > held ? std::exp (-(age_ - held) / 0.022) : 0.0, reedFree = ex_.kind == pluck ? 1.0 : std::clamp ((age_ - held * 0.5) / 0.0025, 1.0 - std::min (1.0, tongue * 1.6), 1.0);

        // Pitch
        const double glide = v[pGlide] * 0.001;
        bool jump = first_;
        if (waiting_ && glide <= 0.0005 && fade_ >= 1.0) { oldNear_ = dNear_.v; oldFar_ = dFar_.v; note_ = goal_; fade_ = 0.0; settle_ = 1.0; waiting_ = false; jump = true; }   // a finger: one hole closes while another opens
        else if (waiting_ && glide > 0.0005) { if (glideTo_ != goal_) { slope_ = (goal_ - note_) / glide; glideTo_ = goal_; } note_ += slope_ * dt; if ((goal_ - note_) * slope_ <= 0.0) { note_ = goal_; waiting_ = false; glideTo_ = -1.0; } }
        vibPhase_ += dt * v[pVibratoRate] * (1.0 + 0.06 * wander_); if (vibPhase_ >= 1.0) { vibPhase_ -= 1.0; wander_ = noise_.next(); }
        vibIn_ = std::min (1.0, vibIn_ + dt / 0.45); const double vib = std::sin (2.0 * kPi * vibPhase_) * (v[pVibrato] * vibIn_ + 35.0 * wheel (toVibrato));
        const double played = note_ + hand.bend + detune + vib * 0.01, moved = played - lastPlayed_; lastPlayed_ = played; steady_ = std::abs (moved) > 0.004 ? 0.0 : steady_ + dt;
        const double wanted = std::clamp (hertz (played), 14.0, 6500.0); hz_ = wanted;
        listen (wanted, v[pEar]);
        const double f0 = wanted * std::exp2 ((ear_ - offAt (note_ + hand.bend) + (ex_.kind == lips ? 46.0 : ex_.kind == doubleReed ? 22.0 : 0.0) * settle_) / 1200.0), period = rate_ / f0;

        // Column: losses first, because their delay has to come off its length
        // Did the octave or the twelfth come instead of the note? Then the wave repeats within half or a third of its period, and
        // the player gives way until the first partial stands. The same at every start, while the breath still rises.
        half_ = 0.5 * period; kHear_ = 1.0 - std::exp (-f0 / (2.0 * base_)); const bool astray = over <= 0.02 && heardAll_ > 1.0e-7 && std::min (heardTwo_, heardThree_) < 0.15 * heardAll_ && fade_ >= 1.0 && gate_;
        if (astray) { lead_ = std::min (1.0, lead_ + dt * f0 / 2.0); firm_ = std::min (1.0, firm_ + dt * f0 / 8.0); } else lead_ = std::max (0.0, lead_ - dt * f0 / 16.0);
        if (air2_ > 0.8 * aim) settle_ = std::max (0.0, settle_ - dt * f0 / 16.0);
        const double w = 2.0 * kPi * f0 / rate_, cw = std::cos (w), sw = std::sin (w), damp = std::exp2 (1.4 * v[pDamping] / 100.0), absorb = std::exp2 (-2.6 * v[pAbsorption] / 100.0);
        const bool two = shape_ != cylinder; double left; if (col_.ring > 0.0) { const double ring = gate_ || ex_.kind != pluck ? col_.ring * (ex_.kind == bow && shape_ == string && f0 < 220.0 ? std::pow (f0 / 220.0, 0.35) : std::sqrt (220.0 / f0)) / damp : col_.ring; const double r = gate_ ? ring : std::min (ring, 0.0025 * v[pRelease] * sound.release / 100.0); left = std::pow (10.0, (two || ex_.kind == jet ? -3.0 : -1.5) / (f0 * std::max (r, 0.02))); } else left = std::max (0.4, 1.0 - (1.0 - col_.loop) * damp);
        const bool open = ! two && ex_.kind == jet;
        // Lips and jets do not slide between the partials, they jump: the note, the next one, the one after it
        const double which = over < 0.2 ? 1.0 : over < 0.7 ? (two || open ? 2.0 : 3.0) : (two || open ? 3.0 : 5.0);
        double farHz = std::max (col_.farHz * absorb, over > 0.02 ? 6.0 * f0 : 1.1 * f0) , nearHz = std::max (col_.nearHz * std::min (1.0, absorb * 1.5), 2.0 * f0); 
        Low a, b; for (int tries = 0; tries < 6; ++tries) { a.set (rate_, nearHz, cw, sw); b.set (rate_, farHz, cw, sw); if (left < 0.9993 * b.size * (two || open ? a.size : 1.0)) break; farHz *= 1.6; nearHz *= 1.4; }
        const double sizes = b.size * (two || open ? a.size : 1.0); gainFar_.to (std::min (0.9996, left / sizes), inv, first_); kNear_ = a.k; kFar_ = b.k;
        // A small hole lets the first partial out where it is not wanted; the other way round it gets a start over the higher ones
        const double favour = col_.keep + 2.0 * settle_ + 14.0 * std::max (lead_, 0.7 * firm_); if (ex_.kind != pluck) setHole (f0, over > 0.02 ? (ex_.kind == jet || ex_.kind == lips ? 5.0 : ex_.kind == bow ? 7.0 : 14.0) * std::pow (over, 0.7) : -favour);
        place_ = std::clamp (col_.place * std::pow (f0 / 220.0, col_.follow) * std::exp2 (v[pPlace] / 100.0), 0.03, 0.48);
        const double whole = open || two ? period : 0.5 * period;
        double dn = 2.0, df; if (two) { dn = std::max (2.05, place_ * period - a.lag); df = whole - dn - a.lag - b.lag; } else df = whole - b.lag - (open ? a.lag : 0.0);
        dNear_.to (dn, inv, jump); dFar_.to (std::max (df, 2.05), inv, jump);
        fadeStep_ = fade_ < 1.0 ? inv * dt / (0.004 + 1.2 / f0) : 0.0;

        // Exciter
        growlPhase_ += dt * v[pGrowlRate]; if (growlPhase_ >= 1.0) { growlPhase_ -= 1.0; growlSize_ = 1.0 + 0.25 * noise_.next(); }
        const double air = air2_ * std::exp2 (0.75 * press) * (1.0 + 0.55 * tongue * burst) * (1.0 + growl * 0.55 * growlSize_ * std::sin (2.0 * kPi * growlPhase_)) * (1.0 + 0.0008 * vib) * (1.0 + 0.35 * scream);
        const double blown = std::min (1.45, std::max (0.0, air)), mouth = ex_.low * std::min (1.0, blown / 0.10) + (ex_.high - ex_.low) * blown;
        double push = mouth, opening = ex_.open, rest = ex_.rest;
        switch (ex_.kind)
        {
            case singleReed: case doubleReed:
            {
                const double gap = std::exp2 (-0.9 * emb); opening *= std::sqrt (gap) * reedFree * (two ? 1.0 + 0.4 * settle_ : 1.0); push = std::min (mouth / gap, 0.97);
                reed_.set (rate_, std::max (ex_.own * std::exp2 (0.5 * emb), (over > 0.02 ? 12.0 : 5.0) * f0), ex_.q * (1.0 + 2.5 * scream)); break;
            }
            case lips:
            {
                opening *= reedFree * (1.0 + 0.8 * settle_); rest *= std::exp2 (-1.2 * emb);
                reed_.set (rate_, f0 * ex_.own * which * std::exp2 (0.12 * emb), ex_.q); break;
            }
            case jet:
            {
                const double speed = std::pow (std::max (blown, 0.05) / 0.83, 0.15); const double travel = ex_.own * std::exp2 (-0.5 * emb) / (which * speed);
                Low j; j.set (rate_, which > 1.0 ? 1.8 * which * f0 : 4.0 * f0 + 1500.0, cw, sw); kJet_ = j.k; travel_.to (std::max (2.05, travel * period - j.lag), inv, first_); break;
            }
            case bow:
            {
                push = mouth * std::min (1.0, blown * 6.0); opening = two ? ex_.open * std::exp2 (1.6 * emb) * (1.0 + 0.8 * tongue * burst) * 4.0 / place_ : ex_.open * std::exp2 (1.6 * emb) * 6.0; break;
            }
            case pluck: default:
            {
                const double ms = ex_.own * std::exp2 (-1.3 * emb - 1.2 * (tongue - 0.4)) * (1.3 - 0.5 * pulseSize_); pulseStep_ = 1.0 / std::max (6.0, std::min (ms * 0.001 * rate_, 0.45 * period)); push = 0.0; break;
            }
        }
        calm_ += (1.0 - std::exp (-dt / 0.008)) * (push - calm_); kick_ = ex_.kind == jet ? push - calm_ : 0.0; push_.to (push, inv, first_); open_.to (opening, inv, first_); rest_ = rest;
        noiseSize_ = 3.0 * std::sqrt (rate_ / 192000.0) * (ex_.noise * std::exp2 (2.0 * std::min (0.0, v[pNoise] / 100.0)) * (v[pNoise] <= -99.0 ? 0.0 : 1.0) + 0.16 * std::max (0.0, v[pNoise] / 100.0)) * (1.0 + 6.0 * tongue * burst) * std::min (1.0, blown * 2.0);
        kNoise_ = 1.0 - std::exp (-2.0 * kPi * v[pNoiseTone] / rate_); kThin_ = 1.0 - std::exp (-2.0 * kPi * 600.0 / rate_);
        throatSize_.to (throat * 5.0, inv, first_); throat_.set (rate_, v[pThroatTune], 5.0);
        screamSize_.to (scream * scream * 4.0, inv, first_); screamAt_.to (std::max (3.0, period * 0.618), inv, first_);

        // After the column
        const double strength = ex_.kind == pluck ? 1.0 : 0.18 + 0.82 * std::min (1.2, air2_ * std::exp2 (0.4 * press)); out_.to (std::pow (10.0, (level_ + tilt_ * std::log2 (f0 / 261.6) + 9.0 * std::max (lead_, 0.7 * firm_) - (ex_.kind == pluck ? 0.0 : 9.0 * scream)) / 20.0) * strength * mute_ * mute_, inv, first_);
        enhance_.to (v[pEnhancer] / 100.0, inv, first_); depth_ = 0.6 + v[pEnhancerDepth] * 0.065; loud_ += (1.0 - std::exp (-dt / 0.03)) * (std::sqrt (heard_ / (kTick * over_)) - loud_); heard_ = 0.0;
        filterKind_ = (int) v[pFilter]; const double cut = std::clamp (v[pCutoff] * std::exp2 (v[pFilterBreath] * (air2_ - 0.5)), 30.0, base_ * 0.44); filter_.set (base_, cut, 0.6 * std::pow (20.0, v[pResonance] / 100.0));
        filterMix_ += (1.0 - std::exp (-dt / 0.008)) * ((filterKind_ > 0 ? 1.0 : 0.0) - filterMix_); if (filterKind_ > 0) filterWas_ = filterKind_; bodyMix_ = v[pBodyMix] / 100.0 * sound.bodyMix;
        first_ = false;
        if (! gate_ && air2_ < 1.0e-4 && loud_ < 2.0e-6) { if (++quiet_ > 200) asleep_ = true; } else quiet_ = 0;
        if (! std::isfinite (sFar_) || ! std::isfinite (loud_)) still();
    }

    void run (float* out, int n) noexcept
    {
        if (first_) { std::fill (out, out + n, 0.0f); return; }                // a key between two ticks waits for the next one
        const bool two = shape_ != cylinder, open = ! two && ex_.kind == jet; const auto kind = ex_.kind; const double share = two ? 0.5 : 1.0, steep = col_.steep * rate_ / std::max (hz_, 30.0);
        const auto& pick = pick_; const int len = (int) taps_.size(); const auto& box = kBodies[bodyKind_];
        for (int i = 0; i < n; ++i)
        {
            for (int o = 0; o < over_; ++o)
            {
                // What comes back from both ends
                const double dn = dNear_.next(), df = dFar_.next(), gf = gainFar_.next(); double eFar = far_.read (df), eNear = 0.0;
                if (steep > 0.0) eFar = far_.read (std::max (2.0, df - steep * std::clamp (eFar, -1.5, 1.5)));      // loud waves travel faster where the pressure is high
                if (fade_ < 1.0) { fade_ = std::min (1.0, fade_ + fadeStep_); const double m = fade_ * fade_ * (3.0 - 2.0 * fade_); mix_ = m; eFar = m * eFar + (1.0 - m) * far_.read (oldFar_); } else mix_ = 1.0;
                sFar_ += kFar_ * (eFar - sFar_); const double b = -gf * hole (sFar_); double a = 0.0;
                if (two) { eNear = near_.read (dn); if (mix_ < 1.0) eNear = mix_ * eNear + (1.0 - mix_) * near_.read (oldNear_); sNear_ += kNear_ * (eNear - sNear_); a = -0.9995 * sNear_; }
                else if (open) { sNear_ += kNear_ * (b - sNear_); a = -0.9995 * sNear_; }
                const double coming = two ? a + b : 2.0 * b;

                // The air in front of it
                sNoise_ += kNoise_ * (noise_.next() - sNoise_); sThin_ += kThin_ * (sNoise_ - sThin_); const double hiss = (sNoise_ - sThin_) * noiseSize_;
                const double tract = throatSize_.next() * throat_.band (flow_), wild = screamSize_.next(), wildAt = screamAt_.next();
                double push = push_.next(), x = coming; const double opening = open_.next(); if (wild > 1.0e-6) push += wild * push_.v * std::tanh (3.0 * past_.read (wildAt));

                switch (kind)
                {
                    case singleReed: case doubleReed: case lips:
                    {
                        // Flow through a gap: the gap from the reed's own movement, the drop across it in closed form
                        const double lean = kind == lips ? drop_ : 1.0 - drop_ - ex_.duct * flow_ * flow_, y = reed_.low (std::clamp (lean, -4.0, 4.0));
                        const double gap = std::min (kind == lips ? softPositive (rest_ + y, 0.03) : softPositive (y, 0.07), 2.5), full = push + hiss - tract - coming, c = share * opening * gap, s = 0.5 * (std::sqrt (c * c + 4.0 * std::abs (full)) - c);
                        drop_ = full < 0.0 ? -s * s : s * s; flow_ = (full < 0.0 ? -s : s) * opening * gap; x = coming + share * flow_; break;
                    }
                    case jet:
                    {
                        const double tr = travel_.next(), steer = past_.read (tr); sJet_ += kJet_ * (steer - sJet_);
                        const double lean = opening / std::max (push, 0.02), bend = std::tanh (-sJet_ * lean + hiss * 2.0 * std::min (1.0, push / 0.05) - rest_), base = std::tanh (rest_); flow_ = push * (bend + base + hiss - tract) + 0.4 * kick_;
                        x = two ? coming + share * flow_ : a + flow_; break;
                    }
                    case bow:
                    {
                        // Stick or slip; between the two it stays with what it did before
                        constexpr double sticks = 0.8, slides = 0.3; const double speed = push * (1.0 + 2.0 * hiss) - tract * push, d = speed - coming, size = std::abs (d), force = opening * push * share, soft = 0.6 * push + 0.004;
                        const double free = size - force * slides, grip = force * (sticks - slides), p = soft - free, disc = p * p - 4.0 * soft * (grip - free), slip = disc > 0.0 ? 0.5 * (std::sqrt (disc) - p) : -1.0;
                        const double over = slipping_ ? disc : size - force * sticks; const bool was = slipping_; slipping_ = slipping_ ? slip > 0.0 : over > 0.0 && slip > 0.0;
                        double rel = slipping_ ? slip : 0.0; if (was != slipping_) { const double part = std::clamp (std::abs (over) / (std::abs (over) + std::abs (margin_) + 1.0e-12), 0.0, 1.0); rel = was ? (1.0 - part) * lastRel_ : part * slip; }
                        margin_ = slipping_ ? disc : size - force * sticks; lastRel_ = slipping_ ? slip : 0.0; if (d < 0.0) rel = -rel; x = push > 1.0e-5 ? speed - rel : coming; flow_ = (x - coming) / share; break;
                    }
                    case pluck: default:
                        flow_ = -tract; if (pulse_ < 1.0) { pulse_ += pulseStep_; flow_ += pulse_ < 1.0 ? pulseSize_ * (1.0 - std::cos (2.0 * kPi * pulse_)) * (1.0 + 0.3 * sNoise_) : 0.0; } flow_ += wild * std::tanh (2.0 * past_.read (wildAt)) * 0.02; x = coming + share * flow_; break;
                }
                const double toFar = std::clamp (open ? x : x - b, -9.0, 9.0), toNear = std::clamp (x - a, -9.0, 9.0);
                far_.push (toFar); if (two) near_.push (toNear); past_.push (open ? toFar - b : x);

                // Where it is heard, and the enhancer: the sound itself drives the phase of a sine
                double y = pick.near * eNear * placeGain_ + pick.bell * (eFar - sFar_) * 2.0 + pick.inside * eFar + pick.junction * x; heard_ += y * y;
                const double en = enhance_.next(); if (en > 1.0e-5) y += en * (1.4 * loud_ * (std::sin (depth_ * y / (1.6 * loud_ + 1.0e-6) + 0.7) - 0.644) - y);
                y *= out_.next(); bank_[(size_t) at_] = bank_[(size_t) (at_ + len)] = y; if (++at_ == len) at_ = 0;
            }
            double y = 0.0; const double* q = bank_.data() + at_; for (int k = 0; k < len; ++k) y += taps_[(size_t) k] * q[k];
            { const double here = past_.read (1.0), two_ = here - past_.read (1.0 + half_), three = here - past_.read (1.0 + half_ * 2.0 / 3.0); band_.band (here); const double part = here - past_.read (1.0 + half_ * 0.274); heardAll_ += kHear_ * (part * part - heardAll_); heardTwo_ += kHear_ * (two_ * two_ - heardTwo_); heardThree_ += kHear_ * (three * three - heardThree_); }
            since_ += 1.0; if (lastBand_ < 0.0 && band_.bp >= 0.0) crossed (lastBand_ / (lastBand_ - band_.bp)); lastBand_ = band_.bp;
            hp_ += kLow_ * (y - hp_); const double dry = y - hp_; double wet = box.direct * dry; for (size_t k = 0; k < 5; ++k) if (box.peaks[k].gain > 0.0) wet += box.peaks[k].gain * body_[k].band (dry);
            hp2_ += kCut_ * (wet - hp2_); wet -= hp2_; lp_ += kTop_ * (wet - lp_); y = dry + bodyMix_ * (lp_ - dry);
            if (filterMix_ > 1.0e-4) { const double l = filter_.low (y), m = filter_.bp, h = y - filter_.k * m - l; y += filterMix_ * ((filterWas_ == 1 ? l : filterWas_ == 2 ? m * filter_.k : filterWas_ == 3 ? h : l + h) - y); }
            out[i] = (float) y;
        }
    }

private:
    struct Low { double k = 1.0, size = 1.0, lag = 0.0; void set (double rate, double hz, double c, double s) noexcept { k = 1.0 - std::exp (-2.0 * kPi * std::min (hz, 0.4 * rate) / rate); const double p = 1.0 - k, re = 1.0 - p * c, im = p * s; size = k / std::sqrt (re * re + im * im); lag = std::atan2 (im, re) / std::atan2 (s, c); } };

    void take (const int want[4]) noexcept
    {
        std::memcpy (have_, want, sizeof have_); const auto& s = kVoicings[want[0]]; ex_ = want[1] > 0 && want[1] - 1 != s.ex.kind ? kOwnExciter[want[1] - 1] : s.ex; col_ = want[2] > 0 && want[2] - 1 != s.col.shape ? kOwnColumn[want[2] - 1] : s.col;
        const bool mixed = ex_.kind != s.ex.kind || col_.shape != s.col.shape; shape_ = col_.shape; pick_ = col_.shape == s.col.shape ? s.pick : col_.shape == string ? kFromBridge : kFromBell; if (ex_.kind == pluck && col_.ring < 2.0) col_.ring = 3.0;
        if (mixed && col_.shape == string && ex_.kind != bow && ex_.kind != pluck) { col_.place = std::max (col_.place, 0.24); col_.ring = std::min (col_.ring, 0.5); }   // air needs a wider grip on a string
        if (mixed && ex_.kind == bow && col_.shape == cylinder) { ex_.open = 0.18; col_.ring = 0.15; }
        level_ = mixed ? kMixedLevel[ex_.kind][col_.shape][0] : s.level; tilt_ = mixed ? kMixedLevel[ex_.kind][col_.shape][1] : s.tilt; off_ = mixed ? kOffMixed[ex_.kind][col_.shape] : kOff[want[0]]; bodyKind_ = want[3] > 0 ? want[3] - 1 : s.body; const auto& box = kBodies[bodyKind_];
        for (size_t k = 0; k < 5; ++k) body_[k].set (base_, box.peaks[k].hz, box.peaks[k].q); const auto pole = [&] (double hz) { return 1.0 - std::exp (-2.0 * kPi * std::min (hz, base_ * 0.45) / base_); };
        kLow_ = pole (18.0); kCut_ = pole (box.lowCut); kTop_ = pole (box.highCut); placeGain_ = ex_.kind == bow ? 2.0 * col_.place : 1.0; swap_ = false;
    }
    double offAt (double note) const noexcept { const double p = std::clamp ((note - kFirstKey) / kKeyStep, 0.0, kKeys - 1.001); const int i = (int) p; return off_[i] + (p - i) * (off_[i + 1] - off_[i]); }

    void setHole (double f0, double db) noexcept           // a dip at the first partial, or everywhere else; no phase there
    {
        holeOn_ = std::abs (db) > 0.02; if (! holeOn_) { hb0_ = 1.0; hb1_ = hb2_ = ha1_ = ha2_ = 0.0; if (bz1_ != 0.0) bz1_ = bz2_ = 0.0; return; }
        const double w = 2.0 * kPi * f0 / rate_, c = std::cos (w), al = std::sin (w) / 2.4, g = std::pow (10.0, -db / 40.0), a0 = 1.0 + al / g, all = db < 0.0 ? 1.0 / (g * g) : 1.0; ha1_ = -2.0 * c / a0; ha2_ = (1.0 - al / g) / a0; hb0_ = all * (1.0 + al * g) / a0; hb1_ = all * ha1_; hb2_ = all * (1.0 - al * g) / a0;
    }
    double hole (double x) noexcept { if (! holeOn_) return x; const double y = hb0_ * x + bz1_; bz1_ = hb1_ * x - ha1_ * y + bz2_; bz2_ = hb2_ * x - ha2_ * y; return y; }

    // The player's ear: counts periods of the first partial and pulls the note back, no further than it is allowed to.
    void listen (double wanted, double reach) noexcept
    {
        band_.set (base_, wanted, 2.5); if (reach <= 0.0) { ear_ = 0.0; return; }
        if (crossings_ >= 4 && spanned_ > 0.02 * base_)
        {
            const double cents = 1200.0 * std::log2 (crossings_ * base_ / spanned_ / wanted); if (std::abs (cents) < 120.0 && steady_ > 0.08 && loud_ > 1.0e-3) ear_ = std::clamp (ear_ - 0.45 * cents, -reach, reach);
            crossings_ = 0; spanned_ = 0.0;
        }
    }
    void crossed (double part) noexcept { const double span = since_ - 1.0 + part; if (std::abs (span * hz_ / base_ - 1.0) < 0.12) { ++crossings_; spanned_ += span; } else { crossings_ = 0; spanned_ = 0.0; } since_ = 1.0 - part; }

    double base_ = 48000.0, rate_ = 192000.0; int over_ = 4; unsigned seed_ = 1u;
    Line near_, far_, past_; Swing reed_, throat_, filter_, band_; std::array<Swing, 5> body_; std::vector<double> taps_, bank_; int at_ = 0;
    int have_[4] { -1, -1, -1, -1 }; Exciter ex_ = kOwnExciter[0]; Column col_ = kOwnColumn[0]; Pick pick_ = kFromBell; Shape shape_ = cylinder; int bodyKind_ = 0; const float* off_ = kOff[0];
    Glide dNear_, dFar_, gainFar_, push_, open_, travel_, throatSize_, screamSize_, screamAt_, out_, enhance_;
    double kNear_ = 1, kFar_ = 1, kJet_ = 1, kNoise_ = 1, kThin_ = 0, kLow_ = 0, kCut_ = 0, kTop_ = 1, noiseSize_ = 0, rest_ = 0, place_ = 0.1, placeGain_ = 1, depth_ = 1, bodyMix_ = 1, filterMix_ = 0; int filterKind_ = 0, filterWas_ = 1;
    double level_ = 0, tilt_ = 0, lead_ = 0, firm_ = 0, half_ = 50, kHear_ = 0.01, heardAll_ = 0, heardTwo_ = 0, heardThree_ = 0, margin_ = 0, lastRel_ = 0, flow_ = 0, drop_ = 0, sNear_ = 0, sFar_ = 0, sJet_ = 0, sNoise_ = 0, sThin_ = 0, heard_ = 0, loud_ = 0, hp_ = 0, hp2_ = 0, lp_ = 0;
    bool holeOn_ = false; double hb0_ = 1, hb1_ = 0, hb2_ = 0, ha1_ = 0, ha2_ = 0, bz1_ = 0, bz2_ = 0;
    double note_ = 60, goal_ = 60, hard_ = 0.8, hz_ = 261.6, lastPlayed_ = 60, slope_ = 0, glideTo_ = -1, air1_ = 0, air2_ = 0, age_ = 1.0e9, vibPhase_ = 0, vibIn_ = 0, wander_ = 0, growlPhase_ = 0, growlSize_ = 1, settle_ = 0, steady_ = 0, calm_ = 0, kick_ = 0;
    double fade_ = 1, fadeStep_ = 0, mix_ = 1, oldNear_ = 2, oldFar_ = 2, mute_ = 1, pulse_ = 1, pulseStep_ = 0.01, pulseSize_ = 0;
    double ear_ = 0, lastBand_ = 0, spanned_ = 0, since_ = 0; int crossings_ = 0, quiet_ = 0;
    bool asleep_ = true, first_ = true, gate_ = false, slipping_ = false, waiting_ = false, swap_ = false; Noise noise_;
};

class BreathAndBore final : public Instrument
{
public:
    void prepare (double rate, int maxBlock) override
    {
        base_ = rate; const int over = rate < 60000.0 ? 8 : rate < 120000.0 ? 4 : 2; players_[0].prepare (rate, over, 0x51F15EEDu); players_[1].prepare (rate, over, 0x2545F491u); (void) maxBlock; reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        for (auto& p : players_) p.still(); keys_.clear(); std::fill (std::begin (down_), std::end (down_), false); pedal_ = false; hands_ = held_ = {}; left_ = 0; for (int i = 0; i < numParams; ++i) dials_.v[i] = want_[i]; gain_.to (std::pow (10.0, want_[pLevel] / 20.0), 1.0, true); slot_[0] = slot_[1] = -1; voices_ = (int) want_[pVoices]; wide_ = 0.0;
    }
    void setParameter (int i, float v) noexcept override { if (i >= 0 && i < numParams) want_[i] = std::isfinite (v) ? (double) v : 0.0; }
    double tailSeconds() const noexcept override { return 6.0; }
    int numReadouts() const noexcept override { return 3; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Breath %" : i == 1 ? "Column cm" : "Lip correction cents"; }
    float readout (int i) const noexcept override { return i >= 0 && i < 3 ? shown_[(size_t) i].load (std::memory_order_relaxed) : 0.0f; }

protected:
    KeyTouch perKey_; int heard_[2] { -1, -1 };      // the key that each player had last
    void event (const NoteEvent& e) noexcept override
    {
        perKey_.event (e);
        using K = NoteEvent::Kind; const int note = e.note & 127;
        switch (e.kind)
        {
            case K::on:         { bool legato = false; for (const bool d : down_) legato = legato || d; down_[note] = true; keys_.on (note, e.value); play (note, e.value, legato); break; }
            case K::off:        down_[note] = false; if (! pedal_) { keys_.off (note); let(); } break;
            case K::sustain:    pedal_ = e.value >= 0.5f; if (! pedal_) { for (int i = 0; i < 128; ++i) if (! down_[i]) keys_.off (i); let(); } break;
            case K::bend:       hands_.bend = std::clamp ((double) e.value, -48.0, 48.0); break;
            case K::modulation: hands_.wheel = std::clamp ((double) e.value, 0.0, 1.0); break;
            case K::breath:     hands_.breath = std::clamp ((double) e.value, 0.0, 1.0); break;
            case K::pressure: case K::keyPressure: hands_.touch = std::clamp ((double) e.value, 0.0, 1.0); break;
            case K::allOff:     keys_.clear(); std::fill (std::begin (down_), std::end (down_), false); pedal_ = false; for (auto& p : players_) p.stop(); slot_[0] = slot_[1] = -1; break;
            default: break;
        }
    }
    void render (float* l, float* r, int n) noexcept override
    {
        float one[kTick], two[kTick];
        for (int at = 0; at < n;)
        {
            if (left_ == 0) { tick(); left_ = kTick; }
            const int m = std::min (left_, n - at); const bool a = ! players_[0].asleep(), b = ! players_[1].asleep(); if (a) players_[0].run (one, m); if (b) players_[1].run (two, m);
            for (int i = 0; i < m; ++i)
            {
                const double g = gain_.next(); if (! a && ! b) continue; const double x = a ? one[i] : 0.0, y = b ? two[i] : 0.0;
                l[at + i] += (float) soft (g * (x * (1.0 + wide_) + y * (1.0 - wide_))); r[at + i] += (float) soft (g * (x * (1.0 - wide_) + y * (1.0 + wide_)));
            }
            at += m; left_ -= m;
        }
    }

private:
    static double soft (double v) noexcept { const double a = std::abs (v); return a <= 0.7 ? v : std::copysign (0.7 + 0.6 * std::tanh ((a - 0.7) / 0.6), v); }
    void play (int note, double hard, bool legato) noexcept
    {
        if (voices_ == 1)
        {
            int s = slot_[0] == note ? 0 : slot_[1] == note ? 1 : slot_[0] < 0 ? 0 : slot_[1] < 0 ? 1 : -1; const bool fresh = s >= 0; if (s < 0) s = older_; slot_[s] = note; older_ = 1 - s; players_[(size_t) s].start (note, hard, ! fresh && legato); return;
        }
        slot_[0] = note; players_[0].start (note, hard, legato && players_[0].gate()); if (voices_ == 2) { slot_[1] = note; players_[1].start (note, hard, legato && players_[1].gate()); }
    }
    // A key was let go: the ones still down get their voice back without a new tongue.
    void let() noexcept
    {
        if (voices_ == 1)
        {
            for (int s = 0; s < 2; ++s) if (slot_[s] >= 0 && ! keys_.holds (slot_[s])) { const int back = keys_.lastBut (slot_[1 - s]); if (back >= 0) { slot_[s] = back; players_[(size_t) s].start (back, keys_.hard(), true); } else { slot_[s] = -1; players_[(size_t) s].stop(); } }
            return;
        }
        if (! keys_.any()) { for (auto& p : players_) p.stop(); slot_[0] = slot_[1] = -1; return; }
        if (slot_[0] != keys_.last()) { slot_[0] = keys_.last(); players_[0].start (slot_[0], keys_.hard(), true); if (voices_ == 2) { slot_[1] = slot_[0]; players_[1].start (slot_[0], keys_.hard(), true); } }
    }
    void tick() noexcept
    {
        const double dt = kTick / base_, k = 1.0 - std::exp (-dt / 0.012), quick = 1.0 - std::exp (-dt / 0.004); const bool idle = players_[0].asleep() && players_[1].asleep();
        for (int i = 0; i < numParams; ++i) { const bool named = i == pSound || i == pExciter || i == pColumn || i == pFilter || i == pBody || i == pBreathFrom || i == pWheel || i == pVoices; dials_.v[i] = named || idle ? want_[i] : dials_.v[i] + k * (want_[i] - dials_.v[i]); }
        const auto near = [&] (double& at, double to, double c) { at = idle ? to : at + c * (to - at); }; near (held_.bend, hands_.bend, quick); near (held_.wheel, hands_.wheel, k); near (held_.touch, hands_.touch, k); near (held_.breath, hands_.breath, quick);
        if ((int) want_[pVoices] != voices_) { voices_ = (int) want_[pVoices]; players_[1].stop(); slot_[1] = -1; older_ = 0; if (keys_.any() && voices_ != 1) { slot_[0] = keys_.last(); players_[0].start (slot_[0], keys_.hard(), true); } }
        gain_.to (std::pow (10.0, dials_.v[pLevel] / 20.0), 1.0 / kTick, idle); const double wide = voices_ == 0 ? 0.0 : voices_ == 1 ? 0.2 : 0.35; wide_ += k * (wide - wide_);
        perKey_.glide (quick); std::array<Hands, 2> hand { held_, held_ }; for (int s = 0; s < 2; ++s) { if (slot_[s] >= 0) heard_[s] = slot_[s]; hand[(size_t) s].bend += perKey_.bend (heard_[s]); }
        players_[0].awake (dials_, hand[0], voices_ == 2 ? -3.5 : 0.0); players_[1].awake (dials_, hand[1], voices_ == 2 ? 3.5 : 0.0);
        const auto& p = players_[0]; shown_[0].store ((float) (p.asleep() ? 0.0 : 100.0 * p.breath()), std::memory_order_relaxed); shown_[1].store ((float) (p.asleep() ? 0.0 : 34500.0 / (p.hz() * (p.halfTube() ? 4.0 : 2.0))), std::memory_order_relaxed); shown_[2].store ((float) p.cents(), std::memory_order_relaxed);
    }

    // Keys as the base has it, and what a pair of voices has to know besides.
    struct Held : Keys
    {
        void clear() noexcept { Keys::clear(); std::fill (std::begin (is), std::end (is), 0); order = 0; }
        void on (int n, float h) noexcept { Keys::on (n, h); is[n] = ++order; }
        void off (int n) noexcept { Keys::off (n); is[n] = 0; }
        bool holds (int n) const noexcept { return n >= 0 && is[n] > 0; }
        int lastBut (int other) const noexcept { int best = -1, when = 0; for (int i = 0; i < 128; ++i) if (i != other && is[i] > when) { when = is[i]; best = i; } return best; }
        int is[128] {}; int order = 0;
    };
    double base_ = 48000.0; std::array<Player, 2> players_; Held keys_; bool down_[128] {}; bool pedal_ = false; int slot_[2] { -1, -1 }, older_ = 0, voices_ = 0, left_ = 0; double wide_ = 0.0;
    double want_[numParams] {}; Dials dials_; Hands hands_, held_; Glide gain_; std::array<std::atomic<float>, 3> shown_ {};
};

ParamSpec percent (const char* id, const char* name, float lo, float hi, float def) { return { id, name, Unit::percent, lo, hi, def }; }
ParamSpec choice (const char* id, const char* name, std::vector<std::string> of, float def = 0.0f) { const float top = (float) of.size() - 1.0f; return { id, name, Unit::choice, 0.0f, top, def, 1.0f, std::move (of) }; }
} // namespace

void addBreathAndBore (Registry& r)
{
    EffectInfo i; i.id = "synth.breath-and-bore"; i.name = "Breath and Bore"; i.category = "Instrument"; i.reference = "Yamaha VL1"; i.instrument = true; i.method = Method::behavioural;
    i.note = "After the idea of the Yamaha VL1: a reed, lips, a jet or a bow and a tube or string that sound only together, played by breath and lip. Own waveguide model from published acoustics; the original's own algorithms, voices and numbers are not known here and not copied.";
    std::vector<std::string> sounds; for (const auto& v : kVoicings) sounds.push_back (v.name);
    i.params = { choice ("sound", "Sound", sounds), percent ("pressure", "Pressure", -100, 100, 0), percent ("embouchure", "Embouchure", -100, 100, 0), percent ("overblow", "Overblow", 0, 100, 0), percent ("tonguing", "Tonguing", 0, 100, 40),
        choice ("exciter", "Driven by", { "As the sound", "Single reed", "Double reed", "Lips", "Air jet", "Bow", "Finger" }), choice ("column", "Column", { "As the sound", "Cylinder", "Cone", "String" }), percent ("place", "Driving point", -100, 100, 0),
        { "attack", "Attack", Unit::percent, 10, 1000, 100, 0.4f }, { "release", "Release", Unit::percent, 10, 1000, 100, 0.4f }, percent ("damping", "Damping", -100, 100, 0), percent ("absorption", "Absorption", -100, 100, 0),
        percent ("growl", "Growl", 0, 100, 0), { "growlrate", "Growl rate", Unit::hertz, 4, 120, 27, 0.5f }, percent ("throat", "Throat formant", 0, 100, 0), { "throattune", "Throat tune", Unit::hertz, 200, 3000, 900, 0.5f }, percent ("scream", "Scream", 0, 100, 0),
        percent ("noise", "Breath noise", -100, 100, 0), { "noisetone", "Noise tone", Unit::hertz, 500, 12000, 4500, 0.5f }, { "vibrato", "Vibrato", Unit::cents, 0, 100, 6, 0.6f }, { "vibratorate", "Vibrato rate", Unit::hertz, 0.5f, 12, 5.2f }, { "glide", "Glide", Unit::milliseconds, 0, 1000, 0, 0.4f },
        percent ("enhancer", "Harmonic enhancer", 0, 100, 0), percent ("enhancerdepth", "Enhancer depth", 0, 100, 35), choice ("filter", "Dynamic filter", { "Off", "Low-pass", "Band-pass", "High-pass", "Notch" }), { "cutoff", "Cutoff", Unit::hertz, 80, 12000, 2500, 0.4f }, percent ("resonance", "Resonance", 0, 100, 20), { "filterbreath", "Breath to filter", Unit::none, -4, 4, 2 },
        choice ("body", "Bell or body", { "As the sound", "None", "Wooden bell", "Flared bell", "Brass bell", "Open tube", "Small fiddle", "Large fiddle", "Guitar box", "Gourd" }), percent ("bodymix", "Body amount", 0, 100, 100),
        choice ("breathfrom", "Breath from", { "Key", "Key and pressure", "Breath controller", "Modulation wheel" }, 1), percent ("breathcurve", "Breath curve", -100, 100, 0), choice ("wheel", "Wheel plays", { "Vibrato", "Growl", "Embouchure", "Overblow", "Throat formant", "Scream" }), choice ("voices", "Voices", { "One", "Two keys", "Pair" }),
        { "ear", "Player's ear", Unit::cents, 0, 100, 30 }, { "level", "Level", Unit::decibel, -24, 12, 0 } };
    r.add ({ std::move (i), [] { return std::make_unique<BreathAndBore>(); } });
}
} // namespace mr::synth
