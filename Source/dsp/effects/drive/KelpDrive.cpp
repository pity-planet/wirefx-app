// The same maker's discrete op-amps as in DiscreteDrives.cpp, at higher gain, coupled
// directly and with two LEDs, beside a clean path for the lows.
#include "Pedal.h"

namespace mr::drive
{
void addKelpDrive (Registry& r)
{
    Pedal ("drive.kelp", "Kelp Bass Drive", "BOSS ODB-3 Bass OverDrive",
           "Every stage solved from the values of a drawing made from a unit, which has mistakes. Low and High are connected as reviewers corrected them, the parts of the bass gyrator are put in order, "
           "and one capacitor of the mid scoop is 0.22 uF instead of the 22 uF drawn, because only that puts the dip where players hear it. Supply voltage and JFET type follow the maker's related pedals. "
           "The original is quieter than bypass even at full Level: 10 dB are added after the circuit. The output buffer is taken as linear.")
        .knob ("gain", "Gain", 4, { "GAIN_A", "GAIN_B" })
        .knob ("balance", "Balance", 5, { "BALANCE" })
        .knob ("low", "Low", 5, { "LOW" })
        .knob ("high", "High", 5, { "HIGH" })
        .knob ("level", "Level", 10, { "LEVEL" })
        .trimDb (10.0)
        .oversampling (4)
        .fineSteps (0.02, 12)
        .circuit (R"(
V VA va 0 8.4;  V VB vb 0 4.2;  IN in;  R RA1 in a1 10k;  C CA1 a1 a 47n;  R RA2 a vb 1M;
# source follower
JB QA1 va a b 2SK184GR;  R RA3 b 0 10k;  C CA2 b c 100n;  R RA4 c vb 1M;  R QSW c d 100;  R RA5 d vb 1M;  C CA3 d e 100n;
R R43 e vb 100k;
# clean path
U ICA e f g M5218 8 1;  C CB1 f g 10p;  P GAIN_A f fw g 250k B;  R RB1 fw g 47k;
# first discrete op-amp
JB QC1 h e i 2SK184GR;  R RC1 va h 2.2k;  JB QC2 va j i 2SK184GR;  R RC2 i 0 4.7k;  Q QC3 k h va 2SA1049;  R RC3 k 0 2.2k;
C CC1 j k 330p;  R RC4 k k1 2.2k;  P GAIN_B k1 j j 250k B;  R RC5 j j1 1.5k;  C CC2 j1 0 10u;
# second one, with LEDs in its loop; the first gate conducts when stage one hits the supply
J QD1 l k m 2SK184GR;  R RD1 va l 2.2k;  JB QD2 va n m 2SK184GR;  R RD2 m 0 4.7k;  Q QD3 o l va 2SA1049;  R RD3 o 0 2.2k;
C CD1 n o 330p;  R RD4 n o 100k;  D LED1 o n LEDRED;  D LED2 n o LEDRED;  R RD5 n n1 1.8k;  C CD2 n1 0 100n;
# divider and mid scoop
R RE1 o p1 1.5k;  R RE2 p1 0 820;  R RE3 p1 p2 3.3k;  C CE1 p2 p3 2.2u;  C CE2 p3 od 33n;  R RE4 p3 p4 4.7k;
C CE3 p4 0 220n;  R RE5 p4 od 4.7k;
# balance
P BALANCE g m1 od 250k B;  R RF1 m1 od 47k;  R RF2 m1 m2 10k;  C CF1 m2 q 1u;  R RF3 q vb 100k;
# equaliser
U ICB q r s M5218 8 1;  C CG1 r s 47p;  R RG1 r s 22k;  P HIGH q tw r 25k B;  R RG2 tw t1 2.2k;  C CG2 t1 0 15n;
P LOW q lw r 25k B;  C CG3 lw u 150n;  R RG3 u ue 3.3k;  C CG4 u ub 47n;  R RG4 ub vb 100k;  QB QG1 va ub ue 2SC2459;
R RG5 ue 0 10k;
# level and output buffer
C CH1 s v 1u;  P LEVEL 0 x v 50k A;  R RH1 v x 10k;  C CH2 x y 1u;  R RH2 y vb 1M;  R QSW2 y z 100;  R RH3 z vb 1M;
C CH3 z aa 1u;  R RH4 aa vb 100k;  QL QH1 va aa bb 2SC2459;  R RH5 bb 0 10k;  C CH4 bb cc 1u;  R RH6 cc 0 100k;
R RH7 cc out 1k;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
