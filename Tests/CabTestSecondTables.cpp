// Cabinets 42 to 82 of the specification, cab.even-412 to cab.hall-b410, against the
// answers in research/specs/cab.json, measured on the sound that comes out of the blocks.
#include "CabTestMeasure.h"

int main()
{
    using namespace cabtest;
    const auto blocks = cabinetsFrom (42, 41);
    yes ("from cab.even-412 to cab.hall-b410", std::string (blocks.front().id) == "cab.even-412" && std::string (blocks.back().id) == "cab.hall-b410");
    built (blocks);
    tables (blocks);
    differences (blocks);
    identity (blocks);
    return finish();
}
