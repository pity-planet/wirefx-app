// Three germanium transistors on a single cell.
#include "Pedal.h"

namespace mr::drive
{
void addNettleFuzz (Registry& r)
{
    Pedal ("drive.nettle", "Nettle Fuzz", "Maestro Fuzz-Tone FZ-1A",
           "All three transistors solved from component values, collector leakage included. Germanium transistors vary widely: gain and leakage are typical figures, and another unit will gate elsewhere. "
           "Where drawing and layout of the original disagree, the values follow the layout and a reader's correction. Output is ours and works after the circuit.")
        .knob ("fuzz", "Fuzz", 7, { "FUZZ" })
        .knob ("level", "Level", 8, { "VOLUME" })
        .levelDb (3.5, -12, 24, "output", "Output")
        .oversampling (8)
        .fineSteps (0.01, 2)
        .circuit (R"(
V VA va 0 -1.5;  IN in;  R R1 in a1 100k;  C C1 a1 a 10n;  R R2 a 0 1M;
# follower
Q Q1 va a b 2N2614;  R R3 b 0 10k;  C C2 b c 1u;
# second stage; Fuzz is part of its bias
R R4 va c 470k;  R R5 c d 2.2k;  R R6 d 0 22k;  P FUZZ 0 d d 50k B;  Q Q2 e c 0 2N2614;  R R7 va e 10k;
# third stage: no bias, so it waits for the peaks
C C3 e f 1u;  R R8 f 0 10k;  Q Q3 g f 0 2N2614;  R R9 va g 10k;  C C4 g h 10n;  P VOLUME 0 out h 50k B;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
