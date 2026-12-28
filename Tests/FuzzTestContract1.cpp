// General checks of the feedback, plug-in and sustain fuzzes.
#include "FuzzTestContract.h"

int main (int argc, char** argv)
{
    for (const char* id : { "fuzz.clay", "fuzz.shale", "fuzz.anvil", "fuzz.reed", "fuzz.loam", "fuzz.heather", "fuzz.marl", "fuzz.peat" })
        if (argc < 2 || std::string (id) == std::string ("fuzz.") + argv[1]) fuzztest::contract (id, std::string (id) == "fuzz.reed" ? -78.0 : -80.0);
    return fuzztest::finish();
}
