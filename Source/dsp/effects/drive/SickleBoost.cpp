// Two field-effect transistors one behind the other on a doubled supply, no diodes, no buffer: the pot at the end is the only knob. Pulled out, the first one loses
// the brake below its source and a capacitor behind the second takes the top away, so that the push gets fat instead of shrill.
#include "Pedal.h"

namespace mr::drive
{
void addSickleBoost (Registry& r)
{
    Pedal ("drive.sickle", "Sickle Boost", "Keeley Katana Clean Boost",
           "Solved from a published redrawing of the first version: two 2N5458 with 4.7k above and 680 ohms below, 220 nF between them, a 250k linear pot at the end, and the charge pump that makes about 17.5 V out of 9. "
           "Boost is the pull switch of the knob: 10 uF beside the first source resistor and 15 nF to ground behind the second stage, both at once. Volume all the way up gives 24 dB, pulled 32 dB below 1 kHz; the maker says 30. "
           "2N5458 vary widely, a typical one stands here; with it both drains rest near half of the supply, which is what builders are told to trim them to. "
           "The later white one has the same parts but another boost position with more bass, whose values nobody has published; it is not in here.")
        .knob ("volume", "Volume", 1.2, { "VOLUME" })
        .choice ("boost", "Boost", 0, { { "off", "Off" }, { "on", "On" } })
        .fineSteps (0.1, 4)
        .oversampling (4)
        .circuit (R"(
V VA va 0 17.5;  IN in;  R R1 in 0 1M;  C C1 in 0 100p;  C C2 in a 220n;  R R2 a 0 1M;
J Q1 b a c 2N5458;  R R3 va b 4.7k;  R R4 c 0 680;  [boost=on] C C3 c 0 10u;
C C4 b d 220n;  R R5 d 0 1M;  J Q2 e d f 2N5458;  R R6 va e 4.7k;  R R7 f 0 680;
C C5 e g 220n;  C C6 g 0 1n;  [boost=on] C C7 g 0 15n;  P VOLUME 0 out g 250k B;  R RL out 0 1M;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
