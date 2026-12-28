// Blocks 78 to 83 played: a phrase at three strengths, harmonics, aliasing, noise and sag.
#include "AmpTestMoreCPlay.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkSound (0, 6);
    checkSag (0, 6);
    return finish();
}
