// Two bass drives that fold the wave over with diodes: one recombines the halves in a
// pair of transistors, the other in a transformer.
#include "Pedal.h"

namespace mr::drive
{
void addThicketDrive (Registry& r)
{
    Pedal ("drive.thicket", "Thicket Bass Drive", "Ampeg Scrambler (1969 circuit)",
           "Every transistor and diode solved from component values. Texture unbalances the two halves of the wave, from octave towards fundamental; Blend is the original's, 0 is clean. "
           "The reissue of 2017 is reported to have another circuit, which is not public. The original is quiet: Level is ours and works after the circuit.")
        .knob ("blend", "Blend", 5, { "BLEND" })
        .knob ("texture", "Texture", 5, { "TEXTURE" })
        .levelDb (6.8, -12, 24)
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  IN in;  C C1 in a 10n;  R R1 va a 1M;  R R2 a 0 1M;
# Darlington follower, also the clean path
QB Q1 va a b 2N5306;  R R3 b 0 4.7k;  C C2 b c 4.7u;  R R4 c d 2.2k;
# gain stage, biased by what the diodes leave over
Q Q2 e d q BC169B;  R R5 d e 470k;  R R6 va e 4.7k;  R R7 q 0 220;  C C3 q 0 122u;  C C5 e f 4.7u;
# one diode for each half of the wave
D D4 f g 1N456;  D D3 h f 1N456;  P TEXTURE i g g 10k B;  R R8 i h 8.2k;  R R9 va i 220k;  R R10 i 0 220k;  C C6 i d 4.7u;
# a differential pair puts them together again
QB Q3 va g k 2N5306;  QN Q4 j h k 2N5306;  R R11 va j 1k;  R R12 k 0 6.47k;  C C7 j m 1u;  R R13 m 0 47k;
# blend
R> W1 b b2 1;  C C8 b2 n 1u;  R R14 n 0 47k;  P BLEND n out m 50k B;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addHollowFuzz (Registry& r)
{
    Pedal ("drive.hollow", "Hollow Bass Fuzz", "Maestro Bass Brassmaster",
           "Seven transistors, the diode bridge and the transformer solved from component values. The transformer is the type modern rebuilds use; its inductance and winding resistance are estimates. "
           "Harmonics sends the rectified wave past the filter. Filter is called Brass 1 and 2 on the original. Level is a rebuilder's addition.")
        .knob ("sensitivity", "Sensitivity", 7, { "SENSE" })
        .knob ("brass", "Brass", 7, { "BRASS" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("level", "Level", 10, { "VOLUME" })
        .choice ("harmonics", "Harmonics", 1, { { "off", "Off" }, { "on", "On" } })
        .choice ("filter", "Filter", 0, { { "1", "Brass 1" }, { "2", "Brass 2" } }, "brass")
        .oversampling (4)
        .circuit (R"(
V VC vc 0 9;  R R31 vc vd 820;  C C18 vd 0 47u;  IN in;
# input stage: the emitter feeds the bass path, the collector the fuzz
C C1 in b1 100n;  R R2 b1 0 150k;  R R3 b1 c1 150k;  R> R5 vd c1 12k;  Q Q1 c1 b1 e1 2N3392;  R R4 e1 0 390;
C C3 e1 bs3 1u;  P BASS 0 bsw bs3 10k B;  R> R6 bsw mix 10k;
# output stage and follower
C C4 mix b2 1u;  R R7 b2 c2 470k;  R> R9 vd c2 10k;  Q Q2 c2 b2 e2 2N3392;  R R8 e2 0 470;  QC Q3 vd c2 e3 2N3392;
R R10 e3 0 4.7k;  C C5 e3 v3 1u;  P VOLUME 0 out v3 100k A;
# gain stage and phase splitter
C C2 c1 s3 100n;  P SENSE 0 sw s3 10k B;  C C6 sw b4 100n;  R R11 b4 c4 1.5M;  R R13 vc c4 12k;  Q Q4 c4 b4 e4 2N3392;
R R12 e4 0 150;  C C7 c4 0 47n;  Q Q5 c5 c4 e5 2N3392;  R R14 vc c5 2.2k;  R R15 e5 0 2.2k;
# four diodes and the transformer
C C8 c5 ra 1u;  C C9 e5 rb 1u;  D D1 m1 ra 1N914;  D D2 ra m2 1N914;  D D3 rb m1 1N914;  D D4 m2 rb 1N914;
X XFM1 m2 rb m1 sec 0 42TM018;  C C10 sec 0 10n;
# follower and filter
C C11 sec b6 100n;  [harmonics=on] R R16 b6 br3 82k;  R R17 b6 0 220k;  R R18 vc b6 220k;  QB Q6 vc b6 e6 2N3392;
R R19 e6 0 2.2k;  [brass=1] R R21 e6 t 22k;  [brass=2] R R22 e6 t 3.3k;  C C13 t x 4.7n;  C C14 t y 4.7n;
C C12 e6 u 10n;  [brass=2] R R23 u x 6.8k;  [brass=2] R R25 u y 6.8k;  [brass=1] R R24 u x 47k;
[brass=1] R R26 u y 47k;  Q Q7 z y e7 2N5308;  R R28 e7 0 1k;  R R27 z y 1.5M;  R R29 vc z 47k;  C C15 z x 47n;
R R30 x br3 150k;  P BRASS 0 brw br3 10k B;  R> R20 brw mix 10k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
