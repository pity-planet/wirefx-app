// Two clean paths beside a germanium-clipped one, summed on a much higher supply.
#include "Pedal.h"

namespace mr::drive
{
void addAmberDrive (Registry& r)
{
    Pedal ("drive.amber", "Amber Drive", "Klon Centaur",
           "All paths solved from component values, with the clean ones that fade as Gain rises. "
           "The charge pump's output is taken as fixed supplies of 17 V and -8.5 V.")
        .knob ("gain", "Gain", 4, { "GAIN_A", "GAIN_B" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("level", "Level", 2.7, { "OUTPUT" })
        .oversampling (4)
        .circuit (R"(
V VCC va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 10k;  C C1 a1 a 100n;  R R2 a vb 1M;
# input buffer; a little of it leaks to the output through 68 k
U U1A a b b TL072 9 0;  C C2 b y1 4.7u;  R R3 y1 0 100k;  R R4 y1 y2 560;  R R26 y2 out 68k;
# clean path 1 and drive path
C C3 b g 100n;  R R7 g f 1.5k;  C C16 f 0 1u;  R R19 f s 15k;  R R6 g p 10k;  C C5 g p 68n;
P GAIN_B p vb q1 100k B;  R R10 q1 q 2k;  R R11 q m 15k;  C C7 q m 82n;  R R12 m o 422k;  C C8 m o 390p;
U U1B p m o TL072 9 0;
# germanium diodes
C C9 o o1 1u;  R R13 o1 d 1k;  D D2 0 d 1N34A;  D D3 d 0 1N34A;  C C10 d e 1u;  C C11 e e1 2.2n;  R R15 e1 k 22k;
R R16 e s 47k;  R R17 s k 27k;  C C12 s s1 27n;  R R18 s1 k 12k;
# clean path 2
R R5 b h 5.1k;  C C4 b h 68n;  R R8 h vb 1.5k;  C C6 h h1 390n;  R R9 h1 vb 1k;  P GAIN_A h k vb 100k B;
# summing amplifier
U U2A vb s t TL072 17 -8.5;  R R20 s t 392k;  C C13 s t 820p;
# treble shelf
R R22 t n 100k;  R R24 n v 100k;  R R21 t t1 1.8k;  P TREBLE t2 w t1 10k B;  R R23 t2 v 4.7k;  C C14 w n 3.9n;
U U2B vb n v TL072 17 -8.5;
# level
C C15 v v1 4.7u;  R R25 v1 v2 560;  P OUTPUT 0 out v2 10k B;  R R28 out 0 100k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
