// What every block has to get right whatever it does (see DriveTestContractCheck.h), for everything behind place 80 of
// registerDrive(): the boutique drives, the later BD-2s, the RAT family, and whatever is added after them.
#include "DriveTestContractCheck.h"

int main()
{
    drivetest::checkContract (81, drivetest::Subject::all().size());
    return drivetest::finish();
}
