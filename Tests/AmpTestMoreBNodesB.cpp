// Small-signal gain to every node of blocks 65 to 67, and to both ends with every control turned.
#include "AmpTestMoreBData.h"
#include "AmpTestMoreDTools.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    more::checkNodes (moreB::responses, kFirstB + 4, kFirstB + 7, [] (int i) -> const mr::amp::BlockData& { return mr::amp::tableTwo().blocks[i]; });
    return finish();
}
