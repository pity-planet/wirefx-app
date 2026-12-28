// Small-signal response of blocks 52 to 59 at every setting the specification lists.
#include "AmpTestData2.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkResponses (mr::amp::tableTwo(), part2::responses, 8, 16);
    return finish();
}
