// A British amplifier in a box 89 mm long: one op-amp that lifts what lies above a corner two switches move, two diodes to
// ground behind a resistor, a second op-amp that brings the small clipped wave up to amplifier size, and a field-effect follower at the way out.
#include "Pedal.h"

namespace mr::drive
{
void addGorseDrive (Registry& r)
{
    Pedal ("drive.gorse", "Gorse Drive", "Xotic SL Drive",
           "Solved from the values of a published trace (PedalPCB, 2023). The four switches are those inside the box. High/Mid 1 and 2 add a leg to the first stage: more gain, and the corner below which nothing is lifted goes from 220 to as far as 855 Hz. High/Mid Cut hangs 100 nF on the output, and +6 dB Boost gives the second stage more gain. "
           "Settings of the manual: Super Lead is the first one alone, Super Bass none, Hi/Mid Cut the first with the cut, and the bright one the first two with the boost. In the pedal the boost is on when its switch is off; here on is on. "
           "Supply is ours: the manual allows 9 to 18 V, and at 18 V the second stage has room for the boost.")
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("drive", "Drive", 1, { "DRIVE" })
        .choice ("mid1", "High/Mid 1", 1, { { "off", "Off" }, { "on", "On" } })
        .choice ("mid2", "High/Mid 2", 0, { { "off", "Off" }, { "on", "On" } })
        .choice ("cut", "High/Mid Cut", 0, { { "off", "Off" }, { "on", "On" } })
        .choice ("boost", "+6 dB Boost", 0, { { "off", "Off" }, { "on", "On" } })
        .variant ("supply", "Supply", 0, { { "nine", "9 V" }, { "eighteen", "18 V" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 {8.7|17.7};  V VB vb 0 {4.35|8.85};  IN in;  R R1 in 0 2.2M;  C C1 in a1 22n;  R R4 a1 a 10k;  R R6 a vb 470k;
U IC1A a b c TL072 {7.4|16.4} 1.3;  C C3 b c 390p;  R R7 c c1 4.7k;  P DRIVE c1 b b 500k B;
C C2 b d 220n;  R R5 d vb 3.3k;  [mid1=on] R R2 d vb 1.5k;  [mid2=on] R R3 d vb 4.7k;
# the diodes
R R8 c e 15k;  D D1 vb e 1N4148;  D D2 e vb 1N4148;  C C4 e vb 1n;  R R10 e f 10k;
# back up to size
U IC1B f g h TL072 {7.4|16.4} 1.3;  R R11 g h 180k;  C C6 g h 56p;  [boost=off] R R12 g h 82k;  C C5 g i 100n;  R R9 i vb 47k;
C C7 h j 10u;  R R13 j k 390;  [cut=on] R R14 k k1 270;  [cut=on] C C8 k1 0 100n;
P TONE k k m 50k C;  C C9 m m1 10n;  R R15 m1 0 4.7k;  P VOLUME 0 vw m 100k A;
C C10 vw n 100n;  R R16 n vb 470k;  JB Q1 va n s 2N5457;  R R17 s 0 22k;  C C11 s o 10u;  R R18 o 0 22k;  R R19 o out 1k;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
