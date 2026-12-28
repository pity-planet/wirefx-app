// Output power of blocks 65 to 85.
#include "AmpTestData2.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkOutputStage (mr::amp::tableTwo(), part2::outputs, 21, 42);
    return finish();
}
