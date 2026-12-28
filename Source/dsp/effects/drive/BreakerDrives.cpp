// The Marshall BluesBreaker and two pedals that grew out of it. All three share one idea: an op-amp whose Drive pot
// stands with one end in its own loop and with the other in front of the next stage, so that both gains rise together,
// and diodes behind a resistor in the loop of that next stage, which bend late and never quite flatten.
// Where the values come from: Kit/evidence/31-drives-a.md.
#include "Pedal.h"

namespace mr::drive
{
namespace
{
void addBluebell (Registry& r)
{
    Pedal ("drive.bluebell", "Bluebell Drive", "Marshall BluesBreaker (1991, 1995 and the reissue)",
           "Every stage solved from the values of a published build document. The two forms differ in two resistors of the first stage: the later one, from about 1995 on, has more gain and less bass. "
           "The reissue stands with the early one, because Marshall says that it copied its first drawings and a pedal builder who compared the two found the same parts; nobody has published measured values of a reissue.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Volume", 9, { "VOLUME" })
        .choice ("version", "Version", 0, { { "early", "1991 / Reissue" }, { "later", "1995" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a 10n;  R R1 a vb 1M;
# first stage; Drive shares its track between this loop and the next input
U IC1A a b c TL072 8 1;  C C2 b c 47p;  C C3 e d 10n;  C C4 d 0 10n;
[version=early] R R4 b d 27k;  [version=early] R R6 b e 33k;  [version=later] R R5 b d 4.7k;  [version=later] R R7 b e 3.3k;
P DRIVE b c g 100k B;  C C5 g h 100n;  R R8 h i 10k;
# second stage: two diodes each way behind 6.8 k
U IC1B vb i j TL072 8 1;  R R9 i j 220k;  R R10 i k 6.8k;  D D2 k k1 1N4148;  D D3 k1 j 1N4148;  D D4 j k2 1N4148;  D D5 k2 k 1N4148;
# tone and volume
R R11 j l 1k;  P TONE t o l 25k B;  C C7 t vb 10n;  R R12 o p 6.8k;  C C8 p vb 10n;  C C9 p v 1u;  P VOLUME 0 out v 100k A;  R RL out 0 1M;
OUT out;
)")
        .addTo (r);
}

void addBindweed (Registry& r)
{
    Pedal ("drive.bindweed", "Bindweed Drive", "JHS Morning Glory V4",
           "The V3 solved from a published tracing: more bass in, the later values of the BluesBreaker, a treble cut in the clipping loop and a JFET stage behind the tone control. "
           "The V4 has twice the headroom and a high-gain switch by its maker's word, and no drawing of it was found. An inner supply of 18 V and what Gain adds to the first stage, "
           "4.7 k and 100 nF for 9 dB more that reach further down, are ours.")
        .behavioural()
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Volume", 6.5, { "VOLUME" })
        .choice ("gain-mode", "Gain", 0, { { "low", "Low" }, { "high", "High" } })
        .choice ("hi-cut", "Hi Cut", 0, { { "off", "Off" }, { "on", "On" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 18;  V VB vb 0 9;  IN in;  C C1 in a 47n;  R R2 a vb 1M;
U IC1A a b c LM833 17 1;  C C2 b c 47p;  R R3 b d 4.7k;  R R4 b e 3.3k;  C C3 e d 10n;  C C4 d vb 10n;
[gain-mode=high] R RG b x 4.7k;  [gain-mode=high] C CG x vb 100n;
P DRIVE b c g 100k B;  C C5 g h 100n;  R R5 h i 10k;
U IC1B vb i j LM833 17 1;  R R7 i j 220k;  R R6 i k 6.8k;  D D1 k k1 1N4148;  D D2 k1 j 1N4148;  D D3 j k2 1N4148;  D D4 k2 k 1N4148;
[hi-cut=on] C C10 i j 470p;
R R8 j l 1k;  P TONE t o l 25k B;  C C6 t vb 10n;  R R9 o p 6.8k;  R R14 p vb 100k;  C C8 p vb 10n;
# output stage
C C7 p q 100n;  R R10 q q1 68k;  R R15 q1 0 1M;  JB Q1 dr q1 s 2N5457;  R R18 va dr 22k;  R R16 s 0 12k;  R R17 s s1 12k;  C C11 s1 0 10u;
C C9 dr v 2.2u;  P VOLUME 0 out v 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addLupin (Registry& r)
{
    Pedal ("drive.lupin", "Lupin Drive", "MXR Duke of Tone",
           "Analog Man's single-channel circuit as MXR builds it: the values of the pedal it comes from, the input impedance and the three modes of the maker's sheet, "
           "none of the two inner switches of the original, and the inner trimmer for the treble. The parts of the MXR itself are not published; "
           "its diodes are taken as the common silicon type, which conducts a little earlier than the one in the older pedal.")
        .behavioural()
        .knob ("drive", "Drive", 4.4, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Volume", 9, { "VOLUME" })
        .choice ("mode", "Mode", 0, { { "od", "Overdrive" }, { "boost", "Boost" }, { "dist", "Distortion" } })
        .knob ("treble", "Treble Trim", 2, { "TREBLE" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R RIN in in1 1k;  C C1 in1 a 10n;  R R2 a vb 1M;
U IC1A a b c JRC4580 8 1;  C C2 b c 100p;  R R3 b f 10k;  R R4 b e 33k;  R R5 b d 27k;  C C3 e d 10n;  C C4 d 0 10n;
P DRIVE f c g 100k B;  R R6 g h 10k;  C C5 h i 100n;
U IC1B vb i j JRC4580 8 1;  C C7 i j 47p;  R R7 i j 220k;
[mode=od] R R8 i k 6.8k;  [mode=od] D D1 k k1 1N4148;  [mode=od] D D2 k1 j 1N4148;  [mode=od] D D3 j k2 1N4148;  [mode=od] D D4 k2 k 1N4148;
R R9 j l 1k;  [mode=dist] D D5 l l1 1N4148;  [mode=dist] D D6 l1 vb 1N4148;  [mode=dist] D D7 vb l2 1N4148;  [mode=dist] D D8 l2 l 1N4148;
P TONE t o l 25k B;  C C6 t vb 10n;  R R10 o p 6.8k;  P TREBLE q p p 50k A;  C C8 q vb 10n;
P VOLUME vb r p 100k A;  C C9 r out 2u;  R R11 out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace

void addBreakerDrives (Registry& r)
{
    addBluebell (r);
    addBindweed (r);
    addLupin (r);
}
} // namespace mr::drive
