// Three pedals that want to be an amplifier: field-effect transistors in the place of tubes, a CMOS chip driven
// between its rails, and a whole chain of slow op-amps with a loudspeaker behind it.
#include "Pedal.h"

namespace mr::drive
{
void addTramontaneDrive (Registry& r)
{
    Pedal ("drive.tramontane", "Tramontane Drive", "Wampler Plexi-Drive",
           "Three J201 stages in a row, solved from the values of a published trace. The bass is cut before the gain, and Bass Boost lets it back in; the last stage is the first to clip. "
           "The trace has trimmers in the drains; they are set for half the supply, which is how such stages are adjusted. J201 differ widely from one to the next, a typical one stands here.")
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("gain", "Gain", 5, { "GAIN" })
        .choice ("bass", "Bass Boost", 0, { { "off", "Off" }, { "on", "On" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.8;  IN in;  C C1 in 0 47p;  R R1 in 0 1M;  J Q1 d1 in s1 J201;  R R2 s1 0 1k;  R BIAS1 va d1 16.5k;
C C3 d1 b 470p;  [bass=on] C C2 d1 b 2.2n;  P GAIN g0 g b 500k A;  R R3 g0 0 1k;  C C4 b g 220p;
J Q2 d2 g s2 J201;  R R4 s2 0 1k;  C C5 s2 0 47u;  R BIAS2 va d2 16.5k;
C C6 d2 e1 22n;  R R5 e1 e 10k;  R R7 e 0 100k;  J Q3 d3 e s3 J201;  R R6 s3 0 1k;  R BIAS3 va d3 16.5k;
C C7 d3 f 1u;  R R8 f h 15k;  C C8 h 0 2.2n;  R R9 h i 15k;  C C9 i t 10n;  P TONE t 0 0 25k A;  P VOLUME 0 out i 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addFoehnDrive (Registry& r)
{
    Pedal ("drive.foehn", "Foehn Drive", "Electro-Harmonix Hot Tubes",
           "No tubes: a CMOS chip made for computers, whose inverters are used as amplifiers. Solved from the values of a layout that others have built and found right: an op-amp in front, two inverters that squeeze the wave from both sides, "
           "a tone blend and a third inverter to make up for it. Tone switches between the way through the tone control and the one past it. The inverters are fitted to the data sheet.")
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("overdrive", "Overdrive", 5, { "GAIN" })
        .choice ("tone-on", "Tone", 1, { { "off", "Out" }, { "on", "In" } }, "toned")
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.7;  V VB vb 0 4.35;  IN in;  C C1 in a 100n;  C C2 a 0 180p;  R R2 a vb 120k;  U IC2A a b b JRC4558 7.7 1;
R R3 b c 20k;  U IC2B vb c d JRC4558 7.7 1;  R R4 c d 75k;  C C4 c d 47p;
# two inverters
C C5 d e 100n;  P GAIN f f e 2M B;  R R5 f g 8.2k;  R R6 g 0 1.8M;  I IC1F g h va 0 CD4049UB;  R R7 g h 150k;  C C6 g h 39p;
R> W1 h hb 1;  C C7 hb i 150n;  R R8 i 0 2.2M;  I IC1E i j va 0 CD4049UB;  R R9 i j 200k;
# past the tone control
[toned=off] R> R10 j k1 430k;  [toned=off] C C8 k1 k 220n;  [toned=off] I IC1B k l va 0 CD4049UB;  R R11 k l 1M;  [toned=off] C C9 l v 4.7u;
# through it
C C10 j t3 100n;  R R12 t3 0 1.2k;  C C11 j m1 10u;  R R13 m1 t1 5.6k;  C C12 t1 0 120n;  P TONE t1 tw t3 10k B;
R> R14 tw n1 150k;  C C13 n1 n 220n;  [toned=on] I IC1C n o va 0 CD4049UB;  R R15 n o 1M;  [toned=on] C C14 o v 4.7u;
R R16 v 0 47k;  P VOLUME 0 out v 10k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addMistralPreamp (Registry& r)
{
    Pedal ("drive.mistral", "Mistral Preamp", "Tech 21 SansAmp Classic",
           "An amplifier, its speaker and the microphone in front of it, out of six slow op-amps that run from rail to rail. Solved from the values of a layout that others have built and argued about, read part by part; nobody has published the maker's own drawing. "
           "Presence Drive is how hard the treble hits the first stage, Drive how hard everything hits the second; three filters in a row stand for the speaker. "
           "The eight character switches and the input switch are the original's.")
        .knob ("presence", "Presence Drive", 5, { "PRESENCE" })
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("output", "Output", 5, { "OUTPUT" })
        .knob ("high", "High", 5, { "HIGH" })
        .choice ("input", "Input", 1, { { "lead", "Lead" }, { "normal", "Normal" }, { "bass", "Bass" } })
        .choice ("mid1", "Mid Boost 1", 0, { { "off", "Off" }, { "on", "On" } })
        .choice ("mid2", "Mid Boost 2", 0, { { "off", "Off" }, { "on", "On" } })
        .choice ("low", "Low Drive", 1, { { "off", "Off" }, { "on", "On" } })
        .choice ("clean", "Clean Amp", 0, { { "off", "Off" }, { "on", "On" } })
        .choice ("bright", "Bright Switch", 0, { { "off", "Off" }, { "on", "On" } })
        .choice ("vintage", "Vintage Tubes", 0, { { "off", "Off" }, { "on", "On" } })
        .choice ("edge", "Speaker Edge", 0, { { "off", "Off" }, { "on", "On" } })
        .choice ("close", "Close Miking", 0, { { "off", "Off" }, { "on", "On" } })
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.5;  V VB vb 0 4.7;  IN in;  C C1 in a1 47n;  R R1 a1 a 10k;  R R2 a vb 1M;  JL Q1 va a s 2SK117GR;  R R3 s 0 10k;  C C2 s b 47n;
# input switch; for a bass a dip in the middle
[input=lead] C C3 b d 470p;  [input=normal] R W1 b d 1;  [input=bass] R R4 b d 1M;  [input=bass] C C4 b n2 2.2n;  [input=bass] R R5 n2 vb 22k;
[input=bass] C C5 n1 n2 2.2n;  [input=bass] R R6 n1 vb 220k;  [input=bass] C C6 n1 d 2.2n;  R R7 d e 10k;  R R8 e vb 1M;
# presence drive
U IC2A e f g TLC2262 8.5 0;  R R9 f g 1M;  C C7 f g 39p;  [clean=on] R R10 f g 100k;  R R11 f h 1k;  P PRESENCE h h i 100k B;  R R12 h i 330k;
C C8 i vb 8.2n;  [mid1=on] C C9 i vb 10n;  [mid2=on] C C10 i j 22n;  R R13 j vb 1k;
# drive
C C11 g k 2.2n;  R R14 g k 1M;  [low=on] R R15 g k 10k;  P DRIVE l w k 100k A;  R R16 l vb 1k;  [bright=on] C C12 g w 4.7n;
R R17 w m 10k;  C C13 m vb 68p;  R R18 m vb 100k;  U IC2B m n o TLC2262 8.5 0;  R R19 n vb 10k;  R R20 n o 1M;  [vintage=on] C C14 n o 100p;
# speaker
R R21 o p 10k;  R R22 p vb 100k;  R R23 p q 22k;  C C15 q t1 1n;  R R24 q r 22k;  C C16 r vb 560p;  U IC1A r t1 t1 TLC2264 8.5 0;
R R25 t1 u 22k;  C C17 u t2 2.2n;  R R26 u v 22k;  C C18 v vb 1n;  U IC1B v t2 t2 TLC2264 8.5 0;
R R27 t2 x 33k;  [edge=on] R R28 t2 x 10k;  C C19 x t3 1.5n;  R R29 x y 33k;  C C20 y vb 1n;  U IC1C y t3 t3 TLC2264 8.5 0;
# high, microphone, output
R R30 t3 z 100k;  U IC1D vb z o2 TLC2264 8.5 0;  P HIGH o2 hw z 100k B;  C C21 hw z 2.2n;  [close=on] C C22 z c1 2.2n;  [close=on] R R31 c1 o2 100k;
P OUTPUT vb ow o2 100k A;  C C23 ow out 2.2u;  R R32 out 0 100k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
