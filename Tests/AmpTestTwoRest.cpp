// Blocks 44 to 85 without signal: operating voltages, currents, feedback and printed levels.
#include "AmpTestData2.h"
#include "AmpTestTables.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkRest (mr::amp::tableTwo(), part2::volts, part2::stages, part2::outputs);
    checkFeedback (mr::amp::tableTwo(), part2::feedbacks);
    checkLevels (mr::amp::tableTwo(), part2::levels);
    return finish();
}
