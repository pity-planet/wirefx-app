// Two that have no diodes: an op-amp that runs into its own supply, and three transistors on
// two batteries.
#include "Pedal.h"

namespace mr::drive
{
void addMarramDrive (Registry& r)
{
    Pedal ("drive.marram", "Marram Drive", "Crowther Audio Hot Cake",
           "One op-amp that is driven against its supply; there are no diodes. The network behind it lies inside its feedback: the chip has to lift the treble before it takes it off again, so it breaks up from the top of the note down. "
           "Solved from the trace of a 2008 unit. How close the chip comes to the supply is read from data sheets. "
           "Bluesberry is a switch inside: it moves the rest point and stops the upper half with a transistor before the chip is stuck; only those two voltages are modelled. XLF lets more bass through.")
        .knob ("level", "Level", 3.6, { "LEVEL" })
        .knob ("presence", "Presence", 3, { "PRESENCE" })
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .variant ("mode", "Mode", 0, { { "normal", "Normal" }, { "bluesberry", "Bluesberry" } })
        .choice ("xlf", "XLF", 0, { { "off", "Off" }, { "on", "On" } })
        .oversampling (4)
        .fineSteps (0.03)
        .circuit (R"(
V VA va 0 8.4;  V VB vb 0 {4.6|4.2};  IN in;  C C1 in a 10n;  R R1 a vb 1M;
U IC1 a m o TL071 {7.3|7.15} 0.9;  C C2 m m1 10u;  R R4 m1 m2 220;  P DRIVE 0 0 m2 50k C;
# the feedback is taken behind R5, where C7 pulls the highs down
R R3 m f 100k;  R R5 o f 10k;  C C7 f f1 82n;  R R7 f1 0 1k;
# the other way out, and Presence between the two
R R6 o l 10k;  C C6 l 0 22n;  P PRESENCE f w l 50k B;
C C8 w x 47n;  [xlf=on] C C9 w x 100n;  P LEVEL 0 y x 50k A;  R R8 y out 1k;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addSaffronBoost (Registry& r)
{
    Pedal ("drive.saffron", "Saffron Boost", "Colorsound Power Boost",
           "The older sister of the Overdriver: the same three transistors with other resistors on 18 V, so it stays clean about 4 dB longer. "
           "All transistors and the tone network between them are solved from the values of the later version. Drive has the taper of a rebuild; on the original nearly all of it sits at the end of the track. "
           "Level is not on the original.")
        .knob ("drive", "Drive", 3.75, { "DRIVE" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("level", "Level", 1.5, { "LEVEL" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 18;  IN in;  C C1 in a 220n;
# feedback pair; Drive bypasses the first emitter
Q Q1 b a c BC109C;  R R1 va b 120k;  R R2 a d 150k;  R R3 c 0 4.7k;  C C2 c c0 22u;  P DRIVE 0 0 c0 1k C;
R R4 va f 1.8k;  C C3 b f 220p;  Q Q2 f b g BC109C;  R R5 g d 470;  R R6 d 0 1.2k;  C C5 d 0 22u;  R R7 f c 12k;
# bass and treble around the third transistor
C C4 f h 10u;  R R8 h i 4.7k;  P BASS j k i 100k B;  C C6 i j 100n;  R R9 j l 4.7k;  R R10 k m 39k;
C C7 h n3 10n;  P TREBLE n1 o n3 100k B;  C C8 n1 l 10n;  R R11 o m 5.6k;  C C9 m p 100n;
R R12 va p 180k;  R R13 p 0 33k;  Q Q3 q p r BC109C;  C C11 p q 100p;  R R14 va q 3.9k;  C C10 q l 22u;  R R15 r 0 1k;  C C12 r 0 10u;
# level
C C13 q s 220n;  P LEVEL 0 out s 100k A;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
