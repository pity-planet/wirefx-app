// Small-signal response of blocks 37 to 43 at every setting the specification lists.
#include "AmpTestData1.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkResponses (mr::amp::tableOne(), part1::responses, 36, 43);
    return finish();
}
