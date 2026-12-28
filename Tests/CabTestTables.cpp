// The first 42 cabinets against the answers in research/specs/cab.json, measured on the
// sound that comes out of the blocks. The other cabinets have programs of their own.
#include "CabTestMeasure.h"

int main()
{
    using namespace cabtest;
    const auto blocks = cabinetsFrom (0, 42);
    built (blocks);
    tables (blocks);
    differences (blocks);
    identity (blocks);
    return finish();
}
