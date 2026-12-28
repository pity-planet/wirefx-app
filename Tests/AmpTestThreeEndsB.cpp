// Blocks 95 to 102 at both ends of every control, see AmpTestEnds.h.
#include "AmpTestEnds.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkEnds (mr::amp::tableThree(), 9, 17);
    return finish();
}
