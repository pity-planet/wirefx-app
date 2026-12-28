// Blocks 84 to 89 played: a phrase at three strengths, harmonics, aliasing, noise and sag.
#include "AmpTestMoreCPlay.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkSound (6, 12);
    checkSag (6, 12);
    return finish();
}
