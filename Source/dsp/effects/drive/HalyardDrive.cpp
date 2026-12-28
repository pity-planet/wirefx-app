// Two halves of an op-amp and three ways to let it clip: diodes in the loop, no diodes at all, or diodes to the middle of the supply
// behind it. The bass is let in by a control in the foot of the first stage, so it changes the drive and not the balance.
#include "Pedal.h"

namespace mr::drive
{
void addHalyardDrive (Registry& r)
{
    Pedal ("drive.halyard", "Halyard Drive", "Wampler Euphoria",
           "Solved from the values of two published traces of the pedal that agree, which was sold as Ecstasy before: both halves of an MC1458, Bass as a resistance between 47 nF and 2.2 uF in the foot of the first one, a second stage of 2.4 times and a passive tone control. "
           "Smooth puts two silicon diodes each way into the loop, Open none, so that the op-amp itself runs into the supply, Crunch one each way behind it. Which chip is in it is not certain: both published traces name the old, slow MC1458, and it stands here; with much Gain it has little bandwidth left, and that rounds the top. A photographed original carries a JRC4580D, and the maker himself remembers a 4558 or TL072 in the first ones and a 4580 in the later, smaller ones: by calculation such a pedal has up to 6 dB more at 7 kHz with Gain at 10, some 3 dB at 5 and next to nothing more at 1.5. "
           "How far the chip gets towards the supply is from its data sheet. 9 or 18 V, as printed on the box.")
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .knob ("gain", "Gain", 1.5, { "GAIN" })
        .choice ("voice", "Gain Mode", 0, { { "smooth", "Smooth" }, { "open", "Open" }, { "crunch", "Crunch" } })
        .variant ("voltage", "Voltage", 0, { { "9", "9 V" }, { "18", "18 V" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 {8.8|17.8};  V VB vb 0 {4.4|8.9};  IN in;  C C1 in 0 100p;  R R1 in 0 1M;  C C2 in a 22n;  R R2 a vb 470k;
U IC1A a b c LM1458 {7.6|16.6} 1.4;  C C4 b c 100p;  R R6 b g 10k;  P GAIN g c c 1M A;
[voice=smooth] D D1 b p1 1N4148;  [voice=smooth] D D2 p1 c 1N4148;  [voice=smooth] D D3 c p2 1N4148;  [voice=smooth] D D4 p2 b 1N4148;
# bass in the foot of the stage
R R9 b m 1k;  C C6 m 0 47n;  P BASS n n m 10k C;  C C7 n 0 2.2u;
R R5 c d 47k;  R R15 d vb 470k;  [voice=crunch] D D5 d vb 1N4148;  [voice=crunch] D D6 vb d 1N4148;
U IC1B d e f LM1458 {7.6|16.6} 1.4;  R R10 e f 47k;  C C8 e f 100p;  R R11 e h 33k;  C C9 h 0 2.2u;
C C10 f i 1u;  R R12 i j 1k;  P TONE k w j 25k B;  C C11 w 0 22n;  P VOLUME 0 out k 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
