// Amplifier channels out of op-amps: several stages in a row, a clipper or two, and a tone stack behind them.
#include "Pedal.h"

namespace mr::drive
{
void addPapagayoDistortion (Registry& r)
{
    Pedal ("drive.papagayo", "Papagayo Distortion", "Revv G3",
           "Every stage solved from the values of a published trace. A steep cut below 2 kHz in front of the gain keeps it tight; four small diodes inside one stage and two LEDs behind the next clip one after the other. "
           "Aggression changes how much bass gets in front of the gain and how much gain there is; which way round the original's two outer positions are is an assumption. "
           "The tone controls are passive, with a make-up stage and a separate mid control behind them.")
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .knob ("gain", "Gain", 5, { "GAIN" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("middle", "Middle", 5, { "MID" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .choice ("aggression", "Aggression", 0, { { "off", "Off" }, { "blue", "Blue" }, { "red", "Red" } })
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.8;  V VB vb 0 4.4;  IN in;  C C1 in a1 22n;  R R3 a1 vb 470k;  R R5 a1 a 10k;  C C3 a 0 100p;
U IC1A a b c TL072 7.6 1.2;  R R7 b c 82k;  R R6 b vb 47k;
# bass cut and gain
C C6 c d 2.2n;  [aggression=blue|red] C C7 c d 2.2n;  R R10 d vb 33k;  R R11 d e 10k;  C C9 e 0 1n;
U IC1B e f g TL072 7.6 1.2;  C C11 f g 100p;  R R17 f g1 56k;  P GAIN g1 g g 1M B;  R R16 f k 33k;
[aggression=blue] R R14 f k 33k;  [aggression=red] R R15 f k 10k;  C C10 k 0 220n;
# four diodes inside a stage
C C12 g h1 22n;  R R18 h1 h 22k;  U IC2B vb h i TL072 7.6 1.2;  R R19 h i 56k;  C C13 h i 100p;
D D4 i x 1N4148;  D D2 x h 1N4148;  D D3 h y 1N4148;  D D5 y i 1N4148;
# LEDs behind the next
R R20 i j 4.7k;  U IC2A vb j l TL072 7.6 1.2;  R R21 j l 82k;  C C14 j l 100p;
C C15 l m1 22n;  R R22 m1 m 4.7k;  C C16 m 0 10n;  D D6 0 m LEDRED;  D D7 m 0 LEDRED;
# tone stack
R R23 m n 56k;  C C17 n 0 4.7n;  R R24 n b3 82k;  P BASS b1 bw b3 100k A;  C C18 b3 bw 47n;  C C19 bw b1 100n;  R R25 b1 0 2k;
R R26 bw tw 4.7k;  C C20 n t3 4.7n;  P TREBLE t1 tw t3 50k A;  C C21 t1 0 47n;
# make-up
R R27 tw o1 100k;  C C22 o1 o 47n;  R R28 o vb 470k;  U IC3A o p q TL072 7.6 1.2;  C C24 p q 2.2n;  R R29 p p1 22k;  R R31 p1 q 22k;
R R30 p1 p2 150k;  C C23 p2 0 220n;
# mid control
C C25 q s 10n;  C C26 mb s 10n;  R R32 s 0 10k;  P MID mb mw q 100k B;  R R33 mw u 1.5k;  U IC3B u v w TL072 7.6 1.2;
C C27 v w 100p;  R R35 v w 470k;  R R34 v vb 10k;
C C28 w z1 220n;  R R36 z1 z 2k;  P VOLUME 0 out z 50k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addTehuanoDistortion (Registry& r)
{
    Pedal ("drive.tehuano", "Tehuano Distortion", "Revv G4",
           "Every stage solved from the values of a published trace. There is one clipper less than in its brother: the op-amps run into their rails first, two LEDs come behind them, and more bass is let in. "
           "Aggression changes how much bass gets in front of the gain and how much gain there is; which way round the original's two outer positions are is an assumption. "
           "The tone controls are passive, with a make-up stage and a separate mid control behind them.")
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .knob ("gain", "Gain", 5, { "GAIN" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("middle", "Middle", 5, { "MID" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .choice ("aggression", "Aggression", 0, { { "off", "Off" }, { "blue", "Blue" }, { "red", "Red" } })
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.8;  V VB vb 0 4.4;  IN in;  C C1 in a1 22n;  R R3 a1 vb 470k;  R R5 a1 a 10k;  C C3 a 0 100p;
U IC1A a b c TL072 7.6 1.2;  R R7 b c 82k;  R R6 b vb 47k;
C C5 c d 4.7n;  [aggression=blue|red] C C6 c d 2.2n;  R R10 d vb 33k;  R R11 d e 10k;  C C9 e 0 1n;
U IC1B e f g TL072 7.6 1.2;  C C11 f g 100p;  R R16 f g1 56k;  P GAIN g1 g g 1M B;  R R15 f k 33k;
[aggression=blue] R R13 f k 33k;  [aggression=red] R R14 f k 10k;  C C10 k 0 220n;
C C12 g h1 4.7u;  R R17 h1 h 10k;  U IC2A vb h l TL072 7.6 1.2;  R R18 h l 150k;  C C13 h l 100p;
C C14 l m1 22n;  R R19 m1 m 4.7k;  C C15 m 0 10n;  D D2 0 m LEDRED;  D D3 m 0 LEDRED;
# tone stack
R R20 m n 56k;  C C16 n 0 1n;  R R21 n b3 100k;  P BASS b1 bw b3 100k A;  C C17 b3 bw 47n;  C C18 bw b1 100n;  R R22 b1 0 2k;
R R23 bw tw 4.7k;  C C19 n t3 2.2n;  P TREBLE t1 tw t3 50k A;  C C20 t1 0 47n;
# make-up
R R24 tw o1 100k;  C C21 o1 o 47n;  R R25 o vb 470k;  U IC3A o p q TL072 7.6 1.2;  C C23 p q 2.2n;  R R26 p p1 10k;  R R28 p1 q 22k;
R R27 p1 p2 1M;  C C22 p2 0 220n;
# mid control
C C24 q s 10n;  C C25 mb s 10n;  R R29 s 0 10k;  P MID mb mw q 100k B;  R R30 mw u 1.5k;  U IC3B u v w TL072 7.6 1.2;
C C26 v w 100p;  R R32 v w 470k;  R R31 v vb 10k;
C C27 w z1 220n;  R R33 z1 z 2k;  P VOLUME 0 out z 50k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addWilliwawDistortion (Registry& r)
{
    Pedal ("drive.williwaw", "Williwaw Distortion", "JHS Angry Charlie V3",
           "Every stage solved from the values of a published trace: Drive works on two op-amp stages at once, two red LEDs clip behind them, and an active three-band control works on what is left. "
           "The large input capacitor and the low-pass of 1 kHz at the output are the trace's.")
        .knob ("volume", "Volume", 5, { "VOLUME" })
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("middle", "Middle", 5, { "MID" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.8;  V VB vb 0 4.4;  IN in;  C C1 in a1 22n;  R R2 a1 a 1k;  R R10 a vb 1M;  C C3 a 0 1n;
# two stages, one control
U IC1A a b c LM833 7.8 1;  C C4 b c 100p;  P DRIVE b c d 100k B;  R R3 b e 1k;  C C5 e 0 220n;
C C6 d f 100n;  R R5 f g 10k;  U IC1B vb g h LM833 7.8 1;  R R6 g h 1M;  C C7 g h 100p;
# LEDs
C C11 h i 2.2u;  R R11 i j 470;  D D2 0 j LEDRED;  D D3 j 0 LEDRED;  C C12 j k 2.2u;
# bass, middle, treble
R R12 k l 6.8k;  P BASS m lw l 25k B;  C C13 l m 47n;  R R14 m o 6.8k;  R R15 lw n2 68k;
R R16 k p 2.2k;  P MID q pw p 25k B;  C C14 p q 10n;  R R13 q o 2.2k;  R R17 pw n1 15k;
P TREBLE o tw k 100k B;  C C19 tw tx 2.2n;  R R18 tx n1 10k;  C C15 n2 n1 10n;  U IC2A vb n2 o TL072 7.6 1.2;
# level
C C16 o r 2.2u;  R R19 r s 6.8k;  C C17 s 0 22n;  P VOLUME 0 out s 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
