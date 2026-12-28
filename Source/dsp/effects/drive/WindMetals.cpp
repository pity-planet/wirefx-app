// Three distortions built for one kind of music: fixed peaks before and behind the diodes, made with
// one-transistor coils, and tone controls strong enough to change the pedal into another one.
#include "Pedal.h"

namespace mr::drive
{
void addSimoomDistortion (Registry& r)
{
    Pedal ("drive.simoom", "Simoom Distortion", "DigiTech Death Metal (DOD FX86)",
           "Every stage solved from the values of two traces of the DOD FX86, which the DigiTech carries on; neither trace is the maker's, and where they differ the later one is followed. "
           "A peak near 2.6 kHz goes into 48 dB of fixed gain and two diodes; behind them two more one-transistor coils lift 90 Hz and 6 kHz, and they run out of current on loud notes, which is heard. "
           "There is no gain control on the original: Gain is ours, 10 is the original. "
           "The curve of the tone tracks is an assumption.")
        .knob ("level", "Level", 5, { "LEVEL" })
        .knob ("low", "Low", 5, { "LOW" })
        .knob ("mid", "Mid", 5, { "MID" })
        .knob ("high", "High", 5, { "HIGH" })
        .knob ("gain", "Gain", 10, { "GAIN" })
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.8;  V VB vb 0 4.4;  IN in;  R R2 in a1 10k;  C C2 a1 0 120p;  C C1 a1 a 47n;  R R3 a vb 1M;
JB Q1 va a s 2N5457;  R R5 s 0 10k;  C C3 s b 47n;  R R4 b vb 82k;
# peak in front
U IC1A b c d JRC4558 7.8 1;  C C4 c d 100p;  R R6 c d 220k;  C C5 c e 27n;  C C6 e g 220p;  R R7 e f 2k;
R R9 g vb 47k;  QB Q2 va g f 2N5088;  R R8 f 0 10k;  R R10 d h 10k;  R R11 h vb 10k;  C C7 h vb 47n;
# gain; the original has 120k where Gain stands
C C8 h i 33n;  R R12 i vb 100k;  U IC1B i j k JRC4558 7.8 1;  C C9 j k 50p;  R R13 j l 2k;  P GAIN l k k 118k A;
R R14 j m 470;  C C10 m 0 10u;
# diodes
C C11 k n 10u;  R R15 n o 2k;  D D1 o 0 1N4148;  D D2 0 o 1N4148;  R R16 o p 47k;  R R41 p p1 4.7k;  C C29 p1 0 15n;
C C12 p q 1u;  R R17 q vb 100k;
# lows and highs behind them
U IC2A q u t JRC4558 7.8 1;  C C13 u t 47p;  R R18 u t 3.3k;
C C15 u v 2.2u;  C C16 v v1 47n;  R R20 v1 vb 470k;  R R21 v v2 330;  QB Q3 va v1 v2 2N5088;  R R22 v2 0 10k;
C C14 u w 15n;  C C17 w w1 1n;  R R23 w1 vb 47k;  R R24 w w2 1k;  QB Q4 va w1 w2 2N5088;  R R25 w2 0 10k;
# tone controls
R R19 t x 22k;  U IC2B x y z JRC4558 7.8 1;  R R33 y z 22k;  C C23 y z 47p;
P LOW x xl y 100k W;  C C18 xl la 470n;  C C19 la lb 47n;  R R26 lb vb 100k;  R R27 la lc 1k;  QB Q5 va lb lc 2N5088;  R R28 lc 0 10k;
P MID x xm y 100k W;  C C21 xm ma 68n;  C C20 ma mb 1.8n;  R R29 mb vb 100k;  R R30 ma mc 2k;  QB Q6 va mb mc 2N5088;  R R31 mc 0 10k;
P HIGH x xh y 100k W;  R R32 xh ha 2k;  C C22 ha 0 8.2n;
# level and output buffer
C C24 z o1 10u;  P LEVEL 0 lw o1 100k A;  C C25 lw qa 220n;  R R34 qa vb 100k;  QB Q7 va qa qe 2N5088;  R R35 qe 0 10k;
C C26 qe o2 10u;  R R36 o2 0 100k;  R R37 o2 out 100;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addHarmattanDistortion (Registry& r)
{
    Pedal ("drive.harmattan", "Harmattan Distortion", "DigiTech Grunge (DOD FX69B)",
           "Every stage solved from the values of a published trace of the FX69B, which the DigiTech carries on. "
           "A peak of 40 dB at 1 kHz goes into the diodes, and two fixed ones, near 110 Hz and 6 kHz, follow them. "
           "The one-transistor coils run out of current on loud notes, which is heard. The curve of the four tracks is an assumption.")
        .knob ("loud", "Loud", 5, { "LOUD" })
        .knob ("butt", "Butt", 5, { "BUTT" })
        .knob ("face", "Face", 5, { "FACE" })
        .knob ("grunge", "Grunge", 5, { "GRUNGE" })
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.8;  V VB vb 0 4.4;  IN in;  R R2 in a1 10k;  C C1 a1 0 120p;  C C2 a1 a 47n;  R R3 a vb 1M;
JB Q1 va a s J201;  R R4 s 0 10k;  C C3 s b 33n;  R R5 b vb 100k;
# peak in front
U IC2A b c d JRC4558 7.8 1;  C C4 c d 120p;  R R6 c d 220k;  C C5 c e 27n;  C C6 e g 10n;  R R8 e f 2k;
R R9 g vb 47k;  QB Q2 va g f 2N5088;  R R7 f 0 10k;  R R10 d h 10k;  R R11 h vb 10k;  C C7 h vb 47n;
# gain
C C8 h i 33n;  R R27 i vb 100k;  U IC1A i j k JRC4558 7.8 1;  C C9 j k 1n;  R R12 j l 10k;  P GRUNGE l k k 100k W;
R R13 j m 470;  C C10 m 0 10u;
# diodes
C C11 k n 10u;  R R14 n o 2k;  D D1 0 o 1N4148;  D D2 o 0 1N4148;  R R15 o p 47k;  C C12 p q 10u;  R R16 q vb 100k;
# lows and highs behind them
U IC1B q u t JRC4558 7.8 1;  C C13 u t 50p;  R R17 u t 3.3k;
C C14 u v 330n;  C C15 v v1 47n;  R R20 v1 vb 47k;  R R19 v v2 330;  QB Q3 va v1 v2 2N5088;  R R18 v2 0 10k;
C C16 u w 15n;  C C17 w w1 1n;  R R23 w1 vb 47k;  R R22 w w2 1k;  QB Q4 va w1 w2 2N5088;  R R21 w2 0 10k;
# tone controls
R R24 t x 22k;  U IC2B x y z JRC4558 7.8 1;  R R25 y z 22k;  C C18 y z 50p;
P FACE x xh y 100k W;  C C19 xh ha 8.2n;  R R26 ha 0 2k;
P BUTT x xl y 100k W;  C C20 xl la 330n;  C C21 la lb 47n;  R R28 la lc 1k;  R R29 lb vb 100k;  U IC3A lb lc lc JRC4558 7.8 1;
# level and output buffer
C C22 z o1 10u;  P LOUD 0 lw o1 100k W;  C C23 lw qa 220n;  R R30 qa vb 100k;  QB Q5 va qa qe 2N5088;  R R31 qe 0 10k;
C C24 qe o2 220n;  R R32 o2 0 100k;  R R33 o2 out 100;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addBuranDistortion (Registry& r)
{
    Pedal ("drive.buran", "Buran Distortion", "BOSS HM-3 Hyper Metal",
           "Every stage solved from the values of a published trace: uneven diodes inside the second gain stage, two more to ground behind it, then coils made with one transistor each, one for the lows and two for the highs. "
           "The trace names replacement types for the transistors; those are used.")
        .knob ("level", "Level", 5, { "LEVEL" })
        .knob ("low", "Low", 5, { "LOW" })
        .knob ("high", "High", 5, { "HIGH" })
        .knob ("dist", "Dist", 5, { "DIST" })
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.8;  V VB vb 0 4.4;  IN in;  R R1 in a1 10k;  C C1 a1 a 47n;  R R2 a vb 1M;  JL Q1 va a s 2N5457;  R R3 s 0 10k;
R R4 s b 4.7k;  C C2 b 0 6.8n;  C C3 b c 47n;  R R5 c vb 47k;
# first gain stage with the Dist control
U IC1A c d e JRC4558 7.8 1;  C C4 d e 47p;  R R6 e e1 220;  P DIST d e1 e1 50k A;  R R7 d f 220;  C C5 f 0 10u;
R R8 e g 10k;  C C6 g 0 10n;
# second one: one diode one way, two the other
U IC1B g h i JRC4558 7.8 1;  C C7 h i 100p;  R R9 h i 220k;  D D1 h i 1N4148;  D D3 i i1 1N4148;  D D2 i1 h 1N4148;
R R10 h k 22k;  C C8 k 0 47n;
# diodes to ground and a fixed dip
C C9 i l 1u;  R R11 l m 2.2k;  D D4 0 m 1N4148;  D D5 m 0 1N4148;  R R12 m n 10k;  C C10 m n 10n;  R R13 n n1 5.6k;  C C11 n1 0 47n;
C C12 n o 1u;  R R14 o vb 1M;  U IC2A o p p JRC4558 7.8 1;
# colour
R R15 p q 3.3k;  U IC2B q r t JRC4558 7.8 1;  R R16 r t 3.3k;  C C13 r t 10n;
P LOW q lw r 10k B;  C C14 lw la 1.47u;  C C15 la lb 68n;  R R17 lb vb 100k;  R R18 la lc 330;  QB Q2 va lb lc 2N3904;  R R19 lc 0 10k;
P HIGH q hw r 10k B;  C C16 hw ha 39n;  C C17 ha hb 8.2n;  R R20 hb vb 100k;  R R21 ha hc 1k;  QB Q3 va hb hc 2N3904;  R R22 hc 0 10k;
C C18 hw ga 22n;  C C19 ga gb 1.2n;  R R23 gb vb 100k;  R R24 ga gc 330;  QB Q4 va gb gc 2N3904;  R R25 gc 0 10k;
# level and output buffer
C C20 t o1 10u;  P LEVEL 0 w o1 50k A;  C C21 w qa 1u;  R R26 qa vb 100k;  QL Q5 va qa qe 2N3904;  R R27 qe 0 10k;
C C22 qe o2 10u;  R R28 o2 0 100k;  R R29 o2 out 1k;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
