// Small-signal response of blocks 70 to 85 at every setting the specification lists.
#include "AmpTestData2.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkResponses (mr::amp::tableTwo(), part2::responses, 26, 42);
    return finish();
}
