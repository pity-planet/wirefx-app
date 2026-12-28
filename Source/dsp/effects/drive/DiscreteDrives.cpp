// Drives built from discrete op-amps: a pair of JFETs and a PNP transistor each. They
// run into their own low supply long before a chip would.
#include "BluesEngine.h"

namespace mr::drive
{
void addCedarDrive (Registry& r)
{
    // The values are those of the service notes and of a tracing of a unit from 2009. The text
    // is the reference; what sounds is the same circuit written out by hand in BluesEngine.h.
    blues::add (r, Pedal ("drive.cedar", "Cedar Drive", "BOSS BD-2 Blues Driver",
           "Both discrete gain stages, the fixed tone network with its diodes, the tone control and the bass lift are solved from component values. "
           "All distortion comes from the transistors and the four diodes themselves. "
           "The output buffer is taken as linear: the stage before it reaches its supply first. "
           "How the two Gain tracks rise past the middle is our assumption, and the protection diodes of the last op-amp are left out.")
        .knob ("gain", "Gain", 4, { "GAIN_A", "GAIN_B" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 6.1, { "LEVEL" })
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.4;  V VB vb 0 4.2;  IN in;  R R1 in a1 10k;  C C1 a1 a 47n;  R R2 a vb 1M;
# source follower
JB Q1 va a b 2SK184GR;  R R3 b 0 10k;  C C2 b c 100n;  R R4 c vb 220k;
# first discrete op-amp, bass knee at 707 Hz
JB Q2 e c f 2SK184GR;  R R6 va e 2.2k;  JB Q3 va h f 2SK184GR;  R R5 f 0 4.7k;  Q Q4 i e va 2SA1335;  C C5 e i 47p;
R R10 i 0 2.2k;  C C4 h i 47p;  R R8 h j 22k;  P GAIN_B j i i 250k A;  C C3 h h1 150n;  R R7 h1 0 1.5k;
# fixed network with a dip in the mids, and two diodes each way
R> R11 i k1 330k;  C C6 k1 k 220p;  R> R12 i l 100k;  C C7 l k 100n;  C C8 l m 47n;  R R13 k m 1M;  R R14 m 0 15k;
D D2 k d1 1S2473;  D D3 d1 0 1S2473;  D D4 0 d2 1S2473;  D D5 d2 k 1S2473;
# second discrete op-amp
C C9 k n 2.2n;  R R15 n vb 1M;  JB Q5 o n p 2SK184GR;  R R17 va o 2.2k;  JB Q6 va q p 2SK184GR;  R R16 p 0 4.7k;
Q Q7 r o va 2SA1335;  C C12 o r 100p;  R R21 r 0 2.2k;  C C10 q r 100p;  R R19 q s 33k;  P GAIN_A s r r 250k A;
R R18 q s1 2.2k;  C C11 s1 0 1u;
# low-pass and tone
R R22 r t 5.6k;  C C13 r t 6.8n;  C C14 t 0 5.6n;  C C15 t u 18n;  P TONE u1 w u 10k B;  C C16 u1 0 18n;
P LEVEL 0 y w 100k A;
# level, then a stage whose gyrator lifts 126 Hz
C C17 y z 47n;  R R23 z vb 470k;  U IC1B z aa bb M5218 7.4 1;  C C18 aa bb 2.2n;  R R24 aa bb 6.8k;  C C19 aa cc 56n;
C C20 cc dd 56n;  R R25 cc ee 1.2k;  QB Q8 va dd ee 2SC2459;  R R26 ee 0 10k;  R R27 dd vb 470k;
# output buffer
C C21 bb ff 1u;  R R28 ff vb 100k;  QL Q9 va ff gg 2SC2459;  R R29 gg 0 10k;  C C22 gg hh 1u;  R R30 hh 0 100k;
R R31 hh out 1k;  OUT out;
)"), { blues::Values {} });
}

void addThistleDrive (Registry& r)
{
    Pedal ("drive.thistle", "Thistle Drive", "BOSS OD-2 Turbo OverDrive (both channels; OD-2r as revision)",
           "The turbo channel, solved from component values: two discrete gain stages on a 5.6 V supply and no diodes. "
           "The second stage always runs at full gain. No drawing of the other channel was found. What is known of it is that it is one more stage of the same kind with uneven diodes, turned by the second half of the Drive pot, "
           "and that it is meant to be a traditional overdrive like the OD-1. With Turbo off such a stage stands in the place of the two; its values are ours. "
           "The output buffer is taken as linear.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 6.7, { "LEVEL" })
        .choice ("revision", "Revision", 1, { { "early", "Early" }, { "late", "Late" } })
        .variant ("turbo", "Turbo", 1, { { "off", "Off" }, { "on", "On" } })
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.4;  V VB vb 0 4.2;  V VC vc 0 5.6;  V VD vd 0 2.61;  IN in;  C C1 in a 22n;  R R2 a vb 1M;
# source follower
JB Q1 va a b 2SK117GR;  R R3 b 0 10k;  C C2 b c 18n;  R R4 c vd 100k;
{# the other channel: one discrete op-amp, one diode one way and two the other in its loop, and a low-pass
J Q2 e c f 2SK117GR;  R R6 vc e 2.2k;  JB Q3 vc h f 2SK117GR;  R R5 f 0 4.7k;  Q Q4 i e vc 2SA970;  R R9 i 0 2.2k;
C C4 h i 100p;  R R8 h j 22k;  P DRIVE j i i 250k A;  R R7 h k 2.7k;  C C3 k 0 82n;
D DA h i 1S2473;  D DB i h1 1S2473;  D DC h1 h 1S2473;  R R17 i t 470;  R R18 t 0 47k;  C CN t 0 82n;
# tone
|# first discrete op-amp
J Q2 e c f 2SK117GR;  R R6 vc e 2.2k;  JB Q3 vc h f 2SK117GR;  R R5 f 0 4.7k;  Q Q4 i e vc 2SA970;  R R9 i 0 2.2k;
C C4 h i 100p;  [revision=late] R R8 h j 4.7k;  [revision=early] R R8 h j 1;  P DRIVE j i i 250k A;  R R7 h k 4.7k;
C C3 k 0 100n;
# filter between the stages
R> W1 i i2 1;  C C5 i2 l 22n;  R R10 l 0 100k;  R R11 l m 10k;  C C6 m 0 6.8n;  C C7 m n 10n;  R R12 n vd 100k;
# second discrete op-amp, fixed gain
J Q5 o n p 2SK117GR;  R R14 vc o 2.2k;  JB Q6 vc q p 2SK117GR;  R R13 p 0 4.7k;  Q Q7 r o vc 2SA970;  C C9 q r 100p;
R R16 q r 270k;  R R15 q s 4.7k;  C C8 s 0 150n;
# band shaping and tone
R R17 r t 1.8k;  R R18 t 0 820;  }R R19 t u 10k;  R R20 u v 4.7k;  C C10 v 0 10n;  C C11 u w3 18n;
P TONE w1 w w3 10k B;  [revision=late] C C12 w1 0 27n;  [revision=early] C C12 w1 0 22n;
[revision=late] C C13 w x1 1u;  [revision=late] R R21 vb x1 100k;
# make-up stage of the late revision
[revision=late] Q Q8 x2 x1 x3 2SC3378;  [revision=late] R R23 va x2 4.7k;  [revision=late] R R22 x3 0 4.7k;
[revision=late] Q Q9 x5 x2 x4 2SA1335;  [revision=late] R R25 va x4 4.7k;  [revision=late] C C14 x4 x6 10u;
[revision=late] R R26 x6 va 680;  [revision=late] R R24 x5 0 4.7k;  [revision=late] C C15 x5 y3 1u;
[revision=early] R RJ w y3 1;  P LEVEL 0 y y3 50k A;
# output buffer
R R27 y z1 47k;  C C16 z1 z 22n;  R R28 z vb 470k;  QL Q10 va z zz 2SC2458;  R R29 zz 0 10k;  C C17 zz o1 1u;
R R30 o1 0 100k;  R R31 o1 out 1k;  OUT out;
)")
        .addTo (r);
}

void addGraniteDistortion (Registry& r)
{
    Pedal ("drive.granite", "Granite Distortion", "BOSS DS-2 Turbo Distortion",
           "The whole chain is solved from component values: germanium pre-clipping, transistor stage, discrete op-amp, two silicon clippers and active tone stage. "
           "Turbo changes three things at once: the filter before the clipper, the diodes in its loop and the notch after it. "
           "The electronic switches are plain resistors, and the curve of the tone pot between its ends and its centre is an assumption. "
           "With a hot input the original is quieter than bypass even at full Level: 1.5 dB are added after the circuit. "
           "The last two transistor buffers are taken as linear.")
        .knob ("dist", "Distortion", 5, { "DIST" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 9.5, { "LEVEL" })
        .choice ("turbo", "Turbo", 0, { { "1", "I" }, { "2", "II" } })
        .trimDb (1.5)
        .oversampling (8)
        .circuit (R"(
V VA va 0 8;  V VB vb 0 4;  IN in;  R R13 in a1 10k;  C C12 a1 a 47n;  R R16 a vb 1M;
# source follower
JB Q6 va a b 2SK184GR;  R R17 b 0 4.7k;  C C15 b c 1u;  R R18 c vb 100k;  R Q21 c d 100;  R R60 d vb 100k;
# germanium diodes limit what comes in
C C38 d e 1u;  R> R62 e f 4.7k;  D D14 0 f 1SS188FM;  D D15 f 0 1SS188FM;
# common-emitter stage
C C40 f g 47n;  R R63 g vb 100k;  Q Q22 h g i 2SC3378GR;  R R65 va h 2.2k;  R R66 i 0 1.5k;  R R67 i i1 220;
C C42 i1 0 10u;
# mid filter of Turbo II
C C41 h j1 2.2n;  R R64 j1 k 10k;  R R69 h l 22k;  R R70 l m 22k;  C C44 m 0 1n;  QB Q23 va m n 2SC3378GR;
C C43 l n 47n;  R R72 n 0 4.7k;  C C45 n o 22n;  R R71 o vb 100k;  R R68 o k 10k;
# straight path of Turbo I
C C39 h q 47n;  R R61 q vb 100k;  [turbo=2] R Q15 k p 100;  [turbo=1] R Q14 q p 100;  R R49 p vb 100k;
# discrete op-amp with a follower; Turbo I has diodes in its loop
JB Q16 r p t 2SK184GR;  R R50 va r 2.2k;  JB Q19 va s t 2SK184GR;  R R53 t 0 4.7k;  Q Q17 u r va 2SA1335GR;
C C31 r u 1n;  R R51 u 0 2.2k;  QB Q18 va u v 2SC3378GR;  R R52 v 0 4.7k;  C C32 s v 100p;  D D9 s w 1SS133;
D D8 w s 1SS133;  C C34 w x 2.2n;  R R56 x v 1M;  [turbo=1] R Q20 x v 100;  R R54 s y 1k;  C C33 y 0 220n;
R R55 s z 1k;  P DIST z v v 250k A;
# silicon clipper
R> R57 v v1 4.7k;  C C35 v1 aa 10u;  D D11 aa 0 1SS133;  D D12 0 aa 1SS133;  C C36 aa bb 10u;
# active tone stage
R R59 bb t3 1k;  P TONE t1 tw t3 100k S;  C C37 tw cc 6.8n;  R R58 bb cc 15k;  R R46 cc dd 33k;  R R45 dd t1 4.7k;
C C30 cc ee 10u;  R R48 va ee 150k;  R R35 ee 0 150k;  Q Q13 dd ee e3 2SC3378GR;  R R47 va dd 4.7k;
R R34 e3 0 4.7k;  C C22 e3 0 10u;  C C29 ee dd 470p;
# notch at 1.05 kHz, Turbo I only
R R33 dd ff 22k;  R R44 ff gg 22k;  C C28 dd gg 4.7n;  [turbo=1] R Q10 ff ii 100;  R R32 ff ii 1M;  C C21 ii 0 10n;
# output filter, level, output buffer
QL Q12 va gg jj 2SC3378GR;  R R43 jj 0 4.7k;  R> R42 jj kk 10k;  C C26 kk 0 1n;  R R41 kk kk1 10k;  C C25 kk1 0 6.8n;
C C27 kk lv 10u;  P LEVEL 0 lw lv 50k A;  C C9 lw ll 1u;  R R11 ll vb 100k;  R Q4 ll mm 100;  R R36 mm vb 100k;
C C23 mm nn 1u;  R R37 nn vb 100k;  QL Q11 va nn oo 2SC3378GR;  R R38 oo 0 4.7k;  C C24 oo pp 1u;  R R39 pp 0 100k;
R R40 pp out 1k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
