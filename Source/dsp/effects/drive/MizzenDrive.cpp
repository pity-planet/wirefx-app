// A mild overdrive that bends twice, once in the loop of an op-amp and once against the middle of the supply behind it, with two controls that reach
// both ends of the spectrum. Color hangs a coil made of an op-amp and a capacitor side by side on a pot between the two inputs of a stage, so lows and
// highs come and go together and the middle stays where it is; Bass is a stage of its own behind it.
//
// No trace has been published. What the maker says and what two reviews heard is the plan:
//
//   it comes from the Nobels ODR-1, with a bass control, a clipping switch and more gain      two places that clip, a wide gain control
//   Clipping out: more compression (symmetrical). In: more open (asymmetrical)                  one diode each way, or two in line on one side
//   Color works on lows and highs at once and leaves the middle alone                           coil and capacitor on one pot
//   Bass sets how much bass comes out; it stays clear even when turned up                       behind the diodes, not in front of them
//   9 to 18 V: more headroom                                                                    the stages behind the diodes reach the supply first
#include "Pedal.h"

namespace mr::drive
{
void addMizzenDrive (Registry& r)
{
    Pedal ("drive.mizzen", "Mizzen Drive", "Wampler Belle Overdrive",
           "The controls, that the pedal goes back to the Nobels ODR-1, that the button at the side gives more compression when it is out and a more open sound when it is in, and 9 to 18 V are the maker's words. That it has more gain than the ODR-1, that the pressed button clips unevenly, that Color moves lows and highs together and leaves the middle alone, that the bass stays tidy when it is turned up and that 18 V open it is what reviews heard. "
           "No trace was found, so the circuit is ours, solved part by part: diodes in the loop of one op-amp, a second pair behind it, a stage that reaches a 9 V supply when it is driven hard, Color as a coil and a capacitor on one pot, Bass as a shelf behind the diodes, 10 dB either way at 40 Hz and 5 at 100, Color 9 dB either way at 100 Hz, 12 at 5 kHz and 2 at 500. Every value is a guess. "
           "One review calls the asymmetrical side a little tighter, the maker calls it more open; it follows the maker.")
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("color", "Color", 5, { "COLOR" })
        .knob ("level", "Level", 3, { "LEVEL" })
        .knob ("gain", "Gain", 1.5, { "GAIN" })
        .choice ("clipping", "Clipping", 0, { { "smooth", "Out: smooth" }, { "open", "In: open" } })
        .variant ("voltage", "Voltage", 0, { { "9", "9 V" }, { "18", "18 V" } })
        .behavioural()
        .oversampling (4)
        .circuit (R"(
V VB vb 0 {4.5|9};  IN in;  C C1 in a 47n;  R R1 a vb 1M;  U IC1A a b b JRC4558 {8|17} 1;
C C2 b c 100n;  R R2 c vb 22k;
# the first bend
U IC1B c d e JRC4558 {8|17} 1;  C C3 d e 100p;  R R3 d g 1k;  P GAIN g e e 500k A;  D D1 d e 1N4148;  [clipping=smooth] D D2 e d 1N4148;  [clipping=open] D D3 e d1 1N4148;  [clipping=open] D D4 d1 d 1N4148;
R R4 d h 2.7k;  C C4 h 0 120n;  R R5 d i 4.7k;  C C5 i 0 1u;
# the second
C C6 e j 1u;  R R6 j k 6.8k;  C C7 k 0 2.2n;  D D5 k vb 1N4148;  [clipping=smooth] D D6 vb k 1N4148;  [clipping=open] D D7 vb k1 1N4148;  [clipping=open] D D8 k1 k 1N4148;
C C8 k l 220n;  R R7 l vb 220k;  U IC2A l m n JRC4558 {8|17} 1;  R R8 m n 15k;  C C16 m n 2.2n;  R R9 m m1 2.2k;  C C9 m1 0 10u;
# Color: lows and highs on one pot
R R10 n p 10k;  P COLOR p w q 25k B;  U IC2B p q r JRC4558 {8|17} 1;  R R11 q r 10k;
C C10 w w1 15n;  R R12 w1 0 2.7k;
C C11 w x 4.7u;  R R13 x y 3.3k;  C C12 x z 22n;  R R14 z vb 82k;  U IC3A z y y JRC4558 {8|17} 1;
# Bass
R R15 r s1 27k;  P BASS s2 sw s1 100k B;  R R16 s2 t 27k;  C C13 s1 sw 47n;  C C14 sw s2 47n;  R R17 sw u 12k;  U IC3B vb u t JRC4558 {8|17} 1;
C C15 t v 1u;  P LEVEL 0 out v 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
