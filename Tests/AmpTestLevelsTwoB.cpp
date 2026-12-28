// Level of blocks 65 to 85 against bypass, see AmpTestLoudness.h.
#include "AmpTestLoudness.h"

int main (int argc, char** argv) { return amptest::checkLoudness (mr::amp::tableTwo(), 21, 42, argc, argv); }
