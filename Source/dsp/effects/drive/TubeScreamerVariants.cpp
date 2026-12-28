// The Tube Screamers after the TS808 (Moss Drive): one circuit, whose later switch exchanges
// the clipping diodes and the capacitor that decides how much bass is driven.
#include "Pedal.h"

namespace mr::drive
{
static void addTansyDrive (Registry& r)
{
    Pedal ("drive.tansy", "Tansy Drive", "Ibanez TS9 Tube Screamer; Ibanez TS9DX Turbo Tube Screamer; Ibanez TS10 Tube Screamer Classic; Maxon OD-9 Overdrive",
           "The TS9 solved from component values, with its own output stage: 470 ohm and 100 k where the TS808 has 100 ohm and 10 k. The rest of the circuit is the same, and so is the sound to within a fraction of a decibel. "
           "Drive has an audio track, Level a straight one and Tone the S-shaped one of an equaliser. "
           "The TS10 differs from it by a resistor and a coupling capacitor that take 0.2 dB, so it has no setting of its own. "
           "Mode has the four positions of the TS9DX. Its diodes and the ratios of its capacitors follow published measurements of a unit; the resistor across the LEDs of Hot is our guess. "
           "The other modes are louder and drive less, as on the original.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 9.5, { "LEVEL" })
        .choice ("mode", "Mode", 0, { { "ts9", "TS9" }, { "plus", "+" }, { "hot", "Hot" }, { "turbo", "Turbo" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 1k;  C C1 a1 a 20n;  R R2 a vb 510k;
# input buffer
QB Q1 va a b 2SC1815BL;  R R3 b 0 10k;  C C2 b c 1u;  R R5 c vb 10k;
# clipper; the capacitor under the 4.7 k decides where the bass ends
U IC1A c d e JRC4558 8 1;  R R4 d g 4.7k;  C C3 g 0 47n;  [mode=plus] C C3P g 0 180n;  [mode=hot] C C3H g 0 1u;
[mode=turbo] C C3T g 0 1.8u;  R R6 d f 51k;  P DRIVE f e e 500k A;  C C4 d e 51p;
[mode=ts9] D D1 d e 1S1588;  [mode=ts9] D D2 e d 1S1588;
[mode=plus] D D3 d d1 1S1588;  [mode=plus] D D4 d1 e 1S1588;  [mode=plus] D D5 e d2 1S1588;  [mode=plus] D D6 d2 d 1S1588;
[mode=hot] D D7 d e LEDRED;  [mode=hot] D D8 e d LEDRED;  [mode=hot] R RH d e 220k;
# low-pass, then the tone stage
R R7 e q 1k;  C C5 q 0 220n;  R R9 q vb 10k;  U IC1B q n y JRC4558 8 1;  P TONE q w n 20k W;  R R8 w s 220;
C C6 s 0 220n;  R R10 n y 1k;
# level and output buffer
R R11 y y1 1k;  C C7 y1 t 1u;  P LEVEL vb l t 100k B;  C C8 l u 100n;  R R12 u vb 510k;  QL Q2 va u v 2SC1815BL;
R R13 v 0 10k;  R R14 v v1 470;  C C9 v1 out 10u;  R R15 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addTubeScreamerVariants (Registry& r)
{
    addTansyDrive (r);
}
} // namespace mr::drive
