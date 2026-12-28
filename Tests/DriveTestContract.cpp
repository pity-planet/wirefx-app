// The contract for the first third of the blocks, and what only they have.
#include "DriveTestContractCheck.h"

using namespace drivetest;

int main()
{
    checkContract (0, 27);

    section ("Two channels in a row, and the dry signal");
    {
        Subject p ("drive.juniper-pair");
        p.set ("a-on", 0.0); p.set ("b-on", 0.0); p.reset();
        close ("drive.juniper-pair: both channels off, dB", db (std::abs (gains (p, { 1000.0 })[0])), 0.0, 0.01);
        p.set ("a-on", 1.0); const double a = db (std::abs (gains (p, { 1000.0 })[0]));
        p.set ("a-on", 0.0); p.set ("b-on", 1.0); const double b = db (std::abs (gains (p, { 1000.0 })[0]));
        p.set ("a-on", 1.0); const double both = db (std::abs (gains (p, { 1000.0 })[0]));
        close ("drive.juniper-pair: A and B alike, dB", a - b, 0.0, 0.01); close ("drive.juniper-pair: A into B, dB", both, a + b, 0.02);
        Subject f ("drive.flint");
        f.set ("blend", 0.0); f.reset();
        close ("drive.flint: Blend at 0, dB", db (std::abs (gains (f, { 1000.0 })[0])), 0.0, 0.01);
    }
    return finish();
}
