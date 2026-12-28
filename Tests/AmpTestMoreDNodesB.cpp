// Blocks 103 to 110: small-signal response at every node of the amplifier at the default
// settings, with everything up and at every position of every switch, and at the outputs with
// each control alone at its ends. 41 Hz to 10 kHz, against the solver in the frequency domain.
#include "AmpTestMoreDData.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    more::checkNodes (more::responses, 17, 25);
    return finish();
}
