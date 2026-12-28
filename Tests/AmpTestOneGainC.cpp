// Small-signal response of blocks 29 to 36 at every setting the specification lists.
#include "AmpTestData1.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkResponses (mr::amp::tableOne(), part1::responses, 28, 36);
    return finish();
}
