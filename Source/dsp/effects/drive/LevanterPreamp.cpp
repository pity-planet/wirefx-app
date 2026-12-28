// The small brother of the box with the eight switches: three amplifiers, three ways to change them and three places for the microphone.
// The amplifier switch chooses what reaches Drive: the guitar with a dip in its middle, or what a first stage has lifted, through a small
// or a larger capacitor. Two slow op-amps run into their supply one after the other, the second with six times as much gain once it is asked to.
#include "Pedal.h"

namespace mr::drive
{
void addLevanterPreamp (Registry& r)
{
    Pedal ("drive.levanter", "Levanter Preamp", "Tech 21 SansAmp GT2",
           "Solved from a strip-board layout that builders have confirmed, read hole by hole: two TL072 around two TLC2262, all 71 parts of the sound. The maker has published no drawing. "
           "Tweed takes the guitar as it is, with a dip near 700 Hz; British and California take it from a first stage with 15 dB above 150 Hz, through 2.2 and 10 nF. Clean, Hi Gain and Hot-Wired set the second of the two stages that clip, and how much treble goes past the speaker. "
           "Mic is a notch behind the speaker filters: none for Classic, a deep one for Off-Axis, a flatter one for Center. High and Low come after all that, as the manual says. "
           "The op-amps are taken as running from 0 to 9 V, as their data sheet has it, and the TL072 1.3 V less at each end.")
        .knob ("level", "Level", 5, { "LEVEL" })
        .knob ("high", "High", 5, { "HIGH" })
        .knob ("low", "Low", 5, { "LOW" })
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .choice ("mic", "Mic", 0, { { "classic", "Classic" }, { "center", "Center" }, { "off", "Off-Axis" } })
        .choice ("mod", "Mod", 0, { { "clean", "Clean" }, { "high", "Hi Gain" }, { "hot", "Hot-Wired" } })
        .choice ("amp", "Amp", 0, { { "tweed", "Tweed" }, { "british", "British" }, { "california", "California" } })
        .fineSteps (0.05, 8)
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in 0 1M;  C C1 in a1 22n;  R R2 a1 a 10k;  R R3 a vb 1M;
# what the two louder amplifiers get, and the dip for the small one
U IC3A a g ga TL072 7.7 1.3;  R R4 ga g 100k;  R R5 g g1 22k;  C C2 g1 vb 47n;
U IC3B a b b TL072 7.7 1.3;  R R6 b n 100k;  C C3 b d 22n;  R R7 d vb 2.2k;  C C4 d e 22n;  R R8 e vb 22k;  C C5 e n 22n;
[amp=tweed] C C6 n dr 22n;  [amp=british] C C7 ga dr 2.2n;  [amp=california] C C8 ga dr 10n;  P DRIVE dl dw dr 100k B;  R R9 dl vb 3.3k;
# the two stages that clip
U IC1A dw h i TLC2262 9 0;  R R10 h i 330k;  C C9 h i 220p;  C C10 h j 22n;  R R11 j vb 22k;  [amp=tweed|british] R R12 j vb 22k;
U IC1B i k l TLC2262 9 0;  R R13 k l 330k;  C C11 k l 220p;  R R14 k m 1k;  C C12 m o 2.2u;  R R15 o vb 10k;  [mod=high|hot] R R16 o vb 1k;
# speaker
R R17 l p 10k;  R R18 p vb 22k;  R R19 p q 22k;  R R20 q q2 10k;  C C13 q2 vb 47n;  R R21 q r 22k;  C C14 r vb 560p;  C C15 q s 10n;  UF IC2A r s s TLC2262 9 0;
R R22 s t 33k;  C C16 t u 2.2n;  R R23 t v 33k;  C C17 v vb 1n;  UF IC2B v u u TLC2262 9 0;
# how it was changed, and where the microphone stands
R R24 u w 10k;  [mod=hot] C C18 u w 10n;  [mod=clean] R S2 u w 1;  R R25 w vb 22k;  R R26 w x 22k;
C C19 w y 4.7n;  [mic=center] C C20 w y 4.7n;  R R27 y vb 6.2k;  [mic=center|off] C C21 y x 22n;  [mic=classic] R R28 x vb 22k;
# level, low and high, output
P LEVEL vb lw x 100k B;  C C22 lw z 10n;  R R29 z aa 100k;  U IC4A vb aa bb TL072 7.7 1.3;  R R30 aa bb 330k;
C C23 bb cc 100n;  R R31 cc l3 10k;  P LOW l1 l2 l3 100k B;  C C24 l3 l2 22n;  C C25 l1 l2 22n;  R R32 l1 dd 10k;  R R33 l2 ee 10k;
C C26 cc h3 10n;  P HIGH h1 h2 h3 100k B;  C C27 h1 dd 10n;  R R34 h2 ee 3.3k;  U IC4B vb ee dd TL072 7.7 1.3;
R R35 dd qb 1k;  QB Q1 va qb qe 2N5088;  R R36 qe 0 10k;  C C28 qe f 2.2u;  R R37 f 0 100k;  R R38 f out 1k;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
