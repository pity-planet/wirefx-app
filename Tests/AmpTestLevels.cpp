// Level of blocks 1 to 21 against bypass, see AmpTestLoudness.h.
#include "AmpTestLoudness.h"

int main (int argc, char** argv) { return amptest::checkLoudness (mr::amp::tableOne(), 0, 21, argc, argv); }
