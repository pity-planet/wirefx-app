// Two diodes round an op-amp between two field-effect followers, and behind them a tone network whose middle is moved by a switch
// with three positions: what hangs at the node in front of the tone control decides whether the pedal pushes, holds or lets go.
#include "Pedal.h"

namespace mr::drive
{
void addBowlineDrive (Registry& r)
{
    Pedal ("drive.bowline", "Bowline Drive", "Wampler Paisley Drive",
           "Solved from the values of a published trace of the pedal: J201 followers at both ends, one op-amp with a pair of silicon diodes in its loop, the second one with the tone control across both of its inputs. "
           "EQ Shape hangs 470 nF behind 240 ohms (left), 220 nF (right: the mids come forward) or both (middle: the mids step back) at the node in front of that control, Presence puts a resistor in front of either. The middle position is in doubt: the trace says in words that neither is connected there, which is louder and harsher; two builders who had an original beside theirs found both connected, which is also what a switch with two poles does and what the maker calls pulling the mids back, so both stand here. The trace names the closed contact of Presence on; the maker's manual says that on is brighter, and that is what stands here. "
           "J201 differ widely from one to the next, a typical one stands here. 9 or 18 V, as printed on the box.")
        .knob ("volume", "Volume", 6, { "VOLUME" })
        .knob ("gain", "Gain", 1.5, { "GAIN" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .choice ("presence", "Presence", 0, { { "off", "Off" }, { "on", "On" } })
        .choice ("shape", "EQ Shape", 2, { { "even", "Even" }, { "back", "Back" }, { "push", "Forward" } })
        .variant ("voltage", "Voltage", 0, { { "9", "9 V" }, { "18", "18 V" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 {8.9|17.9};  V VB vb 0 {4.45|8.95};  IN in;  R R1 in a1 100;  R R2 a1 0 1M;  C C1 a1 0 100p;  C C2 a1 a2 22n;  R R3 a2 a 1k;  R R4 a vb 511k;
J Q1 va a s1 J201;  R R5 s1 0 10k;  C C3 s1 b 1u;  R R6 b vb 10k;
# gain, with the diodes inside the loop
U IC1A b c d JRC4580 {7.9|16.9} 1;  R R7 c c1 2.2k;  C C4 c1 vb 220n;  R R8 c g 10k;  P GAIN g d d 500k A;  D D1 c d 1N4148;  D D2 d c 1N4148;  C C5 c d 51p;
# the middle
R R9 d e 1k;  R R13 e vb 10k;
R R10 e e1 300;  [presence=off] R S1 e e1 1;  [shape=back|push] C C6 e1 0 220n;
R R11 e e2 200;  [presence=off] R S2 e e2 1;  R R12 e2 e3 240;  [shape=even|back] C C7 e3 0 470n;
# tone
U IC1B e f o JRC4580 {7.9|16.9} 1;  R R15 f o 1k;  P TONE e w f 25k C;  C C8 w x 220n;  R R14 x 0 220;
# level and the second follower
C C9 o p 1u;  R R16 p q 1k;  P VOLUME vb vw q 100k B;  C C10 vw h 1u;  R R17 h vb 511k;  J Q2 va h s2 J201;  R R18 s2 0 10k;
R R19 s2 y 100;  C C11 y out 1u;  R R20 out 0 10k;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
