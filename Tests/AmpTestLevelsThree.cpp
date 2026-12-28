// Level of blocks 86 to 110 against bypass, see AmpTestLoudness.h.
#include "AmpTestLoudness.h"

int main (int argc, char** argv) { return amptest::checkLoudness (mr::amp::tableThree(), 0, 25, argc, argv); }
