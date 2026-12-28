// A small British amplifier made of field-effect transistors: an insulated-gate stage, a follower in the place of the valve one,
// a second insulated-gate stage that drives the bass and treble network of the top boost channel, a third stage behind it that is short
// of current, the cut control between two capacitors, and at the very end two resonances that never move and give the middle its hump.
// A booster with one transistor stands in front and can be used on its own.
#include "Pedal.h"

namespace mr::drive
{
void addTopsailDrive (Registry& r)
{
    Pedal ("drive.topsail", "Topsail Drive", "Wampler Ace Thirty",
           "The Ace Thirty and the Thirty Something are one pedal under two names, the older one first. Solved from the values of a published trace of it (PedalPCB, 2021): BS170 stage, J113 follower, BS170 stage, bass and treble network, J201 stage, Top Cut, second follower and an op-amp with two fixed resonances near 390 and 790 Hz; the booster is a 2N5089 of its own. "
           "Headroom puts 47 uF at the source of the first stage (15) or takes it away (30) and lowers what goes to Volume by 4 dB at 15. "
           "Input is the trimmer inside the box. How it leaves the factory is not published; a tenth back (100k) stands here, because all the way open the values of the trace give 10 kHz 27 dB more than 1 kHz. The trimmer at the J201 is a resistor of 17k, which gives the 4 V the trace measured. J201, J113 and BS170 differ from one to the next, typical ones stand here, with 20 and 8 pF inside each BS170. The op-amp behind the second follower is taken as a plain follower, 0.2 dB less than drawn. "
           "Both foot switches are here: with Main off and Boost on it is the booster alone.")
        .knob ("bass", "Bass", 5, { "2:BASS" })
        .knob ("treble", "Treble", 5, { "2:TREBLE" })
        .knob ("cut", "Top Cut", 3, { "2:CUT" })
        .knob ("gain", "Gain", 7, { "2:GAIN" })
        .knob ("volume", "Volume", 4, { "2:VOLUME" })
        .knob ("boostlevel", "Boost Level", 5, { "BOOST" })
        .choice ("headroom", "Headroom", 0, { { "thirty", "30" }, { "fifteen", "15" } }, "2:headroom")
        .engage ("boost", "Boost", false, 0)
        .engage ("main", "Main", true, 1)
        .knob ("input", "Input (trimmer inside)", 9, { "2:INPUT" })
        .fineSteps (0.1, 4)
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.6;  IN in;  R R1 in a 1k;  R R2 a 0 1M;  C C1 a 0 100p;  C C2 a b 10n;  R R5 va b 1M;  R R4 b 0 100k;
Q Q1 c b e 2N5089;  R R6 va c 5.6k;  R R3 e 0 100;  C C3 c d 470n;  R R7 d f 10k;  C C4 f 0 4.7n;  P BOOST 0 out f 100k A;  R RL out 0 340k;  OUT out;
)")
        .circuit (R"(
V VA va 0 8.6;  V VB vb 0 4.3;  IN in;
# first stage; 8 and 20 pF are inside the transistors
R R8 in a 10k;  C C6 a 0 100p;  P INPUT a a b 1M B;  R R9 b 0 1M;  C C5 b g 100n;  R R12 d g 1M;  R R10 g 0 1M;  C C7 g s 1n;  D D1 s g LEDRED;
C CG2 g s 20p;  C CD2 d g 8p;  M Q2 d g s BS170;  R R11 va d 22k;  R R13 s 0 2.2k;  C C16 s 0 47n;  C C20 s sw 47u;  R R29 sw 0 1M;  [headroom=fifteen] R S1 sw 0 1;
C C8 d gt 22n;  P GAIN gb w gt 1M A;  R R14 gb 0 100k;  JB Q3 va w s3 J113;  R R15 s3 0 10k;
# second stage
C C9 s3 h 22n;  R R16 h k 470k;  C C10 h k 560p;  R R17 k 0 470k;  C C11 k g4 22n;  R R22 d4 g4 1M;  R R18 g4 0 1M;  D D2 s4 g4 LEDRED;
C CG4 g4 s4 20p;  C CD4 d4 g4 8p;  M Q4 d4 g4 s4 BS170;  R R20 va d4 10k;  R R19 s4 0 470;  C C12 s4 0 47u;
# bass and treble
R R21 d4 t1 100k;  C C13 t1 b1 22n;  C C14 t1 x 22n;  C C15 d4 tt 47p;  P TREBLE x g5 tt 1M A;  P BASS x b1 0 1M A;  R R32 b1 0 10k;
J Q5 d5 g5 s5 J201;  R TRIM va d5 17k;  R R24 s5 0 1k;
# cut and level
C C17 d5 o 1u;  R R25 o p 10k;  R R26 p q 10k;  C C18 p cc 2.2n;  C C19 q cc 4.7n;  P CUT cc cc 0 50k B;
R R27 q v 100k;  [headroom=thirty] R S2 q v 1;  [headroom=fifteen] R R28 v 0 220k;  P VOLUME 0 vw v 1M A;
JB Q6 va vw s6 J113;  R R36 s6 0 10k;  R R35 s6 y 10k;  C C23 y z 47n;  R R37 z vb 1M;
# the hump in the middle
U IC1A z n n TL072 7.3 1.3;
R R40 n u 3.3k;  R R41 u r1 9k;  R R42 r1 um 1k;  R R48 u r2 10k;  R R43 r2 um 200;  U IC1B u um e TL072 7.3 1.3;  R R44 um e 3.3k;
C C26 r1 l1 150n;  R R46 l1 q1 330;  C C27 l1 h1 8.2n;  R R45 h1 vb 100k;  U IC2B h1 q1 q1 TL072 7.3 1.3;
C C28 r2 l2 330n;  R R49 l2 q2 330;  C C29 l2 h2 15n;  R R50 h2 vb 100k;  U IC2A h2 q2 q2 TL072 7.3 1.3;
C C30 e out 1u;  R R54 out 0 100k;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
