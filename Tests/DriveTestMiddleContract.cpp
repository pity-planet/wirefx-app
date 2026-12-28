// What every block has to get right whatever it does (see DriveTestContractCheck.h), for the circuits from Zendrive on and
// the first behavioural types: places 27 to 53 of registerDrive().
#include "DriveTestContractCheck.h"

int main()
{
    drivetest::checkContract (27, 45);
    drivetest::checkContract (45, 54);
    return drivetest::finish();
}
