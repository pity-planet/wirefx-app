// The two-mode versions of the HM-2 and the MT-2. Standard is the circuit of the old one, whose values are
// published; what is known of the other mode are a few sentences of the maker, and the values that follow them are ours.
#include "Pedal.h"

namespace mr::drive
{
static void addMoraineDistortion (Registry& r)
{
    Pedal ("drive.moraine", "Moraine Distortion", "BOSS HM-2W Heavy Metal (Waza Craft)",
           "No drawing of this version has been published. Standard is solved from the values of the HM-2, which it is said to repeat, with the 3 dB more level that the maker gives. "
           "Custom is ours after the maker's description: more gain behind Distortion, more of the string's fundamental through both transistor stages, quiet notes that pass the diodes, "
           "a wider low band near 90 Hz and high mids at 1.1 and 1.6 kHz instead of 960 Hz and 1.3 kHz. "
           "The curves of the tone pots between their ends and their centre are an assumption. "
           "With a hot input the original is quieter than bypass even at full Level: 4.5 dB are added after the circuit, besides the 3. The output buffer is taken as linear.")
        .knob ("dist", "Distortion", 4, { "DIST" })
        .knob ("low", "Low", 6, { "LOW" })
        .knob ("high", "High", 6, { "HIGH" })
        .knob ("level", "Level", 8.6, { "LEVEL" })
        .choice ("mode", "Mode", 1, { { "standard", "Standard" }, { "custom", "Custom" } })
        .behavioural()
        .trimDb (7.5)
        .oversampling (8)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 10k;  C C1 a1 a 47n;  R R2 a vb 1M;
# source follower, then the first transistor stage; its input is a virtual ground, so the capacitor sets the bass
JB Q1 va a b 2SK30AY;  R R3 b 0 10k;  C C2 b c 47n;  [mode=custom] C C2C b c 56n;
R R4 c d 22k;  R R5 d 0 100k;  R R6 d e 470k;  C C3 d e 100p;
R R14 va vx 1k;  C C4 vx 0 47u;  R R7 vx e 10k;  Q Q2 e d e1 2SC2240;  R R8 e1 0 22;
# Distortion shunts this stage and raises the op-amp's gain
R R9 e f 150;  C C5 f g 10u;  P DIST g 0 g3 250k A;  [mode=standard] R R18 g3 g4 47k;  [mode=custom] R R18C g3 g4 24k;
C C9 g4 k 47n;  [mode=custom] C C9C g4 k 68n;
# second transistor stage
C C6 e h 47n;  [mode=custom] C C6C e h 56n;  R R10 h i 22k;  R R11 vx i 100k;  R R12 i j 470k;  C C7 i j 100p;  R R13 vx i1 120;
Q Q3 j i i1 2SA970;  R R16 va j 68k;  R R15 j 0 10k;
# op-amp with asymmetric diodes
U IC1A j k l M5218 8 1;  D D2 k l 1S2473;  D D3 l l1 1S2473;  D D4 l1 k 1S2473;  R R17 k l 220k;  C C8 k l 100p;
# series diodes, then diodes to ground; Custom has a way around the first
C C10 l m 1u;  R R19 m n 10k;  D D5 n o 1N34A;  D D6 o n 1N34A;  [mode=custom] R RY n o 47k;  R R20 o p 10k;  D D8 p 0 1S2473;  D D9 0 p 1S2473;
C C11 p 0 1n;  C C12 p q 1u;  R R21 q vb 68k;
# buffer and tone stage
U IC1B q r r M5218 8 1;  R R22 r s 3.3k;  U IC3B s t u M5218 8 1;  R R23 t u 3.3k;  C C13 t u 470p;
P LOW s w1 t 10k S;  P HIGH s w2 t 10k S;
# low gyrator: 86 Hz, Custom 90 Hz and half as sharp
[mode=standard] C C15 w1 x1 1.5u;  [mode=standard] R R26 x1 y1 330;  [mode=standard] C C16 x1 z1 68n;
[mode=custom] C C15C w1 x1 1u;  [mode=custom] R R26C x1 y1 470;  [mode=custom] C C16C x1 z1 68n;
R R25 z1 vb 100k;  U IC3A z1 y1 y1 M5218 8 1;
# high gyrators: 960 Hz and 1.28 kHz, Custom 1.1 and 1.6 kHz
[mode=standard] C C17 w2 x2 150n;  [mode=custom] C C17C w2 x2 120n;  R R28 x2 y2 330;  [mode=standard] C C18 x2 z2 6.8n;  [mode=custom] C C18C x2 z2 6.2n;
R R27 z2 vb 82k;  U IC2B z2 y2 y2 M5218 8 1;
[mode=standard] C C19 w2 x3 100n;  [mode=custom] C C19C w2 x3 82n;  R R30 x3 y3 330;  [mode=standard] C C20 x3 z3 4.7n;  [mode=custom] C C20C x3 z3 3.6n;
R R29 z3 vb 100k;  U IC2A z3 y3 y3 M5218 8 1;
# level and output buffer
C C14 u v 10u;  R R24 v v3 10k;  P LEVEL 0 vw v3 10k A;  C C21 vw bb 47n;  R R33 bb vb 470k;  QL Q4 va bb ee 2SC732;
R R34 ee 0 10k;  R R35 ee e2 1k;  C C22 e2 out 1u;  R R36 out 0 100k;  OUT out;
)")
        .addTo (r);
}

static void addRavineDistortion (Registry& r)
{
    Pedal ("drive.ravine", "Ravine Distortion", "BOSS MT-2W Metal Zone (Waza Craft)",
           "No drawing of this version has been published. Standard is solved from the values of the MT-2, which it is said to repeat; the original's gain stages are built from transistors here, and how those overload is not modelled. "
           "Custom is ours after the maker's description, with about the same gain: a wider range in front of the diodes instead of the hump at 940 Hz, rounder low mids behind them, a softer peak at 4.9 kHz and a mid control that is a little narrower. "
           "The curves of the tone pots between their ends and their centre are an assumption. The output buffer is taken as linear.")
        .knob ("dist", "Distortion", 3, { "DIST" })
        .knob ("low", "Low", 5, { "LOW" })
        .knob ("middle", "Middle", 5, { "MIDDLE" })
        .knob ("mid-freq", "Mid Freq", 5, { "MID_FREQ_A", "MID_FREQ_B" })
        .knob ("high", "High", 5, { "HIGH" })
        .knob ("level", "Level", 9.6, { "LEVEL" })
        .choice ("mode", "Mode", 1, { { "standard", "Standard" }, { "custom", "Custom" } })
        .behavioural()
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R059 in a1 10k;  C C042 a1 a 47n;  R R058 a vb 1M;
# source follower
JB Q011 va a b 2SK184GR;  R R060 b 0 10k;  C C039 b c 1u;  R R052 c vb 100k;  R Q009 c d 100;  R R047 d vb 1M;
C C033 d e 15n;  [mode=custom] C C033C d e 12n;  R R043 e vb 100k;
# pre-emphasis: a gyrator in the gain leg; Custom has one less than half as sharp
U IC3b e f g M5218 8 1;  C C032 f g 100p;  R R044 f g 220k;
[mode=standard] C C034 f h 27n;  [mode=standard] R R046 h i 2.2k;  [mode=custom] C C034C f h 47n;  [mode=custom] R R046C h i 4.7k;
[mode=standard] C C035 h j 10n;  [mode=custom] C C035C h j 3.3n;  R R053 j vb 47k;  R R054 i 0 10k;  QB Q010 va j i 2SC3378GR;
# divider and low-pass
R R045 g k 10k;  [mode=standard] R R042 k vb 10k;  [mode=custom] R R042C k vb 5.1k;  [mode=standard] C C031 k vb 47n;  [mode=custom] C C031C k vb 33n;  C C029 k l 33n;  R R040 l vb 100k;
# gain stage
U IC3a l m n M5218 8 1;  C C028 m n 47p;  P DIST m o o 250k A;  R R051 o n 1k;  R R041 m p 1k;  C C030 p 0 10u;
# diodes and low-pass
C C027 n q 10u;  R R033 q r 2.2k;  D D003 r 0 1SS133;  D D004 0 r 1SS133;  R R032 r s 10k;  R R031 s t 4.7k;
[mode=standard] C C023 t 0 15n;  [mode=custom] C C023C t 0 12n;  C C021 s u 1u;  R R029 u vb 100k;
# two gyrator peaks: Custom moves the lower one to 160 Hz and widens it, and takes the edge off the upper one
U IC4b u v w M5218 8 1;  C C022 v w 47p;  R R030 v w 3.3k;  C C024 v x1 15n;  [mode=standard] R R034 x1 x2 1k;  [mode=custom] R R034C x1 x2 2.4k;
C C025 x1 x3 1.5n;  R R036 x3 vb 47k;  R R037 x2 0 10k;  QB Q008 va x3 x2 2SC3378GR;
[mode=standard] C C020 v y1 220n;  [mode=standard] R R027 y1 y2 470;  [mode=custom] C C020C v y1 150n;  [mode=custom] R R027C y1 y2 820;
C C017 y1 y3 47n;  R R025 y3 vb 470k;  R R024 y2 0 10k;  QB Q007 va y3 y2 2SC3378GR;
# inverter
R R028 w z1 22k;  R R026 z1 z2 22k;  C C018 z1 z2 10p;  U IC4a vb z1 z2 M5218 8 1;
# high and low controls
R R014 z2 aa 22k;  U IC1a aa bb cc M5218 8 1;  R R015 bb cc 22k;  C C010 bb cc 10p;  P HIGH aa hw bb 100k S;
R R061 hw hx 2.2k;  C C044 hx 0 10n;  P LOW aa lw bb 100k S;  C C008 lw gy1 220n;  R R012 gy1 gyo 2.2k;
C C009 gy1 gyp 47n;  R R013 gyp vb 100k;  U IC1b gyp gyo gyo M5218 8 1;
# swept mid control
C C011 cc dd 1u;  R R038 dd ee 47k;  [mode=standard] R R035 ee ff 47k;  [mode=custom] R R035C ee ff 53k;  C C026 ee ff 100p;  U IC2a gg ee ff M5218 8 1;
R R039 gg vb 1M;  C C038 gg n10 100n;  R R050 dd n12 330;  C C037 ff jj 1u;  R R049 jj n11 330;
P MIDDLE n12 n13 n11 100k S;  U IC2b n13 kk kk M5218 8 1;  [mode=standard] C C036 kk ll 22n;  [mode=custom] C C036C kk ll 18n;  R R048 ll n9 2.2k;
P MID_FREQ_A n10 n10 n9 50k C;  P MID_FREQ_B n10 n10 n10b 50k C;  R R062 n10b 0 2.2k;  [mode=standard] C C043 n10 0 8.2n;  [mode=custom] C C043C n10 0 10n;
# level and output buffer
C C005 ff lv 10u;  P LEVEL 0 lo lv 50k A;  C C004 lo mm 1u;  R R006 mm vb 1M;  R Q002 mm nn 100;  R R005 nn vb 1M;
C C002 nn oo 10u;  R R004 oo vb 100k;  QL Q001 va oo pp 2SC3378GR;  R R002 pp 0 10k;  C C001 pp qq 10u;
R R003 qq 0 100k;  R R001 qq out 1k;  OUT out;
)")
        .addTo (r);
}

void addWazaMetal (Registry& r)
{
    addMoraineDistortion (r);
    addRavineDistortion (r);
}
} // namespace mr::drive
