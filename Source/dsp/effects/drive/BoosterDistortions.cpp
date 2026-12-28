// One board in three versions: a transistor stage with 40 dB of gain in front of an
// op-amp, two diodes to the reference, and a tone control that blends lows and highs.
#include "Pedal.h"

namespace mr::drive
{
void addSlateDistortion (Registry& r)
{
    Pedal ("drive.slate", "Slate Distortion", "BOSS DS-1 Distortion (1978-1994, TA7136P)",
           "Every stage solved from component values. The transistor booster clips lopsidedly before the op-amp and the diodes do. "
           "The op-amp chip's bandwidth is not published; 3 MHz is assumed. "
           "With a hot input the original is quieter than bypass even at full Level: 11 dB are added after the circuit. "
           "The output buffer is taken as linear.")
        .knob ("dist", "Distortion", 4, { "DIST" })
        .knob ("tone", "Tone", 4, { "TONE" })
        .knob ("level", "Level", 10, { "LEVEL" })
        .trimDb (11.0)
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 1k;  C C1 a1 a 47n;  R R2 a vb 470k;
# input buffer
QB Q1 va a b 2SC2240;  R R3 b 0 10k;
# booster
C C2 b c 42.7n;  R R4 c 0 100k;  R R5 c d 470k;  C C3 c d 250p;  R R6 va d 10k;  Q Q2 d c e 2SC2240;  R R7 e 0 22;
# op-amp gain stage
C C4 d h 470n;  R R8 h vb 100k;  R R9 i j 100k;  U IC1 h i k TA7136 8 1;  C C5 k j 250p;  P DIST k j j1 100k B;
R R10 j1 j2 4.7k;  C C7 j2 0 1u;
# diodes, then the tone blend
R R12 k l 2.2k;  C C8 l m 470n;  D D4 vb m 1S2473;  D D5 m vb 1S2473;  C C9 m vb 10n;  R R13 m n 6.8k;
C C11 n vb 100n;  C C10 m q 22n;  R R14 q p 2.2k;  R R15 p vb 6.8k;  P TONE n r p 20k B;  P LEVEL vb s r 100k B;
# output buffer
R R16 s s1 10k;  C C12 s1 t 47n;  R R17 t vb 1M;  QL Q3 va t u 2SC2240;  R R18 u 0 10k;  R R19 u u1 1k;
C C13 u1 out 1u;  R R20 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addShaleDistortion (Registry& r)
{
    Pedal ("drive.shale", "Shale Distortion", "BOSS DS-1 Distortion (from 1994, dual op-amp)",
           "Every stage solved from component values. The slow single-supply op-amp and its smaller coupling capacitors make this version thinner and brighter than the early one. "
           "A protection diode at the op-amp's input is left out. "
           "With a hot input the original is quieter than bypass even at full Level: 11 dB are added after the circuit. "
           "The output buffer is taken as linear.")
        .knob ("dist", "Distortion", 4, { "DIST" })
        .knob ("tone", "Tone", 4, { "TONE" })
        .knob ("level", "Level", 10, { "LEVEL" })
        .trimDb (11.0)
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 1k;  C C1 a1 a 47n;  R R2 a vb 470k;
# input buffer
QB Q1 va a b 2SC2240;  R R3 b 0 10k;
# booster
C C2 b c 47n;  R R4 c 0 100k;  R R5 c d 470k;  C C3 c d 250p;  R R6 va d 10k;  Q Q2 d c e 2SC2240;  R R7 e 0 22;
# buffer and op-amp gain stage
C C5 d f 68n;  R R8 f vb 100k;  R R9 f g 47k;  U IC1B g h h BA728 8 0;  R R10 i j 100k;  U IC1A h i k BA728 8 0;
C C6 k j 100p;  P DIST k j j1 100k B;  R R11 j1 j2 4.7k;  C C7 j2 0 470n;
# diodes, then the tone blend
R R12 k l 2.2k;  C C8 l m 470n;  D D5 vb m 1N4148;  D D7 m vb 1N4148;  C C9 m vb 10n;  R R13 m n 6.8k;
C C11 n vb 100n;  C C10 m q 22n;  R R14 q p 2.2k;  R R15 p vb 6.8k;  P TONE n r p 20k B;  P LEVEL vb s r 100k B;
# output buffer
R R16 s s1 10k;  C C12 s1 t 47n;  R R17 t vb 1M;  QL Q3 va t u 2SC2240;  R R18 u 0 10k;  R R19 u u1 1k;
C C13 u1 out 1u;  R R20 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addBasaltDistortion (Registry& r)
{
    Pedal ("drive.basalt", "Basalt Distortion", "BOSS DS-1 Distortion with the Keeley modification",
           "The later board with eight parts changed, solved from component values: a red LED on one side of the clipper leaves that half of the wave much taller. "
           "With a hot input the original is quieter than bypass even at full Level: 5 dB are added after the circuit. "
           "The output buffer is taken as linear.")
        .knob ("dist", "Distortion", 4, { "DIST" })
        .knob ("tone", "Tone", 4, { "TONE" })
        .knob ("level", "Level", 10, { "LEVEL" })
        .choice ("clip", "Clipping", 0, { { "eye", "LED" }, { "ultra", "LED + Diode" } })
        .trimDb (5.0)
        .oversampling (8)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 1k;  C C1 a1 a 100n;  R R2 a vb 470k;
# input buffer
QB Q1 va a b 2SC2240;  R R3 b 0 10k;
# booster
C C2 b c 90.9n;  R R4 c 0 100k;  R R5 c d 470k;  C C3 c d 250p;  R R6 va d 10k;  Q Q2 d c e 2SC2240;  R R7 e 0 22;
# buffer and op-amp gain stage
C C5 d f 100n;  R R8 f vb 100k;  R R9 f g 47k;  U IC1B g h h BA728 8 0;  R R10 i j 100k;  U IC1A h i k BA728 8 0;
C C6 k j 220p;  P DIST k j j1 100k B;  R R11 j1 j2 2.4k;  C C7 j2 0 1u;
# diode against LED, then the tone blend
R R12 k l 2.2k;  C C8 l m 1u;  [clip=eye] D D5 vb m 1N4148;  [clip=eye] D D7 m vb LEDRED;
[clip=ultra] D D5 vb m 1N4148;  [clip=ultra] D D7 m m9 1N4148;  [clip=ultra] D DX m9 vb LEDRED;  C CX m vb 47p;
C C9 m vb 10n;  R R13 m n 6.8k;  C C11 n vb 100n;  C C10 m q 47n;  R R14 q p 2.2k;  R R15 p vb 6.8k;
P TONE n r p 20k B;  P LEVEL vb s r 100k B;
# output buffer
R R16 s s1 10k;  C C12 s1 t 100n;  R R17 t vb 1M;  QL Q3 va t u 2SC2240;  R R18 u 0 10k;  R R19 u u1 1k;
C C13 u1 out 1u;  R R20 out 0 100k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
