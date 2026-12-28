// No op-amps and no diodes: the amplifying devices themselves run out of supply.
#include "Pedal.h"

namespace mr::drive
{
void addPoppyDrive (Registry& r)
{
    Pedal ("drive.poppy", "Poppy Drive", "Colorsound Overdriver",
           "All three transistors and the active tone network between them are solved from component values. Level is not on the original.")
        .knob ("drive", "Drive", 6, { "DRIVE" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("level", "Level", 6.3, { "LEVEL" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  IN in;  C C1 in a 220n;  R R1 va b 120k;  R R2 a d 150k;
# feedback pair; Drive bypasses the first emitter
Q Q1 b a c BC109C;  R R3 c 0 6.8k;  P DRIVE c0 c0 c 10k B;  C C2 c0 0 22u;  Q Q2 f b d BC109C;  C C3 b f 220p;
R R4 va f 1.8k;  R R5 d 0 470;  C C5 d 0 22u;
# bass and treble around the third transistor
C C4 f g 10u;  R R6 g c 12k;  R R7 g h 4.7k;  C C6 h i 100n;  P BASS i j h 100k B;  R R8 i k 4.7k;  R R9 j l 39k;
C C7 g m 10n;  P TREBLE m2 o m 100k B;  C C8 m2 k 10n;  R R10 o l 5.6k;  C C9 l p 100n;  R R11 va p 150k;
R R12 p 0 33k;  C C11 p q 100p;  R R13 va q 1.8k;  C C10 q k 10u;  Q Q3 q p r BC109C;  R R14 r 0 470;
C C12 r 0 22u;
# level
C C13 q o1 220n;  P LEVEL 0 out o1 100k A;  OUT out;
)")
        .addTo (r);
}

void addClayDrive (Registry& r)
{
    Pedal ("drive.clay", "Clay Drive", "Way Huge Red Llama",
           "Both inverters are solved as pairs of MOSFETs fitted to the data sheet, together with the supply that sags through 1 k. "
           "The unit this follows calls its version modified without saying how; the standard circuit is used.")
        .knob ("drive", "Drive", 4, { "DRIVE" })
        .knob ("level", "Level", 5.3, { "VOLUME" })
        .oversampling (8)
        .circuit (R"(
V V9 v9 0 9;  R R6 v9 va 1k;  C C6 va 0 440u;  IN in;
# first inverter
R R1 in a1 100k;  C C1 a1 a 68n;  I IC1F a b va 0 CD4049UB;  R R4 a c 100k;  P DRIVE c b b 1M B;  C C2 a b 51p;
# second inverter
C C3 b d 33n;  I IC1D d e va 0 CD4049UB;  R R5 d e 1M;  C C4 d e 100p;
# volume
C C5 e f 10u;  P VOLUME 0 out f 10k A;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
