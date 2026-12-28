// No diodes: two stages in which a second field-effect transistor stands on the first one's shoulders and is its load, moving along
// with the signal, then a third that runs out of supply. A bridge of two filters sets the tone, a third one the middle.
#include "Pedal.h"

namespace mr::drive
{
void addBulwarkDistortion (Registry& r)
{
    Pedal ("drive.bulwark", "Bulwark Distortion", "Wampler Sovereign Distortion",
           "Solved from the values of a published trace of the pedal: five J201, of which two pairs are stages with an active load, a single one behind them that clips against the supply, a blend of a low and a high filter for Tone, Mid Contour with 33 nF to ground, and an op-amp that makes up for it. "
           "Boost puts 1k beside the source resistor of both pairs: more current, more gain and an earlier end. Bright leads past the two low-pass filters of Even. "
           "The original has a trimmer in the drain of the last transistor, set by ear; the trace's 27k stands here and gives 4.1 V with our transistor; builders set theirs to about 4.5 V, and one measured 4.7 V with 27k. J201 differ widely from one to the next, a typical one stands here. 9 or 18 V, as with the original.")
        .knob ("volume", "Volume", 4, { "VOLUME" })
        .knob ("contour", "Mid Contour", 5, { "CONTOUR" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("gain", "Gain", 4.4, { "GAIN" })
        .choice ("voice", "Even / Bright", 0, { { "even", "Even" }, { "bright", "Bright" } })
        .choice ("boost", "Boost", 0, { { "std", "Standard" }, { "on", "Boost" } })
        .variant ("voltage", "Voltage", 0, { { "9", "9 V" }, { "18", "18 V" } })
        .fineSteps (0.1, 4)
        .oversampling (4)
        .circuit (R"(
V VA va 0 {8.8|17.8};  V VB vb 0 {4.4|8.9};  IN in;  R R1 in a 1k;  C C1 a 0 680p;  R R2 a 0 1M;  C C2 a b 47n;  R R3 b 0 1M;
J Q1 d1 b s1 J201;  R R4 s1 0 10k;  C C4 s1 0 1u;  R R7 s1 s2 1k;  R R8 s2 0 1M;  [boost=on] R S1 s2 0 1;
JB Q2 va g2 d1 J201;  R R5 va g2 1M;  R R6 g2 0 1M;  C C3 g2 d1 56n;
C C5 d1 e 22n;  R R9 e f 1M;  C C6 e f 51p;  R R10 f h 220k;  P GAIN g0 w h 500k A;  R R11 g0 0 4.7k;  C C7 h w 220p;
J Q3 d3 w s3 J201;  R R12 s3 0 15k;  R R15 s3 s4 1k;  R R16 s4 0 1M;  [boost=on] R S2 s4 0 1;
JB Q4 va g4 d3 J201;  R R13 va g4 1M;  R R14 g4 0 1M;  C C8 g4 d3 220n;
C C9 d3 k 22n;  R R17 k m 47k;  R R18 m 0 100k;  J Q5 d5 m s5 J201;  R R19 s5 0 2.2k;  R R20 va d5 27k;
# tone
C C10 d5 n 1u;  R R21 n t1 33k;  C C12 t1 0 10n;  P TONE t1 tw t3 100k B;  C C11 n t3 10n;  R R22 t3 0 68k;
# middle
R R23 tw u 10k;  C C13 u 0 4.7n;  C C14 u cx 33n;  P CONTOUR 0 cx cx 50k A;  R R24 u v 10k;  C C15 v 0 3.3n;  [voice=bright] R S3 tw v 1;
R R25 v x 47k;  C C16 x y 1u;  R R26 y vb 1M;  U IC1B y z o JRC4580 {7.8|16.8} 1;  R R27 z o 100k;  C C18 z o 51p;  R R28 z z1 33k;  C C19 z1 0 10u;
C C17 o o1 1u;  P VOLUME 0 out o1 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
