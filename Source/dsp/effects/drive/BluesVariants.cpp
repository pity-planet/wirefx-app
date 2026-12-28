// Three relatives of the pedal in DiscreteDrives.cpp. Each has an engine of its own, written
// out by hand for its circuit: CypressEngine.h, RedwoodEngine.h, SequoiaEngine.h. The netlists
// below hold the same values and are the reference: OwnEngine::solveByNet() runs them.
#include "CypressEngine.h"
#include "RedwoodEngine.h"
#include "SequoiaEngine.h"

namespace mr::drive
{
namespace
{
// The circuit that Redwood and Sequoia have in common; what the mod changes is C14, C100 and the four diodes.
const char* const kCommon = R"(
V VA va 0 8.4;  V VB vb 0 4.2;  IN in;  R R18 in a1 10k;  C C14 a1 a 100n;  R R15 a vb 1M;
JB Q3 va a b 2SK184GR;  R R19 b 0 10k;  C C18 b c 100n;  R R23 c vb 220k;
JB Q10 e c f 2SK184GR;  R R28 va e 2.2k;  JB Q11 va h f 2SK184GR;  R R30 f 0 4.7k;  Q Q9 i e va 2SA1049;  C C21 e i 47p;
R R32 i 0 2.2k;  C C23 h i 47p;  R R29 h j 22k;  P GAIN_B j i i 250k A;  C C22 h h1 150n;  R R31 h1 0 1.5k;
R> R37 i k1 330k;  C C26 k1 k 220p;  R> R38 i l 100k;  C C34 l k 100n;  C C35 l m 47n;  R R50 k m 1M;  R R51 m 0 15k;
# two diodes one way, one the other; the engines have the 1N4002, this text its nearest relative in the table
D D7 k d1 1SS133;  D D8 d1 0 1SS133;  D D10 0 k 1SS133;
C C27 k n 2.2n;  R R35 n vb 1M;  JB Q14 o n p 2SK184GR;  R R33 va o 2.2k;  JB Q13 va q p 2SK184GR;  R R36 p 0 4.7k;
Q Q12 r o va 2SA1049;  C C20 o r 100p;  R R25 r 0 2.2k;  C C25 q r 100p;  R R27 q s 33k;  P GAIN_A s r r 250k A;
R R34 q s1 2.2k;  C C24 s1 0 1u;
R R26 r t 5.6k;  C C17 r t 6.8n;  C C19 t 0 5.6n;  C C100 t u 33n;  [phat=PHAT] C C100A t u 68n;  P TONE u1 w u 10k B;  C C101 u1 0 18n;
P LEVEL 0 y w 100k A;
C C10 y z 47n;  R R13 z vb 470k;  U IC1B z aa bb M5218 7.4 1;  C C8 aa bb 2.2n;  R R9 aa bb 6.8k;  C C9 aa cc 56n;
C C16 cc dd 56n;  R R21 cc ee 1.2k;  QB Q7 va dd ee 2SC2459;  R R20 ee 0 10k;  R R10 dd vb 470k;
C C7 bb ff 1u;  R R7 ff vb 100k;  QL Q1 va ff gg 2SC2459;  R R2 gg 0 10k;  C C1 gg hh 1u;  R R3 hh 0 100k;  R R1 hh out 1k;  OUT out;
)";

// The switch goes by another word in each of the two blocks.
std::string commonText (const std::string& on)
{
    std::string text = kCommon; const std::string mark = "PHAT";
    return text.replace (text.find (mark), mark.size(), on);
}

void addCypress (Registry& r)
{
    // Values from an unofficial tracing by kanengomibako (June 2022, a unit of February 2022).
    addOwn<CypressEngine> (r, Pedal ("drive.cypress", "Cypress Drive", "BOSS BD-2W Blues Driver",
           "Three amplifiers built from single transistors and no chip, solved together from the values of an unofficial tracing: the two that distort, and the one that lifts the lows, "
           "with the current source it works against and the ends of its own supply. "
           "Custom exchanges the same parts as the switch of the original: a path beside the bass resistor in front of the diodes, more lows into the second amplifier, "
           "a fuller tone control and a wider bass lift. With Level far up the output follower is the first to run out of current. The diodes are common small-signal types.")
        .knob ("gain", "Gain", 4, { "GAIN_A", "GAIN_B" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 5.9, { "LEVEL" })
        .choice ("mode", "Mode", 0, { { "standard", "Standard" }, { "custom", "Custom" } })
        .oversampling (8)
        .circuit (R"(
V VA va 0 8.05;  V VB vb 0 4.025;  IN in;  R R7 in a1 10k;  C C8 a1 a 2u;  R R8 a vb 1M;
# source follower on a current source
JB Q5 va a b 2SK184GR;  R R60 va b1 33k;  D D13A b1 b2 1S2473;  D D13B b2 0 1S2473;  Q Q23 b b1 b3 2SC2459;  R R63 b3 0 470;
C C10 b c 100n;  R R12 c vb 220k;
JB Q7 e c f 2SK184GR;  R R13 va e 2.2k;  JB Q8 va h f 2SK184GR;  R R14 f 0 4.7k;  Q Q9 i e va 2SA1335;  C C12 e i 47p;
R R17 i 0 2.2k;  C C11 h i 47p;  R R16 h j 22k;  P GAIN_B j i i 250k A;  C C2 h h1 150n;  R R15 h1 0 1.5k;
R> R19 i k1 330k;  C C13 k1 k 220p;  R> R18 i l 100k;  C C14 l k 100n;  C C15 l m 47n;  R R20 k m 1M;  R R21 m 0 15k;
[mode=custom] C C7 k q1 1u;  [mode=custom] R R42 q1 q2 10k;  [mode=custom] C C29 q2 m 1u;
D D6 k d1 1S2473;  D D7 d1 0 1S2473;  D D5 0 d2 1S2473;  D D4 d2 k 1S2473;
C C16 k n 2.2n;  [mode=custom] C C41 k n 100n;  R R22 n vb 1M;
JB Q10 o n p 2SK184GR;  R R23 va o 2.2k;  JB Q11 va q p 2SK184GR;  R R24 p 0 4.7k;  Q Q12 r o va 2SA1335;  C C18 o r 47p;
R R27 r 0 2.2k;  C C17 q r 100p;  R R26 q s 33k;  P GAIN_A s r r 250k A;  R R25 q s1 2.2k;  C C42 s1 0 1u;
R R28 r t 5.6k;  C C19 r t 6.8n;  C C20 t 0 5.6n;  [mode=custom] C C43 t 0 4.7n;  C C21 t u 18n;  [mode=custom] C C44 t u 22n;
P TONE u1 w u 10k B;  C C22 u1 0 18n;  P LEVEL 0 y w 100k A;  C C23 y z 47n;  R R29 z vb 470k;
# third discrete op-amp with the gyrator, its load a current source
JB Q13 e3 z f3 2SK184GR;  R R30 va e3 2.7k;  JB Q14 va aa f3 2SK184GR;  R R31 f3 0 5.6k;  Q Q15 bb e3 v3 2SA1335;  R R69 va v3 100;
C C25 e3 x3 220p;  R R68 x3 bb 1k;  C C24 aa bb 2.2n;  R R33 aa bb 6.8k;
R R66 va s2 15k;  D D8A s2 s3 1S2473;  D D8B s3 0 1S2473;  Q Q25 bb s2 s4 2SC2459;  R R67 s4 0 330;
C C27 aa cc 56n;  [mode=standard] C C45 cc dd 56n;  [mode=custom] C C46 cc dd 68n;  [mode=standard] R R35 cc ee 1.2k;  [mode=custom] R R34 cc ee 820;
QB Q24 va dd ee 2SC2459;  R R59 ee 0 10k;  R R58 dd vb 470k;
C C31 bb ff 1u;  R R39 ff vb 100k;  QL Q20 va ff gg 2SC2459;  R R44 gg 0 10k;  C C32 gg hh 1u;  R R45 hh 0 100k;  R R46 hh out 1k;  OUT out;
)"));
}

void addRedwood (Registry& r)
{
    addOwn<RedwoodEngine> (r, Pedal ("drive.redwood", "Redwood Drive", "BOSS BD-2 Blues Driver, Keeley Phat Mod",
           "Two amplifiers of single transistors, the diodes between them and the coil of the bass lift, solved together with the changes that builders and an old parts list of the maker report: "
           "twice the capacitor at the input, 33 nF in front of the tone control, and power rectifiers as diodes, two one way and one the other, so that the halves of a wave are not held alike. "
           "Phat adds 68 nF to the 33. Sources disagree about the diodes, and carbon and tantalum parts are not modelled. "
           "With the switch down it is not the pedal it was before the change.")
        .behavioural()
        .knob ("gain", "Gain", 4, { "GAIN_A", "GAIN_B" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 5.6, { "LEVEL" })
        .choice ("phat", "Phat", 1, { { "off", "Off" }, { "on", "On" } })
        .oversampling (8)
        .circuit (commonText ("on")));
}

void addSequoia (Registry& r)
{
    addOwn<SequoiaEngine> (r, Pedal ("drive.sequoia", "Sequoia Drive", "Keeley Super Phat Mod",
           "By its maker's word part for part the circuit of Redwood Drive except for the JFETs, a Toshiba type that is not named. The engine is its own and built around those JFETs: "
           "it follows the current of each and the voltage across it. Their figures are those of the type in the older pedal, because the real ones are not published. "
           "So in the same position it sounds like Redwood Drive; a difference would be made up. The bypass of the original, a plain switch, is not modelled.")
        .behavioural()
        .knob ("drive", "Drive", 4, { "GAIN_A", "GAIN_B" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 5.6, { "LEVEL" })
        .choice ("phat", "Voice", 0, { { "flat", "Flat" }, { "phat", "Phat" } })
        .oversampling (8)
        .circuit (commonText ("phat")));
}
} // namespace

void addBluesVariants (Registry& r)
{
    addCypress (r);
    addRedwood (r);
    addSequoia (r);
}
} // namespace mr::drive
