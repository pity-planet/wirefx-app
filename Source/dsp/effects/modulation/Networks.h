#pragma once
// The linear networks of the circuit blocks, one function per piece between two
// op-amp outputs or buffers. The effects and the tests build them from here.

#include "Net.h"

namespace mr::modulation::networks
{
// Three-pole emitter-follower low-pass: r, c1 to ground, r, c2 to the emitter, r, c3 to ground.
void followerLowpass (Net&, const char* in, const char* out, double r, double c1, double c2, double c3);

// Compact Chorus
void compactEmphasis (Net&);       // jack -> output of the lifting stage
void compactAntiAlias (Net&);
void compactRecovery (Net&);
void compactMixer (Net&);          // dry, wet -> jack

// Ensemble chorus
void ensembleAntiAlias (Net&);     // includes the pre-emphasis
void ensembleRecovery (Net&);
int  ensembleOutput (Net&);        // preamp, wet -> direct jack, wet jack; returns the resistor that joins them

// Tone chorus
void toneEmphasis (Net&);
struct TonePot { int bass, treble; };
TonePot toneStage (Net&);
void toneAntiAlias (Net&);
void toneRecovery (Net&);
void toneMixer (Net&);             // dry, wet -> jack

// Pitch vibrato
void vibratoEmphasis (Net&, bool bothResistors = true);
void vibratoAntiAlias (Net&);
void vibratoRecovery (Net&, bool bothCapacitors = true); // both filters in series
void vibratoOutput (Net&);         // wet -> jack

struct Pot { int low, high; };     // the two halves of a potentiometer, as variable resistors

// Slate flanger
void slateEmphasis (Net&);
Pot  slateLimiter (Net&);          // lifted signal, wet -> into the delay line; the pot is REGEN
void slateRecovery (Net&, double trimmer);
void slateMixer (Net&);            // dry, wet -> jack

// Long-range flanger
void rangeEmphasis (Net&);
void rangeLimiter (Net&);          // lifted signal, voltage at the + input -> stage output, into the delay line
int  rangeRecovery (Net&);         // delay line -> low-passed for ENHANCE, wet for the mixer; returns the resistor of the harmonics switch
Pot  rangeEnhance (Net&, double trimmer); // wet -> + input
void rangeMixer (Net&, double mixOhms = 68.0e3); // dry, wet -> jack

// Glass flanger: the whole audio path in one, as COLOR leads from the jack back to the first
// stage and the direct sound runs around in that loop as well.
struct GlassParts { Pot colour; int wet, dry; };
GlassParts glassPath (Net&, double trimmer); // jack, delay line -> into the delay line, jack

// Battery flanger
void batteryEmphasis (Net&);       // jack, + input -> stage output, into the delay line
// `wet` leads to the mix node, `idle` from there to ground: together always 8.2k.
struct BatteryMix { Pot feedback; int wet, idle; };
BatteryMix batteryMix (Net&, double limitOhms); // wet, dry -> jack, + input

// Paired chorus
void pairedEmphasis (Net&);
void pairedFilter (Net&, bool recovery);  // the same filter behind two couplings
void pairedLowBand (Net&);
// dry A, dry B, low band, wet A, wet B -> A, B. Returns the resistor that brings wet B
// to output A while only that jack is used. The two flags leave parts out for tests.
int  pairedOutput (Net&, bool crossed = true, bool lowBand = true);

// Current phaser: jack, output of the last stage -> input amplifier
struct ColourSwitch { int through, ground; };
ColourSwitch currentInput (Net&);

// Two tower phaser
void towerSum (Net&);              // buffered input, feedback at the + input -> first stage
struct TowerMix { Pot feedback; int wet, dry; };
TowerMix towerOutput (Net&);       // last stage, buffered input -> mix, feedback

// Valve bias tremolo: splitter plate, splitter tail, oscillator -> grid
void valveHighPath (Net&);
int  valveLowPath (Net&);          // returns the resistor behind the tremolo switch
void valveLadder (Net&);           // open-circuit voltage at the 12k load -> volume pot

// Square tremolo
void squareOutput (Net&);
} // namespace mr::modulation::networks
