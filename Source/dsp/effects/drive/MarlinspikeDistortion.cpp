// Six op-amps with a clipper to ground, an uneven one in a loop, and three tone networks; and in front of all that a transistor with a tone
// control of its own, on a foot switch, which turns the distortion into a fuzz.
#include "Pedal.h"

namespace mr::drive
{
void addMarlinspikeDistortion (Registry& r)
{
    Pedal ("drive.marlinspike", "Marlinspike Distortion", "Wampler Triple Wreck",
           "Solved from the values of two published traces that agree part for part: Gain works on two stages at once, two silicon diodes to ground, then one against two in the loop of the next stage, bass and treble as a passive network, Mid as a notch that is filled in again. "
           "Boost is the single 2N5089 in front of it, behind its own foot switch, and Boost Contour fades between the lows and the highs of what it sends in. Hard hangs 4.7 nF behind the last stage, Brutal lets it go. "
           "The traces give the Bass track once as linear and once as reverse audio; linear stands here. Which half-wave the single diode takes cannot be told apart by ear and is as drawn.")
        .knob ("volume", "Volume", 5.5, { "VOLUME" })
        .knob ("gain", "Gain", 5, { "GAIN" })
        .knob ("contour", "Boost Contour", 4, { "CONTOUR" })
        .knob ("treble", "Treble", 6, { "TREBLE" })
        .knob ("mid", "Mid", 5, { "MID" })
        .knob ("bass", "Bass", 6, { "BASS" })
        .choice ("voicing", "Voicing", 0, { { "hard", "Hard" }, { "brutal", "Brutal" } })
        .choice ("boost", "Boost", 0, { { "off", "Off" }, { "on", "On" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.7;  V VB vb 0 4.35;  IN in;  [boost=off] R W1 in x 1;
# boost
[boost=on] R R28 in ba 100;  C C29 ba 0 100p;  R R27 ba 0 1M;  C C30 ba bb 1u;  R R30 bb 0 100k;  R R29 va bb 1M;  Q Q1 bc bb be 2N5089;  R R31 be 0 1k;  R R32 va bc 47k;
C C31 bc bd 2.2u;  C C32 bd bf 10n;  R R33 bd bg 47k;  C C33 bg 0 10n;  P CONTOUR bg bw bf 100k A;  R R34 bf 0 100k;  [boost=on] R W2 bw x 1;
# distortion
R R1 x 0 1M;  R R2 x a 1k;  C C1 a 0 220p;  C C2 a b 220n;  R R3 b vb 470k;  U IC1A b c c JRC4580 7.7 1;
R R4 c d 10k;  C C4 d e 33n;  R R6 e vb 470k;  U IC2A e f g JRC4580 7.7 1;  C C5 f g 560p;  R R5 f h 1k;  C C3 h 0 220n;  P GAIN f g g3 100k A;
C C6 g3 i 1u;  R R7 i j 10k;  U IC3A vb j k JRC4580 7.7 1;  R R8 j k 470k;  C C7 j k 220p;
C C8 k l 220n;  R R9 l m 1k;  D D1 m 0 1N4148;  D D2 0 m 1N4148;  R> R10 m n 47k;  C C9 n o 1u;
U IC3B vb o p JRC4580 7.7 1;  R R11 o p 100k;  C C10 o p 220p;  D D5 o p 1N4148;  D D3 p o1 1N4148;  D D4 o1 o 1N4148;
# bass and treble
C C11 p q 1u;  R R12 q r 1k;  C C12 r s 4.7n;  P TREBLE t1 tw s 50k A;  C C15 t1 0 47n;
R R13 r t 10k;  P BASS v u t 100k B;  C C13 t u 47n;  C C14 u v 100n;  R R16 v 0 1k;  R R14 u tw 4.7k;
R R15 tw w1 470k;  C C16 w1 y 1u;  R R17 y vb 470k;  U IC2B y z1 z JRC4580 7.7 1;  R R19 z1 z 47k;  C C18 z1 z 470p;  R R18 z1 z2 47k;  C C17 z2 0 47n;
# mid
C C19 z aa 1u;  R R20 aa bm 33k;  R R21 bm cc 33k;  C C21 aa cc 1n;  C C20 aa m3 100n;  C C22 bm m1 47n;  P MID m1 0 m3 100k A;
U IC1B vb cc dd JRC4580 7.7 1;  R R22 cc dd 680k;  C C23 cc dd 330p;
C C24 dd ee 1u;  R R23 ee ff 10k;  [voicing=hard] C C25 ff 0 4.7n;  P VOLUME 0 out ff 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
