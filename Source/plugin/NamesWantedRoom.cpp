// What players type for the six pedals of effects/reverb/registerWantedRoom.cpp and effects/delay/registerWantedRoom.cpp.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesWantedRoom (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "reverb.grand-foyer", "Hall of Fame|HOF|HoF 2|HOF2|Hall of Fame 2|Hall of Fame Mini|HOF Mini|HOF x4|TC Hall of Fame|TC reverb|TC Electronic reverb|TonePrint reverb|홀오브페임|홀 오브 페임|티씨 리버브|TC 리버브" },
        { "reverb.six-lamps", "M300|M-300|MXR Reverb|MXR M300|M300 Reverb|Dunlop Reverb|엠엑스알 리버브|MXR 리버브" },
        { "delay.far-call", "Dispatch Master|DispatchMaster|EQD Dispatch Master|EarthQuaker Dispatch Master|Dispatch Master V3|EQD delay|EQD delay reverb|디스패치 마스터|디스패치마스터" },
        { "delay.gilt-heads", "Catalinbread Echorec|Catalinbread Echo Rec|Echorec pedal|Echorec Blackout|Multi-Tap Echo|캐틀린브레드 에코렉|카탈린브레드 에코렉|에코렉 페달" },
        { "reverb.still-lake", "Wet|Neunaber Wet|Wet Reverb|Wet Stereo|Wet Mono|Wet v5|WET Reverberator|뉴네이버 웻|누네이버 웻|노이나버 웻|웻 리버브" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
