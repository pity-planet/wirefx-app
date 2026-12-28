// The older American amplifier, again without tubes: two field-effect transistors side by side in each of the later stages, and a switch that
// stands for the two inputs of the original. It frees the treble by lifting two filter capacitors off the ground, and lets the second stage go.
#include "Pedal.h"

namespace mr::drive
{
void addMainsailDrive (Registry& r)
{
    Pedal ("drive.mainsail", "Mainsail Drive", "Wampler Tweed '57",
           "Solved from the values of two published traces that agree. One J201, then twice two of them in parallel with the passive bass, mid and treble between, then two low-pass filters in a row and a follower behind the volume. "
           "Input: Normal ties both filters to ground; Bright lets them float behind a megohm; Linked leaves them behind 22k and puts 47 uF at the source of the second stage, which has some 7 dB more gain then. "
           "The maker wants 4.5 V at each drain and matches his transistors for it. The first is a typical J201; two of those in parallel would rest at 0.9 V on the 22k of the drawing, so the pairs are from the low end of the range and rest where he wants them; each pair is solved as one transistor of twice the current, which is the same thing. 9 or 18 V, as the later edition allows.")
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("middle", "Middle", 6, { "MID" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .choice ("input", "Input", 0, { { "normal", "Normal" }, { "bright", "Bright" }, { "linked", "Linked" } })
        .knob ("gain", "Gain", 2.5, { "GAIN" })
        .variant ("voltage", "Voltage", 0, { { "9", "9 V" }, { "18", "18 V" } })
        .fineSteps (0.05, 4)
        .oversampling (4)
        .circuit (R"(
V VA va 0 {8.8|17.8};  IN in;  R R1 in 0 1M;  R R2 in a 12k;  C C1 a 0 470p;  C C2 a b 100n;  R R3 b 0 1M;  J Q1 d1 b s1 J201;  R R4 s1 0 1k;  C C3 s1 0 47u;  R R5 va d1 16k;
R R23 d1 c 10k;  C C15 c e 1.5n;  P GAIN e0 g e 500k A;  R R16 e0 0 68k;  C C16 e g 100p;
J Q34 d2 g s2 2xJ201LOW;  R R15 s2 0 1k;  [input=linked] C C10 s2 0 47u;  R R14 va d2 22k;
# bass, middle, highs
C C9 d2 l 220n;  C C8 l t3 2.2n;  P TREBLE t1 t t3 25k B;  R R13 l m 5.6k;  C C7 m t1 220n;  P BASS t1 mm mm 100k A;  C C6 m mw 220n;  P MID 0 mw mm 2k B;
J Q56 d3 t s3 2xJ201LOW;  R R17 s3 0 1k;  C C11 s3 0 22u;  R R18 va d3 22k;
# the inputs
C C12 d3 n 1u;  R R19 n o 10k;  C C14 o y 1.5n;  R R20 o q 10k;  C C13 q y 1.5n;  R R22 y 0 1M;  [input=normal] R W1 y 0 1;  [input=linked] R R21 y 0 22k;
R R12 q v 100k;  P VOLUME 0 vw v 100k A;  C C5 vw h 220n;  R R10 va h 1M;  R R11 h 0 1M;  JL Q2 va h s4 J201;  R R9 s4 0 10k;  C C4 s4 u 1u;  R R8 u out 10k;  R R7 out 0 1M;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
