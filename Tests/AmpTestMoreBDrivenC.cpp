// Blocks 73 to 77 while their stages clip, against a second solver, see AmpTestMoreB.h.
#include "AmpTestMoreBData.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkDriven (moreB::driven, 12, 17);
    return finish();
}
