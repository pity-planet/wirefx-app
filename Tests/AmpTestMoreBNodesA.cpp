// Small-signal gain to every node of blocks 61 to 64, and to both ends with every control turned.
#include "AmpTestMoreBData.h"
#include "AmpTestMoreDTools.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    more::checkNodes (moreB::responses, kFirstB + 0, kFirstB + 4, [] (int i) -> const mr::amp::BlockData& { return mr::amp::tableTwo().blocks[i]; });
    return finish();
}
