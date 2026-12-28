// Ratline Drive: the green overdrive as another maker would like it. The pedal that it comes from squeezes the guitar with one pair of diodes round an op-amp
// that always lets the plain sound through as well. Here the string is turned into a current first, and a ladder turns this current back into volts:
//
//   Gain        is what stands between the string and the ladder. With little gain nothing is taken from the lows; the more gain, the tighter they get
//   Smooth      a ladder of three steps, one, two and then two much later diodes a side, each behind its own resistor: there is no point at which it begins to clip
//   Lift        the two lower steps are out. Late and uneven, a red diode one way and three plain ones the other, and behind it some 5 dB more from the upper middle on
//   Treble      a regular one, a pot and a capacitor to ground
//   Bass, Mid   one active stage behind it, either way. Mid leans forward a little where it stands in the middle
//   output      twice as loud again, so that it has more to give than the pedal it comes from; below 300 Hz less so, and that and Mid are what is left of the hump of the ancestor
//
// No trace has been published; the controls, their kind and what the switch is meant to do are the maker's words, the parts are ours.
#include "Pedal.h"

namespace mr::drive
{
void addRatlineDrive (Registry& r)
{
    Pedal ("drive.ratline", "Ratline Drive", "Wampler Clarksdale",
           "The controls and their order, that the pedal is the maker's take on the Tube Screamer with a regular treble control and an active one for bass and mids, that it is clearer at little gain, does not fizz at much and has more output and headroom, that Smooth sits in the mix and Lift stands out, and 9 to 18 V: all that is from the manual and the maker's page. "
           "No trace was found. How it clips is ours: Smooth is a ladder of three steps that bends little by little, Lift clips late and unevenly and gives some 5 dB more from the upper middle on. So are the values: Bass 12 dB either way at 40 Hz, Mid 8 dB up and 10 down at 700, with a gentle hump of some 2 dB where it stands in the middle.")
        .knob ("bass", "Bass", 5, { "BASS" })
        .knob ("mid", "Mid", 5, { "MID" })
        .knob ("treble", "Treble", 5, { "TREBLE" })
        .knob ("volume", "Volume", 5.5, { "VOLUME" })
        .choice ("lift", "Lift / Smooth", 1, { { "lift", "Lift" }, { "smooth", "Smooth" } })
        .knob ("gain", "Gain", 3.75, { "GAIN" })
        .variant ("voltage", "Voltage", 0, { { "9", "9 V" }, { "18", "18 V" } })
        .behavioural()
        .oversampling (4)
        .circuit (R"(
V VA va 0 {9|18};  V VB vb 0 {4.5|9};  IN in;  C C1 in a 47n;  R R1 a vb 1M;  U IC1A a b b JRC4558 {8|17} 1;
# the string as a current
C C2 b c 220n;  R R2 c d 1.2k;  P GAIN d d e 120k C;
# the ladder that turns it back into volts
U IC1B vb e f JRC4558 {8|17} 1;  R R3 e f 100k;  C C3 e f 47p;
[lift=smooth] C C4 e f 180p;
[lift=smooth] R R4 e g 82k;   [lift=smooth] D D1 g f 1N4148;  [lift=smooth] D D2 f g1 1N4148;  [lift=smooth] D D3 g1 g 1N4148;
[lift=smooth] R R5 e h 27k;   [lift=smooth] D D4 h h1 1N4148; [lift=smooth] D D5 h1 f 1N4148;  [lift=smooth] D D6 f h LEDRED;
[lift=smooth] R R6 e k 6.8k;  [lift=smooth] D D7 k f LEDRED;  [lift=smooth] D D8 f k LEDBLUE;
[lift=lift] R R7 e l 1k;  [lift=lift] D D9 l f LEDRED;  [lift=lift] D D10 f l1 1N4148;  [lift=lift] D D11 l1 l2 1N4148;  [lift=lift] D D12 l2 l 1N4148;
# treble
R R8 f t 2.2k;  P TREBLE tw t t 50k A;  C C5 tw vb 33n;  U IC2A t j j JRC4558 {8|17} 1;
# bass and mids, turned over
R R9 j m1 15k;  P BASS m2 mw m1 100k B;  R R10 m2 o 15k;  C C6 m1 mw 27n;  C C7 mw m2 27n;  R R11 mw n 15k;
R R12 j n1 6.8k;  P MID n2 nw n1 50k B;  R R19 n1 nw 30k;  R R13 n2 o 6.8k;  C C8 n1 n2 8.2n;  C C9 nw n 33n;  U IC2B vb n o JRC4558 {8|17} 1;
# output
C C10 o p 1u;  R R14 p vb 100k;  U IC3 p q s JRC4558 {8|17} 1;  R R15 q s 22k;  R R16 q q1 100k;  C C11 q1 0 10u;  R R18 q q3 27k;  C C14 q3 0 10n;  [lift=lift] R R17 q q2 15k;  [lift=lift] C C13 q2 0 15n;
C C12 s u 1u;  P VOLUME 0 out u 100k A;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
