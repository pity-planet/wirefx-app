// Two overdrives in one box, each with one half of the same chip: the first clips through a light-emitting diode and a silicon one in line, the
// second through light-emitting diodes alone. What hangs in the foot of each stage is what its Fat switch changes.
#include "Pedal.h"

namespace mr::drive
{
void addSheepshankDrive (Registry& r)
{
    Pedal ("drive.sheepshank", "Sheepshank Drive", "Wampler Hot Wired V1",
           "The first Hot Wired, the one of Brent Mason, with both channels, read from two published layouts of its trace that agree but for one resistor, 820 ohms in one and 820k in the other; builders found the first to be right. The side with the three-way switch is channel 1, as in the manual. "
           "Channel 1 has three steps of bass in front of its diodes, 220, 440 and 690 nF behind 1k; channel 2 has two legs always and a third with Fat. Behind each a resistor, a tone control that moves a capacitor along the way, and the volume. "
           "Channel 1 stands in front of channel 2, as the maker describes them used together. The second version has a Blend on channel 1 and three positions on both Fat switches; its circuit is not published and it is not this. 9 V; the manual allows up to 18 and says that 9 is what it is made for, and up to strokes of about a volt the diodes end before the supply does.")
        .engage ("channel1", "Channel 1", true, 0)
        .knob ("drive", "Drive 1", 3, { "DRIVE1" })
        .knob ("tone", "Tone 1", 6, { "TONE1" })
        .knob ("volume", "Volume 1", 5, { "VOLUME1" })
        .choice ("fat", "Fat 1", 1, { { "medium", "Fat +" }, { "off", "Off" }, { "heavy", "Fat ++" } })
        .engage ("channel2", "Channel 2", false, 1)
        .knob ("drive2", "Drive 2", 4, { "2:DRIVE2" })
        .knob ("tone2", "Tone 2", 6, { "2:TONE2" })
        .knob ("volume2", "Volume 2", 4, { "2:VOLUME2" })
        .choice ("fat2", "Fat 2", 0, { { "off", "Normal" }, { "on", "Fat" } }, "2:fat2")
        .oversampling (4)
        .circuit (R"(
V VB vb 0 4.5;  IN in;  R R1 in 0 1M;  C C1 in 0 100p;  C C2 in a 220n;  R R2 a vb 1M;
U IC1B a b c JRC4580 8 1;  C C3 b c 47p;  R R3 b g 10k;  P DRIVE1 g c c 500k A;
D D3 b e1 LEDRED;  D D5 e1 c 1N4148;  D D4 c e2 LEDRED;  D D6 e2 b 1N4148;
R R4 b f 1k;  C C4 f 0 220n;  [fat=medium] C C5 f 0 220n;  [fat=heavy] C C6 f 0 470n;
C C7 c h 1u;  R R5 h i 470;  P TONE1 k w i 10k C;  C C8 w 0 33n;  P VOLUME1 0 out k 100k A;  R RL out 0 1M;  OUT out;
)")
        .circuit (R"(
V VB vb 0 4.5;  IN in;  R R1 in 0 1M;  C C1 in 0 100p;  C C2 in a 220n;  R R2 a vb 1M;
U IC1A a b c JRC4580 8 1;  C C3 b c 100p;  R R3 b g 10k;  P DRIVE2 g c c 500k A;  D D1 b c LEDRED;  D D2 c b LEDRED;
R R4 b f1 1k;  C C4 f1 0 470n;  R R5 b f2 1k;  C C5 f2 0 220n;  [fat2=on] R R6 b f3 820;  [fat2=on] C C6 f3 0 1u;
C C7 c h 1u;  R R7 h i 1k;  P TONE2 k w i 25k C;  C C8 w 0 22n;  P VOLUME2 0 out k 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
