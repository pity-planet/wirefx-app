// Later BOSS drives: the OD-3, the OS-2, and the two-mode versions of the SD-1 and the DS-1.
#include "Pedal.h"

namespace mr::drive
{
static void addHazelDrive (Registry& r)
{
    Pedal ("drive.hazel", "Hazel Drive", "BOSS OD-3 OverDrive",
           "Both gain stages solved from the component values of a published drawing: a discrete op-amp with diodes in its loop, then a single JFET with diodes from drain to gate, "
           "a notch near 500 Hz in front of them and a shallower one near 1.7 kHz behind. "
           "The drawing adds a 47 pF capacitor against oscillation that the original does not have. "
           "With a hot input the original is quieter than bypass even at full Level: 3 dB are added after the circuit. The output buffer is taken as linear.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 8, { "LEVEL" })
        .trimDb (3.0)
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.7;  V VB vb 0 4.35;  IN in;  R R1 in a1 10k;  C C1 a1 a 47n;  R R2 a vb 1M;
# two source followers
JB Q1 va a b 2SK184GR;  R R3 b 0 10k;  C C2 b c 18n;  R R4 c vb 100k;  JB Q2 va c d 2SK184GR;  R R5 d 0 10k;
# notch, then a pair of diodes that keeps hot inputs off the stage
C C3 d e 1u;  R R6 e f 10k;  R R8 f g 10k;  C C4 e g 10n;  R R7 f f1 3.3k;  C C5 f1 0 56n;
D D2 g h 1N914;  D D3 h g 1N914;  C C6 h 0 1u;  R R9 g vb 220k;  R R10 g 0 220k;
# discrete op-amp with diodes in its loop
JB Q3 i g j 2SK184GR;  R R11 va i 2.7k;  JB Q4 va k j 2SK184GR;  R R12 j 0 6.8k;  Q Q5 l i va 2SA1335;  R R15 l 0 2.7k;
C C7 k k1 470n;  R R13 k1 0 470;  C C8 k l 47p;  D D4 l k 1N914;  D D5 k l 1N914;  R R14 k m 3.3k;  P DRIVE m l l 100k A;
# one JFET with diodes from drain to gate
R> R16 l n 100k;  C C9 n o 56n;  R R17 o 0 33k;  C C10 o 0 1.2n;  J Q6 q o p 2SK184GR;  R R18 va q 10k;  R R20 p 0 2.2k;
R R19 p p1 1k;  C C12 p1 0 10u;  C C11 q r 470n;  D D6 o r 1N914;  D D7 r o 1N914;
# low-pass, gain of eight, the second notch
R R21 q s 4.7k;  C C13 s 0 12n;  C C14 s t 1u;  R R22 t u 47k;  R R23 u vb 150k;
U IC1A u v w M5218 7.7 1;  R R24 v v1 1k;  C C15 v1 0 10u;  R R25 v w 6.8k;
R R26 w x 12k;  C C16 w w1 6.8n;  R R27 w1 x 4.7k;  R R28 x y 12k;  R R29 x x1 4.7k;  C C17 x1 y 18n;  U IC1B vb x y M5218 7.7 1;
# tone, level, output buffer
C C18 y z 33n;  P TONE z1 z2 z 10k B;  C C19 z1 0 22n;  P LEVEL 0 lw z2 100k B;  C C20 lw aa 1u;  R R30 aa vb 100k;
QL Q7 va aa bb 2SC2458;  R R31 bb 0 10k;  C C21 bb cc 1u;  R R32 cc 0 100k;  R R33 cc out 1k;  OUT out;
)")
        .addTo (r);
}

static void addYarrowDrive (Registry& r)
{
    Pedal ("drive.yarrow", "Yarrow Drive", "BOSS OS-2 OverDrive/Distortion",
           "What is known of the original is its plan: a soft clipper with one diode against two like the SD-1, beside it a hard one with two bass knees like the RAT, "
           "one Drive with two gangs of 270 k for both, Color between them and one tone control behind. That plan is followed; no drawing with values was at hand, so the other values are ours. "
           "With a hot input the original is quieter than bypass even at full Level: 4 dB are added after the circuit.")
        .knob ("drive", "Drive", 5, { "DRIVE_A", "DRIVE_B" })
        .knob ("color", "Color", 5, { "COLOR" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 8, { "LEVEL" })
        .behavioural()
        .trimDb (4.0)
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.4;  V VB vb 0 4.2;  IN in;  R R1 in a1 1k;  C C1 a1 a 47n;  R R2 a vb 1M;
# input buffer
JB Q1 va a b 2SK184GR;  R R3 b 0 10k;
# soft: one diode one way, two the other
C C2 b c 47n;  R R4 c vb 100k;  U A1 c d e JRC4558 7.4 1;  R R5 d d1 3.3k;  C C3 d1 vb 100n;  R R6 d f 22k;
P DRIVE_A f e e 270k A;  D D1 d e 1N4148;  D D2 e d2 1N4148;  D D3 d2 d 1N4148;  C C4 d e 47p;
# hard: two bass knees, two diodes to the reference
C C5 b m 47n;  R R7 m vb 100k;  U B1 m n o JRC4558 7.4 1;  R R8 n n1 270;  C C6 n1 vb 1u;  R R9 n n2 2.2k;  C C7 n2 vb 1u;
P DRIVE_B n o o 270k A;  C C8 n o 100p;  C C9 o p 1u;  R R10 p q 2.2k;  D D4 q vb 1N4148;  D D5 vb q 1N4148;
R R11 q r 10k;  C C10 r vb 3.3n;  U B2 r s s JRC4558 7.4 1;
# Color, then the tone stage
P COLOR e t s 20k B;  U M1 t u u JRC4558 7.4 1;  R R12 u h 10k;  C C11 h vb 10n;  U M2 h i j JRC4558 7.4 1;
P TONE h w i 20k W;  C C12 w w1 27n;  R R13 w1 0 470;  R R14 i j 10k;  C C13 i j 4.7n;
# level and output buffer
C C14 j k 1u;  R R15 k k1 4.7k;  P LEVEL vb l k1 10k B;  C C15 l x 47n;  R R16 x vb 1M;  QL Q2 va x y 2SC2458;
R R17 y 0 10k;  C C16 y y1 1u;  R R18 y1 0 100k;  R R19 y1 out 1k;  OUT out;
)")
        .addTo (r);
}

static void addRowanDrive (Registry& r)
{
    Pedal ("drive.rowan", "Rowan Drive", "BOSS SD-1W Super OverDrive (Waza Craft)",
           "Standard is the circuit of the SD-1 between the buffers of this version. Custom adds a second gain leg that brings bass and gain, with the values of a published adaptation, "
           "and 2 dB below 1 kHz from a stage whose values are ours. Drive has a straight track of 1 M, as on the original: most of its gain lies between 0 and 2. Op-amps stand in the place of the original's discrete amplifiers, "
           "so how they themselves overload is not modelled.")
        .knob ("drive", "Drive", 1.5, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 9.8, { "LEVEL" })
        .choice ("mode", "Mode", 1, { { "standard", "Standard" }, { "custom", "Custom" } })
        .behavioural()
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.7;  V VB vb 0 4.35;  IN in;  R R1 in a1 10k;  C C1 a1 a 2.2u;  R R2 a vb 1M;  C C2 a 0 150p;
# input buffer; a resistor stands for its current source
JB Q1 va a b 2SK184GR;  R R3 b 0 3.3k;  C C3 b c 18n;  R R5 c vb 100k;
# clipper: one diode one way, two the other
U A1 c d e JRC4580 7.9 0.8;  C C5 d g 47n;  R R6 g vb 4.7k;  [mode=custom] C C6 d g1 33n;  [mode=custom] R R7 g1 vb 10k;
R R8 d f 33k;  P DRIVE f e e 1M B;  D D4 d e 1S2473;  D D5 e d1 1S2473;  D D6 d1 d 1S2473;
# low-pass, then the tone stage with 10 nF across it
R R9 e h 10k;  C C7 h vb 18n;  U A2 h i j JRC4580 7.9 0.8;  P TONE h w i 20k W;  C C8 w w1 27n;  R R10 w1 0 470;
R R11 i j 10k;  C C9 i j 10n;
# our stage of Custom: 2 dB below 1 kHz
U A3 j s k JRC4580 7.9 0.8;  R RF s k 2.6k;  C CF s k 68n;  C CG s s1 10u;  R RH s1 0 1M;  [mode=custom] R RG s1 0 10k;
# level and output buffer
C C11 k k1 2.2u;  R R12 k1 l 4.7k;  P LEVEL 0 m l 10k B;  C C13 m o 100n;  R R15 o vb 100k;  QL Q3 va o p 2SC2458;
R R16 p 0 10k;  C C14 p q 2.2u;  R R17 q 0 100k;  R R26 q out 1k;  OUT out;
)")
        .addTo (r);
}

static void addAgateDistortion (Registry& r)
{
    Pedal ("drive.agate", "Agate Distortion", "BOSS DS-1W Distortion (Waza Craft)",
           "No drawing of this version has been published. Standard follows the values of the early DS-1, which it is said to repeat. Custom is ours after the maker's description: "
           "mids where the other mode has its dip, more sensitivity and gain, a tone control for the upper mids, and 6 dB more level. "
           "With a hot input the original is quieter than bypass: 11 dB are added after the circuit, the same for both modes. The output buffer is taken as linear.")
        .knob ("dist", "Distortion", 4, { "DIST" })
        .knob ("tone", "Tone", 4, { "TONE" })
        .knob ("level", "Level", 7.3, { "LEVEL" })
        .choice ("mode", "Mode", 1, { { "standard", "Standard" }, { "custom", "Custom" } })
        .behavioural()
        .trimDb (11.0)
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 1k;  C C1 a1 a 47n;  R R2 a vb 1M;
# input buffer
JB Q1 va a b 2SK184GR;  R R3 b 0 10k;
# booster
C C2 b c 42.7n;  R R4 c 0 100k;  R R5 c d 470k;  C C3 c d 250p;  R R6 va d 10k;  Q Q2 d c e 2SC2240;
[mode=standard] R R7 e 0 22;  [mode=custom] R R7C e 0 12;
# gain stage
C C4 d h 470n;  R R8 h vb 100k;  R R9 h i 100;  U A1 i j k JRC4580 8 1;  C C5 k j 250p;  P DIST k j j1 100k B;
[mode=standard] R R10 j1 j2 4.7k;  [mode=custom] R R10C j1 j2 2.7k;  C C7 j2 0 1u;
# diodes, then the tone blend; Custom moves its two halves together
R R12 k l 2.2k;  C C8 l m 470n;  D D4 vb m 1S2473;  D D5 m vb 1S2473;  C C9 m vb 10n;  R R13 m n 6.8k;
[mode=standard] C C11 n vb 100n;  [mode=custom] C C11C n vb 39n;  C C10 m q 22n;  [mode=custom] C C10C m q 33n;
R R14 q p 2.2k;  R R15 p vb 6.8k;  P TONE n r p 20k B;  P LEVEL vb s r 100k B;
# output buffer
R R16 s s1 10k;  C C12 s1 t 47n;  R R17 t vb 1M;  QL Q3 va t u 2SC2240;  R R18 u 0 10k;  C C13 u u1 1u;
R R19 u1 out 1k;  R R20 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addBossVariants (Registry& r)
{
    addHazelDrive (r);
    addYarrowDrive (r);
    addRowanDrive (r);
    addAgateDistortion (r);
}
} // namespace mr::drive
