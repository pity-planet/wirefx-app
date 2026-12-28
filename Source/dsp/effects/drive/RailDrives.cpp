// Op-amps that run out of supply voltage: no diodes, except for the zeners of one.
// Speaker-like filters and the way back to a clean signal make the rest.
#include "Pedal.h"

namespace mr::drive
{
void addTwinRidgeDistortion (Registry& r)
{
    Pedal ("drive.twin-ridge", "Twin Ridge Bass Distortion", "Darkglass Alpha Omicron",
           "Every stage solved from component values. One op-amp clips on its supply and feeds two different filter chains; Mod fades from the raw one to the tight one. "
           "The direction of Mod follows the drawing, the maker does not state it. Blend is the original's: 0 is clean.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("mod", "Mod", 5, { "MOD" })
        .knob ("level", "Level", 6.7, { "LEVEL" })
        .knob ("blend", "Blend", 5, { "BLEND" })
        .choice ("growl", "Growl", 0, { { "off", "Off" }, { "on", "On" } })
        .choice ("bite", "Bite", 0, { { "off", "Off" }, { "on", "On" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 10k;  C C1 a1 a 100n;  R R2 a vb 1M;  U IC1A a b b MC33178 9 0;
# inverting stage; Growl lets the bass in
R R3 b c 10k;  R R4 c d 100k;  U IC1B vb c d MC33178 9 0;  C C2 d e 22n;  [growl=on] C C3 d e 68n;
# equaliser; Bite is its peak
R R5 e f 220k;  R R6 f g 220k;  U IC2A vb f g TL072 9 0;  C C4 f h 1n;  R R7 e i 2.2k;  R R11 i h 47k;  R R8 g j 2.2k;
R R9 h j 100k;  [bite=off] R R10 h j 100k;  [bite=on] R SWB i h 1;  C C5 i j 10n;
# the stage that clips
U IC2B g k l TL072 9 0;  R R12 k l 330k;  C C6 k l 47p;  C C7 k m 100n;  P DRIVE m m m1 100k C;  R R13 m1 vb 3.3k;
# raw filters
C C8 l n1 2.2n;  R R14 l o1 8.2k;  C C9 o1 0 22n;  R R15 o1 n1 150k;  R R16 n1 p1 10k;  C C10 p1 q1 1n;
R R17 p1 r1 10k;  C C11 r1 0 1n;  U IC3B r1 q1 q1 MC33178 9 0;  R R18 q1 s1 10k;  C C12 s1 t1 1n;  R R19 s1 u1 47k;
C C13 u1 0 1n;  U IC3A u1 t1 t1 MC33178 9 0;
# tight filters, with a dip at 557 Hz
C C14 l n2 2.2n;  R R20 l o2 47k;  C C15 o2 0 22n;  R R21 o2 n2 47k;  R R22 n2 p2 10k;  C C16 p2 q2 1n;
R R23 p2 r2 47k;  C C17 r2 0 1n;  U IC4A r2 q2 q2 MC33178 9 0;  R R24 q2 s2 22k;  C C18 s2 t2 2.2n;
R R25 s2 u2 47k;  C C19 u2 0 1n;  U IC4B u2 t2 t2 MC33178 9 0;  R R26 t2 v2 10k;  R R27 v2 w2 10k;  R R28 w2 x2 20k;
U IC5A v2 w2 x2 MC33178 9 0;  C C20 v2 y2 6.8n;  U IC5B y2 z2 z2 MC33178 9 0;  R R29 y2 g2 10k;  C C21 g2 z2 120n;
R R30 g2 vb 10k;
# mod, level, clean blend
P MOD x2 mw t1 100k B;  P LEVEL vb lw mw 100k A;  P BLEND b bw lw 100k B;  U IC6A bw ba ba MC33178 9 0;
# notch and output buffer
R R31 ba a3 56k;  R R32 a3 b3 10k;  R R33 b3 c3 10k;  U IC7B a3 b3 c3 MC33178 9 0;  C C22 a3 d3 270p;
U IC7A d3 e3 e3 MC33178 9 0;  R R34 d3 f3 10k;  C C23 f3 e3 270n;  R R35 f3 vb 10k;  U IC6B c3 h3 h3 MC33178 9 0;
C C24 h3 i3 1u;  R R38 i3 0 100k;  R R39 i3 out 1k;  OUT out;
)")
        .addTo (r);
}

void addPierPreamp (Registry& r)
{
    Pedal ("drive.pier", "Pier Bass Preamp", "Tech 21 SansAmp Bass Driver DI (V1, early)",
           "Every stage solved from component values, with the bandwidth and slew rate of the original's rail-to-rail op-amps, which do all of the clipping. "
           "Blend is the original's: at 0 only the tone controls act, and Presence is silent. "
           "The balanced output and phantom power are left out; the 8.3 V of the supply are modelled.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("presence", "Presence", 5, { "PRESENCE" })
        .knob ("blend", "Blend", 7, { "BLEND" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("level", "Level", 8.3, { "LEVEL" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.3;  V VB vb 0 4.15;  IN in;  C C4 in a1 47n;  R R10 a1 a 10k;  R R2 a vb 1M;  U IC1B a b b TLC2262 8.3 0;
# notch
R R16 b c 100k;  C C19 b d 22n;  C C17 c e 22n;  C C18 d e 22n;  R R3 d vb 2.2k;  R R11 e vb 22k;  C C26 c f 22n;
R R22 f vb 100k;
# presence and drive
U IC3B f g h TLC2264 8.3 0;  P PRESENCE vb vb g1 100k B;  R R24 g1 g2 3.3k;  C C31 g2 g 10n;  R R26 g h 330k;
C C32 g h 100p;  U IC3A h i j TLC2264 8.3 0;  P DRIVE vb vb i1 100k B;  R R23 i1 i 3.3k;  R R25 i j 330k;  C C28 i j 100p;
# speaker: three filters
R R17 j k 10k;  R R12 k vb 22k;  R R48 k l 22k;  R R18 l m 10k;  C C23 m vb 47n;  R R49 l n 22k;  C C13 n vb 470p;
C C14 l o 10n;  UF IC3C n o o TLC2264 8.3 0;  R R35 o p 33k;  C C33 p q 2.2n;  R R34 p r 33k;  C C34 r vb 1n;
UF IC3D r q q TLC2264 8.3 0;  R R36 q s 22k;  C C27 q t 22n;  C C30 s t 47n;  R R9 t vb 6.2k;  UF IC1A s u u TLC2262 8.3 0;
# clean blend and level
C C12 u v 47n;  C C1 b b2 2.2u;  P BLEND b2 bw v 100k B;  P LEVEL l1 lw bw 100k B;  R R50 l1 vb 1k;
U IC4A lw w w TLC2264 8.3 0;  R R4 w x 10k;  U IC4B vb x y TLC2264 8.3 0;  R R30 x y 22k;  C C22 x y 22p;
# treble and bass
C C25 y z 2.2u;  C C21 z t1 10n;  R R51 t1 t3 10k;  P TREBLE t0 tw t3 100k B;  C C20 t0 bb 10n;  R R14 tw aa 3.3k;
R R28 aa bb 1M;  C C29 aa bb 22p;  R R53 aa sw 10k;  R R52 z b3 10k;  P BASS b0 sw b3 100k B;  C C16 b3 sw 22n;
C C15 sw b0 22n;  R R54 b0 bb 10k;  U IC4C vb aa bb TLC2264 8.3 0;
# output buffer
R R33 bb cc 1k;  C C7 cc dd 1.05u;  R R29 dd vb 10k;  U IC4D dd ee ee TLC2264 8.3 0;  C C9 ee ff 47u;  R R1 ff 0 100k;
R R13 ff out 1k;  OUT out;
)")
        .addTo (r);
}

void addQuayPreamp (Registry& r)
{
    Pedal ("drive.quay", "Quay Bass Preamp", "Tech 21 SansAmp Bass Driver DI V2",
           "Every stage solved from component values. Two zeners back to back limit the drive at 3.9 V whatever the supply is; they stand for a sealed module whose contents were identified by measurement. "
           "Mid Shift and Bass Shift carry the printed frequencies; the circuit's mid peaks lie at 440 and 875 Hz. Blend is the original's. "
           "The balanced output and phantom power are left out.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("presence", "Presence", 5, { "PRESENCE" })
        .knob ("blend", "Blend", 7, { "BLEND" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("mid", "Mid", 5, { "MID" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("level", "Level", 4.7, { "LEVEL" })
        .choice ("midshift", "Mid Shift", 0, { { "500", "500 Hz" }, { "1000", "1000 Hz" } })
        .choice ("bassshift", "Bass Shift", 1, { { "40", "40 Hz" }, { "80", "80 Hz" } })
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.3;  V VB vb 0 4.15;  IN in;  C C24 in a1 47n;  R R45 a1 a 10k;  R R2 a vb 1M;  U U1B a b b TLC2262 8.3 0;
# notch
R R5 b c 100k;  C C5 b d 22n;  C C7 c e 22n;  C C6 d e 22n;  R R6 d 0 2.2k;  R R7 e 0 22k;  C C8 c f0 22n;
R R8 f0 vb 100k;  R R9 f0 f 10k;
# presence
U U1A f g h TLC2262 8.3 0;  C C34 0 pa 10n;  R R10 pa pb 3.3k;  P PRESENCE h g pb 100k B;  C C10 g h 100p;
# Drive sits between two inverting stages, zeners around the second
R R12 h i 10k;  C C22 i j 1u;  R R14 j k1 22k;  P DRIVE k1 k2 k3 100k B;  U U901A vb j k2 TLC2262 8.3 0;
C C4 k3 k4 1u;  R R15 k4 l1 10k;  U U901B vb l1 l TLC2262 8.3 0;  R R903 l1 l 220k;  Z D901 l1 l BZB984C3V3;
# speaker: low-pass, notch, low-pass
R R47 l m 10k;  C C42 m 0 10n;  R R16 m n1 22k;  R R17 n1 o1 10k;  C C14 o1 0 47n;  R R18 n1 p1 33k;  C C16 p1 0 470p;
C C15 n1 q1 10n;  UF U2B p1 q1 q1 TLC2262 8.3 0;  C C41 q1 r1 22n;  R R46 r1 vb 100k;  R R19 r1 s1 33k;
C C17 s1 t1 2.2n;  R R20 s1 u1 33k;  C C18 u1 0 1n;  UF U2A u1 t1 t1 TLC2262 8.3 0;
# clean blend, level, recovery stage
C C2 t1 v1 1u;  P BLEND b bw v1 100k B;  P LEVEL lv0 lv1 bw 100k B;  R R39 lv0 vb 1k;  R R36 lv1 lv2 10k;
U U3B lv2 lv3 w TLC2262 8.3 0;  R R67 lv3 vb 10k;  R R63 lv3 w 22k;
# mid
R R23 w x 100k;  R R55 x y 100k;  C C11 x y 100p;  U U3A vb x y TLC2262 8.3 0;  R R21 w ma 3.3k;
P MID mb mw ma 100k B;  R R62 mb y 3.3k;  C C13 ma mb 10n;  [midshift=500] C C36 ma mb 10n;  C C21 x mw 10n;
[midshift=500] C C19 x mw 10n;
# treble and bass
C C12 y z 2u;  R R30 z aa 1M;  R R31 z ta 3.3k;  P TREBLE tb tw ta 100k B;  C C30 ta tb 4.7n;  C C31 tb bb 22n;
R R34 tb bb 3.3k;  C C29 tw aa 1n;  R R35 aa bb 1M;  C C32 aa bb 22p;  R R29 z ba 3.3k;  P BASS bc bx ba 100k B;
C C27 ba bc 100n;  R R33 bc bb 3.3k;  R R32 aa bs 100k;  [bassshift=40] C C20 bs bx 47n;  [bassshift=80] C C28 bs bx 10n;
U U6B vb aa bb TLC2262 8.3 0;
# output buffer
R R24 bb cc 4.7k;  R R56 cc vb 110k;  U U6A cc dd dd TLC2262 8.3 0;  C C35 dd ee 2u;  R R40 ee 0 100k;  R R41 ee out 1k;
OUT out;
)")
        .addTo (r);
}

void addCassiaDrive (Registry& r)
{
    Pedal ("drive.cassia", "Cassia Drive", "Tascam Portastudio 424 channel preamp (JHS 424 Gain Stage)",
           "A channel of the recorder, solved from component values: three op-amp stages with the equaliser between them, and nothing that clips but the op-amps themselves. "
           "The pedal's own circuit is not public; its maker says that it repeats this channel. Level is ours and works after the circuit.")
        .knob ("gain-1", "Gain 1", 7, { "GAIN1" })
        .knob ("gain-2", "Gain 2", 7, { "GAIN2" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .levelDb (-12, -36, 12)
        .oversampling (4)
        .fineSteps (0.05)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a 10u;  R R1 a vb 100k;
# input stage
U IC1A a b c UPC4570 8 1;  R R2 b c 470k;  C C2 b c 100p;  C C3 b w 10u;  P GAIN1 d w r3 10k C;  R R3 r3 0 100;
C C4 c d 10u;  R R4 d 0 10k;
# equaliser
P TREBLE o hw d 100k B;  C C5 hw h1 1.8n;  R R5 h1 m 10k;  R R6 d l3 22k;  P BASS l1 lw l3 100k B;  C C6 l3 lw 15n;
C C7 lw l1 15n;  R R7 o l1 18k;  C C8 lw x 10u;  R R8 x m 5.6k;  U IC2A vb m p NJM4565 8 1;  R R9 m p 470k;
C C10 m p 47p;  C C9 p o 10u;
# fader and last stage
P GAIN2 0 q o 10k A;  C C11 q r 10u;  R R10 r s 47k;  U IC2B vb s t NJM4565 8 1;  R R11 s t 110k;  C C12 s t 10p;
C C13 t out 10u;  R R12 out 0 100k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
