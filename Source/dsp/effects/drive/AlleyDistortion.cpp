// A relative of Pebble Distortion whose designer published what he changed, and little else.
#include "Pedal.h"

namespace mr::drive
{
void addAlleyDistortion (Registry& r)
{
    Pedal ("drive.alley", "Alley Distortion", "Benadrian Kowloon Walled Bunny",
           "Solved as a circuit, but only part of its values is published: the op-amp type, the input capacitor, a germanium diode against a red LED and the Clip pot in series with the germanium. "
           "The other values are those of Pebble Distortion, on which the designer says it is based; hence behavioural.")
        .behavioural()
        .knob ("distortion", "Distortion", 6, { "DISTORTION" })
        .knob ("clip", "Clip", 7, { "CLIP" })
        .knob ("level", "Level", 7.5, { "LEVEL" })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C4 in a1 100n;  R R1 a1 a 10k;  R R2 a vb 1M;
# gain stage without a capacitor in its feedback
U IC1 a b c LM741 8 1;  R R3 b c 1M;  C C6 b d 47n;  R R4 d e 4.7k;  P DISTORTION 0 0 e 500k C;
# LED one way, germanium behind the Clip pot the other
C C7 c f 1u;  R R5 f g 10k;  C C8 g 0 1n;  D D2 0 g LEDRED;  D D3 g g1 1N34A;  P CLIP 0 0 g1 25k C;
P LEVEL 0 out g 50k A;  OUT out;
)")
        .addTo (r);
}
} // namespace mr::drive
