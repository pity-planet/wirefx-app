#pragma once
#include "../dsp/core/Effect.h"

#include <string>
#include <utility>
#include <vector>

// Settings to begin with, for single effects: what one adds a pedal, an amp or a cabinet for.
// They are an offer. An effect's own defaults, saved rigs, scenes, copies and undo know nothing of them.
//
// Values are in the units of ParamSpec, as the knobs show them; a choice is its position in the list.
// Whatever a start does not name stands where it stood when the starts were set and measured: at the default from
// before Defaults.cpp (ParamSpec::before), as in the rigs of the app; for delays and reverbs at the default of today.
// levelDb goes to the block's level.
struct Start
{
    const char* effectId;
    const char* name;          // the use: "Edge of breakup"
    const char* use;           // one line: what it does for the player
    const char* instrument;    // "guitar", "bass" or "voice": what it was set and measured with
    std::vector<std::pair<const char*, float>> values;
    float levelDb = 0.0f;      // brings it to the loudness of the bypassed signal, plus louderDb
    bool first = false;        // the recommended one, one for each effect
    float louderDb = 0.0f;     // boosts and leads are meant to stand out by this much
};

const std::vector<Start>& starts();                                  // all but those of the instruments
const std::vector<Start>& motionStarts();                            // part of them, StartsMotion.cpp
const std::vector<Start>& toneStarts();                              // part of them, StartsTone.cpp
const std::vector<Start>& ampStarts();                               // part of them, StartsAmp.cpp
const std::vector<Start>& spaceStarts();                             // part of them, StartsSpace.cpp
const std::vector<Start>& synthStarts();                             // those of the instruments, "keys"
const std::vector<Start>& startsWantedWholeAmpsA();                  // amplifiers with several channels: StartsWanted_00c-whole-amps-a.cpp, part of starts()
const std::vector<Start>& iconStartsA();                             // those of drive/IconDrivesA.cpp, part of starts()
const std::vector<Start>& iconStartsC();                             // those of the fuzzes in fuzz/Icon*.cpp, part of starts()
const std::vector<Start>& iconStartsD();                             // those of the modulation pedals in modulation/registerIcons.cpp, part of starts()
const std::vector<Start>& startsDrives();                            // drives of the later lists: StartsDrives.cpp, part of starts()
const std::vector<Start>& startsIconE();                             // filters, pitch, compressors: StartsIconE.cpp, part of starts()
const std::vector<Start>& startsWholeStrymon();                      // BigSky and TimeLine as whole pedals: StartsWanted_00a-whole-strymon-mended.cpp, part of starts()
const std::vector<Start>& startsIconF();                             // echoes and reverbs asked for by name: StartsIconF.cpp, part of starts()
const std::vector<Start>& startsWantedWamplerB();                    // StartsWanted_b01-wampler-b.cpp, part of starts()
const std::vector<Start>& startsWantedWholeAmpsB();                  // the same for those of LaneStriped, LaneBlackCombo and LaneChapel: StartsWanted_00c-whole-amps-b.cpp, part of starts()
const std::vector<Start>& startsWantedMarshallA();                   // DSL100, JVM410H, JCM900 4100: StartsWanted_marshall-a.cpp, part of starts()
const std::vector<Start>& startsWantedWholeAmpsC();                  // the transistor combo with both channels: StartsWanted_00c-whole-amps-c.cpp, part of starts()
const std::vector<Start>& startsWantedMarshallB();                   // Marshall 1987, 1962, 1974, 2205/2210: StartsWanted_marshall-b.cpp, part of starts()
const std::vector<Start>& startsWantedMarshallC();                   // TSL100, JMP-1, Major, Vintage Modern 2466, Valvestate 8100: StartsWanted_marshall-c.cpp, part of starts()
const std::vector<Start>& startsWantedF03Amps();                     // Hot Rod Deluxe, 6505+, RG80 / RG100, JC-40: StartsWanted_f03-amps.cpp, part of starts()
const std::vector<Start>& startsWantedPreamps02A();                  // Sadowsky, Alembic F-2B, Demeter VTBP-201S, Avalon U5, REDDI: StartsWanted_preamps-02-a.cpp, part of starts()
const std::vector<Start>& startsWantedWamplerA();                    // StartsWanted_b01-wampler-a.cpp, part of starts()
const std::vector<Start>& startsWantedWamplerC();                    // StartsWanted_b01-wampler-c.cpp, part of starts()
const std::vector<Start>& startsWantedKeeleyA();                     // StartsWanted_b02-keeley-a.cpp, part of starts()
const std::vector<Start>& startsWantedRoom();                        // Hall of Fame, M300, Dispatch Master, Echorec, Wet: StartsWanted_f04-room.cpp, part of starts()
const std::vector<Start>& startsWantedOctaveFilter();                // StartsWanted_f05-octave-filter.cpp, part of starts()
const std::vector<Start>& startsWantedGain06();                      // StartsWanted_f06-gain.cpp, part of starts()
const std::vector<Start>& startsWantedComp01B();                     // StartsWanted_comp-01-b.cpp, part of starts()
const std::vector<Start>& startsWantedR02Comps();                    // StartsWanted_r02-comps.cpp, part of starts()
const std::vector<Start>& startsWantedComp01A();                     // StartsWanted_comp-01-a.cpp, part of starts()
const std::vector<Start>& startsWantedF02Strymon();                  // Flint, Mobius, Riverside, Sunset, Iridium: StartsWanted_f02-strymon.cpp, part of starts()
const std::vector<Start>& startsWanted00b();                         // pedals that are whole now: StartsWanted_00b-whole-pedals.cpp, part of starts()
const std::vector<Start>& startsWantedCompacts();                    // CH-1, BF-2, PH-3, DD-3, OC-5: StartsWanted_f01-boss.cpp, part of starts()
const std::vector<Start>& startsWantedChaseBliss();                  // StartsWanted_f07-chasebliss.cpp, part of starts()
const std::vector<Start>& startsWantedVibes();                       // StartsWanted_f08-vibe.cpp, part of starts()
const std::vector<Start>& startsWantedR01Amps();                     // Dual Showman 6G14-A, REDDI, B7K V2: StartsWanted_r01-amps.cpp, part of starts()
const std::vector<Start>& startsWantedWalrus();                      // StartsWanted_f09-walrus.cpp, part of starts()
const std::vector<Start>& startsWantedR03();                         // StartsWanted_r03-pedals.cpp, part of starts()
const std::vector<Start>& reverseStarts();                           // the reverse reverbs, for guitar, bass and "keys"
std::vector<const Start*> startsFor (const std::string& effectId);   // the recommended one first

// The whole list of values for a block: those defaults with the start's on top. False, with the reason in
// `why` and `values` untouched, when the start does not fit this registry: unknown effect or control, a value out
// of its range, a choice that is not there. One that does not fit is left out; the others stand.
bool startValues (const mr::Registry&, const Start&, std::vector<float>& values, std::string& why);
