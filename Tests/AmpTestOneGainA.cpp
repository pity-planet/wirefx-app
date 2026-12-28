// Small-signal response of blocks 1 to 16 at every setting the specification lists.
#include "AmpTestData1.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkResponses (mr::amp::tableOne(), part1::responses, 0, 16);
    return finish();
}
