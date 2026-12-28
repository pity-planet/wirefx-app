// Six sines that bend each other's phase, joined in one of 32 ways, each with an envelope of four rates and four levels.
//
// Written from published facts, not from anybody's program: the wiring from the table and the patent drawing in Ken
// Shirriff's articles on the sound chip, output levels and the depth of modulation from Chowning and Bristow's table, the
// envelope from published measurements and Yamaha's own times, the voice format from Yamaha's MIDI data sheet. What no
// source gives (velocity, pitch envelope and LFO between their ends) follows curves of our own and is marked "ours".
// Sounds: our own. Kit/evidence/18-synth-six-op.md lists what is known, measured and guessed.
//
// What the player changes in a voice is kept with the rig (FmVoice.h) and lies over the voice it was made of.
#include "Instrument.h"
#include "FmVoice.h"
#include "../../blocks/FileSupport.h"

#include <cstdint>
#include <cstring>
#include <fstream>

namespace mr::synth
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr int kOps = 6, kPlaying = 16, kVoices = 32, kTickMost = 40;       // sixteen play, the others are fading out

using Op = FmOperator; using Patch = FmVoice;

// --- The 32 ways -------------------------------------------------------------------------------------------------
// For operators 1 to 6 the digits name who modulates them; then who is heard; then where the feedback comes from and goes.
struct Wiring { int from[kOps], heard, source, target; };
constexpr Wiring kWirings[32] {
    { { 2, 0, 4, 5, 6, 0 }, 13, 6, 6 },   { { 2, 0, 4, 5, 6, 0 }, 13, 2, 2 },    { { 2, 3, 0, 5, 6, 0 }, 14, 6, 6 },    { { 2, 3, 0, 5, 6, 0 }, 14, 4, 6 },
    { { 2, 0, 4, 0, 6, 0 }, 135, 6, 6 },  { { 2, 0, 4, 0, 6, 0 }, 135, 5, 6 },   { { 2, 0, 45, 0, 6, 0 }, 13, 6, 6 },   { { 2, 0, 45, 0, 6, 0 }, 13, 4, 4 },
    { { 2, 0, 45, 0, 6, 0 }, 13, 2, 2 },  { { 2, 3, 0, 56, 0, 0 }, 14, 3, 3 },   { { 2, 3, 0, 56, 0, 0 }, 14, 6, 6 },   { { 2, 0, 456, 0, 0, 0 }, 13, 2, 2 },
    { { 2, 0, 456, 0, 0, 0 }, 13, 6, 6 }, { { 2, 0, 4, 56, 0, 0 }, 13, 6, 6 },   { { 2, 0, 4, 56, 0, 0 }, 13, 2, 2 },   { { 235, 0, 4, 0, 6, 0 }, 1, 6, 6 },
    { { 235, 0, 4, 0, 6, 0 }, 1, 2, 2 },  { { 234, 0, 0, 5, 6, 0 }, 1, 3, 3 },   { { 2, 3, 0, 6, 6, 0 }, 145, 6, 6 },   { { 3, 3, 0, 56, 0, 0 }, 124, 3, 3 },
    { { 3, 3, 0, 6, 6, 0 }, 1245, 3, 3 }, { { 2, 0, 6, 6, 6, 0 }, 1345, 6, 6 },  { { 0, 3, 0, 6, 6, 0 }, 1245, 6, 6 },  { { 0, 0, 6, 6, 6, 0 }, 12345, 6, 6 },
    { { 0, 0, 0, 6, 6, 0 }, 12345, 6, 6 },{ { 0, 3, 0, 56, 0, 0 }, 124, 6, 6 },  { { 0, 3, 0, 56, 0, 0 }, 124, 3, 3 },  { { 2, 0, 4, 5, 0, 0 }, 136, 5, 5 },
    { { 0, 0, 4, 0, 6, 0 }, 1235, 6, 6 }, { { 0, 0, 4, 5, 0, 0 }, 1236, 5, 5 },  { { 0, 0, 0, 0, 6, 0 }, 12345, 6, 6 }, { { 0, 0, 0, 0, 0, 0 }, 123456, 6, 6 } };

struct Algorithm { unsigned from[kOps] {}, heard = 0; int source = 0, target = 0, heardCount = 0; };
constexpr unsigned digits (int n) noexcept { unsigned m = 0; for (; n > 0; n /= 10) m |= 1u << (n % 10 - 1); return m; }
constexpr std::array<Algorithm, 32> kAlgorithms = []
{
    std::array<Algorithm, 32> all {};
    for (size_t a = 0; a < 32; ++a)
    {
        for (int o = 0; o < kOps; ++o) all[a].from[o] = digits (kWirings[a].from[o]);
        all[a].heard = digits (kWirings[a].heard); all[a].source = kWirings[a].source - 1; all[a].target = kWirings[a].target - 1;
        for (int o = 0; o < kOps; ++o) all[a].heardCount += (int) (all[a].heard >> o & 1u);
    }
    return all;
}();

// --- Numbers of the original, in octaves of amplitude (6.02 dB) --------------------------------------------------
constexpr double kChipRate = 49096.0;                          // samples a second of the sound chip
constexpr double kFloor = -14.9375, kJump = 6.6406;            // the quietest level, and how far above it a rise begins
constexpr double kCeiling = 0.25;                              // hard keys go a little above full level
constexpr double kFullIndex = 2.08853;                         // cycles of phase at output level 99: 13.12 radians

// Attenuation in steps of 0.7526 dB for an output level. A table below 20, a straight line above.
double attenuation (double level) noexcept
{
    static constexpr double low[21] { 127, 122, 118, 114, 110, 107, 104, 102, 100, 98, 96, 94, 92, 90, 88, 86, 85, 84, 82, 81, 79 };
    const double l = std::clamp (level, 0.0, 99.0); if (l >= 20.0) return 99.0 - l;
    const int i = (int) l; return low[i] + (low[i + 1] - low[i]) * (l - i);
}
// The envelope's levels follow the same curve in steps twice as large.
double envelopeLevel (int level) noexcept { return -0.25 * (63 - (127 - (int) attenuation (level)) / 2); }
// A rate of 0 to 99 becomes one of 64; four of them double the speed. Octaves of amplitude a second.
int quick (int rate, int scaling, int note) noexcept
{
    const int group = std::clamp ((note - 21) / 3, 0, 31);     // three keys at a time from A-1 to F#7
    return std::clamp (rate * 41 / 64 + scaling * group / 8, 0, 63);
}
double envelopeSpeed (int q) noexcept { return kChipRate / 1048576.0 * (1.0 + 0.25 * (q & 3)) * (double) (1 << (q >> 2)); }

// Level across the keyboard, in steps of 0.7526 dB, three keys at a time. Yamaha: a line at depth 99 falls 22 dB per octave.
double acrossKeys (const Op& o, int note) noexcept
{
    const int away = note - (o.breakPoint + 21), group = (std::abs (away) + 1) / 3; if (group == 0) return 0.0;
    const int curve = away < 0 ? o.leftCurve : o.rightCurve; const double depth = (away < 0 ? o.leftDepth : o.rightDepth) / 99.0;
    const double steps = curve == 0 || curve == 3 ? 7.31 * group : 3.0 * (std::exp2 (0.25 * group) - 1.0);          // the bend: ours
    return (curve >= 2 ? 1.0 : -1.0) * depth * std::min (steps, 127.0);
}
// How much louder or softer than a key struck at 100 of 127, the hardest the original's own keys sent. Ours.
double fromVelocity (double sense, double hardness) noexcept { return 0.4 * sense * hardness; }
double hardnessOf (double hard) noexcept { return std::log2 (std::clamp (hard, 1.0 / 127.0, 1.0) * 1.27); }

double ratioOf (const Op& o) noexcept { return (o.coarse == 0 ? 0.5 : (double) o.coarse) * (1.0 + 0.01 * o.fine); }
double fixedHertz (const Op& o) noexcept { return std::pow (10.0, (o.coarse & 3) + 0.01 * o.fine); }
// Seven steps shift C3 by 0.6 Hz. Lower keys move by more cents, higher ones by fewer: ours.
double detuneCents (int d, double hz) noexcept { return 3.97 * (d - 7) / 7.0 * std::pow (261.63 / std::max (hz, 8.0), 0.4); }

// 0.06 to 50 Hz, as published for the family; almost a straight line up to 70 and faster above. The line: ours.
double lfoHertz (double speed) noexcept { const double x = std::clamp (speed, 0.0, 99.0); return 0.06 + 0.16 * x + 34.1 * std::pow (x / 99.0, 8.0); }
double lfoDelay (int d) noexcept { return 3.0 * (d / 99.0) * (d / 99.0); }                                          // 3 s at 99
double pitchSense (int s) noexcept { return s == 0 ? 0.0 : 12.0 * std::pow (0.6, 7 - s); }                          // an octave each way at 7
double levelSense (int s) noexcept { static constexpr double part[4] { 0.0, 0.25, 0.5, 1.0 }; return 15.88 * part[s & 3]; }
double pitchLevel (int l) noexcept { const double d = (l - 50) / (l < 50 ? 50.0 : 49.0); return 48.0 * (0.25 * d + 0.75 * d * d * d); } // four octaves each way
double pitchSpeed (int rate) noexcept { return 0.6 * std::exp2 (rate / 7.5); }                                      // semitones a second, ours
// Half the depth of a full modulator at 7, and half of that for every step down, as Yamaha's sister chips have it.
double feedbackDepth (double f) noexcept { return f <= 0.0 ? 0.0 : 0.5 * kFullIndex * (f < 1.0 ? f / 64.0 : std::exp2 (std::min (f, 7.0) - 7.0)); }

// --- Voices from a file ------------------------------------------------------------------------------------------
uint8_t upTo (int v, int most) noexcept { return (uint8_t) std::clamp (v, 0, most); }

void nameFrom (Patch& p, const uint8_t* d) noexcept { for (int i = 0; i < 10; ++i) p.name[i] = d[i] >= 32 && d[i] < 127 ? (char) d[i] : ' '; p.name[10] = 0; }

Patch fromPacked (const uint8_t* d) noexcept      // 128 bytes, operator 6 first
{
    Patch p;
    for (int k = 0; k < kOps; ++k)
    {
        Op& o = p.op[(size_t) (kOps - 1 - k)]; const uint8_t* b = d + 17 * k;
        for (size_t i = 0; i < 4; ++i) { o.rate[i] = upTo (b[i], 99); o.level[i] = upTo (b[4 + i], 99); }
        o.breakPoint = upTo (b[8], 99); o.leftDepth = upTo (b[9], 99); o.rightDepth = upTo (b[10], 99);
        o.leftCurve = b[11] & 3; o.rightCurve = b[11] >> 2 & 3; o.rateScaling = b[12] & 7; o.detune = upTo (b[12] >> 3 & 15, 14);
        o.tremolo = b[13] & 3; o.velocity = b[13] >> 2 & 7; o.output = upTo (b[14], 99); o.fixed = b[15] & 1; o.coarse = b[15] >> 1 & 31; o.fine = upTo (b[16], 99);
    }
    for (size_t i = 0; i < 4; ++i) { p.pitchRate[i] = upTo (d[102 + i], 99); p.pitchLevel[i] = upTo (d[106 + i], 99); }
    p.algorithm = d[110] & 31; p.feedback = d[111] & 7; p.sync = d[111] >> 3 & 1; p.lfoSpeed = upTo (d[112], 99); p.lfoDelay = upTo (d[113], 99);
    p.lfoPitch = upTo (d[114], 99); p.lfoLevel = upTo (d[115], 99); p.lfoSync = d[116] & 1; p.lfoWave = upTo (d[116] >> 1 & 7, 5); p.lfoSense = d[116] >> 4 & 7;
    p.transpose = upTo (d[117], 48); nameFrom (p, d + 118); return p;
}

Patch fromSingle (const uint8_t* d) noexcept      // 155 bytes, operator 6 first
{
    Patch p;
    for (int k = 0; k < kOps; ++k)
    {
        Op& o = p.op[(size_t) (kOps - 1 - k)]; const uint8_t* b = d + 21 * k;
        for (size_t i = 0; i < 4; ++i) { o.rate[i] = upTo (b[i], 99); o.level[i] = upTo (b[4 + i], 99); }
        o.breakPoint = upTo (b[8], 99); o.leftDepth = upTo (b[9], 99); o.rightDepth = upTo (b[10], 99); o.leftCurve = upTo (b[11], 3); o.rightCurve = upTo (b[12], 3);
        o.rateScaling = upTo (b[13], 7); o.tremolo = upTo (b[14], 3); o.velocity = upTo (b[15], 7); o.output = upTo (b[16], 99); o.fixed = upTo (b[17], 1);
        o.coarse = upTo (b[18], 31); o.fine = upTo (b[19], 99); o.detune = upTo (b[20], 14);
    }
    for (size_t i = 0; i < 4; ++i) { p.pitchRate[i] = upTo (d[126 + i], 99); p.pitchLevel[i] = upTo (d[130 + i], 99); }
    p.algorithm = upTo (d[134], 31); p.feedback = upTo (d[135], 7); p.sync = upTo (d[136], 1); p.lfoSpeed = upTo (d[137], 99); p.lfoDelay = upTo (d[138], 99);
    p.lfoPitch = upTo (d[139], 99); p.lfoLevel = upTo (d[140], 99); p.lfoSync = upTo (d[141], 1); p.lfoWave = upTo (d[142], 5); p.lfoSense = upTo (d[143], 7);
    p.transpose = upTo (d[144], 48); nameFrom (p, d + 145); return p;
}

// Reads every voice message of a file, up to 32 voices. One damaged message is enough to refuse all of it.
bool readVoices (const std::vector<uint8_t>& d, std::vector<Patch>& out, std::string& why)
{
    out.clear(); const size_t size = d.size(); if (size == 0) { why = "the file is empty."; return false; }
    if (size == 4096 && d[0] != 0xF0)             // the 32 voices without their envelope
    {
        for (const auto b : d) if (b > 127) { why = "it has the size of a bank without its header, but holds values no voice can have."; return false; }
        for (size_t v = 0; v < 32; ++v) out.push_back (fromPacked (d.data() + 128 * v));
        return true;
    }
    bool any = false;
    for (size_t i = 0; i < size && out.size() < 32;)
    {
        if (d[i] != 0xF0) { ++i; continue; }
        any = true; const auto end = [&] { size_t e = i + 1; while (e < size && d[e] != 0xF7) ++e; return e + 1; };
        if (i + 6 > size) { why = "the message at byte " + std::to_string (i) + " is cut short."; return false; }
        const int format = d[i + 3]; const bool bank = format == 9, single = format == 0;
        if (d[i + 1] != 0x43 || (d[i + 2] & 0x70) != 0 || ! (bank || single)) { i = end(); continue; }   // another maker, or not a voice
        const size_t length = bank ? 4096 : 155, says = (size_t) d[i + 4] << 7 | d[i + 5];
        if (says != length) { why = "the header announces " + std::to_string (says) + " bytes where " + std::to_string (length) + " belong."; return false; }
        if (i + length + 8 > size) { why = "the file is cut short: " + std::to_string (size - i) + " of " + std::to_string (length + 8) + " bytes."; return false; }
        const uint8_t* data = d.data() + i + 6; unsigned sum = 0;
        for (size_t k = 0; k <= length; ++k) { if (data[k] > 127) { why = "byte " + std::to_string (i + 6 + k) + " is damaged."; return false; } sum += data[k]; }
        if (data[length + 1] != 0xF7) { why = "the end of the message is not where it belongs."; return false; }
        if ((sum & 127u) != 0) { why = "the checksum does not match, so the file is damaged."; return false; }
        if (single) out.push_back (fromSingle (data)); else for (size_t v = 0; v < 32 && out.size() < 32; ++v) out.push_back (fromPacked (data + 128 * v));
        i += length + 8;
    }
    if (! out.empty()) return true;
    why = ! any ? "there is no system exclusive message in it." : "there is no voice for six operators in it, only messages of other kinds."; return false;
}

struct Bank
{
    std::array<Patch, 32> voice; int count = 0; std::vector<FmEdit> edits;
    const Patch* changed (int sound, int slot) const noexcept { for (const auto& e : edits) if (e.sound == sound && (sound > 0 || e.slot == slot)) return &e.voice; return nullptr; }
};

// --- Sounds of our own -------------------------------------------------------------------------------------------
using Four = std::array<uint8_t, 4>;
Op op (int output, int coarse, int fine, int detune, Four rates, Four levels, int velocity = 2, int scaling = 2)
{
    Op o; o.rate = rates; o.level = levels; o.output = (uint8_t) output; o.coarse = (uint8_t) coarse; o.fine = (uint8_t) fine; o.detune = (uint8_t) (detune + 7); o.velocity = (uint8_t) velocity; o.rateScaling = (uint8_t) scaling; return o;
}
Op keys (Op o, int point, int left, int right, int leftCurve = 0, int rightCurve = 0) { o.breakPoint = (uint8_t) (point - 21); o.leftDepth = (uint8_t) left; o.rightDepth = (uint8_t) right; o.leftCurve = (uint8_t) leftCurve; o.rightCurve = (uint8_t) rightCurve; return o; }
Op beat (Op o, int sense) { o.tremolo = (uint8_t) sense; return o; }
Op still (Op o) { o.fixed = 1; return o; }                      // stays at one frequency
struct Lfo { int wave = 4, speed = 32, delay = 0, pitch = 0, level = 0, sense = 3, sync = 0; };
struct Sound { const char* name; float trim; Patch patch; };    // trim in dB: a held chord at one loudness for all
Sound sound (const char* name, float trim, int algorithm, int feedback, std::array<Op, kOps> ops, Lfo l = {}, int sync = 1)
{
    Sound s { name, trim, {} }; Patch& p = s.patch; p.op = ops; p.algorithm = (uint8_t) (algorithm - 1); p.feedback = (uint8_t) feedback; p.sync = (uint8_t) sync;
    p.lfoWave = (uint8_t) l.wave; p.lfoSpeed = (uint8_t) l.speed; p.lfoDelay = (uint8_t) l.delay; p.lfoPitch = (uint8_t) l.pitch; p.lfoLevel = (uint8_t) l.level; p.lfoSense = (uint8_t) l.sense; p.lfoSync = (uint8_t) l.sync; return s;
}
Sound bent (Sound s, Four rates, Four levels) { s.patch.pitchRate = rates; s.patch.pitchLevel = levels; return s; }

const std::vector<Sound>& sounds()
{
    static const std::vector<Sound> all {
        // struck keys: a round body, a second one beside it for the beating, a short high tine
        sound ("Suitcase Keys", 2.5f, 5, 3, {
            op (99, 1, 0, -2, { 95, 26, 18, 60 }, { 99, 93, 0, 0 }, 2, 3), keys (op (77, 1, 0, 0, { 94, 36, 20, 52 }, { 99, 90, 0, 0 }, 5, 3), 60, 0, 18),
            op (87, 1, 0, 3, { 95, 28, 20, 60 }, { 99, 90, 0, 0 }, 2, 3),  keys (op (73, 13, 0, 0, { 98, 50, 34, 62 }, { 99, 72, 0, 0 }, 6, 3), 55, 0, 28),
            op (80, 2, 0, 1, { 95, 34, 24, 60 }, { 99, 80, 0, 0 }, 3, 3),  keys (op (72, 1, 0, 0, { 94, 40, 24, 52 }, { 99, 82, 0, 0 }, 6, 3), 60, 0, 26) }),
        sound ("Glass Keys", 2.3f, 5, 4, {
            op (99, 1, 0, -3, { 96, 25, 17, 55 }, { 99, 92, 0, 0 }, 2, 3), keys (op (72, 1, 0, 0, { 95, 30, 20, 50 }, { 99, 92, 0, 0 }, 4, 3), 60, 0, 22),
            op (90, 1, 0, 4, { 96, 25, 18, 55 }, { 99, 90, 0, 0 }, 2, 3),  keys (op (78, 15, 0, 1, { 98, 44, 26, 60 }, { 99, 80, 0, 0 }, 6, 3), 57, 0, 32),
            op (84, 3, 0, 0, { 98, 34, 24, 55 }, { 99, 78, 0, 0 }, 4, 3),  keys (op (72, 7, 0, -2, { 98, 40, 26, 55 }, { 99, 80, 0, 0 }, 6, 3), 60, 0, 32) }),
        sound ("Tower Bells", 3.3f, 5, 2, {
            op (97, 1, 0, 0, { 96, 26, 19, 28 }, { 99, 90, 0, 0 }, 2, 1),  op (80, 3, 41, 0, { 98, 28, 20, 28 }, { 99, 86, 0, 0 }, 3, 1),
            op (88, 2, 0, 2, { 96, 30, 23, 28 }, { 99, 86, 0, 0 }, 2, 1),  op (77, 2, 76, -3, { 98, 31, 22, 28 }, { 99, 84, 0, 0 }, 3, 1),
            op (84, 0, 0, 0, { 90, 24, 18, 28 }, { 99, 88, 0, 0 }, 2, 1),  op (76, 5, 43, 3, { 98, 38, 26, 28 }, { 99, 76, 0, 0 }, 4, 1) }),
        sound ("Brass Section", 7.6f, 22, 5, {
            op (94, 1, 0, 0, { 68, 60, 40, 56 }, { 99, 96, 95, 0 }, 1, 1), op (86, 1, 0, 1, { 58, 45, 30, 52 }, { 99, 96, 94, 0 }, 4, 1),
            op (92, 1, 0, 5, { 66, 60, 40, 56 }, { 99, 96, 95, 0 }, 1, 1), op (90, 1, 0, -5, { 64, 60, 40, 56 }, { 99, 96, 95, 0 }, 1, 1),
            op (82, 2, 0, 2, { 62, 60, 40, 56 }, { 99, 94, 93, 0 }, 2, 1), keys (op (87, 1, 0, 0, { 56, 44, 30, 52 }, { 99, 96, 94, 0 }, 4, 1), 64, 0, 22) },
            { 4, 31, 55, 6, 0, 3, 0 }, 0),
        sound ("Round Bass", -1.6f, 3, 4, {
            op (99, 1, 0, 0, { 97, 30, 22, 66 }, { 99, 94, 80, 0 }, 2, 1), op (80, 1, 0, 0, { 96, 42, 26, 60 }, { 99, 88, 76, 0 }, 4, 2), op (72, 2, 0, 0, { 98, 54, 36, 60 }, { 99, 74, 50, 0 }, 5, 2),
            op (90, 0, 0, 1, { 95, 30, 22, 66 }, { 99, 95, 84, 0 }, 2, 1), op (76, 1, 0, -1, { 97, 42, 28, 60 }, { 99, 86, 74, 0 }, 4, 2), op (66, 1, 0, 0, { 97, 46, 34, 60 }, { 99, 80, 60, 0 }, 5, 2) }),
        sound ("Snap Bass", -4.6f, 17, 6, {
            op (99, 1, 0, 0, { 99, 32, 24, 68 }, { 99, 91, 70, 0 }, 2, 1), op (84, 1, 0, 0, { 98, 44, 28, 62 }, { 99, 88, 74, 0 }, 4, 2), op (77, 3, 0, 0, { 99, 54, 36, 62 }, { 99, 76, 0, 0 }, 6, 2),
            op (68, 1, 0, 2, { 99, 52, 36, 62 }, { 99, 78, 0, 0 }, 4, 2),  op (81, 5, 0, 0, { 99, 60, 42, 62 }, { 99, 68, 0, 0 }, 7, 2), op (76, 11, 0, 0, { 99, 66, 48, 62 }, { 99, 50, 0, 0 }, 6, 2) }),
        sound ("Drawbar Organ", 4.7f, 32, 2, {
            op (92, 0, 0, 0, { 92, 80, 80, 78 }, { 99, 98, 98, 0 }, 0, 0), op (99, 1, 0, 0, { 92, 80, 80, 78 }, { 99, 98, 98, 0 }, 0, 0), op (91, 1, 50, 0, { 92, 80, 80, 78 }, { 99, 98, 98, 0 }, 0, 0),
            op (90, 2, 0, 1, { 92, 80, 80, 78 }, { 99, 98, 98, 0 }, 0, 0), op (88, 3, 0, 0, { 99, 52, 40, 80 }, { 99, 78, 78, 0 }, 1, 0), op (84, 4, 0, -1, { 92, 80, 80, 78 }, { 99, 98, 98, 0 }, 0, 0) },
            { 4, 36, 0, 5, 0, 2, 0 }, 0),
        sound ("Nylon Pluck", 1.0f, 14, 4, {
            op (99, 1, 0, 0, { 98, 26, 20, 54 }, { 99, 84, 0, 0 }, 2, 4), keys (op (82, 1, 0, 1, { 98, 38, 24, 54 }, { 99, 82, 0, 0 }, 5, 4), 60, 0, 22), op (84, 1, 0, 3, { 98, 30, 22, 54 }, { 99, 82, 0, 0 }, 2, 4),
            keys (op (78, 3, 0, 0, { 99, 44, 28, 54 }, { 99, 78, 0, 0 }, 6, 4), 60, 0, 28), op (66, 2, 0, 0, { 99, 50, 32, 54 }, { 99, 72, 0, 0 }, 5, 4), op (74, 7, 0, 0, { 99, 58, 44, 54 }, { 99, 56, 0, 0 }, 6, 4) }),
        sound ("Slow Glass Pad", 5.4f, 22, 3, {
            op (92, 1, 0, -4, { 44, 36, 30, 34 }, { 99, 97, 96, 0 }, 1, 0), op (74, 2, 0, 3, { 36, 28, 26, 32 }, { 99, 94, 92, 0 }, 2, 0), op (88, 1, 0, 5, { 42, 36, 30, 33 }, { 99, 97, 96, 0 }, 1, 0),
            op (84, 2, 0, -3, { 38, 34, 30, 33 }, { 99, 95, 94, 0 }, 1, 0), op (78, 3, 0, 4, { 34, 30, 28, 34 }, { 99, 92, 90, 0 }, 2, 0), op (74, 1, 0, 2, { 32, 26, 24, 32 }, { 99, 95, 92, 0 }, 2, 0) },
            { 4, 24, 40, 7, 10, 2, 0 }, 0),
        sound ("Wood Bars", 8.5f, 5, 1, {
            op (99, 1, 0, 0, { 99, 33, 28, 48 }, { 99, 80, 0, 0 }, 3, 4), op (70, 4, 0, 0, { 99, 52, 38, 52 }, { 99, 68, 0, 0 }, 5, 4), op (84, 4, 0, 1, { 99, 44, 36, 54 }, { 99, 74, 0, 0 }, 4, 4),
            op (70, 6, 0, 0, { 99, 58, 44, 56 }, { 99, 60, 0, 0 }, 6, 4), still (op (86, 2, 34, 0, { 99, 60, 56, 60 }, { 99, 50, 0, 0 }, 5, 0)), still (op (78, 2, 71, 0, { 99, 66, 60, 60 }, { 99, 40, 0, 0 }, 6, 0)) }),
        sound ("Metal Bars", 6.1f, 5, 0, {
            beat (op (99, 1, 0, 0, { 98, 24, 16, 38 }, { 99, 92, 0, 0 }, 2, 3), 1), op (66, 4, 0, 0, { 98, 40, 24, 42 }, { 99, 82, 0, 0 }, 5, 3), beat (op (84, 4, 0, 1, { 98, 32, 22, 42 }, { 99, 84, 0, 0 }, 4, 3), 1),
            op (66, 5, 0, 0, { 99, 48, 30, 42 }, { 99, 72, 0, 0 }, 6, 3), beat (op (78, 10, 0, 0, { 99, 44, 32, 50 }, { 99, 70, 0, 0 }, 5, 3), 1), op (66, 3, 0, 0, { 99, 52, 36, 50 }, { 99, 62, 0, 0 }, 6, 3) },
            { 4, 33, 0, 0, 30, 0, 0 }),
        sound ("Bowed Section", 6.8f, 22, 6, {
            op (92, 1, 0, -5, { 52, 40, 34, 45 }, { 99, 97, 96, 0 }, 1, 1), op (80, 1, 0, 2, { 50, 38, 30, 45 }, { 99, 97, 96, 0 }, 3, 1), op (94, 1, 0, 5, { 50, 40, 34, 45 }, { 99, 97, 96, 0 }, 1, 1),
            op (88, 1, 0, 0, { 48, 40, 34, 44 }, { 99, 97, 96, 0 }, 1, 1), op (84, 2, 0, -4, { 50, 40, 34, 45 }, { 99, 95, 94, 0 }, 2, 1), keys (op (81, 1, 0, 1, { 52, 40, 30, 45 }, { 99, 97, 96, 0 }, 3, 1), 64, 0, 18) },
            { 4, 32, 45, 9, 0, 3, 0 }, 0),
        sound ("Breath Flute", -5.8f, 16, 7, {
            op (98, 1, 0, 0, { 66, 56, 40, 60 }, { 99, 96, 95, 0 }, 1, 1), op (62, 1, 0, 1, { 60, 50, 36, 58 }, { 99, 90, 88, 0 }, 4, 1), op (58, 2, 0, 0, { 64, 60, 40, 58 }, { 99, 82, 76, 0 }, 4, 1),
            op (54, 1, 0, 0, { 70, 60, 40, 58 }, { 99, 76, 70, 0 }, 4, 1), op (63, 3, 0, 0, { 78, 58, 44, 60 }, { 99, 80, 76, 0 }, 5, 1), op (99, 11, 37, 0, { 80, 60, 44, 60 }, { 99, 90, 88, 0 }, 1, 1) },
            { 4, 31, 50, 14, 14, 3, 0 }),
        sound ("Clav Bite", 1.3f, 4, 5, {
            op (99, 1, 0, 0, { 99, 30, 23, 74 }, { 99, 88, 0, 0 }, 2, 3), op (86, 3, 0, 0, { 99, 34, 24, 72 }, { 99, 92, 0, 0 }, 3, 3), op (72, 5, 0, 0, { 99, 48, 32, 70 }, { 99, 80, 0, 0 }, 5, 3),
            op (88, 1, 0, 2, { 99, 32, 24, 74 }, { 99, 88, 0, 0 }, 2, 3), op (84, 2, 0, 0, { 99, 34, 26, 72 }, { 99, 90, 0, 0 }, 4, 3), op (78, 1, 0, 0, { 99, 40, 28, 70 }, { 99, 86, 0, 0 }, 4, 3) }),
        sound ("Frost Bells", 7.3f, 21, 2, {
            op (96, 1, 0, -2, { 90, 24, 17, 36 }, { 99, 90, 0, 0 }, 2, 2), op (84, 2, 0, 3, { 92, 26, 18, 36 }, { 99, 88, 0, 0 }, 2, 2), op (77, 7, 7, 0, { 97, 34, 22, 38 }, { 99, 82, 0, 0 }, 5, 2),
            op (86, 1, 0, 3, { 62, 24, 18, 36 }, { 99, 92, 0, 0 }, 2, 2), op (80, 4, 0, -2, { 92, 28, 21, 36 }, { 99, 84, 0, 0 }, 3, 2), op (74, 3, 50, 0, { 97, 32, 22, 38 }, { 99, 82, 0, 0 }, 5, 2) },
            { 4, 28, 20, 5, 0, 2, 0 }, 0),
        sound ("Wire Zither", -0.3f, 3, 6, {
            op (99, 1, 0, 0, { 99, 30, 20, 46 }, { 99, 86, 0, 0 }, 2, 3), op (84, 2, 0, 1, { 99, 42, 24, 46 }, { 99, 84, 0, 0 }, 5, 3), op (78, 3, 0, 0, { 99, 52, 32, 46 }, { 99, 72, 0, 0 }, 6, 3),
            op (88, 1, 0, 3, { 99, 28, 20, 46 }, { 99, 86, 0, 0 }, 2, 3), op (82, 1, 0, -1, { 99, 38, 24, 46 }, { 99, 86, 0, 0 }, 4, 3), op (80, 4, 0, 0, { 99, 50, 30, 46 }, { 99, 74, 0, 0 }, 5, 3) }),
        sound ("Oil Drum", 5.8f, 5, 3, {
            op (99, 1, 0, 0, { 97, 34, 25, 46 }, { 99, 84, 0, 0 }, 2, 3), op (78, 1, 0, 2, { 82, 40, 26, 46 }, { 99, 86, 0, 0 }, 5, 3), op (90, 2, 0, 2, { 90, 38, 27, 46 }, { 99, 80, 0, 0 }, 3, 3),
            op (74, 3, 0, 0, { 88, 46, 30, 46 }, { 99, 76, 0, 0 }, 5, 3), op (82, 3, 0, -3, { 88, 42, 30, 46 }, { 99, 76, 0, 0 }, 4, 3), op (78, 1, 73, 0, { 97, 56, 38, 48 }, { 99, 64, 0, 0 }, 6, 3) }),
        sound ("Hollow Lead", -2.3f, 1, 4, {
            op (97, 1, 0, 0, { 88, 50, 40, 68 }, { 99, 96, 95, 0 }, 1, 0), op (78, 2, 0, 0, { 84, 42, 34, 64 }, { 99, 92, 90, 0 }, 4, 0), op (88, 1, 0, 3, { 86, 50, 40, 68 }, { 99, 96, 95, 0 }, 1, 0),
            op (74, 2, 0, -1, { 80, 42, 34, 64 }, { 99, 92, 88, 0 }, 4, 0), op (62, 4, 0, 0, { 88, 48, 36, 64 }, { 99, 84, 78, 0 }, 5, 0), op (60, 1, 0, 0, { 88, 48, 36, 64 }, { 99, 84, 76, 0 }, 4, 0) },
            { 4, 33, 48, 10, 0, 3, 0 }),
        sound ("Vowel Choir", 6.3f, 29, 3, {
            op (92, 1, 0, -4, { 50, 40, 34, 44 }, { 99, 97, 96, 0 }, 1, 0), op (87, 1, 0, 4, { 48, 40, 34, 43 }, { 99, 97, 96, 0 }, 1, 0), keys (op (86, 4, 0, 1, { 52, 42, 34, 46 }, { 99, 93, 91, 0 }, 2, 0), 60, 0, 40, 0, 1),
            op (72, 1, 0, 2, { 54, 40, 34, 45 }, { 99, 94, 92, 0 }, 2, 0), op (84, 2, 0, -3, { 50, 40, 34, 44 }, { 99, 95, 94, 0 }, 2, 0), op (74, 1, 0, 0, { 52, 40, 34, 45 }, { 99, 94, 92, 0 }, 3, 0) },
            { 4, 31, 42, 11, 0, 3, 0 }, 0),
        sound ("Music Box", 5.0f, 5, 0, {
            op (99, 1, 0, 0, { 99, 28, 20, 38 }, { 99, 86, 0, 0 }, 2, 3), op (62, 6, 0, 0, { 99, 48, 32, 42 }, { 99, 72, 0, 0 }, 5, 3), op (86, 4, 0, 1, { 99, 34, 25, 40 }, { 99, 80, 0, 0 }, 3, 3),
            op (64, 2, 71, 0, { 99, 44, 32, 42 }, { 99, 74, 0, 0 }, 5, 3), op (80, 6, 27, 0, { 99, 42, 32, 44 }, { 99, 72, 0, 0 }, 4, 3), op (66, 9, 0, 0, { 99, 58, 42, 48 }, { 99, 54, 0, 0 }, 6, 3) }),
        bent (sound ("Skin and Sub", 2.8f, 7, 5, {
            op (99, 1, 0, 0, { 99, 40, 32, 60 }, { 99, 82, 0, 0 }, 3, 1), op (74, 1, 0, 0, { 99, 52, 36, 60 }, { 99, 74, 0, 0 }, 5, 1), op (90, 0, 0, 0, { 99, 38, 30, 60 }, { 99, 84, 0, 0 }, 3, 1),
            op (80, 1, 41, 0, { 99, 56, 42, 60 }, { 99, 66, 0, 0 }, 5, 1), op (80, 2, 73, 0, { 99, 60, 44, 60 }, { 99, 60, 0, 0 }, 6, 1), op (86, 5, 19, 0, { 99, 66, 54, 60 }, { 99, 50, 0, 0 }, 6, 1) }), { 99, 72, 99, 99 }, { 68, 50, 50, 50 }) };
    return all;
}

// --- Tables of the sound path ------------------------------------------------------------------------------------
struct Sine { std::array<float, 4097> at {}; Sine() { for (size_t i = 0; i < at.size(); ++i) at[i] = (float) std::sin (2.0 * kPi * (double) i / 4096.0); } };
const Sine kSine;
inline float sine (uint32_t phase) noexcept
{
    const uint32_t i = phase >> 20; const float f = (float) (int) (phase & 0xFFFFFu) * (1.0f / 1048576.0f), a = kSine.at[i]; return a + f * (kSine.at[i + 1] - a);
}
inline uint32_t turn (float cycles) noexcept { return (uint32_t) (int64_t) (cycles * 4294967296.0f); }

// From the inner rate down to the host's: a windowed sinc, flat to 0.43 and 80 dB down from 0.57 of the host's rate.
class Down
{
public:
    void prepare (int over)
    {
        over_ = over; taps_ = over > 1 ? 36 * over : 1; h_.assign ((size_t) taps_, 1.0f); past_.assign ((size_t) taps_ * 2, 0.0f);
        if (over > 1)
        {
            const auto bessel = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 30; ++k) { t *= x / (2.0 * k) * x / (2.0 * k); s += t; } return s; };
            double sum = 0.0; std::vector<double> h ((size_t) taps_);
            for (int i = 0; i < taps_; ++i) { const double t = i - 0.5 * (taps_ - 1), w = 2.0 * t / taps_, x = kPi * t / over; h[(size_t) i] = std::sin (x) / x * bessel (7.9 * std::sqrt (1.0 - w * w)); sum += h[(size_t) i]; }
            for (int i = 0; i < taps_; ++i) h_[(size_t) i] = (float) (h[(size_t) i] / sum);
        }
        reset();
    }
    void reset() noexcept { std::fill (past_.begin(), past_.end(), 0.0f); at_ = 0; }
    int taps() const noexcept { return taps_; }
    float operator() (const float* in) noexcept
    {
        if (over_ == 1) return in[0];
        for (int i = 0; i < over_; ++i) { past_[(size_t) at_] = past_[(size_t) (at_ + taps_)] = in[i]; if (++at_ == taps_) at_ = 0; }
        const float* p = past_.data() + at_; const float* h = h_.data(); float a = 0, b = 0, c = 0, d = 0;
        for (int i = 0; i < taps_; i += 4) { a += p[i] * h[i]; b += p[i + 1] * h[i + 1]; c += p[i + 2] * h[i + 2]; d += p[i + 3] * h[i + 3]; }
        return a + b + c + d;
    }
private:
    std::vector<float> h_, past_; int over_ = 1, taps_ = 1, at_ = 0;
};

// --- One key -----------------------------------------------------------------------------------------------------
struct Voice
{
    bool active = false, held = false, pedalled = false, dying = false;     // dying: its place was needed, a few milliseconds are left
    int note = 60, played = 60; unsigned version = 0, order = 0; float touch = 0.0f; double hard = 0.0, pitch = 60.0, age = 0.0, gain = 0.0, hz = 261.6, tunedFor = -1.0, tunedSpread = -1.0;
    Patch patch; Algorithm way; double trim = 1.0;
    struct Part { uint32_t phase = 0, step = 0; double e = -16.0, over = -16.0; int stage = 0; float now = 0.0f, aim = 0.0f, slope = 0.0f; double speed[4] {}, goal[4] {}, ratio = 1.0; bool settled = false; };
    std::array<Part, kOps> part; double bend = 0.0; int bendStage = 0;      // the pitch envelope, in semitones
    std::array<float, 16> past {}; int pastAt = 0; float fb = 0.0f, fbAim = 0.0f, fbSlope = 0.0f, out = 0.0f, outAim = 0.0f, outSlope = 0.0f;
    double loudest = -16.0; bool last = false;                              // last: this tick leads down to nothing
};

// --- The instrument ----------------------------------------------------------------------------------------------
class FmSix final : public Instrument, public OwnWork, public HasFmVoices
{
public:
    enum Param { sound_, slot, algorithm, feedback, modulation, attack, decay, modDecay, release, lfoWave, lfoSpeed, lfoPitch, lfoLevel, sync, firstOp, detune = firstOp + 3 * kOps, velocity, transpose, mode, glide, wheel, touch, level, kCount };

    explicit FmSix (const EffectInfo& i) { for (size_t k = 0; k < kCount; ++k) want_[k] = now_[k] = i.params[k].def; }
    const std::vector<Sound>& made_ = sounds();       // taken here: a static object inside a function takes a lock the first time the audio thread comes by

    void prepare (double rate, int) override
    {
        fs_ = rate; over_ = std::clamp ((int) std::ceil (170000.0 / rate), 1, 8); inner_ = fs_ * over_; tick_ = std::max (1, 32 / over_); down_.prepare (over_);
        nearTap_ = inner_ / kChipRate; farTap_ = 2.0 * nearTap_; reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        for (auto& v : voices_) { v.active = false; v.past.fill (0.0f); }
        for (size_t i = 0; i < kCount; ++i) now_[i] = want_[i];
        keys_.clear(); down_.reset(); left_ = 0; quiet_ = 1 << 20; lfoAt_ = 0.0; lfo_ = lfoRaw_ = 0.0; held_ = 0.0; bendWant_ = bend_ = wheelWant_ = wheel_ = pressWant_ = press_ = breathWant_ = breath_ = 0.0;
        pedal_ = false; last_ = -1; mono_ = -1; dice_ = 0x2545F491u; order_ = 0; volume_ = volumeOf(); volumeStep_ = 0.0f; index_ = 0.01 * now_[modulation]; ++version_;
    }
    void setParameter (int i, float v) noexcept override
    {
        if (i < 0 || i >= kCount || ! std::isfinite (v)) return;
        const bool wiring = i == sound_ || i == slot || i == algorithm || (i >= firstOp && i < detune && (i - firstOp) % 3 == 1);
        if (wiring && std::lround (v) != std::lround (want_[(size_t) i])) ++version_;
        want_[(size_t) i] = v;
    }
    double tailSeconds() const noexcept override { return 8.0; }

    int numReadouts() const noexcept override { return 2; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Algorithm" : "Voices playing"; }
    float readout (int i) const noexcept override { return (i == 0 ? shownWay_ : shownVoices_).load (std::memory_order_relaxed); }

    // An empty path takes the file out again.
    bool loadResource (const std::string& path, std::string& error) override
    {
        try
        {
            auto bank = std::make_unique<Bank>();
            if (! path.empty())
            {
                const auto name = file::fileName (path); std::ifstream in (file::toPath (path), std::ios::binary | std::ios::ate);
                if (! in) { error = name + ": the file could not be opened."; return false; }
                const auto size = (std::streamoff) in.tellg(); if (size < 0 || size > (1 << 20)) { error = name + ": the file is too large for voices."; return false; }
                std::vector<uint8_t> bytes ((size_t) size); in.seekg (0); if (size > 0 && ! in.read ((char*) bytes.data(), size)) { error = name + ": the file could not be read."; return false; }
                std::vector<Patch> found; std::string why; if (! readVoices (bytes, found, why)) { error = name + ": " + why; return false; }
                bank->count = (int) found.size(); std::copy (found.begin(), found.end(), bank->voice.begin());
            }
            file_ = std::move (*bank); hand(); return true;
        }
        catch (const std::exception& e) { error = std::string ("The file could not be loaded: ") + e.what(); }
        return false;
    }
    void collectGarbage() override { swap_.reclaim(); }

    bool loadData (const std::string& text, std::string& error) override { std::vector<FmEdit> next; if (! fromText (text, next, error)) return false; edits_ = std::move (next); hand(); return true; }
    FmVoice voiceOf (int sound, int slot, bool changed) const override
    {
        if (changed) for (const auto& e : edits_) if (e.sound == sound && (sound > 0 || e.slot == slot) && fits (e)) return e.voice;
        if (sound == 0 && file_.count > 0) return file_.voice[(size_t) (std::clamp (slot, 1, 32) - 1) % (size_t) file_.count]; Patch p = sounds()[(size_t) std::clamp (sound - 1, 0, (int) sounds().size() - 1)].patch; if (sound > 0 && p.name[0] == 0) std::snprintf (p.name, sizeof (p.name), "%.10s", sounds()[(size_t) std::clamp (sound - 1, 0, (int) sounds().size() - 1)].name); return p;
    }
    std::vector<std::string> voicesOfFile() const override { std::vector<std::string> all; for (int i = 0; i < file_.count; ++i) all.push_back (file_.voice[(size_t) i].name); return all; }
    float loudnessOf (int o) const noexcept override { return o >= 0 && o < kOps ? shownOps_[(size_t) o].load (std::memory_order_relaxed) : 0.0f; }

protected:
    void begin (const Block&) noexcept override
    {
        if (swap_.waiting() && swap_.canRetire()) if (Bank* next = swap_.take())
        {
            double trim; const Patch before = chosen (trim); swap_.retire (bank_.release()); bank_.reset (next); const Patch& now = chosen (trim);
            // Another number in the same wiring: the keys that are held go on with it. Everything else goes down and up again.
            if (! now.sounds (before))
            {
                if (now.algorithm != before.algorithm || now.transpose != before.transpose) ++version_;
                else for (auto& v : voices_) if (v.active && v.version == version_) { v.patch = now; v.tunedFor = -1.0; rates (v); for (auto& p : v.part) p.settled = false; }
            }
        }
        const bool single = choice (mode) == 1; if (single != single_) { single_ = single; keys_.clear(); mono_ = -1; for (auto& v : voices_) if (v.active && v.held) letGo (v); }
        int n = 0; const Voice* latest = nullptr; for (const auto& v : voices_) if (v.active) { ++n; if (latest == nullptr || v.order > latest->order) latest = &v; } shownVoices_.store ((float) n, std::memory_order_relaxed);
        for (int o = 0; o < kOps; ++o) shownOps_[(size_t) o].store (latest != nullptr ? latest->part[(size_t) o].aim : 0.0f, std::memory_order_relaxed);
    }

    KeyTouch perKey_;
    void event (const NoteEvent& e) noexcept override
    {
        perKey_.event (e);
        using K = NoteEvent::Kind; const double v = std::isfinite (e.value) ? e.value : 0.0;
        switch (e.kind)
        {
            case K::on:  press (e.note, (float) v); break;
            case K::off: lift (e.note); break;
            case K::bend: bendWant_ = std::clamp (v, -48.0, 48.0); break;
            case K::pressure: pressWant_ = std::clamp (v, 0.0, 1.0); break;
            case K::keyPressure: for (auto& x : voices_) if (x.active && x.held && x.note == e.note) x.touch = (float) std::clamp (v, 0.0, 1.0); break;
            case K::modulation: wheelWant_ = std::clamp (v, 0.0, 1.0); break;
            case K::breath: breathWant_ = std::clamp (v, 0.0, 1.0); break;
            case K::sustain: pedal_ = v >= 0.5; if (! pedal_) for (auto& x : voices_) if (x.active && x.pedalled) { x.pedalled = false; if (! x.held) letGo (x); } break;
            case K::allOff: keys_.clear(); mono_ = -1; pressWant_ = 0.0; for (auto& x : voices_) if (x.active) { letGo (x); x.held = x.pedalled = false; x.dying = true; } break;
            default: break;
        }
    }

    void render (float* l, float* r, int n) noexcept override
    {
        while (n > 0)
        {
            bool any = false; for (const auto& v : voices_) any = any || v.active;
            if (! any && quiet_ > down_.taps()) { rest (n); return; }
            if (left_ == 0) { control (tick_); left_ = tick_; }
            const int here = std::min (n, left_), inside = here * over_; std::array<float, kTickMost> sum; std::fill_n (sum.begin(), inside, 0.0f);
            for (auto& v : voices_) if (v.active) sing (v, sum.data(), inside);
            quiet_ = any ? 0 : quiet_ + inside;
            for (int i = 0; i < here; ++i) { volume_ += volumeStep_; const float x = volume_ * down_ (sum.data() + i * over_); l[i] += x; r[i] += x; }
            left_ -= here; l += here; r += here; n -= here;
        }
    }

private:
    // On the control thread. A change belongs to the voice it was made of; without the file it is all there is.
    bool fits (const FmEdit& e) const noexcept { return e.sound > 0 || file_.count == 0 || printOf (file_.voice[(size_t) (std::clamp (e.slot, 1, 32) - 1) % (size_t) file_.count]) == e.print; }
    void hand() { auto next = std::make_unique<Bank> (file_); for (const auto& e : edits_) if (fits (e)) next->edits.push_back (e); swap_.reclaim(); swap_.publish (std::move (next)); }

    int choice (int p) const noexcept { return (int) std::lround (want_[(size_t) p]); }
    float volumeOf() const noexcept { return 0.2f * (float) std::pow (10.0, 0.05 * now_[level]); }
    float roll() noexcept { dice_ ^= dice_ << 13; dice_ ^= dice_ >> 17; dice_ ^= dice_ << 5; return (float) (dice_ >> 8) * (2.0f / 16777216.0f) - 1.0f; }

    const Patch& chosen (double& trim) const noexcept
    {
        const int s = choice (sound_); trim = 1.0;
        if (bank_ != nullptr && ! bank_->edits.empty()) if (const Patch* mine = bank_->changed (s, std::clamp (choice (slot), 1, 32))) { if (s > 0) trim = std::pow (10.0, 0.05 * sounds()[(size_t) std::clamp (s - 1, 0, (int) sounds().size() - 1)].trim); return *mine; }
        if (s == 0 && bank_ != nullptr && bank_->count > 0) return bank_->voice[(size_t) (std::clamp (choice (slot), 1, 32) - 1) % (size_t) bank_->count];
        const auto& own = made_[(size_t) std::clamp (s - 1, 0, (int) made_.size() - 1)]; trim = std::pow (10.0, 0.05 * own.trim); return own.patch;
    }

    // --- keys ---
    void press (int note, float hard) noexcept
    {
        const int from = last_; last_ = note;
        if (single_)
        {
            keys_.on (note, hard);
            if (mono_ >= 0 && voices_[(size_t) mono_].active && ! voices_[(size_t) mono_].dying)
            {
                Voice& v = voices_[(size_t) mono_]; v.note = note; v.hard = hardnessOf (hard); v.held = true; v.pedalled = false; v.played = note + shift (v.patch); rates (v);
                for (auto& p : v.part) { p.stage = 0; p.settled = false; } v.bendStage = 0; return;
            }
        }
        int playing = 0; for (const auto& v : voices_) playing += v.active && ! v.dying ? 1 : 0;
        if (playing >= kPlaying) steal();
        int free = -1; for (int i = 0; i < kVoices && free < 0; ++i) if (! voices_[(size_t) i].active) free = i;
        if (free < 0) { double least = 9.0; for (int i = 0; i < kVoices; ++i) if (voices_[(size_t) i].dying && voices_[(size_t) i].gain < least) { least = voices_[(size_t) i].gain; free = i; } if (free < 0) free = 0; }
        start (voices_[(size_t) free], note, hard, from); if (single_) mono_ = free;
    }

    void lift (int note) noexcept
    {
        if (single_)
        {
            keys_.off (note); if (mono_ < 0) return; Voice& v = voices_[(size_t) mono_]; if (! v.active || ! v.held) return;
            if (keys_.any()) { if (keys_.last() != v.note) { v.note = keys_.last(); v.played = v.note + shift (v.patch); } return; }
            v.held = false; if (pedal_) v.pedalled = true; else letGo (v); return;
        }
        for (auto& v : voices_) if (v.active && v.held && v.note == note) { v.held = false; if (pedal_) v.pedalled = true; else letGo (v); }
    }

    void letGo (Voice& v) noexcept { v.held = false; for (auto& p : v.part) { p.stage = 3; p.settled = false; } v.bendStage = 3; }

    // Someone who was let go already and is quiet; otherwise who has been there longest.
    void steal() noexcept
    {
        Voice* who = nullptr; double least = 1.0e9;
        for (auto& v : voices_) if (v.active && ! v.dying) { const double s = v.held || v.pedalled ? 1000.0 + v.order * 1.0e-6 : v.loudest; if (s < least) { least = s; who = &v; } }
        if (who != nullptr) { who->dying = true; who->held = who->pedalled = false; }
    }

    int shift (const Patch& p) const noexcept { return p.transpose - 24 + choice (transpose); }

    void start (Voice& v, int note, float hard, int from) noexcept
    {
        v.active = v.held = true; v.pedalled = v.dying = false; v.note = note; v.hard = hardnessOf (hard); v.touch = 0.0f; v.tunedFor = -1.0; v.age = 0.0; v.gain = 1.0; v.order = ++order_; v.version = version_;
        double trim; v.patch = chosen (trim); v.trim = trim; v.way = kAlgorithms[(size_t) wayOf (v.patch)]; shownWay_.store ((float) (wayOf (v.patch) + 1), std::memory_order_relaxed);
        v.played = note + shift (v.patch); v.pitch = want_[glide] > 0.0f && from >= 0 ? from + shift (v.patch) : v.played;
        const bool together = choice (sync) == 0 ? v.patch.sync != 0 : choice (sync) == 1;
        for (auto& p : v.part) { if (together) p.phase = 0; else p.phase += (uint32_t) (int) (roll() * 2.0e9f); p.stage = 0; p.settled = false; p.now = p.aim = 0.0f; }
        rates (v);
        for (int o = 0; o < kOps; ++o) { auto& p = v.part[(size_t) o]; p.e = p.goal[3]; p.over = outputOf (v, o); }
        v.past.fill (0.0f); v.fb = v.fbAim = (float) feedbackOf (v); v.fbSlope = 0.0f; v.out = v.outAim = (float) (trim / v.way.heardCount); v.outSlope = 0.0f; v.last = false; v.bend = pitchLevel (v.patch.pitchLevel[3]); v.bendStage = 0;
        if (v.patch.lfoSync != 0) { lfoAt_ = 0.0; held_ = roll(); }
        if (left_ == 0) return;                       // the next tick is due anyway
        steer (v, left_);
    }

    int wayOf (const Patch& p) const noexcept { const int a = choice (algorithm); return a == 0 ? p.algorithm : std::clamp (a - 1, 0, 31); }

    void rates (Voice& v) noexcept
    {
        for (int o = 0; o < kOps; ++o)
        {
            auto& p = v.part[(size_t) o]; const Op& x = v.patch.op[(size_t) o];
            for (size_t s = 0; s < 4; ++s) { p.speed[s] = envelopeSpeed (quick (x.rate[s], x.rateScaling, v.played)); p.goal[s] = envelopeLevel (x.level[s]); }
        }
    }

    // --- 32 inner samples at a time ---
    void rest (int n) noexcept      // nobody plays: only the wave of the LFO goes on
    {
        left_ = 0; double trim; const Patch& p = chosen (trim); lfoAt_ += n * lfoHertz (p.lfoSpeed) * want_[lfoSpeed] / fs_; if (lfoAt_ >= 1.0) { lfoAt_ -= std::floor (lfoAt_); held_ = roll(); }
        for (size_t i = 0; i < kCount; ++i) now_[i] = want_[i]; bend_ = bendWant_; wheel_ = wheelWant_; press_ = pressWant_; breath_ = breathWant_; volume_ = volumeOf(); volumeStep_ = 0.0f; index_ = 0.01 * now_[modulation];
    }

    void control (int n) noexcept
    {
        const double dt = n / fs_, near5 = 1.0 - std::exp (-dt / 0.005), near2 = 1.0 - std::exp (-dt / 0.0015);
        for (size_t i = 0; i < kCount; ++i) now_[i] += (float) near5 * (want_[i] - now_[i]);
        bend_ += near5 * (bendWant_ - bend_); wheel_ += near5 * (wheelWant_ - wheel_); press_ += near5 * (pressWant_ - press_); breath_ += near5 * (breathWant_ - breath_);
        perKey_.glide (near5);
        const float loud = volumeOf(); volumeStep_ = (loud - volume_) / (float) n;
        const Voice* latest = nullptr; for (const auto& v : voices_) if (v.active && (latest == nullptr || v.order > latest->order)) latest = &v;
        if (latest != nullptr)
        {
            lfoAt_ += dt * lfoHertz (latest->patch.lfoSpeed) * now_[lfoSpeed]; if (lfoAt_ >= 1.0) { lfoAt_ -= std::floor (lfoAt_); held_ = roll(); }
            const int own = choice (lfoWave), wave = own == 0 ? latest->patch.lfoWave : own - 1; const double x = lfoAt_;
            lfoRaw_ = wave == 0 ? (x < 0.5 ? 4.0 * x - 1.0 : 3.0 - 4.0 * x) : wave == 1 ? 1.0 - 2.0 * x : wave == 2 ? 2.0 * x - 1.0 : wave == 3 ? (x < 0.5 ? 1.0 : -1.0) : wave == 4 ? std::sin (2.0 * kPi * x) : held_;
        }
        index_ = 0.01 * now_[modulation]; lfo_ += near2 * (lfoRaw_ - lfo_);              // the corners of a square would click
        for (auto& v : voices_) if (v.active) steer (v, n);
    }

    // The level of an operator without its envelope: dial, keyboard, velocity, and what is laid over them.
    double outputOf (const Voice& v, int o) const noexcept
    {
        const Op& x = v.patch.op[(size_t) o]; const bool heard = (v.way.heard >> o & 1u) != 0; const double dial = now_[(size_t) (firstOp + 3 * o + 2)];
        double steps = std::clamp (attenuation (x.output + dial) - acrossKeys (x, v.played), 0.0, 127.0);
        const double pushed = std::max ((double) v.touch, press_); const int to = choice (touch);
        double oct = -steps / 8.0 + fromVelocity (x.velocity * 0.01 * now_[velocity], v.hard);
        if (! heard) oct += 1.5 * breath_ + (to == 2 ? 1.5 * pushed : 0.0); else if (to == 3) oct -= 1.5 * (1.0 - pushed);
        return std::clamp (oct, -16.0, kCeiling);
    }
    // Frequencies that do not move by themselves: the ratio with its detuning, or minus the hertz of a fixed one.
    void tune (Voice& v) noexcept
    {
        static constexpr double spread[kOps] { -1.0, 0.8, 1.0, -0.8, 0.35, -0.35 }; v.tunedFor = v.pitch; v.tunedSpread = now_[detune]; v.hz = hertz (v.pitch);
        for (int o = 0; o < kOps; ++o)
        {
            const Op& x = v.patch.op[(size_t) o]; const int coarse = choice (firstOp + 3 * o + 1); const double beside = std::exp2 ((detuneCents (x.detune, v.hz) + spread[o] * now_[detune]) / 1200.0);
            v.part[(size_t) o].ratio = beside * (coarse > 0 ? (coarse == 1 ? 0.5 : coarse - 1.0) : x.fixed != 0 ? -fixedHertz (x) : ratioOf (x));
        }
    }
    double feedbackOf (const Voice& v) const noexcept { return feedbackDepth (v.patch.feedback + (double) now_[feedback]); }

    void steer (Voice& v, int n) noexcept
    {
        if (v.last) { v.active = false; return; }
        const double dt = n / fs_; const float per = 1.0f / (float) (n * over_); v.age += dt;
        // A new sound or wiring under a held key: down, change, and up again.
        if (v.version != version_ && v.gain <= 0.0)
        {
            double trim; const auto stay = v.patch.transpose; v.patch = chosen (trim); v.patch.transpose = stay; v.trim = trim; v.way = kAlgorithms[(size_t) wayOf (v.patch)]; v.version = version_; v.tunedFor = -1.0; rates (v);
            for (int o = 0; o < kOps; ++o) { v.part[(size_t) o].over = outputOf (v, o); v.part[(size_t) o].settled = false; } v.past.fill (0.0f); shownWay_.store ((float) (wayOf (v.patch) + 1), std::memory_order_relaxed);
        }
        const bool down = v.dying || v.version != version_; v.gain = std::clamp (v.gain + (down ? -1.0 : 1.0) * dt / 0.004, 0.0, 1.0);

        // pitch
        if (v.pitch != v.played) { const double t = 0.001 * want_[glide], step = t > 0.0 ? 12.0 * dt / t : 1.0e9; v.pitch = v.pitch < v.played ? std::min ((double) v.played, v.pitch + step) : std::max ((double) v.played, v.pitch - step); }
        {
            const double goal = pitchLevel (v.patch.pitchLevel[(size_t) v.bendStage]), step = pitchSpeed (v.patch.pitchRate[(size_t) v.bendStage]) * dt;
            if (std::abs (goal - v.bend) <= step) { v.bend = goal; if (v.bendStage < 2) ++v.bendStage; } else v.bend += goal > v.bend ? step : -step;
        }
        const double wait = lfoDelay (v.patch.lfoDelay), in = v.age < wait ? 0.0 : std::min (1.0, (v.age - wait) / (0.01 + 0.5 * wait)), pushed = choice (touch) == 1 ? std::max ((double) v.touch, press_) : 0.0;
        const double shake = lfo_ * (in * (pitchSense (v.patch.lfoSense) * v.patch.lfoPitch / 99.0 + 0.01 * now_[lfoPitch]) + 0.01 * now_[wheel] * (wheel_ + pushed));
        if (v.tunedFor != v.pitch || v.tunedSpread != now_[detune]) tune (v);
        const double moved = v.hz * std::exp2 ((bend_ + perKey_.bend (v.note) + v.bend + shake) / 12.0), unit = 4294967296.0 / inner_, follow = 1.0 - std::exp (-dt / 0.004);
        const double dip = in * v.patch.lfoLevel / 99.0 * 0.5 * (1.0 - lfo_), all = 0.5 * (1.0 - lfo_) * 0.01 * now_[lfoLevel];

        double top = -16.0; bool ended = true;
        for (int o = 0; o < kOps; ++o)
        {
            auto& p = v.part[(size_t) o]; const Op& x = v.patch.op[(size_t) o]; const bool heard = (v.way.heard >> o & 1u) != 0;
            const double f = p.ratio < 0.0 ? -p.ratio : moved * p.ratio; const bool fits = f < 0.49 * inner_; p.step = (uint32_t) (fits ? f * unit : 0.0);

            p.over += follow * (outputOf (v, o) + (heard ? 0.0 : 2.0 * perKey_.bright (v.note)) - p.over); envelope (p, dt, heard);
            const double total = p.e + p.over; if (heard) { top = std::max (top, total); ended = ended && p.settled && total <= kFloor + 0.01; }
            double g = total <= kFloor + 0.01 || ! fits ? 0.0 : std::exp2 (total - levelSense (x.tremolo) * dip) * std::min (1.0, total - kFloor);   // the last step leads to nothing
            g *= now_[(size_t) (firstOp + 3 * o)]; if (heard) g *= 1.0 - all;
            p.now = p.aim; p.aim = (float) g; p.slope = (p.aim - p.now) * per;
        }
        v.loudest = top; v.last = ended || (v.dying && v.gain <= 0.0);
        v.fb = v.fbAim; v.fbAim = (float) feedbackOf (v); v.fbSlope = (v.fbAim - v.fb) * per; v.out = v.outAim; v.outAim = (float) (v.gain * v.trim / v.way.heardCount); v.outSlope = (v.outAim - v.out) * per;
        if ((ended || (v.dying && v.gain <= 0.0)) && v.out <= 1.0e-9f + (ended ? 9.0f : 0.0f)) { bool still = true; for (int o = 0; o < kOps; ++o) if ((v.way.heard >> o & 1u) != 0 && v.part[(size_t) o].now > 1.0e-6f && ended) still = false; if (still) v.active = false; }
    }

    // One tick of an envelope. It moves in octaves of amplitude: straight down, and up in a curve that slows down towards the
    // top, two to eleven times as fast as the way down. The output level belongs to it: a quiet operator reaches the floor sooner.
    void envelope (Voice::Part& p, double dt, bool heard) const noexcept
    {
        const double lowest = std::min (0.0, kFloor - p.over); p.e = std::max (p.e, lowest);
        const double times[4] { want_[attack], heard ? want_[decay] : want_[modDecay], heard ? want_[decay] : want_[modDecay], want_[release] };
        for (int guard = 0; guard < 6; ++guard)
        {
            const double goal = std::max (p.goal[p.stage], lowest), speed = p.speed[p.stage] / std::max (0.01, times[p.stage]);
            if (p.e < goal - 1.0e-6)
            {
                p.e = std::max (p.e, std::min (goal, kFloor + kJump - p.over)); const double u = 1.5 - p.e - p.over, next = 1.5 - p.over - u * std::exp (-speed * dt);
                if (next < goal) { p.e = next; return; }
                dt = std::max (0.0, dt - std::log (u / (1.5 - goal - p.over)) / speed);
            }
            else if (p.e > goal + 1.0e-6) { const double next = p.e - speed * dt; if (next > goal) { p.e = next; return; } dt = std::max (0.0, dt - (p.e - goal) / speed); }
            p.e = goal; if (p.stage >= 2) { p.settled = true; return; } ++p.stage;
        }
    }

    // --- sound ---
    void sing (Voice& v, float* sum, int n) noexcept
    {
        std::array<std::array<float, kTickMost>, kOps> out; const auto& w = v.way;
        if (w.source == w.target) for (int o = kOps - 1; o >= 0; --o) run (v, o, out, 0, n);
        else        // the way back leads over several operators; it takes three samples or more, so three at a time will do
        {
            for (int at = 0; at < n; at += 3) for (int o = kOps - 1; o >= w.source; --o) run (v, o, out, at, std::min (n, at + 3));
            for (int o = w.source - 1; o >= 0; --o) run (v, o, out, 0, n);
        }
        std::array<float, kTickMost> heard; std::fill_n (heard.begin(), n, 0.0f);
        for (int o = 0; o < kOps; ++o) if ((w.heard >> o & 1u) != 0) for (int i = 0; i < n; ++i) heard[(size_t) i] += out[(size_t) o][(size_t) i];
        float g = v.out; for (int i = 0; i < n; ++i) { g += v.outSlope; sum[i] += g * heard[(size_t) i]; } v.out = g;
    }

    void run (Voice& v, int o, std::array<std::array<float, kTickMost>, kOps>& all, int from, int to) noexcept
    {
        auto& p = v.part[(size_t) o]; auto& out = all[(size_t) o]; const auto& w = v.way; const bool loop = w.target == o, source = w.source == o; float a = p.now; uint32_t phase = p.phase;
        std::array<float, kTickMost> in; const unsigned by = w.from[o];
        if (by != 0)
        {
            const float depth = (float) (kFullIndex * index_); std::fill (in.begin() + from, in.begin() + to, 0.0f);
            for (int m = 0; m < kOps; ++m) if ((by >> m & 1u) != 0) for (int i = from; i < to; ++i) in[(size_t) i] += depth * all[(size_t) m][(size_t) i];
        }
        if (loop || source)
        {
            // The original's feedback is the mean of its last two samples. They are fetched from as long ago as they were there.
            float fb = v.fb; const auto ago = [&] (double d) { const int k = (int) d; const float f = (float) (d - k); const auto x = [&] (int back) { return v.past[(size_t) (v.pastAt - back) & 15u]; }; return x (k) + f * (x (k + 1) - x (k)); };
            for (int i = from; i < to; ++i)
            {
                float turned = by != 0 ? in[(size_t) i] : 0.0f;
                if (loop) { fb += v.fbSlope; const double late = source ? 0.0 : (double) (i - from); turned += fb * 0.5f * (ago (nearTap_ - late) + ago (farTap_ - late)); }
                a += p.slope; out[(size_t) i] = a * sine (phase + turn (turned)); phase += p.step;
                if (source) { v.past[(size_t) v.pastAt & 15u] = out[(size_t) i]; ++v.pastAt; }
            }
            if (loop) v.fb = fb;
        }
        else if (by != 0) for (int i = from; i < to; ++i) { a += p.slope; out[(size_t) i] = a * sine (phase + turn (in[(size_t) i])); phase += p.step; }
        else if (a == 0.0f && p.slope == 0.0f) { std::fill (out.begin() + from, out.begin() + to, 0.0f); phase += p.step * (uint32_t) (to - from); }
        else for (int i = from; i < to; ++i) { a += p.slope; out[(size_t) i] = a * sine (phase); phase += p.step; }
        p.now = a; p.phase = phase;
    }

    std::array<float, kCount> want_ {}, now_ {}; std::array<Voice, kVoices> voices_ {}; Keys keys_; Down down_; std::unique_ptr<Bank> bank_; file::Swap<Bank> swap_;
    double fs_ = 48000.0, inner_ = 192000.0, nearTap_ = 3.9, farTap_ = 7.8, lfoAt_ = 0.0, lfo_ = 0.0, lfoRaw_ = 0.0, held_ = 0.0, bendWant_ = 0.0, bend_ = 0.0, wheelWant_ = 0.0, wheel_ = 0.0, pressWant_ = 0.0, press_ = 0.0, breathWant_ = 0.0, breath_ = 0.0, index_ = 1.0;
    int over_ = 4, tick_ = 8, left_ = 0, quiet_ = 0, last_ = -1, mono_ = -1; unsigned version_ = 0, order_ = 0; uint32_t dice_ = 1; bool pedal_ = false, single_ = false; float volume_ = 0.0f, volumeStep_ = 0.0f;
    std::atomic<float> shownWay_ { 0.0f }, shownVoices_ { 0.0f }; std::array<std::atomic<float>, kOps> shownOps_ {};
    Bank file_; std::vector<FmEdit> edits_;                 // control thread: the file as it was read, and what the player has changed
};

EffectInfo describe()
{
    EffectInfo i; i.id = "synth.six-op"; i.name = "Six Sines"; i.category = "Instrument"; i.reference = "Yamaha DX7"; i.instrument = true; i.method = Method::behavioural;
    i.note = "Six sines that bend each other's phase in the 32 ways of the original, with its envelopes and levels as published, and your own voice files (.syx, one voice or 32). "
             "The sounds are our own; velocity, pitch envelope and LFO follow curves of ours, and the converter's noise and folding are left out.";
    std::vector<std::string> names { "Voice from your file" }; for (const auto& s : sounds()) names.push_back (s.name);
    std::vector<std::string> ways { "As in the sound" }; for (int k = 1; k <= 32; ++k) ways.push_back (std::to_string (k));
    std::vector<std::string> ratios { "As in the sound", "0.50" }; for (int k = 1; k <= 31; ++k) ratios.push_back (std::to_string (k) + ".00");
    const auto pick = [&] (const char* id, const char* name, std::vector<std::string> c, float def = 0.0f) { ParamSpec p { id, name, Unit::choice, 0.0f, (float) c.size() - 1.0f, def }; p.choices = std::move (c); i.params.push_back (p); };
    const auto dial = [&] (const std::string& id, const std::string& name, Unit u, float min, float max, float def, float skew = 1.0f) { i.params.push_back ({ id, name, u, min, max, def, skew }); };
    constexpr float middle = 0.289f;               // a factor of 1 stands in the middle of the dial
    pick ("sound", "Sound", names, 1.0f); dial ("slot", "Slot in the file", Unit::none, 1.0f, 32.0f, 1.0f);
    pick ("algorithm", "Algorithm", ways); dial ("feedback", "Feedback +/-", Unit::none, -7.0f, 7.0f, 0.0f); dial ("modulation", "Modulation", Unit::percent, 0.0f, 200.0f, 100.0f);
    dial ("attack", "Attack time x", Unit::ratio, 0.1f, 10.0f, 1.0f, middle); dial ("decay", "Decay time x", Unit::ratio, 0.1f, 10.0f, 1.0f, middle); dial ("mod-decay", "Modulation decay x", Unit::ratio, 0.1f, 10.0f, 1.0f, middle); dial ("release", "Release time x", Unit::ratio, 0.1f, 10.0f, 1.0f, middle);
    pick ("lfo-wave", "LFO wave", { "As in the sound", "Triangle", "Saw down", "Saw up", "Square", "Sine", "Sample and hold" }); dial ("lfo-speed", "LFO speed x", Unit::ratio, 0.1f, 10.0f, 1.0f, middle);
    dial ("lfo-pitch", "LFO pitch depth +", Unit::cents, 0.0f, 200.0f, 0.0f, 0.5f); dial ("lfo-level", "LFO level depth +", Unit::percent, 0.0f, 100.0f, 0.0f); pick ("key-sync", "Oscillator key sync", { "As in the sound", "On", "Off" });
    for (int o = 1; o <= kOps; ++o)
    {
        const auto n = std::to_string (o); i.params.push_back ({ "op" + n + "-on", "Operator " + n, Unit::onOff, 0.0f, 1.0f, 1.0f });
        pick (("op" + n + "-coarse").c_str(), ("Frequency " + n).c_str(), ratios); dial ("op" + n + "-level", "Output level " + n + " +/-", Unit::none, -99.0f, 99.0f, 0.0f);
    }
    dial ("detune", "Detune spread", Unit::cents, 0.0f, 25.0f, 0.0f, 0.5f); dial ("velocity", "Key velocity depth", Unit::percent, 0.0f, 200.0f, 100.0f); dial ("transpose", "Key transpose", Unit::semitones, -24.0f, 24.0f, 0.0f);
    pick ("mode", "Voices", { "16 voices", "One voice" }); dial ("glide", "Portamento, per octave", Unit::milliseconds, 0.0f, 2000.0f, 0.0f, 0.4f); dial ("wheel", "Wheel vibrato", Unit::cents, 0.0f, 200.0f, 40.0f, 0.5f);
    pick ("touch", "Aftertouch", { "Nothing", "Vibrato", "Brightness", "Loudness" }, 2.0f); dial ("level", "Volume", Unit::decibel, -24.0f, 12.0f, 0.0f);
    return i;
}
} // namespace

unsigned HasFmVoices::wiring (int a, int op) noexcept { return kAlgorithms[(size_t) std::clamp (a, 0, 31)].from[std::clamp (op, 0, kOps - 1)]; }
unsigned HasFmVoices::heard (int a) noexcept { return kAlgorithms[(size_t) std::clamp (a, 0, 31)].heard; }
std::pair<int, int> HasFmVoices::loop (int a) noexcept { const auto& w = kAlgorithms[(size_t) std::clamp (a, 0, 31)]; return { w.source, w.target }; }

void addFmSix (mr::Registry& r) { const auto info = describe(); r.add ({ info, [info] { return std::make_unique<FmSix> (info); } }); }
} // namespace mr::synth
