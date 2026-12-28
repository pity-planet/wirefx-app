// Two relatives of the Tube Screamer whose makers say what the controls do but not how. The
// frame is the known circuit; what stands in it for the unknown parts is ours, and marked.
#include "Pedal.h"

namespace mr::drive
{
void addBulrushDrive (Registry& r)
{
    Pedal ("drive.bulrush", "Bulrush Drive", "Way Huge Green Rhino MkII",
           "The circuit it comes from is known, its own values are not: the frame is that of the Tube Screamer with the op-amp and the gain resistor builders name. The rest follows what is published: "
           "100Hz lifts or cuts the bass by 12 dB behind the diodes, Curve takes up to 6 dB off above 1 kHz in front of them. How the maker does either is not known; the parts for it are ours. The output buffer is taken as linear.")
        .knob ("volume", "Volume", 6, { "VOLUME" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("drive", "Drive", 1.5, { "DRIVE" })
        .knob ("curve", "Curve", 3, { "CURVE" })
        .knob ("low", "100Hz", 5, { "LOW" })
        .behavioural()
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 1k;  C C1 a1 a 47n;  R R2 a vb 1M;
QB Q1 va a b 2N5089;  R R3 b 0 10k;  C C2 b c1 1u;
# curve (ours), then the clipper
R R4 c1 c 10k;  P CURVE d1 d1 c 500k C;  R R5 d1 d2 10k;  C C3 d2 vb 8.2n;  R R6 c vb 220k;
U IC1A c d e LF353 7.6 1.4;  C C4 d e 51p;  R R21 d d3 3.3k;  C C5 d3 vb 100n;  R R7 d f 51k;  P DRIVE f e e 500k A;
D D1 d e 1N914;  D D2 e d 1N914;
# tone
R R8 e i 1k;  C C6 i 0 220n;  R R9 i vb 10k;  P TONE i w m 25k B;  C C7 w w1 220n;  R R10 w1 0 220;  U IC1B i m n LF353 7.6 1.4;  R R11 m n 1k;
# 100 Hz, with a transistor for a coil (ours)
R R12 n p 22k;  P LOW p x q 100k B;  R R13 x x1 6.2k;  C C8 x1 y 470n;  R R14 y z 1k;  C C9 y k 56n;  R R15 k vb 100k;  QB Q2 va k z 2N5089;  R R16 z 0 10k;
U IC2A p q r LF353 7.6 1.4;  R R17 q r 22k;  C C10 q r 47p;
# volume and output buffer
C C11 r s 1u;  P VOLUME vb t s 100k A;  C C12 t t1 100n;  R R18 t1 vb 510k;  QL Q3 va t1 u 2N5089;  R R19 u 0 10k;
R R20 u u1 100;  C C13 u1 out 10u;  R RL out 0 100k;  OUT out;
)")
        .addTo (r);
}

void addSprigDrive (Registry& r)
{
    Pedal ("drive.sprig", "Sprig Drive", "Mad Professor Little Green Wonder",
           "Body instead of a tone control: it moves the point below which the clipper has no gain, from full bass on the left to a lean, bright sound on the right. No schematic is published. "
           "The model follows what the maker states, an input of 500 k, 3 V at most at the output and highs that end at 10 kHz, around the clipper of the family it belongs to; the values are ours.")
        .knob ("volume", "Volume", 2.1, { "VOLUME" })
        .knob ("body", "Body", 4, { "BODY" })
        .knob ("drive", "Drive", 1.5, { "DRIVE" })
        .behavioural()
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a 22n;  R R1 a vb 500k;
# clipper; Body fades out the large capacitor beside the small one
U IC1A a b c JRC4558 8 1;  C C2 b c 100p;  R R2 b b1 4.7k;  C C3 b1 vb 33n;  P BODY g b1 b1 100k A;  C C4 g vb 1u;
R R3 b f 22k;  P DRIVE f c c 500k A;  D D1 b c 1N4148;  D D2 c b 1N4148;
# highs end at 10 kHz; a gain that takes 0.6 V to 3 V
R R4 c h 10k;  C C5 h 0 1.5n;  U IC1B h i j JRC4558 8 1;  R R5 i vb 4.7k;  R R6 i j 18k;
C C6 j k 1u;  P VOLUME 0 out k 50k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
