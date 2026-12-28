// What players type for the pedals of StartsWanted_f09-walrus.cpp, and for one that leads to a larger one: the programs of the D1 are machines of the TimeLine.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesWalrus (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "reverb.tidal-rooms", "Mako R1|R1|Walrus R1|Walrus Mako R1|Mako Series R1|Mako reverb|Walrus reverb|BFR|RFRCT|Refract|마코 R1|월러스 R1|월러스 리버브|마코 리버브" },
        { "reverb.twenty-corners", "Descent|Walrus Descent|Descent Reverb|Descent Octave|reverb octave machine|디센트|월러스 디센트" },
        { "drive.sextant", "Voyager|Voyager MkII|Voyager MKII|Voyager Mk2|Walrus Voyager|Walrus Klon|Voyager overdrive|보이저|월러스 보이저" },
        { "modulation.six-currents", "Mako M1|M1|Walrus M1|Walrus Mako M1|Mako Series M1|Mako modulation|Lo-Fi modulation|lofi chorus|vinyl vibrato|tape vibrato|마코 M1|월러스 M1|월러스 모듈레이션|마코 모듈레이션" },
        { "delay.clock-tower", "Mako D1|D1 delay|Walrus D1|Walrus Mako D1|Mako Series D1|Mako delay|Walrus delay|마코 D1|월러스 D1|월러스 딜레이|마코 딜레이" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
