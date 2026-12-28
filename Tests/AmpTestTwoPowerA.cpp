// Output power of blocks 44 to 64.
#include "AmpTestData2.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkOutputStage (mr::amp::tableTwo(), part2::outputs, 0, 21);
    return finish();
}
