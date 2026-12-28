// Blocks 86 to 110 without signal: operating voltages, currents, feedback and printed levels.
#include "AmpTestData3.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkRest (mr::amp::tableThree(), part3::volts, part3::stages, part3::outputs);
    checkFeedback (mr::amp::tableThree(), part3::feedbacks);
    checkLevels (mr::amp::tableThree(), part3::levels);
    return finish();
}
