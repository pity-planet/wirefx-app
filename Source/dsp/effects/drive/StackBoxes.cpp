// The sound of a large amplifier out of op-amps: several stages in a row, each with its own
// limit, and tone controls that take the middle out again behind them. A third one, with seven
// stages, is written by hand: TephraDistortion.h.
#include "Pedal.h"

namespace mr::drive
{
void addScoriaDistortion (Registry& r)
{
    Pedal ("drive.scoria", "Scoria Distortion", "Marshall ShredMaster",
           "All four op-amp stages, the pair of silicon diodes, the bass and treble network and the Contour control behind it, solved from published component values with those the original has where a rebuild differs. "
           "Contour is a bridged T: to the left the middle stays, to the right it is scooped out around 700 Hz. The op-amps come within 1.4 V of the battery. "
           "Noise is left out, and so is the whistle of the original at full Gain with Contour at zero, which comes from its board.")
        .knob ("gain", "Gain", 1.5, { "GAIN" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("contour", "Contour", 3, { "CONTOUR" })
        .knob ("treble", "Treble", 7, { "TREBLE" })
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a 10n;  R R2 a vb 1M;
# first stage; Gain is its feedback on one side of the wiper and the way into the second on the other
U IC1A a b c TL072 7.6 1.4;  C C2 b c 100p;  C C3 b b1 47n;  R R4 b1 vb 3.3k;  R R3 b d 3.3k;  P GAIN d c e 100k B;
C C4 e f 68n;  R R5 f g 10k;  U IC1B vb g h TL072 7.6 1.4;  C C5 g h 47p;  R R6 g h 680k;
# diodes
C C6 h i 100n;  R R7 i j 10k;  D D1 j vb 1N914;  D D2 vb j 1N914;
# treble and bass
C C7 j t 22n;  R R8 j k 6.8k;  C C8 k m 220n;  C C9 k n 22n;  P TREBLE m w t 25k B;  P BASS n m m 100k A;  R R9 n vb 1k;
# recovery stage
U IC2A w o p TL072 7.6 1.4;  R R10 o p 220k;  C C10 o p 2.2n;  C C11 o o1 220n;  R R11 o1 vb 47k;
# contour
R R12 p q 100;  R R13 q r 33k;  R R14 r s 33k;  C C14 q s 1n;  C C12 q c1 100n;  C C13 r c3 47n;  P CONTOUR c1 vb c3 100k B;
# output stage
C C15 s s1 220n;  R R15 s1 u 100k;  U IC2B vb u v TL072 7.6 1.4;  R R16 u v 100k;  C C16 u v 1n;
P VOLUME vb x v 100k A;  C C17 x out 220n;  R R17 out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addGneissDistortion (Registry& r)
{
    Pedal ("drive.gneiss", "Gneiss Distortion", "Suhr Riot",
           "Both gain stages, the three sets of diodes and the filters, solved from a published trace. The second stage has a gain of 147 whatever Distortion says: it stands at its limits as soon as one plays, "
           "and Voice chooses what stops the wave behind it. The two diodes against the blue LED carry a marking nobody has read; a common silicon type is used.")
        .knob ("level", "Level", 2.6, { "LEVEL" })
        .knob ("distortion", "Distortion", 1.5, { "DIST" })
        .knob ("tone", "Tone", 6, { "TONE" })
        .choice ("voice", "Voice", 0, { { "led", "Two LEDs" }, { "blue", "Blue LED + Silicon" }, { "ge", "Germanium" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.8;  V VB vb 0 4.4;  IN in;  C C1 in a1 22n;  R R2 a1 vb 470k;  R R3 a1 a 1k;  C C2 a 0 220p;
U IC1A a b c JRC4580 7.8 1;  C C4 b c 100p;  R R4 b b1 1.1k;  C C3 b1 0 150n;  P DIST b c d 100k B;
C C5 d e 100n;  R R5 e f 6.81k;  U IC1B vb f g JRC4580 7.8 1;  C C6 f g 100p;  R R6 f g 1M;
# clippers
C C7 g h 2.2u;  R R8 h i 470;  R RK i 0 10M;
[voice=led] D D1 0 i LEDRED;  [voice=led] D D2 i 0 LEDRED;
[voice=blue] R R7 i p 220;  [voice=blue] D D3 p 0 LEDBLUE;  [voice=blue] D D5 0 p1 1N4148;  [voice=blue] D D4 p1 p 1N4148;
[voice=ge] R R9 i s 220;  [voice=ge] D D6 s s1 1N34A;  [voice=ge] D D7 s1 0 1N34A;  [voice=ge] D D9 0 s2 1N34A;  [voice=ge] D D8 s2 s 1N34A;
# tone and output
P TONE j j i 25k B;  C C8 j 0 1.2n;  R R10 j k 6.81k;  R R11 k k1 3.92k;  C C9 k1 0 18n;  C C10 k l 1u;  R R12 l vb 1M;
U IC2A l m m JRC4580 7.8 1;  C C11 m n 10u;  P LEVEL 0 o n 10k A;  R R13 o out 100;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
