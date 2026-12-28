// One op-amp with far more gain than it can deliver, and diodes to ground behind it.
// Its bandwidth and slew rate shape the wave before the diodes see it.
#include "Pedal.h"

namespace mr::drive
{
void addFlintDistortion (Registry& r)
{
    Pedal ("drive.flint", "Flint Distortion", "Pro Co RAT (LM308 version, 1978 to mid 1990s)",
           "Every stage solved from component values. The op-amp's 0.3 V/us and 1 MHz are part of the sound and are modelled. "
           "Filter gets darker clockwise, as on the original. Blend is ours: it mixes in the dry input after the circuit.")
        .knob ("distortion", "Distortion", 5, { "DISTORTION" })
        .knob ("filter", "Filter", 4, { "FILTER" })
        .knob ("level", "Level", 9.6, { "VOLUME" })
        .blend (100)
        .oversampling (8)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a 22n;  R R1 a vb 1M;  R R2 a b 1k;  C C2 b 0 1n;
# gain stage with two bass knees
U IC1 b c d LM308 8 1;  C C4 c d 100p;  P DISTORTION d c c 100k A;  R R3 c e 47;  C C5 e 0 2.2u;  R R4 c f 560;
C C6 f 0 4.7u;
# diodes and low-pass
C C7 d g 4.7u;  R R5 g h 1k;  D D2 h 0 1N4148;  D D3 0 h 1N4148;  P FILTER i h h 100k A;  R R6 i j 1.5k;
C C8 j 0 3.3n;
# follower and volume
C C9 j k 22n;  R R7 k 0 1M;  JB Q1 va k l 2N5458;  R R8 l 0 10k;  C C10 l m 1u;  P VOLUME 0 out m 100k A;  OUT out;
)")
        .addTo (r);
}

void addMonsoonDistortion (Registry& r)
{
    Pedal ("drive.monsoon", "Monsoon Distortion", "EarthQuaker Devices Life Pedal V2 (octave and distortion)",
           "Every stage solved from component values: the octave path with its phase splitter and germanium rectifier, the slow op-amp behind it, and three clipping arrangements. "
           "The boost side of the original is a block of its own.")
        .knob ("distortion", "Distortion", 5, { "DISTORTION" })
        .knob ("filter", "Filter", 3, { "FILTER" })
        .knob ("octave", "Octave", 3, { "OCTAVE" })
        .knob ("level", "Level", 9.5, { "AMPLITUDE" })
        .choice ("clipping", "Clipping", 2, { { "opamp", "Op-Amp" }, { "asymmetrical", "Asymmetric" }, { "symmetrical", "Symmetric" } })
        .oversampling (8)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in 0 100p;  R R2 in a1 1k;  C C2 a1 a 100n;  R R3 a 0 1M;
# source follower
JB Q1 va a s1 PF5102;  R R4 s1 0 10k;
# octave: gain stage, phase splitter, rectifier, follower
R> W1 s1 s2 1;  C C3 s2 b2 100n;  R R5 va b2 470k;  R R6 b2 0 47k;  Q Q2 c2 b2 e2 2N5089;  R R7 va c2 22k;  R R8 e2 0 2.2k;
Q Q3 c3 c2 e3 2N5087;  R R9 va e3 10k;  R R10 c3 0 10k;  C C4 e3 p1 100n;  C C5 c3 p2 100n;  R R11 p1 mid 100k;
R R12 p2 mid 100k;  R R13 va mid 47k;  R R14 mid 0 47k;  D D1 p1 q 1N34A;  D D2 p2 q 1N34A;  QB Q4 va q e4 2N5089;
R R15 e4 0 10k;
# blend of straight and octave
R> W2 s1 s3 1;  C C6 s3 o1 1u;  R> W3 e4 e5 1;  C C7 e5 o3 1u;  P OCTAVE o1 ow o3 50k B;  C C8 ow x 22n;  R R16 x vb 1M;  R R17 x y 1k;
C C10 y 0 1n;
# gain stage with two bass knees
U IC1 y z w LM308 8 1;  C C14 z w 100p;  P DISTORTION w z z 100k A;  R R21 z z1 47;  C C13 z1 0 2.2u;
R R20 z z2 560;  C C9 z2 0 4.7u;
# diodes and low-pass
C C16 w g 4.7u;  R R22 g h 1k;  [clipping=symmetrical] D D6 0 h 1N4148;  [clipping=symmetrical] D D7 h 0 1N4148;
[clipping=asymmetrical] D D5 h 0 1N4148;  [clipping=asymmetrical] D D4 0 h1 LEDRED;
[clipping=asymmetrical] D D3 h1 h 1N4148;  P FILTER i h h 100k A;  R R23 i j 1.5k;  C C17 j 0 3.3n;
# follower and volume
C C18 j k 22n;  R R24 k 0 1M;  JB Q5 va k l PF5102;  R R25 l 0 10k;  C C19 l m 1u;  P AMPLITUDE 0 out m 100k A;
OUT out;
)")
        .addTo (r);
}

void addPebbleDistortion (Registry& r)
{
    Pedal ("drive.pebble", "Pebble Distortion", "MXR Distortion+",
           "Solved from component values, with the bandwidth and slew rate of the original's op-amp. "
           "More distortion means less bass, because the control sits in series with the 47 nF capacitor. "
           "With a hot input the original is quieter than bypass even at full Level: 6.5 dB are added after the circuit.")
        .knob ("distortion", "Distortion", 5, { "DISTORTION" })
        .knob ("level", "Level", 10, { "OUTPUT" })
        .trimDb (6.5)
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in 0 1n;  C C4 in a1 10n;  R R1 a1 a 10k;  R R2 a vb 1M;
# gain stage
U IC1 a b c LM741 8 1;  R R3 b c 1M;  C C6 b d 47n;  R R4 d e 4.7k;  P DISTORTION 0 0 e 500k C;
# germanium diodes and level
C C7 c f 1u;  R R5 f g 10k;  C C8 g 0 1n;  D D2 0 g 1N270;  D D3 g 0 1N270;  P OUTPUT 0 out g 50k A;  OUT out;
)")
        .addTo (r);
}

void addGravelDrive (Registry& r)
{
    Pedal ("drive.gravel", "Gravel Drive", "DOD Overdrive Preamp 250 (grey, 1979)",
           "Solved from component values, with the bandwidth and slew rate of the original's op-amp. "
           "A relative of Pebble Distortion with silicon diodes: twice the output and a harder knee.")
        .knob ("gain", "Gain", 5, { "GAIN" })
        .knob ("level", "Level", 9.9, { "LEVEL" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in 0 2.2n;  C C4 in a1 10n;  R R1 a1 a 10k;  R R2 a vb 1M;
# gain stage
U IC1 a b c LM741 8 1;  R R3 b c 1M;  C C6 b d 47n;  R R4 d e 4.7k;  P GAIN 0 0 e 500k C;
# silicon diodes and level
C C7 c f 4.7u;  R R5 f g 10k;  C C8 g 0 1n;  D D2 0 g 1N4148;  D D3 g 0 1N4148;  P LEVEL 0 out g 100k A;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
