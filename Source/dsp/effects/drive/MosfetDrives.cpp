// MOSFET stages that bias themselves from their own drain, with the source resistor as
// the gain control. No diodes and no op-amps. The boost side of the original is one
// stage, the drive side three of them.
#include "Pedal.h"

namespace mr::drive
{
void addCliffDrive (Registry& r)
{
    Pedal ("drive.cliff", "Cliff Drive", "Z.Vex Box of Rock (drive side)",
           "All three MOSFET stages and the filters solved from component values. Gain and Sub are extra switches of the board this follows: the source resistor of the last stage and the coupling behind it. "
           "Which of their positions equals the original is not stated; the middle ones are our reading. "
           "The zeners that protect the gates do not conduct at normal levels and are left out.")
        .knob ("drive", "Drive", 6, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 4.1, { "LEVEL" })
        .choice ("gain", "Gain", 1, { { "low", "Low" }, { "mid", "Middle" }, { "high", "High" } })
        .choice ("sub", "Sub", 1, { { "tight", "Tight" }, { "mid", "Middle" }, { "full", "Full" } })
        .oversampling (4)
        .fineSteps (0.03)
        .circuit (R"(
V VA va 0 9;  IN in;
# first stage; Drive is its source resistor
C C1 in a 100n;  R R1 a 0 1M;  R R2 a d1 1M;  M Q1 d1 a s1 BS170;  R R3 va d1 5.1k;  P DRIVE 0 0 s1 5k C;
C C2 d1 e 22n;  R R4 e g2 470k;  C C3 e g2 470p;
# second and third
R R5 g2 0 1M;  R R6 g2 d2 1M;  M Q2 d2 g2 s2 BS170;  R R8 va d2 5.1k;  R R7 s2 0 180;  C C4 d2 g3 22n;
R R9 g3 0 1M;  R R10 g3 d3 1M;  M Q3 d3 g3 s3 BS170;  R R11 va d3 5.1k;  R R12 s3 0 330;  [gain=mid] R R13 s3 0 390;
[gain=high] R SWG s3 0 1;
# coupling, tone blend, low-pass, level
C C5 d3 f 56n;  [sub=mid] C C6 d3 f 47n;  [sub=full] C C7 d3 f 820n;  R R14 f h 47k;  C C10 h 0 22n;  C C11 f i 100n;
R R15 i 0 82k;  P TONE h w i 100k B;  R R16 w j 10k;  C C12 j 0 2n;  R R17 j k 10k;  C C13 k 0 2n;
P LEVEL 0 out k 100k B;  OUT out;
)")
        .addTo (r);
}

void addRidgeBoost (Registry& r)
{
    Pedal ("drive.ridge", "Ridge Boost", "Z.Vex Super Hard On; the boost side of the Box of Rock",
           "The stage is solved from component values. Boost changes gain and bias together. The crackle that the original makes while the knob turns is absent, because our knobs glide. "
           "Level is not on the original and works after the circuit.")
        .knob ("boost", "Boost", 4, { "BOOST" })
        .levelDb (-7.5, -36, 12)
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  IN in;  R R18 in 0 1M;  C C14 in g 100n;  R R19 g 0 1M;  R R20 g d 1M;  M Q4 d g s BS170;
R R21 va d 5.1k;  P BOOST 0 0 s 5k C;  C C16 d out 11u;  R R22 out 0 47k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
