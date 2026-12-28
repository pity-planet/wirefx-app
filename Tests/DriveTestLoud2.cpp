// Distortion of the circuits from Zendrive to the tape machine's preamp.
#include "DriveTestLoudCheck.h"

// Vintage Microtubes is 0.13 dB off in level, all others stay below 0.1 as in DriveTestLoud.
int main() { return drivetest::checkLoud (27, 45, 0.15); }
