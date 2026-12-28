// What players type for the compressors of dynamics/StopLine.cpp, ThreeFalls.cpp and StillEngine.cpp.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesR02Comps (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "dynamics.stop-line", "165A|dbx 165A|dbx165A|dbx 165|dbx165|165|PeakStop|Peak Stop|OverEasy|Over Easy|dbx compressor|dbx compressor limiter|디비엑스 165|디비엑스 165A|디비엑스 컴프레서" },
        { "dynamics.three-falls", "RNC|RNC1773|RNC 1773|FMR RNC|FMR 1773|FMR compressor|Really Nice Compressor|FMR Really Nice Compressor|Super Nice|에프엠알|리얼리 나이스 컴프레서" },
        { "dynamics.still-engine", "Keeley Bassist|Bassist|Bassist Compressor|Bassist Limiting Amplifier|Keeley Bass Compressor|Keeley Bass Comp|KBASS|Limiting Amplifier|킬리 베이시스트|킬리 베이스 컴프레서|베이시스트 컴프레서" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
