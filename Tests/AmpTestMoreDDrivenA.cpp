// Blocks 95 to 102 driven into distortion, see AmpTestMoreDDriven.h.
#include "AmpTestMoreDDriven.h"

int main()
{
    amptest::FlushDenormals quiet;
    amptest::more::checkDriven (9, 17);
    return amptest::finish();
}
