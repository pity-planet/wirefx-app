// A clean way that fades and a clipped way that grows, both on one pot, as in the overdrive of 1994 that this pedal follows; behind them a low-pass, and
// what the older one has not: five ways to clip and a middle band with its own frequency, a state-variable filter between the ends of one pot.
#include "Pedal.h"

namespace mr::drive
{
void addSextantDrive (Registry& r)
{
    Pedal ("drive.sextant", "Sextant Drive", "Walrus Audio Voyager MKII",
           "No drawing of this pedal is published. Known and followed: it began as a Klon type overdrive with 1N34A diodes, Tone is a low-pass, the middle band goes 12 dB up and down between 250 Hz and 2 kHz and has a footswitch, "
           "the input has 1 M and the output 100 k, and the five modes are germanium, germanium with more bass, silicon alike on both sides, silicon unlike, and that with more bass. Mode 1 with the middle band off is the first Voyager with its three dials. "
           "Every value of a part is ours, the width of the middle band as well.")
        .behavioural()
        .knob ("volume", "Volume", 7.5, { "VOLUME" })
        .knob ("tone", "Tone", 6, { "TONE" })
        .knob ("gain", "Gain", 4, { "DRIVE", "CLEAN" })
        .knob ("mid", "Mid", 5, { "MID" })
        .knob ("freq", "Freq", 5, { "FREQ_A", "FREQ_B" })
        .choice ("mode", "Mode", 0, { { "ge", "1 Germanium" }, { "gebass", "2 Germanium, bass" }, { "si", "3 Silicon, even" }, { "lop", "4 Silicon, uneven" }, { "lopbass", "5 Silicon, uneven, bass" } })
        .choice ("mid-on", "Mid Switch", 1, { { "off", "Off" }, { "on", "On" } }, "band")
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;
C C1 in a 22n;  R R1 a vb 1M;  U U1A a b b TL072 9 0;
# clipped way: a fifth of what comes in, less of it below 60 Hz; the stage lifts the middle the more, the further Gain is up
C C2 b g 47n;  R R2 g gp 47k;  R R3 gp vb 12k;  C C3 gp vb 330p;
P DRIVE m2 m2 m1 100k B;  R R5 m m1 1.8k;  C C5 m2 vb 120n;
R R7 m o 680k;  C C6 m o 150p;  U U1B gp m o TL072 9 0;
C C7 o p 2.2u;  R R8 p d 1.2k;  C C8 d vb 5.6n;
[mode=ge|gebass] D D1 vb d 1N34A;  [mode=ge|gebass] D D2 d vb 1N34A;
[mode=si|lop|lopbass] D D3 vb d 1N4148;  [mode=si] D D4 d vb 1N4148;  [mode=lop|lopbass] D D5 d dd 1N4148;  [mode=lop|lopbass] D D6 dd vb 1N4148;
C C9 d e 470n;  R R9 e s 62k;
# clean way: fades as Gain comes up; its lows never do
C C10 b h 1u;  R R10 h ch 6.8k;  P CLEAN ch w hv 47k B;  R R11 hv vb 1k;  R R12 w s 51k;
R R13 h l 24k;  C C11 l vb 68n;  R R14 l s 62k;
# where they meet; in the two modes with more bass the way back grows below some 80 Hz
R R15 s t 330k;  C C12 s t 150p;  [mode=ge|si|lop] R R16 t n 1;  [mode=gebass|lopbass] R R17 t n 470k;  C C13 t n 8.2n;  R R18 n s 180k;  U U2A vb s t TL072 9 0;
# tone: a corner between 1 and 18 kHz
R R19 t u 1.8k;  P TONE u1 u1 u 33k C;  C C14 u1 v 1u;  R R20 v vb 470k;  C C15 u1 vb 4.7n;  U U2B v x x TL072 9 0;
# middle band: the pot stands between what goes in and what comes out turned over
R R21 x y 22k;  R R22 y z 22k;  U U3A vb y z TL072 9 0;
[band=on] R R23 bp y 7.5k;  P MID z c x 10k B;  R R24 c j 47k;  R R25 lp j 47k;  R R26 hp j 47k;  R R27 bp q 47k;  R R28 q vb 23.5k;  U U3B q j hp TL072 9 0;
P FREQ_A f1 f1 f2 50k C;  R R29 hp f1 7.2k;  C C16 f2 bp 11n;  U U4A vb f2 bp TL072 9 0;
P FREQ_B f3 f3 f4 50k C;  R R30 bp f3 7.2k;  C C17 f4 lp 11n;  U U4B vb f4 lp TL072 9 0;
C C18 z o1 4.7u;  R R31 o1 o2 470;  P VOLUME 0 out o2 100k A;  R R32 out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
