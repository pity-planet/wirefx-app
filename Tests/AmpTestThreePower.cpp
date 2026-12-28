// Output power of blocks 86 to 110.
#include "AmpTestData3.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkOutputStage (mr::amp::tableThree(), part3::outputs, 0, 25);
    return finish();
}
