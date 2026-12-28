// A drive with real triodes on next to no voltage.
#include "Pedal.h"

namespace mr::drive
{
void addLanternDrive (Registry& r)
{
    Pedal ("drive.lantern", "Lantern Drive", "Chandler / BK Butler Tube Driver",
           "Every stage solved from component values: an op-amp with up to 50 dB of gain, then both halves of a 12AX7 on 24 V, grid current included. "
           "The constants of the triodes come from fits at high voltage, so their behaviour down here is the least certain part. "
           "Bias is a later addition of the maker; at 0 the circuit is the original one.")
        .knob ("drive", "Drive", 3, { "DRIVE" })
        .knob ("low", "Low", 5, { "LOW" })
        .knob ("high", "High", 5, { "HIGH" })
        .knob ("level", "Level", 9.6, { "LEVEL" })
        .knob ("bias", "Bias", 0, { "BIAS" })
        .oversampling (4)
        .fineSteps (0.1, 4)
        .circuit (R"(
# supplies of the triodes, filtered
V VP vp 0 12;  V VM vm 0 -12;  R R20 vp vpp 470;  C C24 vpp 0 470u;  R R21 vm vmm 1k;  C C25 vmm 0 470u;
IN in;  R R2 in a1 10k;  C C1 a1 a 33n;  R R3 a 0 1M;  C C2 a 0 47p;
# op-amps
U IC1A a b b TL072 12 -12;  C C3 b c 1u;  R R4 c d 1.5k;  U IC1B 0 d e TL072 12 -12;  C C4 d e 120p;  R R5 d f 10k;
P DRIVE f e e 500k A;
# two triodes with one cathode resistor
C C5 e g 10n;  R R6 g g1 10k;  R R7 g1 vmm 10k;  T V1A p1 g1 k 12AX7;  R R8 vpp p1 47k;  C C6 p1 h 47n;
R R9 h g2 10k;  R R10 g2 vmm 22k;  T V1B p2 g2 k 12AX7;  R R12 vpp p2 47k;  R R11 k vmm 47k;  C C7 k vmm 22u;
P BIAS k vmm vmm 10k B;
# tone network and level
C C8 p2 ts 100n;  C C9 ts h3 330p;  R R13 ts tb 22k;  C C10 tb m 100n;  C C11 tb n0 47n;  P HIGH m y h3 500k A;
R R14 y m 220k;  P LOW n0 m m 100k A;  R R15 n0 0 2.2k;  P LEVEL 0 out y 100k A;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
