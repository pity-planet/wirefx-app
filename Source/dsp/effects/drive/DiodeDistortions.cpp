// Op-amp stages into diodes to ground or to the reference, each with a tone network of
// its own behind them.
#include "Pedal.h"

namespace mr::drive
{
void addBrickDistortion (Registry& r)
{
    Pedal ("drive.brick", "Brick Distortion", "Marshall Guv'nor; Marshall DriveMaster",
           "Every stage solved from component values. Gain works on two op-amp stages at once; two red LEDs set the ceiling near 1.7 V. "
           "The three tone controls act on each other as they do in the original. "
           "With a hot input the original is quieter than bypass even at full Level: 2 dB are added after the circuit.")
        .knob ("gain", "Gain", 5, { "GAIN" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("middle", "Middle", 5, { "MIDDLE" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("level", "Level", 9.5, { "LEVEL" })
        .choice ("diodes", "Diodes", 0, { { "led", "Two LEDs" }, { "mixed", "LED + Silicon" } })
        .trimDb (2.0)
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a 10n;  R R1 a vb 1M;
# first stage; Gain is its feedback on one side of the wiper
U IC1A a b c TL072 9 0;  C C3 0 d 100n;  R R2 d b 2.2k;  P GAIN b c e 100k B;  C C2 b c 100p;
# second stage, fed from the other side
C C4 e f 68n;  R R3 f g 10k;  U IC1B vb g h TL072 9 0;  R R4 g h 680k;  C C5 g h 220p;
# LEDs
C C6 h i 220n;  R R5 i j 1k;  D D2 j 0 LEDRED;  [diodes=led] D D3 0 j LEDRED;  [diodes=mixed] D D3S 0 j 1N4148;
# tone network
C C9 j k 4.7n;  R R6 j l 1.5k;  C C7 l m 100n;  R R7 m 0 680;  C C10 k n 10n;  R R9 n n3 100;
P MIDDLE 0 o n3 10k A;  C C8 o l 220n;  R R8 l p 680;  P BASS p m 0 10k A;  C C11 p 0 68n;  P TREBLE p q k 10k B;
# level and its filter
P LEVEL 0 r q 100k B;  R R10 r out 22k;  C C12 out 0 470p;  R R11 out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addQuartzDistortion (Registry& r)
{
    Pedal ("drive.quartz", "Quartz Distortion", "Maxon / Ibanez SD-9 Sonic Distortion",
           "Every stage solved from component values. The bass knee at 1.5 kHz in front of the diodes makes it bright. "
           "With a hot input the original is quieter than bypass even at full Level: 9 dB are added after the circuit. "
           "The output buffer is taken as linear.")
        .knob ("distortion", "Distortion", 3, { "DISTORTION" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 10, { "LEVEL" })
        .trimDb (9.0)
        .oversampling (8)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 1k;  C C1 a1 a 47n;  R R2 a vb 510k;
# input buffer
QB Q1 va a b 2SC1815BL;  R R3 b 0 10k;  C C2 b c 47n;  R R4 c vb 100k;
# gain stage
U IC1A c d e JRC4558 8 1;  R R6 d f 470;  C C4 f 0 220n;  C C3 d e 220p;  R R5 d g 33k;  P DISTORTION g e e 250k B;
# diodes, then the tone blend
C C6 e h 470n;  R R7 h i 2.2k;  D D2 i 0 1S1588;  D D3 0 i 1S1588;  C C7 i 0 10n;  R R8 i j 2.2k;  C C8 j k 27n;
R R9 k 0 6.8k;  R R10 i l 6.8k;  C C9 l 0 100n;  P TONE l w k 20k B;  P LEVEL v0 s w 100k B;  R R11 v0 0 1k;
# output buffer
R R12 s s1 10k;  C C12 s1 t 100n;  R R13 t vb 1M;  QL Q2 va t u 2SC1815BL;  R R14 u 0 10k;  C C13 u u1 1u;
R R15 u1 out 470;  R R16 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addEmberDrive (Registry& r)
{
    Pedal ("drive.ember", "Ember Drive", "Fulltone OCD (V1.7)",
           "Every stage solved from component values. The two MOSFETs clip through their body diodes. The version built longest is the one modelled.")
        .knob ("drive", "Drive", 4, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 7.2, { "VOLUME" })
        .choice ("peak", "Peak", 0, { { "low", "Low" }, { "high", "High" } })
        .oversampling (8)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a1 22n;  R R1 a1 a 10k;  R R2 a vb 470k;
# gain stage
U IC1A a b c TL082 9 0;  R R4 b d 2.2k;  C C3 d 0 68n;  C C2 b c 220p;  P DRIVE b e e 1M A;  R R3 e c 18k;
# MOSFETs as clippers
R R5 c f 10k;  C C4 f vb 1n;  M Q1 f f vb 2N7000;  M Q2 vb vb f 2N7000;
# recovery stage
R R6 f h 10k;  U IC1B h g i TL082 9 0;  C C6 g g1 100n;  R R8 g1 0 39k;  C C5 g i 220p;  R R7 g i 150k;
# tone network and volume
C C7 i j 1u;  R R9 j k 33k;  [peak=high] R R10 j k 22k;  C C8 k m 47n;  P TONE t1 m m 10k B;  R R11 t1 0 1k;
P VOLUME 0 out k 100k B;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
