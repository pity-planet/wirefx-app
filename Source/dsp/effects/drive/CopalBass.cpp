// A drive in the manner of Amber Drive for bass: the same three paths, let down to the lowest string, with a pad in
// front and the untouched bass beside them.
#include "Pedal.h"

namespace mr::drive
{
void addCopalBass (Registry& r)
{
    Pedal ("drive.copal", "Copal Bass Drive", "Electro-Harmonix Bass Soul Food",
           "No drawing of the original has been published. Known and followed: it is a relative of the Klon Centaur with larger input and coupling capacitors, boosted supply rails, silicon Schottky diodes instead of germanium, a Treble that is neutral in the middle, "
           "a Blend from the dry bass to the overdrive with Vol behind it, a pad of 10 dB for active basses, and an output resistance of 0.65 to 3.3k, which is a 10k pot with 650 ohms behind it. "
           "The network is that of the Centaur; the enlarged values are ours, its Gain moves only the drive path, and the clean path that Gain takes away there stands still at its middle. 17 V and -8.5 V are taken as fixed supplies.")
        .knob ("drive", "Drive", 4, { "GAIN" })
        .knob ("blend", "Blend", 7, { "BLEND" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("level", "Vol", 2.5, { "VOL" })
        .choice ("pad", "Pad -10 dB", 0, { { "off", "Off" }, { "on", "On" } })
        .behavioural()
        .oversampling (4)
        .circuit (R"(
V VCC va 0 9;  V VB vb 0 4.5;  V VH vh 0 17;  V VL vl 0 -8.5;  IN in;  R R1 in a1 1k;  C C1 a1 a 220n;
# the pad, and 1M either way
[pad=off] R RP0 a p0 1;  [pad=off] R R2 p0 vb 1M;  [pad=on] R RP1 a p0 680k;  [pad=on] R RP2 p0 vb 316k;
U U1A p0 b b TL072 9 0;
# coloured path 1 and the drive path
C C3 b g 220n;  R R7 g f 1.5k;  C C16 f 0 2.2u;  R R19 f s 15k;  R R6 g p 10k;  C C5 g p 47n;
P GAIN p vb q1 100k B;  R R10 q1 q 2k;  R R11 q m 15k;  C C7 q m 68n;  R R12 m o 422k;  C C8 m o 390p;
U U1B p m o TL072 9 0;
# diodes
C C9 o o1 1u;  R R13 o1 d 1k;  D D2 0 d BAT41;  D D3 d 0 BAT41;  C C10 d e 1u;  C C11 e e1 2.2n;  R R15 e1 k 22k;
R R16 e s 47k;  R R17 s k 27k;  C C12 s s1 27n;  R R18 s1 k 12k;
# coloured path 2, where the pot of the first model stood in the middle
R R5 b h 5.1k;  C C4 b h 150n;  R R8 h vb 1.5k;  C C6 h h1 1u;  R R9 h1 vb 1k;  R RA1 h k 47k;  R RA2 k vb 47k;
# summing amplifier
U U2A vb s t TL072 17 -8.5;  R R20 s t 392k;  C C13 s t 820p;
# treble shelf, level in the middle
R R22 t n 100k;  R R24 n v 100k;  R R21 t t1 3.3k;  P TREBLE t2 w t1 10k B;  R R23 t2 v 3.3k;  C C14 w n 3.9n;
U U2B vb n v TL072 17 -8.5;
# the overdrive comes down to the bass beside it, Blend, then both go up again
R RB1 v x 10k;  R RB2 x vb 4k;  P BLEND b y x 50k B;  U U3A y z zz TL072 17 -8.5;  R RC1 z vb 10k;  R RC2 z zz 25k;
# Vol
C C15 zz v1 4.7u;  P VOL 0 o9 v1 10k B;  R R25 o9 out 650;  R R28 out 0 100k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
