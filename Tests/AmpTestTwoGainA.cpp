// Small-signal response of blocks 44 to 51 at every setting the specification lists.
#include "AmpTestData2.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkResponses (mr::amp::tableTwo(), part2::responses, 0, 8);
    return finish();
}
