#pragma once
// Drum patterns as plain data, a readable text form for saving them, and the
// factory set. Nothing in here is used by the audio thread.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mr
{
constexpr int kDrumTracks = 16;
constexpr int kDrumSteps = 64;
constexpr int kDrumVariations = 4;

// The sounds of a kit. Every kit has all of them.
enum DrumSound
{
    kKick, kSnare, kRim, kClap, kClosedHat, kOpenHat, kPedalHat, kTomHigh,
    kTomMid, kTomLow, kCrash, kRide, kCowbell, kShaker, kHandHigh, kHandLow,
    kNumDrumSounds
};
const char* drumSoundName (int sound) noexcept;      // "Kick", for the display
const char* drumSoundId (int sound) noexcept;        // "kick", for saved text

enum DrumSectionId
{
    kVariationA, kVariationB, kVariationC, kVariationD,   // loop
    kFillA, kFillB, kFillC, kFillD,                       // one bar, one for each variation
    kIntro, kEnding,                                      // played once
    kNumDrumSections
};

struct DrumStep
{
    uint8_t velocity = 0;       // 0 is a rest, 1..127
    uint8_t probability = 100;  // percent
    uint8_t ratchet = 1;        // 1..8 even hits inside the step
    int8_t  shift = 0;          // percent of a step, -50 (early) .. 50 (late)
    bool operator== (const DrumStep&) const = default;
};

struct DrumTrack
{
    int sound = 0;              // DrumSound; two tracks may play the same one
    int length = 16;            // 1..64 steps; the track loops at its own length
    int swing = 100;            // percent of the pattern's swing this track follows
    std::array<DrumStep, kDrumSteps> steps {};
    bool operator== (const DrumTrack&) const = default;
    bool silent() const noexcept;
};

struct DrumSection
{
    int bars = 0;               // 0: this section does not exist
    int stepsPerQuarter = 4;    // 1..12. 4: sixteenths, 2: eighths; multiples of 3 are
                                // triplets, which the swing leaves alone
    std::array<DrumTrack, kDrumTracks> tracks {};
    bool operator== (const DrumSection&) const = default;
};

// 7/8 grouped 2+2+3 has beats 7, unit 8 and groups { 2, 2, 3 }. The groups set
// the metronome's accents and the places where a fill may enter.
struct DrumMeter
{
    int beats = 4, unit = 4;                      // 1..16 over 2, 4, 8 or 16
    std::array<uint8_t, 8> groups { 1, 1, 1, 1 }; // in units, zero-terminated
    bool operator== (const DrumMeter&) const = default;

    static DrumMeter of (int beats, int unit) noexcept;    // with the usual grouping
    double quarters() const noexcept { return 4.0 * beats / unit; }
};

struct DrumPattern
{
    std::string id;             // stable, used in saved songs
    std::string name, genre;
    std::string kit;            // id of the kit it was written for
    DrumMeter meter;
    double bpm = 120.0;         // the tempo it was written for, in quarter notes
    float swing = 50.0f;        // percent, 50 = straight, 66.7 = triplet, up to 80
    int swingUnit = 16;         // 8 or 16: which off-beats the swing delays
    std::array<DrumSection, kNumDrumSections> sections {};
    bool operator== (const DrumPattern&) const = default;

    // One empty bar as variation A, with a different sound on every track.
    static DrumPattern blank (const DrumMeter& = {}, int stepsPerQuarter = 4);
};

// Clamps every field to its range and gives unused sections and tracks sane
// defaults, so that whatever is loaded can be played.
void sanitise (DrumPattern&);

// Text form, one line per track:
//     pattern id=... name="..." genre="..." kit=... meter=7/8:2+2+3 bpm=120 swing=58/16
//     section A grid=4 bars=1
//     kick x...|..x.|x.x.|....
// g s m x X are velocities 28 52 78 100 122, v87 is any other, a dot is a rest.
// After a hit: *3 ratchet, ?50 probability, >12 late, <12 early. Bars and blanks
// between steps are only for the eye. A track that is shorter than its section
// loops at its own length. 9:kick/40 is track 9 playing the kick with 40 % swing.
std::string toText (const DrumPattern&);
std::optional<DrumPattern> drumPatternFromText (const std::string& text, std::string& error);

// The steps of one line, for example "x..g|X*3?50..". Sets steps and length.
bool drumStepsFromText (const std::string& text, DrumTrack&, std::string& error);
std::string drumStepsToText (const DrumTrack&);
bool drumMeterFromText (const std::string& text, DrumMeter&);   // "7/8" or "7/8:2+2+3"
std::string drumMeterToText (const DrumMeter&);

// Written for this project. Parsed from their text form on every call; `errors`
// collects what the parser did not like, which the tests check to be nothing.
std::vector<DrumPattern> factoryDrumPatterns (std::string* errors = nullptr);
} // namespace mr
