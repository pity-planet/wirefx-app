// One amplifying device each: a MOSFET, a JFET and a germanium transistor.
#include "Pedal.h"

namespace mr::drive
{
void addDrizzleBoost (Registry& r)
{
    Pedal ("drive.drizzle", "Drizzle Boost", "EarthQuaker Devices Life Pedal V2 (boost)",
           "The stage is solved from component values. Boost comes after the MOSFET, so a hot input overloads it at every setting.")
        .knob ("boost", "Boost", 5.2, { "BOOST" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  IN in;  R R26 in 0 1M;  C C20 in 0 100p;  R R27 in a1 1k;  C C21 a1 g 1u;  R R28 d g 470k;
R R29 g 0 470k;  M Q6 d g s BS170;  R R30 va d 10k;  R R31 s 0 470;  C C22 d e 10u;  P BOOST 0 out e 100k A;
OUT out;
)")
        .addTo (r);
}

void addLinenBoost (Registry& r)
{
    Pedal ("drive.linen", "Linen Boost", "Xotic EP Booster",
           "Both transistors solved from component values. JFETs vary, and the range is a little narrower than the maker's +3 to +20 dB. "
           "Level is ours and works after the circuit.")
        .knob ("boost", "Boost", 3, { "BOOST" })
        .choice ("bright", "Bright", 0, { { "off", "Off" }, { "on", "On" } })
        .levelDb (-5.5)
        .oversampling (4)
        .circuit (R"(
V VA va 0 8.6;  V VB vb 0 4.3;  IN in;
# JFET stage; Boost bypasses its source resistor
C C1 in a1 47n;  R R1 a1 a 33k;  R R2 a 0 1M;  J Q1 b a c 2N5457;  R R4 va b 8.2k;  R R3 c 0 4.7k;  C C3 c c1 10u;
P BOOST 0 0 c1 10k C;
# treble roll-off
C C5 b d1 10u;  R R5 d1 d2 1k;  [bright=off] R R6 d2 e 15k;  [bright=on] R R6S d2 e 1;  C C7 e 0 3.3n;
R R7 e vb 1M;
# output buffer
Q Q2 va e f BC849C;  R R8 f 0 10k;  C C8 f g 10u;  R R9 g out 100;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}

void addHeatherBoost (Registry& r)
{
    Pedal ("drive.heather", "Heather Boost", "Dallas Rangemaster Treble Booster",
           "The stage is solved from component values. Germanium transistors vary widely: gain and leakage are typical of the selected ones. "
           "Level is ours and works after the circuit. Range is added: 10 or 47 nF beside the first capacitor, as a published layout of the Keeley Java Boost has them, a descendant with this same stage; its Tone, which only darkens, is not in here.")
        .knob ("boost", "Boost", 5, { "BOOST" })
        .levelDb (-8.5)
        .choice ("range", "Range", 0, { { "treble", "Treble" }, { "mid", "Mid" }, { "full", "Full" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 -9;  IN in;  C C1 in b 4.7n;  [range=mid] C C1M in b 10n;  [range=full] C C1F in b 47n;  R R1 b va 470k;  R R2 b 0 68k;  Q Q1 c b e OC44;  R R3 e 0 3.9k;
C C4 e 0 47u;  P BOOST va w c 10k B;  C C5 w out 10n;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
