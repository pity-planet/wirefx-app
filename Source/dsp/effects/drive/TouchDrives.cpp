// Overdrives of small makers with the diodes in the loop of the first op-amp, built to answer
// the hand. What sets them apart: what is in the leg of that loop, how many diodes there are
// each way, what supply is left, and what the second op-amp does.
#include "Pedal.h"

namespace mr::drive
{
void addLarkspurDrive (Registry& r)
{
    Pedal ("drive.larkspur", "Larkspur Drive", "Fulltone Full-Drive 2 MOSFET",
           "Clipper, tone stage and buffers solved from published values. Boost is a second gain control in the same loop that its own footswitch adds to Drive. Comp-Cut takes the diodes out and leaves the op-amp to clip; "
           "FM leads the output of the tone stage back into the loop, which flattens the hump in the middle. The two sets of diodes are uneven: one more of them one way than the other. "
           "The capacitor that sets the bass was changed over the years, 47 to 100 nF; 68 nF is used. The MOSFETs conduct through their body diodes. The output buffer is taken as linear.")
        .knob ("volume", "Volume", 2.4, { "VOLUME" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("drive", "Overdrive", 1.5, { "DRIVE" })
        .knob ("boost", "Boost", 4, { "BOOST" })
        .choice ("boost-on", "Boost On", 0, { { "off", "Off" }, { "on", "On" } }, "lift")
        .choice ("mode", "Mode", 0, { { "vintage", "Vintage" }, { "fm", "Flat Mids" }, { "cut", "Comp-Cut" } })
        .choice ("clip", "Clipping", 1, { { "standard", "Standard" }, { "mosfet", "MOSFET" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C2 in a1 22n;  R R2 a1 a 1k;  R R3 a vb 1M;
QB Q1 va a b 2SC1815BL;  R R4 b 0 10k;  C C3 b c 1u;  R R5 c vb 10k;
# clipper
U IC1A c d e JRC4558 8 1;  C C4 d e 51p;  C C5 d d1 68n;  R R7 d1 vb 4.7k;  R R6 d f 22k;
[lift=on] P BOOST f g g 1M B;  R R8 g h 22k;  [lift=off] R SWB f h 1;  P DRIVE h e e 500k B;
[mode=vintage] R SWV d dc 1;  [mode=fm] R SWF d dc 1;
[clip=standard] D D1 dc p 1N4007;  [clip=standard] D D2 p e 1N34A;  [clip=standard] D D3 e dc 1N4007;
[clip=mosfet] D D4 dc q 1N4007;  [clip=mosfet] D Q2 q e 2N7000BODY;  [clip=mosfet] D Q3 e dc 2N7000BODY;
[mode=fm] C C9 h k 10n;  [mode=fm] R MID k n 150k;
# tone
R R9 e i 1k;  C C7 i 0 220n;  R R10 i vb 10k;  P TONE i w m 25k B;  C C8 w w1 220n;  R R11 w1 0 220;
U IC1B i m n JRC4558 8 1;  R R12 m n 1k;
# volume and output buffer
C C10 n s 1u;  R R13 s s1 1k;  P VOLUME vb t s1 100k B;  C C11 t t1 100n;  R R14 t1 vb 510k;  QL Q4 va t1 u 2SC1815BL;  R R15 u 0 10k;
R R16 u u1 100;  C C12 u1 out 1u;  R R17 out 0 82k;  OUT out;
)")
        .addTo (r);
}

void addTeaselDrive (Registry& r)
{
    Pedal ("drive.teasel", "Teasel Drive", "Greer Amps Lightspeed",
           "Three diodes one way and two the other in the loop of a fast op-amp, with two corners of bass in its leg, then a stage that doubles it. Little gain and room to move: it stays open where others squeeze. "
           "Freq takes highs off behind everything. Solved from a published trace.")
        .knob ("loudness", "Loudness", 4.4, { "LOUDNESS" })
        .knob ("drive", "Drive", 3.75, { "DRIVE" })
        .knob ("freq", "Freq", 7, { "FREQ" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.8;  V VB vb 0 4.78;  IN in;  C C1 in a 47n;  R R2 a vb 430k;
# clipper
U IC1A a b c OPA2134 7.8 1;  C C7 b c 100p;  R R9 b f 5.6k;  P DRIVE c f f 500k A;
D D6 b x 1N914;  D D5 x y 1N914;  D D2 y c 1N914;  D D3 c z 1N914;  D D4 z b 1N914;
R R11 b g 3.3k;  C C6 g vb 47n;  R R12 g g1 12k;  C C5 g1 vb 470n;
# second stage
R R10 c h 5.6k;  C C9 h 0 10n;  U IC1B h i j OPA2134 7.8 1;  R R4 i j 4.7k;  R R3 i vb 3.9k;
# freq and loudness
C C2 j k 1u;  R R5 k l 3.3k;  P FREQ m l l 10k A;  C C8 m vb 220n;  P LOUDNESS 0 out l 100k A;  OUT out;
)")
        .addTo (r);
}

void addMimosaDrive (Registry& r)
{
    Pedal ("drive.mimosa", "Mimosa Drive", "Vemuram Jan Ray",
           "Two pairs of diodes in the loop, Bass in front of them and Treble behind. A close relative of the Timmy: another op-amp, another leg, which the trimmer on its side changes, and controls that add to the right. "
           "Trim sets how much gain there is at all: to the right less, and cleaner. Solved from a published analysis.")
        .knob ("volume", "Volume", 1.1, { "VOLUME" })
        .knob ("gain", "Gain", 1.9, { "GAIN" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("treble", "Treble", 6, { "TREBLE" })
        .knob ("trim", "Trim", 5, { "TRIM" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.2;  V VB vb 0 4.1;  IN in;  C C1 in a 47n;  C C3 a 0 22p;  R R2 a vb 1M;
# clipper
U IC1A a b c JRC4558 7.2 1;  C C2 b c 47p;  R R5 b f 3.3k;  P GAIN f c c 500k B;
D D1 b x 1N4148;  D D2 x c 1N4148;  D D4 c y 1N4148;  D D3 y b 1N4148;
R R4 b g 9.1k;  R R3 g h 680;  P TRIM h b b 10k B;  C C4 g vb 47n;  P BASS g1 g1 g 50k B;  C C5 g1 vb 1u;
# treble and second stage
P TREBLE c c k 10k B;  R R6 k l 1.2k;  C C6 l 0 47n;  U IC1B l m n JRC4558 7.2 1;  R R7 m vb 3.3k;  R R8 m n 3.3k;  C C7 m n 150p;
C C8 n o 1u;  P VOLUME 0 out o 10k B;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addYuccaDrive (Registry& r)
{
    Pedal ("drive.yucca", "Yucca Drive", "Lovepedal Eternity",
           "Clipper and tone stage with no buffer before or behind them, on what a small resistor leaves of the battery: 7 V. One diode one way, two the other, and more bass than usual in front of them. "
           "Solved from the trace of an early unit; the later Burst has another diode, more Drive and a brighter Glass. The chip had its marking sanded off; the one builders agree on is used.")
        .knob ("volume", "Volume", 5.4, { "VOLUME" })
        .knob ("drive", "Drive", 1.5, { "DRIVE" })
        .knob ("glass", "Glass", 5, { "GLASS" })
        .variant ("version", "Version", 0, { { "eternity", "Eternity" }, { "burst", "Burst" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 7.2;  V VB vb 0 3.6;  IN in;  C C1 in a 47n;  R R2 a vb 1M;
# clipper
U IC1A a b c LM833 6.2 1;  R R3 b b1 1k;  C C2 b1 vb 220n;  R R4 b f 10k;  P DRIVE f c c {100k|500k} B;
{D D3 b c 1N914|D D2 b x 1N914;  D D3 x c 1N914};  D D4 c y 1N914;  D D5 y b 1N914;
# glass
R R5 c h 1k;  C C4 h 0 150n;  P GLASS h w m 5k B;  C C5 w w1 {150n|220n};  R R6 w1 0 {470|330};  U IC1B h m n LM833 6.2 1;  R R7 m n 1k;
C C6 n o 1u;  P VOLUME 0 out o 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addCloverDrive (Registry& r)
{
    Pedal ("drive.clover", "Clover Drive", "Mad Professor Sweet Honey Overdrive",
           "LEDs in the loop, silicon diodes behind it, and a way back from there to the input of the op-amp: the clipped sound takes gain off itself, less of it the further Focus goes to the right, where it gets brighter and breaks up earlier. "
           "A third LED leans the second stage to one side. Solved from a published rebuild; the LEDs are taken as red ones.")
        .knob ("volume", "Volume", 1.9, { "VOLUME" })
        .knob ("drive", "Drive", 1.5, { "DRIVE" })
        .knob ("focus", "Focus", 5, { "FOCUS" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.6;  V VB vb 0 4.3;  IN in;  C C1 in a1 4.7n;  R R3 a1 vb 360k;  R R2 a1 a 6.8k;
# first stage
U IC1A a b c OP275 7.4 1.2;  C C2 b c 100p;  R R4 b f 3k;  P DRIVE f c c 500k A;  D D2 b c LEDRED;  D D3 c b LEDRED;
R R5 b x 1k;  C C3 x 0 220n;  R R6 x y 5.6k;  C C4 y 0 22u;
# diodes to ground, and the ways back
C C5 c d 1u;  R R7 d e 2k;  D D4 e 0 1N4007;  D D5 0 e 1N4007;  C C7 e g 22n;  P FOCUS g h h 50k B;  R R8 h b 15k;
R R9 e i 10k;  C C9 i 0 22n;  C C8 i j 4.7n;  R R10 j b 150k;
# second stage
C C10 i k 22n;  R R11 k vb 1M;  U IC1B k m n OP275 7.4 1.2;  C C11 m n 1n;  R R12 m n 5.6k;  D D6 m n LEDRED;  R R13 m m1 2.7k;  C C14 m1 0 22u;
C C15 n p 1u;  R R14 p q 47k;  C C12 p q 4.7n;  P VOLUME 0 out q 50k B;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
