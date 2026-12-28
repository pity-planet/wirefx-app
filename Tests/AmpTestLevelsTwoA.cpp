// Level of blocks 44 to 64 against bypass, see AmpTestLoudness.h.
#include "AmpTestLoudness.h"

int main (int argc, char** argv) { return amptest::checkLoudness (mr::amp::tableTwo(), 0, 21, argc, argv); }
