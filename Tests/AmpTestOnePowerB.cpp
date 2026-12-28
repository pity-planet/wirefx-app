// Output power of blocks 23 to 43.
#include "AmpTestData1.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkOutputStage (mr::amp::tableOne(), part1::outputs, 22, 43);
    return finish();
}
