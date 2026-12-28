// Small-signal response of blocks 17 to 28 at every setting the specification lists.
#include "AmpTestData1.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkResponses (mr::amp::tableOne(), part1::responses, 16, 28);
    return finish();
}
