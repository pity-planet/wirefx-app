// Blocks 1 to 43 without signal: operating voltages, currents, feedback and printed levels.
#include "AmpTestData1.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkRest (mr::amp::tableOne(), part1::volts, part1::stages, part1::outputs);
    checkFeedback (mr::amp::tableOne(), part1::feedbacks);
    checkLevels (mr::amp::tableOne(), part1::levels);
    return finish();
}
