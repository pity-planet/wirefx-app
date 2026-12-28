// Blocks 64 to 74 at both ends of every control, see AmpTestEnds.h.
#include "AmpTestEnds.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkEnds (mr::amp::tableTwo(), 20, 31);
    return finish();
}
