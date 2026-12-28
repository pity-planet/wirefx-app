// A Centaur in a new box: the same clean and clipped paths, on one high supply, and an equalizer with three knobs
// around one op-amp where the original has a treble shelf alone.
#include "Pedal.h"

namespace mr::drive
{
void addMarigoldDrive (Registry& r)
{
    Pedal ("drive.marigold", "Marigold Drive", "Wampler Tumnus Deluxe",
           "The paths of the Centaur from their known values, on the 18 V that the maker's inner converter gives: the drive stage has twice the room of the original before the op-amp itself clips. "
           "No drawing of this pedal was found. That Bass and Middle are active, that Treble is the original's and that Hot acts mostly with Gain far up is the maker's word; "
           "their frequencies and what Hot changes, the last resistor of the Gain pot, are ours.")
        .behavioural()
        .knob ("gain", "Gain", 6.25, { "GAIN_A", "GAIN_B" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("middle", "Middle", 5, { "MIDDLE" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("level", "Level", 2.7, { "OUTPUT" })
        .choice ("gain-mode", "Gain Mode", 0, { { "normal", "Normal" }, { "hot", "Hot" } })
        .oversampling (4)
        .circuit (R"(
V VCC va 0 17.5;  V VB vb 0 8.75;  IN in;  R R1 in a1 10k;  C C1 a1 a 100n;  R R2 a vb 1M;
U U1A a b b TL072 16 1.5;
# clean path 1 and drive path
C C3 b g 100n;  R R7 g f 1.5k;  C C16 f vb 1u;  R R19 f s 15k;  R R6 g p 10k;  C C5 g p 68n;
P GAIN_B p vb q1 100k B;  [gain-mode=normal] R R10 q1 q 2k;  [gain-mode=hot] R R10H q1 q 620;  R R11 q m 15k;  C C7 q m 82n;  R R12 m o 422k;  C C8 m o 390p;
U U1B p m o TL072 16 1.5;
C C9 o o1 1u;  R R13 o1 d 1k;  D D2 0 d 1N34A;  D D3 d 0 1N34A;  C C10 d e 1u;  C C11 e e1 2.2n;  R R15 e1 k 22k;
R R16 e s 47k;  R R17 s k 27k;  C C12 s s1 27n;  R R18 s1 k 12k;
# clean path 2
R R5 b h 5.1k;  C C4 b h 68n;  R R8 h vb 1.5k;  C C6 h h1 390n;  R R9 h1 vb 1k;  P GAIN_A h k vb 100k B;
# summing amplifier
U U2A vb s t TL072 16 1.5;  R R20 s t 392k;  C C13 s t 820p;
# bass, middle and treble around one op-amp
R R22 t n 100k;  R R24 n v 100k;  R R21 t t1 1.8k;  P TREBLE t2 w t1 10k B;  R R23 t2 v 4.7k;  C C14 w n 3.9n;
R R30 t b1 10k;  P BASS b2 bw b1 100k B;  R R31 b2 v 10k;  C C30 b1 bw 47n;  C C31 bw b2 47n;  R R32 bw n 22k;
R R33 t m1 3.3k;  P MIDDLE m2 mw m1 50k B;  R R34 m2 v 3.3k;  C C32 m1 m2 10n;  R R35 mw mx 12k;  C C33 mx n 12n;
U U2B vb n v TL072 16 1.5;
# level
C C15 v v1 4.7u;  R R25 v1 v2 560;  P OUTPUT 0 out v2 10k B;  R R28 out 0 100k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
