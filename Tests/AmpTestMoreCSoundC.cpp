// Blocks 90 to 94 played: a phrase at three strengths, harmonics, aliasing, noise and sag.
#include "AmpTestMoreCPlay.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkSound (12, 17);
    checkSag (12, 17);
    return finish();
}
