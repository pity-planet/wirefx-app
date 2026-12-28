// A loud British amplifier with a lot of middle, and not one diode in it: an op-amp that only lifts, Gain, and two bipolar transistors
// that run into the supply on one side and out of current on the other, each at another height. That is where the fur comes from.
// Behind them one op-amp with two coils made of op-amps and a plain capacitor hung between its inputs: the three knobs.
#include "Pedal.h"

namespace mr::drive
{
void addWindlassDistortion (Registry& r)
{
    Pedal ("drive.windlass", "Windlass Distortion", "Wampler cataPulp",
           "Published are the five controls and their places, an active equaliser with three bands that adds and takes away, a gain that goes from none to screaming, the British amplifier it is meant after, 9 to 18 V, and that it draws 21 mA at 9 V and 22 mA at 18 V, which speaks for op-amps. No drawing of the circuit was found: the stages and all values are ours. "
           "An op-amp with the whole bass, Gain behind it, two 2N5088 stages without diodes that end unevenly, a low-pass of 5 kHz and an equaliser at 90 Hz, 520 Hz and from 1.5 kHz up. The label says Level and High, the manual Volume.")
        .behavioural()
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("mid", "Mid Range", 5, { "MID" })
        .knob ("high", "High", 5, { "HIGH" })
        .knob ("level", "Level", 4, { "LEVEL" })
        .knob ("gain", "Gain", 2.5, { "GAIN" })
        .variant ("voltage", "Voltage", 0, { { "9", "9 V" }, { "18", "18 V" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 {8.8|17.8};  V VB vb 0 {4.4|8.9};  IN in;  R R1 in a 1k;  C C1 a 0 330p;  C C2 a b 22n;  R R2 b vb 1M;
U IC1A b c d TL072 {7.5|16.5} 1.3;  R R3 c d 47k;  C C3 c d 100p;  R R4 c c1 5.6k;  C C4 c1 0 470n;
C C5 d e 100n;  P GAIN g0 g e 100k A;  R RG g0 0 220;
# first transistor: 28 times, and it runs out of current first
R R5 g h 4.7k;  C C6 h b1 100n;  R R6 va b1 470k;  R R7 b1 0 100k;  Q Q1 k1 b1 e1 2N5088;  R R8 va k1 5.6k;  R R9 e1 0 1.2k;  C C7 e1 x1 10u;  R R10 x1 0 150;  C C8 k1 b1 100p;
# second one: hotter, so it meets the supply first
R> R11 k1 m 33k;  C C9 m b2 47n;  R R12 va b2 390k;  R R13 b2 0 100k;  Q Q2 k2 b2 e2 2N5088;  R R14 va k2 6.8k;  R R15 e2 0 1.2k;  C C10 e2 x2 4.7u;  R R16 x2 0 330;  C C11 k2 b2 150p;
C C12 k2 n 1u;  R R17 n o 47k;  R R18 o vb 22k;  C C13 o 0 2.2n;
# three bands between the inputs of one op-amp
U IC1B o p p TL072 {7.5|16.5} 1.3;  R R19 p q 4.7k;  U IC2A q m1 y TL072 {7.5|16.5} 1.3;  R R20 m1 y 4.7k;  C C14 m1 y 47p;
P BASS q bw m1 100k B;  C C15 bw l1 1u;  R R21 l1 f1 1.8k;  C C16 l1 h1 27n;  R R22 h1 vb 68k;  U IC2B h1 f1 f1 TL072 {7.5|16.5} 1.3;
P MID q mw m1 100k B;  C C17 mw l2 220n;  R R23 l2 f2 1.2k;  C C18 l2 h2 5.6n;  R R24 h2 vb 62k;  U IC3A h2 f2 f2 TL072 {7.5|16.5} 1.3;
P HIGH q tw m1 100k B;  C C19 tw t1 22n;  R R25 t1 vb 1k;
C C20 y z 1u;  R R26 z z1 2.2k;  C C21 z1 0 4.7n;  P LEVEL 0 out z1 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
