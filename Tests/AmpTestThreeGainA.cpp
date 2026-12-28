// Small-signal response of blocks 86 to 98 at every setting the specification lists.
#include "AmpTestData3.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkResponses (mr::amp::tableThree(), part3::responses, 0, 13);
    return finish();
}
