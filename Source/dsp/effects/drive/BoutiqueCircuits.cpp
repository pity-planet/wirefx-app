// Three small-maker preamps whose schematics or board traces are public: a germanium one
// with a transformer, one that puts a tube amplifier's stages into JFETs, and one that
// lives on a starved supply.
#include "Pedal.h"

namespace mr::drive
{
void addBeaconPreamp (Registry& r)
{
    Pedal ("drive.beacon", "Beacon Preamp", "Hudson Electronics Broadcast",
           "Both transistors, the feedback from the output back to the first emitter, the low cut and the output transformer are solved from values traced by builders; the resting voltages agree with those they measured at 9 V. "
           "The germanium transistor uses data of a close relative, and the transformer is the rebuilders' substitute, without saturation of its core. The original is far louder than its input: the output is taken down by a fixed 7 dB.")
        .knob ("trim", "Gain Trim", 7, { "TRIM" })
        .knob ("level", "Level", 7, { "LEVEL" })
        .knob ("low-cut", "Low Cut", 0, { "CUT" })
        .choice ("gain", "Gain", 1, { { "low", "Low" }, { "high", "High" } })
        .variant ("supply", "Supply", 1, { { "9", "9 V" }, { "24", "24 V" } })
        .trimDb (-7.0)
        .oversampling (4)
        .circuit (R"(
V VP vp 0 {8.7|23.4};  IN in;
# supply filters
R R1 vp vf 10;  C C1 vf 0 100u;  R R2 vf v1 1k;  C C2 v1 0 100u;
# silicon input stage, biased from the filtered supply
C C3 in b 10u;  C C4 b 0 330p;  R R3 v1 h 56k;  R R4 h 0 33k;  R R5 h b 220k;
Q Q1 c1 b e1 BC849C;  R R6 v1 c1 5.6k;  R R7 e1 g 5.6k;  C C5 e1 g 100u;  R R8 g m 1k;  R R9 m 0 68;
[gain=high] C C6 g m 100u;
[gain=low] C C6 g n 100u;
[gain=low] R R10 n m 450;
# germanium stage; the low cut stands in series with the big emitter capacitor
Q Q2 c2 c1 e2 OC44;  R R11 vf e2 4.7k;  C C7 vf e2 330n;  P CUT e2 u u 10k A;  C C8 vf u 330u;  R R12 c2 0 5.6k;
# feedback: the trim opens it, the small capacitor keeps some of it for the highs
C C9 c2 f 100u;  C C10 f g 1n;  R R13 f k 5.6k;  P TRIM k g g 250k A;
# transformer and level
C C11 c2 o 10u;  R R14 o t 15k;  R R15 t 0 33k;  X TR t tap 0 s 0 42TM018;  P LEVEL 0 out s 25k B;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addAlderPreamp (Registry& r)
{
    Pedal ("drive.alder", "Alder Preamp", "Benson Amps Preamp",
           "The three JFET stages that stand for the tubes of an amplifier's front end, the bass and treble controls and the drive network are solved from a published build schematic. "
           "Both tone controls are passive: Bass bypasses a small capacitor, Treble loads the last stage. The trimmers are set to the drain voltages named by the maker, 5.2 and 4 V.")
        .knob ("drive", "Drive", 6.5, { "DRIVE" })
        .knob ("volume", "Volume", 6,  { "VOLUME" })
        .knob ("bass", "Bass", 6, { "BASS_A", "BASS_B" })
        .knob ("treble", "Treble", 6, { "TREBLE" })
        .choice ("bass-range", "Bass Range", 0, { { "wide", "Wide" }, { "narrow", "Narrow" } }, "range")
        .oversampling (4)
        .circuit (R"(
V VC vc 0 8.8;  IN in;  R R1 in 0 1M;  C C1 in a 100n;  R R2 a g1 220k;  R R3 g1 0 1M;
J Q1 d1 g1 s1 J201;  R R4 s1 0 1k;  R R5 vc d1 13.5k;
# bass: two tracks in series around 250 pF, the switch shorts one of them
C C2 d1 k 22n;  R R6 k n1 470k;  C C3 n1 n2 250p;  P BASS_A w w n1 1M B;
[range=wide] P BASS_B w w n2 1M B;
[range=narrow] R RS w n2 1;
# drive, with a bright bypass
C C4 n2 y 470p;  R R7 y g2 470k;  P DRIVE 0 g2 n2 1M A;
J Q2 d2 g2 s2 J201;  R R8 s2 0 1k;  C C5 s2 0 10u;  R R9 vc d2 18k;
C C6 d2 g3 22n;  R R10 g3 0 100k;  J Q3 d3 g3 s3 J201;  R R11 s3 0 1k;  C C10 s3 0 10u;  R R12 vc d3 18k;
C C7 d3 z 22n;  P TREBLE z 0 0 250k A;
C C8 d3 q 22n;  R R13 q p 47k;  C C9 p 0 2.2n;  P VOLUME 0 out p 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addSedgeDrive (Registry& r)
{
    Pedal ("drive.sedge", "Sedge Drive", "Fairfield Circuitry The Barbershop",
           "Two JFET stages and the follower behind them, solved together from a published schematic of the first version. "
           "Sag stands between the supply and all three of them with no capacitor behind it, so the loud part of a note pulls down the very voltage it is played with. The polarity protection is left out.")
        .knob ("drive", "Drive", 7, { "DRIVE" })
        .knob ("volume", "Volume", 6.2, { "VOLUME" })
        .knob ("sag", "Sag", 4.5, { "SAG" })
        .oversampling (4)
        .circuit (R"(
V V9 v9 0 9;  R R10 v9 vf 47;  C C7 vf 0 220u;  P SAG va vf vf 10k B;
IN in;  R R1 in 0 2M;  C C1 in a 10n;  R R2 a g1 33k;  R R3 g1 0 2M;  C C3 g1 0 100p;
J Q1 d1 g1 s1 J201;  R R4 s1 0 1k;  C C2 s1 0 10u;  R R5 va d1 8.2k;
C C4 d1 b 47n;  R R6 b c 33k;  P DRIVE e g2 c 100k A;  R R9 e 0 4.7k;
J Q2 d2 g2 s2 J201;  R R8 s2 0 1k;  C C5 s2 0 10u;  R R7 va d2 9.1k;
Q Q3 va d2 e3 2N3904;  P VOLUME 0 w e3 10k A;  C C6 w o 100n;  R R12 o out 1k;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
