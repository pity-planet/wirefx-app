// Bass drives whose clipper is one CMOS inverter with a resistor back to its input,
// between a JFET stage and a steep low-pass. A clean path runs beside all of it.
#include "Pedal.h"

namespace mr::drive
{
void addCopperDrive (Registry& r)
{
    Pedal ("drive.copper", "Copper Bass Drive", "Darkglass Microtubes B3K",
           "Every stage solved from component values, taken from a published rebuild. The inverter is a pair of MOSFETs fitted to the data sheet. "
           "Grunt sets how much bass reaches it, Attack how much treble. Blend is the original's: 0 is clean.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("level", "Level", 9.7, { "LEVEL" })
        .knob ("blend", "Blend", 5, { "BLEND" })
        .choice ("grunt", "Grunt", 1, { { "off", "Lean" }, { "mid", "Middle" }, { "full", "Full" } })
        .choice ("attack", "Attack", 0, { { "flat", "Flat" }, { "boost", "Boost" }, { "cut", "Cut" } })
        .oversampling (8)
        .circuit (R"(
V VA va 0 9;  V VC vc 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a 100n;  R R1 a b 10k;  R R2 b vb 1M;
U IC1A b c c TL072 9 0;
# JFET stage with a JFET for a load, then a notch
C C2 c d 1n;  R R3 d e 100k;  R R4 e 0 1M;  J Q1 g e f J201;  R R5 f 0 3.3k;  C C3 f 0 220n;  JB Q2 va h g J201;
R R6 va h 1M;  R R7 h 0 1M;  C C4 h g 22n;  R R8 g i 200k;  C C5 g j 22n;  R R9 j 0 6.8k;  C C6 j k 22n;
R R10 k 0 22k;  C C7 k i 22n;
# Attack
R R11 i l 470k;  [attack=boost] C C8 l i 220p;  [attack=cut] C C8 l 0 220p;  R R12 l 0 470k;  C C9 l m 100n;
R R13 m vb 1M;
# op-amp stage
U IC2A m n p TL072 9 0;  R R15 n o 3.3k;  P DRIVE vb vb o 100k C;  R R14 n p 330k;  C C10 n p 22p;
# Grunt, then the inverter
C C11 p q 4.7n;  [grunt=mid] C C12 p q 22n;  [grunt=full] C C13 p q 220n;  R R16 q r 6.8k;  D D2 r va 1N914;
D D3 0 r 1N914;  R R17 r s 470k;  C C14 r s 22p;  I IC3A r s vc 0 CD4049UB;
# notch and two low-pass filters
C C15 s t 1u;  R R18 t u 10k;  R R19 u vb 1M;  U IC2B u v v TL072 9 0;  R R20 v w 100k;  C C17 w 0 22n;
R R21 w x 33k;  C C16 v x 680p;  R R22 x y 10k;  C C18 y z 2.2n;  R R23 y aa 22k;  C C19 aa 0 2.2n;
U IC4A aa z z TL072 9 0;  R R24 z bb 22k;  C C20 bb cc 2.2n;  R R25 bb dd 47k;  C C21 dd 0 1n;
U IC4B dd cc cc TL072 9 0;
# level, clean blend, output buffer
P LEVEL vb ee cc 100k A;  P BLEND c ff ee 100k B;  U IC1B ff gg gg TL072 9 0;  C C22 gg hh 1u;  R R26 hh out 1k;
R R27 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addUmberDrive (Registry& r)
{
    Pedal ("drive.umber", "Umber Bass Drive", "Darkglass Vintage Microtubes",
           "The sister of Copper Bass Drive with ten other values, solved in the same way: far more bass reaches the inverter, and its top is rounder. "
           "Era turns the notch behind it from warm to scooped. Blend is the original's: 0 is clean.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("era", "Era", 5, { "ERA" })
        .knob ("level", "Level", 7.3, { "LEVEL" })
        .knob ("blend", "Blend", 5, { "BLEND" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VC vc 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a 100n;  R R1 a b 10k;  R R2 b vb 1M;
U IC1A b c c TL072 9 0;
# JFET stage with a JFET for a load, then a notch
C C2 c d 22n;  R R3 d e 100k;  R R4 e 0 1M;  J Q1 g e f J201;  R R5 f 0 3.3k;  C C3 f 0 220n;  JB Q2 va h g J201;
R R6 va h 1M;  R R7 h 0 1M;  C C4 h g 22n;  R R8 g i 261k;  C C5 g j 22n;  R R9 j 0 6.65k;  C C6 j k 22n;
R R10 k 0 22k;  C C7 k i 22n;  R R11 i l 470k;  C C8 l i 220p;  R R12 l 0 470k;  C C9 l m 100n;  R R13 m vb 1M;
# op-amp stage
U IC2A m n p TL072 9 0;  R R15 n o1 3.3k;  C C15A o1 o 220n;  P DRIVE vb vb o 100k C;  R R14 n p 220k;
C C10 n p 220p;
# the inverter
C C11 p q 4.7n;  C C13 p q 220n;  R R16 q r 6.65k;  D D2 r va 1N914;  D D3 0 r 1N914;  R R17 r s 330k;
C C14 r s 220p;  I IC3A r s vc 0 CD4049UB;
# Era and two low-pass filters
C C15 s t 1u;  R R18 t u 10k;  R R19 u vb 1M;  U IC2B u v v TL072 9 0;  R R20 v w 100k;  C C17 w 0 4.7n;
R R21 w x1 10k;  P ERA x1 x x 100k B;  C C16 v x 1n;  R R22 x y 10k;  C C18 y z 1n;  R R23 y aa 22k;
C C19 aa 0 1n;  U IC4A aa z z TL072 9 0;  R R24 z bb 22k;  C C20 bb cc 2.2n;  R R25 bb dd 100k;  C C21 dd 0 1n;
U IC4B dd cc cc TL072 9 0;
# level, clean blend, output buffer
P LEVEL vb ee cc 100k A;  P BLEND c ff ee 100k B;  U IC1B ff gg gg TL072 9 0;  C C22 gg hh 1u;  R R26 hh out 1k;
R R27 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addCobaltPreamp (Registry& r)
{
    Pedal ("drive.cobalt", "Cobalt Bass Preamp", "Darkglass Microtubes B7K Ultra",
           "Every stage solved from the component values of a published rebuild: drive section, blend, and an equaliser for both. "
           "The inverter runs behind a 1 k resistor on 6.5 V, which is why it clips sooner than in Copper Bass Drive. "
           "The mid controls sit at 340 Hz and 3.4 kHz as in the rebuild; the original can switch them.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("blend", "Blend", 5, { "BLEND" })
        .knob ("level", "Level", 5.1, { "LEVEL" })
        .knob ("low", "Low", 5, { "LOW" })
        .knob ("low-mid", "Low Mid", 5, { "LOW_MID" })
        .knob ("high-mid", "High Mid", 5, { "HIGH_MID" })
        .knob ("treble", "Treble", 5, { "HIGH" })
        .choice ("grunt", "Grunt", 1, { { "off", "Lean" }, { "mid", "Middle" }, { "full", "Full" } })
        .choice ("attack", "Attack", 0, { { "flat", "Flat" }, { "boost", "Boost" }, { "cut", "Cut" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  R R19 va vc 1k;  C CVC vc 0 100n;  V VB vb 0 4.5;  IN in;  C C1 in a 100n;  R R2 a vb 1M;  R R3 a b 10k;
U IC1A b c c TL072 9 0;
# JFET stage with a JFET for a load, then a notch
C C2 c d 1n;  R R4 d e 100k;  R R5 e 0 1M;  J Q1 g e f J201;  R R6 f 0 3.3k;  C C3 f 0 220n;  JB Q2 va h g J201;
R R9 va h 1M;  R R10 h 0 1M;  C C4 h g 22n;  R R7 g i 200k;  C C5 g j 22n;  R R12 j 0 6.8k;  C C9 j k 22n;
R R14 k 0 22k;  C C6 k i 22n;
# Attack
R R8 i l 470k;  [attack=boost] C C8 l i 220p;  [attack=cut] C C8 l 0 220p;  R R11 l 0 470k;  C C7 l m 100n;
R R13 m vb 1M;
# op-amp stage
U IC2A m n p TL072 9 0;  R R17 n o 3.3k;  P DRIVE o1 o1 o 100k C;  R R32 o1 vb 1k;  R R15 n p 330k;  C C10 n p 47p;
# Grunt, then the inverter
C C11 p q 4.7n;  [grunt=mid] C C12 p q 47n;  [grunt=full] C C13 p q 220n;  R R16 q r 6.8k;  D D1 r va 1N4148;
D D2 0 r 1N4148;  R R18 r s 330k;  C C14 r s 220p;  I IC3A r s vc 0 CD4049UB;
# notch and two low-pass filters
C C15 s t 2.2u;  R R20 t u 10k;  R R21 u vb 1M;  U IC2B u v v TL072 9 0;  R R22 v w 100k;  C C17 w 0 22n;
R R23 w x 33k;  C C16 v x 680p;  R R24 x y 10k;  C C18 y z 1n;  R R25 y aa 22k;  C C27 aa 0 1n;
U IC4B aa z z TL072 9 0;  R R26 z bb 22k;  C C19 bb cc 2.2n;  R R27 bb dd 47k;  C C20 dd 0 1n;
U IC4A dd cc cc TL072 9 0;
# level, clean blend, inverting stage
P LEVEL vb ee cc 100k A;  P BLEND c ff ee 100k B;  U IC5A ff gg gg TL074 9 0;  R R28 gg h1 10k;  R R29 h1 h2 22k;
U IC5B vb h1 h2 TL074 9 0;
# low and high
C C21 h2 h3 100n;  R R33 h3 l3 10k;  P LOW l1 lw l3 100k B;  C C25 l3 lw 22n;  C C26 lw l1 22n;  R R34 l1 h5 10k;
R R35 lw h4 10k;  C C28 h3 t3 10n;  P HIGH t1 tw t3 100k B;  C C29 t1 h5 10n;  R R36 tw h4 3.3k;  R R37 h4 h5 1M;
C C30 h4 h5 47p;  U IC5C vb h4 h5 TL074 9 0;
# low mid
C C31 h5 h6 2.2u;  R R38 h6 m3 2.2k;  P LOW_MID m1 mw m3 100k B;  C C32 m1 m3 22n;  R R39 m1 h8 2.2k;
C C33 mw h7 22n;  R R41 h6 h7 220k;  R R40 h7 h8 220k;  U IC5D vb h7 h8 TL074 9 0;
# high mid
R R42 h8 k3 2.2k;  P HIGH_MID k1 kw k3 100k B;  C C34 k1 k3 6.8n;  R R43 k1 h10 2.2k;  C C35 kw h9 680p;
R R44 h8 h9 220k;  R R45 h9 h10 220k;  U IC6A vb h9 h10 TL074 9 0;
# output buffer
C C36 h10 h11 2.2u;  R RB h11 vb 1M;  U IC6B h11 h12 h12 TL074 9 0;  C C37 h12 h13 2.2u;  R R46 h13 0 100k;
R R47 h13 out 1k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
