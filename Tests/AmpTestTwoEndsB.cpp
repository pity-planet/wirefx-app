// Blocks 54 to 63 at both ends of every control, see AmpTestEnds.h.
#include "AmpTestEnds.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkEnds (mr::amp::tableTwo(), 10, 20);
    return finish();
}
