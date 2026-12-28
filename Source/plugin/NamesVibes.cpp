// What players type for the vibes and the chorus of StartsWanted_f08-vibe.cpp, and for relatives that are another block here
// already: the Deja Vibe is the circuit of the Uni-Vibe, the CE-2W a CE-2 and a CE-1 in one box.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesVibes (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "modulation.treadle-swirl", "Rotovibe|Roto Vibe|Roto-Vibe|JH-4S|JH4S|JD-4S|JD4S|Dunlop Rotovibe|Dunlop Vibe|vibe pedal|로토바이브|로토 바이브|던롭 로토바이브|던롭 바이브" },
        { "modulation.firefly-vibe", "Micro Vibe|MicroVibe|Micro-Vibe|마이크로 바이브|마이크로바이브|부두랩 마이크로바이브" },
        { "modulation.goldenrod-chorus", "M134|M-134|MXR M134|MXR M-134|MXR Stereo Chorus|MXR Chorus|Stereo Chorus M134|MXR 코러스|엠엑스알 코러스|MXR 스테레오 코러스" },
        { "modulation.lamplight-vibe", "Deja Vibe|Deja'Vibe|DejaVibe|Mini Deja Vibe|Mini Deja'Vibe|MDV-1|MDV-2|MDV-3|Fulltone Deja Vibe|Fulltone Vibe|데자바이브|데자 바이브|풀톤 데자바이브" },
        { "modulation.compact-chorus", "CE-2W|CE2W|BOSS CE-2W|Waza Craft Chorus|Waza Chorus|와자 코러스" },
        { "modulation.ensemble-chorus", "CE-2W CE-1 mode|CE-2W vibrato" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
