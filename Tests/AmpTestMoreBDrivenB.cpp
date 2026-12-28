// Blocks 67 to 72 while their stages clip, against a second solver, see AmpTestMoreB.h.
#include "AmpTestMoreBData.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkDriven (moreB::driven, 6, 12);
    return finish();
}
