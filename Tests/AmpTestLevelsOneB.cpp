// Level of blocks 22 to 43 against bypass, see AmpTestLoudness.h.
#include "AmpTestLoudness.h"

int main (int argc, char** argv) { return amptest::checkLoudness (mr::amp::tableOne(), 21, 43, argc, argv); }
