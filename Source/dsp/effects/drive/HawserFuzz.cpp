// Two fuzzes that take turns in front of a small British amplifier: a power amplifier chip that runs into its supply twenty times too early,
// or one transistor on a weak footing. What follows is the same for both, three field-effect stages whose first coupling lets hardly any bass through.
#include "Pedal.h"

namespace mr::drive
{
void addHawserFuzz (Registry& r)
{
    Pedal ("drive.hawser", "Hawser Fuzz", "Wampler Velvet Fuzz",
           "Solved from the values of two published traces that agree but for one resistor: only one of them ties the gate of the first J201 to ground, and that is how it stands here. Tight goes through an LM386 with its gain of 20 and a filter behind it that turns down everything above 1.2 kHz, Big through a single 2N5089; Fuzz sits behind both, so the first clipping is always there. "
           "The three J201 stages behind them are those of the maker's Plexi-Drive (Tramontane here) roughly with its bass switch on, with half the capacitor over the gain control and a Brightness that turns the other way: the pedal itself is built that way. "
           "The LM386 is an amplifier with 7.5 V of swing and 300 kHz, both from its data sheet. J201 differ widely from one to the next, a typical one stands here. "
           "The maker warns that a buffer in front changes Big; the pickup is not part of the circuit here, so this is how it sounds behind one.")
        .knob ("volume", "Volume", 3.5, { "VOLUME" })
        .knob ("gain", "Fuzz", 5, { "FUZZ" })
        .knob ("bright", "Brightness", 5.5, { "BRIGHT" })
        .choice ("voice", "Big / Tight", 0, { { "big", "Big" }, { "tight", "Tight" } })
        .fineSteps (0.05, 4)
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.7;  V VX vx 0 -0.229;  IN in;
# Tight: input at ground, output at half the supply, twenty times
[voice=tight] R R1 in t1 1k;  R R3 t1 0 1M;  C C1 t1 t2 220n;  C C2 t2 0 1n;  R RIN t2 0 50k;  U IC1 t2 t3 t4 LM386 8.1 0.6;  R RF t3 t4 15k;  R RG t3 vx 789;
C C4 t4 t5 220n;  R R4 t5 t6 3.3k;  C C5 t6 0 100n;  R R5 t6 0 2.2k;  [voice=tight] R R15 t6 p 1k;
# Big
[voice=big] R R2 in b1 1k;  R R7 b1 0 1M;  C C6 b1 0 100p;  C C7 b1 b2 470n;  R R9 va b2 1M;  R R8 b2 0 100k;  Q Q1 b3 b2 b4 2N5089;  R R11 b4 0 1k;  C C8 b4 0 47u;  R R10 va b3 20k;
C C9 b3 b5 1u;  R R12 b5 b6 10k;  C C10 b6 0 4.7n;  R R13 b6 b7 82k;  R R14 b7 0 20k;  [voice=big] R R15B b7 p 1k;
# the amplifier
R R16 p 0 1M;  C C11 p 0 100p;  C C12 p g2 100n;  R R16B g2 0 1M;  J Q2 d2 g2 s2 J201;  R R17 s2 0 1k;  R R18 va d2 15k;
C C13 d2 e 2.2n;  P FUZZ e0 g3 e 500k A;  R R19 e0 0 1k;  C C14 e g3 100p;
J Q3 d3 g3 s3 J201;  R R20 s3 0 1k;  C C16 s3 0 47u;  R R21 va d3 15k;
R R22 d3 h 10k;  C C15 h g4 22n;  R R23 g4 0 100k;  J Q4 d4 g4 s4 J201;  R R24 s4 0 1k;  R R25 va d4 15k;
C C17 d4 k 1u;  R R26 k l 15k;  C C18 l 0 2.2n;  R R27 l m 15k;  C C19 m n 10n;  P BRIGHT 0 n n 25k B;  P VOLUME 0 out m 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
