// What players type for the pedals of pitch/DropPedal.cpp and pitch/RicochetPedal.cpp, and for three that are no blocks of their own because a block that
// is here has all they have: they lead to that one.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesOctaveFilter (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "pitch.lower-deck", "Drop|The Drop|Digitech Drop|Drop Tune|Drop Tune pedal|Droptune|drop tuning|tune down|detuner|드롭|디지텍 드롭|드롭 튜닝|드롭튠|다운 튜닝" },
        { "pitch.wall-bounce", "Ricochet|Digitech Ricochet|Whammy Ricochet|Mini Whammy|momentary whammy|리코셰|리코쳇|와미 리코셰|디지텍 리코셰" },
        // the same three voices with three of its sliders as knobs, and none of the others
        { "pitch.choir-stack", "EHX Nano POG|Nano POG|NanoPOG|Pico POG|나노 포그|나노포그" },
        // Drive is its Gain, Q its Peak, Mode without Mix; Range, Response, Boost and the direction stand still
        { "filter.env-tongue", "EHX Micro Q-Tron|Micro Q-Tron|MicroQTron|Micro QTron|Mini Q-Tron|마이크로 큐트론|미니 큐트론" },
        // The Standard: the same drawing with the same kind of coil. Of the Deluxe this is the middle voice, Jimi; the other two and the boost have no published values.
        { "filter.wah-ring", "Fulltone Clyde|Fulltone Clyde Wah|Clyde Wah|Clyde Standard|Clyde Deluxe|Fulltone wah|Clyde McCoy|Vox Clyde McCoy|McCoy wah|풀톤 클라이드|클라이드 와우|클라이드 맥코이" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
