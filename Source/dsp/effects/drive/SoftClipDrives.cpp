// Overdrives whose diodes sit in the feedback loop of a non-inverting op-amp: the
// clean signal always stays in the sum, and the gain never falls below one.
#include "Pedal.h"

namespace mr::drive
{
void addFernDrive (Registry& r)
{
    Pedal ("drive.fern", "Fern Drive", "BOSS OD-1 OverDrive (1977, quad op-amp version)",
           "Every stage solved from component values, with op-amps of finite bandwidth, slew rate and output range. "
           "The three diodes clip one half of the wave earlier than the other. There is no tone control on the original. "
           "With a hot input the original is quieter than bypass even at full Level: 2 dB are added after the circuit.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("level", "Level", 9.4, { "LEVEL" })
        .trimDb (2.0)
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 1k;  C C1 a1 a 100n;  R R2 a vb 220k;
# input buffer
U IC1B a b b RC3403 7.5 0.1;  C C2 b c 47n;  R R3 c vb 10k;
# clipper: one diode one way, two the other
U IC1A c d e RC3403 7.5 0.1;  C C3 d e 47p;  R R4 d f 33k;  P DRIVE f e e 1M A;  C C4 d g 47n;  R R5 g vb 4.7k;
D D4 d d1 1S2473;  D D5 d1 e 1S2473;  D D6 e d 1S2473;
# fixed low-pass at 884 Hz
R R7 e h 10k;  R R8 h1 vb 10k;  U IC1D h1 h i RC3403 7.5 0.1;  R R9 h i 10k;  C C6 h i 18n;
# level and output buffer
C C7 i j 1u;  R R10 j k 4.7k;  P LEVEL vb l k 10k B;  C C8 l m 100n;  R R11 m vb 470k;  U IC1C m n n RC3403 7.5 0.1;
R R12 n n1 470;  C C9 n1 out 1u;  R R13 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addMapleDrive (Registry& r)
{
    Pedal ("drive.maple", "Maple Drive", "BOSS SD-1 Super OverDrive",
           "Every stage solved from component values, with op-amps of finite bandwidth, slew rate and output range. "
           "Drive has a straight track of 1 M, as on the original: at 1 it drives as much as a Tube Screamer in the middle, and the last half adds only 6 dB. "
           "The curve of the tone pot between its ends and its centre is an assumption. "
           "The output buffer is taken as linear.")
        .knob ("drive", "Drive", 1.5, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 9.8, { "LEVEL" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a1 47n;  R R1 a1 a 10k;  R R2 a vb 470k;
# input buffer
QB Q1 va a b 2SC732;  R R3 b 0 10k;  C C2 b c 18n;  R R5 c vb 100k;
# clipper: one diode one way, two the other
U IC1A c d e JRC4558 8 1;  C C3 d g 47n;  R R6 g vb 4.7k;  R R7 d f 33k;  P DRIVE f e e 1M B;  D D1 d e 1S2473;
D D2A e d1 1S2473;  D D2B d1 d 1S2473;
# low-pass, then the tone stage with 10 nF across it
R R8 e h 10k;  C C5 h vb 18n;  U IC1B h i j JRC4558 8 1;  P TONE h w i 20k W;  C C9 w w1 27n;  R R11 w1 0 470;
R R17 i j 10k;  C C13 i j 10n;
# level and output buffer
C C8 j k 1u;  R R18 k l 4.7k;  P LEVEL vb m l 10k B;  C C10 m o 47n;  R R12 o vb 1M;  QL Q2 va o p 2SC732;
R R14 p 0 10k;  R R15 p q 1k;  C C11 q out 1u;  R R13 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addBirchDrive (Registry& r)
{
    Pedal ("drive.birch", "Birch Drive", "Paul Cochrane Timmy V2",
           "Both op-amp stages solved from component values, with finite bandwidth, slew rate and output range. "
           "Bass acts before the diodes, Treble after them.")
        .knob ("gain", "Gain", 3, { "GAIN" })
        .knob ("bass", "Bass", 7, { "BASS" })
        .knob ("treble", "Treble", 6, { "TREBLE" })
        .knob ("level", "Level", 5.4, { "VOLUME" })
        .choice ("clip", "Clipping", 2, { { "soft", "Two + Two" }, { "asym", "One + Two" }, { "single", "One + One" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.945;  IN in;  C C1 in a 39n;  R R1 a vb 510k;  C C2 a 0 47p;
# clipper; Bass moves the corner below which it has no gain
U IC1A a b c LM1458 8 1;  C C3 b c 100p;  R R3 b d 3.3k;  C C4 d vb 39n;  P BASS d1 d1 d 50k C;  C C5 d1 vb 1u;
R R2 b w 3.3k;  P GAIN c w b 1M A;  [clip=soft] D D2 b x 1N4148;  [clip=soft] D D3 x c 1N4148;
[clip=soft] D D4 c y 1N4148;  [clip=soft] D D5 y b 1N4148;  [clip=asym] D D6 b c 1N4148;
[clip=asym] D D4 c y 1N4148;  [clip=asym] D D5 y b 1N4148;  [clip=single] D D3 b c 1N4148;
[clip=single] D D4 c b 1N4148;
# treble cut, then a stage with a gain of two
P TREBLE c c t 50k B;  R R5 t e 1k;  C C6 e 0 10n;  U IC1B e f g LM1458 8 1;  R R7 vb f 10k;  R R6 f g 10k;
C C7 f g 2.2n;  C C8 g h 1u;  P VOLUME 0 out h 25k A;  R R8 h out 18k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
