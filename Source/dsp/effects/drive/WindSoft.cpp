// Four overdrives with diodes or LEDs in the feedback of an op-amp, each with something of its own around
// them, and one with everything behind it.
#include "Pedal.h"

namespace mr::drive
{
void addNortherDrive (Registry& r)
{
    Pedal ("drive.norther", "Norther Drive", "EarthQuaker Devices Palisades",
           "Every stage solved from the values of a published trace of the first version, with its eight voices and eight bandwidths. "
           "Voice picks what clips inside the first op-amp: nothing, LEDs, a MOSFET against a LED, two silicon diodes against one, one each way, Schottky, silicon behind 100 ohms, zeners. "
           "Bandwidth picks how deep the bass is distorted. Gain A and Gain B are two settings under one switch; the boost behind it is a stage with one transistor.")
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("gain", "Gain A", 5, { "GAIN_A" })
        .knob ("gain-b", "Gain B", 5, { "GAIN_B" })
        .choice ("select", "Gain Select", 0, { { "a", "A" }, { "b", "B" } })
        .choice ("voice", "Voice", 4, { { "1", "1 Open" }, { "2", "2 LED" }, { "3", "3 MOSFET" }, { "4", "4 Uneven" }, { "5", "5 Silicon" }, { "6", "6 Schottky" }, { "7", "7 Soft" }, { "8", "8 Zener" } })
        .choice ("bandwidth", "Bandwidth", 0, { { "1", "1" }, { "2", "2" }, { "3", "3" }, { "4", "4" }, { "5", "5" }, { "6", "6" }, { "7", "7" }, { "8", "8" } })
        .choice ("bright", "Bright", 0, { { "off", "Normal" }, { "on", "Bright" } })
        .choice ("buffer", "Buffer", 0, { { "on", "On" }, { "off", "Off" } })
        .engage ("boost-on", "Boost On", false, 1)
        .knob ("boost", "Boost", 5, { "2:BOOST" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.8;  V VB vb 0 4.4;  IN in;  C C2 in a1 100n;  R R2 a1 a 1k;  R R3 a vb 560k;  QL Q1 va a b MPSA18;  R R4 b 0 10k;
[buffer=on] R W1 b b1 1;  [buffer=off] R W2 in b1 1;  C C3 b1 c 1u;  R R5 c vb 22k;
# clipper
U IC1A c d e LM833 7.8 1;  C C4 d e 47p;  [select=a] R R7 d d1 22k;  [select=a] P GAIN_A d1 e e 500k A;  [select=b] R R6 d d2 10k;  [select=b] P GAIN_B d2 e e 1M B;
[voice=2] D D1 d e LEDRED;  [voice=2] D D2 e d LEDRED;  [voice=3] D D3 d q3 LEDRED;  [voice=3] M Q3 e e q3 2N7000;  [voice=3] M Q2 d d e 2N7000;
[voice=4] D D6 e d 1N916;  [voice=4] D D4 d q4 1N916;  [voice=4] D D5 q4 e 1N916;  [voice=5] D D7 d e 1N4148;  [voice=5] D D8 e d 1N4148;
[voice=6] D D9 d e BAT41;  [voice=6] D D10 e d BAT41;  [voice=7] D D11 d q7 1N4148;  [voice=7] D D12 q7 d 1N4148;  [voice=7] R R24 q7 e 100;  [voice=8] Z D13 d e 1N4678;
R R17 vb w 1k;  [bandwidth=1] C C11 d w 33n;  [bandwidth=2] C C12 d w 68n;  [bandwidth=3] C C13 d w 100n;  [bandwidth=4] C C14 d w 220n;
[bandwidth=5] C C19 d w 470n;  [bandwidth=6] C C18 d w 1u;  [bandwidth=7] C C20 d w 2.2u;  [bandwidth=8] C C15 d w 10u;
# tone
R R8 e f 1k;  [bright=off] C C5 f 0 150n;  [bright=on] C C6 f 0 68n;  R R9 f vb 10k;  U IC1B f g h LM833 7.8 1;  R R10 g h 1k;
P TONE f tw g 5k B;  R R11 tw t1 330;  C C7 t1 0 330n;
# volume and output buffer
C C8 h i 1u;  R R12 i j 1k;  P VOLUME vb vw j 100k B;  C C9 vw k 100n;  R R14 k vb 560k;  QL Q4 va k l MPSA18;  R R13 l 0 10k;
# R16 is 1M in the trace; with 10k the capacitor in front of it finds its rest a hundred times sooner, and nothing else changes
R R15 l m 100;  C C10 m out 10u;  R R16 out 0 10k;  OUT out;
)")
        .circuit (R"(
V VA va 0 8.8;  IN in;  R R21 in a 100k;  C C16 a b 1u;  Q Q5 c b e MPSA13;  R R20 c b 10M;  R R19 va c 10k;  R R18 e 0 1k;
C C17 c d 1u;  P BOOST f out d 100k B;  R R23 f 0 4.7k;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addSolanoDrive (Registry& r)
{
    Pedal ("drive.solano", "Solano Drive", "EarthQuaker Devices Westwood",
           "Both op-amp stages solved from the values of a published trace: two silicon diodes each way in the feedback of the first, and an active bass and treble control behind it "
           "whose two coils are made with one transistor each: 80 Hz and 1.7 kHz.")
        .knob ("level", "Level", 5, { "LEVEL" })
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.7;  V VB vb 0 4.35;  IN in;  R R2 in a1 1k;  C C2 a1 a 100n;  R R3 a vb 470k;
# clipper
U IC1A a b c OPA2134 7.7 1;  D D3 c x 1N4148;  D D1 x b 1N4148;  D D2 b y 1N4148;  D D4 y c 1N4148;  C C4 b c 100p;
R R5 b b1 4.7k;  P DRIVE b1 c c 1M A;  C C3 b b2 220n;  R R4 b2 vb 4.7k;
# bass and treble
R R6 c d1 1k;  C C5 d1 d 10u;  R R8 d e 150k;  R R10 e vb 1M;  U IC1B e f g OPA2134 7.7 1;  R R12 f g 150k;  C C8 f g 100p;
P BASS e bw f 100k B;  C C6 bw h 100n;  R R9 h i 6.2k;  R R7 i vb 6.2k;  QL Q1 va h j 2N5089;  C C7 i j 1u;  R R11 j 0 33k;
P TREBLE e tw f 100k B;  C C9 tw k 4.7n;  R R15 k l 6.2k;  R R13 l vb 6.2k;  QL Q2 va k m 2N5089;  C C11 l m 47n;  R R16 m 0 33k;
# level
R R14 g n1 1k;  C C10 n1 n 1u;  P LEVEL 0 out n 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addZephyrDrive (Registry& r)
{
    Pedal ("drive.zephyr", "Zephyr Drive", "Voodoo Lab Sparkle Drive",
           "Two ways side by side, solved from the values of a layout that others have built: an overdrive of the Tube Screamer kind with a wider reach of its tone control, and a clean one. "
           "Clean fades from one to the other with two tracks on one shaft, and the clean way is seven times louder in the sum, as on the original.")
        .knob ("gain", "Gain", 5, { "GAIN" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("clean", "Clean", 3, { "CLEAN_A", "CLEAN_B" })
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a1 100n;  R R1 a1 a 1k;  R R2 a vb 499k;  QL Q1 va a b MPSA18;  R R3 b 0 10k;  C C2 b c 220n;
# the clean way begins here
P CLEAN_A vb cw c 100k B;
# overdrive
U IC1A c d e JRC4558 8 1;  C C3 d e 47p;  D D1 d e 1N4148;  D D2 e d 1N4148;  R R4 e f 49.9k;  P GAIN f d d 500k A;  C C4 d g 47n;  R R5 g 0 4.7k;
R R6 e h 1k;  C C5 h 0 220n;  R R7 h vb 10k;  U IC1B h i j JRC4558 8 1;  R R8 i j 3.01k;  P TONE h tw i 20k B;  C C6 tw t1 100n;  R R9 t1 0 475;
# the sum
P CLEAN_B j bw vb 100k B;  R R10 bw k 100k;  U IC2B cw l l NE5532 8 1;  R R11 l k 13.3k;  U IC2A vb k m NE5532 8 1;
R R12 k n 1k;  P VOLUME n m m 100k B;  R R13 m o 156;  C C7 o out 2.2u;  R R14 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addCierzoDrive (Registry& r)
{
    Pedal ("drive.cierzo", "Cierzo Drive", "Carl Martin PlexiTone",
           "Solved from the values of a published trace of its crunch side; the high-gain side is the same stage with ten times the resistance, as the trace says. "
           "Two red LEDs in a row each way clip at 3.4 V, five times later than silicon diodes, on a supply of 9 V to both sides. Tone is a treble cut inside the next stage. "
           "How the boost control is wired is an assumption: it stands in the feedback of the output stage, with 22 k before it.")
        .knob ("crunch", "Crunch", 5, { "CRUNCH" })
        .knob ("high-gain", "High Gain", 5, { "HIGH" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("volume", "Volume", 5, { "VOL" })
        .knob ("boost", "Boost", 3, { "BOOST" })
        .choice ("channel", "Channel", 0, { { "crunch", "Crunch" }, { "high", "High Gain" } })
        .choice ("boost-on", "Boost On", 0, { { "off", "Off" }, { "on", "On" } }, "boosted")
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.8;  V VM vm 0 -8.8;  IN in;  C C1 in a 47n;  R R1 a 0 1M;  U IC1B a b b LF347 7.3 -7.3;  C C4 b c 33n;  R R6 c 0 47k;
U IC1A c d e LF347 7.3 -7.3;  C C5 d e 330p;  R R8 d d1 47;  C C6 d1 0 2.2u;  R R7 d d2 2k;
[channel=crunch] P CRUNCH d2 e e 100k B;  [channel=high] P HIGH d2 e e 1M A;
D D1 d x LEDRED;  D D2 x e LEDRED;  D D3 e y LEDRED;  D D4 y d LEDRED;
R R9 e f1 4.7k;  C C7 f1 f 470n;  U IC1D 0 f g LF347 7.3 -7.3;  R R10 f g 22k;  P TONE f f2 f2 5k B;  C C8 f2 g 68n;
P VOL 0 vw g 5k A;  R R11 vw h1 22k;  C C9 h1 h 470n;  U IC1C 0 h i LF347 7.3 -7.3;  C C10 h i 330p;  R R12 h h2 22k;
[boosted=off] R R13 h2 i 1;  [boosted=on] P BOOST h2 i i 500k A;
R R14 i o 100;  C C11 o out 2.2u;  R R15 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addKonaDistortion (Registry& r)
{
    Pedal ("drive.kona", "Kona Distortion", "MXR Custom Badass '78 Distortion",
           "Solved from the values of a layout that others have built and corrected: a stage with one Darlington transistor lifts the signal by 30 dB before the op-amp gets it, and both can clip. "
           "Behind them two silicon diodes stand in a row with two LEDs. Crunch leaves it at that, which is louder and more open; without it a second pair shortens the LEDs. "
           "The size of the output capacitor differs between the sources, the larger one is used.")
        .knob ("output", "Output", 5, { "OUTPUT" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("distortion", "Distortion", 5, { "DIST" })
        .choice ("crunch", "Crunch", 0, { { "off", "Off" }, { "on", "On" } })
        .oversampling (8)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 10k;  C C1 a1 a 47n;  R R2 a 0 2.2M;  R R3 a vr 1.8M;  R R4 vr va 100k;  C C2 vr 0 47u;
QB Q1 va a b MPSA14;  R R5 b 0 22k;
# one Darlington
C C3 b c 47n;  Q Q2 d c e MPSA14;  R R6 e 0 22;  R R7 c 0 100k;  R R8 c d 470k;  C C4 c d 100p;  R R9 va d 10k;  C C5 d f 38n;  R R10 f g 47k;  R R11 g vb 100k;
U IC1B g h h TLC2262 9 0;
# op-amp
U IC1A h i j TLC2262 9 0;  C C6 i j 100p;  P DIST j i k 100k C;  R R12 k k1 4.7k;  C C7 k1 0 890n;
# diodes and LEDs
R R13 j l1 2.2k;  C C8 l1 l 1u;  D D1 m l 1N4148;  D D2 l m 1N4148;  D D3 m 0 LEDRED;  D D4 0 m LEDRED;
[crunch=off] R R14 m n 470;  [crunch=off] D D5 n 0 1N4148;  [crunch=off] D D6 0 n 1N4148;  C C9 l 0 72n;
# tone and output
R R15 l t1 6.8k;  C C10 t1 0 100n;  C C11 l p 2.2u;  R R16 p t3 2.2k;  R R17 t3 0 6.8k;  P TONE t1 tw t3 10k B;  P OUTPUT 0 ow tw 100k B;
R R18 ow q1 10k;  C C12 q1 q 47n;  R R19 q vb 1M;  QB Q3 va q r MPSA14;  R R20 r 0 10k;  R R21 r s 1k;  C C13 s out 1u;  R R22 out 0 100k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
