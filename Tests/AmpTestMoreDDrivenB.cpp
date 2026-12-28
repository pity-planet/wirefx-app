// Blocks 103 to 110 driven into distortion, see AmpTestMoreDDriven.h.
#include "AmpTestMoreDDriven.h"

int main()
{
    amptest::FlushDenormals quiet;
    amptest::more::checkDriven (17, 25);
    return amptest::finish();
}
