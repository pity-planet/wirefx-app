// Small-signal response of blocks 99 to 110 at every setting the specification lists.
#include "AmpTestData3.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkResponses (mr::amp::tableThree(), part3::responses, 13, 25);
    return finish();
}
