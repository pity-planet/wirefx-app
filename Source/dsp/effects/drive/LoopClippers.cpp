// Diodes in the feedback loop of an op-amp, four times over. What sets them apart is what
// the diodes are, where the bass is taken out before them, and the network behind.
#include "Pedal.h"

namespace mr::drive
{
void addWillowDrive (Registry& r)
{
    Pedal ("drive.willow", "Willow Drive", "Hermida Zendrive",
           "Every stage solved from component values. The clippers are unlike diodes and the body diodes of MOSFETs in series, 0.9 V one way and 0.7 V the other. "
           "Versions of the original differ in one of them; the drawing's germanium diode is used.")
        .knob ("gain", "Gain", 5, { "GAIN" })
        .knob ("tone", "Tone", 6, { "TONE" })
        .knob ("voice", "Voice", 5, { "VOICE" })
        .knob ("level", "Level", 5.4, { "VOLUME" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a 470n;  R R1 a vb 470k;
# clipper; Voice sets both the gain and the corner of its bass
U IC1A a b c AD712 8 1;  C C2 b c 100p;  D D2 b b1 BAT41;  D D3 b1 b2 1N34A;  M Q1 c c b2 2N7000;
M Q2 b b b3 2N7000;  D D4 c b3 BAT41;  R R2 b w 1k;  P GAIN c w b 500k A;
R R3 b v3 1k;  P VOICE v1 v1 v3 10k B;  C C3 v1 vb 100n;
# treble cut, buffer, volume
R R4 c t1 10k;  P TONE t1 t1 d 50k B;  C C4 d 0 3.3n;  U IC1B d e e AD712 8 1;  C C5 e f 470n;  R R5 f g 1k;
P VOLUME 0 out g 100k B;  OUT out;
)")
        .addTo (r);
}

void addNeedleDrive (Registry& r)
{
    Pedal ("drive.needle", "Needle Drive", "Horizon Devices Precision Drive",
           "Every stage solved from component values. Attack picks the capacitor that thins the bass before the diodes; positions 1 and 8 exist on the board this follows, not certainly on the commercial unit. "
           "The original's gate circuit is not public. Ours listens to the input and turns down the output; Extended moves its lowest threshold from -70 to -90 dB.")
        .knob ("drive", "Drive", 1, { "DRIVE" })
        .knob ("bright", "Bright", 5, { "BRIGHT" })
        .knob ("level", "Level", 8.8, { "VOLUME" })
        .choice ("attack", "Attack", 3, { { "1", "1" }, { "2", "2" }, { "3", "3" }, { "4", "4" }, { "5", "5" }, { "6", "6" }, { "7", "7" }, { "8", "8" } })
        .gate()
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C2 in a1 27n;  R R5 a1 a 1k;  R R1 a vb 510k;
# input buffer
QB Q1 va a b 2N3904;  R R10 b 0 10k;  C C3 b c 1u;  R R2 c vb 10k;
# clipper
U IC1A c d e JRC4558 8 1;  D D1 d e 1N4148;  D D2 e d 1N4148;  C C8 d e 47p;  R R15 e f 10k;  P DRIVE f d d 500k A;
C C9 d g 120p;  [attack=1] C C17 d g 470n;  [attack=2] C C16 d g 330n;  [attack=3] C C15 d g 220n;
[attack=4] C C14 d g 100n;  [attack=5] C C13 d g 82n;  [attack=6] C C12 d g 68n;  [attack=7] C C11 d g 47n;
[attack=8] C C10 d g 33n;  R R16 g vb 1k;
# low-pass, then the stage that brings the highs back
R R7 e h 1k;  C C7 h 0 220n;  R R3 h vb 10k;  U IC1B h i j JRC4558 8 1;  P BRIGHT h w i 5k B;  C C5 w w1 220n;
R R12 w1 0 220;  R R8 i j 3.9k;
# volume and output buffer
C C1 j k 1u;  R R4 k l 1k;  P VOLUME vb m l 100k A;  C C4 m o 100n;  R R6 o vb 510k;  QB Q2 va o p 2N3904;
R R13 p 0 10k;  R R11 p q 100;  C C6 q out 10u;  R R14 out 0 10k;  OUT out;
)")
        .addTo (r);
}

void addDuneDrive (Registry& r)
{
    Pedal ("drive.dune", "Dune Drive", "Nobels ODR-1 BC (Natural Overdrive with a bass-cut switch)",
           "Every stage solved from component values: diodes in the loop, a second pair behind them, and the gyrator that Spectrum moves from one side of an op-amp to the other. "
           "Bass is the switch under the battery of the BC: Full is its plus position, which the maker calls the normal ODR-1; Cut is the minus position. That it takes away the lower of the two gain legs is our reading: "
           "with Drive in the middle 22 dB less at 80 Hz and 6 dB less at 1 kHz in front of the diodes. "
           "At 18 V supply, reference and op-amp rails are doubled; the diodes keep their level, so that it is heard only with Spectrum near its end.")
        .knob ("drive", "Drive", 4, { "DRIVE" })
        .knob ("spectrum", "Spectrum", 5, { "SPECTRUM" })
        .knob ("level", "Level", 8, { "LEVEL" })
        .choice ("bass", "Bass", 0, { { "full", "Full" }, { "cut", "Cut" } })
        .variant ("voltage", "Voltage", 0, { { "9", "9 V" }, { "18", "18 V" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 {9|18};  V VB vb 0 {4.5|9};  IN in;  R R1 in a 33k;  R R2 a 0 1M;
# source follower and low-pass
JB Q1 va a b BC264D;  R R3 b 0 3.3k;  C C1 b c 68n;  R R4 c d 2.7k;  C C2 d 0 22n;  R R5 d vb 10k;
# clipper with two gain legs
U IC1A d e f JRC4558 {8|17} 1;  C C3 e f 120p;  R R6 e g 1.8k;  P DRIVE g f f 250k A;  D D2 e f 1N4148;  D D3 f e 1N4148;
R R7 e h 820;  C C4 h 0 82n;  [bass=full] R R8 e i 1.5k;  [bass=full] C C5 i 0 2.2u;
# second pair of diodes
C C6 f j 2.2u;  R R9 j k 12k;  C C7 k 0 2.7n;  D D4 k vb 1N4148;  D D5 vb k 1N4148;
# Spectrum
R R10 k l 39k;  C C8 l m 82n;  C C9 m 0 1n;  R R12 m 0 12k;  R R11 l n 10k;  C C10 n o 22n;  R R13 n o 5.1k;
R R18 n vb 43k;  P SPECTRUM o r p1 25k B;  R R17 p1 p 1.2k;  U IC2A n p q JRC4558 {8|17} 1;  R R19 p vb 10k;
R R20 p q 20k;  C C14 p q 560p;  C C11 r 0 27n;  C C12 r s 100n;  C C13 s t 8.2n;  R R14 s u 2.2k;  R R15 t vb 150k;
QB Q2 va t u 2SC2362;  R R16 u 0 3.3k;
# low-pass and recovery stage
R R21 q v 4.7k;  C C15 v 0 8.2n;  U IC2B v w x JRC4558 {8|17} 1;  R R22 w x 22k;  C C16 w x 4.7n;  R R23 w y 5.1k;
C C17 y x 82n;  R R24 w z 1.2k;  C C18 z 0 1u;
# level and buffer
C C19 x l3 2.2u;  P LEVEL vb lw l3 50k A;  C C20 lw aa 470n;  R R25 aa vb 150k;  U IC1B aa bb bb JRC4558 {8|17} 1;
C C21 bb out 1u;  R R26 out 0 150k;  OUT out;
)")
        .addTo (r);
}

void addSorrelDrive (Registry& r)
{
    Pedal ("drive.sorrel", "Sorrel Drive", "EarthQuaker Devices Plumes",
           "Every stage solved from component values, on +9 V and the -8.5 V its charge pump makes. The switching noise of the pump is left out. "
           "Without diodes only the op-amp's own rails limit the signal, about 8 V further up. "
           "The curve of the tone pot between its ends and its centre is an assumption.")
        .knob ("gain", "Gain", 3, { "GAIN" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 3.6, { "LEVEL" })
        .choice ("mode", "Mode", 0, { { "led", "LEDs" }, { "open", "Open" }, { "asym", "Asymmetric" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VM vm 0 -8.5;  IN in;  R R2 in a1 1k;  C C1 a1 a 33n;  R R3 a 0 10M;
U IC1A a b b TL072 9 -8.5;  C C2 b c 1u;  R R4 c 0 10k;
# clipper
U IC2A c d e TL072 9 -8.5;  C C4 d d1 100n;  R R6 d1 0 4.7k;  C C3 d e 56p;  R R5 d f 47k;  P GAIN f e e 1M B;
[mode=led] D D1 e d LEDRED;  [mode=led] D D2 d e LEDRED;
[mode=asym] D D4 d e 1N4148;  [mode=asym] D D3 e k1 1N4148;  [mode=asym] D D5 k1 d 1N4148;
# low-pass and tone stage
R R7 e g 1k;  C C5 g 0 47n;  R R8 g 0 10k;  U IC2B g h i TL072 9 -8.5;  P TONE g w h 20k W;  C C6 w w1 470n;
R R9 w1 0 330;  R R10 h i 1k;  C C7 h i 56p;
# level and buffer
R R11 i j 1k;  C C8 j k 1u;  P LEVEL 0 l k 100k B;  C C9 l m 1u;  R R12 m 0 1M;  U IC1B m o o TL072 9 -8.5;
C C10 o p 10u;  R R13 p out 100;  R R14 out 0 100k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
