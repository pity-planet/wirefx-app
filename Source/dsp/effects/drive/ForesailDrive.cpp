// The preamplifier of an American amplifier with field-effect transistors for tubes: bright coupling into the gain control, the passive bass, mid and
// treble between the last two stages, and one stage more in front of everything that a switch brings in, tamed by a divider behind it.
#include "Pedal.h"

namespace mr::drive
{
void addForesailDrive (Registry& r)
{
    Pedal ("drive.foresail", "Foresail Drive", "Wampler Black '65",
           "Solved from the values of a published trace of the pedal, four J201 in a row and no diodes. Boost puts the first of them in front, with half of its output thrown away again; otherwise the guitar goes straight to the second. "
           "Only the first two have a capacitor at their source; the two on either side of the tone controls do not, so they bend late and evenly. "
           "The first pedals had 5.6k in every drain and picked transistors; one was measured at 3.9 to 4.1 V there, and with J201 from the shop builders need 12 to 20k to come near that. Newer boards have trimmers. Here a typical J201 rests at 4.0 V on 17.3k. 9 V, as printed on the box.")
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("middle", "Middle", 6, { "MID" })
        .knob ("treble", "Treble", 6, { "TREBLE" })
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .choice ("boost", "Boost", 0, { { "off", "Off" }, { "on", "On" } })
        .knob ("gain", "Gain", 1.5, { "GAIN" })
        .fineSteps (0.1, 4)
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.7;  IN in;
[boost=on] R W1 in x 1;  R R1 x 0 1M;  C C1 x a 100n;  R R2 a b 10k;  R R3 b 0 1M;  C C2 b 0 10p;  J Q1 d1 b s1 J201;  R R4 s1 0 1k;  C C3 s1 0 47u;  R BIAS1 va d1 17.3k;
R R5 d1 c 240k;  C C4 c e 220n;  R R6 e 0 240k;  [boost=on] R W2 e f 1;  [boost=off] R W3 in f 1;
R R9 f 0 1M;  C C5 f g 100n;  R R10 g h 10k;  R R7 h 0 1M;  C C8 h 0 10p;  J Q2 d2 h s2 J201;  R R8 s2 0 1k;  C C6 s2 0 47u;  R BIAS2 va d2 17.3k;
R R11 d2 i 22k;  C C7 i j 1.5n;  P GAIN k0 k j 500k A;  R R12 k0 0 68k;  C C9 j k 10p;
J Q3 d3 k s3 J201;  R R13 s3 0 1k;  R BIAS3 va d3 17.3k;
# bass, mids, treble
C C10 d3 l 1u;  C C11 l t3 2.2n;  P TREBLE t1 t t3 25k B;  R R14 l m 5.6k;  C C12 m t1 220n;  P BASS t1 mm mm 100k A;  C C13 m mw 220n;  P MID 0 mw mm 2k B;
J Q4 d4 t s4 J201;  R R15 s4 0 1k;  R BIAS4 va d4 17.3k;
C C14 d4 n 1u;  R R16 n o 10k;  C C15 o 0 1n;  R R17 o q 10k;  C C16 q 0 1.5n;  P VOLUME 0 out q 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
