// Small-signal response of blocks 60 to 69 at every setting the specification lists.
#include "AmpTestData2.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkResponses (mr::amp::tableTwo(), part2::responses, 16, 26);
    return finish();
}
