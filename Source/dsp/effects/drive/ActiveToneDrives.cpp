// Overdrives with a clipper in the loop of an op-amp and a real tone section behind it: bass
// and treble around another op-amp, three passive controls, or a coil made of a transistor.
#include "Pedal.h"

namespace mr::drive
{
void addBrambleDrive (Registry& r)
{
    Pedal ("drive.bramble", "Bramble Drive", "Xotic BB Preamp",
           "Four op-amp stages and both buffers solved from the trace of the version 1.5: diodes in the loop of the first, a fixed treble cut, a stage that makes up for it, and bass and treble around the last. "
           "Volume turns two tracks at once, as in the original: the gain in front of the tone controls and the level behind them. The older version, also sold with a player's name, has one diode each way instead of two. "
           "The output buffer is taken as linear.")
        .knob ("volume", "Volume", 2.5, { "VOL_A", "VOL_B" })
        .knob ("gain", "Gain", 1.25, { "GAIN" })
        .knob ("treble", "Treble", 6, { "TREBLE" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .choice ("clip", "Version", 0, { { "new", "1.5" }, { "old", "AT" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.8;  V VB vb 0 4.4;  IN in;  R R1 in a1 1k;  C C1 a1 a 22n;  R R2 a vb 470k;
QB Q1 va a b 2SC1815BL;  R R3 b 0 10k;  C C2 b c 1u;  R R4 c vb 10k;
# clipper
U IC1A c d e JRC4558 7.8 1;  C C3 d e 47p;  C C4 d d1 47n;  R R6 d1 vb 4.7k;  R R5 d f 10k;  P GAIN e f f 1M B;
[clip=new] D D4 d g 1N4148;  [clip=new] D D5 g e 1N4148;  [clip=new] D D2 e h 1N4148;  [clip=new] D D3 h d 1N4148;
[clip=old] D D5A d e 1N4148;  [clip=old] D D2A e d 1N4148;
# fixed tone stage
R R7 e i 1k;  C C5 i 0 220n;  R R8 i vb 10k;  R R9 i j 1k;  C C6 j k 220n;  R R11 k 0 220;  R R10 j m 18k;
U IC1B i m n JRC4558 7.8 1;  R R12 m n 1k;
# gain with one half of Volume
C C8 n p 1u;  R R13 p q 1k;  R R14 q r 47k;  P VOL_B q q r 100k B;  C C9 r s 100n;  R R15 s t 10k;
U IC2A vb t u JRC4558 7.8 1;  C C10 t u 150p;  R R16 t u 47k;
# bass and treble
R R17 u j1 4.7k;  P BASS k1 l1 j1 50k B;  C C11 j1 l1 33n;  C C12 k1 l1 33n;  R R18 k1 o 4.7k;  R R19 l1 m1 33k;
C C13 u p1 4.7n;  P TREBLE q1 n1 p1 50k B;  C C14 q1 o 4.7n;  R R20 n1 m1 10k;  U IC2B vb m1 o JRC4558 7.8 1;
# the other half and the output buffer
C C15 o x 1u;  P VOL_A vb y x 100k B;  C C16 y z 100n;  R R21 z vb 470k;  QL Q2 va z w 2SC1815BL;  R R22 w 0 10k;
C C18 w w1 11u;  R R23 w1 out 470;  R R24 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addSumacDrive (Registry& r)
{
    Pedal ("drive.sumac", "Sumac Drive", "Xotic AC Booster",
           "The clipper is an inverting stage, so its gain goes on falling when the diodes conduct: it cleans up and compresses more than one that keeps the dry signal. Then a treble cut at 1.6 kHz, and bass and treble around the second op-amp. "
           "Solved from a trace of the present version; a diode between the two chains that never carries anything is left out, and the output buffer is taken as linear.")
        .knob ("volume", "Volume", 2.1, { "VOLUME" })
        .knob ("gain", "Gain", 1.5, { "GAIN" })
        .knob ("treble", "Treble", 6, { "TREBLE" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.8;  V VC vc 0 5.8;  V VB vb 0 4.42;  IN in;  R R1 in a1 10k;  C C1 a1 a 22n;  R R2 a vc 1M;
QB Q1 va a b 2SC1815BL;  R R3 b 0 10k;  C C2 b c 47n;  R R4 c d 10k;
# clipper
U IC1A vb d e JRC4558 7.8 1;  C C3 d e 150p;  R R5 d f 47k;  P GAIN e f f 1M B;
D D6 d g 1N4148;  D D7 g e 1N4148;  D D3 e h 1N4148;  D D2 h d 1N4148;
# treble cut, then bass and treble
R R6 e i 1k;  C C4 i 0 100n;  R R7 i j 4.7k;  P BASS k l j 50k B;  C C5 j l 33n;  C C6 k l 33n;  R R8 k o 4.7k;  R R9 l m 33k;
C C7 i p 4.7n;  P TREBLE q n p 50k B;  C C8 q o 4.7n;  R R10 n m 10k;  U IC1B vb m o JRC4558 7.8 1;
# volume and output buffer
C C9 o r 1u;  P VOLUME vb s r 100k B;  C C10 s t 100n;  R R11 t vb 470k;  QL Q2 va t u 2SC1815BL;  R R12 u 0 10k;
C C11 u u1 10u;  R R13 u1 out 470;  R R14 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addTamariskBoost (Registry& r)
{
    Pedal ("drive.tamarisk", "Tamarisk Boost", "Xotic RC Booster",
           "A clean boost with bass and treble: gain of 7 to 23 dB, coupling capacitors large enough for the lowest string, no treble cut, and three diodes each way that only the hardest strokes reach. "
           "Solved from a trace of the present version. The output buffer is taken as linear.")
        .knob ("volume", "Volume", 2, { "VOLUME" })
        .knob ("gain", "Gain", 3.75, { "GAIN" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.8;  V VC vc 0 5.8;  V VB vb 0 4.42;  IN in;  R R1 in a1 10k;  C C1 a1 a 1u;  R R2 a vc 1M;
QB Q1 va a b 2SC1815BL;  R R3 b 0 10k;  C C2 b c 1u;  R R4 c d 22k;
# clipper
U IC1A vb d e JRC4558 7.8 1;  C C3 d e 150p;  R R5 d f 47k;  P GAIN e f f 250k B;
D D6 d g 1N4148;  D D7 g g1 1N4148;  D D8 g1 e 1N4148;  D D4 e h1 1N4148;  D D3 h1 h 1N4148;  D D2 h d 1N4148;
# bass and treble
R R7 e j 4.7k;  P BASS k l j 50k B;  C C5 j l 33n;  C C6 k l 33n;  R R8 k o 4.7k;  R R9 l m 33k;
C C7 e p 4.7n;  P TREBLE q n p 50k B;  C C8 q o 4.7n;  R R10 n m 10k;  U IC1B vb m o JRC4558 7.8 1;
# volume and output buffer
C C9 o r 1u;  P VOLUME vb s r 100k B;  C C10 s t 100n;  R R11 t vb 470k;  QL Q2 va t u 2SC1815BL;  R R12 u 0 10k;
C C11 u u1 10u;  R R13 u1 out 470;  R R14 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addVerbenaDrive (Registry& r)
{
    Pedal ("drive.verbena", "Verbena Drive", "Ibanez MT10 Mostortion",
           "The MOSFETs are inside the op-amp, whose output reaches both ends of the supply; by its values it is the pairs of diodes in the loop that clip, not the MOSFETs. Behind them stand bass, middle and treble without a chip of their own, and a second stage that makes up for what they take. "
           "Solved from a published trace. The output buffer is taken as linear.")
        .knob ("distortion", "Distortion", 1.9, { "DISTORTION" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("middle", "Middle", 6, { "MIDDLE" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("level", "Level", 1.5, { "LEVEL" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.8;  V VB vb 0 4.4;  V VC vc 0 6.2;  IN in;  C C1 in a1 22n;  R R1 a1 a 1k;  R R2 a vc 510k;
QB Q1 va a b 2SC1815BL;  R R5 b 0 10k;  C C3 b c1 1u;  R R6 c1 c 220;  R R7 c vb 1M;
# clipper
U IC1A c d e CA3260 8.75 0.05;  C C4 d e 51p;  R R8 d d1 2.7k;  C C5 d1 vb 220n;  P DISTORTION d e e 500k A;
D D4 d g 1N4148;  D D5 g e 1N4148;  D D2 e h 1N4148;  D D3 h d 1N4148;
# tone controls
R R9 e f 47k;  C C6 f k 68n;  P MIDDLE k vb vb 50k A;  C C8 k vb 15n;  C C7 f l 33n;  R R10 l l1 10k;  P BASS l1 vb vb 250k A;
C C9 e t 330p;  P TREBLE l w t 250k A;  R R11 w vb 1M;
# second stage
U IC1B w m n CA3260 8.75 0.05;  R R12 m m1 10k;  C C10 m1 vb 1u;  C C11 m n 1n;  R R13 m n 47k;
# level and output buffer
C C12 n p 1u;  R R14 p q 1k;  P LEVEL vb s q 100k B;  C C13 s x 100n;  R R15 x vb 510k;  QL Q2 va x u 2SC1815BL;  R R16 u 0 10k;
R R17 u u1 470;  C C14 u1 out 1u;  R R18 out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addCatkinDrive (Registry& r)
{
    Pedal ("drive.catkin", "Catkin Drive", "DigiTech Bad Monkey",
           "A clipper with two diodes that starts at 720 Hz, then High and Low one after the other: High moves a shunt between the inputs of an op-amp, Low does the same with a coil made of a transistor, tuned to 107 Hz. Both add as well as cut. "
           "Solved from a published rebuild; two small capacitors were read from a relative by those who traced it. The output buffer is taken as linear.")
        .knob ("level", "Level", 6.4, { "LEVEL" })
        .knob ("low", "Low", 5, { "LOW" })
        .knob ("high", "High", 5, { "HIGH" })
        .knob ("gain", "Gain", 1.5, { "GAIN" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.7;  V VB vb 0 4.35;  IN in;  R R2 in a1 1k;  C C1 a1 0 120p;  C C2 a1 a 47n;  R R3 a vb 1M;
JB Q1 va a b J201;  R R4 b 0 10k;  C C4 b c 470n;  R R7 c vb 100k;
# clipper
U IC1A c d e JRC4558 7.7 1;  C C5 d e 220p;  R R5 d d1 1k;  C C3 d1 vb 220n;  R R6 d f 10k;  P GAIN f e e 100k B;
D D1 e d 1N4148;  D D2 d e 1N4148;
# high
R R9 e i 5k;  C C7 i 0 47n;  R R10 i vb 100k;  P HIGH i w m 100k B;  C C6 w w1 47n;  R R8 w1 0 1k;
U IC1B i m n JRC4558 7.7 1;  R R11 m n 5k;
# low, with a transistor for a coil
R R13 n p 22k;  P LOW p x q 100k B;  C C9 x y 470n;  R R14 y z 1k;  C C8 y k 47n;  R R15 k vb 100k;  QB Q2 va k z 2N3904;  R R12 z 0 10k;
U IC2B p q r JRC4558 7.7 1;  R R16 q r 22k;  C C10 q r 47p;
# level and output buffer
C C11 r s 10u;  P LEVEL 0 t s 100k A;  C C12 t u1 1u;  R R17 u1 vb 100k;  QL Q3 va u1 u2 2N3904;  R R18 u2 0 10k;
C C13 u2 u3 10u;  R R19 u3 0 100k;  R R20 u3 out 100;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
