// Blocks 61 to 66 while their stages clip, against a second solver, see AmpTestMoreB.h.
#include "AmpTestMoreBData.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkDriven (moreB::driven, 0, 6);
    return finish();
}
