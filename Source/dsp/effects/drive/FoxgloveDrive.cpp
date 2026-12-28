// Two clippers and two tone circuits, each with a switch of its own, so that they can be crossed.
#include "Pedal.h"

namespace mr::drive
{
void addFoxgloveDrive (Registry& r)
{
    Pedal ("drive.foxglove", "Foxglove Drive", "Keeley Blues Disorder",
           "The maker says what the two switches do: Clipping goes from soft, in the manner of the BluesBreaker, to hard, in the manner of the OCD; Tone goes from a plain treble cut to an active lift of the mids with a treble cut behind it. "
           "The values are not published. The soft side has those of the later BluesBreaker, the hard one the OCD's MOSFETs, and the lift, 10 dB around 600 Hz, is ours. "
           "The supply may be 9 or 18 V, as with the original.")
        .behavioural()
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE_B", "TONE_O" })
        .knob ("level", "Level", 7, { "VOLUME" })
        .choice ("clip", "Clipping", 0, { { "bb", "Soft BB" }, { "oc", "Hard OC" } })
        .choice ("tone-mode", "Tone Circuit", 0, { { "bb", "Plain BB" }, { "oc", "Mids OC" } })
        .variant ("voltage", "Voltage", 0, { { "9", "9 V" }, { "18", "18 V" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 {9|18};  V VB vb 0 {4.5|9};  IN in;  R RI in a1 1k;  C C1 a1 a 22n;  R R1 a vb 1M;
# gain
U IC1A a b c TL072 {8|17} 1;  C C2 b c 47p;  R R3 b d 4.7k;  R R4 b e 3.3k;  C C3 e d 10n;  C C4 d vb 10n;  P DRIVE b c g 100k B;
C C5 g h 100n;  R R5 h i 10k;  U IC1B vb i j TL072 {8|17} 1;  R R7 i j 220k;  C C6 i j 22p;
# soft: diodes in the loop.  hard: MOSFETs to the reference behind it
[clip=bb] R R6 i k 6.8k;  [clip=bb] D D1 k k1 1N4148;  [clip=bb] D D2 k1 j 1N4148;  [clip=bb] D D3 j k2 1N4148;  [clip=bb] D D4 k2 k 1N4148;
[clip=bb] R R8 j l 4.7k;  [clip=oc] R R9 j l 4.7k;  [clip=oc] C C7 l vb 1n;  [clip=oc] M Q1 l l vb 2N7000;  [clip=oc] M Q2 vb vb l 2N7000;
# a stage of its own, alone or with the lift
R R10 l m1 10k;  U IC2A m1 n o TL072 {8|17} 1;  R R11 n o 22k;  C C8 n o 6.8n;  [tone-mode=oc] R R12 n n1 6.8k;  [tone-mode=oc] C C9 n1 vb 68n;
# plain cut, or the one behind the lift
[tone-mode=bb] R R13 o t2 1k;  [tone-mode=bb] P TONE_B t3 t4 t2 25k B;  [tone-mode=bb] C C10 t3 vb 10n;  [tone-mode=bb] R R14 t4 p 6.8k;  [tone-mode=bb] C C11 p vb 10n;
[tone-mode=oc] R R15 o p 15k;  [tone-mode=oc] C C12 p y 22n;  [tone-mode=oc] P TONE_O y1 y y 10k B;  [tone-mode=oc] R R16 y1 vb 470;
C C13 p z 1u;  P VOLUME 0 out z 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
