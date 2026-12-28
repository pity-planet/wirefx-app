// Output power of blocks 1 to 22.
#include "AmpTestData1.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkOutputStage (mr::amp::tableOne(), part1::outputs, 0, 22);
    return finish();
}
