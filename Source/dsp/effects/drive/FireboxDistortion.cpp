// Modern high gain in three steps: an op-amp that hardly lifts the lows, a second one that bends at two different heights, and behind
// it diodes that stand in no buffered place. They and the three-band equaliser share one node, so the switch that exchanges the diodes
// also changes how firmly the equaliser is driven and with it how far its knobs reach.
#include "Pedal.h"

namespace mr::drive
{
void addFireboxDistortion (Registry& r)
{
    Pedal ("drive.firebox", "Firebox Distortion", "Wampler Dracarys",
           "Published are the five controls and their order, an active equaliser with three bands, two ways of clipping, Open (little compression) and Tight (more, notes that last), that the equaliser reacts differently in the two, and 9 to 18 V. No drawing of the circuit was found, so the stages and all values are ours: "
           "an op-amp with a corner at 340 Hz, Gain between it and the second one, which has a red LED one way and two silicon diodes the other way in its loop, then silicon diodes to the middle of the supply (Tight) or two LEDs behind 1.5k (Open), straight into one op-amp with all three bands around it.")
        .behavioural()
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("mids", "Mids", 5, { "MIDS" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("volume", "Volume", 4, { "VOLUME" })
        .choice ("clip", "Open / Tight", 1, { { "open", "Open" }, { "tight", "Tight" } })
        .knob ("gain", "Gain", 4, { "GAIN" })
        .variant ("voltage", "Voltage", 0, { { "9", "9 V" }, { "18", "18 V" } })
        .fineSteps (0.1, 4)
        .oversampling (4)
        .circuit (R"(
V VA va 0 {8.8|17.8};  V VB vb 0 {4.4|8.9};  IN in;  R R1 in a 2.2k;  C C1 a 0 220p;  C C2 a b 15n;  R R2 b vb 1M;
U IC1A b c d TL072 {7.5|16.5} 1.3;  R R3 c d 180k;  C C3 c d 47p;  R R4 c c1 4.7k;  C C4 c1 vb 100n;
C C5 d e 68n;  P GAIN g0 g e 100k A;  R R5 g0 vb 470;
C C6 g h 82n;  R R6 h i 8.2k;  U IC1B vb i j TL072 {7.5|16.5} 1.3;  R R7 i j 820k;  C C7 i j 68p;  D D1 i j LEDRED;  D D2 j k 1N4148;  D D3 k i 1N4148;
# the switched diodes, and the equaliser on the same node
C C8 j l 220n;  R R8 l m 3.3k;  R R9 m vb 100k;
[clip=tight] D D4 m vb 1N4148;  [clip=tight] D D5 vb m 1N4148;  [clip=tight] C C9 m vb 8.2n;
[clip=open] R R10 m m1 1.5k;  [clip=open] D D6 m1 vb LEDRED;  [clip=open] D D7 vb m1 LEDRED;  [clip=open] C C10 m vb 4.7n;
C C11 m n 4.7u;
R R11 n b1 6.8k;  P BASS b3 bw b1 100k B;  C C12 b1 b3 100n;  R R12 b3 q 6.8k;  R R13 bw x 8.2k;
R R14 n m2 4.7k;  P MIDS m3 mw m2 100k B;  C C13 m2 m3 6.8n;  R R15 m3 q 4.7k;  C C14 mw mx 22n;  R R16 mx x 4.7k;
C C15 n t1 2.2n;  P TREBLE t3 tw t1 100k B;  C C16 t3 q 2.2n;  R R17 tw x 6.8k;
U IC2A vb x q TL072 {7.5|16.5} 1.3;  C C17 x q 33p;
R R18 q y 2.2k;  C C18 y 0 6.8n;  C C19 y z 1u;  P VOLUME 0 out z 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
