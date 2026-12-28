// Folded harmonics of the types from Broad Distortion on. Grid Crusher is left out: folding
// is what it is for. Workshop and Delta are in DriveTestLateHolders.
#include "DriveTestFoldingCheck.h"

using namespace drivetest;

int main()
{
    checkFolding (54, 63);
    checkFolding (64, 70);
    checkFolding (71, 76);
    return checkFolding (77, 81);
}
