// Small-signal gain to every node of blocks 71 to 74, and to both ends with every control turned.
#include "AmpTestMoreBData.h"
#include "AmpTestMoreDTools.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    more::checkNodes (moreB::responses, kFirstB + 10, kFirstB + 14, [] (int i) -> const mr::amp::BlockData& { return mr::amp::tableTwo().blocks[i]; });
    return finish();
}
